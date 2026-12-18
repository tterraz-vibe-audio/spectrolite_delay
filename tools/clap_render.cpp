/*
 * Spectrolite Delay - plays a WAV file through the CLAP plugin set to a factory preset (listening
 * tool, not shipped): a minimal host loads the plugin, gives it the preset (its settings as
 * parameters, its curves as the state "curves"), lets the plugin build the response in real time,
 * then plays the file and the tail.  Unlike render, everything the plugin does is heard (low cut,
 * high cut, width, ducking, faders, output).
 *
 *   clap_render PLUGIN.clap PRESET in.wav out.wav [WAIT]
 *   clap_render -l                                       the factory presets
 * PRESET: number or name.  WAIT: seconds of silence played in real time before the file, while the
 * response is built (default 3).  Output: 32-bit float stereo WAV at the rate of the input,
 * latency removed, the tail kept until the output falls under -120 dBFS (30 s at most).
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "SpectroliteParams.hpp"
#include "WavFile.hpp"
#include "../dpf/distrho/src/clap/entry.h"
#include "../dpf/distrho/src/clap/events.h"
#include "../dpf/distrho/src/clap/host.h"
#include "../dpf/distrho/src/clap/plugin-factory.h"
#include "../dpf/distrho/src/clap/process.h"
#include "../dpf/distrho/src/clap/ext/latency.h"
#include "../dpf/distrho/src/clap/ext/state.h"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <dlfcn.h>
#include <string>
#include <thread>

static const int kBlock = 256;
static const int kPresetCount = static_cast<int>(sizeof(kSpectrolitePresets) / sizeof(kSpectrolitePresets[0]));

struct EventList
{
    std::vector<clap_event_param_value> params;
    static uint32_t size(const clap_input_events* l)
    {
        return static_cast<uint32_t>(static_cast<const EventList*>(l->ctx)->params.size());
    }
    static const clap_event_header* get(const clap_input_events* l, uint32_t i)
    {
        return &static_cast<const EventList*>(l->ctx)->params[i].header;
    }
};

struct Memory
{
    std::string data;
    size_t pos = 0;
    static int64_t read(const clap_istream* s, void* to, uint64_t n)
    {
        Memory& m = *static_cast<Memory*>(s->ctx);
        const size_t k = std::min<size_t>(n, m.data.size() - m.pos);
        std::memcpy(to, m.data.data() + m.pos, k);
        m.pos += k;
        return static_cast<int64_t>(k);
    }
};

static bool pushEvent(const clap_output_events*, const clap_event_header*) { return true; }
static const void* hostExtension(const clap_host*, const char*) { return nullptr; }
static void hostNothing(const clap_host*) {}

// one block: in (left, right) -> out (left, right)
static void process(const clap_plugin* plugin, EventList& ev, float* inL, float* inR, float* outL, float* outR,
                    int64_t& t)
{
    const clap_input_events in { &ev, EventList::size, EventList::get };
    const clap_output_events out { nullptr, pushEvent };
    float* ins[2] = { inL, inR };
    float* outs[2] = { outL, outR };
    clap_audio_buffer ib {}, ob {};
    ib.data32 = ins;
    ib.channel_count = 2;
    ob.data32 = outs;
    ob.channel_count = 2;
    clap_process proc {};
    proc.steady_time = t;
    proc.frames_count = kBlock;
    proc.audio_inputs = &ib;
    proc.audio_inputs_count = 1;
    proc.audio_outputs = &ob;
    proc.audio_outputs_count = 1;
    proc.in_events = &in;
    proc.out_events = &out;
    plugin->process(plugin, &proc);
    t += kBlock;
}

static int presetIndex(const char* const s)
{
    char* end = nullptr;
    const long i = std::strtol(s, &end, 10);
    if (end != s && *end == '\0')
        return i >= 0 && i < kPresetCount ? static_cast<int>(i) : -1;
    for (int k = 0; k < kPresetCount; ++k)
        if (std::strcmp(kSpectrolitePresets[k].name, s) == 0)
            return k;
    return -1;
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::strcmp(argv[1], "-l") == 0)
    {
        for (int k = 0; k < kPresetCount; ++k)
            std::printf("%2d  %s\n", k, kSpectrolitePresets[k].name);
        return 0;
    }
    if (argc < 5)
    {
        std::fprintf(stderr, "usage: clap_render PLUGIN.clap PRESET in.wav out.wav [WAIT] | clap_render -l\n");
        return 1;
    }
    const int preset = presetIndex(argv[2]);
    if (preset < 0)
    {
        std::fprintf(stderr, "unknown preset %s (clap_render -l)\n", argv[2]);
        return 1;
    }
    const double wait = argc > 5 ? std::atof(argv[5]) : 3.0;
    std::vector<float> inL, inR;
    double fs = 0.0;
    if (!readWav(argv[3], inL, inR, fs))
        return 1;

    void* const lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    const clap_plugin_entry* const entry = lib ? static_cast<const clap_plugin_entry*>(dlsym(lib, "clap_entry")) : nullptr;
    if (!entry || !entry->init(argv[1]))
    {
        std::fprintf(stderr, "cannot load %s\n", argv[1]);
        return 1;
    }
    const clap_plugin_factory* const factory =
        static_cast<const clap_plugin_factory*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin_descriptor* const desc = factory->get_plugin_descriptor(factory, 0);
    clap_host host {};
    host.clap_version = CLAP_VERSION;
    host.name = "spectrolite-render";
    host.vendor = host.url = "";
    host.version = "1";
    host.get_extension = hostExtension;
    host.request_restart = host.request_process = host.request_callback = hostNothing;
    const clap_plugin* const plugin = factory->create_plugin(factory, &host, desc->id);
    if (!plugin || !plugin->init(plugin))
    {
        std::fprintf(stderr, "cannot create the plugin\n");
        return 1;
    }
    const SpectrolitePreset& p = kSpectrolitePresets[preset];

    // the curves, as a project loads them (before activation); the default ones when the preset has none
    const clap_plugin_state* const st = static_cast<const clap_plugin_state*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
    const char begin[] = "__dpf_state_begin__", end[] = "\0__dpf_state_end__\0\xfe";
    Memory m;
    m.data = std::string(begin, sizeof(begin)) + "curves" + '\0' + p.curves + std::string(end, sizeof(end) - 1);
    const clap_istream stream { &m, Memory::read };
    if (!st || !st->load(plugin, &stream))
    {
        std::fprintf(stderr, "cannot load the curves\n");
        return 1;
    }
    const clap_plugin_latency* const lat = static_cast<const clap_plugin_latency*>(plugin->get_extension(plugin, CLAP_EXT_LATENCY));
    if (!plugin->activate(plugin, fs, 1, kBlock) || !plugin->start_processing(plugin))
    {
        std::fprintf(stderr, "cannot activate the plugin\n");
        return 1;
    }
    const long latency = lat ? static_cast<long>(lat->get(plugin)) : 0;

    // the settings of the preset in the first block, then WAIT s of silence in real time
    EventList first, none;
    for (int i = 0; i < kPresetParamCount; ++i)
    {
        clap_event_param_value e {};
        e.header = { sizeof(e), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
        e.param_id = static_cast<clap_id>(i);
        e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
        e.value = p.values[i];
        first.params.push_back(e);
    }
    std::vector<float> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
    int64_t t = 0;
    process(plugin, first, l.data(), r.data(), ol.data(), orr.data(), t);
    const auto start = std::chrono::steady_clock::now();
    while (t < static_cast<int64_t>(wait * fs))
    {
        process(plugin, none, l.data(), r.data(), ol.data(), orr.data(), t);
        std::this_thread::sleep_until(start + std::chrono::microseconds(static_cast<long long>(t * 1e6 / fs)));
    }

    // the file, then the tail (30 s at most), latency removed
    const long n = static_cast<long>(inL.size());
    const long total = n + latency + static_cast<long>((kMaxLength + kMaxPreDelay) * fs);
    std::vector<float> outL, outR;
    for (long k = 0; k < total; k += kBlock)
    {
        for (long i = 0; i < kBlock; ++i)
        {
            l[i] = k + i < n ? inL[k + i] : 0.0f;
            r[i] = k + i < n ? inR[k + i] : 0.0f;
        }
        process(plugin, none, l.data(), r.data(), ol.data(), orr.data(), t);
        outL.insert(outL.end(), ol.begin(), ol.end());
        outR.insert(outR.end(), orr.begin(), orr.end());
    }
    plugin->stop_processing(plugin);
    plugin->deactivate(plugin);
    plugin->destroy(plugin);
    entry->deinit();
    dlclose(lib);

    // the tail kept down to -120 dBFS, plus 0.1 s
    long last = n;
    float peak = 0.0f;
    for (long i = latency; i < static_cast<long>(outL.size()); ++i)
    {
        const float a = std::max(std::fabs(outL[i]), std::fabs(outR[i]));
        peak = std::max(peak, a);
        if (a > 1e-6f)
            last = i - latency;
    }
    const long kept = std::min<long>(static_cast<long>(outL.size()) - latency, last + static_cast<long>(0.1 * fs));
    std::vector<float> x(2 * static_cast<size_t>(kept));
    for (long i = 0; i < kept; ++i)
    {
        x[2 * i] = outL[i + latency];
        x[2 * i + 1] = outR[i + latency];
    }
    if (!writeWav(argv[4], x, static_cast<unsigned>(fs), 2))
    {
        std::fprintf(stderr, "cannot write %s\n", argv[4]);
        return 1;
    }
    std::printf("%s: preset %s, %.2f s, peak %.1f dBFS\n", argv[4], p.name, kept / fs, 20.0 * std::log10(std::max(peak, 1e-9f)));
    return 0;
}
