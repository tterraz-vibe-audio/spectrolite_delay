/*
 * Spectrolite Delay - the curves drawn by the user over the frequency: delay, feedback, level,
 * diffusion and pan of the echoes (DelayCurves).  Taken from the envelopes of Thumpsten (plugin/UserEnvelope.hpp).
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Points (u, y): u in [0, 1], the frequency f = 20 Hz x 1000^u (log scale, 20 Hz to 20 kHz),
 * increasing, the first at 0 and the last at 1; y in [0, 1].  Between two points, the curve
 * y0 + (y1 - y0) s(v), v in [0, 1] along the segment, s(v) = expm1(a v) / expm1(a),
 * a = kSteep * tension * sign(y0 - y1): tension 0 is a straight line, > 0 bows the segment
 * upwards, < 0 downwards, whatever its direction.  Below 20 Hz and above 20 kHz the curve keeps
 * the value of its end.
 * Meaning of y (DelayIR.hpp):
 *   delay      tau = y x Range (ms, or beats with Sync);
 *   feedback   g = kMaxFeedback y;
 *   level      a = 10^((66 y - 60) / 20): -60 dB to +6 dB, 0 dB at y = 10/11; y = 0: silence;
 *   diffusion  d = y: 0 clean echoes .. 1 all of them turned into a diffuse tail (reverb);
 *   pan        p = 2 y - 1: -1 left .. 0 centre (y = 0.5) .. +1 right.
 * Text of a curve: "u:y:t u:y:t ..." (t: tension of the segment that starts at the point; that of
 * the last point is 0), numbers in the classic locale, read back to the bit.
 * DelayCurves (plugin state, presets): "delay=<curve>|feedback=<curve>|level=<curve>|diffusion=<curve>
 * |pan=<curve>"; a curve left out keeps its default (diffusion 0 and pan centre: the response of
 * the first version, before these two curves).
 */
#ifndef SPECTROLITE_CURVE_HPP_INCLUDED
#define SPECTROLITE_CURVE_HPP_INCLUDED

#include <algorithm>
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>
#include <string>

namespace spectrolite {

static constexpr double kLowHz = 20.0, kHighHz = 20000.0;
static constexpr double kMaxFeedback = 0.95;
static constexpr double kLevelRangeDb = 66.0, kLevelFloorDb = -60.0;
static constexpr float kLevelUnity = 10.0f / 11.0f;   // y of 0 dB

static inline double freqOfU(const double u) { return kLowHz * std::pow(kHighHz / kLowHz, u); }
static inline double uOfFreq(const double f)
{
    return f <= kLowHz ? 0.0 : f >= kHighHz ? 1.0 : std::log(f / kLowHz) / std::log(kHighHz / kLowHz);
}
static inline double feedbackOf(const double y) { return kMaxFeedback * std::min(1.0, std::max(0.0, y)); }
static inline double levelOf(const double y)
{
    return y <= 0.0 ? 0.0 : std::pow(10.0, (kLevelRangeDb * std::min(1.0, y) + kLevelFloorDb) / 20.0);
}
static inline double diffusionOf(const double y) { return std::min(1.0, std::max(0.0, y)); }
static inline double panOf(const double y) { return 2.0 * std::min(1.0, std::max(0.0, y)) - 1.0; }

struct Curve
{
    static const int kMaxPoints = 32;
    static constexpr double kSteep = 10.0;   // |a| at tension +-1: the middle of a segment at 0.7 %
    static constexpr float kMinGap = 1e-3f;  // between two points: 0.01 octave

    int count = 2;
    float u[kMaxPoints] = { 0.0f, 1.0f };
    float y[kMaxPoints] = { 0.0f, 0.0f };
    float t[kMaxPoints] = {};   // tension of the segment [i, i + 1], -1..1

    Curve() = default;
    explicit Curve(const float flat) { y[0] = y[1] = flat; }

    bool operator==(const Curve& o) const
    {
        if (count != o.count)
            return false;
        for (int i = 0; i < count; ++i)
            if (u[i] != o.u[i] || y[i] != o.y[i] || t[i] != o.t[i])
                return false;
        return true;
    }
    bool operator!=(const Curve& o) const { return !(*this == o); }

    // shape of a segment: 0 at v = 0, 1 at v = 1
    static double shape(const double v, const double a)
    {
        return std::fabs(a) < 1e-6 ? v : std::expm1(a * v) / std::expm1(a);
    }

    // signed steepness of segment i
    double steepness(const int i) const
    {
        const double d = static_cast<double>(y[i]) - y[i + 1];
        return d == 0.0 ? 0.0 : kSteep * t[i] * (d > 0.0 ? 1.0 : -1.0);
    }

    // value at x (u scale; clamped)
    double at(const double x) const
    {
        if (x <= u[0])
            return y[0];
        for (int i = 0; i + 1 < count; ++i)
            if (x <= u[i + 1])
            {
                const double v = (x - u[i]) / (static_cast<double>(u[i + 1]) - u[i]);
                return y[i] + (static_cast<double>(y[i + 1]) - y[i]) * shape(v, steepness(i));
            }
        return y[count - 1];
    }

