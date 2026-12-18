/*
 * Spectrolite Delay - the impulse response of the delay, computed from the curves.
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The delay is a linear filter.  With tau(f) the delay, g(f) the feedback and a(f) the level
 * drawn by the user (Curve.hpp), echo n (n = 0, 1, ...) of frequency f comes at (n + 1) tau(f)
 * with the level a(f) g(f)^n:
 *   H(f) = A(f) e^{-j phi(f)} / (1 - g(f) e^{-j phi(f)}),   phi(f) = 2 pi int_0^f tau(v) dv,
 * so that the group delay of echo n is exactly (n + 1) tau(f).  With echoZero, the whole series one
 * step earlier: echo n at n tau(f), the first one at t = 0 (H without the first e^{-j phi}: the
 * level A alone, then the echoes); everything else (levels, parities, diffusion, pan) the same.  A(f) is the minimum-phase filter
 * of magnitude a(f) (real cepstrum; a(f) flat: A = a, no phase): like an analog equaliser, it
 * rings after the echo, never before it (a sharp edge of a(f) only delays a little the
 * frequencies around it).
 * Steps:
 * 1. profiles: the three curves sampled on kGrid points of u (log frequency, 20 Hz - 20 kHz),
 *    tau = y x Range (with Sync: Range in beats, rounded to the grid of the tempo if any), g = 0.95 y,
 *    a = 10^((66 y - 60) / 20) (0 at y = 0); then each smoothed by a Gaussian of Smooth octaves
 *    (standard deviation; ends held): Sync then Smooth gives bands of the tempo joined by chirps;
 * 2. length: T = max over f of the arrival of the last echo above -90 dB of the largest level,
 *    plus a margin of 50 ms + 2 %; T <= Max length: the whole response; otherwise, cut to
 *    L = Max length, the echoes after Tf = L - F (F = min(L / 4, 4 s)) faded by
 *    exp(-lambda (t - Tf)), -80 dB at L (a sum in closed form, see S below);
 * 3. spectrum on N = 2^k bins (N / fs >= L + F / 2 + 0.1 s: what wraps around is below -90 dB,
 *    or -120 dB with the fade), at f_k = k fs / N: profiles interpolated linearly in u, phi
 *    integrated by trapezoids, then H(f_k) = A e^{-j phi} S, with
 *      S = 1 / (1 - q),  q = g e^{-j phi}                 (whole response), or
 *      S = (1 - q^n0) / (1 - q) + q^n0 w0 / (1 - q e^{-lambda tau})   (fade from Tf),
 *    n0 = floor(Tf / tau) the first echo after Tf, w0 = exp(-lambda ((n0 + 1) tau - Tf)): the
 *    weight of each echo is min(1, exp(-lambda (t_n - Tf))), continuous in f;
 *    at Nyquist, the real part (a real response);
 * 4. inverse FFT, the first L seconds kept, a fade cos^2 over the last 10 ms.
 * The same response for both channels (L -> L, R -> R); with pingPong, two: the even echoes
 * (0, 2, ...: S summed over n = 0 mod 2) and the odd ones, for the left and right outputs of a
 * mono input.  Never in the audio thread.
 *
 * Diffusion d(f) (0 everywhere: none of what follows, the response above to the bit).  Echo n
 * keeps the part r^(n+1) of its energy as a clean echo (r = 1 - d): q and the level above are
 * multiplied by sqrt(r) (still a geometric series).  The rest, a^2 g^2n (1 - r^(n+1)), becomes
 * noise (addDiffuse): on a short-time Fourier grid (sqrt-Hann frames of 21 ms, hop 1/4), each bin
 * gathers the energies of its echoes at their times, spread by two leaking reservoirs in cascade
 * (a gamma kernel: the energy starts at the echo and spreads after it, all of it kept) whose time constant
 * sigma = kDiffuseSpread d sqrt(tau t) grows along the response: the first echoes stay put, the
 * later ones melt into a continuous tail.  The energy of each echo is kept: diffusion changes the
 * texture, not the length nor the level.
 * With diffusionClears, the other way round: the first echoes blurred, the next ones clearer and
 * clearer.  The clean amplitude of echo n is 1 - beta d^n (beta = 1 - sqrt(1 - d): echo 0 keeps
 * 1 - d of its energy clean, as in the other way; then a blurred part of about d^(n+1), slightly
 * more), so that the clean echoes are two geometric series, S(q) - beta S(q d); the rest of the
 * energy, a^2 g^2n (1 - (1 - beta d^n)^2), becomes noise, spread with the time constant of the
 * first echoes, sigma = kDiffuseSpread d tau, for all of them.  Frames of random phase (fixed seeds, the same on every
 * computer) shaped by the square root of that power, overlapped and added; a different noise left
 * and right (a wide tail by itself); with pingPong, the energy of the even echoes left, the odd
 * ones right.  The fade of a response cut short applies to it too.
 *
 * Pan p(f), used only with panCurve (otherwise the neutral pan: 0, or -1 with pingPong; at the
 * neutral pan everywhere, none of this).  Without pingPong, a balance of the two channels (the
 * stereo of the input kept): left x sqrt2 cos(pi/4 (1 + p)), right x sqrt2 sin(...), 0 dB on both
 * sides at the centre.  With pingPong (a mono input), the echoes are point sources, mirrored: the
 * even ones at p, the odd ones at -p (p = -1: the classic ping-pong, even left, odd right; p = 0:
 * all in the centre; p = 1: even right, odd left), each sent left x cos(pi/4 (1 + x)), right x
 * sin(...).  The gains are minimum-phase filters (as the level, on a grid of kPanFft points,
 * interpolated) unless p is flat; on the diffuse part, their squares on the powers.
 */
#ifndef SPECTROLITE_DELAY_IR_HPP_INCLUDED
#define SPECTROLITE_DELAY_IR_HPP_INCLUDED

#include "Curve.hpp"
#include "pffft/pffft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace spectrolite {

static const int kGrid = 1025;                 // points of the profiles over 20 Hz - 20 kHz
static constexpr double kFloorDb = -90.0;      // end of the whole response
static constexpr double kFadeDb = -80.0;       // at the end of a response cut short
static constexpr double kMaxFade = 4.0;        // s
static constexpr double kGuard = 0.1;          // s of FFT beyond the response
static constexpr double kEndFade = 0.01;       // s

