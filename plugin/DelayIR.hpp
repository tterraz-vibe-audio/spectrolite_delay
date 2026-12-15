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
 * so that the group delay of echo n is exactly (n + 1) tau(f).  A(f) is the minimum-phase filter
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
 */
#ifndef SPECTROLITE_DELAY_IR_HPP_INCLUDED
#define SPECTROLITE_DELAY_IR_HPP_INCLUDED

#include "Curve.hpp"
#include "pffft/pffft.h"

#include <algorithm>
#include <cmath>
#include <complex>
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
    double lookAhead = 0.0;    // s: the whole response later by this (room for what comes before t = 0)
};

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
    std::vector<double> tau, g, a;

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
    for (int i = 0; i < kGrid; ++i)
    {
        const double u = static_cast<double>(i) / (kGrid - 1);
        p.tau[i] = delaySeconds(s, s.curves.c[kCurveDelay].at(u));
        p.g[i] = feedbackOf(s.curves.c[kCurveFeedback].at(u));
        p.a[i] = levelOf(s.curves.c[kCurveLevel].at(u));
    }
    const double sigma = s.smooth * (kGrid - 1) / std::log2(kHighHz / kLowHz);
    smoothProfile(p.tau, sigma);
    smoothProfile(p.g, sigma);
    smoothProfile(p.a, sigma);
    return p;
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
    double t = 0.0;
    for (int i = 0; i < kGrid; ++i)
    {
        if (p.a[i] <= thresh)
            continue;
        const double n = p.g[i] > 0.0 ? std::floor(std::log(thresh / p.a[i]) / std::log(p.g[i])) : 0.0;
        t = std::max(t, (n + 1.0) * p.tau[i]);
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
    std::vector<float> h;   // samples (with pingPong: the even echoes)
    std::vector<float> h2;  // with pingPong: the odd echoes (same length), otherwise empty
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

// Sums of the echoes n = p, p + d, p + 2d, ... (d = 1: all, p = 0; d = 2: p = 0 and 1) of
// weight q^n w_n, q = g e^{-j phi}: w_n = 1, or with a fade from Tf (lambda > 0), w_n = 1 for the
// echoes before n0 = floor(Tf / tau) and w0 r^(n - n0) from n0 on (r = e^{-lambda tau},
// w0 = e^{-lambda ((n0 + 1) tau - Tf)}): two geometric series.  S[p] for p < d.
static inline void echoSums(const std::complex<double> q, const double g, const double phi, const double tau,
                            const int d, const double Tf, const double lambda, std::complex<double> S[2])
{
    const std::complex<double> qd = d == 1 ? q : q * q;
    const std::complex<double> one = 1.0 / (1.0 - qd);
    S[0] = one;
    S[1] = q * one;
    if (lambda <= 0.0 || tau <= 0.0)
        return;
    if (g <= 0.0)   // the only echo, n = 0, at tau
    {
        if (Tf < tau)
            S[0] = std::exp(-lambda * (tau - Tf));
        return;
    }
    const double n0 = std::floor(Tf / tau);
    const double gn0 = std::pow(g, n0);
    if (gn0 <= 1e-12)   // the echoes after Tf: below -240 dB
        return;
    const double r = std::exp(-lambda * tau), w0 = std::exp(-lambda * ((n0 + 1.0) * tau - Tf));
    const std::complex<double> qr = q * r;
    const std::complex<double> tail = w0 / (1.0 - (d == 1 ? qr : qr * qr));
    for (int p = 0; p < d; ++p)
    {
        const double heads = n0 > p ? std::ceil((n0 - p) / d) : 0.0;   // echoes n = p (mod d) before n0
        const double n1 = p + d * heads;                                // the first one from n0 on
        // q^(d heads), the phase reduced first (large n)
        const std::complex<double> qh = (d * heads == n0 ? gn0 : std::pow(g, d * heads))
                                        * std::polar(1.0, -std::fmod(d * heads * phi, 2.0 * M_PI));
        const std::complex<double> qp = p == 0 ? std::complex<double>(1.0) : q;   // q^p
        S[p] = qp * (1.0 - qh) * one + (n1 == n0 ? qp * qh * tail : qp * qh * tail * std::pow(r, n1 - n0));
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

    // profiles at the bins
    std::vector<double> tau(H + 1), g(H + 1), a(H + 1);
    for (int k = 0; k <= H; ++k)
    {
        const double u = uOfFreq(k * df);
        tau[k] = Profiles::at(p.tau, u);
        g[k] = Profiles::at(p.g, u);
        a[k] = Profiles::at(p.a, u);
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

    const bool cut = r.len.fadeStart >= 0.0;
    const double Tf = r.len.fadeStart;
    const double lambda = cut ? std::log(std::pow(10.0, -kFadeDb / 20.0)) / r.len.fade : 0.0;
    const double twoPi = 2.0 * M_PI;
    const int d = s.pingPong ? 2 : 1;
    // spectra of the echoes n = parity (mod d): parity 0 into fft.buf, parity 1 kept aside
    std::vector<float> odd(d == 2 ? N : 0);
    float* const specs[2] = { fft.buf, odd.data() };
    const float scale = 1.0f / N;
    double phi = 0.0;
    for (int k = 0; k <= H; ++k)
    {
        if (k > 0)
            phi += twoPi * df * 0.5 * (tau[k - 1] + tau[k]);
        const std::complex<double> e = std::polar(1.0, -std::fmod(phi, twoPi));
        std::complex<double> S[2];
        echoSums(g[k] * e, g[k], phi, tau[k], d, Tf, lambda, S);
        std::complex<double> base = (flat ? std::complex<double>(a[k]) : A[k]) * e;
        if (s.lookAhead > 0.0)
            base *= std::polar(1.0, -std::fmod(twoPi * k * df * s.lookAhead, twoPi));
        for (int parity = 0; parity < d; ++parity)
        {
            const std::complex<double> h = base * S[parity];
            float* const b = specs[parity];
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
    // the responses: n samples, a fade at the end
    std::vector<float>* const outs[2] = { &r.h, &r.h2 };
    const int n = std::min(L, N);
    for (int parity = 0; parity < d; ++parity)
    {
        if (parity == 1)
            std::copy(odd.begin(), odd.end(), fft.buf);
        fft.backward();
        std::vector<float>& out = *outs[parity];
        out.assign(fft.buf, fft.buf + n);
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
