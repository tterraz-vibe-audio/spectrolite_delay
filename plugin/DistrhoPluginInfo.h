/*
 * Spectrolite Delay - DPF plugin description.
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Spectrolite"
#define DISTRHO_PLUGIN_NAME    "Spectrolite Delay"
#define DISTRHO_PLUGIN_URI     "urn:spectrolite-delay"
#define DISTRHO_PLUGIN_CLAP_ID "spectrolite-delay"

#define DISTRHO_PLUGIN_BRAND_ID  Spcl
#define DISTRHO_PLUGIN_UNIQUE_ID SpDl

#define DISTRHO_PLUGIN_HAS_UI        1
#define DISTRHO_UI_USE_NANOVG        1
#define DISTRHO_UI_USER_RESIZABLE    1
#define DISTRHO_UI_DEFAULT_WIDTH     1400
#define DISTRHO_UI_DEFAULT_HEIGHT    760
#define DISTRHO_PLUGIN_IS_RT_SAFE    1
#define DISTRHO_PLUGIN_NUM_INPUTS    2
#define DISTRHO_PLUGIN_NUM_OUTPUTS   2
#define DISTRHO_PLUGIN_WANT_LATENCY  1   // 256 samples (convolution in blocks)
#define DISTRHO_PLUGIN_WANT_PROGRAMS 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS  1   // tempo of the host, for Sync
#define DISTRHO_PLUGIN_WANT_STATE    1   // the curves and the A/B comparison, saved with the project
#define DISTRHO_PLUGIN_WANT_FULL_STATE 1 // the plugin keeps the state strings (getState)

#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Delay"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "delay", "stereo"
#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:DelayPlugin"

#endif
