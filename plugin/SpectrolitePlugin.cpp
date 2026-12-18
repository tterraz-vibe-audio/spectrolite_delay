/*
 * Spectrolite Delay - DSP.
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of
 * the GNU General Public License as published by the Free Software Foundation; either
 * version 3 of the License, or (at your option) any later version.  See COPYING.
 *
 * A delay whose time, feedback and level are drawn over the frequency (state "curves",
 * Curve.hpp).  The delay is a linear filter whose impulse response is computed from the curves
 * (DelayIR.hpp) and played by convolution.  Signal flow:
 *   (L, R) -> ring buffer -> pre-delay (a tap; a change crossfades two taps in 20 ms) -> with
 *   Ping-pong, the mono sum (L + R) / 2 on both inputs (crossfaded in 20 ms) -> convolution,
 *   L -> L and R -> R with the same response, or with Ping-pong the even echoes left and the
 *   odd ones right, or (diffusion, pan) a response for each side (DelayIR.hpp; Convolver.hpp: blocks of 256 samples; the response starts kLookAhead late,
 *   latency 256 samples + kLookAhead, reported to the host) -> low cut ->
 *   high cut -> width -> x ducking gain -> wet;
 *   out = wet x gw + dry x gd (dry: the ring buffer read the latency back); gw, gd: the Dry and
 *   Delay levels, or linked the Mix, equal power: gw = sin(pi/2 mix), gd = cos(pi/2 mix)
 *   -> output gain -> bypass crossfade (to the delayed dry signal: same latency).
 *
 * A change of the curves, of a parameter of the response (isIRParam) or, with Sync, of the
 * tempo of the host rebuilds the response in a thread of the plugin (never in the audio thread);
 * the new response is crossfaded in by the convolver.  activate() builds it at once: rendering
 * starts with the right response.  Levels, mix, width, filters and output go to their new values in
 * 20 ms.
 *
 * Ducking (after 1.0.0, from Tinplate; SpectroliteParams.hpp, SpectroliteDuck): the delay is
 * lowered while the dry signal as heard (the ring buffer read the latency back) goes over the
 * threshold.  Depth 0 and the cut back to 0: the gain is not applied (output to the bit as
 * without ducking).  The meter of the delay is taken after it.
 */

#include "DistrhoPlugin.hpp"
#include "SpectroliteParams.hpp"
#include "Convolver.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#if defined(__SSE__) || defined(_M_X64)
# include <xmmintrin.h>
#endif

START_NAMESPACE_DISTRHO

// Flush-to-zero and denormals-are-zero (SSE) for the lifetime of the object, then the previous
// state (it belongs to the host thread).  Nothing on other processors.
class ScopedNoDenormals
{
public:
#if defined(__SSE__) || defined(_M_X64)
    ScopedNoDenormals() : fSaved(_mm_getcsr()) { _mm_setcsr(fSaved | 0x8040u); }   // FTZ bit 15, DAZ bit 6
    ~ScopedNoDenormals() { _mm_setcsr(fSaved); }

private:
    const unsigned fSaved;
#endif
};

static inline float dbToGain(const float db) { return std::pow(10.0f, db * 0.05f); }

static inline float gainToDb(const float g, const float floorDb)
{
    return g > 0.0f ? std::fmax(20.0f * std::log10(g), floorDb) : floorDb;
}

// Linear ramp to a target in a given number of samples, then exactly the target.
template <typename T>
struct Ramp
{
    T cur = 0, target = 0, step = 0;
    int left = 0;

    void reset(const T v)
    {
        cur = target = v;
        left = 0;
    }

    void set(const T v, const int n)
    {
        if (v == target)
            return;
        target = v;
        if (n <= 0)
        {
            cur = v;
            left = 0;
            return;
        }
        step = (v - cur) / n;
        left = n;
    }

    bool moving() const { return left > 0; }

    T next()
    {
        if (left > 0)
        {
            if (--left == 0)
                cur = target;
            else
                cur += step;
        }
        return cur;
    }
};

// 2nd-order Butterworth high-pass or low-pass (RBJ), transposed direct form II in double.
// Off: identity coefficients, so the output is the input exactly once the state has emptied.
struct Butterworth
{
    bool highPass = true;
    Ramp<double> c[5];   // b0, b1, b2, a1, a2
    double z1[2] = { 0, 0 }, z2[2] = { 0, 0 };

