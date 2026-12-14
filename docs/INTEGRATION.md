# Integrating Neptunia

## Host-side build

To use only the engine, use a checkout or a matching source snapshot.
The plug-in, tests and editor default to off as a subproject.

~~~cmake
add_subdirectory(third_party/neptunia)
target_link_libraries(ayaori_core PUBLIC neptunia_dsp)
~~~

For a Qt host, use the following **instead**, with Qt 6.5+ Widgets:

~~~cmake
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
set(NEPTUNIA_BUILD_UI ON)
set(NEPTUNIA_ART_DIR "${CMAKE_CURRENT_SOURCE_DIR}/art/resources/neptunia")
add_subdirectory(third_party/neptunia)
target_link_libraries(ayaori_core PUBLIC neptunia_dsp)
target_link_libraries(AyaoriStudio PRIVATE neptunia_ui)
neptunia_copy_art(AyaoriStudio)
~~~

Define the executable and call the copy helper in the **same** CMake directory.
Set the art directory to the separate folder containing shell.png, encoder.png,
switch.png, key.png, LICENSE-assets and NOTICE. It is fine to omit the setting
and copy call for a vector-only UI. Runtime resources live beside the
executable under `resources/neptunia/`. They are not Qt resources. If removed,
the same controls and gestures remain available. Use a fresh build directory
when changing artwork to avoid picking up a previous deployment.

For an editor test with Qt Widgets and Qt Test installed:

~~~sh
cmake -DOUT=build-ui -DUI=ON -P verify.cmake
~~~

The tests open a live Qt widget offscreen, change parameters on a real
engine, and repeat without external images. This verifies rendering and
control behavior, not physical touch or audio hardware.

## Routing and timing

- Prepare one `neptunia::Engine` per insert off the audio thread. It
  accepts 8,000–192,000 Hz. Check `prepare(rate)` before routing audio.
  Hand off a complete instance; retire replaced state outside the callback.
- MIDI Out and the insert's editor share **host-owned** port numbers
  1–256. Filter by port before dispatch. A port is not a parameter in
  the plug-in's patch. Save the route and bypass/mix in the host project.
  Panic the previous destination on route change to avoid hung notes.
- Use nonzero placement IDs, unique across active placements on the same
  MIDI channel. Send matching note-off by ID and channel. For a retrigger,
  place the old note-off before the new note-on at the same input frame.
  Latest-note priority is monophonic. Retain up to 256 identities.
- Before a sample, dispatch note and control changes, and process until
  the next change. The engine aligns its controls internally. Feed all
  audio, including silence, across consecutive blocks. On seek, reset and
  replay from an aligned state if exact phase or held notes matter.
- Delay dry and parallel paths by `Engine::latencyFor(rate)` frames per
  active instance: 1,059 at 44.1 kHz or 1,152 at 48 kHz. Flush the same
  number of silent frames and trim preroll for an aligned offline bounce.
  `analysisHopFor(rate)` supplies the analysis grid; it is **not** latency.
- `Engine::telemetry()` returns a copy. Send it through a bounded host queue
  to the GUI thread. Do not query the live engine concurrently or post Qt
  events from the audio thread. `Editor::setParameters`, `setPort`,
  `setTarget` and `setTelemetry` synchronize without user-edit callbacks.
  Use `onBeginEdit`, `onEdited`, `onEndEdit` and `onCancelEdit` to group
  drags into one undoable host transaction. See [the editor test](../tests/ui_smoke.cpp).

## AyPlug 2

The stereo module ID is **org.ayaori.neptunia**. Entry:
`ayaori_plugin_v2(2)`. Role: effect. Input/output: interleaved stereo
float in **distinct** buffers. Submit 1–256 frames and at most 256 sorted
events per block, before the zero-based frame each event names. Retain
sender order on ties. Use AY_ON/AY_OFF, AY_PANIC or AY_PARAMETER.
AY_GLIDE is not advertised: the Glide knob is between held targets, not
arbitrary per-note expression. The SDK has no custom editor, port bus or
latency callback. Implement the corresponding host responsibilities above;
an unaware host will hear a delayed wet signal.

