// SPDX-License-Identifier: AGPL-3.0-only
#include "score.hpp"
#include "keyed.hpp"
#include "legacy_patch.hpp"
#include <aystate_v2.h>
#include <limits>
#include <memory>
#include <string_view>

namespace {
using score::check;
using Bytes = std::vector<uint8_t>;
using Instance = std::unique_ptr<void, void(*)(void*)>;
const AyPluginV2* api;

Instance instance(uint32_t rate = score::rate) {
    Instance result(api->create(rate), api->destroy);
    check(bool(result), "instance creation");
    return result;
}

Bytes save(const Instance& fx) {
    const auto size = api->save(fx.get(), nullptr, 0);
    check(size == 76, "patch size");
    Bytes data(size);
    check(!api->save(fx.get(), data.data(), size - 1), "short write");
    check(api->save(fx.get(), data.data(), size) == size, "save");
    return data;
}

void state() {
    auto fx = instance();
    const float values[]{-3.5f, 4.f, .75f, 96.f, 18.f, 1, 11, 3};
    for (uint32_t i = 0; i < api->parameter_count; ++i) {
        const auto& p = api->parameters[i];
        float value = 0;
        check(p.id == 8201 + i && p.lanes == 0 && (p.flags & AY_AUTOMATE), "parameter mapping");
        check(api->get(fx.get(), p.id, &value) == AY_OK && value == p.initial, "parameter default");
        check(bool(p.flags & AY_DISCRETE) == (p.id >= 8206), "wrong discrete flag");
        if (p.id >= 8206) {
            check(p.labels && api->set(fx.get(), p.id, .5f) == AY_INVALID, "fractional enum accepted");
            check(p.initial == 0 && p.minimum == 0, "enum defaults");
        }
        check(api->set(fx.get(), p.id, values[i]) == AY_OK, "set valid value");
        check(api->set(fx.get(), p.id, p.minimum - 1) == AY_INVALID, "minimum");
        check(api->set(fx.get(), p.id, p.maximum + 1) == AY_INVALID, "maximum");
        check(api->set(fx.get(), p.id, std::numeric_limits<float>::quiet_NaN()) == AY_INVALID, "nonfinite");
        check(api->get(fx.get(), p.id, &value) == AY_OK && value == values[i], "bad set mutated patch");
    }
    check(api->set(fx.get(), 8206, .5f) == AY_INVALID && api->set(fx.get(), 8210, 0) == AY_INVALID,
          "discrete/unknown parameter accepted");
    check(std::string_view(api->parameters[5].name) == "Auto correction" &&
          std::string_view(api->parameters[5].labels) == "Off|On" &&
          std::string_view(api->parameters[6].name) == "Tonic" &&
          std::string_view(api->parameters[6].labels) == "C|C#|D|D#|E|F|F#|G|G#|A|A#|B" &&
          std::string_view(api->parameters[7].name) == "Scale" &&
          std::string_view(api->parameters[7].labels) == "Chromatic|Major|Natural Minor|Harmonic Minor",
          "enum labels");
    const auto baseline = save(fx);
    check(ay_get32_v2(baseline.data()) == 0x3254504eu, "wire tag");
    api->reset(fx.get());
    check(save(fx) == baseline, "transport reset changed settings");
    auto restored = instance();
    // Record order must not affect ID-based recall.
    auto data = baseline;
    std::swap_ranges(data.begin() + 12, data.begin() + 20, data.begin() + 20);
    check(api->load(restored.get(), data.data(), 76) == AY_OK && save(restored) == baseline, "recall by ID");
    auto reject = [&](Bytes bad) {
        check(api->load(restored.get(), bad.data(), static_cast<uint32_t>(bad.size())) == AY_INVALID,
              "damaged patch accepted");
        check(save(restored) == baseline, "damaged patch changed live state");
    };
    data = baseline; data.pop_back(); reject(data);
    data = baseline; data.push_back(1); reject(data);
    for (auto index : {0, 4, 8, 12}) {data = baseline; data[index] ^= 0x40; reject(data);}
    data = baseline; ay_put32_v2(data.data() + 20, 8201); reject(data);
    data = baseline; ay_put32_v2(data.data() + 16, 0x7fc00000); reject(data);
    for (auto off : {56, 64, 72}) {
        data = baseline; ay_put32_v2(data.data() + off, 0x3f000000); reject(data);
        data = baseline; ay_put32_v2(data.data() + off, 0x7f800000); reject(data);
    }
    data = baseline; data.resize(60); ay_put32_v2(data.data() + 8, 6); reject(data);
    data = baseline; ay_put32_v2(data.data(), 0x3154504eu); reject(data);
    check(api->load(restored.get(), nullptr, 60) == AY_INVALID && save(restored) == baseline, "null legacy");
}

void migration() {
    auto fx = instance();
    for (bool enabled : {false, true}) {
        const auto& raw = enabled ? legacy::on : legacy::off;
        auto initial = Bytes(raw.begin(), raw.end());
        auto load = [&](const Bytes& data) {
            return api->load(fx.get(), data.data(), uint32_t(data.size()));
        };
        auto get = [&](uint32_t id) {
            float value = 0;
            check(api->get(fx.get(), id, &value) == AY_OK, "get migrated parameter");
            return value;
        };
        for (bool reordered : {false, true}) {
            if (reordered)
                std::swap_ranges(initial.begin() + 12, initial.begin() + 20, initial.begin() + 52);
            check(api->set(fx.get(), 8207, 9) == AY_OK && api->set(fx.get(), 8208, 3) == AY_OK,
                  "prime non-default key");
            check(load(initial) == AY_OK, "failed to read 0.1.0");
            for (uint32_t i = 0; i < legacy::settings.size(); ++i)
                check(get(8201 + i) == legacy::settings[i], "legacy control changed");
            check(get(8206) == float(enabled) && get(8207) == 0 && get(8208) == 0,
                  "legacy key must be chromatic, not the previous selection");
            const auto migrated = save(fx);
            check(ay_get32_v2(migrated.data()) == 0x3254504eu && ay_get32_v2(migrated.data()+8) == 8,
                  "legacy not upgraded");
            check(load(migrated) == AY_OK && save(fx) == migrated, "migrated round trip");
        }
        check(api->set(fx.get(), 8207, 10) == AY_OK && api->set(fx.get(), 8208, 2) == AY_OK, "restore key");
        const auto baseline = save(fx);
        auto reject = [&](Bytes bad) {
            check(load(bad) == AY_INVALID && save(fx) == baseline, "invalid legacy patch changed live state");
        };
        initial.assign(raw.begin(), raw.end());
        for (size_t n = 0; n < initial.size(); ++n) reject(Bytes(initial.begin(), initial.begin() + n));
        auto data = initial; data.push_back(0); reject(data);
        for (auto i : {0, 4, 8, 12}) { data = initial; data[i] ^= 0x40; reject(data); }
        data = initial; ay_put32_v2(data.data() + 20, 8201); reject(data);
        data = initial; ay_put32_v2(data.data() + 52, 8207); reject(data);
        data = initial; ay_put32_v2(data.data() + 56, 0x3f000000); reject(data);
        data = initial; ay_put32_v2(data.data() + 16, 0x7fc00000); reject(data);
    }
    std::cout << "Both 0.1.0 patches migrated to C / Chromatic; malformed patches left the selected key intact.\n";
}

// A rejected edit must preserve not only the eight visible values but
// the sustained voice, queued audio and current detector/synthesis phase.
void noInterruptedVoice() {
    auto exact = instance(), challenged = instance();
    const auto input = keyed::input();
    auto invalid = legacy::on;
    ay_put32_v2(invalid.data() + 52, 8208);
    std::array<float, 2 * 127> a{}, b{};
    const AyEvent note{0, AY_ON, 1, 200, 0, 62, .7f, 0};
    for (uint32_t block = 0; block < 160; ++block) {
        if (block == 87)
            check(api->load(challenged.get(), invalid.data(), uint32_t(invalid.size())) == AY_INVALID,
                  "damaged legacy state accepted mid-note");
        AyBlockV2 data{sizeof(data), 127, 127 * block, input.data() + 2 * 127 * block, a.data(),
                       block ? nullptr : &note, block ? 0u : 1u, 0};
        check(api->process(exact.get(), &data) == AY_OK, "uninterrupted note");
        data.output = b.data();
        check(api->process(challenged.get(), &data) == AY_OK && a == b, "invalid state disturbed active audio");
    }
    check(std::any_of(a.begin(), a.end(), [](float v){return std::abs(v) > .01f;}), "silent reference");
}

void blocks() {
    for (uint32_t rate : {8000u, 44100u, 48000u, 96000u, 192000u}) {
        auto fx = instance(rate);
        const auto patch = save(fx);
        float input[512]{}, output[512]{};
        AyEvent events[]{score::automation(0, 8201, 4), score::automation(1, 8206, .5f)};
        AyBlockV2 b{sizeof(b), 256, 0, input, output, events, 2, 0};
        auto reject = [&]{
            std::fill_n(output, 512, .1f);
            check(api->process(fx.get(), &b) == AY_INVALID, "invalid block accepted");
            check(std::all_of(output, output + 512, [](float v){return v == 0;}), "missing error silence");
            check(save(fx) == patch, "invalid batch partially committed");
        };
        reject();
        events[1] = score::automation(1, 8207, 12); reject();
        events[1] = score::automation(1, 8207, 4.5f); reject();
        events[1] = score::automation(1, 8208, 4); reject();
        events[1] = score::automation(1, 8208, 2.5f); reject();
        events[1] = {23, AY_GLIDE, 0, 1, 100, 70, 0, 0}; reject();
        events[1] = {23, AY_ON, 16, 1, 0, 70, 1, 0}; reject();
        events[1] = score::automation(256, 8206, 1); reject();
        events[1] = score::automation(1, 8206, 1); events[0].frame=100; reject(); events[0].frame=0;
        b.count = AY_MAX_EVENTS + 1; reject(); b.count = 2;
        b.input = nullptr; reject(); b.input = input;
        b.position = UINT64_MAX; reject(); b.position = 0;
        b.reserved = 1; reject(); b.reserved = 0;
        b.events = nullptr; reject(); b.events = events;
        b.frames = 0; check(api->process(fx.get(), &b) == AY_INVALID, "empty callback accepted");
        b.frames = AY_MAX_BLOCK + 1; check(api->process(fx.get(), &b) == AY_INVALID, "oversized callback accepted");
        b.frames = 256;
        input[511] = std::numeric_limits<float>::infinity(); reject(); input[511] = 0;
        b.output = input; input[0] = .25f;
        check(api->process(fx.get(), &b) == AY_INVALID && input[0] == .25f,
              "overlap touched the read-only input");
        b.output = output; input[0] = 0;
        // A maximum legal batch with a tie must preserve sender order.
        std::array<AyEvent, AY_MAX_EVENTS> automation{};
        for (auto& event : automation) event = score::automation(0, 8201, -3);
        automation.back().value = 7;
        b.events = automation.data(); b.count = AY_MAX_EVENTS;
        float value = 0;
        check(api->process(fx.get(), &b) == AY_OK && api->get(fx.get(), 8201, &value) == AY_OK &&
              value == 7, "boundary event count or same-frame ordering");
        api->reset(fx.get());
        b.events = events; b.count = 2;
        // Hold a note for longer than the delay. This insert must never synthesize audio.
        events[0] = {0, AY_ON, 0, 1, 0, 69, 1, 0};
        for (unsigned j = 0; j < 40; ++j) {
            check(api->process(fx.get(), &b) == AY_OK, "MIDI note on silence");
            check(std::all_of(output, output + 512, [](float x){return x == 0;}), "silent input generated notes");
            b.count = 0;
            b.position += 256;
        }
    }
}

void keyChanges() {
    auto fx = instance();
    const auto baseline = save(fx);
    auto render = [&](uint32_t block, bool tonic = true) {
        check(api->load(fx.get(), baseline.data(), uint32_t(baseline.size())) == AY_OK, "restore key baseline");
        return keyed::render([&](const auto& b){ return api->process(fx.get(), &b); }, block, tonic);
    };
    const auto reference = render(256);
    keyed::verify(reference);
    check(reference == keyed::direct(), "key automation is not sample-aligned with direct DSP");
    check(reference == render(137), "key edits depended on block length");
    check(reference == render(79, false), "root affected chromatic processing");
}

void guided() {
    const auto input = score::input();
    const auto reference = score::direct(input);
    score::verify(reference);
    auto fx = instance();
    auto patch = save(fx);
    auto compare = [&](std::span<const uint32_t> blocks) {
        check(api->load(fx.get(), patch.data(), static_cast<uint32_t>(patch.size())) == AY_OK, "restore");
        const auto out = score::through([&](const auto& b){return api->process(fx.get(), &b);}, input, blocks);
        check(out == reference, "different output from the shared DSP");
    };
    constexpr uint32_t single[]{1}, uneven[]{256, 6, 89, 2, 121}, normal[]{256};
    compare(single); compare(uneven); compare(normal);
}
}

int main(int argc, char** argv) try {
    api = ayaori_plugin_v2(AY_ABI_V2);
    check(api && !ayaori_plugin_v2(0) && !ayaori_plugin_v2(1) && !ayaori_plugin_v2(3), "ABI negotiation");
    check(api->abi == 2 && api->size == sizeof(AyPluginV2) && api->role == AY_EFFECT_V2 &&
          api->flags == AY_MIDI_V2 && api->inputs == 2 && api->outputs == 2 && api->parameter_count == 8 &&
          std::string_view(api->id) == "org.ayaori.neptunia" && !api->bind, "descriptor");
    check(!api->create(7999) && !api->create(192001), "invalid rate");
    check(argc == 2, "choose patch, migration, blocks, keys or score");
    const std::string_view test(argv[1]);
    if (test == "patch") state();
    else if (test == "migration") { migration(); noInterruptedVoice(); }
    else if (test == "blocks") blocks();
    else if (test == "keys") keyChanges();
    else if (test == "score") guided();
    else throw std::runtime_error("unknown test");
    std::cout << "AyPlug " << test << " passed.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
