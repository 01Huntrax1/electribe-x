# Electribe X – Korg electribe sx (ESX-1) style sampler/sequencer plugin

A VST3 / AU / Standalone instrument written in C++20 with JUCE 8, modelled on the Korg ESX-1.
It is an independent re-creation for learning and music making, not affiliated with Korg.

## Features

- **22 parts**: the 16 ESX-1 parts (Drum 1-5, Drum 6A/6B and 7A/7B as exclusive pairs, Slice, Stretch 1/2, Keyboard 1/2, Accent, Audio In) plus the EMX-1 style **Synth 1-5** and a separate **Synth Accent**.
- **256 patterns** (A01-D64), 1-8 bars (up to 128 steps), last step 1-16, beat 16 / 32 / 8Tri / 16Tri, per-pattern tempo and swing.
- **Step sequencer** with ROLL (2/3/4), tie, per-step gate (0.25-128 steps), trigger position (0-23 ticks), velocity, and **Accent** steps (strength = Accent part level).
- **Part parameters**: pitch/glide, EG time, pan, level, start, amp EG (decay / non-decay), filter LPF/HPF/BPF/BPF+ with cutoff/reso/EG intensity, modulation (Saw/Squ/Tri/S&H/EG, BPM sync, dest Pitch/Cutoff/Amp/Pan), reverse, swing switch, mute/solo.
- **Motion sequencing**: 24 lanes per pattern, SMOOTH or TRIG HOLD, including FX-edit lanes.
- **3 effect processors x 16 types**, 4 chain modes, per-part FX select and send.
- **Song mode**: 64 songs x 256 positions with repeat counts. Tube (valve) gain stage.
- **Samples**: 38 built-in synthesized samples; load WAV/AIFF/FLAC/OGG/MP3 (mono down-mix, max 30 s); time slice (12/16/24/32) and stretch parts.
- **Ribbon/arpeggiator** with 18 scales, host-sync or internal clock, optional individual output "Indiv 3/4".
- **MIDI**: ch 1 -> Keyboard 1, ch 2 -> Keyboard 2, ch 10 (0 = omni) -> drum note map (editable in GLOBAL), program change selects pattern.
- GUI modes: PATTERN, PART EDIT, STEP EDIT, SONG, SAMPLE, GLOBAL.

## EMX-1 additions (from the Korg electribe MX manual)

- **Synth parts 1-5** with 14 oscillator types (Wave Form, Dual OSC, Chord, Unison, Ring Mod, OSC Sync, Cross Mod, VPM, Wave Shape, Additive, Comb, Formant, Noise, PCM+Comb), EDIT 1 / EDIT 2, TUNE (+-50 cents), filter DRIVE, glide, and modulation destinations Edit 1 / Edit 2. Synth parts play notes from the step sequencer, MIDI (channels 3-7 by default) and the ribbon arpeggiator.
- **Synth Accent** part with its own accent steps (ACCENT edit mode works per part family).
- **31 arpeggiator scales**, **Transpose** (-24..+24, GLOBAL mode), **Pattern Set** (16 pattern slots on the PATTERN page), **Chain Play** (Shift-click a slot to queue patterns), **Compare** (A/B store/swap).
- **Knob -> MIDI CC** (CC 16-28 in the order of the part knobs) on the part's MIDI channel, **external MIDI clock** follow (tempo, Start/Continue/Stop; takes effect from the next audio block).
- The oscillators are my own approximations of the hardware types, not Korg's algorithms; the PCM oscillator uses the built-in or user samples.

## Sound Vault

SAMPLE mode has a Sound Vault (idea taken from the Njohrr plugin): a shared folder `Documents/ElectribeX/Samples`.
Every file you load into a part is copied there automatically. Add files, search, rename, delete (press twice), RESCAN after
dropping files in with your file manager, OPEN FOLDER, and load the selected file into the current part (button or double-click).

**Drag & drop:** drop audio files onto a pad to load them into that part, or anywhere else in the window to add them to the vault.

## Known deviations from the hardware

- No SmartMedia/data-dump/NRPN/SysEx, no Audio In + Comb, and REST in step recording is not implemented (TIE is).
- Part parameters are global (plugin parameters), **not stored per pattern**; tempo, swing, effects and motion are per pattern.
- No MIDI clock output, stereo samples are down-mixed, no sample recording/resampling, no Audio In sampling.
- Default drum note numbers were chosen by hand (6A=45, 6B=47, 7A=48, 7B=50) and may differ from the manual; edit them in GLOBAL.
- Effects are my own implementations, not Korg's algorithms.

## Build

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DESX_JUCE_PATH=/path/to/JUCE   # or let CMake fetch JUCE
cmake --build build
```
Artefacts are in `build/ElectribeX_artefacts/Release/`. Linux needs the usual JUCE dev packages (ALSA, X11, freetype, ...).

## Tests

```sh
cmake -B build-test -G Ninja -DCMAKE_BUILD_TYPE=Release -DESX_BUILD_TESTS=ON
cmake --build build-test --target ESXRenderTest
(cd /tmp && /path/to/build-test/ESXRenderTest_artefacts/Release/ESXRenderTest)
```
Headless engine test (27 checks). With `-DESX_TEST_EDITOR=ON`, `ESXRenderTest --snapshot out.png <mode 0-5>` renders the GUI (run under `xvfb-run`).