    void coefficients(const float hz, const double fs, double k[5]) const
    {
        const bool off = highPass ? hz <= kLowCutOff : hz >= kHighCutOff;
        if (off)
        {
            k[0] = 1.0;
            k[1] = k[2] = k[3] = k[4] = 0.0;
            return;
        }
        const double w = 2.0 * M_PI * std::fmin(hz, 0.45 * fs) / fs;
        const double cw = std::cos(w), alpha = std::sin(w) / (2.0 * M_SQRT1_2);
        const double a0 = 1.0 + alpha;
        const double b = highPass ? (1.0 + cw) * 0.5 : (1.0 - cw) * 0.5;
        k[0] = b / a0;
        k[1] = (highPass ? -2.0 : 2.0) * b / a0;
        k[2] = k[0];
        k[3] = -2.0 * cw / a0;
        k[4] = (1.0 - alpha) / a0;
    }

    void reset(const float hz, const double fs)
    {
        double k[5];
        coefficients(hz, fs, k);
        for (int i = 0; i < 5; ++i)
            c[i].reset(k[i]);
        z1[0] = z1[1] = z2[0] = z2[1] = 0.0;
    }

    void set(const float hz, const double fs, const int n)
    {
        double k[5];
        coefficients(hz, fs, k);
        for (int i = 0; i < 5; ++i)
            c[i].set(k[i], n);
    }

    bool identity() const
    {
        return !c[0].moving() && c[0].cur == 1.0 && c[1].cur == 0.0 && c[2].cur == 0.0 && c[3].cur == 0.0
            && c[4].cur == 0.0 && z1[0] == 0.0 && z1[1] == 0.0 && z2[0] == 0.0 && z2[1] == 0.0;
    }

    void process(float& l, float& r)
    {
        double k[5];
        for (int i = 0; i < 5; ++i)
            k[i] = c[i].next();
        float* const io[2] = { &l, &r };
        for (int ch = 0; ch < 2; ++ch)
        {
            const double x = *io[ch];
            const double y = k[0] * x + z1[ch];
            z1[ch] = k[1] * x - k[3] * y + z2[ch];
            z2[ch] = k[2] * x - k[4] * y;
            *io[ch] = static_cast<float>(y);
        }
    }
};

class SpectrolitePlugin : public Plugin
{
public:
    SpectrolitePlugin()
        : Plugin(kParamCount, kSpectrolitePresetCount, kStateCount)
    {
        for (uint32_t i = 0; i < kParamCount; ++i)
            fParams[i] = kSpectroliteRanges[i].def;
        for (int i = 0; i < kParamFirstOutput; ++i)
            fIRParams[i].store(fParams[i]);
        fStates[kStateCurves] = fCurves.toString().c_str();
        fLowCut.highPass = true;
        fHighCut.highPass = false;
        setLatency(static_cast<uint32_t>(fLatency));
        if (isDummyInstance())
            return;   // asked for its description only: no buffers, no thread
        allocate();
        fWorker = std::thread([this] { workerLoop(); });
    }

    ~SpectrolitePlugin() override
    {
        if (fWorker.joinable())
        {
            {
                std::lock_guard<std::mutex> lock(fWakeMutex);
                fQuit = true;
            }
            fWake.notify_all();
            fWorker.join();
        }
        fEngine.discard();
    }

protected:
    const char* getLabel() const override { return "SpectroliteDelay"; }
    const char* getDescription() const override
    {
        return "Spectral delay: time, feedback and level of the echoes drawn over the frequency (echo, dispersion).";
    }
    const char* getMaker() const override { return "Spectrolite"; }
    const char* getLicense() const override { return "GPL-3.0-or-later"; }
    uint32_t getVersion() const override { return d_version(1, 1, 0); }

