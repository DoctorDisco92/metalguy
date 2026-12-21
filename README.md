# MetalGuy

A Rockman X100 style insert effect for the **Akai MPC Key 37 (Gen 1)** standalone mode (native VST2 `.so`, ARM Linux).
Freestanding build: no libc, no external dependencies.

## Signal chain

`Hi-Z > Gate > Compressor > Octaver > Boost (Fluff Drive style) > Amp > Cab > Chorus > Time (Halo style delay) > Space (Nocturne style reverb)`

The screen uses three tabs (**AMP**: the character, CLEAN / DIRTY, CUT, chorus / Time / Space switches and the amp knobs; **FX RACK**: all six effects (Comp, Octaver, Boost, Chorus, Time, Space) as rack units, each with an ON button); a fourth tab does not open on a Key 37.

| Section | What it is |
|---|---|
| Amps | **DIRTY** (early 2000s hard rock / nu metal) with a **CUT** switch (Revv style: pushes the upper mids and presence so it cuts through and sounds brighter) and an **AGGRESSION** switch (Revv style: OFF, GREEN least saturation, BLUE tight, RED most and fattest saturation; DIRTY only), and **CLEAN** (Rockman X100 CLN2). Each amp has its own Drive, Bass, Mid, Treble, Volume and noise gate threshold; the gate is keyed from the guitar input, not the amp. The two front footswitches select CLEAN and DIRTY. The cab is a modeled slanted 4x12 (V30 and Greenback style blend, Friedman two-mic technique), not an IR. Gain stages run 4x oversampled. |
| Hi-Z | Adds instrument-level gain and restores the top end a pickup loses into a line input. |
| Gate | Look-ahead noise gate with threshold and release. |
| Compressor | Fixed at full compression (threshold, ratio and make-up preset), with on/off and a Mix knob that blends it with the dry signal. |
| Octaver | **Dry**, **Octave Down**, **Octave Up**. Modes POLY and RAGE (Keeley Angry Orange style: DS-1 into Big Muff style fuzz; Dist, Tone, Level and its own Gate). |
| Boost | Warm Audio Fluff Drive style modded screamer: Drive, Tone, Level, Mid Enhance with a Pre / Off / Post switch, Low Boost switch (Classic / Low Boost), 9V / 18V switch and a Gate switch (Off / Low / High). |
| Chorus | Rockman X100 style: one MN3007 style BBD line, about 20 ms swept between roughly 17 and 23 ms by a triangle LFO, band-limited like a bucket-brigade chip, with the wet signal mixed into the left and right outputs at a 39k : 220k ratio. Level, Rate and Depth. The LFO rate and filter corners are estimates, not taken from a schematic. |
| Time | Two modes: **HALO** (Keeley Halo style dual-voice delay) and **CRYSTAL** (a model of the Strymon TimeLine Ice delay: the repeats are sliced and replayed at a pitch **Interval** from -12 to +24 semitones, every repeat stepping again; **Slice** SHORT/MED/LONG scales with the delay time, **Blend** goes from the plain echo to the Ice echo, **Smear** softens the attack of the repeats, **High Pass** thins the wet (off to 900 Hz), **Filter** darkens the repeats; Time, Level and Fdbk are shared with Halo). |
| Vibe | A switch on the main page with its own **Mix** knob under it: a radio (band-limited, pinched, driven) with vinyl surface noise (hiss, pops, crackle), no pitch wobble. Turn Mix down to bring the unaffected signal back in. |
| Space | Three algorithms with shared Level, Decay, Tone, Mod, input high-pass (HPF) and Pre-Delay: **NOCTURNE** (Keeley Nocturne style: long, modulated, with distinct echoes), **PLATE** (a fat, dense Lexicon style plate: extra diffusion for a smooth build, thick lows, slow lush modulation), **TERA** (Boss Tera Echo style, a model; the engine of GreasyCratez's MIT licensed Echoz: six bands echo at different, spreading times, each repeat closing its own resonant filter, more the harder you play, around a small diffuse space; **Time** is S-TIME, Decay is FEEDBACK, Tone is TONE, Level the mix, Mod the pitch drift, **Freeze** holds the sound). On the FX RACK page the knobs that belong to one algorithm share its colour. Models, not captures. |
| Screen | Three pages: AMP (character, CLEAN/DIRTY, Cut, Boost, effect toggles), AMP HEAD (all amp knobs, channel, bypass switches and the Aggression switch on an amp-head faceplate) and FX RACK (every effect as a rack unit). The AMP page has an animated character in the middle: a long-haired listener with headphones bobbing slowly when CLEAN is selected, and a headbanger throwing the horns, no headphones, when DIRTY is selected. The two front footswitches select CLEAN and DIRTY. |

## Install

1. Download `release/MetalGuy-2.1.0.zip` (or `MetalGuy-2.1.0-mpc-sdk.zip`, the single-folder format open-mpc uses) and unzip it.
2. Copy the `VST2 Plugins/Doctor Disco - VST - MetalGuy` folder into the `VST2 Plugins` folder on your MPC's storage, following the same layout as your other external plugins.
3. Restart the MPC and add **MetalGuy** as an insert.

## Build

Needs clang + lld. `./build.sh` builds ARM32 and ARM64 `.so` files and a native test library; `python3 tests/run_tests.py` runs the DSP tests (numpy/scipy); `python3 tools/package.py` builds the release zip.

## Honest status

- Run on an MPC Key 37 (1.5.0 tested; 2.1.0 is a test build). No other models have been tried. The DSP also has automated checks (see `tests/run_tests.py`) in a native test host.
- The plugin folder layout, `plugin.json`, and skin/Q-Link JSON are modeled on an earlier working plugin, not verified against an official spec, and no `version.xml` is included. The open-mpc catalog tooling generates its own packaging and may need adjustments.
- The animation is driven by the plugin telling the MPC to redraw (about 6 to 8 times a second). If the MPC does not redraw on those notifications, the character stays on a still pose that still follows the selected amp.
- The octaver uses time-domain pitch shifting: good on chords, slightly artifacty on the lowest notes.
- Both 32-bit and 64-bit ARM builds are included.

MIT licensed.

## Credits

The TERA algorithm is the engine of [Echoz](https://github.com/GreasyCratez/Echoz) by GreasyCratez (MIT License, Copyright (c) 2026 GreasyCratez), ported to MetalGuy's freestanding code (no BENT page, Pedal voice only). See `THIRD_PARTY.md`.
