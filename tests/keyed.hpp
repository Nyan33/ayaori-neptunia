// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "score.hpp"

// All eleven windows share a single, steady, slightly sharp A3. Each audible
// movement must therefore come from a control or note event, not the input.
namespace keyed {
using score::automation;
using score::Stereo;
using score::check;
inline constexpr uint32_t step = 16801;
inline constexpr uint32_t length = 11 * step;
inline constexpr uint32_t end = length + score::latency;
inline constexpr AyEvent events[]{
    automation(0, 8204, 0), automation(0, 8205, 0),
    automation(step, 8208, 1), automation(step, 8206, 1),    // C major
    automation(2 * step, 8208, 2),                         // C natural minor
    automation(3 * step, 8208, 3),                         // C harmonic minor
    automation(4 * step, 8207, 9),                         // A harmonic minor
    {5 * step, AY_ON, 3, 42, 0, 66, .8f, 0},             // held F#4, outside the scale
    automation(6 * step, 8207, 0), automation(6 * step, 8208, 2),
    {7 * step, AY_OFF, 3, 42, 0, 66, 0, 0},               // release into C natural minor
    automation(8 * step, 8206, 0),
    automation(9 * step, 8206, 1), automation(9 * step, 8208, 0),
    automation(9 * step, 8207, 11), automation(10 * step, 8207, 0)
};

inline Stereo input() {
    Stereo x(2 * end, 0);
    for (uint32_t i = 0; i < length; ++i) {
        const double phase = score::tau * 223.0 * i / score::rate;
        const double fade = std::min({1., i / 480., (length - 1 - i) / 480.});
        const float value = float(fade * (.27 * std::sin(phase) + .11 * std::sin(2 * phase)
                                         + .045 * std::sin(3 * phase)));
        x[2 * i] = value;
        x[2 * i + 1] = .68f * value;
    }
    return x;
}

// Separate built-in control path, with no AyEvent list or adapter.
// This catches a one-sample scheduling error even if the steady notes match.
inline Stereo direct() {
    neptunia::Engine fx;
    check(fx.prepare(score::rate), "prepare key reference");
    const auto x = input();
    Stereo out(2 * end);
    neptunia::Parameters p{};
    p.speedMs = 0;
    p.glideMs = 0;
    for (uint32_t j = 0; j < length / step; ++j) {
        switch (j) {
        case 1: p.chromatic = true; p.scale = 1; break;
        case 2: p.scale = 2; break;
        case 3: p.scale = 3; break;
        case 4: p.tonic = 9; break;
        case 5: fx.noteOn(42, 66, 3); break;
        case 6: p.tonic = 0; p.scale = 2; break;
        case 7: fx.noteOff(42, 3); break;
        case 8: p.chromatic = false; break;
        case 9: p.chromatic = true; p.scale = 0; p.tonic = 11; break;
        case 10: p.tonic = 0; break;
        }
        fx.setParameters(p);
        fx.process(x.data() + 2 * j * step, out.data() + 2 * j * step, step);
    }
    fx.process(nullptr, out.data() + 2 * length, score::latency);
    return out;
}

// Run the very same events at different callback boundaries. Optionally
// suppress only the final two root edits: Chromatic must not depend on them.
template<class Process>
Stereo render(Process process, uint32_t block, bool tonicEdits = true) {
    auto x = input();
    Stereo y(2 * end);
    const auto total = std::size(events) - (tonicEdits ? 0u : 2u);
    std::array<AyEvent, std::size(events)> batch{};
    uint32_t event = 0;
    for (uint32_t pos = 0; pos < end;) {
        const uint32_t frames = std::min(block, end - pos);
        uint32_t used = 0;
        while (event < total && events[event].frame < pos + frames) {
            batch[used] = events[event++];
            batch[used++].frame -= pos;
        }
        AyBlockV2 b{sizeof(b), frames, pos, x.data() + pos * 2, y.data() + pos * 2,
                    used ? batch.data() : nullptr, used, 0};
        check(process(b) == AY_OK, "keyed cue rejected");
        pos += frames;
    }
    check(event == total, "unused scale event");
    return y;
}

inline void verify(const Stereo& y) {
    check(y.size() == 2 * end && std::all_of(y.begin(), y.end(), [](float v){return std::isfinite(v);}),
          "nonfinite or missing key cue");
    constexpr int expected[]{223, 220, 233, 208, 220, 370, 370, 233, 223, 220, 220};
    constexpr const char* names[]{"Off", "C major", "C natural minor", "C harmonic minor",
        "A harmonic minor", "MIDI F#4", "MIDI held over key change", "Released into C natural minor",
        "Off", "Chromatic (B)", "Chromatic (C)"};
    static_assert(std::size(expected) == std::size(names) && std::size(expected) * step == length);
    for (uint32_t i = 0; i < std::size(expected); ++i) {
        const auto hz = score::estimate(y, i * step + 6200);
        std::cout << "Key cue " << names[i] << ": " << hz << " Hz; target " << expected[i] << " Hz\n";
        check(std::abs(hz - expected[i]) <= 1, "wrong PCM pitch after key, priority or release change");
    }
}
} // namespace keyed