    void initParameter(const uint32_t index, Parameter& p) override
    {
        if (index == kParamBypass)
        {
            p.initDesignation(kParameterDesignationBypass);
            return;
        }

        p.ranges.min = kSpectroliteRanges[index].min;
        p.ranges.max = kSpectroliteRanges[index].max;
        p.ranges.def = kSpectroliteRanges[index].def;
        p.hints = kParameterIsAutomatable;

        switch (index)
        {
        case kParamRange:
            set(p, "Range", "range", "ms");
            p.hints |= kParameterIsLogarithmic;
            break;
        case kParamSync:
            set(p, "Sync", "sync", "");
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            break;
        case kParamBeats:
            set(p, "Range (beats)", "beats", "");
            enumeration(p, kBeatNames, kBeatCount);
            break;
        case kParamGrid:
            set(p, "Grid", "grid", "");
            enumeration(p, kGridNames, kGridCount);
            break;
        case kParamTempo:  set(p, "Tempo", "tempo", "BPM"); break;
        case kParamSmooth: set(p, "Smooth", "smooth", "oct"); break;
        case kParamPreDelay: set(p, "Pre-delay", "predelay", "ms"); break;
        case kParamPreBeats: set(p, "Pre-delay (beats)", "prebeats", ""); break;
        case kParamPingPong:
            set(p, "Ping-pong", "pingpong", "");
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            break;
        case kParamPanCurve:
            set(p, "Pan curve", "pancurve", "");
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            break;
        case kParamEchoZero:
            set(p, "Echo 0", "echo_zero", "");
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            break;
        case kParamDiffusionClears:
            set(p, "Diffusion clears", "diffusion_clears", "");
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            break;
        case kParamSwing:  set(p, "Swing", "swing", "%"); break;
        case kParamRise:
            set(p, "Rise", "rise", "");
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            break;
        case kParamSteps:
            set(p, "Ping-pong steps", "steps", "");
            enumeration(p, kStepNames, kStepCount);
            break;
        case kParamBounce: set(p, "Bounce", "bounce", "%"); break;
        case kParamLowCut:
            set(p, "Low cut", "lowcut", "Hz");
            p.hints |= kParameterIsLogarithmic;
            break;
        case kParamHighCut:
            set(p, "High cut", "highcut", "Hz");
            p.hints |= kParameterIsLogarithmic;
            break;
        case kParamWidth:  set(p, "Width", "width", "%"); break;
        case kParamDry:    set(p, "Dry level", "dry", "dB"); break;
        case kParamWet:    set(p, "Delay level", "wet", "dB"); break;
        case kParamLink:
            set(p, "Dry / delay link", "link", "");
            p.hints |= kParameterIsBoolean | kParameterIsInteger;
            break;
        case kParamMix:    set(p, "Mix (linked)", "mix", "%"); break;
        case kParamOutput: set(p, "Output", "output", "dB"); break;
        case kParamDuck:   set(p, "Duck", "duck", "dB"); break;
        case kParamDuckThreshold: set(p, "Duck threshold", "duck_threshold", "dB"); break;
        case kParamDuckAttack:
            set(p, "Duck attack", "duck_attack", "ms");
            p.hints |= kParameterIsLogarithmic;
            break;
        case kParamDuckRelease:
            set(p, "Duck release", "duck_release", "ms");
            p.hints |= kParameterIsLogarithmic;
            break;
        case kParamMeterIn:  output(p, "Input level", "meter_in", "dB"); break;
        case kParamMeterWet: output(p, "Delay level", "meter_wet", "dB"); break;
        case kParamMeterOut: output(p, "Output level", "meter_out", "dB"); break;
        case kParamTempoUsed:
            output(p, "Tempo used", "tempo_used", "BPM");
            p.ranges.min = kSpectroliteRanges[index].min;
            p.ranges.max = kSpectroliteRanges[index].max;
            p.ranges.def = kSpectroliteRanges[index].def;
            break;
        case kParamMeterDuck:
            output(p, "Duck cut", "meter_duck", "dB");
            p.ranges.min = kSpectroliteRanges[index].min;
            p.ranges.max = kSpectroliteRanges[index].max;
            p.ranges.def = kSpectroliteRanges[index].def;
            break;
        case kParamHostTempo:
            output(p, "Host tempo", "host_tempo", "BPM");
            p.ranges.min = kSpectroliteRanges[index].min;
            p.ranges.max = kSpectroliteRanges[index].max;
            p.ranges.def = kSpectroliteRanges[index].def;
            break;
        }
    }

    void initProgramName(const uint32_t index, String& name) override
    {
        name = kSpectrolitePresets[index].name;
    }

    // states saved with the project: the A/B comparison (interface only) and the curves
    void initState(const uint32_t index, State& state) override
    {
        if (index >= static_cast<uint32_t>(kStateCount))
            return;
        state.key = kStateKeys[index];
        if (index == kStateAB)
        {
            state.defaultValue = "";
            state.label = "A/B comparison";
            state.hints = kStateIsOnlyForUI;
        }
        else
        {
            state.defaultValue = spectrolite::DelayCurves().toString().c_str();
            state.label = "Curves";
        }
    }

