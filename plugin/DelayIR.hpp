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
 *
 * Diffusion d(f) (0 everywhere: none of what follows, the response above to the bit).  Echo n
 * keeps the part r^(n+1) of its energy as a clean echo (r = 1 - d): q and the level above are
 * multiplied by sqrt(r) (still a geometric series).  The rest, a^2 g^2n (1 - r^(n+1)), becomes
 * noise (addDiffuse): on a short-time Fourier grid (sqrt-Hann frames of 21 ms, hop 1/4), each bin
 * gathers the energies of its echoes at their times, spread by two leaking reservoirs in cascade
 * (a gamma kernel: the energy starts at the echo and spreads after it, all of it kept) whose time constant
 * sigma = kDiffuseSpread d sqrt(tau t) grows along the response: the first echoes stay put, the
 * later ones melt into a continuous tail.  The energy of each echo is kept: diffusion changes the
 * texture, not the length nor the level.  Frames of random phase (fixed seeds, the same on every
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

// gain of the pan for output ch (0 left, 1 right) and echoes of parity par (pingPong) at pan p
static inline double panGain(const bool pingPong, const int ch, const int par, const double p)
{
    double gl, gr;
    if (pingPong)
        pointGains(par == 0 ? evenPosition(p) : oddPosition(p), gl, gr);
    else
        balanceGains(p, gl, gr);
    return ch == 0 ? gl : gr;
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
        double ti = (n + 1.0) * p.tau[i];
        if (p.d[i] > 0.0)   // the diffuse tail goes on after the last echo
            ti += 6.0 * diffuseSpread(p.d[i], p.tau[i], ti);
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

static const int kPanFft = 32768;   // grid of the minimum-phase filters of the pan

// minimum-phase filter on the N / 2 + 1 bins of a response of rate fs, of magnitude gain(f) (a
// smooth function of the log frequency): computed on kPanFft points, its log spectrum (log of the
// magnitude, continuous phase) interpolated linearly
template <class Gain>
static inline std::vector<std::complex<float>> minimumPhaseFilter(const int N, const double fs, Gain gain)
{
    const int n = std::min(N, kPanFft), h = n / 2, H = N / 2;
    Fft small(n);
    std::vector<double> mag(h + 1);
    for (int k = 0; k <= h; ++k)
        mag[k] = gain(k * fs / n);
    minimumPhase(small, mag);
    std::vector<std::complex<float>> lg(h + 1);
    lg[0] = small.buf[0];
    lg[h] = small.buf[1];
    for (int k = 1; k < h; ++k)
        lg[k] = std::complex<float>(small.buf[2 * k], small.buf[2 * k + 1]);
    std::vector<std::complex<float>> f(H + 1);
    const double step = static_cast<double>(n) / N;
    for (int k = 0; k <= H; ++k)
    {
        const double x = k * step;
        const int i = std::min(h - 1, static_cast<int>(x));
        const float v = static_cast<float>(x - i);
        f[k] = std::exp(lg[i] + v * (lg[i + 1] - lg[i]));
    }
    return f;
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
static inline void addDiffuse(const Settings& s, const Profiles& p, const Length& len, const double Tf,
                              const double lambda, const bool pan, std::vector<float>* const outs[2])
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
    const int parities = pp ? 2 : 1;

    // power per sample of each output, frame x bin
    std::vector<float> P[2] = { std::vector<float>(static_cast<size_t>(M) * B, 0.0f),
                                std::vector<float>(static_cast<size_t>(M) * B, 0.0f) };
    std::vector<double> env[2] = { std::vector<double>(M), std::vector<double>(M) };
    bool any = false;
    for (int k = 1; k < B; ++k)
    {
        const double u = uOfFreq(k * fs / Nf);
        const double tau = Profiles::at(p.tau, u), g = Profiles::at(p.g, u), a = Profiles::at(p.a, u);
        const double d = Profiles::at(p.d, u), pn = Profiles::at(p.pan, u);
        if (d <= 0.0 || a <= 0.0)
            continue;
        any = true;
        const double r = 1.0 - d;
        for (int par = 0; par < parities; ++par)
            std::fill(env[par].begin(), env[par].end(), 0.0);
        // the diffuse energies of the echoes at their times
        double gn2 = 1.0, rn1 = r;
        for (int e = 0;; ++e)
        {
            const double t = (e + 1) * tau + s.lookAhead;
            if (t > len.length + s.lookAhead)
                break;
            const double x = std::max(0.0, (t - c0) / hopSec);
            const int m = static_cast<int>(x);
            if (m >= M - 1)
                break;
            const double v = x - m, E = a * a * gn2 * (1.0 - rn1);
            std::vector<double>& en = env[pp ? (e & 1) : 0];
            en[m] += (1.0 - v) * E;
            en[m + 1] += v * E;
            gn2 *= g * g;
            rn1 *= r;
            if (gn2 < kDiffuseFloor)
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
                const double sigma = diffuseSpread(d, tau, t);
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
            double gain[2] = { 1.0, 1.0 };
            if (pp)
                for (int par = 0; par < 2; ++par)
                {
                    const double gp = panGain(true, ch, par, pan ? pn : neutralPan(s));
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
                    w += gain[1] * env[1][m];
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
    const bool diffuse = diffused(p), pan = panned(s, p), pp = s.pingPong;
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

    // pan: gain of output ch for the echoes of parity par, constant or a minimum-phase filter
    const int parities = pp ? 2 : 1;
    const bool panFlat = pan && std::all_of(p.pan.begin(), p.pan.end(), [&](const double v) { return v == p.pan[0]; });
    double panConst[2][2] = {};
    std::vector<std::complex<float>> panFilter[2][2];
    if (pan)
        for (int ch = 0; ch < 2; ++ch)
            for (int par = 0; par < parities; ++par)
            {
                if (panFlat)
                {
                    panConst[ch][par] = panGain(pp, ch, par, p.pan[0]);
                    continue;
                }
                panFilter[ch][par] = minimumPhaseFilter(N, s.fs, [&](const double f) {
                    return panGain(pp, ch, par, Profiles::at(p.pan, uOfFreq(f)));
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
    double phi = 0.0;
    for (int k = 0; k <= H; ++k)
    {
        if (k > 0)
            phi += twoPi * df * 0.5 * (tau[k - 1] + tau[k]);
        const std::complex<double> e = std::polar(1.0, -std::fmod(phi, twoPi));
        std::complex<double> S[2];
        std::complex<double> base = (flat ? std::complex<double>(a[k]) : A[k]) * e;
        if (diffuse)
        {
            const double keep = std::sqrt(1.0 - dd[k]);   // the clean part of each echo: r^(n+1)
            const double gk = g[k] * keep;
            echoSums(gk * e, gk, phi, tau[k], parities, Tf, lambda, S);
            base *= keep;
        }
        else
            echoSums(g[k] * e, g[k], phi, tau[k], parities, Tf, lambda, S);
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
                                             : std::complex<double>(panFilter[ch][par][k]));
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
        addDiffuse(s, p, r.len, Tf, lambda, pan, outs);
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
