// SPDX-License-Identifier: AGPL-3.0-only
#include "score.hpp"
#include "keyed.hpp"
#include "legacy_patch.hpp"
#include <host.hpp>
#include <reference/wav.hpp>

void verifyVowels(const ayaori::sdk::Module&);

namespace {
score::Stereo verifyKeyRecall(const ayaori::sdk::Module& plugin) {
    using namespace ayaori::sdk;
    using score::check;
    Instance fx(plugin, score::rate);
    const auto defaults = fx.save();
    for (bool enabled : {false, true}) {
        check(fx.set(8207, 10) && fx.set(8208, 3), "prime key");
        check(fx.load(enabled ? legacy::on : legacy::off), "read 0.1.0 patch via SDK");
        check(fx.get(8206) == float(enabled) && fx.get(8207) == 0 && fx.get(8208) == 0,
              "wrong automatic key after migration");
        for (uint32_t i = 0; i < legacy::settings.size(); ++i)
            check(fx.get(8201 + i) == legacy::settings[i], "legacy control changed");
    }
    for (int tonic = 0; tonic < 12; ++tonic) {
        for (int scale = 0; scale < 4; ++scale) {
            check(fx.set(8207, float(tonic)) && fx.set(8208, float(scale)), "choose key");
            const auto saved = fx.save();
            check(fx.load(defaults) && fx.load(saved) && fx.get(8207) == tonic && fx.get(8208) == scale,
                  "key did not survive SDK recall");
        }
    }
    std::cout << "Both legacy states and all 48 key combinations restored in the loaded module.\n";
    check(fx.load(defaults), "reset automatic key");
    auto wet = keyed::render([&](const auto& b){return fx.process(b);}, 241);
    keyed::verify(wet);
    check(wet == keyed::direct(), "key automation is not sample-aligned with built-in DSP");
    std::cout << "Key cue == built-in DSP for " << keyed::length << " stereo frames.\n";
    Instance next(plugin, score::rate);
    check(wet == keyed::render([&](const auto& b){return next.process(b);}, 256, false),
          "changed output after varying callback length and chromatic tonic");
    return wet;
}
} // namespace

// Supply a locally built, explicitly trusted package and its expected hash.
// Never infer executable paths from a project or a discovered manifest.
int main(int argc, char** argv) try {
    using namespace ayaori::sdk;
    using namespace score;
    check(argc >= 3 && argc <= 5, "usage: neptunia_note_track <absolute Neptunia.ayplug> <trusted SHA-256> [new.wav [keys.wav]]");
    Module plugin({argv[1], argv[2]});
    check(plugin.metadata().id == "org.ayaori.neptunia" && plugin.api().role == AY_EFFECT_V2 &&
          plugin.api().flags == AY_MIDI_V2, "wrong module or flags");
    const auto keyCue = verifyKeyRecall(plugin);
    verifyVowels(plugin);
    const auto source = input();
    State saved;
    Stereo wet;
    {
        Instance fx(plugin, rate);
        saved = fx.save();
        constexpr uint32_t blocks[]{3, 127, 256, 113, 1};
        wet = through([&](const auto& b){return fx.process(b);}, source, blocks);
        verify(wet);
        check(fx.get(8203) == .5f && fx.get(8206) == 1, "timed automation did not reach insert");
    }
    {
        Instance fx(plugin, rate);
        check(fx.set(8201, -6) && fx.load(saved) && fx.get(8201) == 0, "fresh instance recall");
        constexpr uint32_t blocks[]{256};
        check(wet == through([&](const auto& b){return fx.process(b);}, source, blocks),
              "module changed with block size or instance recall");
    }
    check(wet == direct(source), "standalone module and built-in engine differ");
    if (argc == 5) {
        check(!fs::is_symlink(argv[4]) && !fs::exists(argv[4]) && !fs::is_symlink(argv[3]) &&
              !fs::exists(argv[3]) && fs::weakly_canonical(argv[3]) != fs::weakly_canonical(argv[4]),
              "choose two distinct new WAV files");
    }
    if (argc >= 4) {
        check(!fs::is_symlink(argv[3]), "choose a new regular WAV file");
        ay::wav(argv[3], std::span<const float>(wet).subspan(2 * latency, 2 * duration), rate);
    }
    if (argc == 5)
        ay::wav(argv[4], std::span<const float>(keyCue).subspan(2 * latency, 2 * keyed::length), rate);
    std::cout << "Loaded module == built-in engine. Restored state and " << duration
              << " aligned stereo frames at " << rate << " Hz.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