struct Settings {
    DelayCurves curves;
    double rangeMs = 1000.0;   // delay at y = 1, free
    bool sync = false;
    double rangeBeats = 4.0;   // delay at y = 1, with Sync
    double gridBeats = 0.25;   // steps of the delay with Sync (1/16 note); 0: none
    double bpm = 120.0;
    double smooth = 0.0;       // octaves (standard deviation)
    double maxLength = 30.0;   // s
    double fs = 48000.0;
    bool pingPong = false;     // two responses: the even echoes (0, 2, ...) and the odd ones
    bool panCurve = false;     // the pan curve used (otherwise the neutral pan, neutralPan)
    double lookAhead = 0.0;    // s: the whole response later by this (room for what comes before t = 0)
    bool echoZero = false;     // echo n at n tau (the first at 0), not (n + 1) tau
    bool diffusionClears = false;   // the first echoes blurred, the next ones clearer (not the other way)
    // patterns of the echoes (after 1.1.0; the defaults: none)
    double swing = 0.5;        // 0.5 .. 0.75: the echoes at odd places of the grid late by 2 swing - 1 of an interval
    bool rise = false;         // the series the other way: rising to its loudest echo, then nothing
    int steps = 2;             // pingPong: echo n at p cos(2 pi n / steps) (2: the classic ping-pong); even
    double bounce = 0.0;       // -1 .. 1: each interval x 2^-bounce (> 0: a bouncing ball, < 0: slowing down)
    bool forceExplicit = false;   // tests: the echoes summed one by one even where a closed form exists
};

// echo n comes at (n + first) tau
static inline double firstEcho(const Settings& s) { return s.echoZero ? 0.0 : 1.0; }

// delay of a curve value y, s
static inline double delaySeconds(const Settings& s, const double y)
{
    if (!s.sync)
        return y * s.rangeMs * 1e-3;
    const double beat = 60.0 / std::max(1.0, s.bpm);
    if (s.gridBeats <= 0.0)
        return y * s.rangeBeats * beat;
    return std::round(y * s.rangeBeats / s.gridBeats) * s.gridBeats * beat;
}

// the curves on kGrid points of u: tau (s), g, a
struct Profiles {
    std::vector<double> tau, g, a, d, pan;

    // linear interpolation at u in [0, 1]
    static double at(const std::vector<double>& p, const double u)
    {
        const double x = std::min(1.0, std::max(0.0, u)) * (kGrid - 1);
        const int i = std::min(kGrid - 2, static_cast<int>(x));
        const double v = x - i;
        return p[i] + v * (p[i + 1] - p[i]);
    }
};

// Gaussian smoothing of sigma points, ends held
static inline void smoothProfile(std::vector<double>& p, const double sigma)
{
    if (sigma < 0.3)
        return;
    const int r = static_cast<int>(std::ceil(4.0 * sigma));
    std::vector<double> w(2 * r + 1);
    double sum = 0.0;
    for (int k = -r; k <= r; ++k)
        sum += w[k + r] = std::exp(-0.5 * k * k / (sigma * sigma));
    const std::vector<double> x(p);
    const int n = static_cast<int>(x.size());
    for (int i = 0; i < n; ++i)
    {
        double acc = 0.0;
        for (int k = -r; k <= r; ++k)
            acc += w[k + r] * x[std::min(n - 1, std::max(0, i + k))];
        p[i] = acc / sum;
    }
}

static inline Profiles profiles(const Settings& s)
{
    Profiles p;
    p.tau.resize(kGrid);
    p.g.resize(kGrid);
    p.a.resize(kGrid);
    p.d.resize(kGrid);
    p.pan.resize(kGrid);
    for (int i = 0; i < kGrid; ++i)
    {
        const double u = static_cast<double>(i) / (kGrid - 1);
        p.tau[i] = delaySeconds(s, s.curves.c[kCurveDelay].at(u));
        p.g[i] = feedbackOf(s.curves.c[kCurveFeedback].at(u));
        p.a[i] = levelOf(s.curves.c[kCurveLevel].at(u));
        p.d[i] = diffusionOf(s.curves.c[kCurveDiffusion].at(u));
        p.pan[i] = panOf(s.curves.c[kCurvePan].at(u));
    }
    const double sigma = s.smooth * (kGrid - 1) / std::log2(kHighHz / kLowHz);
    smoothProfile(p.tau, sigma);
    smoothProfile(p.g, sigma);
    smoothProfile(p.a, sigma);
    smoothProfile(p.d, sigma);
    smoothProfile(p.pan, sigma);
    return p;
}

static inline bool diffused(const Profiles& p)
{
    return std::any_of(p.d.begin(), p.d.end(), [](const double v) { return v > 0.0; });
}
// the pan without the curve: centre, or with pingPong the classic one (even left, odd right)
static inline double neutralPan(const Settings& s) { return s.pingPong ? -1.0 : 0.0; }
// the pan curve used, and away from the neutral pan somewhere
static inline bool panned(const Settings& s, const Profiles& p)
{
    const double n = neutralPan(s);
    return s.panCurve && std::any_of(p.pan.begin(), p.pan.end(), [n](const double v) { return v != n; });
}

static constexpr double kDiffuseSpread = 0.5;   // sigma = this x d sqrt(tau t)
static constexpr double kDiffuseFloor = 1e-12;  // energy of an echo (to the first) below which it is left out

// time constant of the diffuse tail at t s from the start of the response
static inline double diffuseSpread(const double d, const double tau, const double t)
{
    return kDiffuseSpread * d * std::sqrt(tau * std::max(t, tau));
}
// the same with the settings: with diffusionClears, that of the first echoes all along
static inline double diffuseSpread(const Settings& s, const double d, const double tau, const double t)
{
    return diffuseSpread(d, tau, s.diffusionClears ? tau : t);
}
// diffusionClears: clean amplitude of echo n = 1 - beta d^n
static inline double clearsBeta(const double d) { return 1.0 - std::sqrt(std::max(0.0, 1.0 - d)); }

// pan: balance of a stereo pair (centre: 0 dB both sides), and a point source at x (ping-pong)
static inline void balanceGains(const double p, double& gl, double& gr)
{
    const double th = 0.25 * M_PI * (1.0 + p);
    gl = M_SQRT2 * std::cos(th);
    gr = M_SQRT2 * std::sin(th);
}
static inline void pointGains(const double x, double& gl, double& gr)
{
    const double th = 0.25 * M_PI * (1.0 + x);
    gl = std::cos(th);
    gr = std::sin(th);
}
static inline double evenPosition(const double p) { return p; }
static inline double oddPosition(const double p) { return -p; }

// ping-pong in steps: position of the echoes of class c (n = c mod steps) at pan p
static inline double stepPosition(const int steps, const int c, const double p)
{
    if (steps <= 2)
        return c == 0 ? evenPosition(p) : oddPosition(p);
    return p * std::cos(2.0 * M_PI * c / steps);
}

// gain of the pan for output ch (0 left, 1 right) and echoes of class c (pingPong: n = c mod
// steps; parity with the classic ping-pong) at pan p
static inline double panGain(const bool pingPong, const int ch, const int c, const double p, const int steps = 2)
{
    double gl, gr;
    if (pingPong)
        pointGains(stepPosition(steps, c, p), gl, gr);
    else
        balanceGains(p, gl, gr);
    return ch == 0 ? gl : gr;
}

