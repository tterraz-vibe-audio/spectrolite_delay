/*
 * Spectrolite Delay - user interface (DPF / NanoVG).
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Everything is drawn in a logical 1400 x 760 space, scaled to the window size (resizable,
 * aspect ratio kept).  Taken from Noise Padifier (header, presets, A / B, themes, knobs, lists,
 * tooltips) and Thumpsten (drawn curves).
 *   1 CURVES (left): the curves drawn over the frequency (log, 20 Hz - 20 kHz), DELAY | FEEDBACK |
 *     LEVEL | DIFFUSION | PAN chosen at the top, the others drawn thin; drag a point (Shift: fine), drag the small
 *     diamond of a segment for its tension, double-click to add a point, double-click or
 *     right-click a point to remove it, double-click an end: the curve flat at its default.  The
 *     curve heard (smoothed by SMOOTH, delays rounded by GRID) is drawn dashed.  Below, the values
 *     at the frequency under the mouse.  The curves are the state "curves" (Curve.hpp), part of
 *     the presets and of the A / B sets.
 *   2 TIME: SYNC, RANGE (ms) or BEATS, GRID, TEMPO (Sync without host tempo), SMOOTH.
 *   3 TONE & STEREO: low cut, high cut, width of the delay, PING-PONG, PAN CURVE (the PAN curve used).
 *   below, ECHOES: the echoes (time against frequency: each echo n at (n + 1) tau(f), or n tau(f)
 *     with AT 0, level a g^n, down to -48 dB, its diffuse part as a haze; an image made again only
 *     when the settings or the theme change), the length of the response over it.
 *   4 PATTERN (after 1.1.0): FIRST ECHO AT 0, BLUR GROWS | CLEARS (direction of the diffusion), SWING,
 *     BOUNCE, SERIES FALL | RISE, the pattern in words.
 *   5 DUCKING (as in Tinplate; after 1.0.0): DUCK, THRESHOLD, ATTACK, RELEASE, meter CUT (the cut of
 *     the delay now).
 *   6 MIX (as in Tinplate): faders DRY, DELAY, OUTPUT, the link between DRY and DELAY (linked:
 *     both views of the parameter Mix, equal power), meters IN, DELAY, OUT.
 * Knobs and faders: drag vertically (Shift = fine), mouse wheel, double-click or Ctrl+click = default,
 * right-click = type a value (Enter / Escape).  Lists: click, wheel.  Every control has a tooltip.
 * A / B: two sets of settings to compare, curves included (header: A | B, copy to the other); the
 * inactive one is saved with the project (DPF state "ab").
 * Presets: drop-down list in the header, factory presets then the presets saved by the user
 * (SpectroliteUserPresets.hpp, curves included).
 * Two themes, Schiller (dark: the play of colours of labradorite) and Frost (light), switched in
 * the header; a preference of the user (SpectrolitePrefs.hpp), not saved with the project.
 * RANDOM: every setting but Bypass, Tempo, Output, Link, the ducking, Echo 0, Blur and the pattern (Swing,
 * Rise, Steps, Bounce), and the five curves, drawn at random.
 */

#include "DistrhoUI.hpp"
#include "Convolver.hpp"
#include "SpectroliteParams.hpp"
#include "SpectrolitePrefs.hpp"
#include "SpectroliteUserPresets.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <locale>
#include <random>
#include <sstream>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

using DGL_NAMESPACE::Color;
using spectrolite::Curve;
using spectrolite::DelayCurves;

static const float kW = DISTRHO_UI_DEFAULT_WIDTH;
static const float kH = 760.0f;
static const float kPi = 3.14159265358979f;
static const float kArcStart = 0.75f * kPi;
static const float kArcSweep = 1.5f * kPi;

// ------------------------------------------------------------------------------------------------
// Themes: every colour of the interface.  Schiller (dark: blue-grey stone with the blue, teal and
// gold flashes of labradorite) and Frost (light: pale blue-grey, deep blue and amber accents).

struct Theme {
    // background, header, panels
    Color bg0, bg1, bgGlow, header0, header1, headerLine, panel0, panel1, panelEdge, panelShadow, divider;
    // text: normal, secondary, faint, on an accent fill
    Color text, dim, faint, onAccent;
    // accents: lavender (hot), amber (gold), dark violet (deep)
    Color hot, gold, deep, arrow, brandGlow;
    // buttons, LEDs, segmented selectors, recessed wells
    Color btnOn0, btnOn1, btnOff0, btnOff1, btnOnEdge, ledGlow, ledGlowEnd, ledOn, ledOff;
    Color well, plot, deepWell, hoverEdge, sel0, sel1;
    // knobs
    Color knobShadow, knob0, knob1, knobIn0, knobIn1, knobEdge, arcGlow, arcGlowActive, pointerGlow, pointer;
    // plots, meters
    Color grid, gridZero, curveGlow, tone, meterEdge;
    // tooltip; label of the Bypass button when bypassed
    Color tipBg, tipEdge, bypassText;
    // levels of the time-frequency map above the plot colour (-32, -16, 0 dB), also the meters
    Color map1, map2, map3;
    // sheen of the panels and header: diagonal sheen0 -> sheen1, glint sheen2 from the top left
    // (all transparent: none)
    Color sheen0, sheen1, sheen2;
};

static Color transparent(const Color& c)
{
    Color t(c);
    t.alpha = 0.0f;
    return t;
}

static const Theme kThemes[SpectrolitePrefs::kThemeCount] = {
    {   // Schiller
        Color(10, 13, 17), Color(24, 30, 37), Color(80, 170, 210, 0.14f), Color(28, 34, 42), Color(13, 16, 21),
        Color(Color(110, 200, 230), Color(0, 0, 0), 0.35f),
        Color(28, 34, 42), Color(20, 25, 32), Color(58, 70, 84), Color(0, 0, 0, 0.55f), Color(58, 70, 84, 0.7f),
        Color(226, 234, 240), Color(142, 156, 168), Color(94, 108, 122), Color(245, 252, 255),
        Color(110, 200, 230), Color(236, 198, 96), Color(34, 74, 130), Color(110, 200, 230, 0.7f),
        Color(110, 200, 230, 0.6f),
        Color(52, 130, 170), Color(28, 78, 118), Color(36, 44, 54), Color(24, 30, 37), Color(110, 200, 230, 0.8f),
        Color(140, 220, 245, 0.8f), Color(140, 220, 245, 0.0f), Color(225, 246, 255), Color(50, 60, 72),
        Color(14, 18, 23), Color(11, 14, 18), Color(8, 10, 13), Color(110, 200, 230, 0.6f),
        Color(62, 146, 186), Color(32, 86, 128),
        Color(0, 0, 0, 0.7f), Color(80, 94, 108), Color(28, 34, 42), Color(70, 84, 98), Color(24, 30, 37),
        Color(0, 0, 0, 0.6f), Color(110, 200, 230, 0.18f), Color(110, 200, 230, 0.30f), Color(110, 200, 230, 0.35f),
        Color(220, 244, 255),
        Color(66, 80, 96, 0.6f), Color(110, 128, 146, 0.8f), Color(236, 198, 96, 0.22f), Color(110, 200, 230),
        Color(50, 62, 76),
        Color(8, 10, 13, 0.95f), Color(110, 200, 230, 0.6f), Color(236, 198, 96),
        Color(34, 74, 130), Color(90, 190, 200), Color(236, 198, 96),
        Color(70, 200, 180, 0.035f), Color(120, 90, 220, 0.03f), Color(240, 200, 100, 0.04f),
    },
    {   // Frost
        Color(212, 222, 230), Color(234, 240, 245), Color(90, 170, 220, 0.18f), Color(249, 251, 253),
        Color(232, 239, 245), Color(40, 110, 170, 0.5f),
        Color(252, 253, 255), Color(238, 243, 248), Color(196, 208, 220), Color(30, 60, 100, 0.14f),
        Color(196, 208, 220, 0.8f),
        Color(26, 36, 48), Color(86, 102, 120), Color(136, 150, 166), Color(255, 255, 255),
        Color(30, 110, 170), Color(190, 120, 30), Color(24, 64, 120), Color(30, 110, 170, 0.75f),
        Color(60, 150, 220, 0.28f),
        Color(50, 140, 200), Color(28, 96, 160), Color(252, 253, 255), Color(236, 241, 246),
        Color(30, 110, 170, 0.9f),
        Color(60, 170, 240, 0.55f), Color(60, 170, 240, 0.0f), Color(40, 140, 220), Color(190, 200, 212),
        Color(232, 238, 244), Color(246, 249, 252), Color(220, 228, 236), Color(30, 110, 170, 0.7f),
        Color(50, 140, 200), Color(28, 96, 160),
        Color(20, 50, 90, 0.26f), Color(255, 255, 255), Color(222, 230, 238), Color(252, 253, 255),
        Color(232, 238, 244),
        Color(90, 110, 140, 0.4f), Color(30, 110, 170, 0.12f), Color(30, 110, 170, 0.22f), Color(30, 110, 170, 0.18f),
        Color(24, 90, 150),
        Color(130, 150, 175, 0.35f), Color(100, 120, 150, 0.7f), Color(220, 150, 60, 0.16f), Color(30, 110, 170),
        Color(196, 208, 220),
        Color(254, 255, 255, 0.97f), Color(30, 110, 170, 0.6f), Color(255, 236, 210),
        Color(190, 214, 240), Color(60, 150, 210), Color(220, 150, 50),
        Color(80, 200, 190, 0.08f), Color(150, 120, 240, 0.07f), Color(250, 210, 120, 0.10f),
    },
};

static const char* const kThemeNames[SpectrolitePrefs::kThemeCount] = { "SCHILLER", "FROST" };

// ------------------------------------------------------------------------------------------------
// Layout