    void setState(const char* const key, const char* const value) override
    {
        if (std::strcmp(key, kStateKeys[kStateCurves]) == 0)
        {
            spectrolite::DelayCurves c;
            c.fromString(value);   // invalid: the defaults
            setCurves(c);
            return;
        }
        for (int i = 0; i < kStateCount; ++i)
            if (std::strcmp(key, kStateKeys[i]) == 0)
                fStates[i] = value;
    }

    String getState(const char* const key) const override
    {
        std::lock_guard<std::mutex> lock(fCurvesMutex);
        for (int i = 0; i < kStateCount; ++i)
            if (std::strcmp(key, kStateKeys[i]) == 0)
                return fStates[i];
        return String();
    }

    void loadProgram(const uint32_t index) override
    {
        if (index >= static_cast<uint32_t>(kSpectrolitePresetCount))
            return;
        for (int i = 0; i < kPresetParamCount; ++i)
            if (isPresetParam(i))
                setParameterValue(i, kSpectrolitePresets[index].values[i]);
        spectrolite::DelayCurves c;
        c.fromString(kSpectrolitePresets[index].curves);
        setCurves(c);
    }

    float getParameterValue(const uint32_t index) const override
    {
        return fParams[index];
    }

    void setParameterValue(const uint32_t index, const float value) override
    {
        if (index >= static_cast<uint32_t>(kParamFirstOutput))
            return;
        const bool changed = fParams[index] != value;
        fParams[index] = value;
        if (changed && isIRParam(static_cast<int>(index)))
        {
            fIRParams[index].store(value, std::memory_order_relaxed);
            fIRRequest.fetch_add(1, std::memory_order_release);
        }
    }

    void activate() override
    {
        if (isDummyInstance())
            return;
        {
            std::lock_guard<std::mutex> lock(fBuildMutex);
            fEngine.reset();
            buildNow();
        }
        resetState();
    }

    void sampleRateChanged(double) override
    {
        if (isDummyInstance())
            return;
        allocate();
        resetState();
    }

    void run(const float** inputs, float** outputs, const uint32_t frames) override
    {
        const ScopedNoDenormals noDenormals;
        if (frames == 0)
            return;
        hostTempo();
        setTargets(true);
        const int pre = preDelayTarget();
        if (fPreLeft == 0 && pre != fPreCur)
        {
            fPreNext = pre;
            fPreLeft = fPreFade;
        }

        float peakIn = 0.0f, peakWet = 0.0f, peakOut = 0.0f, peakDuck = 0.0f;
        float wet[2][kChunk], dry[2][kChunk];
        uint32_t done = 0;
        while (done < frames)
        {
            const int n = static_cast<int>(std::min<uint32_t>(frames - done, kChunk));
            const float* const in[2] = { inputs[0] + done, inputs[1] + done };
            float conv[2][kChunk];
            feed(in, conv, dry, n);
            const float* const c[2] = { conv[0], conv[1] };
            float* const w[2] = { wet[0], wet[1] };
            float* const unused[2] = { conv[0], conv[1] };   // the convolver's own dry: not used
            fEngine.process(c, w, unused, n);
            float* const outL = outputs[0] + done;
            float* const outR = outputs[1] + done;

            for (int i = 0; i < n; ++i)
            {
                peakIn = std::fmax(peakIn, std::fmax(std::fabs(in[0][i]), std::fabs(in[1][i])));
                float wl = wet[0][i], wr = wet[1][i];
                const float sl = dry[0][i], sr = dry[1][i];
                if (!fLowCut.identity())
                    fLowCut.process(wl, wr);
                if (!fHighCut.identity())
                    fHighCut.process(wl, wr);
                if (fWidth.moving() || fWidth.cur != 1.0f)
                {
                    const float wd = fWidth.next();
                    const float m = (wl + wr) * 0.5f, s = (wl - wr) * 0.5f * wd;
                    wl = m + s;
                    wr = m - s;
                }
                if (fDuck.active())
                {
                    const float duck = fDuck.gain(std::fmax(std::fabs(sl), std::fabs(sr)));
                    wl *= duck;
                    wr *= duck;
                    peakDuck = std::fmax(peakDuck, fDuck.cut);
                }
                peakWet = std::fmax(peakWet, std::fmax(std::fabs(wl), std::fabs(wr)));

                const float wg = fWet.next(), dg = fDry.next(), g = fGain.next();
                float yl = (wg * wl + dg * sl) * g;
                float yr = (wg * wr + dg * sr) * g;

                // bypass: the (delayed) input, crossfaded
                const float b = fBypass.next();
                if (b == 1.0f)
                {
                    yl = sl;
                    yr = sr;
                }
                else if (b != 0.0f)
                {
                    yl += (sl - yl) * b;
                    yr += (sr - yr) * b;
                }
                outL[i] = yl;
                outR[i] = yr;
                peakOut = std::fmax(peakOut, std::fmax(std::fabs(yl), std::fabs(yr)));
            }
            done += static_cast<uint32_t>(n);
        }

        const float fall = std::exp(-static_cast<float>(frames) / (0.25f * static_cast<float>(getSampleRate())));
        fMeterIn = std::fmax(peakIn, fMeterIn * fall);
        fMeterWet = std::fmax(peakWet, fMeterWet * fall);
        fMeterOut = std::fmax(peakOut, fMeterOut * fall);
        fParams[kParamMeterIn] = gainToDb(fMeterIn, -60.0f);
        fParams[kParamMeterWet] = gainToDb(fMeterWet, -60.0f);
        fParams[kParamMeterOut] = gainToDb(fMeterOut, -60.0f);
        fParams[kParamMeterDuck] = peakDuck;
    }

private:
    static const int kChunk = 256;