static const int kMaxClasses = 16;           // classes of echoes summed apart (steps; parity of the swing)
static const int kMaxExplicit = 256;         // most echoes summed one by one (bounce)
static constexpr double kMinInterval = 5e-4; // s: a bouncing ball stops there (at the longest delay)
static constexpr double kRiseDb = -60.0;     // rise: from this to the loudest echo

// Patterns of the echoes, the same at every frequency: echo n comes at coef(n) tau(f), with the
// level a(f) g(f)^n, or with rise g(f)^(riseN - 1 - n) for n < riseN (nothing after).
//   coef(n) = c(k) + shift r^k (k odd),  k = n + first,  c(k) = k (r = 1) or (1 - r^k) / (1 - r):
// the interval from place k to k + 1 is r^k tau (bounce), the echoes at odd places late by the
// swing.  Without bounce, each class of echoes (n mod classes) is a geometric series (closed forms);
// with it, the echoes are summed one by one (at most kMaxExplicit).
struct Pattern {
    int first = 1;          // place of echo 0 on the grid (0: AT 0)
    double shift = 0.0;     // swing: 2 swing - 1 of an interval
    double r = 1.0;         // bounce: ratio of an interval to the one before
    bool rise = false;
    int riseN = 0;          // rise: number of echoes (the loudest is riseN - 1)
    int panClasses = 1;     // steps with pingPong, otherwise 1
    int classes = 1;        // classes summed apart: panClasses, or 2 with the swing alone
    bool explicitSum = false;
    int limit = 1 << 30;    // most echoes
    bool any = false;       // a pattern other than the plain series (swing, rise, bounce)
    std::vector<double> coefs;   // explicitSum: coef(n), n < limit

    double coef(const int n) const
    {
        const int k = n + first;
        if (r == 1.0)
        {
            const double c = k;
            return shift > 0.0 && (k & 1) ? c + shift : c;
        }
        const double rk = std::pow(r, k);
        const double c = (1.0 - rk) / (1.0 - r);
        return shift > 0.0 && (k & 1) ? c + shift * rk : c;
    }
    // level of echo n relative to a (before the diffusion)
    double gain(const double g, const int n) const
    {
        if (!rise)
            return std::pow(g, n);
        if (n >= riseN)
            return 0.0;
        return std::pow(g, riseN - 1 - n);
    }
    // swung class (of a closed form): the echoes of class c at odd places of the grid
    bool swung(const int c) const { return shift > 0.0 && ((c + first) & 1); }
};

static inline Pattern patternOf(const Settings& s, const Profiles& p)
{
    Pattern pt;
    pt.first = s.echoZero ? 0 : 1;
    pt.shift = std::min(0.5, std::max(0.0, 2.0 * s.swing - 1.0));
    pt.r = s.bounce == 0.0 ? 1.0 : std::pow(2.0, -std::min(1.0, std::max(-1.0, s.bounce)));
    pt.panClasses = s.pingPong ? std::min(kMaxClasses, std::max(2, s.steps)) : 1;
    pt.classes = pt.shift > 0.0 && pt.panClasses == 1 ? 2 : pt.panClasses;
    pt.explicitSum = pt.r != 1.0 || s.forceExplicit;
    pt.any = pt.shift > 0.0 || s.rise || pt.r != 1.0;
    const double tauMax = *std::max_element(p.tau.begin(), p.tau.end());
    if (pt.explicitSum)
    {
        pt.limit = kMaxExplicit;
        if (pt.r < 1.0 && tauMax > 0.0)   // the intervals shrink: stop under kMinInterval
            pt.limit = std::min(pt.limit, 1 + static_cast<int>(std::ceil(std::log(kMinInterval / tauMax) / std::log(pt.r))));
        pt.limit = std::max(pt.limit, 1);
    }
    if (s.rise)
    {
        // as many echoes as the slowest band takes to fall by kRiseDb: all bands at their loudest
        // on the same echo; the loudest before the fade of a response cut short
        pt.rise = true;
        const double gMax = *std::max_element(p.g.begin(), p.g.end());
        int n = gMax > 0.0 ? static_cast<int>(std::floor(std::log(std::pow(10.0, kRiseDb / 20.0)) / std::log(gMax))) + 1 : 1;
        n = std::max(1, std::min(n, pt.limit));
        const double latest = s.maxLength - std::min(0.25 * s.maxLength, kMaxFade) - 0.1;
        while (n > 1 && pt.coef(n - 1) * tauMax > latest)
            --n;
        pt.riseN = n;
    }
    if (pt.explicitSum)
    {
        pt.coefs.resize(static_cast<size_t>(pt.limit));
        for (int n = 0; n < pt.limit; ++n)
            pt.coefs[static_cast<size_t>(n)] = pt.coef(n);
    }
    return pt;
}

struct Length {
    double natural = 0.0;   // s: the last echo above kFloorDb, plus the margin
    double length = 0.0;    // s: what is kept (<= max length)
    double fadeStart = -1.0, fade = 0.0;   // s; fadeStart < 0: whole response
    bool silent = true;
};

static inline Length lengthOf(const Settings& s, const Profiles& p)
{
    Length r;
    const double amax = *std::max_element(p.a.begin(), p.a.end());
    if (!(amax > 0.0))
    {
        r.length = 0.0;
        return r;
    }
    r.silent = false;
    const double thresh = amax * std::pow(10.0, kFloorDb / 20.0);
    const Pattern pt = patternOf(s, p);
    double t = 0.0;
    for (int i = 0; i < kGrid; ++i)
    {
        if (p.a[i] <= thresh)
            continue;
        double ti;
        if (!pt.any)
        {
            const double n = p.g[i] > 0.0 ? std::floor(std::log(thresh / p.a[i]) / std::log(p.g[i])) : 0.0;
            ti = (n + firstEcho(s)) * p.tau[i];
        }
        else if (pt.rise)   // the loudest echo is the last
            ti = pt.coef(pt.riseN - 1) * p.tau[i];
        else
        {
            // the last echo above the threshold (the levels fall), at most the limit, or 4 times the
            // longest response further
            ti = 0.0;
            for (int n = 0; n < pt.limit; ++n)
            {
                const double tn = pt.coef(n) * p.tau[i];
                if (p.a[i] * pt.gain(p.g[i], n) < thresh || tn > 4.0 * s.maxLength)
                    break;
                ti = tn;
                if (p.g[i] <= 0.0)
                    break;
            }
        }
        if (p.d[i] > 0.0)   // the diffuse tail goes on after the last echo
            ti += 6.0 * diffuseSpread(s, p.d[i], p.tau[i], ti);
        t = std::max(t, ti);
    }
    r.natural = t + 0.05 + 0.02 * t;
    if (r.natural <= s.maxLength)
        r.length = r.natural;
    else
    {
        r.length = s.maxLength;
        r.fade = std::min(0.25 * r.length, kMaxFade);
        r.fadeStart = r.length - r.fade;
    }
    return r;
}

