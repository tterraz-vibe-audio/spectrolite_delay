/*
 * Spectrolite Delay - tests of the curves (Curve.hpp), of the response (DelayIR.hpp) and of its
 * convolution (Convolver.hpp).
 *
 *   ./build/test_ir [--bench]
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "Convolver.hpp"
#include "DelayIR.hpp"
#include "SpectroliteParams.hpp"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>

using namespace spectrolite;

static int gFailures = 0, gChecks = 0;

static void check(const bool ok, const char* const what, const double got = 0.0, const double want = 0.0)
{
    ++gChecks;
    if (!ok)
    {
        ++gFailures;
        std::printf("FAILED: %s (got %.9g, want %.9g)\n", what, got, want);
    }
}

static void near(const double got, const double want, const double tol, const char* const what)
{
    check(std::fabs(got - want) <= tol, what, got, want);
}

static Curve flat(const float y) { return Curve(y); }

static Curve line(const float y0, const float y1)
{
    Curve c;
    c.y[0] = y0;
    c.y[1] = y1;
    return c;
}

static Settings basic(const double tauSeconds, const double g, const double fs = 48000.0)
{
    Settings s;
    s.fs = fs;
    s.rangeMs = 1000.0;
    s.curves.c[kCurveDelay] = flat(static_cast<float>(tauSeconds));
    s.curves.c[kCurveFeedback] = flat(static_cast<float>(g / kMaxFeedback));
    s.curves.c[kCurveLevel] = flat(kLevelUnity);
    return s;
}

static bool finite(const std::vector<float>& h)
{
    for (const float v : h)
        if (!std::isfinite(v))
            return false;
    return true;
}

static double energy(const std::vector<float>& h, const size_t from, const size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < std::min(to, h.size()); ++i)
        e += static_cast<double>(h[i]) * h[i];
    return e;
}

// spectrum of h at f (direct sum)
static std::complex<double> spectrum(const std::vector<float>& h, const double f, const double fs)
{
    std::complex<double> x = 0.0;
    const std::complex<double> w = std::polar(1.0, -2.0 * M_PI * f / fs);
    std::complex<double> z = 1.0;
    for (size_t n = 0; n < h.size(); ++n)
    {
        x += static_cast<double>(h[n]) * z;
        z *= w;
        if ((n & 1023) == 1023)
            z /= std::abs(z);
    }
    return x;
}

// group delay of h at f, s
static double groupDelay(const std::vector<float>& h, const double f, const double fs, const double df)
{
    const std::complex<double> a = spectrum(h, f - df, fs), b = spectrum(h, f + df, fs);
    return -std::arg(b / a) / (2.0 * M_PI * 2.0 * df);
}

static void testCurves()
{
    Curve c(0.5f);
    check(c.insert(0.3f, 0.9f) == 1, "insert");
    c.t[0] = 0.4f;
    check(c.insert(0.3005f, 0.1f) == -1, "insert too close refused");
    const std::string text = c.toString();
    Curve d;
    check(d.fromString(text.c_str()) && d == c, "curve text read back to the bit");
    check(!d.fromString("0:0.5"), "invalid curve refused");
    near(c.at(0.3), 0.9, 1e-7, "value at a point");
    near(levelOf(kLevelUnity), 1.0, 1e-6, "0 dB at y = 10/11");
    near(levelOf(1.0), std::pow(10.0, 6.0 / 20.0), 1e-9, "+6 dB at y = 1");
    check(levelOf(0.0) == 0.0, "silence at y = 0");
    near(freqOfU(0.5), std::sqrt(20.0 * 20000.0), 1e-9, "log scale");
    DelayCurves a;
    a.c[kCurveDelay] = c;
    DelayCurves b;
    check(b.fromString(a.toString().c_str()) && a == b, "curves text read back");
    check(b.fromString("level=0:0.2:0 1:0.4:0") && b.c[kCurveDelay] == DelayCurves().c[kCurveDelay]
              && b.c[kCurveLevel].y[1] == 0.4f, "curve left out at its default");
    check(!b.fromString("delay=bad") && b == DelayCurves(), "invalid curves: defaults");
    // the curves of the first version (no diffusion, no pan): diffusion 0, pan centre
    check(b.fromString("delay=0:0.6:0 1:0.1:0|feedback=0:0.5:0 1:0.5:0|level=0:0.9:0 1:0.9:0")
              && b.c[kCurveDiffusion] == Curve(0.0f) && b.c[kCurvePan] == Curve(0.5f),
          "first version: diffusion 0, pan centre");
    a.c[kCurveDiffusion] = line(0.0f, 0.7f);
    a.c[kCurvePan] = line(0.2f, 0.9f);
    check(b.fromString(a.toString().c_str()) && a == b, "diffusion and pan read back");
    near(panOf(0.5), 0.0, 0.0, "pan centre at y = 0.5");
    near(panOf(0.0), -1.0, 0.0, "pan left at y = 0");
}

static void testPureDelay()
{
    const Response r = build(basic(0.1, 0.0));
    check(finite(r.h), "pure delay finite");
    near(r.h[4800], 1.0, 2e-3, "pure delay: echo at 100 ms");
    near(energy(r.h, 0, r.h.size()) - r.h[4800] * static_cast<double>(r.h[4800]), 0.0, 1e-5,
         "pure delay: nothing else");
    near(r.len.length, 0.1 + 0.05 + 0.002, 1e-7, "pure delay: length");
}

static void testIdentity()
{
    const Response r = build(basic(0.0, 0.0));
    near(r.h[0], 1.0, 1e-5, "identity: h[0] = 1");
    near(energy(r.h, 1, r.h.size()), 0.0, 1e-9, "identity: nothing else");
}

static void testEchoes()
{
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Settings s = basic(0.0, 0.5, fs);
        s.rangeMs = 800.0;
        s.curves.c[kCurveDelay] = flat(0.125f);   // 100 ms: whole samples at the three rates
        const Response r = build(s);
        check(finite(r.h), "echoes finite");
        const double d = std::round(0.1 * fs);
        for (int n = 0; n < 12; ++n)
            near(r.h[static_cast<size_t>((n + 1) * d)], std::pow(0.5, n), 1e-4, "echo n at a g^n");
        near(energy(r.h, 0, static_cast<size_t>(d) - 10), 0.0, 1e-10, "echoes: nothing before the first");
        // last echo above -90 dB: 0.5^n >= 10^-4.5 -> n = 14, at 15 x 0.1 s
        near(r.len.natural, 15 * 0.1 * 1.02 + 0.05, 1e-9, "echoes: natural length");
    }
}

static void testLevelAndFeedbackCurves()
{
    // level -12 dB, feedback 0.3: echo n at 10^(-12/20) 0.3^n
    Settings s = basic(0.0, 0.3);
    s.curves.c[kCurveDelay] = flat(0.0625f);
    s.curves.c[kCurveLevel] = flat(static_cast<float>(48.0 / 66.0));
    const Response r = build(s);
    for (int n = 0; n < 6; ++n)
        near(r.h[static_cast<size_t>((n + 1) * 3000)], std::pow(10.0, -12.0 / 20.0) * std::pow(0.3, n), 1e-4,
             "level and feedback of echo n");
}

static void testGroupDelay()
{
    // delay from 300 ms (20 Hz) to 20 ms (20 kHz), curved; no feedback
    Settings s = basic(0.0, 0.0);
    s.curves.c[kCurveDelay] = line(0.3f, 0.02f);
    s.curves.c[kCurveDelay].t[0] = 0.5f;
    const Response r = build(s);
    check(finite(r.h), "chirp finite");
    const Profiles p = profiles(s);
    double worst = 0.0;
    for (const double f : { 50.0, 100.0, 300.0, 1000.0, 3000.0, 8000.0, 15000.0 })
    {
        const double want = Profiles::at(p.tau, uOfFreq(f));
        const double got = groupDelay(r.h, f, s.fs, 0.25);
        worst = std::max(worst, std::fabs(got - want));
        near(got, want, 1e-4, "group delay of the chirp");
        near(std::abs(spectrum(r.h, f, s.fs)), 1.0, 1e-3, "chirp: unit gain");
    }
    std::printf("  chirp: worst group delay error %.3g ms\n", worst * 1e3);
    // with feedback 0.5: second echo at twice the delay
    s.curves.c[kCurveFeedback] = flat(static_cast<float>(0.5 / kMaxFeedback));
    const Response e = build(s);
    check(finite(e.h), "feedback chirp finite");
}

static void testSync()
{
    Settings s = basic(0.0, 0.0);
    s.sync = true;
    s.bpm = 120.0;
    s.rangeBeats = 4.0;
    s.gridBeats = 0.25;
    near(delaySeconds(s, 1.1 / 4.0), 0.5, 1e-12, "sync: 1.1 beat rounded to 1 beat");
    near(delaySeconds(s, 0.3 / 4.0), 0.125, 1e-12, "sync: 0.3 beat rounded to 1/4 beat");
    s.curves.c[kCurveDelay] = flat(static_cast<float>(0.76 / 4.0));   // 3/4 beat: 375 ms
    const Response r = build(s);
    near(r.h[18000], 1.0, 1e-4, "sync: echo at 3/4 beat");
}

static void testLevelMinimumPhase()
{
    // 0 dB up to 1 kHz, -60 dB above (steep); echo at 50 ms
    Settings s = basic(0.05, 0.0);
    Curve& lv = s.curves.c[kCurveLevel];
    lv.y[0] = lv.y[1] = kLevelUnity;
    lv.insert(static_cast<float>(uOfFreq(1000.0)), kLevelUnity);
    lv.insert(static_cast<float>(uOfFreq(1000.0)) + 0.01f, 0.0f);
    lv.y[lv.count - 1] = 0.0f;
    const Response r = build(s);
    check(finite(r.h), "low-pass echo finite");
    const double total = energy(r.h, 0, r.h.size());
    const double before = energy(r.h, 0, 2400 - 48);
    check(before < 1e-6 * total, "low-pass echo: nothing before it (minimum phase)", before / total, 1e-6);
    near(std::abs(spectrum(r.h, 200.0, s.fs)), 1.0, 1e-2, "low-pass echo: pass band");
    check(std::abs(spectrum(r.h, 5000.0, s.fs)) < 2e-3, "low-pass echo: stop band",
          std::abs(spectrum(r.h, 5000.0, s.fs)), 2e-3);
    // smoothing keeps it right
    s.smooth = 0.5;
    const Response m = build(s);
    near(std::abs(spectrum(m.h, 100.0, s.fs)), 1.0, 1e-2, "smoothed low-pass: pass band");
}

static void testCutShort()
{
    // 1 s, feedback 0.95: about 175 echoes above -90 dB, cut at 30 s
    Settings s = basic(0.0, 0.95);
    s.curves.c[kCurveDelay] = flat(0.5f);
    s.rangeMs = 2000.0;
    const Response r = build(s);
    check(finite(r.h), "cut short finite");
    check(r.len.fadeStart > 0.0 && r.len.natural > 30.0, "cut short: faded", r.len.natural, 30.0);
    near(static_cast<double>(r.h.size()), 30.0 * s.fs, 1.0, "cut short: 30 s");
    for (int n = 0; n < 20; ++n)
        near(r.h[static_cast<size_t>((n + 1) * s.fs)], std::pow(0.95, n), 1e-4, "cut short: echo n before the fade");
    // nothing wrapped around before the first echo, almost nothing at the end
    const double e = energy(r.h, 0, r.h.size());
    check(energy(r.h, 0, static_cast<size_t>(0.99 * s.fs)) < 1e-12 * e, "cut short: nothing wrapped around");
    const double last = r.h[static_cast<size_t>(29 * s.fs)];
    const double want = std::pow(0.95, 28) * std::pow(10.0, -80.0 / 20.0 * (29.0 - 26.0) / 4.0);
    near(last, want, 1e-3 * want + 1e-9, "cut short: echo in the fade");
}

static void testPingPong()
{
    // echo n at (n + 1) 100 ms, 0.5^n: even ones in h, odd ones in h2; h + h2 = the response
    Settings s = basic(0.0, 0.5);
    s.rangeMs = 800.0;
    s.curves.c[kCurveDelay] = flat(0.125f);
    const Response one = build(s);
    s.pingPong = true;
    const Response pp = build(s);
    check(pp.h.size() == one.h.size() && pp.h2.size() == one.h.size(), "ping-pong: two responses, same length");
    check(one.h2.empty(), "no ping-pong: one response");
    for (int n = 0; n < 10; ++n)
    {
        const size_t at = static_cast<size_t>((n + 1) * 4800);
        near((n % 2 == 0 ? pp.h : pp.h2)[at], std::pow(0.5, n), 1e-4, "ping-pong: echo n on its side");
        near((n % 2 == 0 ? pp.h2 : pp.h)[at], 0.0, 1e-4, "ping-pong: nothing on the other side");
    }
    double worst = 0.0;
    for (size_t i = 0; i < one.h.size(); ++i)
        worst = std::max(worst, std::fabs(static_cast<double>(pp.h[i]) + pp.h2[i] - one.h[i]));
    check(worst < 1e-5, "ping-pong: the two sides sum to the response", worst, 1e-5);
    // cut short (feedback 0.95, 1 s, a chirp, a level curve): the sides still sum to the response
    Settings c = basic(0.0, 0.95);
    c.rangeMs = 2000.0;
    c.curves.c[kCurveDelay] = line(0.5f, 0.3f);
    c.curves.c[kCurveLevel] = line(kLevelUnity, 0.8f);
    const Response cOne = build(c);
    c.pingPong = true;
    const Response cPp = build(c);
    check(cOne.len.fadeStart > 0.0 && finite(cPp.h) && finite(cPp.h2), "ping-pong cut short: faded, finite");
    worst = 0.0;
    double peak = 0.0;
    for (size_t i = 0; i < cOne.h.size(); ++i)
    {
        worst = std::max(worst, std::fabs(static_cast<double>(cPp.h[i]) + cPp.h2[i] - cOne.h[i]));
        peak = std::max(peak, std::fabs(static_cast<double>(cOne.h[i])));
    }
    check(worst < 1e-5 * peak, "ping-pong cut short: the sides sum to the response", worst / peak, 1e-5);
    // one side starts at the first echo, the other at the second (600 ms at 20 kHz: 1.2 s); the
    // chirp spreads a little before each echo (-56 dB of energy on both sides)
    const double early = energy(cPp.h2, 0, static_cast<size_t>(1.15 * c.fs)) / energy(cPp.h2, 0, cPp.h2.size());
    check(early < 1e-5, "ping-pong cut short: nothing odd before the second echo", early, 1e-5);
}

static void testZeroDelayBand()
{
    // Dispersion zap: 40 ms at 20 Hz down to 0 at 2 kHz, 0 above, no feedback.  Without
    // look-ahead the band above 2 kHz has a constant phase, half of its response before t = 0 is
    // cut and the gain ripples (-21 to +6 dB); with 5 ms, a unit gain and the delays of the curve
    Settings s = basic(0.0, 0.0);
    s.rangeMs = 50.0;
    s.curves.c[kCurveDelay] = line(0.8f, 0.0f);
    s.curves.c[kCurveDelay].insert(0.6667f, 0.0f);
    double worst[2] = { 0.0, 0.0 };
    for (int ahead = 0; ahead < 2; ++ahead)
    {
        s.lookAhead = ahead ? 240.0 / s.fs : 0.0;
        const Response r = build(s);
        check(finite(r.h), "zero delay band finite");
        for (double f = 25.0; f < 18000.0; f *= 1.07)
            worst[ahead] = std::max(worst[ahead], std::fabs(20.0 * std::log10(std::abs(spectrum(r.h, f, s.fs)))));
        if (ahead)
        {
            const Profiles p = profiles(s);
            for (const double f : { 50.0, 200.0, 800.0 })
                near(groupDelay(r.h, f, s.fs, 0.25) - s.lookAhead, Profiles::at(p.tau, uOfFreq(f)), 2e-4,
                     "zero delay band: delays of the curve");
        }
    }
    check(worst[0] > 10.0, "zero delay band without look-ahead: the ripple (known)", worst[0], 10.0);
    check(worst[1] < 0.1, "zero delay band with 5 ms: unit gain (dB)", worst[1], 0.1);
    std::printf("  zero delay band: gain error %.3g dB without look-ahead, %.3g dB with 5 ms\n", worst[0], worst[1]);
}

static void testEchoZero()
{
    // the series one step earlier: echo n at n 100 ms, 0.5^n, the first at 0
    Settings s = basic(0.0, 0.5);
    s.rangeMs = 800.0;
    s.curves.c[kCurveDelay] = flat(0.125f);
    s.echoZero = true;
    const Response r = build(s);
    check(finite(r.h), "echo 0: finite");
    for (int n = 0; n < 12; ++n)
        near(r.h[static_cast<size_t>(n * 4800)], std::pow(0.5, n), 1e-4, "echo 0: echo n at n tau, a g^n");
    near(energy(r.h, 1, 4790), 0.0, 1e-10, "echo 0: nothing between echoes 0 and 1");
    near(r.len.natural, 14 * 0.1 * 1.02 + 0.05, 1e-9, "echo 0: natural length one delay shorter");
    // a level curve: echo 0 is the input through the level filter (minimum phase), at t = 0
    Settings lp = basic(0.1, 0.0);
    lp.curves.c[kCurveLevel] = line(kLevelUnity, 0.3f);
    lp.echoZero = true;
    const Response l = build(lp);
    lp.echoZero = false;
    const Response l1 = build(lp);
    double worst = 0.0;
    const size_t m = std::min(l.h.size(), l1.h.size() - 4800) - 480;   // before the end fades (10 ms)
    for (size_t i = 0; i < m; ++i)
        worst = std::max(worst, std::fabs(static_cast<double>(l.h[i]) - l1.h[i + 4800]));
    check(worst < 1e-5, "echo 0: the response 100 ms earlier", worst, 1e-5);
    // ping-pong: echo 0 on the left, echo 1 on the right
    s.pingPong = true;
    const Response pp = build(s);
    for (int n = 0; n < 10; ++n)
    {
        const size_t at = static_cast<size_t>(n * 4800);
        near((n % 2 == 0 ? pp.h : pp.h2)[at], std::pow(0.5, n), 1e-4, "echo 0, ping-pong: echo n on its side");
        near((n % 2 == 0 ? pp.h2 : pp.h)[at], 0.0, 1e-4, "echo 0, ping-pong: nothing on the other side");
    }
    // cut short: each echo faded at its own time, n tau
    Settings c = basic(0.0, 0.95);
    c.curves.c[kCurveDelay] = flat(0.5f);
    c.rangeMs = 2000.0;
    c.echoZero = true;
    const Response cr = build(c);
    check(finite(cr.h) && cr.len.fadeStart > 0.0, "echo 0 cut short: finite, faded");
    for (int n = 0; n < 20; ++n)
        near(cr.h[static_cast<size_t>(n * c.fs)], std::pow(0.95, n), 1e-4, "echo 0 cut short: echo n before the fade");
    const double last = cr.h[static_cast<size_t>(29 * c.fs)];
    const double want = std::pow(0.95, 29) * std::pow(10.0, -80.0 / 20.0 * (29.0 - 26.0) / 4.0);
    near(last, want, 1e-3 * want + 1e-9, "echo 0 cut short: echo in the fade");
    // diffusion: two finite responses, echo 0 kept clean in part (r^1)
    Settings d = basic(0.0, 0.5);
    d.rangeMs = 800.0;
    d.curves.c[kCurveDelay] = flat(0.125f);
    d.curves.c[kCurveDiffusion] = flat(0.5f);
    d.echoZero = true;
    const Response dr = build(d);
    check(dr.h2.size() == dr.h.size() && finite(dr.h) && finite(dr.h2), "echo 0, diffusion: two finite responses");
}

// the closed forms against the echoes summed one by one (Pattern::explicitSum)
static void sameAsExplicit(Settings s, const char* const what, const double tol = 2e-5)
{
    s.forceExplicit = false;
    const Response c = build(s);
    s.forceExplicit = true;
    const Response e = build(s);
    double worst = 0.0, peak = 0.0;
    bool same = c.h.size() == e.h.size() && c.h2.size() == e.h2.size();
    for (size_t i = 0; same && i < c.h.size(); ++i)
    {
        worst = std::max(worst, std::fabs(static_cast<double>(c.h[i]) - e.h[i]));
        peak = std::max(peak, std::fabs(static_cast<double>(c.h[i])));
        if (!c.h2.empty())
            worst = std::max(worst, std::fabs(static_cast<double>(c.h2[i]) - e.h2[i]));
    }
    check(same && finite(c.h) && finite(c.h2) && worst <= tol * peak, what, peak > 0.0 ? worst / peak : worst, tol);
}

static Settings chirpy()
{
    // Rain down with a level curve and feedback falling to 0 in the highs
    Settings s = basic(0.0, 0.5);
    s.curves.c[kCurveDelay] = line(0.6f, 0.1f);
    s.curves.c[kCurveFeedback] = line(0.6f, 0.0f);
    s.curves.c[kCurveLevel] = line(kLevelUnity, 0.7f);
    return s;
}

static void testSwing()
{
    // 100 ms, feedback 50 %, swing 60 %: the echoes at odd places 20 ms late
    Settings s = basic(0.0, 0.5);
    s.rangeMs = 800.0;
    s.curves.c[kCurveDelay] = flat(0.125f);
    s.swing = 0.6;
    const Response r = build(s);
    for (int n = 0; n < 8; ++n)
    {
        const int k = n + 1;
        const size_t at = static_cast<size_t>(k * 4800 + (k & 1 ? 960 : 0));
        near(r.h[at], std::pow(0.5, n), 1e-4, "swing: echo n at its place");
    }
    s.echoZero = true;
    const Response z = build(s);
    near(z.h[0], 1.0, 1e-4, "swing, echo 0: on the beat");
    near(z.h[4800 + 960], 0.5, 1e-4, "swing, echo 0: echo 1 late");
    Settings c = chirpy();
    c.swing = 0.66;
    sameAsExplicit(c, "swing: closed form = echoes one by one");
    c.pingPong = true;
    c.echoZero = true;
    sameAsExplicit(c, "swing, ping-pong, echo 0: closed form = echoes one by one");
    c.curves.c[kCurveDiffusion] = flat(0.4f);
    sameAsExplicit(c, "swing, diffusion: closed form = echoes one by one");
}

static void testRise()
{
    // 100 ms, feedback 50 %: 10 echoes (down to -60 dB), rising to the last, at 1 s
    Settings s = basic(0.0, 0.5);
    s.rangeMs = 800.0;
    s.curves.c[kCurveDelay] = flat(0.125f);
    s.rise = true;
    const Response r = build(s);
    check(finite(r.h), "rise: finite");
    for (int n = 0; n < 10; ++n)
        near(r.h[static_cast<size_t>((n + 1) * 4800)], std::pow(0.5, 9 - n), 1e-4, "rise: echo n at g^(N - 1 - n)");
    near(energy(r.h, 48000 + 10, r.h.size()), 0.0, 1e-10, "rise: nothing after the loudest");
    // long: cut to fit before the fade (feedback 95 %, 1 s: 25 echoes, the loudest at 25 s)
    Settings l = basic(0.0, 0.95);
    l.curves.c[kCurveDelay] = flat(0.5f);
    l.rangeMs = 2000.0;
    l.rise = true;
    const Response lr = build(l);
    check(finite(lr.h) && lr.h.size() <= static_cast<size_t>(30.0 * l.fs) + 1, "rise long: within 30 s");
    near(lr.h[static_cast<size_t>(25 * l.fs)], 1.0, 1e-4, "rise long: the loudest at 25 s");
    near(lr.h[static_cast<size_t>(24 * l.fs)], 0.95, 1e-4, "rise long: the one before");
    // closed forms against the echoes one by one
    Settings c = chirpy();
    c.rise = true;
    sameAsExplicit(c, "rise: closed form = echoes one by one");
    c.echoZero = true;
    c.swing = 0.6;
    c.pingPong = true;
    c.steps = 4;
    sameAsExplicit(c, "rise, echo 0, swing, steps 4: closed form = echoes one by one");
    c.curves.c[kCurveDiffusion] = line(0.2f, 0.8f);
    sameAsExplicit(c, "rise, diffusion growing: closed form = echoes one by one");
    c.diffusionClears = true;
    sameAsExplicit(c, "rise, diffusion clearing: closed form = echoes one by one");
}

static void testSteps()
{
    // 100 ms, feedback 50 %, ping-pong in 4 steps: left, centre, right, centre
    Settings s = basic(0.0, 0.5);
    s.rangeMs = 800.0;
    s.curves.c[kCurveDelay] = flat(0.125f);
    s.pingPong = true;
    const Response two = build(s);
    s.steps = 2;
    check(build(s).h == two.h, "steps 2: the classic ping-pong");
    s.steps = 4;
    const Response r = build(s);
    const double c = std::cos(0.25 * M_PI);
    const double wl[4] = { 1.0, c, 0.0, c }, wr[4] = { 0.0, c, 1.0, c };
    for (int n = 0; n < 8; ++n)
    {
        const size_t at = static_cast<size_t>((n + 1) * 4800);
        near(r.h[at], std::pow(0.5, n) * wl[n % 4], 1e-4, "steps 4: left of echo n");
        near(r.h2[at], std::pow(0.5, n) * wr[n % 4], 1e-4, "steps 4: right of echo n");
    }
    Settings p = chirpy();
    p.pingPong = true;
    for (const int st : { 4, 6, 16 })
    {
        p.steps = st;
        sameAsExplicit(p, "steps: closed form = echoes one by one");
    }
    p.steps = 8;
    p.panCurve = true;
    p.curves.c[kCurvePan] = line(0.5f, 0.0f);   // centre in the lows, the whole sweep in the highs
    sameAsExplicit(p, "steps 8, pan curve: closed form = echoes one by one");
    p.curves.c[kCurveDiffusion] = flat(0.3f);
    sameAsExplicit(p, "steps 8, pan curve, diffusion: closed form = echoes one by one");
    // cut short (feedback 95 %, 1 s) in 4 steps: the faded series of each class
    Settings l = basic(0.0, 0.95);
    l.curves.c[kCurveDelay] = flat(0.5f);
    l.rangeMs = 2000.0;
    l.pingPong = true;
    l.steps = 4;
    sameAsExplicit(l, "steps 4 cut short: closed form = echoes one by one", 1e-4);
}

static void testBounce()
{
    // 200 ms, feedback 50 %, bounce 1: each interval halved: 200, 300, 350, 375 ms...
    Settings s = basic(0.0, 0.5);
    s.rangeMs = 800.0;
    s.curves.c[kCurveDelay] = flat(0.25f);
    s.bounce = 1.0;
    const Response r = build(s);
    check(finite(r.h), "bounce: finite");
    const double at[4] = { 0.2, 0.3, 0.35, 0.375 };
    for (int n = 0; n < 4; ++n)
        near(r.h[static_cast<size_t>(at[n] * s.fs)], std::pow(0.5, n), 1e-4, "bounce 1: echo n");
    near(energy(r.h, static_cast<size_t>(0.41 * s.fs), r.h.size()), 0.0, 1e-8,
         "bounce 1: nothing after 400 ms (the tails of the echoes between samples)");
    // bounce -1: each interval doubled: 200, 600, 1400 ms
    s.bounce = -1.0;
    const Response w = build(s);
    const double at2[3] = { 0.2, 0.6, 1.4 };
    for (int n = 0; n < 3; ++n)
        near(w.h[static_cast<size_t>(at2[n] * s.fs)], std::pow(0.5, n), 1e-4, "bounce -1: echo n");
    // with all the rest: finite, two responses, the same every time
    Settings c = chirpy();
    c.bounce = 0.5;
    c.swing = 0.66;
    c.rise = true;
    c.echoZero = true;
    c.pingPong = true;
    c.steps = 6;
    c.panCurve = true;
    c.curves.c[kCurvePan] = line(0.3f, 0.9f);
    c.curves.c[kCurveDiffusion] = flat(0.5f);
    const Response a = build(c), b = build(c);
    check(finite(a.h) && finite(a.h2) && a.h2.size() == a.h.size(), "bounce with all patterns: finite");
    check(a.h == b.h && a.h2 == b.h2, "bounce with all patterns: the same every time");
}

static void testSilence()
{
    Settings s = basic(0.2, 0.5);
    s.curves.c[kCurveLevel] = flat(0.0f);
    const Response r = build(s);
    check(r.len.silent && r.h.size() == 1 && r.h[0] == 0.0f, "silence");
}

// the response through the convolver: the impulse comes out delayed by the latency
static void testConvolver()
{
    using namespace SpectroliteConv;
    Settings s = basic(0.0, 0.6);
    s.curves.c[kCurveDelay] = line(0.4f, 0.05f);
    const Response r = build(s);
    const double fs = s.fs;
    Setups setups(kHeadBlock, tailBlock(fs));
    Engine eng;
    const int n = static_cast<int>(r.h.size());
    eng.configure(&setups, n);
    const float* h[2][2] = { { r.h.data(), nullptr }, { nullptr, r.h.data() } };
    eng.setNow(new IRSet(setups, h, n));
    const int total = n + 4096, block = 333;
    std::vector<float> inL(total, 0.0f), inR(total, 0.0f), outL(total), outR(total), dL(total), dR(total);
    inL[0] = 1.0f;
    inR[7] = -0.5f;
    for (int at = 0; at < total; at += block)
    {
        const int k = std::min(block, total - at);
        const float* in[2] = { inL.data() + at, inR.data() + at };
        float* wet[2] = { outL.data() + at, outR.data() + at };
        float* dry[2] = { dL.data() + at, dR.data() + at };
        eng.process(in, wet, dry, k);
    }
    const int lat = eng.latency();
    double errL = 0.0, errR = 0.0;
    for (int i = 0; i + lat < total && i < n; ++i)
    {
        errL = std::max(errL, static_cast<double>(std::fabs(outL[i + lat] - r.h[i])));
        if (i >= 7)
            errR = std::max(errR, static_cast<double>(std::fabs(outR[i + lat] + 0.5f * r.h[i - 7])));
    }
    near(errL, 0.0, 1e-5, "convolver: left = response");
    near(errR, 0.0, 1e-5, "convolver: right = response");
    near(dL[lat], 1.0, 0.0, "convolver: dry delayed by the latency");
}

// energy of h between lo and hi Hz (power spectrum on the next power of two, / its size: Parseval)
static double bandEnergy(const std::vector<float>& h, const double lo, const double hi, const double fs)
{
    Fft fft(nextPowerOf2(static_cast<double>(h.size())));
    std::fill(fft.buf, fft.buf + fft.n, 0.0f);
    std::copy(h.begin(), h.end(), fft.buf);
    fft.forward();
    double e = 0.0;
    for (int k = 1; k < fft.n / 2; ++k)
    {
        const double f = k * fs / fft.n;
        if (f >= lo && f < hi)
            e += static_cast<double>(fft.buf[2 * k]) * fft.buf[2 * k] + static_cast<double>(fft.buf[2 * k + 1]) * fft.buf[2 * k + 1];
    }
    return e / fft.n;
}

static double correlation(const std::vector<float>& a, const std::vector<float>& b)
{
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
    {
        ab += static_cast<double>(a[i]) * b[i];
        aa += static_cast<double>(a[i]) * a[i];
        bb += static_cast<double>(b[i]) * b[i];
    }
    return ab / std::sqrt(aa * bb + 1e-300);
}

static void testDiffusion()
{
    // Rain down (600 ms in the lows to 100 ms in the highs, feedback 50 %)
    Settings s = basic(0.0, 0.5);
    s.curves.c[kCurveDelay] = line(0.6f, 0.1f);
    const Response clean = build(s);
    check(clean.h2.empty(), "diffusion 0: one response");
    s.curves.c[kCurveDiffusion] = flat(0.0f);
    s.curves.c[kCurvePan] = flat(0.5f);
    const Response same = build(s);
    check(same.h2.empty() && same.h == clean.h, "diffusion 0 and pan centre written out: the same response");
    for (const float d : { 0.3f, 1.0f })
    {
        s.curves.c[kCurveDiffusion] = flat(d);
        const Response r = build(s);
        check(r.h2.size() == r.h.size() && finite(r.h) && finite(r.h2), "diffusion: two finite responses");
        // the energy of each octave kept (within the spread of the noise)
        double worst = 0.0;
        for (double lo = 62.5; lo < 16000.0; lo *= 2.0)
        {
            const double e0 = bandEnergy(clean.h, lo, 2.0 * lo, s.fs);
            for (const std::vector<float>* h : { &r.h, &r.h2 })
                worst = std::max(worst, std::fabs(10.0 * std::log10(bandEnergy(*h, lo, 2.0 * lo, s.fs) / e0)));
        }
        check(worst < 1.0, d < 1.0f ? "diffusion 0.3: energy of each octave kept (1 dB)"
                                     : "diffusion 1: energy of each octave kept (1 dB)", worst, 1.0);
        // nothing more before the first echo (100 ms in the highs) than the chirp of the clean
        // response spreads there (-42 dB): the tail starts at the echoes
        const size_t first = static_cast<size_t>(0.08 * s.fs);
        const double before = energy(r.h, 0, first) / energy(r.h, 0, r.h.size());
        const double before0 = energy(clean.h, 0, first) / energy(clean.h, 0, clean.h.size());
        check(before <= before0, "diffusion: nothing more before the first echo", before, before0);
        if (d == 1.0f)
        {
            const double c = correlation(r.h, r.h2);
            check(std::fabs(c) < 0.05, "diffusion 1: left and right noises unrelated", c, 0.0);
        }
        const Response again = build(s);
        check(again.h == r.h && again.h2 == r.h2, "diffusion: the same response every time");
    }
    // diffusion 0.3 on a pure delay of 100 ms, feedback 50 %: echo n keeps sqrt(0.7^(n+1)) of its
    // amplitude as a clean echo
    Settings p = basic(0.0, 0.5);
    p.rangeMs = 800.0;
    p.curves.c[kCurveDelay] = flat(0.125f);
    p.curves.c[kCurveDiffusion] = flat(0.3f);
    const Response pr = build(p);
    for (int n = 0; n < 3; ++n)
    {
        // the clean echo is one sample; the noise around it is far smaller
        const size_t at = static_cast<size_t>((n + 1) * 4800);
        const double want = std::pow(0.5, n) * std::pow(0.7, 0.5 * (n + 1));
        near(pr.h[at], want, 0.02 * want + 2e-3, "diffusion 0.3: clean part of echo n");
    }
    // a response cut short (2 s, feedback 95 %, diffusion 1): faded, finite
    Settings c = basic(0.0, 0.95);
    c.rangeMs = 2000.0;
    c.curves.c[kCurveDelay] = flat(1.0f);
    c.curves.c[kCurveDiffusion] = flat(1.0f);
    const Response cr = build(c);
    const size_t n = cr.h.size();
    check(cr.len.fadeStart > 0.0 && finite(cr.h) && finite(cr.h2), "diffusion cut short: faded, finite");
    const double end = energy(cr.h, n - static_cast<size_t>(0.5 * c.fs), n) / energy(cr.h, 0, n);
    check(end < 1e-7, "diffusion cut short: silent at the end", end, 1e-7);
}

static void testDiffusionClears()
{
    // Rain down; diffusion 0 with CLEARS: the response without diffusion, to the bit
    Settings s = basic(0.0, 0.5);
    s.curves.c[kCurveDelay] = line(0.6f, 0.1f);
    const Response clean = build(s);
    s.diffusionClears = true;
    check(build(s).h == clean.h, "clears, diffusion 0: the response without diffusion");
    for (const float d : { 0.3f, 0.9f, 1.0f })
    {
        s.curves.c[kCurveDiffusion] = flat(d);
        const Response r = build(s);
        check(r.h2.size() == r.h.size() && finite(r.h) && finite(r.h2), "clears: two finite responses");
        double worst = 0.0;
        for (double lo = 62.5; lo < 16000.0; lo *= 2.0)
        {
            const double e0 = bandEnergy(clean.h, lo, 2.0 * lo, s.fs);
            for (const std::vector<float>* h : { &r.h, &r.h2 })
                worst = std::max(worst, std::fabs(10.0 * std::log10(bandEnergy(*h, lo, 2.0 * lo, s.fs) / e0)));
        }
        check(worst < 1.0, "clears: energy of each octave kept (1 dB)", worst, 1.0);
        const size_t first = static_cast<size_t>(0.08 * s.fs);
        const double before = energy(r.h, 0, first) / energy(r.h, 0, r.h.size());
        const double before0 = energy(clean.h, 0, first) / energy(clean.h, 0, clean.h.size());
        check(before <= before0, "clears: nothing more before the first echo", before, before0);
    }
    // a pure delay of 100 ms, feedback 50 %, diffusion 0.6: clean amplitude of echo n
    // 0.5^n (1 - beta 0.6^n), beta = 1 - sqrt(0.4): growing to the whole echo
    Settings p = basic(0.0, 0.5);
    p.rangeMs = 800.0;
    p.curves.c[kCurveDelay] = flat(0.125f);
    p.curves.c[kCurveDiffusion] = flat(0.6f);
    p.diffusionClears = true;
    const Response pr = build(p);
    const double beta = 1.0 - std::sqrt(0.4);
    for (int n = 0; n < 6; ++n)
    {
        const size_t at = static_cast<size_t>((n + 1) * 4800);
        const double want = std::pow(0.5, n) * (1.0 - beta * std::pow(0.6, n));
        near(pr.h[at], want, 0.02 * want + 2e-3, "clears 0.6: clean part of echo n");
    }
    // with echo 0 and ping-pong: echo 0 blurred too, on the left
    p.echoZero = true;
    p.pingPong = true;
    const Response z = build(p);
    near(z.h[0], 1.0 - beta, 0.02 + 2e-3, "clears, echo 0: echo 0 blurred");
    near(z.h2[4800], 0.5 * (1.0 - beta * 0.6), 0.02 + 2e-3, "clears, echo 0, ping-pong: echo 1 on the right");
    // cut short (2 s, feedback 95 %, diffusion 1 then 0.5): faded, finite, silent at the end
    for (const float d : { 1.0f, 0.5f })
    {
        Settings c = basic(0.0, 0.95);
        c.rangeMs = 2000.0;
        c.curves.c[kCurveDelay] = flat(1.0f);
        c.curves.c[kCurveDiffusion] = flat(d);
        c.diffusionClears = true;
        const Response cr = build(c);
        const size_t n = cr.h.size();
        check(cr.len.fadeStart > 0.0 && finite(cr.h) && finite(cr.h2), "clears cut short: faded, finite");
        const double end = energy(cr.h, n - static_cast<size_t>(0.5 * c.fs), n) / energy(cr.h, 0, n);
        check(end < 1e-7, "clears cut short: silent at the end", end, 1e-7);
        if (d < 1.0f)
            near(cr.h[static_cast<size_t>(20 * c.fs)], std::pow(0.95, 9) * (1.0 - (1.0 - std::sqrt(0.5)) * std::pow(0.5, 9)),
                 1e-3, "clears cut short: echo 9 (at 20 s) clean");
    }
}

static void testPan()
{
    // a pure delay of 100 ms, feedback 50 %
    Settings s = basic(0.0, 0.5);
    s.rangeMs = 800.0;
    s.curves.c[kCurveDelay] = flat(0.125f);
    const Response centre = build(s);
    // a pan curve not used: nothing changes
    s.curves.c[kCurvePan] = flat(0.0f);
    const Response unused = build(s);
    check(unused.h2.empty() && unused.h == centre.h, "pan curve off: the curve ignored");
    // hard left (flat): the left side x sqrt2, the right one silent
    s.panCurve = true;
    const Response left = build(s);
    double worst = 0.0, rightPeak = 0.0;
    for (size_t i = 0; i < centre.h.size(); ++i)
    {
        worst = std::max(worst, std::fabs(left.h[i] - M_SQRT2 * centre.h[i]));
        rightPeak = std::max(rightPeak, static_cast<double>(std::fabs(left.h2[i])));
    }
    check(worst < 1e-5 && rightPeak < 1e-6, "pan hard left: left x sqrt2, right silent", worst, rightPeak);
    // a curve from left (20 Hz) to right (20 kHz): the balance at each frequency, 0.2 dB
    s.curves.c[kCurvePan] = line(0.0f, 1.0f);
    const Response r = build(s);
    check(finite(r.h) && finite(r.h2), "pan curve: finite");
    worst = 0.0;
    for (const double f : { 60.0, 250.0, 1000.0, 4000.0 })
    {
        const double p = 2.0 * uOfFreq(f) - 1.0, th = 0.25 * M_PI * (1.0 + p);
        const double e0 = bandEnergy(centre.h, f / 1.1, f * 1.1, s.fs);
        worst = std::max(worst, std::fabs(10.0 * std::log10(bandEnergy(r.h, f / 1.1, f * 1.1, s.fs) / e0)
                                          - 20.0 * std::log10(M_SQRT2 * std::cos(th))));
        worst = std::max(worst, std::fabs(10.0 * std::log10(bandEnergy(r.h2, f / 1.1, f * 1.1, s.fs) / e0)
                                          - 20.0 * std::log10(M_SQRT2 * std::sin(th))));
    }
    check(worst < 0.2, "pan curve: balance law at 60 Hz to 4 kHz (0.2 dB)", worst, 0.2);
    // minimum phase: nothing before the first echo
    const double before = energy(r.h2, 0, 4700) / energy(r.h2, 0, r.h2.size());
    check(before < 1e-6, "pan curve: no pre-echo", before, 1e-6);
    // ping-pong: the pan mirrored, the even echoes at p, the odd ones at -p
    s.pingPong = true;
    s.panCurve = false;
    const Response classic = build(s);
    s.panCurve = true;
    s.curves.c[kCurvePan] = flat(0.0f);
    const Response hardLeft = build(s);
    check(hardLeft.h == classic.h && hardLeft.h2 == classic.h2, "ping-pong, pan curve at L 100: the classic one");
    struct PP { float y; double evenL, evenR; const char* left; const char* right; };
    const double c = M_SQRT1_2, c8 = std::cos(M_PI / 8.0), s8 = std::sin(M_PI / 8.0);
    const PP cases[] = { { 0.5f, c, c, "ping-pong pan centre: left side of echo n", "ping-pong pan centre: right side of echo n" },
                         { 1.0f, 0.0, 1.0, "ping-pong pan R 100: left side of echo n", "ping-pong pan R 100: right side of echo n" },
                         { 0.25f, c8, s8, "ping-pong pan L 50: left side of echo n", "ping-pong pan L 50: right side of echo n" } };
    for (const PP& k : cases)
    {
        s.curves.c[kCurvePan] = flat(k.y);
        const Response pp = build(s);
        for (int n = 0; n < 6; ++n)
        {
            const size_t at = static_cast<size_t>((n + 1) * 4800);
            const double a = std::pow(0.5, n);
            // the odd echoes mirrored: left and right swapped
            near(pp.h[at], a * (n % 2 == 0 ? k.evenL : k.evenR), 1e-4, k.left);
            near(pp.h2[at], a * (n % 2 == 0 ? k.evenR : k.evenL), 1e-4, k.right);
        }
    }
    // a curve: ping-pong in the highs only (centre at 20 Hz, L 100 at 20 kHz); at 4 kHz (p = -0.6),
    // the even echoes left, the odd ones right, as the law
    s.curves.c[kCurvePan] = line(0.5f, 0.0f);
    const Response ramp = build(s);
    check(finite(ramp.h) && finite(ramp.h2), "ping-pong pan curve: finite");
    const double p = -1.0 * uOfFreq(4000.0), th = 0.25 * M_PI * (1.0 + p);
    std::vector<float> even[2], odd[2];
    for (int ch = 0; ch < 2; ++ch)
    {
        const std::vector<float>& h = ch == 0 ? ramp.h : ramp.h2;
        even[ch].assign(h.begin() + 4000, h.begin() + 6800);   // echo 0 at 100 ms (4800)
        odd[ch].assign(h.begin() + 8800, h.begin() + 11600);   // echo 1 at 200 ms (9600)
    }
    const double e0 = bandEnergy(even[0], 3600.0, 4400.0, s.fs) + bandEnergy(even[1], 3600.0, 4400.0, s.fs);
    const double o0 = bandEnergy(odd[0], 3600.0, 4400.0, s.fs) + bandEnergy(odd[1], 3600.0, 4400.0, s.fs);
    near(10.0 * std::log10(bandEnergy(even[0], 3600.0, 4400.0, s.fs) / e0), 20.0 * std::log10(std::cos(th)), 0.3,
         "ping-pong pan curve: even echo, left share at 4 kHz (dB)");
    near(10.0 * std::log10(bandEnergy(odd[1], 3600.0, 4400.0, s.fs) / o0), 20.0 * std::log10(std::cos(th)), 0.3,
         "ping-pong pan curve: odd echo, right share at 4 kHz (dB)");
}

static void bench()
{
    struct Case { const char* name; Settings s; };
    Settings a = basic(0.0, 0.5);
    a.curves.c[kCurveDelay] = line(0.4f, 0.05f);
    Settings b = basic(0.0, 0.9);
    b.curves.c[kCurveDelay] = line(0.1f, 1.0f);
    b.rangeMs = 2000.0;
    b.smooth = 0.3;
    Settings c = basic(0.0, 0.95);
    c.curves.c[kCurveDelay] = flat(1.0f);
    c.rangeMs = 2000.0;
    c.curves.c[kCurveLevel] = line(kLevelUnity, 0.5f);
    const Case cases[] = { { "chirp 0.4-0.05 s, g 0.5", a }, { "0.2-2 s, g 0.9, smooth", b },
                           { "2 s, g 0.95, level curve (30 s cut)", c } };
    for (const Case& k : cases)
    {
        const auto t0 = std::chrono::steady_clock::now();
        const Response r = build(k.s);
        const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  build %-38s %6.1f ms, length %6.2f s, FFT 2^%d\n", k.name, dt * 1e3,
                    r.h.size() / k.s.fs, static_cast<int>(std::log2(r.fftSize)));
    }
}

// ducking (SpectroliteDuck, from Tinplate): off exactly, the cut, its attack and release
static void testDucking()
{
    const double fs = 48000.0;
    SpectroliteDuck::Ducker d;
    d.set(0.0f, -30.0f, 10.0f, 300.0f, fs);
    bool exact = !d.active();
    for (int i = 0; i < 1000; ++i)
        exact = exact && !d.active() && d.gain(1.0f) == 1.0f;
    check(exact, "ducking off: gain exactly 1, never active");

    d.set(12.0f, -30.0f, 10.0f, 300.0f, fs);
    const float peak = std::pow(10.0f, -10.0f / 20.0f);   // 20 dB over the threshold: the depth, 12 dB
    for (int i = 0; i < 480; ++i)
        d.gain(peak);
    near(d.cut, 12.0 * (1.0 - std::exp(-1.0)), 0.01, "ducking: attack, 1 - 1/e of the cut after 10 ms");
    float g = 1.0f;
    for (int i = 0; i < 48000; ++i)
        g = d.gain(peak);
    near(d.cut, 12.0, 1e-3, "ducking: the depth at most");
    near(20.0 * std::log10(g), -12.0, 1e-3, "ducking: gain -12 dB");
    d.cut = 0.0f;
    for (int i = 0; i < 4800; ++i)
        d.gain(std::pow(10.0f, -26.0f / 20.0f));   // 4 dB over the threshold: 4 dB
    near(d.cut, 4.0, 1e-3, "ducking: as many dB as over the threshold");
    for (int i = 0; i < 14400; ++i)
        d.gain(0.0f);
    near(d.cut, 4.0 * std::exp(-1.0), 0.01, "ducking: release, 1/e of the cut after 300 ms");
    for (int i = 0; i < 10 * 48000; ++i)
        g = d.gain(0.0f);
    check(g == 1.0f && d.cut == 0.0f, "ducking: back to exactly no cut (gain exactly 1)");
}

int main(int argc, char** argv)
{
    testCurves();
    testPureDelay();
    testIdentity();
    testEchoes();
    testLevelAndFeedbackCurves();
    testGroupDelay();
    testSync();
    testLevelMinimumPhase();
    testCutShort();
    testPingPong();
    testZeroDelayBand();
    testEchoZero();
    testSwing();
    testRise();
    testSteps();
    testBounce();
    testSilence();
    testDiffusion();
    testDiffusionClears();
    testPan();
    testConvolver();
    testDucking();
    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0)
        bench();
    std::printf("test_ir: %d checks, %d failed\n", gChecks, gFailures);
    return gFailures ? 1 : 0;
}