struct Rect {
    float x, y, w, h;
    bool contains(const float px, const float py) const
    {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};


// sections: TIME, TONE & STEREO and the header were placed for a width of 1200, moved by kDX; the
// bottom row: PATTERN on the left, MIX and DUCKING on the right, ECHOES between them
static const float kDX = kW - 1200.0f;
static const float kMixX = kW - 270.0f, kDuckW = 190.0f, kDuckX = kMixX - 10.0f - kDuckW, kPatW = 250.0f, kPatX = 20.0f;
static const float kPatC1 = kPatX + 0.27f * kPatW, kPatC2 = kPatX + 0.73f * kPatW;   // its two columns
static const Rect kSecCurves = { 20, 70, 760 + kDX, 400 };      // 1 CURVES
static const Rect kSecTime   = { 790 + kDX, 70, 390, 216 };     // 2 TIME
static const Rect kSecOut    = { 790 + kDX, 296, 390, 174 };    // 3 TONE & STEREO
static const Rect kBottom    = { kPatX + kPatW + 10, 480, kDuckX - kPatX - kPatW - 20, 268 };   // ECHOES
static const Rect kSecPattern = { kPatX, 480, kPatW, 268 };     // 4 PATTERN
static const Rect kSecDuck   = { kDuckX, 480, kDuckW, 268 };       // 5 DUCKING
static const Rect kSecMix    = { kMixX, 480, 250, 268 };        // 6 MIX
static const Rect kCurveSel  = { 200 + 0.5f * kDX, 76, 470, 22 };   // DELAY | FEEDBACK | LEVEL | DIFFUSION | PAN
static const Rect kPlot      = { 84, 112, 676 + kDX, 300 };     // the curves
static const Rect kReadout   = { 40, 432, 720 + kDX, 30 };      // values under the mouse
static const Rect kSync      = { 806 + kDX, 121, 56, 22 };
static const Rect kTimeInfo  = { 960 + kDX, 206, 210, 64 };     // tempo and delays
static const Rect kPingPong  = { 1082 + kDX, 359, 86, 22 };
static const Rect kPanCurve  = { 1082 + kDX, 331, 86, 22 };     // above PING-PONG
static const Rect kMap       = { kBottom.x + 80, 512, kBottom.w - 90, 200 };   // the echoes
static const Rect kLengthInfo = { kMap.x, 488, kMap.w, 18 };    // length of the response, over the echoes
static const Rect kEchoZero  = { kPatC1 - 52, 520, 104, 22 };   // PATTERN: FIRST ECHO AT 0
static const Rect kBlur      = { kPatC2 - 52, 520, 104, 22 };   // PATTERN: BLUR GROWS | CLEARS
static const Rect kRise      = { kPatX + 0.5f * kPatW - 52, 672, 104, 22 };   // PATTERN: SERIES FALL | RISE
static const Rect kDuckMeter = { kDuckX + 44, 515, 100, 9 };    // CUT: the cut of the delay by the ducking
static const Rect kLink      = { kMixX + 60, 496, 22, 18 };     // chain between the DRY and DELAY faders
// the image of the echoes: half the size drawn
static const int kMapW = static_cast<int>(kMap.w * 0.5f), kMapH = static_cast<int>(kMap.h * 0.5f);

enum { kKnobRange = 0, kKnobTempo, kKnobSmooth, kKnobPre, kKnobDry, kKnobWet, kKnobOutput, kKnobLowCut, kKnobHighCut,
       kKnobWidth, kKnobDuck, kKnobDuckThreshold, kKnobDuckAttack, kKnobDuckRelease, kKnobSwing, kKnobBounce,
       kNumKnobs };

// a round knob, or a fader (DRY, DELAY, OUTPUT: cx, cy = centre of its track, r = half its length)
struct KnobDef {
    int param;
    float cx, cy, r;
    const char* label;
    const char* help;
};

static const KnobDef kKnobs[kNumKnobs] = {
    { kParamRange,   912.0f + kDX, 132.0f, 22.0f, "RANGE",
      "Delay at the top of the DELAY curve, free (without SYNC): 10 ms to 4 s. Short ranges (under "
      "50 ms) give dispersion, the zap of a kick or a laser; long ones, echoes." },
    { kParamTempo,  1140.0f + kDX, 132.0f, 18.0f, "TEMPO",
      "Tempo of the delays with SYNC when the host gives none (a standalone or a stopped host may "
      "not). When the host gives one, it is shown here and used: the knob is then locked." },
    { kParamSmooth,  912.0f + kDX, 230.0f, 18.0f, "SMOOTH",
      "Smooths the curves over the frequency (Gaussian, in octaves): steep edges ring in time "
      "and steep delay curves give chirps; with SYNC, the bands of the GRID are joined by glides. "
      "0: the curves as drawn." },
    { kParamPreDelay, 840.0f + kDX, 230.0f, 18.0f, "PRE-DELAY",
      "Time before all the echoes: echo n of a frequency comes at the pre-delay + (n + 1) x its delay. "
      "Free: 0 to 1 s. With SYNC: 0 to 4 beats of the tempo, rounded to the GRID." },
    { kParamDry,     kMixX + 48.0f, 610.0f, 70.0f, "DRY",
      "Level of the dry signal, dB (at the bottom: off), delayed by the latency like the delay. "
      "Linked to DELAY (the chain above): the mix, equal power." },
    { kParamWet,    kMixX + 95.0f, 610.0f, 70.0f, "DELAY",
      "Level of the delay alone, dB (at the bottom: off). DELAY at 0 dB and DRY off: the delay only "
      "(for a send, or dispersion)." },
    { kParamOutput, kMixX + 142.0f, 610.0f, 70.0f, "OUTPUT",
      "Gain of the whole output, dry and delay." },
    { kParamLowCut,  850.0f + kDX, 370.0f, 20.0f, "LOW CUT",
      "High-pass on the delay only (12 dB / octave). At the minimum: off." },
    { kParamHighCut, 925.0f + kDX, 370.0f, 20.0f, "HIGH CUT",
      "Low-pass on the delay only (12 dB / octave). At the maximum: off." },
    { kParamWidth,  1000.0f + kDX, 370.0f, 20.0f, "WIDTH",
      "Stereo width of the delay: 0 % mono, 100 % as it comes, 200 % side doubled." },
    { kParamDuck,    kDuckX + 0.26f * kDuckW, 572.0f, 18.0f, "DUCK",
      "Ducking: lowers the delay while the input plays, so that the echoes do not cover it and "
      "come up in the gaps. Largest cut, 0 to 30 dB; 0: off." },
    { kParamDuckThreshold, kDuckX + 0.74f * kDuckW, 572.0f, 18.0f, "THRESHOLD",
      "Level of the input (dry signal, peak) over which the delay is lowered: as many dB as the "
      "input goes over it, at most DUCK." },
    { kParamDuckAttack,  kDuckX + 0.26f * kDuckW, 668.0f, 18.0f, "ATTACK",
      "How fast the delay goes down when the input comes in, 1 to 200 ms." },
    { kParamDuckRelease, kDuckX + 0.74f * kDuckW, 668.0f, 18.0f, "RELEASE",
      "How fast the delay comes back up when the input stops, 50 ms to 3 s." },
    { kParamSwing,  kPatC1, 606.0f, 18.0f, "SWING",
      "Every other echo late: those at odd places of the grid (the first one, or with AT 0 the second) "
      "by up to half an interval. 50 %: straight; 66 %: triplets; 75 %: dotted. With SYNC, a swing "
      "of the tempo; each band swings at its own delay." },
    { kParamBounce, kPatC2, 606.0f, 18.0f, "BOUNCE",
      "Each interval between the echoes times 2^-BOUNCE: above 0 shorter and shorter (a bouncing "
      "ball: the echoes roll faster and stop); below 0 longer and longer (slowing down). Each band "
      "bounces at its own delay. Off at 0. The delay is rebuilt more slowly (up to a few seconds "
      "with very short delays and a high feedback)." },
};

// settings with a few named values: a box that opens a list (instead of a knob)
struct ListDef {
    int param;
    Rect box;
    const char* label;
    const char* help;
};

enum { kListBeats = 0, kListGrid, kListSteps, kNumLists };

static const ListDef kLists[kNumLists] = {
    { kParamBeats, { 966 + kDX, 120, 58, 24 }, "BEATS",
      "Delay at the top of the DELAY curve with SYNC, in beats (quarter notes) of the tempo. Click: "
      "the list; wheel: next / previous." },
    { kParamGrid,  { 1040 + kDX, 120, 58, 24 }, "GRID",
      "With SYNC, every delay is rounded to this note value (T: triplet); off: delays free in "
      "beats. SMOOTH joins the steps by glides." },
    { kParamSteps, { 1082 + kDX, 387, 86, 22 }, nullptr,
      "With PING-PONG: the echoes sweep from one side to the other and back over this many echoes "
      "(2: the classic ping-pong; 4: left, centre, right, centre...). The PAN curve, when used, gives "
      "the width of the sweep at each frequency (and its first side)." },
};

static const float kListRowH = 19.0f;

static const Rect kPreset  = { 556 + kDX, 16, 220, 26 };     // drop-down box; the list opens below it
static const Rect kAB      = { 784 + kDX, 17, 50, 24 };      // A | B
static const Rect kCopy    = { 838 + kDX, 17, 34, 24 };      // copy the current set to the other
static const float kMenuItemH = 22.0f;     // preset list: item
static const float kMenuHeaderH = 20.0f;   // section title (FACTORY, USER)
static const float kMenuDividerH = 9.0f;   // line before "Save current settings..."

// rows of the preset list
enum { kRowHeader = 0, kRowFactory, kRowUser, kRowNone, kRowDivider, kRowSave };

struct MenuRow {
    int kind;
    int index;    // factory preset, saved preset (in fUserNames) or section (0 factory, 1 user)
    float y, h;   // y from the top of the list content
};
static const Rect kTheme   = { 880 + kDX, 17, 120, 24 };   // wide enough for SCHILLER
static const Rect kRandom  = { 1008 + kDX, 17, 60, 24 };      // every preset setting drawn at random
static const Rect kBypass  = { 1076 + kDX, 14, 104, 30 };

// meters: three vertical bars in MIX, right of the faders, as tall as them; dBFS scale on their left
static const float kMeterX[3] = { kMixX + 182.0f, kMixX + 200.0f, kMixX + 218.0f };   // IN, DELAY, OUT
static const float kMeterW = 8.0f, kMeterTop = 540.0f, kMeterBottom = 680.0f;

// position of the dry and wet faders: piecewise linear in dB, off at the bottom (as Tinplate)
static const int kLawPoints = 6;
static const float kLawDb[kLawPoints] = { -60.0f, -40.0f, -24.0f, -12.0f, 0.0f, 6.0f };
static const float kLawPos[kLawPoints] = { 0.0f, 0.15f, 0.35f, 0.55f, 0.82f, 1.0f };

// hover zones with a tooltip (knobs are handled separately)
enum {
    kZoneCurveSel = 0, kZonePlot, kZoneReadout, kZoneSync, kZoneTimeInfo, kZoneMap, kZoneLengthInfo, kZonePreset,
    kZoneBypass, kZoneTheme, kZoneAB, kZoneCopy, kZoneIn, kZoneWet, kZoneOut, kZoneRandom, kZonePingPong, kZoneLink,
    kZonePanCurve, kZoneDuckMeter, kZoneEchoZero, kZoneBlur, kZoneRise, kNumZones
};

struct Zone {
    Rect r;
    const char* title;
    const char* help;
};

static const Zone kZones[kNumZones] = {
    { kCurveSel, "CURVE",
      "The curve to draw: DELAY of the echoes, FEEDBACK (how much of each echo comes back, so how "
      "long they go on), LEVEL of the echoes, DIFFUSION (how much each echo melts into a reverb-like "
      "tail, more with every echo; 100 %: a reverb), PAN of the delay. The others are drawn thin." },
    { kPlot, "CURVES",
      "Drag a point (Shift: fine); drag a diamond: tension of the segment; double-click: add a point; "
      "double-click or right-click a point: remove it; double-click an end: the curve flat. Dashed: "
      "the curve heard (SMOOTH, GRID). A change rebuilds the delay, heard after a short crossfade." },
    { kReadout, "AT THIS FREQUENCY",
      "Delay, feedback, level, diffusion and pan heard at the frequency under the mouse, and how "
      "long its echoes last (down to -60 dB)." },
    { kSync, "SYNC",
      "Delays in beats of the tempo (host, or TEMPO): BEATS at the top of the curve, rounded to the "
      "GRID. Off: RANGE in milliseconds." },
    { kTimeInfo, "TIME", "Tempo used and the range of the delays." },
    { kMap, "ECHOES",
      "Each echo against time (left to right) and frequency (bottom to top, 20 Hz to 20 kHz): the "
      "first at the delay of its frequency, the next ones at twice, three times..., coloured by "
      "level down to -48 dB, after the PRE-DELAY. A steep delay curve gives sloping lines: chirps. "
      "With PING-PONG, every other echo is on the right." },
    { kLengthInfo, "RESPONSE",
      "The delay is played as one impulse response computed from the curves, up to 30 s: echoes "
      "longer than that fade out over its last seconds. Latency 256 samples + 5 ms, reported to the "
      "host (the dry signal is delayed as much)." },
    { kPreset, "PRESETS",
      "Click to choose a preset: factory presets, then yours (saved for all projects on this "
      "computer, curves included). Wheel: next / previous. A * means a setting or a curve was "
      "changed since it was loaded." },
    { kBypass, "BYPASS",
      "Passes the input unprocessed (delayed by the latency, crossfaded in 10 ms, no click)." },
    { kTheme, "THEME",
      "SCHILLER: dark. FROST: light. Kept for all instances and projects (a setting of this "
      "computer, not of the project); other open windows change when reopened." },
    { kAB, "A / B",
      "Two sets of settings to compare, curves included: click A or B to switch. Both are saved "
      "with the project." },
    { kCopy, "COPY",
      "Copies the current settings into the other set (A > B or B > A)." },
    { { kMeterX[0] - 3, kMeterTop - 4, kMeterW + 6, kMeterBottom - kMeterTop + 28 }, "IN", "Input peak level, dBFS." },
    { { kMeterX[1] - 3, kMeterTop - 4, kMeterW + 6, kMeterBottom - kMeterTop + 28 }, "DELAY",
      "Peak level of the delay alone (after the filters, width and ducking, before the DELAY fader), dBFS." },
    { { kMeterX[2] - 3, kMeterTop - 4, kMeterW + 6, kMeterBottom - kMeterTop + 28 }, "OUT",
      "Output peak level, dBFS." },
    { kRandom, "RANDOM",
      "Draws the five curves and every setting at random (Bypass, Tempo, Output, LINK, the ducking and the "
      "echo patterns kept). To come back, copy to the other set (A>B) first." },
    { kPingPong, "PING-PONG",
      "The input summed to mono; the echoes alternately left and right: the first on the left, the "
      "second on the right, and so on (STEPS beyond 2: a sweep from left to right and back). Off: left "
      "to left, right to right." },
    { kLink, "LINK",
      "Links the DRY and DELAY faders as one mix, equal power (delay sin, dry cos of 90 degrees x "
      "mix): raising one lowers the other, both at most 0 dB. When linking, the DRY fader sets the "
      "mix. Linked, both show one parameter, Mix, which the host automates." },
    { kPanCurve, "PAN CURVE",
      "Uses the PAN curve. Off: the delay in the centre, or with PING-PONG the classic ping-pong (the "
      "first echo on the left, the second on the right...). On, with PING-PONG: the even echoes at the "
      "pan, the odd ones mirrored; the curve at L 100 is the classic ping-pong, in the centre no "
      "ping-pong: a ping-pong in the highs only, say. With STEPS beyond 2, the curve gives the width of "
      "the sweep and its first side." },
    { { kDuckMeter.x - 32, kDuckMeter.y - 5, kDuckMeter.w + 72, kDuckMeter.h + 10 }, "CUT",
      "Cut of the delay by the ducking now, dB (0 to 30)." },
    { kEchoZero, "FIRST ECHO AT 0",
      "The first echo at 0 instead of at the delay: the whole series one step earlier (the next ones at "
      "the delay, twice the delay...). With the DELAY fader alone, the note still lands on the beat, "
      "shaped by the LEVEL curve. After the PRE-DELAY, ducked as the other echoes." },
    { kBlur, "BLUR",
      "Direction of the DIFFUSION curve. GROWS: the first echoes clean, the next ones melting more and more "
      "into a haze. CLEARS: the other way, the first echoes blurred (about the curve's value), the next "
      "ones clearer and clearer (about its square, its cube...): the echoes come out of a haze." },
    { kRise, "SERIES",
      "FALL: the echoes fade away (FEEDBACK). RISE: the series the other way round, the echoes rising "
      "from -60 dB to the loudest, then nothing: as many echoes as the slowest band takes to fall by "
      "60 dB (FEEDBACK sets how long the rise lasts), all bands at their loudest on the same echo." },
};

static const int kHoverZoneBase = 100;
static const int kHoverListBase = 200;   // hover on the box of a list

static const char* const kCurveNames[spectrolite::kCurveCount] = { "DELAY", "FEEDBACK", "LEVEL", "DIFFUSION", "PAN" };

// ------------------------------------------------------------------------------------------------

class SpectroliteUI : public UI
{
public:
    SpectroliteUI()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT, true)
    {
        for (int i = 0; i < kParamCount; ++i)
            fValues[i] = kSpectroliteRanges[i].def;
        for (int i = 0; i < kPresetParamCount; ++i)
            fPresetValues[i] = kSpectrolitePresets[0].values[i];
        loadSharedResources();
        fFont = findFont(NANOVG_DEJAVU_SANS_TTF);
#ifdef SPECTROLITE_UI_DEMO_THEME
        fTheme = SPECTROLITE_UI_DEMO_THEME;   // screenshots: forced, never saved
#else
        fTheme = SpectrolitePrefs::loadTheme();
#endif
        fT = &kThemes[fTheme];
        fLastPaint = std::chrono::steady_clock::now();
#ifdef SPECTROLITE_UI_DEMO
        // screenshots only (-DSPECTROLITE_UI_DEMO=<hover id> [-DSPECTROLITE_UI_DEMO_PRESET=<index>]
        // [-DSPECTROLITE_UI_DEMO_HOST=<BPM>] [-DSPECTROLITE_UI_DEMO_CLEARS] [-DSPECTROLITE_UI_DEMO_AT0]
        // [-DSPECTROLITE_UI_DEMO_PATTERN] [-DSPECTROLITE_UI_DEMO_RISE]: with a preset)
        fHover = SPECTROLITE_UI_DEMO;
        fValues[kParamMeterIn] = -9.5f;
        fValues[kParamMeterWet] = -14.0f;
        fValues[kParamMeterOut] = -8.2f;
        fValues[kParamMeterDuck] = 7.5f;
#ifdef SPECTROLITE_UI_DEMO_HOST
        fValues[kParamHostTempo] = SPECTROLITE_UI_DEMO_HOST;   // BPM, a host that gives its tempo
        fValues[kParamTempoUsed] = SPECTROLITE_UI_DEMO_HOST;
#endif
#endif
    }

protected:
    // ------------------------------------------------------------------ host -> UI

    void parameterChanged(const uint32_t index, const float value) override
    {
        if (index >= kParamCount || fValues[index] == value)
            return;
#ifdef SPECTROLITE_UI_DEMO
#ifdef SPECTROLITE_UI_DEMO_HOST
        if (index >= static_cast<uint32_t>(kParamFirstOutput))
            return;   // keep the meters and the tempo of the host of the screenshot
#else
        if (index >= static_cast<uint32_t>(kParamFirstOutput) && index != kParamTempoUsed && index != kParamHostTempo)
            return;   // keep the meters of the screenshot
#endif
#endif
        fValues[index] = value;
        // linked (by the host too): the faders show the levels of the mix
        if ((index == kParamMix || index == kParamLink || index == kParamDry || index == kParamWet) && linked())
            showMix();
        if (index < static_cast<uint32_t>(kParamFirstOutput) || index == kParamTempoUsed || index == kParamHostTempo)
            repaint();
        else
            fMetersChanged = true;
    }

    void stateChanged(const char* const key, const char* const value) override
    {
        if (std::strcmp(key, kStateKeys[kStateAB]) == 0)
            readABState(value);
        else if (std::strcmp(key, kStateKeys[kStateCurves]) == 0)
        {
            DelayCurves c;
            c.fromString(value);
            if (c != fCurves && fCurveDrag == kHitNone)
            {
                fCurves = c;
                repaint();
            }
        }
    }

    void programLoaded(const uint32_t index) override
    {
        if (index < static_cast<uint32_t>(kSpectrolitePresetCount))
        {
            fPreset = static_cast<int>(index);
            fPresetUser = false;
            fPresetName = kSpectrolitePresets[index].name;
            for (int i = 0; i < kPresetParamCount; ++i)
                fValues[i] = fPresetValues[i] = kSpectrolitePresets[index].values[i];
            fCurves.fromString(kSpectrolitePresets[index].curves);   // the DSP took them too
            fPresetCurves = fCurves;
            if (linked())
                showMix();
            repaint();
        }
    }

    void uiIdle() override
    {
#ifdef SPECTROLITE_UI_DEMO_PRESET
        if (!fDemoPresetDone)
        {
            fDemoPresetDone = true;
            applyPreset(SPECTROLITE_UI_DEMO_PRESET);
#ifdef SPECTROLITE_UI_DEMO_CLEARS
            setOnce(kParamDiffusionClears, 1.0f);   // BLUR CLEARS shown
#endif
#ifdef SPECTROLITE_UI_DEMO_AT0
            setOnce(kParamEchoZero, 1.0f);          // AT 0 shown
#endif
#ifdef SPECTROLITE_UI_DEMO_PATTERN   // a pattern shown: swing, bounce, ping-pong in 4 steps
            setOnce(kParamSwing, 66.0f);
            setOnce(kParamBounce, 30.0f);
            setOnce(kParamPingPong, 1.0f);
            setOnce(kParamSteps, 1.0f);
#endif
#ifdef SPECTROLITE_UI_DEMO_RISE
            setOnce(kParamRise, 1.0f);
#endif
            if (fValues[kParamDuck] < 0.05f)
                fValues[kParamMeterDuck] = 0.0f;   // no cut shown without ducking
        }
#endif
#ifdef SPECTROLITE_UI_DEMO_MENU
        if (!fDemoMenuDone)
        {
            fDemoMenuDone = true;
            openMenu();
            fMenuHover = SPECTROLITE_UI_DEMO_MENU;
        }
#endif
#ifdef SPECTROLITE_UI_DEMO_CURVE
        if (!fDemoCurveDone)
        {
            fDemoCurveDone = true;
            fCurveSel = SPECTROLITE_UI_DEMO_CURVE;
            repaint();
        }
#endif
        // meters: at most 30 repaints per second
        const auto now = std::chrono::steady_clock::now();
        if (!fMetersChanged || now - fLastPaint < std::chrono::milliseconds(33))
            return;
        fMetersChanged = false;
        fLastPaint = now;
        repaint();
    }

    // ------------------------------------------------------------------ drawing

    void onNanoDisplay() override
    {
        const float s = scaleFactor();
        save();
        scale(s, s);

        updateSettings();
        drawBackground();
        drawHeader();
        drawCurvesSection();
        drawTimeSection();
        drawOutputSection();
        drawBottom();
        drawPatternSection();
        drawDuckSection();
        drawMixSection();
        if (fMenuOpen)
            drawPresetMenu();
        else if (fList >= 0)
            drawList(fList);
        else if (fNaming)
            drawNamingHint();
        else if (fHover >= 0 && fDrag < 0 && fEdit < 0 && fCurveDrag == kHitNone)
            drawTooltip(fHover);

        restore();
    }

    // ------------------------------------------------------------------ mouse