static inline int nextPowerOf2(const double n)
{
    int p = 64;   // pffft: real transforms of at least 32 points
    while (p < n)
        p *= 2;
    return p;
}

// pffft buffers and setup of one size, freed on exit
struct Fft {
    int n;
    PFFFT_Setup* setup;
    float* buf;
    float* work;
    explicit Fft(const int size)
        : n(size), setup(pffft_new_setup(size, PFFFT_REAL)),
          buf(static_cast<float*>(pffft_aligned_malloc(sizeof(float) * size))),
          work(static_cast<float*>(pffft_aligned_malloc(sizeof(float) * size))) {}
    ~Fft()
    {
        pffft_aligned_free(work);
        pffft_aligned_free(buf);
        pffft_destroy_setup(setup);
    }
    Fft(const Fft&) = delete;
    Fft& operator=(const Fft&) = delete;
    // ordered layout: [DC, Nyquist, re1, im1, re2, im2, ...]
    void forward() { pffft_transform_ordered(setup, buf, buf, work, PFFFT_FORWARD); }
    void backward() { pffft_transform_ordered(setup, buf, buf, work, PFFFT_BACKWARD); }
};

struct Response {
    std::vector<float> h;   // samples: the response, or that of the left output (with pingPong: of a mono input)
    std::vector<float> h2;  // that of the right output (same length); empty: the same as h (no ping-pong,
                            // diffusion nor pan)
    Length len;
    int fftSize = 0;
};

// minimum-phase spectrum of magnitude mag[k], k = 0 .. N/2, into fft.buf (ordered layout)
static inline void minimumPhase(Fft& fft, const std::vector<double>& mag)
{
    const int N = fft.n, H = N / 2;
    float* const b = fft.buf;
    auto lg = [](const double m) { return static_cast<float>(std::log(std::max(m, 1e-6))); };
    b[0] = lg(mag[0]);
    b[1] = lg(mag[H]);
    for (int k = 1; k < H; ++k)
    {
        b[2 * k] = lg(mag[k]);
        b[2 * k + 1] = 0.0f;
    }
    fft.backward();   // real cepstrum x N
    const float inv = 1.0f / N;
    b[0] *= inv;
    for (int n = 1; n < H; ++n)
        b[n] *= 2.0f * inv;
    b[H] *= inv;
    std::fill(b + H + 1, b + N, 0.0f);
    fft.forward();    // log of the minimum-phase spectrum
}

// z^n, n small
static inline std::complex<double> ipow(const std::complex<double> z, const int n)
{
    std::complex<double> r = 1.0;
    for (int i = 0; i < n; ++i)
        r *= z;
    return r;
}

// Sums of the echoes n = p, p + d, p + 2d, ... (d = 1: all, p = 0; d = 2: p = 0 and 1; up to
// kMaxClasses) of weight q^n w_n, q = g e^{-j phi}: w_n = 1, or with a fade from Tf (lambda > 0),
// w_n = 1 for the echoes before n0 = floor(Tf / tau) and w0 r^(n - n0) from n0 on
// (r = e^{-lambda tau}, w0 = e^{-lambda ((n0 + 1) tau - Tf)}): two geometric series.  S[p] for p < d.
static inline void echoSums(const std::complex<double> q, const double g, const double phi, const double tau,
                            const int d, const double Tf, const double lambda, std::complex<double>* S)
{
    const std::complex<double> qd = d == 1 ? q : d == 2 ? q * q : ipow(q, d);
    const std::complex<double> one = 1.0 / (1.0 - qd);
    S[0] = one;
    if (d > 1)
        S[1] = q * one;
    for (int p = 2; p < d; ++p)
        S[p] = S[p - 1] * q;
    if (lambda <= 0.0 || tau <= 0.0)
        return;
    if (g <= 0.0)   // the only echo, n = 0, at tau
    {
        if (Tf < tau)
            S[0] = std::exp(-lambda * (tau - Tf));
        return;   // the others: q^p / (1 - q^d) = 0
    }
    const double n0 = std::floor(Tf / tau);
    const double gn0 = std::pow(g, n0);
    if (gn0 <= 1e-12)   // the echoes after Tf: below -240 dB
        return;
    const double r = std::exp(-lambda * tau), w0 = std::exp(-lambda * ((n0 + 1.0) * tau - Tf));
    const std::complex<double> qr = q * r;
    const std::complex<double> tail = w0 / (1.0 - (d == 1 ? qr : d == 2 ? qr * qr : ipow(qr, d)));
    for (int p = 0; p < d; ++p)
    {
        const double heads = n0 > p ? std::ceil((n0 - p) / d) : 0.0;   // echoes n = p (mod d) before n0
        const double n1 = p + d * heads;                                // the first one from n0 on
        // q^(d heads), the phase reduced first (large n)
        const std::complex<double> qh = (d * heads == n0 ? gn0 : std::pow(g, d * heads))
                                        * std::polar(1.0, -std::fmod(d * heads * phi, 2.0 * M_PI));
        const std::complex<double> qp = p == 0 ? std::complex<double>(1.0) : p == 1 ? q : ipow(q, p);   // q^p
        S[p] = qp * (1.0 - qh) * one + (n1 == n0 ? qp * qh * tail : qp * qh * tail * std::pow(r, n1 - n0));
    }
}

// Finite sums (rise) of the echoes n = c, c + d, ... < N of weight exp(lnA + n lnB) e^{-j n phi}:
// S[c] for c < d.  Summed from the largest term (n = 0 if lnB <= 0, n = N - 1 otherwise: the
// ratio of the series then at most 1 in magnitude); term by term where the ratio comes too close
// to 1 (the closed form loses its precision there).
static inline void finiteSums(const double lnA, const double lnB, const double phi, const int N, const int d,
                              std::complex<double>* S)
{
    const double twoPi = 2.0 * M_PI;
    const bool back = lnB > 0.0;
    const double lnR = back ? -lnB : lnB;    // magnitude of the ratio, log
    const double sgn = back ? 1.0 : -1.0;     // its phase: -phi forwards, +phi backwards
    for (int c = 0; c < d; ++c)
    {
        S[c] = 0.0;
        if (c >= N)
            continue;
        // the first term of the class in the order of the sum, and how many
        const int m0 = back ? (N - 1 - c) % d : c;   // backwards: m = N - 1 - n
        const int count = (N - 1 - (back ? m0 : c)) / d + 1;
        const int n0 = back ? N - 1 - m0 : c;
        const double lead = std::exp(lnA + n0 * lnB);
        const std::complex<double> first = lead * std::polar(1.0, -std::fmod(n0 * phi, twoPi));
        const std::complex<double> rd = std::exp(d * lnR) * std::polar(1.0, sgn * std::fmod(d * phi, twoPi));
        if (std::abs(1.0 - rd) > 1e-6)
        {
            const std::complex<double> rn = std::exp(count * d * lnR)
                                            * std::polar(1.0, sgn * std::fmod(count * d * phi, twoPi));
            S[c] = first * (1.0 - rn) / (1.0 - rd);
        }
        else
        {
            std::complex<double> t = first;
            for (int i = 0; i < count; ++i, t *= rd)
                S[c] += t;
        }
    }
}

