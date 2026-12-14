// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "dsp/neptunia.hpp"
#include <ayplug_v2.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>

// The same score exercises the statically linked DSP, ABI adapter and real
// dynamic module. It needs no recording, instrument, project or audio device.
namespace score {
constexpr uint32_t rate = 48000;
constexpr uint32_t duration = 96000;
constexpr uint32_t latency = neptunia::Engine::latencyFor(rate);
constexpr uint32_t end = duration + latency;
constexpr double tau = 6.2831853071795864769;
using Stereo = std::vector<float>;

inline void check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

constexpr AyEvent automation(uint32_t frame, uint32_t id, float value) {
    return {frame, AY_PARAMETER, AY_GLOBAL, id, 0, value, 0, 0};
}
constexpr AyEvent notes[] = {
    automation(0, 8204, 0), automation(0, 8205, 0),
    {12013, AY_ON, 0, 23, 0, 64, .8f, 0},
    {26431, AY_ON, 2, 24, 0, 60, .7f, 0},
    {27997, AY_OFF, 1, 24, 0, 60, 0, 0}, // wrong MIDI channel, must not release
    {40001, AY_OFF, 2, 24, 0, 60, 0, 0},
    {52007, AY_PANIC, AY_GLOBAL, 0, 0, 0, 0, 0},
    automation(65003, 8201, 5), automation(65003, 8202, 3),
    automation(79403, 8201, 0), automation(79403, 8202, 0),
    automation(81119, 8206, 1), automation(81627, 8203, .5f)
};

inline Stereo input() {
    Stereo samples(2 * end, 0.f);
    for (uint32_t i = 0; i < duration; ++i) {
        const double phase = i * (tau * 220 / rate);
        const double fade = std::min({1., i / 480., (duration - 1 - i) / 480.});
        const float value = static_cast<float>(fade * (.24 * std::sin(phase) +
            .09 * std::sin(2 * phase) + .045 * std::sin(3 * phase) + .03 * std::sin(7 * phase)));
        samples[i * 2] = value;
        samples[i * 2 + 1] = .83f * value;
    }
    return samples;
}

template<class Process>
Stereo through(Process process, const Stereo& source, std::span<const uint32_t> blocks) {
    Stereo out(2 * end);
    std::array<AyEvent, AY_MAX_EVENTS> batch{};
    uint32_t first = 0, event = 0, block = 0;
    while (first < end) {
        const auto n = std::min(end - first, blocks[block++ % blocks.size()]);
        check(n && n <= AY_MAX_BLOCK, "bad fixture partition");
        uint32_t count = 0;
        while (event < std::size(notes) && notes[event].frame < first + n) {
            batch[count] = notes[event++];
            batch[count++].frame -= first;
        }
        AyBlockV2 b{sizeof(b), n, first, source.data() + first * 2, out.data() + first * 2,
                    batch.data(), count, 0};
        check(process(b) == AY_OK, "insert rejected a valid stereo block");
        first += n;
    }
    return out;
}

// Direct calls to public Engine methods provide a reference independent of
// the AyPlug adapter. Split on events, not on host callback boundaries.
inline Stereo direct(const Stereo& source) {
    neptunia::Engine fx;
    check(fx.prepare(rate) && fx.latencyFrames() == latency, "prepare or latency");
    Stereo out(2 * end);
    uint32_t first = 0;
    auto runUntil = [&](uint32_t next) {
        while (first < next) {
            const uint32_t n = std::min(211u, next - first);
            fx.process(source.data() + first * 2, out.data() + first * 2, n);
            first += n;
        }
    };
    neptunia::Parameters p{};
    for (const auto& event : notes) {
        runUntil(event.frame);
        if (event.kind == AY_ON) fx.noteOn(event.id, event.value, event.lane);
        else if (event.kind == AY_OFF) fx.noteOff(event.id, event.lane);
        else if (event.kind == AY_PANIC) fx.panic();
        else {
            switch (event.id) {
            case 8201: p.transposeSemitones = event.value; break;
            case 8202: p.formantSemitones = event.value; break;
            case 8203: p.correction = event.value; break;
            case 8204: p.speedMs = event.value; break;
            case 8205: p.glideMs = event.value; break;
            case 8206: p.chromatic = event.value != 0; break;
            default: throw std::runtime_error("unknown fixture parameter");
            }
            fx.setParameters(p);
        }
    }
    runUntil(end);
    return out;
}

// Estimate the strongest fundamental close to this score's range, not a
// general-purpose pitch tracker. Input has no harmonics below 440 Hz.
inline int estimate(const Stereo& result, uint32_t start) {
    constexpr uint32_t length = 6400;
    double best = 0;
    int peak = 0;
    for (int hz = 160; hz <= 390; ++hz) {
        const double coefficient = 2 * std::cos(tau * hz / rate);
        double a = 0, b = 0;
        for (uint32_t i = 0; i < length; ++i) {
            const double c = result[2 * (start + latency + i)] + coefficient * a - b;
            b = a;
            a = c;
        }
        const double power = a * a + b * b - coefficient * a * b;
        if (power > best) { best = power; peak = hz; }
    }
    check(best > 100, "silent fundamental");
    return peak;
}
inline void verify(const Stereo& out) {
    check(std::all_of(out.begin(), out.end(), [](float v){return std::isfinite(v);}), "nonfinite PCM");
    check(std::all_of(out.begin(), out.begin() + 2 * latency, [](float v){return v == 0;}), "unexpected preroll");
    constexpr std::array<uint32_t, 6> starts{3000, 17300, 31100, 44300, 56600, 69600};
    constexpr std::array<int, 6> expected{220, 330, 262, 330, 220, 294};
    for (size_t i = 0; i < starts.size(); ++i) {
        const int pitch = estimate(out, starts[i]);
        std::cout << "Input frame " << starts[i] << ": " << pitch << " Hz; target " << expected[i] << " Hz\n";
        check(std::abs(pitch - expected[i]) <= 5, "MIDI note, release, panic or transpose not audible");
    }
}
} // namespace score