    bool onMouse(const MouseEvent& ev) override
    {
        const float s = scaleFactor();
        const float x = static_cast<float>(ev.pos.getX()) / s;
        const float y = static_cast<float>(ev.pos.getY()) / s;

        if (!ev.press)
        {
            if (ev.button == kMouseButtonLeft && fDrag >= 0)
            {
                editParameter(target(knobParam(fDrag)), false);
                fDrag = -1;
                repaint();
                return true;
            }
            if (ev.button == kMouseButtonLeft && fCurveDrag != kHitNone)
            {
                fCurveDrag = kHitNone;
                repaint();
                return true;
            }
            return false;
        }

        if (fEdit >= 0)
            commitEdit(true);
        if (fNaming)
            cancelNaming();   // a click elsewhere cancels the name being typed

        // open list: a click chooses an item; outside the list it closes it (and goes no further)
        if (fMenuOpen)
        {
            menuClick(x, y, ev.button == kMouseButtonLeft);
            return true;
        }
        if (fList >= 0)
        {
            const int row = listRowAt(fList, x, y);
            const int l = fList;
            closeList();
            if (row >= 0 && ev.button == kMouseButtonLeft)
                setOnce(kLists[l].param, static_cast<float>(row));
            return true;
        }
        if (ev.button == kMouseButtonLeft)
        {
            const int l = listAt(x, y);
            if (l >= 0)
            {
                openList(l);
                return true;
            }
        }

        if (curveMouse(x, y, ev))
            return true;

        const int k = knobAt(x, y);

        if (ev.button == kMouseButtonRight)
        {
            if (k < 0)
                return false;
            if (knobLocked(k))
                return true;
            fEdit = k;
            formatNumber(knobParam(k), fEditText, sizeof(fEditText));
            fEditFresh = true;
            repaint();
            return true;
        }

        if (ev.button != kMouseButtonLeft)
            return false;

        if (kPreset.contains(x, y)) { openMenu(); return true; }
        if (kAB.contains(x, y)) { switchSlot(static_cast<int>(segmentAt(kAB, x, 2))); return true; }
        if (kCopy.contains(x, y)) { copySlot(); return true; }
        if (kRandom.contains(x, y)) { randomize(); return true; }
        if (kBypass.contains(x, y)) { toggle(kParamBypass); return true; }
        if (kTheme.contains(x, y)) { setTheme(static_cast<int>(segmentAt(kTheme, x, SpectrolitePrefs::kThemeCount))); return true; }
        if (kCurveSel.contains(x, y))
        {
            fCurveSel = static_cast<int>(segmentAt(kCurveSel, x, spectrolite::kCurveCount));
            repaint();
            return true;
        }
        if (kSync.contains(x, y)) { toggle(kParamSync); return true; }
        if (kPingPong.contains(x, y)) { toggle(kParamPingPong); return true; }
        if (kPanCurve.contains(x, y)) { toggle(kParamPanCurve); return true; }
        if (kEchoZero.contains(x, y)) { toggle(kParamEchoZero); return true; }
        if (kRise.contains(x, y)) { setOnce(kParamRise, static_cast<float>(segmentAt(kRise, x, 2))); return true; }
        if (kBlur.contains(x, y)) { setOnce(kParamDiffusionClears, static_cast<float>(segmentAt(kBlur, x, 2))); return true; }
        if (kLink.contains(x, y)) { toggleLink(); return true; }

        if (k < 0)
            return false;
        if (knobLocked(k))
            return true;

        const int p = knobParam(k);
        const bool doubleClick = k == fLastClickTarget && ev.time - fLastClickTime < 350;
        fLastClickTarget = k;
        fLastClickTime = ev.time;

        if (doubleClick || (ev.mod & kModifierControl))
        {
            setOnce(p, defaultValue(p));
            fLastClickTarget = -1;
            return true;
        }

        fDrag = k;
        fLastY = y;
        editParameter(target(p), true);
        repaint();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
#ifdef SPECTROLITE_UI_DEMO
        if (SPECTROLITE_UI_DEMO < 0)
            return true;   // screenshots without a tooltip: the real mouse is ignored
#endif
        const float s = scaleFactor();
        const float x = static_cast<float>(ev.pos.getX()) / s;
        const float y = static_cast<float>(ev.pos.getY()) / s;

        if (fList >= 0)
        {
            const int row = listRowAt(fList, x, y);
            if (row != fListHover)
            {
                fListHover = row;
                repaint();
            }
            return true;
        }

        if (fMenuOpen)
        {
            int row = rowAt(x, y);
            if (row >= 0 && fRows[row].kind != kRowFactory && fRows[row].kind != kRowUser && fRows[row].kind != kRowSave)
                row = -1;
            const bool onCross = row >= 0 && fRows[row].kind == kRowUser && crossRect(rowRect(row)).contains(x, y);
            if (row != fMenuHover || onCross != fMenuOnCross)
            {
                if (row != fMenuHover)
                    fDeleteArmed = -1;
                fMenuHover = row;
                fMenuOnCross = onCross;
                repaint();
            }
            return true;
        }

        if (fDrag >= 0)
        {
            const int p = knobParam(fDrag);
            float pixels = (ev.mod & kModifierShift) ? 900.0f : 220.0f;
            if (isFader(p))
                pixels = 2.0f * kKnobs[fDrag].r * ((ev.mod & kModifierShift) ? 4.0f : 1.0f);   // follows the mouse
            const float norm = toNorm(p, fValues[p]) + (fLastY - y) / pixels;
            fLastY = y;
            changeValue(p, fromNorm(p, norm));
            return true;
        }

        if (fCurveDrag != kHitNone)
        {
            curveDrag(x, y, (ev.mod & kModifierShift) != 0);
            fMouseU = plotU(x);
            return true;
        }

        // the frequency under the mouse (readout), the handle under it
        const float u = kPlot.contains(x, y) ? plotU(x) : -1.0f;
        int index;
        const int kind = curveHit(x, y, index);
        bool changed = u != fMouseU || kind != fCurveHoverKind || index != fCurveHoverIndex;
        fMouseU = u;
        fCurveHoverKind = kind;
        fCurveHoverIndex = index;

        int h = knobAt(x, y);
        if (h < 0 && listAt(x, y) >= 0)
            h = kHoverListBase + listAt(x, y);
        if (h < 0 && kind == kHitNone)
            for (int z = 0; z < kNumZones; ++z)
                if (kZones[z].r.contains(x, y))
                {
                    h = kHoverZoneBase + z;
                    break;
                }
        if (h != fHover)
        {
            fHover = h;
            changed = true;
        }
        if (changed)
            repaint();
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const float s = scaleFactor();
        const float x = static_cast<float>(ev.pos.getX()) / s, y = static_cast<float>(ev.pos.getY()) / s;
        const float d = static_cast<float>(ev.delta.getY());
        if (fMenuOpen)
        {
            // long list: scrolls
            const float most = fMenuContentH - menuVisibleH();
            if (most > 0.0f && d != 0.0f)
            {
                fMenuScroll = std::fmin(std::fmax(fMenuScroll - d * kMenuItemH, 0.0f), most);
                fMenuHover = fDeleteArmed = -1;
                repaint();
            }
            return true;
        }
        if (kPreset.contains(x, y) && !fNaming)
        {
            // wheel up: previous preset, down: next
            if (d != 0.0f)
                stepPreset(d > 0.0f ? -1 : 1);
            return true;
        }
        if (fList >= 0)
            return true;
        const int l = listAt(x, y);
        if (l >= 0)
        {
            // wheel up: previous value, down: next
            if (d != 0.0f)
                setOnce(kLists[l].param, static_cast<float>(std::min(std::max(listValue(l) + (d > 0.0f ? -1 : 1), 0),
                                                                     listCount(l) - 1)));
            return true;
        }
        const int k = knobAt(x, y);
        if (k < 0)
            return false;
        if (knobLocked(k))
            return true;
        const int p = knobParam(k);
        const float step = (ev.mod & kModifierShift) ? 0.005f : 0.025f;
        setOnce(p, fromNorm(p, toNorm(p, fValues[p]) + d * step));
        return true;
    }

    // ------------------------------------------------------------------ keyboard (value entry)

    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (fMenuOpen && ev.press && ev.key == kKeyEscape)
        {
            closeMenu();
            return true;
        }
        if (fList >= 0 && ev.press && ev.key == kKeyEscape)
        {
            closeList();
            return true;
        }
        if (fNaming)
        {
            if (!ev.press)
                return true;
            if (ev.key == kKeyEnter)
                commitNaming();
            else if (ev.key == kKeyEscape)
                cancelNaming();
            else if ((ev.key == kKeyBackspace || ev.key == kKeyDelete) && !fNameText.empty())
            {
                fNameText.pop_back();
                fNameError = false;
                repaint();
            }
            return true;
        }
        if (fEdit < 0 || !ev.press)
            return fEdit >= 0;
        if (ev.key == kKeyEnter)
            commitEdit(true);
        else if (ev.key == kKeyEscape)
            commitEdit(false);
        else if (ev.key == kKeyBackspace || ev.key == kKeyDelete)
        {
            const size_t n = std::strlen(fEditText);
            if (fEditFresh)
                fEditText[0] = '\0';
            else if (n > 0)
                fEditText[n - 1] = '\0';
            fEditFresh = false;
            repaint();
        }
        return true;
    }

    bool onCharacterInput(const CharacterInputEvent& ev) override
    {
        if (fNaming)
        {
            // characters allowed in a preset name (SpectroliteUserPresets::validName)
            const uint32_t c = ev.character;
            if (c >= 32 && c <= 126 && std::strchr("<>:\"/\\|?*", static_cast<int>(c)) == nullptr
                && fNameText.size() < SpectroliteUserPresets::kMaxNameLength)
            {
                fNameText.push_back(static_cast<char>(c));
                fNameError = false;
                repaint();
            }
            return true;
        }
        if (fEdit < 0)
            return false;
        char c = static_cast<char>(ev.character);
        if (c == ',')
            c = '.';
        if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+')
        {
            if (fEditFresh)
                fEditText[0] = '\0';
            fEditFresh = false;
            const size_t n = std::strlen(fEditText);
            if (n + 1 < sizeof(fEditText))
            {
                fEditText[n] = c;
                fEditText[n + 1] = '\0';
            }
            repaint();
        }
        return true;
    }

