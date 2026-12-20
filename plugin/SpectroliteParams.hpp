/*
 * Spectrolite Delay - parameters, states and presets, shared by the DSP, the UI and the tests.
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef SPECTROLITE_PARAMS_HPP_INCLUDED
#define SPECTROLITE_PARAMS_HPP_INCLUDED

#include "DelayIR.hpp"

#include <cmath>
#include <cstddef>

#ifndef M_PI
# define M_PI 3.14159265358979323846
#endif

enum SpectroliteParam {
    // inputs
    kParamRange = 0,      // delay at the top of the curve, free, ms
    kParamSync,           // 1: delays in beats of the tempo
    kParamBeats,          // delay at the top of the curve with Sync (kBeatRanges)
    kParamGrid,           // steps of the delays with Sync (kGrids)
    kParamTempo,          // tempo with Sync when the host gives none, BPM
    kParamSmooth,         // smoothing of the curves, octaves (standard deviation)
    kParamPreDelay,       // pre-delay before all the echoes, free, ms
    kParamPreBeats,       // pre-delay with Sync, beats (rounded to the grid)
    kParamPingPong,       // 1: echoes alternately left and right (input summed to mono)
    kParamPanCurve,       // 1: the PAN curve is used (0: centre; with ping-pong, the classic one)
    kParamLowCut,         // high-pass on the wet signal, Hz (minimum = off)
    kParamHighCut,        // low-pass on the wet signal, Hz (maximum = off)
    kParamWidth,          // stereo width of the wet signal, %
    kParamDry,            // level of the dry signal, dB (-60 = off)
    kParamWet,            // level of the delay, dB (-60 = off)
    kParamLink,           // dry and wet linked: Mix below sets both (0/1)
    kParamMix,            // linked mix, % (equal power: wet sin, dry cos of 90 degrees x mix)
    kParamOutput,         // output gain, dB
    kParamBypass,         // host bypass
    // after 1.0.0: after the bypass, so that no input of 1.0.0 changes its index (automation, A / B)
    kParamDuck,           // ducking depth: largest cut of the delay while the input plays, dB (0 = off)
    kParamDuckThreshold,  // ducking threshold on the input peak, dBFS
    kParamDuckAttack,     // ducking attack, ms
    kParamDuckRelease,    // ducking release, ms
    // after 1.1.0
    kParamEchoZero,       // 1: the first echo at 0 (after the pre-delay), not at the delay
    kParamDiffusionClears,  // 1: the first echoes blurred, the next ones clearer (0: the other way)
    kParamSwing,          // echoes at odd places of the grid late, % (50: none, 66: triplets, 75)
    kParamRise,           // 1: the echoes rise to the loudest, then nothing (0: they fall)
    kParamSteps,          // ping-pong: a sweep over this many echoes (kSteps; 0: 2, the classic ping-pong)
    kParamBounce,         // each interval x 2^-bounce, % (-100 .. 100; > 0: a bouncing ball)
    // outputs
    kParamMeterIn,        // input peak, dBFS
    kParamMeterWet,       // wet peak (after the ducking), dBFS
    kParamMeterOut,       // output peak, dBFS
    kParamTempoUsed,      // tempo of the delays with Sync: the host's, or Tempo, BPM
    kParamMeterDuck,      // cut of the delay by the ducking, dB (positive)
    kParamHostTempo,      // tempo given by the host, BPM (0: none; TEMPO is then locked)
    kParamCount
};

static const int kParamFirstOutput = kParamMeterIn;

struct SpectroliteRange { float min, max, def; };

static const SpectroliteRange kSpectroliteRanges[kParamCount] = {
    {   10.0f,  4000.0f,  1000.0f },   // range, ms
    {    0.0f,     1.0f,     0.0f },   // sync
    {    0.0f,     6.0f,     4.0f },   // beats: 4
    {    0.0f,     6.0f,     3.0f },   // grid: 1/16
    {   40.0f,   240.0f,   120.0f },   // tempo, BPM
    {    0.0f,     1.0f,     0.0f },   // smooth, octaves
    {    0.0f,  1000.0f,     0.0f },   // pre-delay, ms
    {    0.0f,     4.0f,     0.0f },   // pre-delay, beats
    {    0.0f,     1.0f,     0.0f },   // ping-pong
    {    0.0f,     1.0f,     0.0f },   // pan curve: off
    {   20.0f,  1000.0f,    20.0f },   // low cut, Hz (20 = off)
    { 1000.0f, 20000.0f, 20000.0f },   // high cut, Hz (20000 = off)
    {    0.0f,   200.0f,   100.0f },   // width, %
    {  -60.0f,     6.0f,     0.0f },   // dry, dB (-60 = off)
    {  -60.0f,     6.0f,    -6.0f },   // wet, dB (-60 = off)
    {    0.0f,     1.0f,     1.0f },   // link: on, the mix below
    {    0.0f,   100.0f,    40.0f },   // mix, %
    {  -24.0f,    12.0f,     0.0f },   // output, dB
    {    0.0f,     1.0f,     0.0f },   // bypass
    {    0.0f,    30.0f,     0.0f },   // duck, dB (0 = off)
    {  -60.0f,     0.0f,   -30.0f },   // duck threshold, dBFS
    {    1.0f,   200.0f,    10.0f },   // duck attack, ms
    {   50.0f,  3000.0f,   300.0f },   // duck release, ms
    {    0.0f,     1.0f,     0.0f },   // echo 0: off
    {    0.0f,     1.0f,     0.0f },   // diffusion clears: off (grows)
    {   50.0f,    75.0f,    50.0f },   // swing, % (50: none)
    {    0.0f,     1.0f,     0.0f },   // rise: off
    {    0.0f,     5.0f,     0.0f },   // steps: 2
    { -100.0f,   100.0f,     0.0f },   // bounce, % (0: none)
    {  -60.0f,     6.0f,   -60.0f },   // meter in
    {  -60.0f,     6.0f,   -60.0f },   // meter wet
    {  -60.0f,     6.0f,   -60.0f },   // meter out
    {    0.0f,   240.0f,   120.0f },   // tempo used
    {    0.0f,    30.0f,     0.0f },   // meter duck, dB
    {    0.0f,   999.0f,     0.0f },   // host tempo, BPM (0: none)
};

static const float kLowCutOff = 20.0f;       // low cut at its minimum: no filter
static const float kHighCutOff = 20000.0f;   // high cut at its maximum: no filter
static const float kLevelOff = -60.0f;       // dry and wet faders at their minimum: gain 0

// delay at the top of the curve with Sync, beats (quarter notes)
static const double kBeatRanges[] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 };
static const char* const kBeatNames[] = { "1/4", "1/2", "1", "2", "4", "8", "16" };
static const int kBeatCount = 7;
// ping-pong in steps: echoes per sweep (left to right and back)
static const int kSteps[] = { 2, 4, 6, 8, 12, 16 };
static const char* const kStepNames[] = { "2", "4", "6", "8", "12", "16" };
static const int kStepCount = 6;
// steps of the delays with Sync, beats (0: none)
static const double kGrids[] = { 0.0, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 };
static const char* const kGridNames[] = { "off", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
static const int kGridCount = 7;

static const double kMaxLength = 30.0;   // s, longest response
static const double kMaxPreDelay = 6.0;  // s: 4 beats at 40 BPM
// The response starts this much later, the dry signal too (latency 256 samples + this): where the
// delay is 0 over a band, part of the response comes before t = 0 (a constant phase there), and
// would be cut (the gain ripples by up to 20 dB); 5 ms leaves it under 0.1 dB.  Whole samples.
static const double kLookAhead = 0.005;  // s

static inline int lookAheadSamples(const double fs) { return static_cast<int>(std::lround(kLookAhead * fs)); }

// Parameters of the response: a change rebuilds it (if the settings change)
static inline bool isIRParam(const int i)
{
    return i == kParamRange || i == kParamSync || i == kParamBeats || i == kParamGrid || i == kParamTempo
        || i == kParamSmooth || i == kParamPingPong || i == kParamPanCurve || i == kParamEchoZero
        || i == kParamDiffusionClears || i == kParamSwing || i == kParamRise || i == kParamSteps
        || i == kParamBounce;
}

// States saved with the project: the A/B sets (written by the UI, ignored by the DSP) and the curves
enum { kStateAB = 0, kStateCurves, kStateCount };
static const char* const kStateKeys[kStateCount] = { "ab", "curves" };

namespace SpectroliteLaw {

// equal-power mix: wet = sin(pi/2 m), dry = cos(pi/2 m), exact at both ends
static inline float wetGain(const float percent)
{
    const float m = std::fmin(std::fmax(percent * 0.01f, 0.0f), 1.0f);
    return m >= 1.0f ? 1.0f : m <= 0.0f ? 0.0f : static_cast<float>(std::sin(0.5 * M_PI * m));
}

static inline float dryGain(const float percent)
{
    const float m = std::fmin(std::fmax(percent * 0.01f, 0.0f), 1.0f);
    return m >= 1.0f ? 0.0f : m <= 0.0f ? 1.0f : static_cast<float>(std::cos(0.5 * M_PI * m));
}

// level of a fader, dB -> gain (kLevelOff: 0)
static inline float levelGain(const float db)
{
    if (db <= kLevelOff)
        return 0.0f;
    return db == 0.0f ? 1.0f : std::pow(10.0f, db * 0.05f);
}

// gain -> level of a fader, dB (kLevelOff for 0)
static inline float levelDb(const float g)
{
    if (g <= 0.0f)
        return kLevelOff;
    return std::fmax(20.0f * std::log10(g), kLevelOff);
}

// linked: the levels of the faders for a mix, and the mix for a wet or a dry gain (at most 1)
static inline float mixWetDb(const float percent) { return levelDb(wetGain(percent)); }
static inline float mixDryDb(const float percent) { return levelDb(dryGain(percent)); }
static inline float mixOfWetGain(const float g)
{
    return static_cast<float>(200.0 / M_PI * std::asin(std::fmin(std::fmax(g, 0.0f), 1.0f)));
}
static inline float mixOfDryGain(const float g)
{
    return static_cast<float>(200.0 / M_PI * std::acos(std::fmin(std::fmax(g, 0.0f), 1.0f)));
}

// gains of the dry signal and of the delay: Mix when linked, the faders otherwise
static inline void mixGains(const float* const p, float& dry, float& wet)
{
    if (p[kParamLink] > 0.5f)
    {
        dry = dryGain(p[kParamMix]);
        wet = wetGain(p[kParamMix]);
    }
    else
    {
        dry = levelGain(p[kParamDry]);
        wet = levelGain(p[kParamWet]);
    }
}

static inline int choice(const float v, const int count)
{
    const int i = static_cast<int>(std::lround(v));
    return i < 0 ? 0 : i >= count ? count - 1 : i;
}

// tempo of the delays: the host's if it gives one (> 0), otherwise Tempo
static inline double tempo(const float* const p, const double hostBpm)
{
    return hostBpm > 0.0 ? hostBpm : p[kParamTempo];
}

// settings of the response
static inline spectrolite::Settings settings(const float* const p, const spectrolite::DelayCurves& curves,
                                             const double hostBpm, const double fs)
{
    spectrolite::Settings s;
    s.curves = curves;
    s.rangeMs = p[kParamRange];
    s.sync = p[kParamSync] > 0.5f;
    s.rangeBeats = kBeatRanges[choice(p[kParamBeats], kBeatCount)];
    s.gridBeats = kGrids[choice(p[kParamGrid], kGridCount)];
    s.bpm = s.sync ? tempo(p, hostBpm) : 120.0;   // without Sync the tempo plays no part
    s.smooth = p[kParamSmooth];
    s.maxLength = kMaxLength;
    s.fs = fs;
    s.pingPong = p[kParamPingPong] > 0.5f;
    s.panCurve = p[kParamPanCurve] > 0.5f;
    s.lookAhead = lookAheadSamples(fs) / fs;
    s.echoZero = p[kParamEchoZero] > 0.5f;
    s.diffusionClears = p[kParamDiffusionClears] > 0.5f;
    s.swing = 0.01 * p[kParamSwing];
    s.rise = p[kParamRise] > 0.5f;
    s.steps = kSteps[choice(p[kParamSteps], kStepCount)];
    s.bounce = 0.01 * p[kParamBounce];
    return s;
}

// pre-delay, s: PreDelay ms, or with Sync PreBeats rounded to the grid, at the tempo of the delays
// (the host's or Tempo); at most kMaxPreDelay
static inline double preDelay(const float* const p, const double hostBpm)
{
    double t = p[kParamPreDelay] * 1e-3;
    if (p[kParamSync] > 0.5f)
    {
        const double grid = kGrids[choice(p[kParamGrid], kGridCount)];
        double beats = p[kParamPreBeats];
        if (grid > 0.0)
            beats = std::round(beats / grid) * grid;
        t = beats * 60.0 / std::max(1.0, tempo(p, hostBpm));
    }
    return std::min(std::max(t, 0.0), kMaxPreDelay);
}

}   // namespace SpectroliteLaw

// ------------------------------------------------------------------------------------------------
// Ducking (after 1.0.0, as in Tinplate): the delay is lowered while the input plays.  Detector:
// peak max(|L|, |R|) of the dry signal as heard (delayed by the latency, like the delay); cut = as
// many dB as it goes over the threshold, at most the depth; smoothed in dB by a one-pole filter,
// attack when the cut grows, release when it shrinks.  Depth 0 and the cut back under 1e-3 dB: no
// gain applied at all (the output to the bit as without ducking).
namespace SpectroliteDuck {

static inline float targetDb(const float levelDb, const float thresholdDb, const float depthDb)
{
    return std::fmin(std::fmax(levelDb - thresholdDb, 0.0f), depthDb);
}

struct Ducker
{
    float depth = 0.0f, thresholdDb = -30.0f, threshold = 0.0316f;
    float attack = 0.0f, release = 0.0f;   // one-pole coefficients
    float cut = 0.0f;                      // dB, >= 0

    // no ramp: the cut is smoothed by the attack and release themselves
    void set(const float depthDb, const float thrDb, const float attackMs, const float releaseMs, const double fs)
    {
        depth = depthDb;
        thresholdDb = thrDb;
        threshold = std::pow(10.0f, thrDb * 0.05f);
        attack = static_cast<float>(std::exp(-1000.0 / (std::fmax(attackMs, 0.01f) * fs)));
        release = static_cast<float>(std::exp(-1000.0 / (std::fmax(releaseMs, 0.01f) * fs)));
    }

    bool active() const { return depth > 0.0f || cut > 0.0f; }

    // gain of the delay for a peak of the dry signal; follows the cut
    float gain(const float peak)
    {
        const float target = peak > threshold ? targetDb(8.6858896f * std::log(peak), thresholdDb, depth) : 0.0f;
        const float a = target > cut ? attack : release;
        cut = target + a * (cut - target);
        if (target == 0.0f && cut < 1e-3f)
            cut = 0.0f;
        return cut > 0.0f ? std::exp(-0.11512925f * cut) : 1.0f;
    }
};

}   // namespace SpectroliteDuck

static inline bool operator==(const spectrolite::Settings& a, const spectrolite::Settings& b)
{
    return a.curves == b.curves && a.rangeMs == b.rangeMs && a.sync == b.sync && a.rangeBeats == b.rangeBeats
        && a.gridBeats == b.gridBeats && a.bpm == b.bpm && a.smooth == b.smooth && a.maxLength == b.maxLength
        && a.fs == b.fs && a.pingPong == b.pingPong && a.panCurve == b.panCurve && a.lookAhead == b.lookAhead
        && a.echoZero == b.echoZero && a.diffusionClears == b.diffusionClears
        && a.swing == b.swing && a.rise == b.rise && a.steps == b.steps && a.bounce == b.bounce
        && a.forceExplicit == b.forceExplicit;
}

// ------------------------------------------------------------------------------------------------
// Factory presets: values of all the inputs (the bypass slot is ignored) and the curves.  Set from
// the listening renders of step 1 (tools/ecoute.sh) and from the laws, not all by ear.
// u of a frequency (Curve.hpp): 100 Hz 0.233, 200 Hz 0.333, 500 Hz 0.466, 1 kHz 0.566,
// 2 kHz 0.667, 5 kHz 0.799, 10 kHz 0.900.

static const int kPresetParamCount = kParamFirstOutput;

// the bypass is not part of a preset, nor of the A / B sets
static inline bool isPresetParam(const int i) { return i >= 0 && i < kPresetParamCount && i != kParamBypass; }

struct SpectrolitePreset {
    const char* name;
    float values[kPresetParamCount];
    const char* curves;   // DelayCurves::toString; curves left out at their default
};

struct SpectroliteSetting { int param; float value; };

// the defaults, then the given settings
template <size_t N>
static SpectrolitePreset makePreset(const char* name, const SpectroliteSetting (&settings)[N], const char* curves)
{
    SpectrolitePreset p;
    p.name = name;
    p.curves = curves;
    for (int i = 0; i < kPresetParamCount; ++i)
        p.values[i] = kSpectroliteRanges[i].def;
    for (size_t k = 0; k < N; ++k)
        p.values[settings[k].param] = settings[k].value;
    return p;
}

static const SpectroliteSetting kNone[] = { { kParamBypass, 0.0f } };

static const SpectrolitePreset kSpectrolitePresets[] = {
    makePreset("Default", kNone, ""),
    makePreset("Rain down", { { kParamMix, 45 } },
               "delay=0:0.6:0 1:0.1:0|feedback=0:0.5263:0 1:0.5263:0"),
    makePreset("Rise up", { { kParamMix, 45 } },
               "delay=0:0.1:0 1:0.6:0|feedback=0:0.5263:0 1:0.5263:0"),
    makePreset("Dispersion zap", { { kParamRange, 50 }, { kParamMix, 100 }, { kParamOutput, -5 } },
               "delay=0:0.8:0 0.6667:0:0 1:0:0|feedback=0:0:0 1:0:0"),
    makePreset("Laser", { { kParamRange, 200 }, { kParamMix, 60 }, { kParamOutput, -3 } },
               "delay=0:1:0.6 0.8:0:0 1:0:0|feedback=0:0.3:0 1:0.3:0"),
    makePreset("Tempo bands", { { kParamSync, 1 }, { kParamBeats, 2 }, { kParamSmooth, 0.15f }, { kParamMix, 45 } },
               "delay=0:0.25:0 0.466:0.25:0 0.476:0.5:0 0.667:0.5:0 0.677:0.75:0 1:0.75:0"
               "|feedback=0:0.58:0 1:0.58:0"),
    makePreset("Bass echo only", { { kParamRange, 1000 }, { kParamMix, 40 } },
               "delay=0:0.375:0 1:0.375:0|feedback=0:0.5263:0 1:0.5263:0"
               "|level=0:0.90909:0 0.333:0.90909:0 0.466:0:0 1:0:0"),
    makePreset("Long highs", { { kParamSmooth, 0.3f }, { kParamMix, 40 } },
               "delay=0:0.25:0 1:0.25:0|feedback=0:0.2:0 0.566:0.4:0 1:0.9:0|level=0:0.818:0 0.566:0.90909:0 1:0.90909:0"),
    makePreset("Send (100 % wet)", { { kParamLowCut, 60 }, { kParamMix, 100 } }, ""),
    // V2: diffusion and pan
    makePreset("Spectral reverb", { { kParamRange, 1000 }, { kParamLowCut, 80 }, { kParamMix, 35 } },
               "delay=0:0.12:0 1:0.07:0|feedback=0:0.9:0 1:0.84:0|diffusion=0:1:0 1:1:0"),
    makePreset("Dissolving echoes", { { kParamRange, 1000 }, { kParamMix, 40 } },
               "delay=0:0.375:0 1:0.375:0|feedback=0:0.6316:0 1:0.6316:0|diffusion=0:0.35:0 1:0.35:0"),
    makePreset("Clean bass, washed highs", { { kParamRange, 1000 }, { kParamMix, 40 } },
               "delay=0:0.3:0 1:0.3:0|feedback=0:0.5789:0 1:0.5789:0|diffusion=0:0:0 0.333:0:0 0.566:0.8:0 1:0.8:0"),
    makePreset("Spread spectrum", { { kParamRange, 1000 }, { kParamPanCurve, 1 }, { kParamMix, 45 } },
               "delay=0:0.5:0 1:0.25:0|feedback=0:0.5263:0 1:0.5263:0|pan=0:0.2:0 1:0.8:0"),
    makePreset("Ping-pong haze", { { kParamRange, 1000 }, { kParamPingPong, 1 }, { kParamMix, 40 } },
               "delay=0:0.3:0 1:0.3:0|feedback=0:0.6842:0 1:0.6842:0|diffusion=0:0.15:0 1:0.5:0"),
    makePreset("Ping-pong highs", { { kParamRange, 1000 }, { kParamPingPong, 1 }, { kParamPanCurve, 1 }, { kParamMix, 40 } },
               "delay=0:0.375:0 1:0.375:0|feedback=0:0.5789:0 1:0.5789:0|pan=0:0.5:0 0.333:0.5:0 0.566:0:0 1:0:0"),
    // after 1.0.0: ducking
    makePreset("Ducked echoes", { { kParamRange, 1000 }, { kParamMix, 45 }, { kParamDuck, 12 } },
               "delay=0:0.375:0 1:0.375:0|feedback=0:0.6316:0 1:0.6316:0"),
    // after 1.2.0: heard from under water (all wet, highs gone above 2 kHz, short dense blurred tail)
    makePreset("Underwater", { { kParamRange, 100 }, { kParamEchoZero, 1 }, { kParamHighCut, 1800 },
                               { kParamWidth, 60 }, { kParamMix, 100 }, { kParamOutput, -2 } },
               "delay=0:0.45:0 1:0.25:0|feedback=0:0.5:0 0.466:0.5:0 1:0.4:0"
               "|level=0:0.90909:0 0.466:0.90909:0 0.667:0.5455:0 0.799:0.1818:0 0.9:0:0 1:0:0|diffusion=0:0.75:0 1:0.75:0"),
};

static const int kSpectrolitePresetCount = sizeof(kSpectrolitePresets) / sizeof(kSpectrolitePresets[0]);

#endif