    // the inputs through the ring buffer: conv, the input of the convolution (pre-delay, mono sum
    // with ping-pong), and dry, the input the latency back
    void feed(const float* const in[2], float conv[2][kChunk], float dry[2][kChunk], const int n)
    {
        const size_t mask = fRingMask;
        for (int i = 0; i < n; ++i)
        {
            fRing[0][fWrite] = in[0][i];
            fRing[1][fWrite] = in[1][i];
            const size_t back = (fWrite - static_cast<size_t>(fLatency)) & mask;
            dry[0][i] = fRing[0][back];
            dry[1][i] = fRing[1][back];
            float x[2];
            const size_t a = (fWrite - static_cast<size_t>(fPreCur)) & mask;
            if (fPreLeft > 0)
            {
                const float g = 1.0f - static_cast<float>(fPreLeft) / static_cast<float>(fPreFade);
                const size_t b = (fWrite - static_cast<size_t>(fPreNext)) & mask;
                for (int ch = 0; ch < 2; ++ch)
                    x[ch] = fRing[ch][a] + g * (fRing[ch][b] - fRing[ch][a]);
                if (--fPreLeft == 0)
                    fPreCur = fPreNext;
            }
            else
            {
                x[0] = fRing[0][a];
                x[1] = fRing[1][a];
            }
            const float m = fMono.next();
            if (m != 0.0f)
            {
                const float mono = 0.5f * (x[0] + x[1]);
                x[0] += m * (mono - x[0]);
                x[1] += m * (mono - x[1]);
            }
            conv[0][i] = x[0];
            conv[1][i] = x[1];
            fWrite = (fWrite + 1) & mask;
        }
    }

    // pre-delay of the settings, samples (at most what the ring buffer holds)
    int preDelayTarget() const
    {
        const double t = SpectroliteLaw::preDelay(fParams, fHostBpm.load(std::memory_order_relaxed));
        return static_cast<int>(std::min<long>(std::lround(t * getSampleRate()), fMaxPre));
    }

    static void set(Parameter& p, const char* name, const char* symbol, const char* unit)
    {
        p.name = name;
        p.symbol = symbol;
        p.unit = unit;
    }

    static void enumeration(Parameter& p, const char* const* names, const int count)
    {
        p.hints |= kParameterIsInteger;
        ParameterEnumerationValue* const v = new ParameterEnumerationValue[count];
        for (int i = 0; i < count; ++i)
        {
            v[i].value = static_cast<float>(i);
            v[i].label = names[i];
        }
        p.enumValues.count = static_cast<uint8_t>(count);
        p.enumValues.restrictedMode = true;
        p.enumValues.values = v;
    }