private:
    // ------------------------------------------------------------------ helpers

    float scaleFactor() const { return static_cast<float>(getWidth()) / kW; }

    double sampleRate() const { return getSampleRate() > 0.0 ? getSampleRate() : 48000.0; }

    static float defaultValue(const int p) { return kSpectroliteRanges[p].def; }

    static bool logarithmic(const int p)
    {
        return p == kParamRange || p == kParamLowCut || p == kParamHighCut || p == kParamDuckAttack
            || p == kParamDuckRelease;
    }

    static bool whole(const int p) { return p == kParamSync || p == kParamBeats || p == kParamGrid || p == kParamPingPong
                                       || p == kParamPanCurve || p == kParamEchoZero || p == kParamDiffusionClears
                                       || p == kParamRise || p == kParamSteps; }

    // the parameter of a knob: PRE-DELAY is in ms, or in beats with SYNC
    int knobParam(const int k) const
    {
        return k == kKnobPre && sync() ? static_cast<int>(kParamPreBeats) : kKnobs[k].param;
    }

    static bool isFader(const int p) { return p == kParamDry || p == kParamWet || p == kParamOutput; }

    // position of the dry and wet faders: piecewise linear in dB (kLawDb, kLawPos)
    static float levelToNorm(const float db)
    {
        if (db <= kLawDb[0])
            return 0.0f;
        for (int i = 1; i < kLawPoints; ++i)
            if (db <= kLawDb[i])
                return kLawPos[i - 1] + (kLawPos[i] - kLawPos[i - 1]) * (db - kLawDb[i - 1]) / (kLawDb[i] - kLawDb[i - 1]);
        return 1.0f;
    }

    static float normToLevel(const float n)
    {
        for (int i = 1; i < kLawPoints; ++i)
            if (n <= kLawPos[i])
                return kLawDb[i - 1] + (kLawDb[i] - kLawDb[i - 1]) * (n - kLawPos[i - 1]) / (kLawPos[i] - kLawPos[i - 1]);
        return kLawDb[kLawPoints - 1];
    }

    // knob position: range and filters logarithmic, dry and wet levels by the law of the faders,
    // the others linear
    static float toNorm(const int p, const float v)
    {
        const SpectroliteRange& r = kSpectroliteRanges[p];
        if (p == kParamDry || p == kParamWet)
            return levelToNorm(v);
        if (logarithmic(p))
            return std::log(std::fmax(v, r.min) / r.min) / std::log(r.max / r.min);
        return (v - r.min) / (r.max - r.min);
    }

    static float fromNorm(const int p, float n)
    {
        const SpectroliteRange& r = kSpectroliteRanges[p];
        n = std::fmin(std::fmax(n, 0.0f), 1.0f);
        if (p == kParamDry || p == kParamWet)
            return normToLevel(n);
        if (logarithmic(p))
            return r.min * std::pow(r.max / r.min, n);
        const float v = r.min + n * (r.max - r.min);
        return whole(p) ? std::round(v) : v;
    }

    static float clampValue(const int p, const float v)
    {
        const SpectroliteRange& r = kSpectroliteRanges[p];
        return std::fmin(std::fmax(v, r.min), r.max);
    }

    static float segmentAt(const Rect& r, const float x, const int count)
    {
        const int i = static_cast<int>((x - r.x) / (r.w / count));
        return static_cast<float>(i < 0 ? 0 : i >= count ? count - 1 : i);
    }

    bool linked() const { return fValues[kParamLink] > 0.5f; }

    // linked: the dry and delay faders are views of the parameter Mix
    bool viewOfMix(const int p) const { return linked() && !fLoading && (p == kParamDry || p == kParamWet); }

    // the parameter an edit of p writes
    int target(const int p) const { return viewOfMix(p) ? static_cast<int>(kParamMix) : p; }

    // faders at the levels of the mix (display only: the levels themselves are not written)
    void showMix()
    {
        fValues[kParamWet] = SpectroliteLaw::mixWetDb(fValues[kParamMix]);
        fValues[kParamDry] = SpectroliteLaw::mixDryDb(fValues[kParamMix]);
    }

    void changeValue(const int p, const float v)
    {
        if (viewOfMix(p))
        {
            // linked: a fader sets the mix (both at most 0 dB)
            const float g = SpectroliteLaw::levelGain(std::fmin(v, 0.0f));
            const float mix = p == kParamWet ? SpectroliteLaw::mixOfWetGain(g) : SpectroliteLaw::mixOfDryGain(g);
            if (fValues[kParamMix] != mix)
            {
                fValues[kParamMix] = mix;
                setParameterValue(kParamMix, mix);
            }
            showMix();
            repaint();
            return;
        }
        if (fValues[p] == v)
            return;
        fValues[p] = v;
        setParameterValue(p, v);
        repaint();
    }

    // one complete edit gesture
    void setOnce(const int p, const float v)
    {
        const int t = target(p);
        editParameter(t, true);
        changeValue(p, v);
        editParameter(t, false);
    }

    // link or unlink the dry and delay faders (parameters Link and Mix, applied by the DSP).
    // Linking: the dry fader sets the mix.  Unlinking: the levels take those shown (no jump).
    void toggleLink()
    {
        if (!linked())
        {
            const float g = SpectroliteLaw::levelGain(std::fmin(fValues[kParamDry], 0.0f));
            setOnce(kParamMix, SpectroliteLaw::mixOfDryGain(g));
            setOnce(kParamLink, 1.0f);
            showMix();
        }
        else
        {
            const float wet = fValues[kParamWet], dry = fValues[kParamDry];
            setOnce(kParamLink, 0.0f);
            fValues[kParamWet] = fValues[kParamDry] = 1e9f;   // force the writes
            setOnce(kParamWet, wet);
            setOnce(kParamDry, dry);
        }
        repaint();
    }

    void toggle(const int p) { setOnce(p, fValues[p] > 0.5f ? 0.0f : 1.0f); }

    // interface only: no parameter, no effect on the sound; saved as a preference of the user
    void setTheme(const int theme)
    {
        if (theme == fTheme)
            return;
        fTheme = theme;
        fT = &kThemes[theme];
#ifndef SPECTROLITE_UI_DEMO_THEME
        SpectrolitePrefs::saveTheme(theme);
#endif
        repaint();
    }


    // ---- curves: sent to the DSP as the state "curves"

    void setCurves(const DelayCurves& c)
    {
        if (c == fCurves)
            return;
        fCurves = c;
        setState(kStateKeys[kStateCurves], c.toString().c_str());
        repaint();
    }

    // ---- A / B: the active set is the live parameters and curves, the other one is kept here

    void storeSlot(const int slot)
    {
        Slot& s = fSlots[slot];
        for (int i = 0; i < kPresetParamCount; ++i)
        {
            s.values[i] = fValues[i];
            s.presetValues[i] = fPresetValues[i];
        }
        s.curves = fCurves;
        s.presetCurves = fPresetCurves;
        s.preset = fPreset;
        s.user = fPresetUser;
        s.name = fPresetName;
        s.set = true;
    }

    void switchSlot(const int slot)
    {
        if (slot == fSlot)
            return;
        storeSlot(fSlot);
        fSlot = slot;
        if (!fSlots[slot].set)
            storeSlot(slot);   // first visit: starts as a copy of the other set
        const Slot s = fSlots[slot];
        loadValues(s.values);
        setCurves(s.curves);
        for (int i = 0; i < kPresetParamCount; ++i)
            fPresetValues[i] = s.presetValues[i];
        fPresetCurves = s.presetCurves;
        fPreset = s.preset;
        fPresetUser = s.user;
        fPresetName = s.name;
        writeABState();
        repaint();
    }

    void copySlot()
    {
        storeSlot(1 - fSlot);
        writeABState();
        repaint();
    }

    // "slot=<0|1>;other=<values of the inactive set>;curves=<its curves>"
    void writeABState()
    {
        const Slot& other = fSlots[1 - fSlot];
        std::string text = "slot=" + std::to_string(fSlot) + ";other=";
        for (int i = 0; i < kPresetParamCount; ++i)
            text += (i ? "," : "") + SpectroliteUserPresets::number(other.set ? other.values[i] : fValues[i]);
        text += ";curves=" + (other.set ? other.curves : fCurves).toString();
        setState(kStateKeys[kStateAB], text.c_str());
    }

    void readABState(const char* const value)
    {
        const char* const slot = std::strstr(value, "slot=");
        const char* const other = std::strstr(value, "other=");
        const char* const curves = std::strstr(value, ";curves=");
        if (slot == nullptr || other == nullptr || (slot[5] != '0' && slot[5] != '1'))
            return;
        const std::string list = curves ? std::string(other + 6, curves) : std::string(other + 6);
        std::istringstream in(list);
        in.imbue(std::locale::classic());
        // a set of 1.0.0 stops before the ducking (kParamDuck values): the rest at its defaults
        float values[kPresetParamCount];
        int count = 0;
        for (int i = 0; i < kPresetParamCount; ++i)
        {
            float v;
            if (!(in >> v) || !std::isfinite(v))
                break;
            values[i] = clampValue(i, v);
            count = i + 1;
            char comma = ',';
            if (!(in >> comma) || comma != ',')
                break;
        }
        if (count < kParamDuck)
            return;
        for (int i = count; i < kPresetParamCount; ++i)
            values[i] = defaultValue(i);
        DelayCurves c;
        if (curves != nullptr)
            c.fromString(curves + 8);
        fSlot = slot[5] - '0';
        Slot& s = fSlots[1 - fSlot];
        for (int i = 0; i < kPresetParamCount; ++i)
            s.values[i] = s.presetValues[i] = values[i];
        s.curves = s.presetCurves = c;
        s.preset = -1;
        s.user = false;
        s.name = fSlot == 0 ? "Set B" : "Set A";   // the preset of a saved set is not kept
        s.set = true;
        repaint();
    }

    // loads a set of values: one edit gesture per parameter, remembered to show the "*"
    void loadValues(const float values[kPresetParamCount])
    {
        fLoading = true;   // the values are taken as they are, link or not
        for (int i = 0; i < kPresetParamCount; ++i)
        {
            if (!isPresetParam(i))
                continue;
            setOnce(i, values[i]);
            fPresetValues[i] = values[i];
        }
        fLoading = false;
        if (linked())
            showMix();
        repaint();
    }

    // RANDOM: every preset setting drawn uniformly over the travel of its knob (logarithmic ones

    // RANDOM: every preset setting drawn uniformly over the travel of its knob (logarithmic ones too),
    // lists one of their values; Bypass, Tempo, Output and Link kept (linked: Mix drawn; not: Dry and
    // Delay from -24 to 0 dB); the curves: 2 to 5 points each, delay
    // anywhere, feedback up to 80 %, level -12 to +2 dB.  Shown as the preset "Random"
    void randomize()
    {
        std::uniform_real_distribution<float> draw(0.0f, 1.0f);
        float values[kPresetParamCount];
        for (int i = 0; i < kPresetParamCount; ++i)
        {
            const SpectroliteRange& r = kSpectroliteRanges[i];
            if (!isPresetParam(i) || i == kParamTempo || i == kParamOutput || i == kParamLink || i >= kParamDuck)
                values[i] = fValues[i];   // the ducking kept (as in Tinplate)
            else if (i == kParamDry || i == kParamWet)
                values[i] = linked() ? fValues[i] : -24.0f * draw(fRandom);
            else if (whole(i))
            {
                std::uniform_int_distribution<int> pick(static_cast<int>(r.min), static_cast<int>(r.max));
                values[i] = static_cast<float>(pick(fRandom));
            }
            else
                values[i] = clampValue(i, fromNorm(i, draw(fRandom)));
        }
        DelayCurves c;
        // diffusion up to 50 %, pan up to half way to each side: draws worth keeping
        const float lo[spectrolite::kCurveCount] = { 0.0f, 0.0f, 48.0f / 66.0f, 0.0f, 0.25f };
        const float hi[spectrolite::kCurveCount] = { 1.0f, 0.8f / static_cast<float>(spectrolite::kMaxFeedback),
                                                     62.0f / 66.0f, 0.5f, 0.75f };
        for (int k = 0; k < spectrolite::kCurveCount; ++k)
        {
            Curve& e = c.c[k];
            const auto y = [&]() { return lo[k] + (hi[k] - lo[k]) * draw(fRandom); };
            e = Curve(y());
            e.y[1] = y();
            std::uniform_int_distribution<int> inner(0, 3);
            for (int n = inner(fRandom); n > 0; --n)
                e.insert(0.05f + 0.9f * draw(fRandom), y());
            for (int i = 0; i + 1 < e.count; ++i)
                e.t[i] = draw(fRandom) < 0.5f ? 0.0f : 2.0f * draw(fRandom) - 1.0f;
        }
        loadValues(values);
        setCurves(c);
        fPresetCurves = c;
        fPreset = -1;
        fPresetUser = false;
        fPresetName = "Random";
    }

    void applyPreset(const int index)
    {
        loadValues(kSpectrolitePresets[index].values);
        DelayCurves c;
        c.fromString(kSpectrolitePresets[index].curves);
        setCurves(c);
        fPresetCurves = c;
        fPreset = index;
        fPresetUser = false;
        fPresetName = kSpectrolitePresets[index].name;
    }

    // a saved preset, read from its file now (it may have been changed by another instance)
    void applyUserPreset(const std::string& name)
    {
        float values[kPresetParamCount];
        DelayCurves c;
        if (!SpectroliteUserPresets::load(name, values, c))
            return;
        loadValues(values);
        setCurves(c);
        fPresetCurves = c;
        fPreset = -1;
        fPresetUser = true;
        fPresetName = name;
    }

    // next (+1) or previous (-1) preset, factory presets then saved ones, in a loop
    void stepPreset(const int step)
    {
        fUserNames = SpectroliteUserPresets::list();
        const int n = kSpectrolitePresetCount + static_cast<int>(fUserNames.size());
        int pos = fPreset;
        if (fPresetUser)
        {
            pos = kSpectrolitePresetCount - 1;   // deleted meanwhile: between the two sections
            for (size_t j = 0; j < fUserNames.size(); ++j)
                if (SpectroliteUserPresets::sameName(fUserNames[j], fPresetName))
                    pos = kSpectrolitePresetCount + static_cast<int>(j);
        }
        pos = (pos + step + n) % n;
        if (pos < kSpectrolitePresetCount)
            applyPreset(pos);
        else
            applyUserPreset(fUserNames[pos - kSpectrolitePresetCount]);
    }

    bool isCurrentRow(const MenuRow& m) const
    {
        if (m.kind == kRowFactory)
            return !fPresetUser && fPreset == m.index;
        return m.kind == kRowUser && fPresetUser && SpectroliteUserPresets::sameName(fUserNames[m.index], fPresetName);
    }

    // ---- preset list: rows, read again from the folder each time the list opens

    void buildRows()
    {
        fUserNames = SpectroliteUserPresets::list();
        fRows.clear();
        float y = 4.0f;
        const auto add = [&](const int kind, const int index, const float h) {
            fRows.push_back({ kind, index, y, h });
            y += h;
        };
        add(kRowHeader, 0, kMenuHeaderH);
        for (int i = 0; i < kSpectrolitePresetCount; ++i)
            add(kRowFactory, i, kMenuItemH);
        add(kRowHeader, 1, kMenuHeaderH + 10.0f);
        if (fUserNames.empty())
            add(kRowNone, 0, kMenuItemH);
        for (size_t j = 0; j < fUserNames.size(); ++j)
            add(kRowUser, static_cast<int>(j), kMenuItemH);
        add(kRowDivider, 0, kMenuDividerH);
        add(kRowSave, 0, kMenuItemH);
        fMenuContentH = y + 4.0f;
        fMenuScroll = std::fmin(fMenuScroll, std::fmax(fMenuContentH - menuVisibleH(), 0.0f));
    }

    static float menuTop() { return kPreset.y + kPreset.h + 4.0f; }

    float menuVisibleH() const { return std::fmin(fMenuContentH, kH - menuTop() - 8.0f); }

    Rect rowRect(const int i) const
    {
        return { kPreset.x, menuTop() + fRows[i].y - fMenuScroll, kPreset.w, fRows[i].h };
    }

    // cross that deletes a saved preset (on the right of its row)
    static Rect crossRect(const Rect& r) { return { r.x + r.w - 26.0f, r.y, 26.0f, r.h }; }

    int rowAt(const float x, const float y) const
    {
        const Rect list = { kPreset.x, menuTop(), kPreset.w, menuVisibleH() };
        if (!list.contains(x, y))
            return -1;
        for (int i = 0; i < static_cast<int>(fRows.size()); ++i)
            if (rowRect(i).contains(x, y))
                return i;
        return -1;
    }

    void openMenu()
    {
        fMenuScroll = 0.0f;
        buildRows();
        fMenuOpen = true;
        fMenuHover = fDeleteArmed = -1;
        fMenuOnCross = false;
        repaint();
    }

    void closeMenu()
    {
        fMenuOpen = false;
        fMenuHover = fDeleteArmed = -1;
        repaint();
    }

    void menuClick(const float x, const float y, const bool left)
    {
        const int row = rowAt(x, y);
        if (row < 0)
        {
            closeMenu();
            return;
        }
        if (!left)
            return;
        const MenuRow m = fRows[row];
        if (m.kind == kRowUser && crossRect(rowRect(row)).contains(x, y))
        {
            // first click arms, second click deletes (no undo)
            if (fDeleteArmed == row)
            {
                SpectroliteUserPresets::erase(fUserNames[m.index]);
                buildRows();
                fDeleteArmed = fMenuHover = -1;
            }
            else
                fDeleteArmed = row;
            repaint();
            return;
        }
        if (m.kind == kRowFactory)
        {
            closeMenu();
            applyPreset(m.index);
        }
        else if (m.kind == kRowUser)
        {
            const std::string name = fUserNames[m.index];
            closeMenu();
            applyUserPreset(name);
        }
        else if (m.kind == kRowSave)
        {
            closeMenu();
            startNaming();
        }
    }

    // ---- saving: the name is typed in the preset box

    void startNaming()
    {
        fUserNames = SpectroliteUserPresets::list();
        fNaming = true;
        fNameText = fPresetUser ? fPresetName : std::string();
        fNameError = false;
        repaint();
    }

    void cancelNaming()
    {
        fNaming = false;
        repaint();
    }

    static std::string trimmed(const std::string& s)
    {
        const size_t a = s.find_first_not_of(' ');
        if (a == std::string::npos)
            return std::string();
        return s.substr(a, s.find_last_not_of(' ') - a + 1);
    }

    void commitNaming()
    {
        const std::string name = trimmed(fNameText);
        if (!SpectroliteUserPresets::validName(name) || SpectroliteUserPresets::isFactoryName(name))
            return;   // the hint says why
        float values[kPresetParamCount];
        for (int i = 0; i < kPresetParamCount; ++i)
            values[i] = fValues[i];
        if (!SpectroliteUserPresets::save(name, values, fCurves))
        {
            fNameError = true;
            repaint();
            return;
        }
        for (int i = 0; i < kPresetParamCount; ++i)
            fPresetValues[i] = values[i];
        fPresetCurves = fCurves;
        fNaming = false;
        fPreset = -1;
        fPresetUser = true;
        fPresetName = name;
        repaint();
    }

    // what Enter will do with the name typed; error: Enter does nothing
    const char* namingHint(bool& error) const
    {
        const std::string name = trimmed(fNameText);
        error = true;
        if (fNameError)
            return "Could not write the preset file (folder not writable).";
        if (!name.empty() && SpectroliteUserPresets::isFactoryName(name))
            return "This is the name of a factory preset: choose another one.";
        if (!name.empty() && !SpectroliteUserPresets::validName(name))
            return "Invalid name: no dot at the end, not CON, PRN, AUX, NUL, COM1 or LPT1.";
        error = false;
        if (name.empty())
            return "Type a name. Enter: save. Esc: cancel.";
        for (const std::string& other : fUserNames)
            if (SpectroliteUserPresets::sameName(other, name))
                return "Enter: replace your preset of this name. Esc: cancel.";
        return "Enter: save (kept for all projects on this computer). Esc: cancel.";
    }

    bool presetModified() const
    {
        for (int i = 0; i < kPresetParamCount; ++i)
            if (isPresetParam(i) && !((i == kParamDry || i == kParamWet) && linked() && fPresetValues[kParamLink] > 0.5f)
                && std::fabs(fValues[i] - fPresetValues[i]) > 1e-4f)
                return true;
        return fCurves != fPresetCurves;
    }

    void commitEdit(const bool apply)
    {
        if (fEdit < 0)
            return;
        if (apply && fEditText[0] != '\0')
        {
            char* end = nullptr;
            const float v = std::strtof(fEditText, &end);
            if (end != fEditText && std::isfinite(v))
            {
                const int p = knobParam(fEdit);
                setOnce(p, whole(p) ? std::round(clampValue(p, v)) : clampValue(p, v));
            }
        }
        fEdit = -1;
        repaint();
    }

    int knobAt(const float x, const float y) const
    {
        for (int i = 0; i < kNumKnobs; ++i)
        {
            const KnobDef& k = kKnobs[i];
            const float dx = x - k.cx, dy = y - k.cy, r = k.r + 8.0f;
            if (isFader(k.param))
            {
                if (std::fabs(dx) <= 16.0f && std::fabs(dy) <= k.r + 10.0f)
                    return i;
                continue;
            }
            if (dx * dx + dy * dy <= r * r)
                return i;
        }
        return -1;
    }


    // value typed with the keyboard: the number in the unit of the parameter
    void formatNumber(const int p, char* buf, const size_t size) const
    {
        const float v = fValues[p];
        const char* fmt = "%.0f";
        if (p == kParamSmooth)
            fmt = "%.2f";
        else if (p == kParamOutput || p == kParamTempo || p == kParamDuck || (p == kParamDuckAttack && v < 9.95f))
            fmt = "%.1f";
        std::snprintf(buf, size, fmt, v);
    }

    static void frequencyText(const double hz, char* buf, const size_t size)
    {
        if (hz >= 1000.0)
            std::snprintf(buf, size, "%.2f kHz", hz / 1000.0);
        else
            std::snprintf(buf, size, "%.0f Hz", hz);
    }

    static void secondsText(const double t, char* buf, const size_t size)
    {
        if (t <= 0.0)
            std::snprintf(buf, size, "0");
        else if (t < 0.01)
            std::snprintf(buf, size, "%.1f ms", 1000.0 * t);
        else if (t < 1.0)
            std::snprintf(buf, size, "%.0f ms", 1000.0 * t);
        else
            std::snprintf(buf, size, "%.2f s", t);
    }

    // beats as a fraction when it is one of halves, thirds, quarters, sixths, eighths: "1 1/2"
    static void beatsText(const double b, char* buf, const size_t size)
    {
        const double whole = std::floor(b + 1e-9);
        const double frac = b - whole;
        if (frac < 1e-6)
        {
            std::snprintf(buf, size, "%.0f", whole);
            return;
        }
        for (const int d : { 2, 3, 4, 6, 8 })
        {
            const double n = frac * d;
            if (std::fabs(n - std::round(n)) < 1e-6)
            {
                if (whole > 0.0)
                    std::snprintf(buf, size, "%.0f %.0f/%d", whole, std::round(n), d);
                else
                    std::snprintf(buf, size, "%.0f/%d", std::round(n), d);
                return;
            }
        }
        std::snprintf(buf, size, "%.2f", b);
    }

    // short text under a knob; detail: the longer form of the tooltip title
    void valueText(const int p, char* buf, const size_t size, const bool detail) const
    {
        const float v = shownValue(p);
        switch (p)
        {
        case kParamRange:  secondsText(v * 1e-3, buf, size); break;
        case kParamSync:   std::snprintf(buf, size, "%s", v > 0.5f ? "on" : "off"); break;
        case kParamBeats:
            std::snprintf(buf, size, detail ? "%s beats" : "%s", kBeatNames[SpectroliteLaw::choice(v, kBeatCount)]);
            break;
        case kParamGrid:   std::snprintf(buf, size, "%s", kGridNames[SpectroliteLaw::choice(v, kGridCount)]); break;
        case kParamSteps:  std::snprintf(buf, size, "%s", kStepNames[SpectroliteLaw::choice(v, kStepCount)]); break;
        case kParamSwing:
            if (v < 50.5f)
                std::snprintf(buf, size, "off");
            else
                std::snprintf(buf, size, "%.0f %%", v);
            break;
        case kParamBounce:
            if (std::fabs(v) < 0.5f)
                std::snprintf(buf, size, "off");
            else
                std::snprintf(buf, size, "%+.0f %%", v);
            break;
        case kParamTempo:  std::snprintf(buf, size, "%.1f BPM", v); break;
        case kParamPreDelay:
            if (v <= 0.0f)
                std::snprintf(buf, size, "off");
            else
                secondsText(v * 1e-3, buf, size);
            break;
        case kParamPreBeats:
        {
            const double grid = kGrids[SpectroliteLaw::choice(fValues[kParamGrid], kGridCount)];
            const double b = grid > 0.0 ? std::round(v / grid) * grid : v;
            if (b <= 0.0)
            {
                std::snprintf(buf, size, "off");
                break;
            }
            char beats[24];
            beatsText(b, beats, sizeof(beats));
            if (detail)
            {
                char t[24];
                secondsText(b * 60.0 / std::max(1.0f, fValues[kParamTempoUsed]), t, sizeof(t));
                std::snprintf(buf, size, "%s beat%s = %s", beats, b > 1.0 ? "s" : "", t);
            }
            else
                std::snprintf(buf, size, "%s beat%s", beats, b > 1.0 ? "s" : "");
            break;
        }
        case kParamSmooth:
            if (v <= 0.0f)
                std::snprintf(buf, size, "off");
            else
                std::snprintf(buf, size, "%.2f oct", v);
            break;
        case kParamLowCut:
            if (v <= kLowCutOff)
                std::snprintf(buf, size, "off");
            else
                frequencyText(v, buf, size);
            break;
        case kParamHighCut:
            if (v >= kHighCutOff)
                std::snprintf(buf, size, "off");
            else
                frequencyText(v, buf, size);
            break;
        case kParamDry:
        case kParamWet:
            if (v <= kLevelOff + 0.05f)
                std::snprintf(buf, size, "off");
            else
                std::snprintf(buf, size, "%+.1f dB", v);
            break;
        case kParamWidth:
        case kParamMix:    std::snprintf(buf, size, "%.0f %%", v); break;
        case kParamOutput: std::snprintf(buf, size, "%+.1f dB", v); break;
        case kParamDuck:
            if (v < 0.05f)
                std::snprintf(buf, size, "off");
            else
                std::snprintf(buf, size, "%.1f dB", v);
            break;
        case kParamDuckThreshold: std::snprintf(buf, size, "%.0f dBFS", v); break;
        case kParamDuckAttack:    std::snprintf(buf, size, v < 9.95f ? "%.1f ms" : "%.0f ms", v); break;
        case kParamDuckRelease:   secondsText(v * 1e-3, buf, size); break;
        default:           std::snprintf(buf, size, "%.2f", v); break;
        }
    }

    static int listCount(const int l) { return l == kListBeats ? kBeatCount : l == kListGrid ? kGridCount : kStepCount; }

    static const char* listName(const int l, const int i)
    {
        return l == kListBeats ? kBeatNames[i] : l == kListGrid ? kGridNames[i] : kStepNames[i];
    }

    int listValue(const int l) const { return SpectroliteLaw::choice(fValues[kLists[l].param], listCount(l)); }

    bool listActive(const int l) const { return l == kListSteps ? fValues[kParamPingPong] > 0.5f : sync(); }

    int listAt(const float x, const float y) const
    {
        for (int l = 0; l < kNumLists; ++l)
            if (kLists[l].box.contains(x, y))
                return l;
        return -1;
    }

    // the open list: under its box, one row per value
    Rect listRect(const int l) const
    {
        const Rect& b = kLists[l].box;
        return { b.x, b.y + b.h + 2.0f, std::max(b.w, 90.0f), listCount(l) * kListRowH + 6.0f };
    }

    int listRowAt(const int l, const float x, const float y) const
    {
        const Rect r = listRect(l);
        if (!r.contains(x, y))
            return -1;
        const int i = static_cast<int>((y - r.y - 3.0f) / kListRowH);
        return i >= 0 && i < listCount(l) ? i : -1;
    }

    void openList(const int l)
    {
        fList = l;
        fListHover = -1;
        repaint();
    }

    void closeList()
    {
        fList = -1;
        repaint();
    }

    bool sync() const { return fValues[kParamSync] > 0.5f; }
    bool echoZero() const { return fValues[kParamEchoZero] > 0.5f; }

    // the host gives a tempo: it wins over TEMPO, shown in its place, faint and not settable
    bool hostTempo() const { return fValues[kParamHostTempo] > 0.0f; }
    bool knobLocked(const int k) const { return kKnobs[k].param == kParamTempo && hostTempo(); }

    // value shown by a parameter's knob: TEMPO shows the host's tempo when there is one
    float shownValue(const int p) const
    {
        return p == kParamTempo && hostTempo() ? fValues[kParamHostTempo] : fValues[p];
    }

    // knobs without effect with the other settings: drawn faint
    bool knobActive(const int k) const
    {
        switch (kKnobs[k].param)
        {
        case kParamRange: return !sync();
        case kParamTempo: return sync() && !hostTempo();
        case kParamDuckThreshold:
        case kParamDuckAttack:
        case kParamDuckRelease: return fValues[kParamDuck] >= 0.05f;   // no effect while the depth is 0
        default:          return true;
        }
    }

    // a pan position -1 .. 1: "C", "L 40", "R 100"
    static std::string panText(const double p)
    {
        char b[16];
        const int v = static_cast<int>(std::lround(100.0 * p));
        if (v == 0)
            std::snprintf(b, sizeof(b), "C");
        else
            std::snprintf(b, sizeof(b), "%c %d", v < 0 ? 'L' : 'R', std::abs(v));
        return b;
    }

    static std::string dbText(const float g)
    {
        char b[24];
        if (g <= 1e-6f)
            std::snprintf(b, sizeof(b), "-inf dB");
        else
            std::snprintf(b, sizeof(b), "%.1f dB", 20.0f * std::log10(g));
        return b;
    }

    void label(const float x, const float y, const float size, const Color& c, const int align,
               const char* str, const float spacing = 0.0f)
    {
        fontFaceId(fFont);
        fontSize(size);
        textLetterSpacing(spacing);
        fillColor(c);
        textAlign(align);
        text(x, y, str, nullptr);
    }

    void panel(const Rect& r)
    {
        beginPath();
        rect(r.x - 10, r.y - 10, r.w + 20, r.h + 24);
        roundedRect(r.x, r.y, r.w, r.h, 8);
        pathWinding(CW);
        fillPaint(boxGradient(r.x, r.y + 3, r.w, r.h, 10, 14, fT->panelShadow, transparent(fT->panelShadow)));
        fill();

        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 8);
        fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h, fT->panel0, fT->panel1));
        fill();
        sheen(r.x, r.y, r.w, r.h, 8);
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 8);
        strokeWidth(1.0f);
        strokeColor(fT->panelEdge);
        stroke();
    }

    // opalescent sheen over a filled box (nothing when the theme has none)
    void sheen(const float x, const float y, const float w, const float h, const float radius)
    {
        if (fT->sheen0.alpha <= 0.0f && fT->sheen1.alpha <= 0.0f && fT->sheen2.alpha <= 0.0f)
            return;
        beginPath();
        roundedRect(x, y, w, h, radius);
        fillPaint(linearGradient(x, y, x + w, y + h, fT->sheen0, fT->sheen1));
        fill();
        beginPath();
        roundedRect(x, y, w, h, radius);
        fillPaint(radialGradient(x + w * 0.2f, y, 0, std::fmax(w, h) * 0.7f, fT->sheen2, transparent(fT->sheen2)));
        fill();
    }

    // numbered section title: "1  INPUT  what it does"
    void sectionTitle(const Rect& r, const char* number, const char* title, const char* subtitle)
    {
        const float cx = r.x + 18, cy = r.y + 17;
        beginPath();
        circle(cx, cy, 8.5f);
        fillPaint(linearGradient(0, cy - 8, 0, cy + 8, fT->hot, fT->deep));
        fill();
        label(cx, cy + 0.5f, 10, fT->onAccent, ALIGN_CENTER | ALIGN_MIDDLE, number);
        label(cx + 15, cy, 11, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, title, 2);
        label(r.x + r.w - 12, cy, 9, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, subtitle, 0.5f);
    }

    void divider(const float x0, const float x1, const float y)
    {
        beginPath();
        moveTo(x0, y + 0.5f);
        lineTo(x1, y + 0.5f);
        strokeWidth(1.0f);
        strokeColor(fT->divider);
        stroke();
    }

    // small arrow in the gap between two sections: the signal goes from left to right
    void flowArrow(const float x, const float y, const bool down = false)
    {
        beginPath();
        if (down)
        {
            moveTo(x - 7, y - 3);
            lineTo(x, y + 4);
            lineTo(x + 7, y - 3);
        }
        else
        {
            moveTo(x - 3, y - 7);
            lineTo(x + 4, y);
            lineTo(x - 3, y + 7);
        }
        closePath();
        fillColor(fT->arrow);
        fill();
    }

    void button(const Rect& r, const bool on, const char* str, const float size = 11.0f)
    {
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 5);
        fillPaint(linearGradient(r.x, r.y, r.x, r.y + r.h,
                                 on ? fT->btnOn0 : fT->btnOff0,
                                 on ? fT->btnOn1 : fT->btnOff1));
        fill();
        strokeWidth(1.0f);
        strokeColor(on ? fT->btnOnEdge : fHover == hoverOf(r) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        if (str)
            label(r.x + r.w * 0.5f, r.y + r.h * 0.5f, size, on ? fT->onAccent : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, str, 1);
    }

    void led(const float x, const float y, const bool on)
    {
        if (on)
        {
            beginPath();
            circle(x, y, 10);
            fillPaint(radialGradient(x, y, 2, 10, fT->ledGlow, fT->ledGlowEnd));
            fill();
        }
        beginPath();
        circle(x, y, 4.0f);
        fillColor(on ? fT->ledOn : fT->ledOff);
        fill();
    }

    void segmented(const Rect& r, const char* const* labels, const int count, const int selected,
                   const float size)
    {
        const float sw = r.w / count;
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(fHover == hoverOf(r) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        for (int i = 0; i < count; ++i)
        {
            if (i == selected)
            {
                beginPath();
                roundedRect(r.x + i * sw + 1.5f, r.y + 1.5f, sw - 3.0f, r.h - 3.0f, 4);
                fillPaint(linearGradient(0, r.y, 0, r.y + r.h, fT->sel0, fT->sel1));
                fill();
            }
            label(r.x + (i + 0.5f) * sw, r.y + r.h * 0.5f, size, i == selected ? fT->onAccent : fT->dim,
                  ALIGN_CENTER | ALIGN_MIDDLE, labels[i], 0.5f);
        }
    }

    int hoverOf(const Rect& r) const
    {
        for (int z = 0; z < kNumZones; ++z)
            if (kZones[z].r.x == r.x && kZones[z].r.y == r.y)
                return kHoverZoneBase + z;
        return -2;
    }


    // ------------------------------------------------------------------ the settings heard

    // settings of the response as the DSP builds them (tempo: the one it uses), and what follows
    // from them; made again when they change
    void updateSettings()
    {
        const spectrolite::Settings s = SpectroliteLaw::settings(fValues, fCurves, fValues[kParamTempoUsed], sampleRate());
        const double pre = SpectroliteLaw::preDelay(fValues, fValues[kParamTempoUsed]);
        if (pre != fPre)
        {
            fPre = pre;
            fMapTheme = -1;   // the map is made again
        }
        if (fHaveSettings && ::operator==(s, fSettings))
            return;
        fSettings = s;
        fHaveSettings = true;
        fProfiles = spectrolite::profiles(s);
        fLength = spectrolite::lengthOf(s, fProfiles);
        fMapTheme = -1;   // the map is made again
    }

    // seconds of y = 1 on the delay curve
    double delayScale() const
    {
        return fSettings.sync ? fSettings.rangeBeats * 60.0 / std::max(1.0, fSettings.bpm) : fSettings.rangeMs * 1e-3;
    }

    bool panCurveOn() const { return fValues[kParamPanCurve] > 0.5f; }

    // the pan heard at u: the curve, or without it the neutral pan (centre; ping-pong: L 100, the
    // even echoes on the left, the odd ones mirrored)
    double panHeard(const double u) const
    {
        return panCurveOn() ? spectrolite::Profiles::at(fProfiles.pan, u) : spectrolite::neutralPan(fSettings);
    }

    // the value heard at u (profile) as a height of curve k
    double heardY(const int k, const double u) const
    {
        switch (k)
        {
        case spectrolite::kCurveDelay: return spectrolite::Profiles::at(fProfiles.tau, u) / delayScale();
        case spectrolite::kCurveFeedback: return spectrolite::Profiles::at(fProfiles.g, u) / spectrolite::kMaxFeedback;
        case spectrolite::kCurveDiffusion: return spectrolite::Profiles::at(fProfiles.d, u);
        case spectrolite::kCurvePan: return 0.5 * (panHeard(u) + 1.0);
        default:
        {
            const double a = spectrolite::Profiles::at(fProfiles.a, u);
            return a <= 0.0 ? 0.0 : std::fmax(0.0, (20.0 * std::log10(a) - spectrolite::kLevelFloorDb) / spectrolite::kLevelRangeDb);
        }
        }
    }

    // ------------------------------------------------------------------ the curve editor

    enum { kHitNone = 0, kHitPoint, kHitTension };

    const Curve& cur() const { return fCurves.c[fCurveSel]; }
    static float plotX(const double u) { return kPlot.x + kPlot.w * static_cast<float>(u); }
    static float plotY(const double y) { return kPlot.y + kPlot.h - kPlot.h * static_cast<float>(y); }
    static float plotU(const float x) { return std::fmin(std::fmax((x - kPlot.x) / kPlot.w, 0.0f), 1.0f); }

    // the handle under (x, y): a point or the tension diamond of a segment (only where its two
    // ends differ: elsewhere the tension does nothing)
    int curveHit(const float x, const float y, int& index) const
    {
        index = -1;
        float best = 8.0f * 8.0f;
        int kind = kHitNone;
        const Curve& e = cur();
        for (int i = 0; i < e.count; ++i)
        {
            const float dx = x - plotX(e.u[i]), dy = y - plotY(e.y[i]);
            if (dx * dx + dy * dy <= best)
            {
                best = dx * dx + dy * dy;
                kind = kHitPoint;
                index = i;
            }
        }
        if (kind != kHitNone)
            return kind;
        for (int i = 0; i + 1 < e.count; ++i)
        {
            if (!tensionShown(i))
                continue;
            const double um = 0.5 * (e.u[i] + e.u[i + 1]);
            const float dx = x - plotX(um), dy = y - plotY(e.at(um));
            if (dx * dx + dy * dy <= 7.0f * 7.0f)
            {
                index = i;
                return kHitTension;
            }
        }
        return kHitNone;
    }

    bool tensionShown(const int i) const
    {
        return cur().y[i] != cur().y[i + 1] && kPlot.w * (cur().u[i + 1] - cur().u[i]) > 18.0f;
    }

    // a click on the curves: true if handled
    bool curveMouse(const float x, const float y, const MouseEvent& ev)
    {
        const Rect area = { kPlot.x - 8, kPlot.y - 8, kPlot.w + 16, kPlot.h + 16 };
        if (!area.contains(x, y))
            return false;
        int index;
        const int kind = curveHit(x, y, index);
        DelayCurves c = fCurves;
        Curve& e = c.c[fCurveSel];
        if (ev.button == kMouseButtonRight)
        {
            if (kind != kHitPoint)
                return true;
            e.erase(index);
            setCurves(c);
            fCurveHoverKind = kHitNone;
            return true;
        }
        if (ev.button != kMouseButtonLeft)
            return true;
        const bool doubleClick = kind == fCurveClickKind && index == fCurveClickIndex && ev.time - fCurveClickTime < 350;
        fCurveClickKind = kind;
        fCurveClickIndex = index;
        fCurveClickTime = ev.time;
        if (doubleClick)
        {
            fCurveClickKind = kHitNone - 1;   // a third click is a new first one
            if (kind == kHitPoint && (index == 0 || index == e.count - 1))
                e = Curve(spectrolite::kCurveDefaults[fCurveSel]);   // an end: flat at the default
            else if (kind == kHitPoint)
                e.erase(index);
            else if (kind == kHitTension)
                e.t[index] = 0.0f;
            else
            {
                const float u = plotU(x);
                const float v = (kPlot.y + kPlot.h - y) / kPlot.h;
                if (u <= 0.0f || u >= 1.0f || e.insert(u, v) < 0)
                    return true;
            }
            setCurves(c);
            fCurveHoverKind = kHitNone;
            return true;
        }
        if (kind == kHitNone)
            return true;
        fCurveDrag = kind;
        fCurveDragIndex = index;
        fCurveLastX = x;
        fCurveLastY = y;
        repaint();
        return true;
    }

    // dragging a handle (Shift: fine)
    void curveDrag(const float x, const float y, const bool fine)
    {
        const float k = fine ? 0.2f : 1.0f;
        const float dx = (x - fCurveLastX) * k, dy = (y - fCurveLastY) * k;
        fCurveLastX = x;
        fCurveLastY = y;
        DelayCurves c = fCurves;
        Curve& e = c.c[fCurveSel];
        const int i = fCurveDragIndex;
        if (fCurveDrag == kHitPoint)
        {
            if (i > 0 && i < e.count - 1)
                e.u[i] = std::fmin(std::fmax(e.u[i] + dx / kPlot.w, e.u[i - 1] + 2.0f * e.kMinGap), e.u[i + 1] - 2.0f * e.kMinGap);
            e.y[i] = std::fmin(std::fmax(e.y[i] - dy / kPlot.h, 0.0f), 1.0f);
        }
        else
        {
            // up: the segment bows up, whatever its direction
            e.t[i] = std::fmin(std::fmax(e.t[i] - dy / 60.0f, -1.0f), 1.0f);
        }
        setCurves(c);
    }

    // ------------------------------------------------------------------ parts

    void drawBackground()
    {
        beginPath();
        rect(0, 0, kW, kH);
        fillPaint(linearGradient(0, 0, 0, kH, fT->bg1, fT->bg0));
        fill();

        beginPath();
        rect(0, 0, kW, kH);
        fillPaint(radialGradient(kW * 0.5f, kH + 80, 40, 560, fT->bgGlow, transparent(fT->bgGlow)));
        fill();

        panel(kSecCurves);
        flowArrow(kSecCurves.x + kSecCurves.w + 5, kSecTime.y + kSecTime.h * 0.5f);
        panel(kSecTime);
        flowArrow(kSecTime.x + kSecTime.w * 0.5f, kSecTime.y + kSecTime.h + 5, true);
        panel(kSecOut);
        // bottom row: PATTERN -> ECHOES -> DUCKING -> MIX
        panel(kSecPattern);
        flowArrow(kSecPattern.x + kSecPattern.w + 5, kSecPattern.y + kSecPattern.h * 0.5f);
        panel(kBottom);
        flowArrow(kBottom.x + kBottom.w + 5, kBottom.y + kBottom.h * 0.5f);
        panel(kSecDuck);
        flowArrow(kSecDuck.x + kSecDuck.w + 5, kSecDuck.y + kSecDuck.h * 0.5f);
        panel(kSecMix);
    }

    void drawHeader()
    {
        beginPath();
        rect(0, 0, kW, 56);
        fillPaint(linearGradient(0, 0, 0, 56, fT->header0, fT->header1));
        fill();
        sheen(0, 0, kW, 56, 0);
        beginPath();
        moveTo(0, 56.5f);
        lineTo(kW, 56.5f);
        strokeColor(fT->headerLine);
        strokeWidth(1.0f);
        stroke();

        fontFaceId(fFont);
        fontSize(30);
        textLetterSpacing(5);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fontBlur(10);
        fillColor(fT->brandGlow);
        text(26, 29, "SPECTROLITE", nullptr);
        fontBlur(0);
        fillPaint(linearGradient(0, 14, 0, 44, fT->ledOn, fT->hot));
        text(26, 29, "SPECTROLITE", nullptr);
        const float brandEnd = 26.0f + textBounds(26, 29, "SPECTROLITE", nullptr, fBrandBounds);
        label(brandEnd + 14, 31, 14, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "DELAY", 5);

        // preset drop-down box
        beginPath();
        roundedRect(kPreset.x, kPreset.y, kPreset.w, kPreset.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(fMenuOpen || fNaming ? fT->gold : fHover == hoverOf(kPreset) ? fT->hoverEdge : fT->panelEdge);
        stroke();
        char name[64];
        if (fNaming)
        {
            std::snprintf(name, sizeof(name), "%s_", fNameText.c_str());
            label(kPreset.x + 12, kPreset.y + kPreset.h * 0.5f, 12, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, name, 0.5f);
        }
        else
        {
            std::snprintf(name, sizeof(name), "%s%s", fPresetName.c_str(), presetModified() ? " *" : "");
            label(kPreset.x + 12, kPreset.y + kPreset.h * 0.5f, 12, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, name, 0.5f);
        }
        // arrow: down when closed, up when open
        const float ax = kPreset.x + kPreset.w - 14, ay = kPreset.y + kPreset.h * 0.5f, d = fMenuOpen ? -1.0f : 1.0f;
        beginPath();
        moveTo(ax - 5, ay - 2.5f * d);
        lineTo(ax + 5, ay - 2.5f * d);
        lineTo(ax, ay + 3.5f * d);
        closePath();
        fillColor(fMenuOpen ? fT->gold : fT->dim);
        fill();

        // A / B and copy
        const char* const ab[2] = { "A", "B" };
        segmented(kAB, ab, 2, fSlot, 11);
        button(kCopy, false, fSlot == 0 ? "A>B" : "B>A", 9);

        // theme
        segmented(kTheme, kThemeNames, SpectrolitePrefs::kThemeCount, fTheme, 9);

        // random: a one-shot button (no state)
        button(kRandom, false, "RANDOM", 9);

        // bypass
        const bool bypassed = fValues[kParamBypass] > 0.5f;
        button(kBypass, bypassed, nullptr);
        led(kBypass.x + 16, kBypass.y + kBypass.h * 0.5f, !bypassed);
        label(kBypass.x + kBypass.w * 0.5f + 9, kBypass.y + kBypass.h * 0.5f, 11.5f, bypassed ? fT->bypassText : fT->text,
              ALIGN_CENTER | ALIGN_MIDDLE, bypassed ? "BYPASSED" : "ACTIVE", 1.8f);
    }

    void drawCurvesSection()
    {
        sectionTitle(kSecCurves, "1", "CURVES", "over the frequency");
        segmented(kCurveSel, kCurveNames, spectrolite::kCurveCount, fCurveSel, 10);
        const Rect& r = kPlot;
        plotFrame(r);

        // frequency grid and labels
        static const double kFreqs[] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
        static const char* const kFreqNames[] = { "50", "100", "200", "500", "1k", "2k", "5k", "10k" };
        beginPath();
        for (const double f : kFreqs)
        {
            const float x = plotX(spectrolite::uOfFreq(f));
            moveTo(x + 0.5f, r.y);
            lineTo(x + 0.5f, r.y + r.h);
        }
        strokeWidth(1.0f);
        strokeColor(fT->grid);
        stroke();
        for (size_t j = 0; j < sizeof(kFreqs) / sizeof(kFreqs[0]); ++j)
            label(plotX(spectrolite::uOfFreq(kFreqs[j])), r.y + r.h + 9, 8, fT->faint, ALIGN_CENTER | ALIGN_MIDDLE, kFreqNames[j]);
        label(r.x + r.w, r.y + r.h + 9, 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, "Hz");

        drawCurveScale();

        // the other curves, thin; the one edited: the curve heard dashed, the drawn one with its handles
        save();
        scissor(r.x - 8, r.y - 8, r.w + 16, r.h + 16);
        for (int k = 0; k < spectrolite::kCurveCount; ++k)
            if (k != fCurveSel)
            {
                const Color c(fT->gold, transparent(fT->gold), 0.65f);
                curveLine([&](const double u) { return fCurves.c[k].at(u); }, 1.0f, c, false);
                // its name at the right end, above the line (below it near the top)
                const float ye = plotY(fCurves.c[k].at(1.0));
                label(r.x + r.w - 4, ye < r.y + 14 ? ye + 8 : ye - 7, 8, Color(fT->gold, transparent(fT->gold), 0.4f),
                      ALIGN_RIGHT | ALIGN_MIDDLE, kCurveNames[k], 0.8f);
            }
        curveLine([&](const double u) { return heardY(fCurveSel, u); }, 1.4f, fT->hot, true);
        curveLine([&](const double u) { return cur().at(u); }, 1.8f, fT->gold, false);
        drawHandles();
        restore();
        if (fCurveSel == spectrolite::kCurvePan && !panCurveOn())
            label(r.x + r.w * 0.5f, r.y + 14, 10, fT->hot, ALIGN_CENTER | ALIGN_MIDDLE,
                  fSettings.pingPong ? "PAN CURVE off: the classic ping-pong (dashed)"
                                     : "PAN CURVE off: the delay in the centre (dashed)", 0.3f);
        drawReadout();
    }

    // a curve over the plot, one point per 2 pixels
    template <typename F>
    void curveLine(const F& yOf, const float width, const Color& c, const bool dashed)
    {
        const Rect& r = kPlot;
        const int n = static_cast<int>(r.w / 2.0f);
        beginPath();
        for (int i = 0; i <= n; ++i)
        {
            const double u = static_cast<double>(i) / n;
            const float x = plotX(u), y = plotY(std::fmin(std::fmax(yOf(u), 0.0), 1.0));
            if (i == 0 || (dashed && (i / 3) % 2 == 0 && i % 3 == 0))
                moveTo(x, y);
            else if (!dashed || (i / 3) % 2 == 0)
                lineTo(x, y);
            else
                moveTo(x, y);
        }
        lineJoin(ROUND);
        strokeWidth(width);
        strokeColor(c);
        stroke();
    }

    // scale of the curve edited, on the left of the plot
    void drawCurveScale()
    {
        const Rect& r = kPlot;
        std::vector<std::pair<double, std::string>> ticks;   // height, text
        char b[32];
        switch (fCurveSel)
        {
        case spectrolite::kCurveDelay:
            if (fSettings.sync)
            {
                // steps of the grid (doubled until at most 8 lines), in beats
                double step = fSettings.gridBeats > 0.0 ? fSettings.gridBeats : 0.25;
                while (fSettings.rangeBeats / step > 8.0)
                    step *= 2.0;
                for (double v = 0.0; v <= fSettings.rangeBeats + 1e-9; v += step)
                {
                    beatsText(v, b, sizeof(b));
                    ticks.push_back({ v / fSettings.rangeBeats, b });
                }
            }
            else
                for (int i = 0; i <= 4; ++i)
                {
                    secondsText(fSettings.rangeMs * 1e-3 * i / 4.0, b, sizeof(b));
                    ticks.push_back({ i / 4.0, b });
                }
            break;
        case spectrolite::kCurveFeedback:
            for (const double v : { 0.0, 0.25, 0.5, 0.75, 0.95 })
            {
                std::snprintf(b, sizeof(b), "%.0f %%", 100.0 * v);
                ticks.push_back({ v / spectrolite::kMaxFeedback, b });
            }
            break;
        case spectrolite::kCurveDiffusion:
            for (int i = 0; i <= 4; ++i)
            {
                std::snprintf(b, sizeof(b), "%d %%", 25 * i);
                ticks.push_back({ i / 4.0, b });
            }
            break;
        case spectrolite::kCurvePan:
            for (int i = 0; i <= 4; ++i)
                ticks.push_back({ i / 4.0, panText(0.5 * i - 1.0) });
            break;
        default:
            for (const double db : { 6.0, 0.0, -12.0, -24.0, -36.0, -48.0 })
            {
                std::snprintf(b, sizeof(b), "%+.0f dB", db);
                ticks.push_back({ (db - spectrolite::kLevelFloorDb) / spectrolite::kLevelRangeDb, b });
            }
            ticks.push_back({ 0.0, "-inf" });
            break;
        }
        beginPath();
        for (const auto& t : ticks)
        {
            moveTo(r.x, plotY(t.first) + 0.5f);
            lineTo(r.x + r.w, plotY(t.first) + 0.5f);
        }
        strokeWidth(1.0f);
        strokeColor(fT->grid);
        stroke();
        for (const auto& t : ticks)
            label(r.x - 6, plotY(t.first), 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, t.second.c_str());
    }

    void drawHandles()
    {
        const Curve& e = cur();
        for (int i = 0; i + 1 < e.count; ++i)
        {
            if (!tensionShown(i))
                continue;
            const double um = 0.5 * (e.u[i] + e.u[i + 1]);
            const float cx = plotX(um), cy = plotY(e.at(um));
            const bool on = (fCurveDrag == kHitTension && fCurveDragIndex == i)
                         || (fCurveDrag == kHitNone && fCurveHoverKind == kHitTension && fCurveHoverIndex == i);
            const float d = on ? 5.0f : 3.5f;
            beginPath();
            moveTo(cx, cy - d); lineTo(cx + d, cy); lineTo(cx, cy + d); lineTo(cx - d, cy); closePath();
            fillColor(fT->well);
            fill();
            strokeWidth(1.2f);
            strokeColor(fT->gold);
            stroke();
        }
        for (int i = 0; i < e.count; ++i)
        {
            const bool on = (fCurveDrag == kHitPoint && fCurveDragIndex == i)
                         || (fCurveDrag == kHitNone && fCurveHoverKind == kHitPoint && fCurveHoverIndex == i);
            beginPath();
            circle(plotX(e.u[i]), plotY(e.y[i]), on ? 5.5f : 4.0f);
            fillColor(on ? fT->hot : fT->gold);
            fill();
            strokeWidth(1.0f);
            strokeColor(fT->well);
            stroke();
        }
    }

    // values heard at the frequency under the mouse (or of the point dragged)
    void drawReadout()
    {
        const Rect& r = kReadout;
        double u = fMouseU;
        if (fCurveDrag == kHitPoint)
            u = cur().u[fCurveDragIndex];
        const float y = r.y + r.h * 0.5f;
        if (u < 0.0)
        {
            label(r.x + r.w * 0.5f, y, 10, fT->faint, ALIGN_CENTER | ALIGN_MIDDLE,
                  "drag a point, double-click to add one; the values heard show here under the mouse", 0.3f);
            return;
        }
        const double tau = spectrolite::Profiles::at(fProfiles.tau, u);
        const double g = spectrolite::Profiles::at(fProfiles.g, u);
        const double a = spectrolite::Profiles::at(fProfiles.a, u);
        char f[24], d[48], t[24], line[200];
        frequencyText(spectrolite::freqOfU(u), f, sizeof(f));
        secondsText(tau, d, sizeof(d));
        if (fSettings.sync)
        {
            char bt[24];
            beatsText(tau * fSettings.bpm / 60.0, bt, sizeof(bt));
            std::snprintf(d + std::strlen(d), sizeof(d) - std::strlen(d), " (%s beat)", bt);
        }
        // echoes down to -60 dB below the first: (n + 1) tau, or n tau with AT 0 (swung, bouncing);
        // rising: up to the loudest
        const spectrolite::Pattern pt = spectrolite::patternOf(fSettings, fProfiles);
        const double n = pt.rise ? pt.riseN - 1.0 : g > 0.0 ? std::floor(std::log(1e-3) / std::log(g)) : 0.0;
        secondsText(pt.coef(static_cast<int>(std::min(n, pt.limit - 1.0))) * tau, t, sizeof(t));
        const double dif = spectrolite::Profiles::at(fProfiles.d, u), pan = panHeard(u);
        // with ping-pong, the places of the even and odd echoes
        const std::string where = fSettings.pingPong ? panText(pan) + " / " + panText(-pan) : panText(pan);
        std::snprintf(line, sizeof(line), "%s   delay %s   feedback %.0f %%   level %s   diffusion %.0f %%   pan %s   "
                      "echoes for %s", f, d, 100.0 * g, dbText(static_cast<float>(a)).c_str(), 100.0 * dif,
                      where.c_str(), t);
        label(r.x + r.w * 0.5f, y, 10.5f, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, line, 0.3f);
    }

    void drawTimeSection()
    {
        const Rect& r = kSecTime;
        sectionTitle(r, "2", "TIME", "free or on the tempo");
        button(kSync, sync(), "SYNC", 10);
        label(kSync.x + kSync.w * 0.5f, kSync.y + kSync.h + 28, 11, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, "MODE", 1.5f);
        drawKnob(kKnobRange);
        drawListBox(kListBeats);
        drawListBox(kListGrid);
        drawKnob(kKnobTempo);
        divider(r.x + 12, r.x + r.w - 12, 196);
        drawKnob(kKnobPre);
        drawKnob(kKnobSmooth);

        const float x = kTimeInfo.x;
        char b[96], s0[24], s1[24];
        if (sync())
        {
            std::snprintf(b, sizeof(b), "tempo %.1f BPM", fSettings.bpm);
            label(x, kTimeInfo.y + 10, 10, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, b, 0.3f);
            secondsText(delayScale(), s0, sizeof(s0));
            std::snprintf(b, sizeof(b), "top of the curve: %s beat%s = %s", kBeatNames[listValue(kListBeats)],
                          fSettings.rangeBeats > 1.0 ? "s" : "", s0);
        }
        else
        {
            label(x, kTimeInfo.y + 10, 10, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, "free time", 0.3f);
            secondsText(delayScale(), s0, sizeof(s0));
            std::snprintf(b, sizeof(b), "top of the curve: %s", s0);
        }
        label(x, kTimeInfo.y + 28, 9.5f, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, b, 0.2f);
        const auto mm = std::minmax_element(fProfiles.tau.begin(), fProfiles.tau.end());
        secondsText(*mm.first, s0, sizeof(s0));
        secondsText(*mm.second, s1, sizeof(s1));
        std::snprintf(b, sizeof(b), "delays heard: %s to %s", s0, s1);
        label(x, kTimeInfo.y + 44, 9.5f, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, b, 0.2f);
    }

    void drawOutputSection()
    {
        sectionTitle(kSecOut, "3", "TONE & STEREO", "of the delay");
        button(kPingPong, fValues[kParamPingPong] > 0.5f, "PING-PONG", 9);
        button(kPanCurve, panCurveOn(), "PAN CURVE", 9);
        drawListBox(kListSteps);
        const Rect& st = kLists[kListSteps].box;
        label(st.x + st.w * 0.5f, st.y + st.h + 22, 11, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, "PAN", 1.5f);
        for (int k = kKnobLowCut; k <= kKnobWidth; ++k)
            drawKnob(k);
    }

    void drawMixSection()
    {
        sectionTitle(kSecMix, "6", "MIX", "");
        // scale of the dry and delay faders, on the left of the dry one
        const KnobDef& f = kKnobs[kKnobDry];
        const float marks[] = { 6.0f, 0.0f, -12.0f, -24.0f, -40.0f, -60.0f };
        for (const float db : marks)
        {
            char b[8];
            std::snprintf(b, sizeof(b), db <= kLevelOff ? "-inf" : db > 0.0f ? "+%.0f" : "%.0f", db);
            label(f.cx - 15, f.cy + f.r - 2.0f * f.r * levelToNorm(db), 7.5f, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, b);
        }
        drawKnob(kKnobDry);
        drawKnob(kKnobWet);
        drawKnob(kKnobOutput);
        drawLink();
        drawMeters();
    }

    void drawDuckSection()
    {
        sectionTitle(kSecDuck, "5", "DUCKING", "");
        for (int k = kKnobDuck; k <= kKnobDuckRelease; ++k)
            drawKnob(k);

        // cut of the delay, 0 .. 30 dB, growing from the left (as Tinplate)
        const Rect& m = kDuckMeter;
        const float cy = m.y + m.h * 0.5f;
        label(m.x - 8, cy, 9.5f, fT->text, ALIGN_RIGHT | ALIGN_MIDDLE, "CUT", 1);
        beginPath();
        roundedRect(m.x, m.y, m.w, m.h, 2);
        fillColor(fT->deepWell);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->meterEdge);
        stroke();
        const float cut = fValues[kParamMeterDuck];
        const float f = std::fmin(std::fmax(cut / 30.0f, 0.0f), 1.0f);
        if (f > 0.002f)
        {
            beginPath();
            roundedRect(m.x + 1.5f, m.y + 1.5f, (m.w - 3.0f) * f, m.h - 3.0f, 1.5f);
            fillPaint(linearGradient(m.x, 0, m.x + m.w, 0, fT->deep, fT->hot));
            fill();
        }
        beginPath();
        for (int d = 10; d < 30; d += 10)
        {
            const float x = m.x + 1.5f + (m.w - 3.0f) * d / 30.0f;
            moveTo(x + 0.5f, m.y - 2);
            lineTo(x + 0.5f, m.y + m.h + 2);
        }
        strokeColor(fT->meterEdge);
        stroke();
        char b[16];
        std::snprintf(b, sizeof(b), cut >= 0.05f ? "-%.1f" : "0", cut);
        label(m.x + m.w + 8, cy, 9, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, b);
    }

    // chain between the dry and delay faders: whole when linked, broken when not
    void drawLink()
    {
        const float cx = kLink.x + kLink.w * 0.5f, cy = kLink.y + kLink.h * 0.5f;
        const bool hover = fHover == kHoverZoneBase + kZoneLink;
        strokeWidth(1.6f);
        strokeColor(linked() ? fT->gold : hover ? fT->text : fT->dim);
        beginPath();
        if (linked())
        {
            roundedRect(cx - 9.5f, cy - 3.5f, 11.0f, 7.0f, 3.5f);
            roundedRect(cx - 1.5f, cy - 3.5f, 11.0f, 7.0f, 3.5f);
        }
        else
        {
            roundedRect(cx - 11.0f, cy - 3.5f, 9.0f, 7.0f, 3.5f);
            roundedRect(cx + 2.0f, cy - 3.5f, 9.0f, 7.0f, 3.5f);
            moveTo(cx - 1.0f, cy - 5.0f);
            lineTo(cx - 0.2f, cy - 8.0f);
            moveTo(cx + 1.0f, cy + 5.0f);
            lineTo(cx + 0.2f, cy + 8.0f);
        }
        stroke();
    }

    // vertical fader: track, fill from the bottom to the cap, ticks, label and value below
    void drawFader(const int i)
    {
        const KnobDef& k = kKnobs[i];
        const int p = k.param;
        const bool active = i == fHover || i == fDrag || i == fEdit;
        const float n = toNorm(p, fValues[p]);
        const float top = k.cy - k.r, bottom = k.cy + k.r, y = bottom - 2.0f * k.r * n;

        beginPath();
        roundedRect(k.cx - 3.0f, top - 3.0f, 6.0f, 2.0f * k.r + 6.0f, 3.0f);
        fillColor(fT->deepWell);
        fill();
        if (n > 0.001f)
        {
            beginPath();
            roundedRect(k.cx - 3.0f, y, 6.0f, bottom + 3.0f - y, 3.0f);
            fillPaint(linearGradient(0, bottom, 0, top, fT->deep, active ? fT->gold : fT->hot));
            fill();
        }
        // ticks: 0 dB and the marks of the scale
        beginPath();
        if (p == kParamOutput)
        {
            for (float db = -24.0f; db <= 12.0f; db += 12.0f)
            {
                const float ty = bottom - 2.0f * k.r * toNorm(p, db);
                moveTo(k.cx + 8.0f, ty + 0.5f);
                lineTo(k.cx + (db == 0.0f ? 15.0f : 12.0f), ty + 0.5f);
            }
        }
        else
        {
            const float marks[] = { 6.0f, 0.0f, -12.0f, -24.0f, -40.0f };
            for (const float db : marks)
            {
                const float ty = bottom - 2.0f * k.r * levelToNorm(db);
                moveTo(k.cx - 12.0f, ty + 0.5f);
                lineTo(k.cx - (db == 0.0f ? 7.0f : 9.0f), ty + 0.5f);
            }
        }
        strokeWidth(1.0f);
        strokeColor(fT->grid);
        stroke();

        // cap
        beginPath();
        roundedRect(k.cx - 13.0f, y - 6.0f + 2.0f, 26.0f, 12.0f, 3.0f);
        fillColor(fT->knobShadow);
        fill();
        beginPath();
        roundedRect(k.cx - 13.0f, y - 6.0f, 26.0f, 12.0f, 3.0f);
        fillPaint(linearGradient(0, y - 6.0f, 0, y + 6.0f, fT->knob0, fT->knob1));
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->knobEdge);
        stroke();
        beginPath();
        moveTo(k.cx - 9.0f, y + 0.5f);
        lineTo(k.cx + 9.0f, y + 0.5f);
        strokeWidth(1.6f);
        strokeColor(active ? fT->gold : fT->pointer);
        stroke();

        char buf[48];
        valueText(p, buf, sizeof(buf), false);
        label(k.cx, bottom + 19.0f, 9.5f, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, k.label, 1.0f);
        const float vy = bottom + 33.0f;
        if (i == fEdit)
        {
            const float bw = 46.0f, bx = k.cx - bw * 0.5f;
            beginPath();
            roundedRect(bx, vy - 9, bw, 18, 4);
            fillColor(fT->deepWell);
            fill();
            strokeWidth(1.0f);
            strokeColor(fT->gold);
            stroke();
            char e[40];
            std::snprintf(e, sizeof(e), "%s_", fEditText);
            label(k.cx, vy, 10.5f, fT->gold, ALIGN_CENTER | ALIGN_MIDDLE, e);
        }
        else
            label(k.cx, vy, 9.5f, active ? fT->gold : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, buf);
    }

    // box of a list: label below, as a knob; faint while it has no effect
    void drawListBox(const int l)
    {
        const ListDef& d = kLists[l];
        const Rect& b = d.box;
        const bool active = listActive(l), open = fList == l;
        if (!active)
            globalAlpha(0.35f);
        beginPath();
        roundedRect(b.x, b.y, b.w, b.h, 5);
        fillColor(fT->well);
        fill();
        strokeWidth(1.0f);
        strokeColor(open ? fT->gold : fHover == kHoverListBase + l ? fT->hoverEdge : fT->panelEdge);
        stroke();
        char text[32];
        std::snprintf(text, sizeof(text), l == kListSteps ? "STEPS %s" : "%s", listName(l, listValue(l)));
        label(b.x + 9, b.y + b.h * 0.5f, l == kListSteps ? 9.5f : 11.5f, open ? fT->gold : fT->text,
              ALIGN_LEFT | ALIGN_MIDDLE, text, 0.3f);
        const float ax = b.x + b.w - 11, ay = b.y + b.h * 0.5f, dd = open ? -1.0f : 1.0f;
        beginPath();
        moveTo(ax - 4, ay - 2 * dd);
        lineTo(ax + 4, ay - 2 * dd);
        lineTo(ax, ay + 3 * dd);
        closePath();
        fillColor(open ? fT->gold : fT->dim);
        fill();
        if (d.label)
            label(b.x + b.w * 0.5f, b.y + b.h + 28, 11, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, d.label, 1.5f);
        if (!active)
            globalAlpha(1.0f);
    }

    // open list, over everything: the values, the current one marked with a dot
    void drawList(const int l)
    {
        const Rect r = listRect(l);
        beginPath();
        rect(r.x - 10, r.y - 6, r.w + 20, r.h + 22);
        roundedRect(r.x, r.y, r.w, r.h, 6);
        pathWinding(CW);
        fillPaint(boxGradient(r.x, r.y + 3, r.w, r.h, 8, 12, fT->panelShadow, transparent(fT->panelShadow)));
        fill();
        beginPath();
        roundedRect(r.x, r.y, r.w, r.h, 6);
        fillColor(fT->tipBg);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();
        const int current = listValue(l);
        for (int i = 0; i < listCount(l); ++i)
        {
            const Rect row = { r.x, r.y + 3.0f + i * kListRowH, r.w, kListRowH };
            const float cy = row.y + row.h * 0.5f;
            const bool hover = i == fListHover;
            if (hover)
                menuHighlight(row);
            const Color c = hover ? fT->onAccent : i == current ? fT->gold : fT->text;
            if (i == current)
            {
                beginPath();
                circle(row.x + 10, cy, 2.5f);
                fillColor(c);
                fill();
            }
            label(row.x + 20, cy, 11.5f, c, ALIGN_LEFT | ALIGN_MIDDLE, listName(l, i), 0.3f);
        }
    }

    // faint while it has no effect with the other settings
    void drawKnob(const int i)
    {
        if (isFader(kKnobs[i].param))
        {
            drawFader(i);
            return;
        }
        const bool active = knobActive(i);
        if (!active)
            globalAlpha(0.35f);
        drawKnobBody(i);
        if (!active)
            globalAlpha(1.0f);
    }

    void drawKnobBody(const int i)
    {
        const KnobDef& k = kKnobs[i];
        const int p = knobParam(i);
        const bool active = i == fHover || i == fDrag || i == fEdit;
        const float n = std::fmin(std::fmax(toNorm(p, shownValue(p)), 0.0f), 1.0f);
        const float a = kArcStart + n * kArcSweep;
        const bool big = k.r > 35.0f;
        const float track = k.r + (big ? 9.0f : 6.0f);
        const float tw = big ? 5.0f : 3.5f;

        beginPath();
        arc(k.cx, k.cy, track, kArcStart, kArcStart + kArcSweep, CW);
        lineCap(ROUND);
        strokeWidth(tw);
        strokeColor(fT->deepWell);
        stroke();

        if (n > 0.001f)
        {
            beginPath();
            arc(k.cx, k.cy, track, kArcStart, a, CW);
            strokeWidth(tw * 3.2f);
            strokeColor(active ? fT->arcGlowActive : fT->arcGlow);
            stroke();

            beginPath();
            arc(k.cx, k.cy, track, kArcStart, a, CW);
            strokeWidth(tw);
            strokePaint(linearGradient(k.cx - track, k.cy + track, k.cx + track, k.cy - track, fT->deep,
                                       active ? fT->gold : fT->hot));
            stroke();
        }

        beginPath();
        circle(k.cx, k.cy + 4, k.r + 2);
        fillPaint(radialGradient(k.cx, k.cy + 4, k.r - 4, k.r + 8, fT->knobShadow, transparent(fT->knobShadow)));
        fill();

        beginPath();
        circle(k.cx, k.cy, k.r);
        fillPaint(linearGradient(k.cx, k.cy - k.r, k.cx, k.cy + k.r, fT->knob0, fT->knob1));
        fill();
        beginPath();
        circle(k.cx, k.cy, k.r * 0.84f);
        fillPaint(radialGradient(k.cx - k.r * 0.3f, k.cy - k.r * 0.4f, 2, k.r * 1.1f,
                                 fT->knobIn0, fT->knobIn1));
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->knobEdge);
        stroke();

        const float ca = std::cos(a), sa = std::sin(a);
        beginPath();
        moveTo(k.cx + ca * k.r * 0.30f, k.cy + sa * k.r * 0.30f);
        lineTo(k.cx + ca * k.r * 0.78f, k.cy + sa * k.r * 0.78f);
        lineCap(ROUND);
        strokeWidth(big ? 4.0f : 3.0f);
        strokeColor(fT->pointerGlow);
        stroke();
        strokeWidth(big ? 2.2f : 1.8f);
        strokeColor(active ? fT->gold : fT->pointer);
        stroke();

        char buf[48];
        valueText(p, buf, sizeof(buf), false);
        const float gap = big ? 26.0f : 17.0f;
        label(k.cx, k.cy + k.r + gap, big ? 13 : 11, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, k.label, big ? 3 : 1.5f);
        const float vx = k.cx, vy = k.cy + k.r + gap + (big ? 17.0f : 15.0f);

        if (i == fEdit)
        {
            const float bw = 76.0f, bx = vx - bw * 0.5f;
            beginPath();
            roundedRect(bx, vy - 10, bw, 20, 4);
            fillColor(fT->deepWell);
            fill();
            strokeWidth(1.0f);
            strokeColor(fT->gold);
            stroke();
            char e[40];
            std::snprintf(e, sizeof(e), "%s_", fEditText);
            label(bx + bw * 0.5f, vy, 12, fT->gold, ALIGN_CENTER | ALIGN_MIDDLE, e);
        }
        else
        {
            label(vx, vy, big ? 12 : 11, active ? fT->gold : fT->dim, ALIGN_CENTER | ALIGN_MIDDLE, buf);
        }
    }

    // vertical peak meter, -60 .. +6 dBFS, its name under it
    void meterBar(const int row, const char* name, const float db)
    {
        const float x = kMeterX[row], h = kMeterBottom - kMeterTop;
        beginPath();
        roundedRect(x, kMeterTop, kMeterW, h, 2);
        fillColor(fT->deepWell);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->meterEdge);
        stroke();
        const float f = std::fmin(std::fmax((db + 60.0f) / 66.0f, 0.0f), 1.0f);
        if (f > 0.002f)
        {
            const float top = kMeterBottom - 1.5f - (h - 3.0f) * f;
            beginPath();
            roundedRect(x + 1.5f, top, kMeterW - 3.0f, kMeterBottom - 1.5f - top, 1.5f);
            fillPaint(linearGradient(0, kMeterBottom, 0, kMeterTop, fT->map1, row == 1 ? fT->map2 : fT->map3));
            fill();
        }
        // 0 dBFS tick
        const float y0 = kMeterBottom - 1.5f - (h - 3.0f) * (60.0f / 66.0f);
        beginPath();
        moveTo(x - 2, y0 + 0.5f);
        lineTo(x + kMeterW + 2, y0 + 0.5f);
        strokeColor(fT->gridZero);
        stroke();
        label(x + kMeterW * 0.5f, kMeterBottom + 19.0f, 7.5f, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, name);
    }

    void drawMeters()
    {
        meterBar(0, "IN", fValues[kParamMeterIn]);
        meterBar(1, "DEL", fValues[kParamMeterWet]);
        meterBar(2, "OUT", fValues[kParamMeterOut]);
        // dBFS scale on the left of the bars
        const float h = kMeterBottom - kMeterTop;
        const float marks[] = { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f };
        for (const float db : marks)
        {
            const float y = kMeterBottom - 1.5f - (h - 3.0f) * ((db + 60.0f) / 66.0f);
            char b[8];
            std::snprintf(b, sizeof(b), "%.0f", db);
            label(kMeterX[0] - 4.0f, y, 7, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, b);
        }
    }

    void legendLine(const float y, const Color& c, const bool dashed, const char* text)
    {
        beginPath();
        if (dashed)
            for (float xx = kBottom.x + 12; xx < kBottom.x + 26; xx += 5.0f)
            {
                moveTo(xx, y + 0.5f);
                lineTo(xx + 2.5f, y + 0.5f);
            }
        else
        {
            moveTo(kBottom.x + 12, y + 0.5f);
            lineTo(kBottom.x + 26, y + 0.5f);
        }
        lineCap(ROUND);
        strokeWidth(dashed ? 1.6f : 2.0f);
        strokeColor(c);
        stroke();
        label(kBottom.x + 32, y, 9.5f, fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, text, 0.3f);
    }

    void plotFrame(const Rect& r)
    {
        beginPath();
        rect(r.x, r.y, r.w, r.h);
        fillColor(fT->plot);
        fill();
    }

    // colour of a level of the map, 0 (-48 dB or less) .. 1 (0 dB)
    Color mapColour(const float u) const
    {
        const Color* const c[4] = { &fT->plot, &fT->map1, &fT->map2, &fT->map3 };
        const float x = std::fmin(std::fmax(u, 0.0f), 1.0f) * 3.0f;
        const int i = std::min(2, static_cast<int>(x));
        return Color(*c[i], *c[i + 1], x - i);
    }


    // ------------------------------------------------------------------ the echoes

    // the pattern of the echoes, in words, right of SERIES
    std::string patternText() const
    {
        std::string s;
        const auto add = [&](const char* w) { s += s.empty() ? w : std::string(", ") + w; };
        if (fSettings.swing > 0.505)
            add(fSettings.swing > 0.655 && fSettings.swing < 0.675 ? "triplet swing" : "swing");
        if (fSettings.bounce > 0.005)
            add("bouncing ball");
        else if (fSettings.bounce < -0.005)
            add("slowing down");
        if (fSettings.rise)
            add("rising");
        if (fSettings.pingPong && fSettings.steps > 2)
            add("stereo sweep");
        return s.empty() ? "straight echoes" : s;
    }

    // length shown on the map: the response kept
    double mapLength() const { return std::fmax(fPre + fLength.length, 0.05); }

    // the image of the map: each echo at (n + 1) tau(f), level a g^n (dB, down to -48), one row per
    // frequency; with diffusion, its clean part, and the diffuse part as a haze (energy per pixel);
    // made again when the settings or the theme change
    void updateMap()
    {
        if (fMap.isValid() && fMapTheme == fTheme)
            return;
        fMapTheme = fTheme;
        std::vector<float> level(static_cast<size_t>(kMapW) * kMapH, -1.0f);
        std::vector<double> diffuse(kMapW);
        const double L = mapLength();
        // echo n at pt.coef(n) tau: (n + first) tau, or swung, bouncing; level a g^n, or rising
        const spectrolite::Pattern pt = spectrolite::patternOf(fSettings, fProfiles);
        const int most = pt.rise ? std::min(pt.riseN, pt.limit) : std::min(pt.limit, 4000);
        for (int y = 0; y < kMapH; ++y)
        {
            const double u = 1.0 - (y + 0.5) / kMapH;
            const double tau = spectrolite::Profiles::at(fProfiles.tau, u);
            const double g = spectrolite::Profiles::at(fProfiles.g, u);
            const double a = spectrolite::Profiles::at(fProfiles.a, u);
            const double d = spectrolite::Profiles::at(fProfiles.d, u);
            if (a <= 0.0)
                continue;
            // the clean part of each echo (r^(n+1) of its energy, or with CLEARS (1 - beta d^n)^2),
            // the rest gathered per pixel
            const double r = 1.0 - d, beta = spectrolite::clearsBeta(d);
            const bool clears = fSettings.diffusionClears;
            double lv = pt.rise ? a * std::pow(g, most - 1) : a, rn1 = r, dn = 1.0;
            if (d > 0.0)
                std::fill(diffuse.begin(), diffuse.end(), 0.0);
            const auto fade = [&](const double t) {
                return fLength.fadeStart >= 0.0 && t > fLength.fadeStart ? -80.0 * (t - fLength.fadeStart) / fLength.fade : 0.0;
            };
            for (int n = 0; n < most; ++n)
            {
                const double t = pt.coef(n) * tau;   // after the pre-delay
                const int x = static_cast<int>((fPre + t) / L * kMapW);
                if (x >= kMapW)
                    break;
                const double db = 20.0 * std::log10(lv) + fade(t);   // the whole echo
                const double keep = clears ? (1.0 - beta * dn) * (1.0 - beta * dn) : rn1;
                if (d > 0.0)
                    diffuse[x] += lv * lv * (1.0 - keep);
                const double clean = d > 0.0 ? (keep > 0.0 ? db + 10.0 * std::log10(keep) : -1e9) : db;
                if (clean >= -48.0)
                {
                    float& px = level[static_cast<size_t>(y) * kMapW + x];
                    px = std::fmax(px, static_cast<float>((clean + 48.0) / 48.0));
                }
                if (!pt.rise && (db < -48.0 || g <= 0.0))
                    break;
                lv = pt.rise ? (g > 0.0 ? lv / g : (n + 2 == most ? a : 0.0)) : lv * g;
                rn1 *= r;
                dn *= d;
            }
            if (d <= 0.0)
                continue;
            // the diffuse part spread after the echoes as the response does (DelayIR.hpp), its
            // energy per pixel
            const double dt = L / kMapW;
            double r1 = 0.0, r2 = 0.0;
            for (int x = 0; x < kMapW; ++x)
            {
                const double t = (x + 0.5) * dt - fPre;
                const double sigma = spectrolite::diffuseSpread(fSettings, d, tau, t);
                const double c = sigma > 0.0 ? std::exp(-dt / sigma) : 0.0;
                r1 += diffuse[x];
                const double o1 = (1.0 - c) * r1;
                r1 -= o1;
                r2 += o1;
                const double o2 = (1.0 - c) * r2;
                r2 -= o2;
                if (o2 <= 0.0)
                    continue;
                const double db = 10.0 * std::log10(o2) + fade(t);
                if (db >= -48.0)
                {
                    float& px = level[static_cast<size_t>(y) * kMapW + x];
                    px = std::fmax(px, static_cast<float>((db + 48.0) / 48.0));
                }
            }
        }
        std::vector<unsigned char> rgba(static_cast<size_t>(kMapW) * kMapH * 4);
        for (size_t i = 0; i < level.size(); ++i)
        {
            const Color c = level[i] < 0.0f ? fT->plot : mapColour(0.15f + 0.85f * level[i]);
            rgba[4 * i + 0] = static_cast<unsigned char>(std::lround(c.red * 255.0f));
            rgba[4 * i + 1] = static_cast<unsigned char>(std::lround(c.green * 255.0f));
            rgba[4 * i + 2] = static_cast<unsigned char>(std::lround(c.blue * 255.0f));
            rgba[4 * i + 3] = 255;
        }
        if (fMap.isValid())
            fMap.update(rgba.data());
        else
            fMap = createImageFromRGBA(kMapW, kMapH, rgba.data(), 0);
    }

    void drawBottom()
    {
        label(kBottom.x + 12, kBottom.y + 18, 10, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, "ECHOES", 1);
        // scale of the map
        const float bx = kBottom.x + 14, by = kMap.y + 10, bh = 60;
        beginPath();
        rect(bx, by, 10, bh);
        fillPaint(linearGradient(0, by, 0, by + bh, mapColour(1.0f), mapColour(0.15f)));
        fill();
        for (int d = 0; d <= 48; d += 16)
        {
            char b[8];
            std::snprintf(b, sizeof(b), "%d", -d);
            label(bx + 16, by + bh * d / 48.0f, 8, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, b);
        }
        label(bx + 16, by + bh + 16, 8, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, "dB");
        drawMap();
        drawLengthInfo();
    }

    // 4 PATTERN: FIRST ECHO AT 0, BLUR; SWING, BOUNCE; SERIES, and the pattern in words
    void drawPatternSection()
    {
        sectionTitle(kSecPattern, "4", "PATTERN", "of the echoes");
        button(kEchoZero, echoZero(), "AT 0", 9);
        label(kEchoZero.x + kEchoZero.w * 0.5f, kEchoZero.y + kEchoZero.h + 16, 10, fT->text,
              ALIGN_CENTER | ALIGN_MIDDLE, "FIRST ECHO", 1.5f);
        static const char* const blur[] = { "GROWS", "CLEARS" };
        segmented(kBlur, blur, 2, fValues[kParamDiffusionClears] > 0.5f ? 1 : 0, 9);
        label(kBlur.x + kBlur.w * 0.5f, kBlur.y + kBlur.h + 16, 10, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, "BLUR", 1.5f);
        drawKnob(kKnobSwing);
        drawKnob(kKnobBounce);
        static const char* const series[] = { "FALL", "RISE" };
        segmented(kRise, series, 2, fValues[kParamRise] > 0.5f ? 1 : 0, 9);
        label(kRise.x + kRise.w * 0.5f, kRise.y + kRise.h + 16, 10, fT->text, ALIGN_CENTER | ALIGN_MIDDLE, "SERIES", 1.5f);
        label(kSecPattern.x + kSecPattern.w * 0.5f, kSecPattern.y + kSecPattern.h - 14, 9.5f, fT->dim,
              ALIGN_CENTER | ALIGN_MIDDLE, patternText().c_str(), 0.2f);
    }

    void drawMap()
    {
        const Rect& r = kMap;
        updateMap();
        beginPath();
        rect(r.x, r.y, r.w, r.h);
        fillPaint(imagePattern(r.x, r.y, r.w, r.h, 0.0f, fMap, 1.0f));
        fill();

        // axes: frequency (left), time (below)
        const auto fy = [&](const double hz) { return r.y + r.h * (1.0f - static_cast<float>(spectrolite::uOfFreq(hz))); };
        strokeWidth(1.0f);
        beginPath();
        for (const double hz : { 100.0, 1000.0, 10000.0 })
        {
            moveTo(r.x, fy(hz) + 0.5f);
            lineTo(r.x + r.w, fy(hz) + 0.5f);
        }
        strokeColor(fT->grid);
        stroke();
        const char* const fnames[3] = { "100", "1k", "10k" };
        const double fvals[3] = { 100.0, 1000.0, 10000.0 };
        for (int j = 0; j < 3; ++j)
            label(r.x - 5, fy(fvals[j]), 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, fnames[j]);
        label(r.x - 5, r.y + 4, 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, "Hz");
        const double L = mapLength();
        double step = 0.01;
        for (const double c : { 0.01, 0.02, 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0 })
            if (L / c <= 10.0)
            {
                step = c;
                break;
            }
        for (double t = 0.0; t <= L + 1e-9; t += step)
        {
            char b[16];
            std::snprintf(b, sizeof(b), "%g", std::round(t * 1000.0) / 1000.0);
            label(r.x + r.w * static_cast<float>(t / L), r.y + r.h + 8, 8, fT->faint,
                  t == 0.0 ? ALIGN_LEFT | ALIGN_MIDDLE : ALIGN_CENTER | ALIGN_MIDDLE, b);
        }
        label(r.x + r.w, r.y + r.h + 18, 8, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, "s");
        // where a response cut short fades out
        if (fLength.fadeStart >= 0.0)
        {
            const float x = r.x + r.w * static_cast<float>((fPre + fLength.fadeStart) / L);
            beginPath();
            for (float yy = r.y; yy < r.y + r.h; yy += 6.0f)
            {
                moveTo(x + 0.5f, yy);
                lineTo(x + 0.5f, yy + 3.0f);
            }
            strokeColor(fT->gold);
            stroke();
            label(x + 4, r.y + 8, 8, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, "fade");
        }
    }

    // one line over the echoes: RESPONSE, its length, the latency on the right
    void drawLengthInfo()
    {
        const Rect& r = kLengthInfo;
        const float y = r.y + r.h * 0.5f;
        char b[96], s0[24], s1[24];
        label(r.x, y, 10, fT->text, ALIGN_LEFT | ALIGN_MIDDLE, "RESPONSE", 1);
        if (fLength.silent)
            std::snprintf(b, sizeof(b), "silent (LEVEL at -inf everywhere)");
        else if (fLength.fadeStart < 0.0)
        {
            secondsText(fLength.length, s0, sizeof(s0));
            std::snprintf(b, sizeof(b), fSettings.rise ? "%s, up to the loudest echo" : "%s, every echo down to -90 dB", s0);
        }
        else
        {
            secondsText(fLength.natural, s0, sizeof(s0));
            secondsText(fLength.fadeStart, s1, sizeof(s1));
            std::snprintf(b, sizeof(b), "cut at 30 s (%s needed), fading from %s", s0, s1);
        }
        label(r.x + 84, y, 9.5f, fLength.fadeStart >= 0.0 ? fT->gold : fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, b, 0.2f);
        const int lat = SpectroliteConv::kHeadBlock + lookAheadSamples(sampleRate());
        std::snprintf(b, sizeof(b), "latency %.1f ms", 1e3 * lat / sampleRate());
        label(r.x + r.w, y, 9.5f, fT->faint, ALIGN_RIGHT | ALIGN_MIDDLE, b, 0.2f);
    }


    // open preset list, drawn over everything: factory presets, a line, saved presets, a line,
    // "Save current settings..."; the current preset is marked with a dot
    void drawPresetMenu()
    {
        const float x = kPreset.x, w = kPreset.w, top = menuTop(), h = menuVisibleH();
        beginPath();
        rect(x - 10, top - 6, w + 20, h + 22);
        roundedRect(x, top, w, h, 6);
        pathWinding(CW);
        fillPaint(boxGradient(x, top + 3, w, h, 8, 12, fT->panelShadow, transparent(fT->panelShadow)));
        fill();
        beginPath();
        roundedRect(x, top, w, h, 6);
        fillColor(fT->tipBg);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();

        save();
        scissor(x, top + 1, w, h - 2);
        for (int i = 0; i < static_cast<int>(fRows.size()); ++i)
        {
            const MenuRow& m = fRows[i];
            const Rect r = rowRect(i);
            if (r.y + r.h < top || r.y > top + h)
                continue;
            const float cy = r.y + r.h * 0.5f;
            const bool hover = i == fMenuHover;
            switch (m.kind)
            {
            case kRowHeader:
                if (m.index == 1)
                    menuLine(x, w, r.y + 5.0f);
                label(x + 12, r.y + r.h - 9.0f, 8.5f, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE,
                      m.index == 0 ? "FACTORY" : "USER", 1.5f);
                break;
            case kRowDivider:
                menuLine(x, w, cy);
                break;
            case kRowNone:
                label(x + 22, cy, 11, fT->faint, ALIGN_LEFT | ALIGN_MIDDLE, "none saved yet", 0.3f);
                break;
            case kRowSave:
                if (hover)
                    menuHighlight(r);
                label(x + 12, cy, 12, hover ? fT->onAccent : fT->dim, ALIGN_LEFT | ALIGN_MIDDLE, "+", 0.0f);
                label(x + 22, cy, 12, hover ? fT->onAccent : fT->dim, ALIGN_LEFT | ALIGN_MIDDLE,
                      "Save current settings...", 0.3f);
                break;
            default:   // factory or saved preset
            {
                const bool user = m.kind == kRowUser;
                const bool armed = user && i == fDeleteArmed;
                if (hover)
                    menuHighlight(r);
                const Color c = hover ? fT->onAccent : isCurrentRow(m) ? fT->gold : fT->text;
                if (isCurrentRow(m))
                {
                    beginPath();
                    circle(x + 12, cy, 2.5f);
                    fillColor(c);
                    fill();
                }
                save();
                intersectScissor(x, r.y, w - (armed ? 70.0f : user && hover ? 28.0f : 6.0f), r.h);
                label(x + 22, cy, 12, c, ALIGN_LEFT | ALIGN_MIDDLE,
                      user ? fUserNames[m.index].c_str() : kSpectrolitePresets[m.index].name, 0.5f);
                restore();
                if (user && (hover || armed))
                {
                    // cross: delete (first click arms, the second deletes)
                    const Rect cr = crossRect(r);
                    const float ccx = cr.x + cr.w * 0.5f;
                    const Color xc = armed ? fT->ledOn : fMenuOnCross ? fT->onAccent : Color(fT->onAccent, fT->sel0, 0.45f);
                    if (armed)
                    {
                        beginPath();
                        roundedRect(cr.x + 3, r.y + 3, cr.w - 6, r.h - 6, 3);
                        fillColor(fT->deep);
                        fill();
                        label(cr.x - 4, cy, 10, hover ? fT->onAccent : fT->hot, ALIGN_RIGHT | ALIGN_MIDDLE, "delete?", 0.5f);
                    }
                    beginPath();
                    moveTo(ccx - 3.5f, cy - 3.5f);
                    lineTo(ccx + 3.5f, cy + 3.5f);
                    moveTo(ccx + 3.5f, cy - 3.5f);
                    lineTo(ccx - 3.5f, cy + 3.5f);
                    lineCap(ROUND);
                    strokeWidth(1.6f);
                    strokeColor(xc);
                    stroke();
                }
                break;
            }
            }
        }
        restore();

        // scroll bar when the list is longer than the window
        if (fMenuContentH > h)
        {
            const float most = fMenuContentH - h;
            const float bh = h * h / fMenuContentH;
            beginPath();
            roundedRect(x + w - 4, top + 2 + (h - 4 - bh) * (fMenuScroll / most), 2.5f, bh, 1.2f);
            fillColor(fT->dim);
            fill();
        }
    }

    void menuLine(const float x, const float w, const float y)
    {
        beginPath();
        moveTo(x + 8, y + 0.5f);
        lineTo(x + w - 8, y + 0.5f);
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();
    }

    void menuHighlight(const Rect& r)
    {
        beginPath();
        roundedRect(r.x + 2, r.y + 1, r.w - 4, r.h - 2, 4);
        fillPaint(linearGradient(0, r.y, 0, r.y + r.h, fT->sel0, fT->sel1));
        fill();
    }

    // under the box while a name is typed: what Enter will do
    void drawNamingHint()
    {
        bool error = false;
        const char* const hint = namingHint(error);
        const float w = 260.0f, pad = 10.0f, x = kPreset.x, y = kPreset.y + kPreset.h + 6.0f;
        fontFaceId(fFont);
        fontSize(10);
        textLetterSpacing(0);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        float bounds[4];
        textBoxBounds(0, 0, w - 2 * pad, hint, nullptr, bounds);
        const float h = 26.0f + (bounds[3] - bounds[1]) + 6.0f;
        beginPath();
        roundedRect(x, y, w, h, 6);
        fillColor(fT->tipBg);
        fill();
        strokeWidth(1.0f);
        strokeColor(error ? fT->hot : fT->tipEdge);
        stroke();
        label(x + pad, y + 13, 11, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, "SAVE PRESET", 0.5f);
        fontSize(10);
        textLetterSpacing(0);
        fillColor(error ? fT->hot : fT->text);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        textBox(x + pad, y + 24, w - 2 * pad, hint, nullptr);
    }


    void drawTooltip(const int hover)
    {
        char title[128];
        const char* help;
        Rect anchor;
        if (hover >= kHoverListBase)
        {
            const ListDef& d = kLists[hover - kHoverListBase];
            char v[64];
            valueText(d.param, v, sizeof(v), true);
            std::snprintf(title, sizeof(title), "%s  %s", d.label, v);
            help = d.help;
            anchor = d.box;
        }
        else if (hover < kHoverZoneBase)
        {
            const KnobDef& d = kKnobs[hover];
            char v[80];
            valueText(knobParam(hover), v, sizeof(v), true);
            std::snprintf(title, sizeof(title), "%s  %s", d.label, v);
            help = d.help;
            const float r = d.r + 10;
            if (isFader(d.param))
                anchor = { d.cx - 20, d.cy - r, 40, 2 * r + 30 };
            else
                anchor = { d.cx - r, d.cy - r, 2 * r, 2 * r };
        }
        else
        {
            const Zone& z = kZones[hover - kHoverZoneBase];
            std::snprintf(title, sizeof(title), "%s", z.title);
            help = z.help;
            anchor = z.r;
        }

        const float w = 290.0f, pad = 10.0f;
        fontFaceId(fFont);
        fontSize(10);
        textLetterSpacing(0);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        float bounds[4];
        textBoxBounds(0, 0, w - 2 * pad, help, nullptr, bounds);
        const float h = 26.0f + (bounds[3] - bounds[1]) + 6.0f;

        float x = anchor.x + anchor.w * 0.5f - w * 0.5f;
        x = std::fmin(std::fmax(x, 6.0f), kW - w - 6.0f);
        float y = anchor.y + anchor.h + 6.0f;
        if (y + h > kH - 4.0f)
            y = anchor.y - h - 6.0f;

        beginPath();
        roundedRect(x, y, w, h, 6);
        fillColor(fT->tipBg);
        fill();
        strokeWidth(1.0f);
        strokeColor(fT->tipEdge);
        stroke();
        label(x + pad, y + 13, 11, fT->gold, ALIGN_LEFT | ALIGN_MIDDLE, title, 0.5f);
        fontSize(10);
        textLetterSpacing(0);
        fillColor(fT->text);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        textBox(x + pad, y + 24, w - 2 * pad, help, nullptr);
    }

    // ------------------------------------------------------------------ state

    float fValues[kParamCount];
    Rectangle<float> fBrandBounds;
    DelayCurves fCurves;                 // the curves (state "curves")
    DelayCurves fPresetCurves;           // those of the preset loaded (for the "*")
    int fCurveSel = spectrolite::kCurveDelay;
    // the settings heard and what follows from them (updateSettings)
    spectrolite::Settings fSettings;
    bool fHaveSettings = false;
    spectrolite::Profiles fProfiles;
    spectrolite::Length fLength;
    // map of the echoes: image, and the theme it was made for (-1: to make again)
    NanoImage fMap;
    int fMapTheme = -1;
    double fPre = 0.0;            // pre-delay heard, s (the map starts the echoes after it)
    // curve editor: handle dragged or under the mouse, last click (double-click), frequency under the mouse
    int fCurveDrag = kHitNone, fCurveDragIndex = -1;
    int fCurveHoverKind = kHitNone, fCurveHoverIndex = -1;
    int fCurveClickKind = kHitNone - 1, fCurveClickIndex = -1;
    uint fCurveClickTime = 0;
    float fCurveLastX = 0.0f, fCurveLastY = 0.0f;
    float fMouseU = -1.0f;
    int fTheme = SpectrolitePrefs::kThemeSchiller;
    const Theme* fT = &kThemes[SpectrolitePrefs::kThemeSchiller];
    FontId fFont = 0;
    int fDrag = -1, fHover = -1, fEdit = -1;
    bool fLoading = false;   // loadValues: no linking
    int fList = -1, fListHover = -1;   // open list (kLists) and the row under the mouse
    int fLastClickTarget = -1;
    uint fLastClickTime = 0;
    float fLastY = 0.0f;
    // current preset: factory (fPreset) or saved (fPresetUser), its values when loaded (for the "*")
    int fPreset = 0;
    bool fPresetUser = false;
    std::string fPresetName = kSpectrolitePresets[0].name;
    float fPresetValues[kPresetParamCount];
    // preset list
    bool fMenuOpen = false;
    std::vector<MenuRow> fRows;
    std::vector<std::string> fUserNames;   // saved presets, read when the list opens
    int fMenuHover = -1;                   // selectable row under the mouse (-1: none)
    bool fMenuOnCross = false;             // the mouse is on the cross of that row
    int fDeleteArmed = -1;                 // row whose cross was clicked once
    float fMenuScroll = 0.0f, fMenuContentH = 0.0f;
    // A / B sets: fSlot is live, the other is stored
    struct Slot {
        float values[kPresetParamCount];
        float presetValues[kPresetParamCount];
        DelayCurves curves, presetCurves;
        int preset = 0;
        bool user = false;
        std::string name;
        bool set = false;
    };
    Slot fSlots[2];
    int fSlot = 0;
    // name of a preset being saved
    bool fNaming = false, fNameError = false;
    std::string fNameText;
    char fEditText[16] = { 0 };
    bool fEditFresh = false;
    // meters: repainted at most 30 times per second
    bool fMetersChanged = false;
    std::chrono::steady_clock::time_point fLastPaint;
    std::mt19937 fRandom { std::random_device{}() };
#ifdef SPECTROLITE_UI_DEMO_PRESET
    bool fDemoPresetDone = false;
#endif
#ifdef SPECTROLITE_UI_DEMO_MENU
    bool fDemoMenuDone = false;
#endif
#ifdef SPECTROLITE_UI_DEMO_CURVE
    bool fDemoCurveDone = false;
#endif

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpectroliteUI)
};

UI* createUI()
{
    return new SpectroliteUI();
}

END_NAMESPACE_DISTRHO
