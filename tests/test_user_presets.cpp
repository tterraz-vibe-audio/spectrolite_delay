/*
 * Spectrolite Delay - tests of the presets saved by the user (settings and curves).
 * Run with HOME / XDG_CONFIG_HOME (Linux) or APPDATA (Windows) pointing to an empty folder.
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "SpectroliteUserPresets.hpp"

#include <clocale>
#include <cstdio>

using namespace SpectroliteUserPresets;
using spectrolite::Curve;
using spectrolite::DelayCurves;

static int failures = 0;

static void check(const bool ok, const char* const what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

// the bypass is not saved
static bool sameValues(const float* const a, const float* const b)
{
    for (int i = 0; i < kPresetParamCount; ++i)
        if (isPresetParam(i) && a[i] != b[i])
            return false;
    return true;
}

static DelayCurves factoryCurves(const int i)
{
    DelayCurves c;
    c.fromString(kSpectrolitePresets[i].curves);
    return c;
}

int main()
{
    // a host may set a locale with a decimal comma: the files must not depend on it
    const bool comma = std::setlocale(LC_ALL, "fr_FR.UTF-8") != nullptr;
    std::printf("locale with a decimal comma: %s\n", comma ? "yes" : "not available");

    check(list().empty(), "no preset at first");

    check(validName("My delay 2"), "valid name");
    check(!validName("") && !validName(" lead") && !validName("lead ") && !validName("lead."),
          "empty name, leading or trailing space or dot refused");
    check(!validName("a/b") && !validName("a:b") && !validName("a?") && !validName("tab\tname"),
          "forbidden characters refused");
    check(!validName("CON") && !validName("com1") && !validName("nul.txt") && validName("Console"),
          "reserved Windows names refused");
    check(!validName("abcdefghijklmnopqrstuvwxy"), "name longer than 24 characters refused");
    const DelayCurves def;
    check(!save("Default", kSpectrolitePresets[0].values, def) && !save("laser", kSpectrolitePresets[0].values, def),
          "factory names refused");

    // every parameter away from its default, odd values; curves with the most points
    float a[kPresetParamCount], b[kPresetParamCount];
    for (int i = 0; i < kPresetParamCount; ++i)
    {
        const SpectroliteRange& q = kSpectroliteRanges[i];
        a[i] = q.min + (q.max - q.min) * std::fmod(0.123457f + 0.031f * i, 1.0f);
        b[i] = q.min;   // the other end
    }
    a[kParamSync] = 1.0f;
    a[kParamBeats] = 5.0f;
    a[kParamGrid] = 2.0f;
    a[kParamBypass] = b[kParamBypass] = 0.0f;
    DelayCurves full;
    for (int k = 0; k < spectrolite::kCurveCount; ++k)
    {
        Curve& e = full.c[k];
        e = Curve(0.1234567f * (k + 1));
        for (int n = 1; e.count < Curve::kMaxPoints; ++n)
            e.insert(std::fmod(0.0123457f * n * 7.0f, 1.0f) * 0.98f + 0.01f, std::fmod(0.3333333f * n, 1.0f));
        for (int i = 0; i + 1 < e.count; ++i)
            e.t[i] = std::fmod(0.1234567f * i, 2.0f) - 1.0f;
    }
    check(full.c[0].count == Curve::kMaxPoints, "curves with the most points");
    check(save("Bright", a, full), "save (all the parameters, the longest curves)");
    float r[kPresetParamCount] = { 0 };
    DelayCurves rc;
    check(load("Bright", r, rc) && sameValues(a, r), "values read back exactly");
    check(rc == full, "curves read back exactly");

    check(save("aggressive", b, def) && save("Calm", kSpectrolitePresets[2].values, factoryCurves(2)), "save two more");
    const std::vector<std::string> names = list();
    check(names.size() == 3 && names[0] == "aggressive" && names[1] == "Bright" && names[2] == "Calm",
          "list sorted without case");
    check(load("Calm", r, rc) && rc == factoryCurves(2) && rc != def, "curves of a factory preset kept");

    check(save("bright", b, def) && list().size() == 3 && list()[1] == "bright" && load("bright", r, rc)
          && sameValues(b, r) && rc == def, "same name with another case replaces the preset");

    check(erase("Calm") && list().size() == 2 && !load("Calm", r, rc), "delete");
    check(!erase("Calm"), "delete a missing preset fails");

    // hand-written file: missing keys take the default, unknown lines are ignored, values are
    // clamped, CRLF ends of line, invalid curves: the defaults
    std::FILE* const f = openPreset("Hand", true);
    check(f != nullptr, "open for writing");
    if (f != nullptr)
    {
        std::fputs("# comment\r\nvolume=11\r\nlowcut=5000\r\nwidth=40.5\r\nmix=x\r\ncurves=nonsense\r\n", f);
        std::fclose(f);
    }
    bool ok = load("Hand", r, rc) && r[kParamLowCut] == 1000.0f && r[kParamWidth] == 40.5f && rc == def;
    for (int i = 0; i < kPresetParamCount; ++i)
        if (i != kParamLowCut && i != kParamWidth)
            ok = ok && r[i] == kSpectroliteRanges[i].def;
    check(ok, "missing keys: default, unknown lines ignored, clamped, invalid curves: defaults");

    // files that are not presets are not listed
#ifdef _WIN32
    std::FILE* const g = _wfopen((folder() + L"\\notes.txt").c_str(), L"wb");
#else
    std::FILE* const g = std::fopen((folder() + "/notes.txt").c_str(), "wb");
#endif
    if (g != nullptr)
        std::fclose(g);
    check(list().size() == 3, "other files ignored");

    std::printf("%s\n", failures == 0 ? "all user preset tests passed" : "USER PRESET TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
