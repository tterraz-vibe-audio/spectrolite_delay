/*
 * Spectrolite Delay - end-to-end check of the CLAP plugin (test tool, not shipped): a minimal
 * host loads bin/linux/spectrolite_delay.clap, sets parameters, curves (state) and the tempo of
 * the host, plays an impulse on the left input and compares the output with the response
 * computed here from the same settings (DelayIR.hpp), delayed by the latency.
 *
 *   clap_check PLUGIN.clap
 *
 * The settings are given, then 2 s of silence played in real time (the response rebuilt by the
 * thread of the plugin and crossfaded), then the impulse.
 * Cases: defaults; curves loaded as a project does (before activation) and saved again; curves
 * and parameters changed while running (rebuilt by the thread of the plugin, crossfaded); Sync on
 * the tempo of the host; Sync on Tempo without host tempo; pre-delay, free and on the tempo;
 * ping-pong (half the impulse, the mono sum: even echoes left, odd ones right); diffusion and pan
 * (a response for each side: the impulse on both inputs); ducking (the delay times the gain of
 * SpectroliteDuck::Ducker run on the dry signal as heard: the impulse at the latency).  Prints one
 * line per case; exit 1 on a failure.
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "Convolver.hpp"
#include "SpectroliteParams.hpp"
#include "../dpf/distrho/src/clap/entry.h"
#include "../dpf/distrho/src/clap/events.h"
#include "../dpf/distrho/src/clap/host.h"
#include "../dpf/distrho/src/clap/plugin-factory.h"
#include "../dpf/distrho/src/clap/process.h"
#include "../dpf/distrho/src/clap/ext/latency.h"
#include "../dpf/distrho/src/clap/ext/params.h"
#include "../dpf/distrho/src/clap/ext/state.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <thread>
#include <vector>

static const double kRate = 48000.0;
static const int kBlock = 256;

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
    static int64_t write(const clap_ostream* s, const void* from, uint64_t n)
    {
        static_cast<Memory*>(s->ctx)->data.append(static_cast<const char*>(from), n);
        return static_cast<int64_t>(n);
    }
};

static bool pushEvent(const clap_output_events*, const clap_event_header*) { return true; }
static const void* hostExtension(const clap_host*, const char*) { return nullptr; }
static void hostNothing(const clap_host*) {}

struct Case
{
    const char* name;
    std::vector<std::pair<int, float>> params;   // set at the start, while running
    std::string projectCurves;                   // state loaded before activation ("" none)
    std::string runningCurves;                   // state set while running ("" none)
    double hostBpm = 0.0;                        // 0: no tempo from the host
    bool both = false;                           // the impulse on both inputs (otherwise the left one)
};

class Host
{
public:
    explicit Host(const char* const path) : fPath(path)
    {
        fLib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!fLib)
            return;
        fEntry = static_cast<const clap_plugin_entry*>(dlsym(fLib, "clap_entry"));
        if (!fEntry || !fEntry->init(path))
            fEntry = nullptr;
    }
    ~Host()
    {
        if (fEntry)
            fEntry->deinit();
        if (fLib)
            dlclose(fLib);
    }
    bool ok() const { return fEntry != nullptr; }

    // runs a case; returns the largest error against the expected response (< 0: host failure)
    double run(const Case& c, std::string& saved, int& latency)
    {
        const clap_plugin_factory* const factory =
            static_cast<const clap_plugin_factory*>(fEntry->get_factory(CLAP_PLUGIN_FACTORY_ID));
        const clap_plugin_descriptor* const desc = factory->get_plugin_descriptor(factory, 0);
        clap_host host {};
        host.clap_version = CLAP_VERSION;
        host.name = "spectrolite-check";
        host.vendor = host.url = "";
        host.version = "1";
        host.get_extension = hostExtension;
        host.request_restart = host.request_process = host.request_callback = hostNothing;
        const clap_plugin* const plugin = factory->create_plugin(factory, &host, desc->id);
        if (!plugin || !plugin->init(plugin))
            return -1.0;
        const clap_plugin_state* const st = static_cast<const clap_plugin_state*>(plugin->get_extension(plugin, CLAP_EXT_STATE));
        const clap_plugin_latency* const lat = static_cast<const clap_plugin_latency*>(plugin->get_extension(plugin, CLAP_EXT_LATENCY));
        if (!c.projectCurves.empty() && !loadCurves(plugin, st, c.projectCurves))
            return -1.0;
        if (!plugin->activate(plugin, kRate, 1, kBlock) || !plugin->start_processing(plugin))
            return -1.0;
        latency = lat ? static_cast<int>(lat->get(plugin)) : 0;

        // settings at the start, then 2 s of silence: the response rebuilt and crossfaded
        std::vector<float> l(kBlock), r(kBlock), ol(kBlock), orr(kBlock);
        long t = 0;
        EventList first;
        for (const auto& p : c.params)
        {
            clap_event_param_value e {};
            e.header = { sizeof(e), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
            e.param_id = static_cast<clap_id>(p.first);
            e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
            e.value = p.second;
            first.params.push_back(e);
        }
        process(plugin, c, first, l, r, ol, orr, t);
        if (!c.runningCurves.empty() && !loadCurves(plugin, st, c.runningCurves))
            return -1.0;
        // in real time, as a host plays: the thread of the plugin builds the response meanwhile (run
        // faster, a loaded processor could leave it unbuilt when the impulse comes)
        EventList none;
        const auto start = std::chrono::steady_clock::now();
        while (t < static_cast<long>(2.0 * kRate))
        {
            process(plugin, c, none, l, r, ol, orr, t);
            std::this_thread::sleep_until(start + std::chrono::microseconds(static_cast<long long>(t * 1e6 / kRate)));
        }

        // the impulse, and the expected response
        float pv[kParamCount];
        for (int i = 0; i < kParamCount; ++i)
            pv[i] = kSpectroliteRanges[i].def;
        for (const auto& p : c.params)
            pv[p.first] = p.second;
        spectrolite::DelayCurves curves;
        curves.fromString(!c.runningCurves.empty() ? c.runningCurves.c_str()
                          : !c.projectCurves.empty() ? c.projectCurves.c_str() : nullptr);
        const spectrolite::Response resp = spectrolite::build(SpectroliteLaw::settings(pv, curves, c.hostBpm, kRate));
        float dg, wg;
        SpectroliteLaw::mixGains(pv, dg, wg);   // linked: Mix; unlinked: the Dry and Delay levels
        const bool pingPong = pv[kParamPingPong] > 0.5f;
        const long pre = std::lround(SpectroliteLaw::preDelay(pv, c.hostBpm) * kRate);
        const long kept = static_cast<long>(std::min<size_t>(resp.h.size(), static_cast<size_t>(3.0 * kRate)));
        const long n = kept + pre + latency;   // (the look-ahead is part of the latency)
        std::vector<float> outL, outR;
        for (long k = 0; k < n; k += kBlock)
        {
            std::fill(l.begin(), l.end(), 0.0f);
            std::fill(r.begin(), r.end(), 0.0f);
            if (k == 0)
            {
                l[0] = 1.0f;
                if (c.both)
                    r[0] = 1.0f;
            }
            process(plugin, c, none, l, r, ol, orr, t);
            outL.insert(outL.end(), ol.begin(), ol.end());
            outR.insert(outR.end(), orr.begin(), orr.end());
        }
        SpectroliteDuck::Ducker duck;
        duck.set(pv[kParamDuck], pv[kParamDuckThreshold], pv[kParamDuckAttack], pv[kParamDuckRelease], kRate);
        double err = 0.0;
        for (long i = 0; i + latency < static_cast<long>(outL.size()) && i < kept + pre; ++i)
        {
            const double dk = duck.active() ? duck.gain(i == 0 ? 1.0f : 0.0f) : 1.0;
            const long j = i - pre + lookAheadSamples(kRate);   // in the response (it starts late)
            const bool in = j >= 0 && j < static_cast<long>(resp.h.size());
            // the right response (h2, or h when they are the same); ping-pong: the mono sum
            const double hr = in ? (resp.h2.empty() ? resp.h[j] : resp.h2[j]) : 0.0;
            const double m = c.both ? 1.0 : 0.5;
            const double wantL = (in ? dk * wg * (pingPong ? m * resp.h[j] : resp.h[j]) : 0.0) + (i == 0 ? dg : 0.0);
            const double wantR = dk * (pingPong ? wg * m * hr : c.both ? wg * hr : 0.0) + (i == 0 && c.both ? dg : 0.0);
            err = std::max(err, std::fabs(outL[i + latency] - wantL));
            err = std::max(err, std::fabs(outR[i + latency] - wantR));
        }
        saved = saveState(st, plugin);
        plugin->stop_processing(plugin);
        plugin->deactivate(plugin);
        plugin->destroy(plugin);
        return err;
    }

private:
    static bool loadCurves(const clap_plugin* plugin, const clap_plugin_state* st, const std::string& curves)
    {
        const char begin[] = "__dpf_state_begin__", end[] = "\0__dpf_state_end__\0\xfe";
        Memory m;
        m.data = std::string(begin, sizeof(begin)) + "curves" + '\0' + curves + std::string(end, sizeof(end) - 1);
        const clap_istream in { &m, Memory::read };
        return st && st->load(plugin, &in);
    }

    static std::string saveState(const clap_plugin_state* st, const clap_plugin* plugin)
    {
        Memory m;
        const clap_ostream out { &m, Memory::write };
        return st && st->save(plugin, &out) ? m.data : std::string();
    }

    static void process(const clap_plugin* plugin, const Case& c, EventList& ev, std::vector<float>& l,
                        std::vector<float>& r, std::vector<float>& ol, std::vector<float>& orr, long& t)
    {
        const clap_input_events in { &ev, EventList::size, EventList::get };
        const clap_output_events out { nullptr, pushEvent };
        float* ins[2] = { l.data(), r.data() };
        float* outs[2] = { ol.data(), orr.data() };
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
        clap_event_transport transport {};
        transport.header = { sizeof(transport), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0 };
        transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_TIME_SIGNATURE;
        transport.tempo = c.hostBpm;
        transport.tsig_num = transport.tsig_denom = 4;
        proc.transport = c.hostBpm > 0.0 ? &transport : nullptr;
        proc.in_events = &in;
        proc.out_events = &out;
        plugin->process(plugin, &proc);
        t += kBlock;
    }

    const char* fPath;
    void* fLib = nullptr;
    const clap_plugin_entry* fEntry = nullptr;
};

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: clap_check PLUGIN.clap\n");
        return 1;
    }
    Host host(argv[1]);
    if (!host.ok())
    {
        std::fprintf(stderr, "cannot load %s\n", argv[1]);
        return 1;
    }
    const std::string rain = "delay=0:0.6:0 1:0.1:0|feedback=0:0.5263:0 1:0.5263:0";
    const std::string bands = "delay=0:0.25:0 0.466:0.25:0 0.476:0.5:0 1:0.75:0|feedback=0:0.58:0 1:0.58:0";
    std::vector<Case> cases;
    cases.push_back({ "defaults, mix 100 %", { { kParamMix, 100.0f } }, "", "", 0.0 });
    cases.push_back({ "defaults, mix 40 %", {}, "", "", 0.0 });
    cases.push_back({ "curves of a project", { { kParamMix, 100.0f } }, rain, "", 0.0 });
    cases.push_back({ "curves and smooth changed while running",
                      { { kParamMix, 100.0f }, { kParamSmooth, 0.3f }, { kParamRange, 700.0f } }, "", rain, 0.0 });
    cases.push_back({ "sync, tempo of the host 140",
                      { { kParamMix, 100.0f }, { kParamSync, 1.0f }, { kParamBeats, 2.0f } }, bands, "", 140.0 });
    cases.push_back({ "sync, Tempo 100 without host",
                      { { kParamMix, 100.0f }, { kParamSync, 1.0f }, { kParamTempo, 100.0f }, { kParamGrid, 5.0f } },
                      bands, "", 0.0 });
    cases.push_back({ "pre-delay 123.4 ms", { { kParamMix, 70.0f }, { kParamPreDelay, 123.4f } }, rain, "", 0.0 });
    cases.push_back({ "pre-delay 0.8 beat: 3/4 (grid 1/16), host 140",
                      { { kParamMix, 100.0f }, { kParamSync, 1.0f }, { kParamPreBeats, 0.8f }, { kParamGrid, 3.0f } },
                      bands, "", 140.0 });
    cases.push_back({ "unlinked: dry -6 dB, delay +3 dB",
                      { { kParamLink, 0.0f }, { kParamDry, -6.0f }, { kParamWet, 3.0f } }, rain, "", 0.0 });
    cases.push_back({ "unlinked: dry off, delay 0 dB (Mix ignored)",
                      { { kParamLink, 0.0f }, { kParamDry, -60.0f }, { kParamWet, 0.0f }, { kParamMix, 20.0f } },
                      rain, "", 0.0 });
    cases.push_back({ "ping-pong", { { kParamMix, 100.0f }, { kParamPingPong, 1.0f } }, rain, "", 0.0 });
    cases.push_back({ "echo 0, ping-pong, pre-delay", { { kParamMix, 100.0f }, { kParamEchoZero, 1.0f },
                      { kParamPingPong, 1.0f }, { kParamPreDelay, 40.0f } }, rain, "", 0.0 });
    cases.push_back({ "diffusion clears, echo 0, ping-pong", { { kParamMix, 100.0f }, { kParamDiffusionClears, 1.0f },
                      { kParamEchoZero, 1.0f }, { kParamPingPong, 1.0f } },
                      "delay=0:0.6:0 1:0.1:0|feedback=0:0.5:0 1:0.5:0|diffusion=0:0.2:0 1:0.8:0", "", 0.0, true });
    cases.push_back({ "swing 66 %, bounce +30 %, ping-pong in 4 steps, pan curve",
                      { { kParamMix, 100.0f }, { kParamSwing, 66.0f }, { kParamBounce, 30.0f }, { kParamPingPong, 1.0f },
                        { kParamSteps, 1.0f }, { kParamPanCurve, 1.0f } },
                      "delay=0:0.5:0 1:0.3:0|feedback=0:0.6:0 1:0.6:0|pan=0:0.3:0 1:0.9:0", "", 0.0, true });
    cases.push_back({ "rise, swing 60 %, Sync at the host's tempo", { { kParamMix, 100.0f }, { kParamRise, 1.0f },
                      { kParamSwing, 60.0f }, { kParamSync, 1.0f } }, rain, "", 120.0 });
    cases.push_back({ "bounce -40 %, diffusion clears, echo 0", { { kParamMix, 100.0f }, { kParamBounce, -40.0f },
                      { kParamDiffusionClears, 1.0f }, { kParamEchoZero, 1.0f } },
                      "delay=0:0.3:0 1:0.1:0|feedback=0:0.5:0 1:0.5:0|diffusion=0:0.2:0 1:0.7:0", "", 0.0, true });
    cases.push_back({ "echo 0, Sync at the host's tempo, ducking", { { kParamMix, 100.0f }, { kParamEchoZero, 1.0f },
                      { kParamSync, 1.0f }, { kParamDuck, 20.0f } }, rain, "", 150.0 });
    cases.push_back({ "ping-pong, pre-delay, changed while running",
                      { { kParamMix, 50.0f }, { kParamPingPong, 1.0f }, { kParamPreDelay, 40.0f } }, "", rain, 0.0 });
    const std::string washed = rain + "|diffusion=0:0:0 1:1:0";
    const std::string wide = rain + "|pan=0:0.5:0 0.5:0.2:0 1:0.9:0";
    cases.push_back({ "diffusion (lows clean, highs washed)", { { kParamMix, 100.0f } }, washed, "", 0.0, true });
    cases.push_back({ "pan curve, mix 40 %", { { kParamPanCurve, 1.0f } }, wide, "", 0.0, true });
    cases.push_back({ "pan curve drawn but off", { { kParamMix, 100.0f } }, wide, "", 0.0, true });
    cases.push_back({ "diffusion and pan changed while running, ping-pong",
                      { { kParamMix, 100.0f }, { kParamPingPong, 1.0f }, { kParamPanCurve, 1.0f } }, "",
                      washed + "|pan=0:0.5:0 1:0:0", 0.0, true });
    // ducking: the impulse (0 dBFS) at the threshold does nothing; over it, 20 dB at most, attack 1 ms:
    // a cut of 0.4 dB, back in 3 s
    cases.push_back({ "ducking, input at the threshold", { { kParamMix, 100.0f }, { kParamDuck, 20.0f },
                      { kParamDuckThreshold, 0.0f } }, rain, "", 0.0 });
    cases.push_back({ "ducking 20 dB, attack 1 ms, release 3 s",
                      { { kParamMix, 60.0f }, { kParamDuck, 20.0f }, { kParamDuckAttack, 1.0f },
                        { kParamDuckRelease, 3000.0f } }, rain, "", 0.0 });
    int failures = 0;
    for (const Case& c : cases)
    {
        std::string saved;
        int latency = 0;
        const double err = host.run(c, saved, latency);
        const std::string& curves = !c.runningCurves.empty() ? c.runningCurves : c.projectCurves;
        spectrolite::DelayCurves want;
        want.fromString(curves.empty() ? nullptr : curves.c_str());
        const bool kept = saved.find(want.toString()) != std::string::npos;
        const bool ok = err >= 0.0 && err < 2e-4 && latency == SpectroliteConv::kHeadBlock + lookAheadSamples(kRate) && kept;
        failures += ok ? 0 : 1;
        std::printf("%-44s %s (largest error %.2g, latency %d, curves saved: %s)\n", c.name, ok ? "ok" : "FAILED", err,
                    latency, kept ? "yes" : "NO");
    }
    std::printf("clap_check: %d cases, %d failed\n", static_cast<int>(cases.size()), failures);
    return failures ? 1 : 0;
}