// rise (closed forms): the clean echoes g^(N - 1 - n) (diffusion: x keep^(n + 1), or x (1 - beta d^n)),
// S[c] for c < classes; with the diffusion growing, keep (of n + 1) put into base as for the falling series
static inline void riseSums(const Settings& s, const Pattern& pt, const double g, const double d, const double phi,
                            const int classes, std::complex<double>* S, std::complex<double>& base)
{
    const int N = pt.riseN;
    const bool diffuse = d > 0.0, clears = diffuse && s.diffusionClears;
    const double keep = diffuse && !clears ? std::sqrt(1.0 - d) : 1.0;
    if (diffuse && !clears)
        base *= keep;
    if (keep <= 0.0)   // all diffuse
    {
        for (int c = 0; c < classes; ++c)
            S[c] = 0.0;
        return;
    }
    if (g <= 1e-12)   // the loudest echo alone (the others below -240 dB)
    {
        const double beta = clears ? clearsBeta(d) : 0.0;
        const double amp = clears ? 1.0 - beta * std::pow(d, N - 1) : std::pow(keep, N - 1);
        for (int c = 0; c < classes; ++c)
            S[c] = 0.0;
        S[(N - 1) % classes] = amp * std::polar(1.0, -std::fmod((N - 1) * phi, 2.0 * M_PI));
        return;
    }
    const double lnG = std::log(g), lnA = (N - 1) * lnG;
    finiteSums(lnA, std::log(keep) - lnG, phi, N, classes, S);
    if (clears && d > 0.0)
    {
        std::complex<double> S2[kMaxClasses];
        finiteSums(lnA, std::log(d) - lnG, phi, N, classes, S2);
        const double beta = clearsBeta(d);
        for (int c = 0; c < classes; ++c)
            S[c] -= beta * S2[c];
    }
}

static const int kPanFft = 32768;   // grid of the minimum-phase filters of the pan

// minimum-phase filter on the N / 2 + 1 bins of a response of rate fs, of magnitude gain(f) (a
// smooth function of the log frequency): computed on kPanFft points, its log spectrum (log of the
// magnitude, continuous phase) interpolated linearly at each bin (at(k): kept small, one per class
// of echoes and output)
struct MinimumPhaseFilter {
    std::vector<std::complex<float>> lg;
    double step = 1.0;
    int h = 0;
    std::complex<float> at(const int k) const
    {
        const double x = k * step;
        const int i = std::min(h - 1, static_cast<int>(x));
        const float v = static_cast<float>(x - i);
        return std::exp(lg[i] + v * (lg[i + 1] - lg[i]));
    }
};

template <class Gain>
static inline MinimumPhaseFilter minimumPhaseFilter(const int N, const double fs, Gain gain)
{
    const int n = std::min(N, kPanFft), h = n / 2;
    Fft small(n);
    std::vector<double> mag(h + 1);
    for (int k = 0; k <= h; ++k)
        mag[k] = gain(k * fs / n);
    minimumPhase(small, mag);
    MinimumPhaseFilter f;
    f.lg.resize(h + 1);
    f.lg[0] = small.buf[0];
    f.lg[h] = small.buf[1];
    for (int k = 1; k < h; ++k)
        f.lg[k] = std::complex<float>(small.buf[2 * k], small.buf[2 * k + 1]);
    f.step = static_cast<double>(n) / N;
    f.h = h;
    return f;
}

// e^{-j 2 pi x}, x >= 0 in turns (reduced here; bounded to 1e9): Taylor series of the half angle, then
// doubled; error about 1e-9, far under the float of the response; no branch, no floor (vectorised
// with SSE2 alone)
static inline void turnPhasor(const double x, double& re, double& im)
{
    const double xr = std::min(x, 1e9);   // (past that, a phase without meaning: bands of delay 0, bounce < 0)
    const double f = xr - static_cast<double>(static_cast<int>(xr + 0.5));   // -0.5 .. 0.5 turn
    const double t = M_PI * f, t2 = t * t;       // the half angle, -pi/2 .. pi/2
    const double sn = t * (1.0 + t2 * (-1.0 / 6.0 + t2 * (1.0 / 120.0 + t2 * (-1.0 / 5040.0 + t2 * (1.0 / 362880.0
                      + t2 * (-1.0 / 39916800.0 + t2 * (1.0 / 6227020800.0)))))));
    const double cs = 1.0 + t2 * (-0.5 + t2 * (1.0 / 24.0 + t2 * (-1.0 / 720.0 + t2 * (1.0 / 40320.0
                      + t2 * (-1.0 / 3628800.0 + t2 * (1.0 / 479001600.0))))));
    re = cs * cs - sn * sn;
    im = -2.0 * sn * cs;
}

static const int kExplicitBlock = 1024;   // bins summed together, echo by echo

