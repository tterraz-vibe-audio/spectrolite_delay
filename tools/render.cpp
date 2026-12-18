/*
 * Spectrolite Delay - applies the delay to a WAV file outside the plugin (response DelayIR.hpp,
 * convolution Convolver.hpp, as the plugin does), or writes the impulse response.
 *
 *   render [options] in.wav out.wav      the file through the delay (tail included)
 *   render [options] -i out.wav          the impulse response (mono)
 * Options:
 *   -c CURVES     "delay=u:y:t ...|feedback=...|level=...|diffusion=...|pan=..." (Curve.hpp; one
 *                 argument, quoted; curves left out keep their default: delay 0.3, feedback 0.4,
 *                 level 0 dB, diffusion 0, pan centre)
 *   -r MS         Range, delay at y = 1 (default 1000)
 *   -b BPM        Sync on, at this tempo (Range then in beats: -B; steps: -g)
 *   -B BEATS      Range with Sync (default 4)
 *   -g BEATS      steps of the delay with Sync (default 0.25)
 *   -s OCTAVES    Smooth (default 0)
 *   -l SECONDS    maximum length (default 30)
 *   -m MIX        0 dry .. 1 wet, constant power (default 0.5)
 *   -R RATE       rate of the response with -i (default 48000)
 *   -p MS         pre-delay before all the echoes, whole samples (default 0)
 *   -P            ping-pong: input summed to mono, even echoes left, odd ones right
 *   -Z            echo 0: the first echo at 0 (after the pre-delay), the series one step earlier
 *   -C            diffusion the other way: the first echoes blurred, the next ones clearer
 *   -w SWING      0.5 .. 0.75: the echoes at odd places of the grid late (default 0.5: none)
 *   -U            rise: the echoes rising to the loudest, then nothing
 *   -k STEPS      with -P: a sweep over STEPS echoes (even; default 2, the classic ping-pong)
 *   -o BOUNCE     -1 .. 1: each interval x 2^-BOUNCE (default 0)
 *   -N            the pan curve used (otherwise ignored: centre; with -P the classic ping-pong;
 *                 with -P and the curve: even echoes at the pan, odd ones mirrored)
 *   -d DB         ducking depth (default 0: off), as the plugin (SpectroliteDuck, on the dry signal)
 *   -T DBFS       ducking threshold (default -30)
 *   -A MS         ducking attack (default 10)
 *   -E MS         ducking release (default 300)
 * With -i: a stereo file (left and right responses) when they differ (ping-pong, diffusion, pan).
 *   -a MS         look-ahead: the response later by MS (whole samples), the dry sound too (default 5,
 *                 as the plugin; with -i, the response keeps it)
 * Output: 32-bit float WAV, stereo (with -i: see above), latency removed.  Prints the time to build the
 * response, its length (natural and kept), the peak of the output.
 * Input: WAV PCM 16, 24, 32 bits or float 32, 64 bits, one or two channels.
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "Convolver.hpp"
#include "SpectroliteParams.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace spectrolite;

static uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
static unsigned u16(const uint8_t* p) { return p[0] | (p[1] << 8); }

// left and right channels (a mono file: both the same); false with a message if unreadable
static bool readWav(const char* const path, std::vector<float>& l, std::vector<float>& r, double& fs)
{
    FILE* const f = std::fopen(path, "rb");
    if (!f)
    {
        std::fprintf(stderr, "cannot open %s\n", path);
        return false;
    }
    std::vector<uint8_t> d;
    uint8_t buf[65536];
    size_t got;
    while ((got = std::fread(buf, 1, sizeof buf, f)) > 0)
        d.insert(d.end(), buf, buf + got);
    std::fclose(f);
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0)
    {
        std::fprintf(stderr, "%s: not a WAV file\n", path);
        return false;
    }
    unsigned format = 0, channels = 0, bits = 0, align = 0;
    const uint8_t* data = nullptr;
    size_t bytes = 0;
    for (size_t at = 12; at + 8 <= d.size();)
    {
        const uint8_t* const body = d.data() + at + 8;
        const size_t length = std::min<size_t>(u32(d.data() + at + 4), d.size() - at - 8);
        if (std::memcmp(d.data() + at, "fmt ", 4) == 0 && length >= 16)
        {
            format = u16(body);
            channels = u16(body + 2);
            fs = u32(body + 4);
            align = u16(body + 12);
            bits = u16(body + 14);
            if (format == 0xFFFE && length >= 26)
                format = u16(body + 24);
        }
        else if (std::memcmp(d.data() + at, "data", 4) == 0)
        {
            data = body;
            bytes = length;
            break;
        }
        at += 8 + length + (length & 1);
    }
    const bool pcm = format == 1 && (bits == 16 || bits == 24 || bits == 32);
    const bool real = format == 3 && (bits == 32 || bits == 64);
    if (data == nullptr || channels < 1 || channels > 2 || (!pcm && !real) || align != channels * bits / 8)
    {
        std::fprintf(stderr, "%s: unsupported WAV format\n", path);
        return false;
    }
    const size_t frames = bytes / align, w = bits / 8;
    l.resize(frames);
    r.resize(frames);
    for (size_t i = 0; i < frames; ++i)
        for (unsigned c = 0; c < 2; ++c)
        {
            const uint8_t* const p = data + i * align + (c < channels ? c : 0) * w;
            double v;
            if (real && bits == 32)
            {
                float x;
                std::memcpy(&x, p, 4);
                v = x;
            }
            else if (real)
                std::memcpy(&v, p, 8);
            else if (bits == 16)
                v = static_cast<int16_t>(u16(p)) / 32768.0;
            else if (bits == 24)
                v = static_cast<int32_t>((p[0] << 8) | (p[1] << 16) | (static_cast<uint32_t>(p[2]) << 24)) / 2147483648.0;
            else
                v = static_cast<int32_t>(u32(p)) / 2147483648.0;
            (c ? r : l)[i] = static_cast<float>(v);
        }
    return true;
}

static bool writeWav(const char* const path, const std::vector<float>& x, const unsigned rate, const unsigned channels)
{
    FILE* const f = std::fopen(path, "wb");
    if (!f)
        return false;
    const uint32_t data = static_cast<uint32_t>(x.size() * 4);
    auto w32 = [f](uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8),
                                 (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; std::fwrite(b, 1, 4, f); };
    auto w16 = [f](unsigned v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) };
                                 std::fwrite(b, 1, 2, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + data); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); w32(16); w16(3); w16(channels); w32(rate);
    w32(rate * 4 * channels); w16(4 * channels); w16(32);
    std::fwrite("data", 1, 4, f); w32(data);
    for (const float v : x)
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        w32(b);
    }
    return std::fclose(f) == 0;
}

static void usage()
{
    std::fprintf(stderr, "usage: render [-c CURVES] [-r MS] [-b BPM] [-B BEATS] [-g BEATS] [-s OCT] [-l S]"
                         " [-m MIX] [-R RATE] [-p MS] [-P] [-N] [-a MS] [-d DB] [-T DBFS] [-A MS] [-E MS]"
                         " (in.wav out.wav | -i out.wav)\n");
}

int main(int argc, char** argv)
{
    Settings s;
    double mix = 0.5, aheadMs = 1e3 * kLookAhead, preMs = 0.0;
    float duckDb = 0.0f, duckThr = -30.0f, duckAtt = 10.0f, duckRel = 300.0f;
    bool impulse = false;
    std::vector<const char*> files;
    for (int a = 1; a < argc; ++a)
    {
        const std::string o = argv[a];
        const bool hasValue = o.size() == 2 && o[0] == '-' && o != "-i" && o != "-P" && o != "-N" && o != "-Z" && o != "-C" && o != "-U"
                              && a + 1 < argc;
        if (o == "-i")
            impulse = true;
        else if (o == "-P")
            s.pingPong = true;
        else if (o == "-Z")
            s.echoZero = true;
        else if (o == "-C")
            s.diffusionClears = true;
        else if (o == "-U")
            s.rise = true;
        else if (o == "-N")
            s.panCurve = true;
        else if (!hasValue && o[0] == '-')
        {
            usage();
            return 1;
        }
        else if (!hasValue)
            files.push_back(argv[a]);
        else
        {
            const char* const v = argv[++a];
            switch (o[1])
            {
            case 'c':
                if (!s.curves.fromString(v))
                {
                    std::fprintf(stderr, "invalid curves: %s\n", v);
                    return 1;
                }
                break;
            case 'r': s.rangeMs = std::atof(v); break;
            case 'b': s.sync = true; s.bpm = std::atof(v); break;
            case 'B': s.rangeBeats = std::atof(v); break;
            case 'g': s.gridBeats = std::atof(v); break;
            case 's': s.smooth = std::atof(v); break;
            case 'l': s.maxLength = std::atof(v); break;
            case 'm': mix = std::min(1.0, std::max(0.0, std::atof(v))); break;
            case 'R': s.fs = std::atof(v); break;
            case 'p': preMs = std::max(0.0, std::atof(v)); break;
            case 'a': aheadMs = std::max(0.0, std::atof(v)); break;
            case 'd': duckDb = static_cast<float>(std::atof(v)); break;
            case 'w': s.swing = std::atof(v); break;
            case 'k': s.steps = std::atoi(v); break;
            case 'o': s.bounce = std::atof(v); break;
            case 'T': duckThr = static_cast<float>(std::atof(v)); break;
            case 'A': duckAtt = static_cast<float>(std::atof(v)); break;
            case 'E': duckRel = static_cast<float>(std::atof(v)); break;
            default: usage(); return 1;
            }
        }
    }
    if (files.size() != (impulse ? 1u : 2u))
    {
        usage();
        return 1;
    }
    std::vector<float> inL, inR;
    if (!impulse && !readWav(files[0], inL, inR, s.fs))
        return 1;

    const int ahead = static_cast<int>(std::lround(aheadMs * 1e-3 * s.fs));
    s.lookAhead = ahead / s.fs;
    const auto t0 = std::chrono::steady_clock::now();
    const Response resp = build(s);
    const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("response: built in %.0f ms, natural length %.2f s, kept %.2f s%s\n", dt * 1e3, resp.len.natural,
                resp.h.size() / s.fs, resp.len.fadeStart >= 0.0 ? " (faded out)" : "");
    if (impulse && !resp.h2.empty())
    {
        std::vector<float> st(2 * resp.h.size());
        for (size_t i = 0; i < resp.h.size(); ++i)
        {
            st[2 * i] = resp.h[i];
            st[2 * i + 1] = resp.h2[i];
        }
        return writeWav(files[0], st, static_cast<unsigned>(s.fs), 2) ? 0 : 1;
    }
    if (impulse)
        return writeWav(files[0], resp.h, static_cast<unsigned>(s.fs), 1) ? 0 : 1;

    using namespace SpectroliteConv;
    Setups setups(kHeadBlock, tailBlock(s.fs));
    Engine eng;
    const int n = static_cast<int>(resp.h.size());
    eng.configure(&setups, n);
    const float* h[2][2] = { { resp.h.data(), nullptr }, { nullptr, (resp.h2.empty() ? resp.h : resp.h2).data() } };
    eng.setNow(new IRSet(setups, h, n));
    const int lat = eng.latency() + ahead;   // the dry sound delayed by the look-ahead too
    const int pre = static_cast<int>(std::lround(preMs * 1e-3 * s.fs));
    const size_t total = inL.size() + n + lat + pre;
    inL.resize(total, 0.0f);
    inR.resize(total, 0.0f);
    // input of the convolution: the pre-delay, and with ping-pong the mono sum on both inputs
    std::vector<float> cL(total, 0.0f), cR(total, 0.0f);
    for (size_t i = pre; i < total; ++i)
    {
        cL[i] = s.pingPong ? 0.5f * (inL[i - pre] + inR[i - pre]) : inL[i - pre];
        cR[i] = s.pingPong ? cL[i] : inR[i - pre];
    }
    std::vector<float> wL(total), wR(total), dL(total), dR(total);
    const int block = 512;
    for (size_t at = 0; at < total; at += block)
    {
        const int k = static_cast<int>(std::min<size_t>(block, total - at));
        const float* in[2] = { cL.data() + at, cR.data() + at };
        float* wet[2] = { wL.data() + at, wR.data() + at };
        float* dry[2] = { dL.data() + at, dR.data() + at };
        eng.process(in, wet, dry, k);
        std::memcpy(dL.data() + at, inL.data() + at, sizeof(float) * k);   // the dry sound, not pre-delayed
        std::memcpy(dR.data() + at, inR.data() + at, sizeof(float) * k);
    }
    const float gd = static_cast<float>(std::cos(0.5 * M_PI * mix)), gw = static_cast<float>(std::sin(0.5 * M_PI * mix));
    std::vector<float> out(2 * (total - lat));
    float peak = 0.0f;
    SpectroliteDuck::Ducker duck;
    duck.set(duckDb, duckThr, duckAtt, duckRel, s.fs);
    for (size_t i = 0; i + lat < total; ++i)
    {
        const float g = duck.active() ? duck.gain(std::max(std::fabs(dL[i]), std::fabs(dR[i]))) : 1.0f;
        out[2 * i] = gd * dL[i] + g * gw * wL[i + lat];
        out[2 * i + 1] = gd * dR[i] + g * gw * wR[i + lat];
        peak = std::max(peak, std::max(std::fabs(out[2 * i]), std::fabs(out[2 * i + 1])));
    }
    std::printf("output: %.2f s, peak %.1f dBFS\n", (total - lat) / s.fs, 20.0 * std::log10(std::max(peak, 1e-9f)));
    return writeWav(files[1], out, static_cast<unsigned>(s.fs), 2) ? 0 : 1;
}
