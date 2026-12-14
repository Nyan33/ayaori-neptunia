// SPDX-License-Identifier: AGPL-3.0-only
#include "dsp_phrase_fixture.hpp"
#include <host.hpp>

// Compare the two listening examples with a real, dynamically loaded insert.
// The direct renderer uses 103-frame blocks; the host deliberately uses 251.
void verifyVowels(const ayaori::sdk::Module& module) {
    using namespace ayaori::sdk;
    using namespace phrase;
    Take take;
    Audio input = take.src;
    const auto delay = Engine::latencyFor(rate);
    input.resize(input.size() + 2 * delay);
    const auto frames = uint32_t(input.size() / 2);
    for (float formant : {0.f, 5.f}) {
        const auto expected = take.run(formant);
        Instance fx(module, rate);
        check(fx.set(8202, formant) && fx.set(8204, 16) && fx.set(8205, 24), "vowel parameters");
        Audio output(input.size());
        for (uint32_t pos = 0; pos < frames;) {
            const uint32_t n = std::min(frames - pos, 251u);
            AyEvent events[2 * count]{};
            uint32_t used = 0;
            for (int j = 0; j < count; ++j) {
                const auto on = uint32_t(take.begin[j]);
                const auto off = uint32_t((j + 1 < count ? take.begin[j + 1] : int(take.src.size() / 2)) - gap);
                if (on >= pos && on < pos + n)
                    events[used++] = {on - pos, AY_ON, 0, uint32_t(j + 1), 0, float(melody[j]), .8f, 0};
                if (off >= pos && off < pos + n)
                    events[used++] = {off - pos, AY_OFF, 0, uint32_t(j + 1), 0, float(melody[j]), 0.f, 0};
            }
            AyBlockV2 b{sizeof(b), n, pos, input.data() + 2 * pos, output.data() + 2 * pos,
                        used ? events : nullptr, used, 0};
            check(fx.process(b) == AY_OK, "vowel module processing");
            pos += n;
        }
        check(std::all_of(output.begin(), output.end(), [](float x){ return std::isfinite(x); }),
              "non-finite sample in module output");
        check(std::equal(expected.begin(), expected.end(), output.begin() + 2 * delay, output.end()),
              "module and direct vowel render differ");
        std::printf("Neptunia.ayplug Formant +%.0f: %zu stereo frames match direct DSP.\n",
                    formant, expected.size() / 2);
    }
}