// The echoes summed one by one (Pattern; bounce) over count bins of phase phi (of tau), delay tau,
// feedback g, diffusion d (nullptr: none): the real and imaginary parts of the classes of positions
// c < pt.panClasses, at re[c * count + j], im[...]; the level, the look-ahead and the pan left out.
// Faded from Tf (lambda > 0) at the true time of each echo.  Echo by echo over the bins (the
// phasors computed together), the levels by products: falling, from echo 0, until every bin is
// under -120 dB or past the response; rising, from the loudest down.
static inline void explicitBlock(const Settings& s, const Pattern& pt, const int count, const double* phi,
                                 const double* tau, const double* g, const double* d, const double Tf,
                                 const double lambda, const double length, double* re, double* im)
{
    const int C = pt.panClasses;
    std::fill(re, re + C * count, 0.0);
    std::fill(im, im + C * count, 0.0);
    double gn[kExplicitBlock], kn[kExplicitBlock], dn[kExplicitBlock], beta[kExplicitBlock], keep[kExplicitBlock],
        dk[kExplicitBlock];
    bool clears[kExplicitBlock];
    for (int j = 0; j < count; ++j)
    {
        dk[j] = d ? d[j] : 0.0;
        clears[j] = dk[j] > 0.0 && s.diffusionClears;
        beta[j] = clears[j] ? clearsBeta(dk[j]) : 0.0;
        keep[j] = dk[j] > 0.0 && !clears[j] ? std::sqrt(1.0 - dk[j]) : 1.0;
        gn[j] = 1.0;
    }
    const double inv2Pi = 0.5 / M_PI;
    if (pt.rise)
    {
        const int end = std::min(pt.riseN, pt.limit);
        for (int n = end - 1; n >= 0; --n)   // the loudest first: g^(N - 1 - n) by products
        {
            const double c = pt.coefs[static_cast<size_t>(n)];
            double* const r = re + (n % C) * count;
            double* const i = im + (n % C) * count;
            for (int j = 0; j < count; ++j)
            {
                const double t = c * tau[j];
                double amp = gn[j];
                if (dk[j] > 0.0)
                    amp *= clears[j] ? 1.0 - beta[j] * std::pow(dk[j], n) : std::pow(keep[j], n + 1);
                if (lambda > 0.0 && t > Tf)
                    amp *= std::exp(-lambda * (t - Tf));
                if (t > length)
                    amp = 0.0;
                double pr, pi;
                turnPhasor(c * phi[j] * inv2Pi, pr, pi);
                r[j] += amp * pr;
                i[j] += amp * pi;
                gn[j] *= g[j];
            }
        }
        return;
    }
    for (int j = 0; j < count; ++j)
    {
        kn[j] = clears[j] ? 1.0 : keep[j];
        dn[j] = 1.0;
    }
    // the clean part of echo n: kn (= keep^(n + 1)) growing, or 1 - beta dn clearing: clean = kn - beta dn,
    // with kn = 1 and keep = 1 when clearing, beta = 0 otherwise
    for (int j = 0; j < count; ++j)
        if (clears[j])
            keep[j] = 1.0;
    double fade[kExplicitBlock];
    for (int n = 0; n < pt.limit; ++n)
    {
        const double c = pt.coefs[static_cast<size_t>(n)];
        double* const __restrict r = re + (n % C) * count;
        double* const __restrict i = im + (n % C) * count;
        double alive = 0.0;
        for (int j = 0; j < count; ++j)   // -120 dB, or past the response: the series ends there
            alive += (c * tau[j] <= length && (n == 0 || gn[j] >= 1e-6)) ? 1.0 : 0.0;
        if (alive == 0.0)   // later echoes: later still, and quieter
            break;
        if (lambda > 0.0)
            for (int j = 0; j < count; ++j)
                fade[j] = std::exp(-lambda * std::max(0.0, c * tau[j] - Tf));
        for (int j = 0; j < count; ++j)
        {
            const double t = c * tau[j];
            const double on = (t <= length && (n == 0 || gn[j] >= 1e-6)) ? 1.0 : 0.0;
            const double amp = on * gn[j] * (kn[j] - beta[j] * dn[j]) * (lambda > 0.0 ? fade[j] : 1.0);
            double pr, pi;
            turnPhasor(c * phi[j] * inv2Pi, pr, pi);
            r[j] += amp * pr;
            i[j] += amp * pi;
            gn[j] *= g[j];
            kn[j] *= keep[j];
            dn[j] *= dk[j];
        }
    }
}

