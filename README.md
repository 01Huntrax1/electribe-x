# Electribe X

A software take on the Korg electribe sx (ESX-1) sampler/sequencer, written in C++ with [JUCE](https://juce.com).
Builds as a **VST3** plugin (plus **AU** on macOS) and a **Standalone** app. This is an independent, ESX-1-*style* instrument, not affiliated with Korg, and it contains no Korg firmware or samples.

## Features

| Area | What is implemented |
|---|---|
| Parts | 16 sample parts, each with sample, pitch, start point, reverse, loop, attack, decay, level, pan, filter (LPF/HPF/BPF + resonance), LFO (pitch / cutoff / pan / level), drive, bit-crusher, delay + reverb sends, mute, solo and choke groups |
| Sample bank | 32 built-in sounds synthesised at start-up (808/punch/hard kicks, snares, clap, hats, toms, percussion, bass, stab, pad, FM bell, FX); load your own WAV/AIFF/FLAC/MP3/OGG per part (mono down-mix, max 30 s) |
| Sequencer | 64 patterns (banks A-D), 16 steps, per-pattern last step and resolution (1/8, 1/16, 1/32), swing 50-75 %, per-step velocity, gate, probability and ROLL (ratchet), **Active Step** masking, live recording from pads/MIDI, copy/paste/clear/random |
| Motion sequencing | Record knob moves for level, pan, pitch, cutoff, resonance, decay and the two sends into per-pattern, per-part step lanes (MOTION REC, clear per lane with the `M` buttons) |
| Song mode | 64-slot song chain with repeat counts; pattern changes are queued to the end of the current pattern |
| Master FX | Tempo-synced ping-pong delay, reverb, 3-band EQ, compressor, drive, master level, soft-clip limiter |
| Host integration | Host tempo + transport sync (toggle), all sound parameters automatable, notes C1-D#2 (36-51) trigger parts 1-16, program change selects pattern, full state recall including patterns, motion, song and user-sample paths |

## Using it

* **Pads (left)**: click to select *and* audition a part (click lower on the pad = louder). Right-click (or Cmd/Ctrl-click) a pad to mute it.
* **Step row (bottom)**: left-click toggles a step for the selected part; right-click selects a step for editing (VEL / GATE / PROB / ROLL). Switch to **ACTIVE STEP** to mute/unmute steps without erasing them.
* **PLAY** uses the internal clock; with **HOST SYNC** on, a playing host takes over tempo and position.
* **REC** records pad/MIDI hits into the running pattern; **MOTION REC** records knob moves per step.
* **SONG** (top bar) plays the chain built on the SONG page.

## Building

Requirements: CMake 3.22+, a C++20 compiler, and the usual JUCE platform dependencies
(Linux: `libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libgl1-mesa-dev`).

```bash
# fetches JUCE 8.0.8 automatically
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j

# or use a local JUCE checkout
cmake -B build -DESX_JUCE_PATH=/path/to/JUCE
```

Artefacts end up in `build/ElectribeX_artefacts/Release/`.

### Offline test

```bash
cmake -B build-test -DESX_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-test --target ESXRenderTest -j
./build-test/ESXRenderTest_artefacts/Release/ESXRenderTest            # engine smoke test, writes esx_demo.wav
./build-test/ESXRenderTest_artefacts/Release/ESXRenderTest --snapshot ui.png [0|1|2]   # render the editor to a PNG
```

## Layout

```
Source/Parameters.h      parameter IDs, ranges, layout
Source/Pattern.h         lock-free pattern / motion data
Source/SampleBank.*      built-in synthesised samples
Source/Part.h            voice + part DSP
Source/MasterFX.h        delay, reverb, EQ, compressor
Source/PluginProcessor.* sequencer clock, engine, state
Source/PluginEditor.*    GUI
tests/RenderTest.cpp     offline test / UI snapshot
```

## Not (yet) implemented

Individual/aux outputs, stereo samples (they are summed to mono), per-part insert FX types beyond drive/crush, MIDI clock out, Korg `.esxpat`/`.esxsample` import.
