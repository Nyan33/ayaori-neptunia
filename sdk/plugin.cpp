// SPDX-License-Identifier: AGPL-3.0-only
// One DSP for Studio and AyPlug. No Qt, file access or port discovery here.
#include "dsp/neptunia.hpp"
#include <aystate_v2.h>
#include <array>
#include <new>

namespace {
using neptunia::parameterSpecs;
constexpr auto count = static_cast<uint32_t>(parameterSpecs.size());
constexpr uint32_t oldCount = 6;
constexpr uint32_t oldTag = 0x3154504eu;   // NPT1, little endian
constexpr uint32_t patchTag = 0x3254504eu; // NPT2
static_assert(count == 8);

constexpr auto descriptors = []{
    std::array<AyParam, count> table{};
    for (uint32_t i = 0; i < count; ++i) {
        const auto& spec = parameterSpecs[i];
        const char* labels = nullptr;
        switch (spec.id) {
        case 8206: labels = "Off|On"; break;
        case 8207: labels = "C|C#|D|D#|E|F|F#|G|G#|A|A#|B"; break;
        case 8208: labels = "Chromatic|Major|Natural Minor|Harmonic Minor"; break;
        }
        const uint32_t flags = labels ? (AY_AUTOMATE | AY_DISCRETE) : AY_AUTOMATE;
        table[i] = {spec.id, 0, flags, spec.low, spec.high, spec.initial,
                    spec.name, "Neptunia", labels};
    }
    return table;
}();
static_assert([]{
    for (uint32_t i = 0; i < count; ++i)
        if (descriptors[i].id != 8201 + i) return false;
    return true;
}(), "Keep the patch-to-DSP mapping synchronized with the public parameter IDs");

struct Insert {
    neptunia::Engine engine;
    std::array<float, count> values{};

    void apply() noexcept {
        neptunia::Parameters p{};
        p.transposeSemitones = values[0];
        p.formantSemitones = values[1];
        p.correction = values[2];
        p.speedMs = values[3];
        p.glideMs = values[4];
        p.chromatic = values[5] != 0;
        p.tonic = static_cast<int>(values[6]);
        p.scale = static_cast<int>(values[7]);
        engine.setParameters(p);
    }

    // Called only after the entire batch has been validated.
    void dispatch(const AyEvent& e) noexcept {
        switch (e.kind) {
        case AY_ON: engine.noteOn(e.id, e.value, e.lane); break;
        case AY_OFF: engine.noteOff(e.id, e.lane); break;
        case AY_PANIC: engine.panic(); break;
        case AY_PARAMETER:
            values[e.id - 8201u] = e.value;
            apply();
            break;
        }
    }
};

void* create(uint32_t rate) noexcept {
    if (rate < 8000 || rate > 192000) return nullptr;
    auto* fx = new(std::nothrow) Insert;
    if (!fx || !fx->engine.prepare(rate)) { delete fx; return nullptr; }
    for (uint32_t i = 0; i < count; ++i) fx->values[i] = descriptors[i].initial;
    fx->apply();
    return fx;
}

void destroy(void* ptr) noexcept { delete static_cast<Insert*>(ptr); }
void reset(void* ptr) noexcept {
    if (ptr) static_cast<Insert*>(ptr)->engine.reset();
}

int32_t get(const void* ptr, uint32_t id, float* value) noexcept {
    const auto index = ay_index_v2(descriptors.data(), count, id);
    if (!ptr || !value || index == count) return AY_INVALID;
    *value = static_cast<const Insert*>(ptr)->values[index];
    return AY_OK;
}

int32_t set(void* ptr, uint32_t id, float value) noexcept {
    const auto index = ay_index_v2(descriptors.data(), count, id);
    if (!ptr || index == count || !ay_value_v2(&descriptors[index], value)) return AY_INVALID;
    auto& fx = *static_cast<Insert*>(ptr);
    fx.values[index] = value;
    fx.apply();
    return AY_OK;
}

uint32_t save(const void* ptr, uint8_t* bytes, uint32_t capacity) noexcept {
    if (!ptr) return 0;
    const auto& fx = *static_cast<const Insert*>(ptr);
    return ay_save_params_v2(patchTag, descriptors.data(), count, fx.values.data(), bytes, capacity);
}

int32_t load(void* ptr, const uint8_t* bytes, uint32_t size) noexcept {
    if (!ptr) return AY_INVALID;
    auto& fx = *static_cast<Insert*>(ptr);
    // Reject partial current patches. Only a genuine, complete NPT1 can
    // omit the two key controls. Loading it over an edited instance must
    // also restore C / Chromatic instead of inheriting the previous key.
    const bool legacy = size == 12u + oldCount * 8u;
    std::array<float, count> next{};
    for (uint32_t i = oldCount; i < count; ++i) next[i] = descriptors[i].initial;
    if (ay_load_params_v2(legacy ? oldTag : patchTag, descriptors.data(), legacy ? oldCount : count,
                          next.data(), bytes, size) != AY_OK)
        return AY_INVALID;
    fx.values = next;
    fx.apply();
    fx.engine.reset();
    return AY_OK;
}

int32_t process(void* ptr, const AyBlockV2* b) noexcept;
constexpr AyPluginV2 api {
    AY_ABI_V2, sizeof(AyPluginV2), AY_EFFECT_V2, AY_MIDI_V2,
    2, 2, count, 0, "org.ayaori.neptunia", "Neptunia", "Ayaori", NEPTUNIA_VERSION,
    descriptors.data(), create, destroy, reset, process, get, set, save, load, nullptr
};

int32_t process(void* ptr, const AyBlockV2* b) noexcept {
    if (!ptr || !ay_validate_block_v2(&api, b)) return ay_silence_v2(b, AY_INVALID);
    auto& fx = *static_cast<Insert*>(ptr);
    uint32_t cursor = 0, event = 0;
    while (cursor < b->frames) {
        while (event < b->count && b->events[event].frame == cursor)
            fx.dispatch(b->events[event++]);
        const uint32_t next = event < b->count ? b->events[event].frame : b->frames;
        fx.engine.process(b->input + 2 * cursor, b->output + 2 * cursor, next - cursor);
        cursor = next;
    }
    return AY_OK;
}
} // namespace

extern "C" AY_V2_EXPORT const AyPluginV2* ayaori_plugin_v2(uint32_t abi) {
    return abi == AY_ABI_V2 ? &api : nullptr;
}
