/*
 * Spectrolite Delay - WAV files of the test tools (render, clap_render): read (PCM 16, 24, 32 bits or
 * float 32, 64 bits, one or two channels) and write (32-bit float).
 *
 * Copyright (C) 2026 Spectrolite authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

static uint32_t u32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
static unsigned u16(const uint8_t* p) { return p[0] | (p[1] << 8); }

// left and right channels (a mono file: both the same); false with a message if unreadable
static bool readWav(const char* const path, std::vector<float>& l, std::vector<float>& r, double& fs)
{
    FILE* const f = std::fopen(path, "rb");
    if (!f)
    {
        std::fprintf(stderr, "cannot open %s\n", path);
        return false;
    }
    std::vector<uint8_t> d;
    uint8_t buf[65536];
    size_t got;
    while ((got = std::fread(buf, 1, sizeof buf, f)) > 0)
        d.insert(d.end(), buf, buf + got);
    std::fclose(f);
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0)
    {
        std::fprintf(stderr, "%s: not a WAV file\n", path);
        return false;
    }
    unsigned format = 0, channels = 0, bits = 0, align = 0;
    const uint8_t* data = nullptr;
    size_t bytes = 0;
    for (size_t at = 12; at + 8 <= d.size();)
    {
        const uint8_t* const body = d.data() + at + 8;
        const size_t length = std::min<size_t>(u32(d.data() + at + 4), d.size() - at - 8);
        if (std::memcmp(d.data() + at, "fmt ", 4) == 0 && length >= 16)
        {
            format = u16(body);
            channels = u16(body + 2);
            fs = u32(body + 4);
            align = u16(body + 12);
            bits = u16(body + 14);
            if (format == 0xFFFE && length >= 26)
                format = u16(body + 24);
        }
        else if (std::memcmp(d.data() + at, "data", 4) == 0)
        {
            data = body;
            bytes = length;
            break;
        }
        at += 8 + length + (length & 1);
    }
    const bool pcm = format == 1 && (bits == 16 || bits == 24 || bits == 32);
    const bool real = format == 3 && (bits == 32 || bits == 64);
    if (data == nullptr || channels < 1 || channels > 2 || (!pcm && !real) || align != channels * bits / 8)
    {
        std::fprintf(stderr, "%s: unsupported WAV format\n", path);
        return false;
    }
    const size_t frames = bytes / align, w = bits / 8;
    l.resize(frames);
    r.resize(frames);
    for (size_t i = 0; i < frames; ++i)
        for (unsigned c = 0; c < 2; ++c)
        {
            const uint8_t* const p = data + i * align + (c < channels ? c : 0) * w;
            double v;
            if (real && bits == 32)
            {
                float x;
                std::memcpy(&x, p, 4);
                v = x;
            }
            else if (real)
                std::memcpy(&v, p, 8);
            else if (bits == 16)
                v = static_cast<int16_t>(u16(p)) / 32768.0;
            else if (bits == 24)
                v = static_cast<int32_t>((p[0] << 8) | (p[1] << 16) | (static_cast<uint32_t>(p[2]) << 24)) / 2147483648.0;
            else
                v = static_cast<int32_t>(u32(p)) / 2147483648.0;
            (c ? r : l)[i] = static_cast<float>(v);
        }
    return true;
}

static bool writeWav(const char* const path, const std::vector<float>& x, const unsigned rate, const unsigned channels)
{
    FILE* const f = std::fopen(path, "wb");
    if (!f)
        return false;
    const uint32_t data = static_cast<uint32_t>(x.size() * 4);
    auto w32 = [f](uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8),
                                 (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; std::fwrite(b, 1, 4, f); };
    auto w16 = [f](unsigned v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) };
                                 std::fwrite(b, 1, 2, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + data); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); w32(16); w16(3); w16(channels); w32(rate);
    w32(rate * 4 * channels); w16(4 * channels); w16(32);
    std::fwrite("data", 1, 4, f); w32(data);
    for (const float v : x)
    {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        w32(b);
    }
    return std::fclose(f) == 0;
}
