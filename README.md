# Neptunia

A note-guided vocal effect for [Ayaori](https://github.com/Nyan33/ayaori).
Play a melody over a **single recorded voice**. Neptunia retunes the voice
to the held notes. Without MIDI, **Auto** can keep a voice in a chosen
key. Pitch and formant are independent. Without incoming audio the effect
stays silent.

There are two ways to use the **same C++20 engine**:

- Studio can bundle the engine and its Qt editor as a built-in insert.
- A native host can load the `Neptunia.ayplug` stereo effect via
  [AyPlug ABI 2](https://github.com/Nyan33/ayaori-plugin-sdk). This module
  is audio and control code only. It is not VST, a standalone synth, or a
  way to open a custom editor in every host.

![Neptunia in Studio with F# natural minor selected and a MIDI target of G4](docs/screenshots/neptunia.png)

*The Studio editor shown here is not included in the `.ayplug` download.*

## Native packages

Choose the Windows x64 or Linux x64 `.ayplug.zip` from
[Releases](https://github.com/Nyan33/ayaori-neptunia/releases).
Verify the archive against the adjacent `.zip.sha256`, extract it, and
keep the **Neptunia.ayplug** folder intact. A compatible ABI 2 host needs
the folder and an independently trusted module hash, not the ZIP or the
DLL alone. The folder contains the effect, not the Studio editor.

Pushing a stable `vMAJOR.MINOR.PATCH` tag matching the CMake version or
running **Release Neptunia** manually on `main` builds and tests both
platforms. The manual path creates a new tag at the tested commit only
after both checks pass. Neither path replaces a published release.

## Play a part in Studio

In a build that includes the bundled effect:

1. Put a short, clean monophonic vocal on an audio track. For an empty
   pattern, right-click a sample and choose **Place WAV at original pitch in A**.
2. Open **F9 → next insert → Neptunia**. Set **MIDI port** to 12.
3. Choose **Add instrument → MIDI Out**. Set **Port** in the track header
   or mixer to 12. Draw a melody in this silent track's piano roll.
4. Play both tracks. Start with **Correction 100%**, **Pitch 0** and
   **Formant 0**. For a brighter character, try **Formant +3 to +5 st**.
   Shorten Speed to tighten tuning. Overlap notes to hear Glide.

The port is an internal route (1–256), not a hardware output or a MIDI
channel. The latest held note wins. Releasing it restores the previous
held note. The readout separates the target note from the shift actually
applied.

### Stay in key without drawing notes

1. Set **Tonic** to the root of your song and **Scale** to Major, Natural
   Minor or Harmonic Minor. Turn on **Auto**. You do not need a MIDI track.
2. Start with **Correction** at 100%, **Pitch** at 0 and a slow **Speed**.
   Reduce Speed for a tighter correction, or lower Correction for more drift.
3. For an intentional non-scale note, hold that note on the matching MIDI
   port. The panel switches from **Auto target** to **MIDI target**. Release
   the last held note to return to the selected scale.

**Chromatic** accepts all twelve notes. It remembers but ignores Tonic.
Turning Auto off keeps the selected key, leaves manual pitch and formant
active, and still accepts MIDI. Pitch is an offset applied **after** tuning.
Older 0.1.0 patches retain their Chromatic switch as Auto and open with
Scale set to Chromatic. Save a separate copy before returning to 0.1.0:
it cannot read the new two-selector state.

A folder scan is **not** an installation method for the built-in version.
An external `.ayplug` entry in Studio's inventory does not make it executable.

## Build and listen

Use CMake 3.20+ with a 64-bit C++20 toolchain. From this checkout:

~~~sh
cmake -P verify.cmake
~~~

This builds the module, exercises the direct DSP and adapter, checks the
manifest and stages **build-verify/installed/Neptunia.ayplug**. It needs no
network, Qt installation, recording, DAW or audio device. For the optional
three-part listening comparison, choose a **new** WAV filename:

~~~sh
build-verify/plugin/tests/neptunia_dsp_phrase voice.wav
~~~

On Windows, use an x64 Visual Studio developer prompt, add
`-DPLATFORM=x64` before `-P`, then run
`build-verify\plugin\tests\Release\neptunia_dsp_phrase.exe voice.wav`.

| At | What to listen for |
| --- | --- |
| 0:00 | Five synthetic vowel sounds at the original pitches |
| 0:02.18 | The same input following a five-note MIDI guide |
| 0:04.36 | Same melody, formant raised five semitones |

### Exercise the actual installed module

Use a reviewed local checkout of the [reference SDK at de71010](https://github.com/Nyan33/ayaori-plugin-sdk/tree/de7101030157652eaa97f754b31d0857cce4505e)
with C11 and C++20 compilers. Pass its source directory, not an installed
binary. The command builds and installs the SDK outside the source tree,
loads the local module and checks its output against the built-in DSP.
This covers two versions of the five-vowel melody (natural and +5 st
formant), a timed automation cue and a preset reopened in a second process.

~~~sh
cmake -DOUT=build-host -DSDK_SOURCE=../ayaori-plugin-sdk -P verify.cmake
~~~

Listen to **keys.wav** at the printed path. The source stays at 223 Hz.
Every 0.35 seconds a different setting or held note takes effect:

| Time | Change | Output (approx.) |
| --- | --- | --- |
| 0.00 s | Auto off | 223 Hz |
| 0.35 s | C major | 220 Hz |
| 0.70 s | C natural minor | 233 Hz |
| 1.05 s | C harmonic minor | 208 Hz |
| 1.40 s | A harmonic minor | 220 Hz |
| 1.75 s | MIDI F♯4 | 370 Hz |
| 2.10 s | Change to C natural minor; MIDI still held | 370 Hz |
| 2.45 s | Release MIDI | 233 Hz |
| 2.80 s | Auto off | 223 Hz |
| 3.15 s | Chromatic, tonic B | 220 Hz |
| 3.50 s | Chromatic, tonic C | 220 Hz |

**guided.wav** is a second example with a MIDI guide and transposition.
Both recordings send note events to the loaded effect itself. By contrast,
the ordinary SDK CLI test drives the Reed synth with notes and sends audio
through Neptunia. It verifies that saving and reopening F♯ natural minor
restores the same patch and audio in a fresh process, and that automated
key changes are audible.

See [integration and packaging](docs/INTEGRATION.md) for Qt, Android,
trusted module loading, sample timing, state and automation.

## Limits

Neptunia controls one pitch, not an arrangement of singers or harmonies.
A noisy mix, very low voice or large pitch change can produce mistakes
or dry intervals. It uses 24 ms of look-ahead rounded up to a frame,
before audio-device buffering. No voice model, character recording,
commercial plug-in or proprietary algorithm is bundled. The
[design notes](dsp/DESIGN.md) cover the signal model, the distinction
between manual pitch adjustment and harmony generation, and the tests.

## Licenses

- Original code and docs: [AGPL-3.0-only](LICENSE).
- Unmodified AyPlug SDK subset: [GPL-3.0-only](LICENSES/GPL-3.0-only.txt),
  [pinned provenance](sdk/vendor/ORIGIN.md).
- Four optional, replaceable PNGs by Ayaori contributors:
  [CC BY-SA 4.0](resources/neptunia/LICENSE-assets). Not embedded in
  the plug-in or the editor binary.

Read [NOTICE](NOTICE) before distributing builds, including combined hosts.