    static void output(Parameter& p, const char* name, const char* symbol, const char* unit)
    {
        p.hints = kParameterIsOutput;
        p.name = name;
        p.symbol = symbol;
        p.unit = unit;
        p.ranges.min = -60.0f;
        p.ranges.max = 6.0f;
        p.ranges.def = -60.0f;
    }

    // the curves (state or preset; not the audio thread): kept, and the response rebuilt
    void setCurves(const spectrolite::DelayCurves& c)
    {
        {
            std::lock_guard<std::mutex> lock(fCurvesMutex);
            fCurves = c;
            fStates[kStateCurves] = c.toString().c_str();
        }
        fIRRequest.fetch_add(1, std::memory_order_release);
    }

    spectrolite::DelayCurves curves()
    {
        std::lock_guard<std::mutex> lock(fCurvesMutex);
        return fCurves;
    }

    // tempo of the host (0: none); with Sync, a change rebuilds the response
    void hostTempo()
    {
        const TimePosition& t = getTimePosition();
        const float bpm = t.bbt.valid && t.bbt.beatsPerMinute > 0.0 ? static_cast<float>(t.bbt.beatsPerMinute) : 0.0f;
        if (bpm != fHostBpm.load(std::memory_order_relaxed))
        {
            fHostBpm.store(bpm, std::memory_order_relaxed);
            if (fParams[kParamSync] > 0.5f)
                fIRRequest.fetch_add(1, std::memory_order_release);
        }
        fParams[kParamTempoUsed] = static_cast<float>(SpectroliteLaw::tempo(fParams, bpm));
        fParams[kParamHostTempo] = bpm;
    }

    // buffers for the sample rate, and the response (not real-time)
    void allocate()
    {
        std::lock_guard<std::mutex> lock(fBuildMutex);
        const double sr = getSampleRate();
        fRate = sr;
        fEngine.discard();
        fSetups.reset(new SpectroliteConv::Setups(SpectroliteConv::kHeadBlock, SpectroliteConv::tailBlock(sr)));
        fEngine.configure(fSetups.get(), static_cast<int>(std::ceil(kMaxLength * sr)) + lookAheadSamples(sr) + 1);
        fLatency = SpectroliteConv::kHeadBlock + lookAheadSamples(sr);
        setLatency(static_cast<uint32_t>(fLatency));
        fMaxPre = static_cast<long>(std::ceil(kMaxPreDelay * sr));
        size_t size = 1;
        while (size < static_cast<size_t>(fMaxPre) + static_cast<size_t>(fLatency) + kChunk + 2)
            size *= 2;
        for (int ch = 0; ch < 2; ++ch)
            fRing[ch].assign(size, 0.0f);
        fRingMask = size - 1;
        fWrite = 0;
        fPreFade = std::max(1, static_cast<int>(0.02 * sr));
        buildNow();
    }

    // the response of the current parameters, used at once (fBuildMutex held, not real-time)
    void buildNow()
    {
        fBuilt = SpectroliteLaw::settings(fParams, curves(), fHostBpm.load(std::memory_order_relaxed), fRate);
        fBuiltRequest = fIRRequest.load(std::memory_order_acquire);
        delete fEngine.offer(nullptr);   // a response built before is outdated
        fEngine.setNow(build(fBuilt));
    }

    SpectroliteConv::IRSet* build(const spectrolite::Settings& s) const
    {
        const spectrolite::Response r = spectrolite::build(s);
        const float* hp[2][2] = { { r.h.data(), nullptr }, { nullptr, (r.h2.empty() ? r.h : r.h2).data() } };
        return new SpectroliteConv::IRSet(*fSetups, hp, static_cast<int>(r.h.size()));
    }

    // thread of the plugin: builds the responses asked for, frees those no longer used
    void workerLoop()
    {
        std::unique_lock<std::mutex> wake(fWakeMutex);
        while (!fQuit)
        {
            wake.unlock();
            delete fEngine.takeRetired();
            {
                std::lock_guard<std::mutex> lock(fBuildMutex);
                const unsigned request = fIRRequest.load(std::memory_order_acquire);
                if (request != fBuiltRequest && fSetups)
                {
                    fBuiltRequest = request;
                    float p[kParamFirstOutput];
                    for (int i = 0; i < kParamFirstOutput; ++i)
                        p[i] = fIRParams[i].load(std::memory_order_relaxed);
                    const spectrolite::Settings s
                        = SpectroliteLaw::settings(p, curves(), fHostBpm.load(std::memory_order_relaxed), fRate);
                    if (!(s == fBuilt))
                    {
                        fBuilt = s;
                        delete fEngine.offer(build(s));
                    }
                }
            }
            wake.lock();
            fWake.wait_for(wake, std::chrono::milliseconds(5), [this] { return fQuit; });
        }
    }