| ID | Control | Plain range | Default |
| --- | --- | --- | --- |
| 8201 | Pitch / Transpose | −12 to +12 semitones | 0 |
| 8202 | Formant | −12 to +12 semitones | 0 |
| 8203 | Correction | 0–1 | 1 |
| 8204 | Speed | 0–500 ms | 35 |
| 8205 | Glide | 0–500 ms | 25 |
| 8206 | Auto correction (formerly Chromatic) | integer 0 or 1 | 0 |
| 8207 | Tonic | integer 0–11, semitones above C | 0 (C) |
| 8208 | Scale | 0 Chromatic, 1 Major, 2 Natural Minor, 3 Harmonic Minor | 0 |

All eight are automatable globals. IDs 8206–8208 accept whole steps only:
queue a value at each intended transition, not fractional points on a ramp.
A malformed batch is rejected as a unit. Set both selectors at the same
input frame to switch keys atomically. A held MIDI pitch takes precedence
over Auto. Changes to the selected key still apply when that note is released.
The host owns port matching; do not map MIDI port numbers to key controls.

#### Patch migration

Both formats use a little-endian tag, 32-bit schema version 1 and 32-bit
record count, followed by stable ID / IEEE-754 binary32 pairs.

| Module | Tag | Count | Bytes | Read by 1.0.0 |
| --- | --- | --- | --- | --- |
| 0.1.0 | NPT1 | 6 | 60 | 8201–8206 retained; 8207 and 8208 reset to 0 |
| 0.2.0 / 1.0.0 | NPT2 | 8 | 76 | All eight restored exactly, irrespective of record order |

Load either format with the normal state callback. The next save writes
NPT2; use a different file if 0.1.0 still needs the old one. A valid load
resets audio history and held notes. No project paths, media, hardware
choices or port numbers are serialized. A truncated NPT2 cannot masquerade
as NPT1: tag, length, count, schema, complete ID set and ranges are checked
before the live instance changes. Rejected states leave the patch and
even queued audio intact. The tests include both switch states recorded
with the 0.1.0 module, not a reconstruction relying on current defaults.

Only process and reset run on the audio thread. See the [adapter](../sdk/plugin.cpp)
and the [public ABI](../sdk/vendor/include/ayaori/ayplug_v2.h).

### Build modes

A plain source build uses the pinned offline headers and package tools.
To require an installed SDK, set `-DNEPTUNIA_INSTALLED_SDK=ON` and point
`-DCMAKE_PREFIX_PATH` at its prefix. A full reference host test also needs
`NEPTUNIA_SDK_SOURCE`; the top-level verification command configures both.

For example, build only the Android arm64 module with an installed NDK:

~~~sh
cmake -S . -B build-arm64 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
  -DANDROID_STL=c++_static -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON \
  -DCMAKE_BUILD_TYPE=Release -DNEPTUNIA_BUILD_TESTS=OFF
cmake --build build-arm64 --parallel 2
cmake --install build-arm64 --prefix build-arm64/stage
~~~

This is a build target, not an APK or proof of playback on a phone. Package
reviewed matching native code with the app. Do not reuse a desktop DLL.

### Trust and distribution

Run native code only from a reviewed, private build directory. Use an
absolute canonical package path and the SHA-256 from the build you controlled.
A pin from an unknown package is not authentication. Scanning metadata must
not open the library. AyPlug runs in-process, without a sandbox.

The package directory contains one target-specific module, manifest and
license notices. A sibling .sha256 is the local build record. Never ship
a binary as if it were the complete source: provide the exact corresponding
source and build instructions alongside redistributed binaries, and keep
the separate component licenses. See [NOTICE](../NOTICE).