// random generator of the diffuse part (SplitMix64: the same numbers on every computer)
struct SplitMix {
    uint64_t x;
    explicit SplitMix(const uint64_t seed) : x(seed) {}
    uint64_t next()
    {
        uint64_t z = (x += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
};

// adds the diffuse part (header of the file) to the two outputs
static inline void addDiffuse(const Settings& s, const Profiles& p, const Pattern& pt, const Length& len,
                              const double Tf, const double lambda, const bool pan, std::vector<float>* const outs[2])
{
    const double fs = s.fs;
    const int n = static_cast<int>(outs[0]->size());
    int Nf = 256;
    while (Nf < 0.021 * fs)
        Nf *= 2;   // 1024 at 44.1 and 48 kHz
    const int hop = Nf / 4, B = Nf / 2;   // bins 1 .. B - 1 (no DC, no Nyquist)
    const double hopSec = hop / fs;
    const int M = (n + Nf - hop) / hop + 1;   // frame m: samples m hop - (Nf - hop) .. + Nf
    auto start = [&](const int m) { return m * hop - (Nf - hop); };
    const double c0 = (start(0) + 0.5 * Nf) / fs;   // centre of frame 0, s
    const bool pp = s.pingPong;
    const int parities = pt.panClasses;   // classes of positions: 2 for the classic ping-pong, steps

    // power per sample of each output, frame x bin
    std::vector<float> P[2] = { std::vector<float>(static_cast<size_t>(M) * B, 0.0f),
                                std::vector<float>(static_cast<size_t>(M) * B, 0.0f) };
    std::vector<std::vector<double>> env(static_cast<size_t>(parities), std::vector<double>(M));
    bool any = false;
    for (int k = 1; k < B; ++k)
    {
        const double u = uOfFreq(k * fs / Nf);
        const double tau = Profiles::at(p.tau, u), g = Profiles::at(p.g, u), a = Profiles::at(p.a, u);
        const double d = Profiles::at(p.d, u), pn = Profiles::at(p.pan, u);
        if (d <= 0.0 || a <= 0.0)
            continue;
        any = true;
        const double r = 1.0 - d, beta = clearsBeta(d);
        for (int par = 0; par < parities; ++par)
            std::fill(env[par].begin(), env[par].end(), 0.0);
        // the diffuse energies of the echoes at their times
        double gn2 = pt.rise ? pt.gain(g, 0) * pt.gain(g, 0) : 1.0, rn1 = r, dn = 1.0;
        for (int e = 0;; ++e)
        {
            if (e >= pt.limit || (pt.rise && e >= pt.riseN))
                break;
            const double t = (pt.any ? pt.coef(e) : e + firstEcho(s)) * tau + s.lookAhead;
            if (t > len.length + s.lookAhead)
                break;
            const double x = std::max(0.0, (t - c0) / hopSec);
            const int m = static_cast<int>(x);
            if (m >= M - 1)
                break;
            const double c = 1.0 - beta * dn;   // diffusionClears: clean amplitude
            const double v = x - m, E = a * a * gn2 * (s.diffusionClears ? 1.0 - c * c : 1.0 - rn1);
            std::vector<double>& en = env[pp ? (parities == 2 ? (e & 1) : e % parities) : 0];
            en[m] += (1.0 - v) * E;
            en[m + 1] += v * E;
            rn1 *= r;
            dn *= d;
            if (pt.rise)   // rising: up to the last one
            {
                const double ge = pt.gain(g, e + 1);
                gn2 = ge * ge;
                continue;
            }
            gn2 *= g * g;
            if (gn2 < kDiffuseFloor || (s.diffusionClears && gn2 * dn < kDiffuseFloor))
                break;
        }
        // spread after the echoes, faded with the response, to a power per sample
        for (int par = 0; par < parities; ++par)
        {
            // two reservoirs in cascade, each giving out 1 - c of what it holds per frame: what goes
            // in comes out, whatever the time constant (a one-pole filter would not keep the
            // energy while sigma grows)
            double r1 = 0.0, r2 = 0.0;
            for (int m = 0; m < M; ++m)
            {
                const double t = c0 + m * hopSec - s.lookAhead;
                const double sigma = diffuseSpread(s, d, tau, t);
                const double c = sigma > 0.0 ? std::exp(-hopSec / sigma) : 0.0;
                r1 += env[par][m];
                const double o1 = (1.0 - c) * r1;
                r1 -= o1;
                r2 += o1;
                const double o2 = (1.0 - c) * r2;
                r2 -= o2;
                double w = o2 / hop;
                if (Tf >= 0.0 && t > Tf)
                    w *= std::exp(-2.0 * lambda * (t - Tf));
                env[par][m] = w;
            }
        }
        // to the outputs
        for (int ch = 0; ch < 2; ++ch)
        {
            double gain[kMaxClasses];
            std::fill(gain, gain + kMaxClasses, 1.0);
            if (pp)
                for (int par = 0; par < parities; ++par)
                {
                    const double gp = panGain(true, ch, par, pan ? pn : neutralPan(s), parities);
                    gain[par] = gp * gp;
                }
            else if (pan)
            {
                const double gp = panGain(false, ch, 0, pn);
                gain[0] = gp * gp;
            }
            float* const out = P[ch].data() + k;
            for (int m = 0; m < M; ++m)
            {
                double w = gain[0] * env[0][m];
                if (pp)
                    for (int par = 1; par < parities; ++par)
                        w += gain[par] * env[par][m];
                out[static_cast<size_t>(m) * B] = static_cast<float>(w);
            }
        }
    }
    if (!any)
        return;

    // frames of random phase: a different noise for each output
    static const int kPhases = 4096;
    std::vector<float> cosT(kPhases), sinT(kPhases), win(Nf);
    for (int i = 0; i < kPhases; ++i)
    {
        cosT[i] = static_cast<float>(std::cos(2.0 * M_PI * i / kPhases));
        sinT[i] = static_cast<float>(std::sin(2.0 * M_PI * i / kPhases));
    }
    for (int i = 0; i < Nf; ++i)
        win[i] = static_cast<float>(std::sqrt(0.5 * (1.0 - std::cos(2.0 * M_PI * i / Nf))));
    // a frame of variance P per sample: E|X_k|^2 = P / (2 Nf) (the transform is not normalised,
    // a pair of bins gives 2 |X|^2; the squared windows overlap to 2)
    const float norm = static_cast<float>(1.0 / (2.0 * Nf));
    Fft fft(Nf);
    for (int ch = 0; ch < 2; ++ch)
    {
        SplitMix rng(0x5EC7201173A5D1FFull + 0x1000193ull * static_cast<uint64_t>(ch));
        std::vector<float>& out = *outs[ch];
        for (int m = 0; m < M; ++m)
        {
            const float* const pw = P[ch].data() + static_cast<size_t>(m) * B;
            if (std::all_of(pw + 1, pw + B, [](const float v) { return v <= 0.0f; }))
                continue;
            float* const b = fft.buf;
            b[0] = b[1] = 0.0f;
            for (int k = 1; k < B; ++k)
            {
                const float amp = std::sqrt(pw[k] * norm);
                const int i = static_cast<int>(rng.next() >> 52);   // 12 bits
                b[2 * k] = amp * cosT[i];
                b[2 * k + 1] = amp * sinT[i];
            }
            fft.backward();
            const int s0 = start(m);
            for (int i = std::max(0, -s0); i < Nf && s0 + i < n; ++i)
                out[s0 + i] += b[i] * win[i];
        }
    }
}

static inline Response build(const Settings& s)
{
    Response r;
    const Profiles p = profiles(s);
    r.len = lengthOf(s, p);
    const int L = std::max(1, static_cast<int>(std::ceil((r.len.length + s.lookAhead) * s.fs)));
    if (r.len.silent)
    {
        r.h.assign(1, 0.0f);
        return r;
    }
    const int N = nextPowerOf2((r.len.length + s.lookAhead + 0.5 * r.len.fade + kGuard) * s.fs);
    r.fftSize = N;
    const int H = N / 2;
    const double df = s.fs / N;
    const Pattern pt = patternOf(s, p);
    const bool curve = panned(s, p), pp = s.pingPong;
    const bool diffuse = diffused(p), pan = curve || pt.panClasses > 2;   // pan gains (steps: always)
    const bool two = pp || diffuse || pan;   // two outputs

    // profiles at the bins
    std::vector<double> tau(H + 1), g(H + 1), a(H + 1), dd(diffuse ? H + 1 : 0);
    for (int k = 0; k <= H; ++k)
    {
        const double u = uOfFreq(k * df);
        tau[k] = Profiles::at(p.tau, u);
        g[k] = Profiles::at(p.g, u);
        a[k] = Profiles::at(p.a, u);
        if (diffuse)
            dd[k] = Profiles::at(p.d, u);
    }

    // level: minimum phase unless flat
    Fft fft(N);
    const bool flat = std::all_of(p.a.begin(), p.a.end(), [&](const double v) { return v == p.a[0]; });
    std::vector<std::complex<double>> A;
    if (!flat)
    {
        minimumPhase(fft, a);
        A.resize(H + 1);
        A[0] = std::exp(static_cast<double>(fft.buf[0]));
        A[H] = std::exp(static_cast<double>(fft.buf[1]));
        for (int k = 1; k < H; ++k)
            A[k] = std::exp(std::complex<double>(fft.buf[2 * k], fft.buf[2 * k + 1]));
    }

    // pan: gain of output ch for the echoes of class par (parity with the classic ping-pong; steps),
    // constant or a minimum-phase filter; without the curve, the neutral pan
    const int parities = pt.panClasses, classes = pt.classes, steps = pt.panClasses;
    const bool panFlat = pan && (!curve || std::all_of(p.pan.begin(), p.pan.end(), [&](const double v) { return v == p.pan[0]; }));
    const double pan0 = curve ? p.pan[0] : neutralPan(s);
    double panConst[2][kMaxClasses] = {};
    MinimumPhaseFilter panFilter[2][kMaxClasses];
    if (pan)
        for (int ch = 0; ch < 2; ++ch)
            for (int par = 0; par < parities; ++par)
            {
                if (panFlat)
                {
                    panConst[ch][par] = panGain(pp, ch, par, pan0, steps);
                    continue;
                }
                panFilter[ch][par] = minimumPhaseFilter(N, s.fs, [&](const double f) {
                    return panGain(pp, ch, par, Profiles::at(p.pan, uOfFreq(f)), steps);
                });
            }

    const bool cut = r.len.fadeStart >= 0.0;
    const double Tf = r.len.fadeStart;
    const double lambda = cut ? std::log(std::pow(10.0, -kFadeDb / 20.0)) / r.len.fade : 0.0;
    const double twoPi = 2.0 * M_PI;
    // spectra of the two outputs (without pan: of the even and odd echoes with pingPong): the
    // first into fft.buf, the second aside
    std::vector<float> second(two ? N : 0);
    float* const specs[2] = { fft.buf, second.data() };
    const float scale = 1.0f / N;
    // echoes one by one: the phases of all the bins first, then blocks of bins
    std::vector<double> phis(pt.explicitSum ? H + 1 : 0), blockRe, blockIm;
    if (pt.explicitSum)
    {
        double ph = 0.0;
        for (int k = 0; k <= H; ++k)
        {
            if (k > 0)
                ph += twoPi * df * 0.5 * (tau[k - 1] + tau[k]);
            phis[k] = ph;
        }
        blockRe.resize(static_cast<size_t>(pt.panClasses) * kExplicitBlock);
        blockIm.resize(blockRe.size());
    }
    int block0 = 0, blockN = 0;   // the block of bins computed: block0 .. block0 + blockN - 1
    std::complex<double> S[kMaxClasses];   // sums of the classes of echoes at a bin (set at each one)
    double phi = 0.0;
    for (int k = 0; k <= H; ++k)
    {
        if (k > 0)
            phi += twoPi * df * 0.5 * (tau[k - 1] + tau[k]);
        const std::complex<double> e = std::polar(1.0, -std::fmod(phi, twoPi));
        std::complex<double> base = flat ? std::complex<double>(a[k]) : A[k];
        if (!s.echoZero && !pt.explicitSum)
            base *= e;
        // echoSums weighs echo n at (n + 1) tau: one step earlier, the fade from Tf + tau
        const double Tfk = s.echoZero && cut ? Tf + tau[k] : Tf;
        if (pt.explicitSum)
        {
            if (k >= block0 + blockN)
            {
                block0 = k;
                blockN = std::min(kExplicitBlock, H + 1 - k);
                explicitBlock(s, pt, blockN, &phis[k], &tau[k], &g[k], diffuse ? &dd[k] : nullptr, Tf, lambda,
                              r.len.length, blockRe.data(), blockIm.data());
            }
            for (int c = 0; c < pt.panClasses; ++c)
                S[c] = std::complex<double>(blockRe[static_cast<size_t>(c) * blockN + (k - block0)],
                                            blockIm[static_cast<size_t>(c) * blockN + (k - block0)]);
        }
        else if (pt.rise)
            riseSums(s, pt, g[k], diffuse ? dd[k] : 0.0, phi, classes, S, base);
        else if (diffuse && s.diffusionClears)
        {
            // clean echoes a g^n (1 - beta d^n) e^{-j (n + 1) phi}: S(q) - beta S(q d)
            echoSums(g[k] * e, g[k], phi, tau[k], classes, Tfk, lambda, S);
            const double beta = clearsBeta(dd[k]);
            if (beta > 0.0)
            {
                std::complex<double> S2[kMaxClasses];
                const double gd = g[k] * dd[k];
                echoSums(gd * e, gd, phi, tau[k], classes, Tfk, lambda, S2);
                for (int par = 0; par < classes; ++par)
                    S[par] -= beta * S2[par];
            }
        }
        else if (diffuse)
        {
            const double keep = std::sqrt(1.0 - dd[k]);   // the clean part of each echo: r^(n+1)
            const double gk = g[k] * keep;
            echoSums(gk * e, gk, phi, tau[k], classes, Tfk, lambda, S);
            base *= keep;
        }
        else
            echoSums(g[k] * e, g[k], phi, tau[k], classes, Tfk, lambda, S);
        if (!pt.explicitSum && pt.shift > 0.0)
        {
            // swing: the classes at odd places of the grid later by shift tau (with a fade, their
            // weights those of the grid: a small error, only in the fade)
            const std::complex<double> late = std::polar(1.0, -std::fmod(pt.shift * phi, twoPi));
            for (int c = 0; c < classes; ++c)
                if (pt.swung(c))
                    S[c] *= late;
            if (classes > parities)   // the swing alone: its two classes are one output
                S[0] += S[1];
        }
        if (s.lookAhead > 0.0)
            base *= std::polar(1.0, -std::fmod(twoPi * k * df * s.lookAhead, twoPi));
        std::complex<double> out[2];
        if (!pan)
        {
            out[0] = base * S[0];
            out[1] = pp ? base * S[1] : out[0];
        }
        else
            for (int ch = 0; ch < 2; ++ch)
            {
                std::complex<double> sum = 0.0;
                for (int par = 0; par < parities; ++par)
                    sum += S[par] * (panFlat ? std::complex<double>(panConst[ch][par])
                                             : std::complex<double>(panFilter[ch][par].at(k)));
                out[ch] = base * sum;
            }
        for (int ch = 0; ch < (two ? 2 : 1); ++ch)
        {
            const std::complex<double>& h = out[ch];
            float* const b = specs[ch];
            if (k == 0)
                b[0] = static_cast<float>(h.real()) * scale;
            else if (k == H)
                b[1] = static_cast<float>(h.real()) * scale;
            else
            {
                b[2 * k] = static_cast<float>(h.real()) * scale;
                b[2 * k + 1] = static_cast<float>(h.imag()) * scale;
            }
        }
    }
    // the responses: n samples, the diffuse part, a fade at the end
    std::vector<float>* const outs[2] = { &r.h, &r.h2 };
    const int n = std::min(L, N);
    for (int ch = 0; ch < (two ? 2 : 1); ++ch)
    {
        if (ch == 1)
            std::copy(second.begin(), second.end(), fft.buf);
        fft.backward();
        outs[ch]->assign(fft.buf, fft.buf + n);
    }
    if (diffuse)
        addDiffuse(s, p, pt, r.len, Tf, lambda, curve, outs);
    for (int ch = 0; ch < (two ? 2 : 1); ++ch)
    {
        std::vector<float>& out = *outs[ch];
        const int f = std::min(n, static_cast<int>(kEndFade * s.fs));
        for (int i = 0; i < f; ++i)
        {
            const double c = std::cos(0.5 * M_PI * (i + 1) / f);
            out[n - f + i] *= static_cast<float>(c * c);
        }
    }
    return r;
}

} // namespace spectrolite

#endif