    void setTargets(const bool ramp)
    {
        const double sr = getSampleRate();
        const int n = ramp ? static_cast<int>(0.02 * sr) : 0;
        float dry, wet;
        SpectroliteLaw::mixGains(fParams, dry, wet);
        fWet.set(wet, n);
        fDry.set(dry, n);
        fWidth.set(fParams[kParamWidth] * 0.01f, n);
        fMono.set(fParams[kParamPingPong] > 0.5f ? 1.0f : 0.0f, n);
        fGain.set(fParams[kParamOutput] == 0.0f ? 1.0f : dbToGain(fParams[kParamOutput]), n);
        fBypass.set(fParams[kParamBypass] > 0.5f ? 1.0f : 0.0f, ramp ? static_cast<int>(0.01 * sr) : 0);
        fLowCut.set(fParams[kParamLowCut], sr, n);
        fHighCut.set(fParams[kParamHighCut], sr, n);
        fDuck.set(fParams[kParamDuck], fParams[kParamDuckThreshold], fParams[kParamDuckAttack],
                  fParams[kParamDuckRelease], sr);
    }

    void resetState()
    {
        fWet.reset(0.0f);
        fDry.reset(0.0f);
        fWidth.reset(0.0f);
        fGain.reset(0.0f);
        fBypass.reset(0.0f);
        fMono.reset(0.0f);
        for (int ch = 0; ch < 2; ++ch)
            std::fill(fRing[ch].begin(), fRing[ch].end(), 0.0f);
        fWrite = 0;
        fPreCur = fPreNext = preDelayTarget();
        fPreLeft = 0;
        fLowCut.reset(fParams[kParamLowCut], getSampleRate());
        fHighCut.reset(fParams[kParamHighCut], getSampleRate());
        setTargets(false);
        fMeterIn = fMeterWet = fMeterOut = 0.0f;
        fDuck.cut = 0.0f;
        fParams[kParamMeterDuck] = 0.0f;
    }

    float fParams[kParamCount];
    String fStates[kStateCount];   // strings of the states, kept for the host (curves: under fCurvesMutex)
    mutable std::mutex fCurvesMutex;
    spectrolite::DelayCurves fCurves;   // under fCurvesMutex
    std::atomic<float> fHostBpm { 0.0f };

    // the response: parameters for the thread, requests counted by the audio side
    std::atomic<float> fIRParams[kParamFirstOutput];   // all the inputs (those of the response used)
    std::atomic<unsigned> fIRRequest { 0 };
    std::mutex fBuildMutex;        // held while a response is built or the buffers change
    unsigned fBuiltRequest = 0;    // under fBuildMutex
    spectrolite::Settings fBuilt;  // under fBuildMutex
    double fRate = 48000.0;        // sample rate of the buffers, under fBuildMutex
    std::unique_ptr<SpectroliteConv::Setups> fSetups;
    SpectroliteConv::Engine fEngine;
    std::thread fWorker;
    std::mutex fWakeMutex;
    std::condition_variable fWake;
    bool fQuit = false;            // under fWakeMutex

    Ramp<float> fWet, fDry, fWidth, fGain, fBypass, fMono;
    std::vector<float> fRing[2];   // the inputs, for the pre-delay and the dry signal
    size_t fRingMask = 0, fWrite = 0;
    long fMaxPre = 0;              // samples
    int fLatency = SpectroliteConv::kHeadBlock;   // samples, reported to the host (+ the look-ahead)
    int fPreCur = 0, fPreNext = 0, fPreLeft = 0, fPreFade = 1;   // pre-delay, crossfade between two taps
    Butterworth fLowCut, fHighCut;
    SpectroliteDuck::Ducker fDuck;
    float fMeterIn = 0.0f, fMeterWet = 0.0f, fMeterOut = 0.0f;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpectrolitePlugin)
};

Plugin* createPlugin()
{
    return new SpectrolitePlugin();
}

END_NAMESPACE_DISTRHO