    // brings any content back to a valid curve: 2..kMaxPoints points, the ends at 0 and 1,
    // u increasing by at least kMinGap (points too close dropped), y and t in range
    void sanitize()
    {
        if (count < 2 || count > kMaxPoints)
        {
            *this = Curve();
            return;
        }
        for (int i = 0; i < count; ++i)
        {
            if (!std::isfinite(u[i])) u[i] = 0.0f;
            y[i] = std::isfinite(y[i]) ? std::min(1.0f, std::max(0.0f, y[i])) : 0.0f;
            t[i] = std::isfinite(t[i]) ? std::min(1.0f, std::max(-1.0f, t[i])) : 0.0f;
        }
        u[0] = 0.0f;
        u[count - 1] = 1.0f;
        int k = 1;
        for (int i = 1; i + 1 < count; ++i)
            if (u[i] >= u[k - 1] + kMinGap && u[i] <= 1.0f - kMinGap)
            {
                u[k] = u[i]; y[k] = y[i]; t[k] = t[i];
                ++k;
            }
        u[k] = 1.0f; y[k] = y[count - 1]; t[k] = 0.0f;
        count = k + 1;
    }

    // a point added at x (inside, not too close to another one): its index, or -1
    int insert(const float x, const float value)
    {
        if (count >= kMaxPoints)
            return -1;
        int i = 1;
        while (i < count && u[i] < x)
            ++i;
        if (i >= count || x < u[i - 1] + kMinGap || x > u[i] - kMinGap)
            return -1;
        for (int j = count; j > i; --j)
        {
            u[j] = u[j - 1]; y[j] = y[j - 1]; t[j] = t[j - 1];
        }
        u[i] = x;
        y[i] = std::min(1.0f, std::max(0.0f, value));
        t[i] = t[i - 1];   // the segment cut in two keeps its tension on both sides
        ++count;
        return i;
    }

    // removes an inner point
    void erase(const int i)
    {
        if (i <= 0 || i >= count - 1)
            return;
        for (int j = i; j + 1 < count; ++j)
        {
            u[j] = u[j + 1]; y[j] = y[j + 1]; t[j] = t[j + 1];
        }
        --count;
        t[count - 1] = 0.0f;
    }

    std::string toString() const
    {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.precision(9);   // floats read back to the bit
        for (int i = 0; i < count; ++i)
            out << (i ? " " : "") << u[i] << ':' << y[i] << ':' << (i + 1 < count ? t[i] : 0.0f);
        return out.str();
    }

    // from toString(); false (curve unchanged) if the text is invalid
    bool fromString(const char* const text)
    {
        if (text == nullptr)
            return false;
        Curve e;
        e.count = 0;
        std::istringstream in(text);
        in.imbue(std::locale::classic());
        std::string item;
        while (in >> item)
        {
            if (e.count == kMaxPoints)
                return false;
            std::istringstream p(item);
            p.imbue(std::locale::classic());
            char c1 = 0, c2 = 0;
            float a, b, c;
            if (!(p >> a >> c1 >> b >> c2 >> c) || c1 != ':' || c2 != ':')
                return false;
            e.u[e.count] = a; e.y[e.count] = b; e.t[e.count] = c;
            ++e.count;
        }
        if (e.count < 2)
            return false;
        e.sanitize();
        *this = e;
        return true;
    }
};

enum { kCurveDelay = 0, kCurveFeedback, kCurveLevel, kCurveDiffusion, kCurvePan, kCurveCount };
static const char* const kCurveKeys[kCurveCount] = { "delay", "feedback", "level", "diffusion", "pan" };
static const float kCurveDefaults[kCurveCount] = { 0.3f, 0.4f, kLevelUnity, 0.0f, 0.5f };

struct DelayCurves
{
    Curve c[kCurveCount] = { Curve(kCurveDefaults[0]), Curve(kCurveDefaults[1]), Curve(kCurveDefaults[2]),
                             Curve(kCurveDefaults[3]), Curve(kCurveDefaults[4]) };

    bool operator==(const DelayCurves& o) const
    {
        for (int k = 0; k < kCurveCount; ++k)
            if (c[k] != o.c[k])
                return false;
        return true;
    }
    bool operator!=(const DelayCurves& o) const { return !(*this == o); }

    std::string toString() const
    {
        std::string s;
        for (int k = 0; k < kCurveCount; ++k)
            s += (k ? "|" : "") + std::string(kCurveKeys[k]) + "=" + c[k].toString();
        return s;
    }

    // from toString(); unknown keys ignored, curves left out at their default; false if invalid
    // (then all at their default)
    bool fromString(const char* const text)
    {
        *this = DelayCurves();
        if (text == nullptr)
            return true;
        DelayCurves r;
        const std::string all(text);
        size_t a = 0;
        while (a < all.size())
        {
            size_t b = all.find('|', a);
            if (b == std::string::npos)
                b = all.size();
            const std::string field = all.substr(a, b - a);
            a = b + 1;
            const size_t eq = field.find('=');
            if (eq == std::string::npos)
                return false;
            for (int k = 0; k < kCurveCount; ++k)
                if (field.compare(0, eq, kCurveKeys[k]) == 0 && eq == std::strlen(kCurveKeys[k])
                    && !r.c[k].fromString(field.c_str() + eq + 1))
                    return false;
        }
        *this = r;
        return true;
    }
};

} // namespace spectrolite

#endif
