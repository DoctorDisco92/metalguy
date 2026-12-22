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
| Time | A model of the Keeley Halo (Andy Timmons) dual echo with its controls: **Time** (5 ms to 1.5 s), **Level**, **Fdbk**, **Rate** and **Depth** (modulation), **HPF** (high pass in the feedback loop, off to 300 Hz), **Saturate** (tape style, darker the more you add), **Tone** (1 to 8.75 kHz) and the five **Rhythm** modes: **QTR** (quarter), **DOT 8** (dotted eighth), **HALO** (quarter and dotted eighth together), **BBD** (bucket brigade: dark, compressed, chorusy) and **TAPE** (three head tape echo with wow and flutter). **Sync** sets Time from the tempo: FREE (Time knob), HOST (the quarter note of the MPC project tempo, read through the VST2 host time call; if the host gives no tempo it uses the BPM knob) or MAN (the **BPM** knob); Rhythm then picks the subdivision. A model, not a capture. |
| Vibe | A switch on the main page with a **Tone** knob under it: a radio (band-limited, pinched, driven) with dark vinyl surface noise (hiss, pops, crackle), no pitch wobble. Always 100 % wet. Tone sets how dark the radio and the scratches are. |
| Space | Three algorithms with shared Level, Decay, Tone, Mod, input high-pass (HPF) and Pre-Delay: **NOCTURNE** (Keeley Nocturne style: long, modulated, with distinct echoes), **PLATE** (a fat, dense Lexicon style plate: extra diffusion for a smooth build, thick lows, slow lush modulation), **BLOOM** (a model of the Strymon BigSky Bloom: a bloom section, a diffusing feedback loop, feeds a big tank and a slow swell lets each note grow in behind the dry sound; **Length** is the length of the bloom, **Low End** the weight of the lows, **Fdbk** the feedback around the bloom, Tone is a resonant low pass, Mod moves both the bloom and the tank). On the FX RACK page the knobs that belong to one algorithm share its colour. Models, not captures. |
| Screen | Three pages: AMP (character, CLEAN/DIRTY, Cut, Boost, effect toggles), AMP HEAD (all amp knobs, channel, bypass switches and the Aggression switch on an amp-head faceplate) and FX RACK (every effect as a rack unit). The AMP page has an animated character in the middle: a long-haired listener with headphones bobbing slowly when CLEAN is selected, and a headbanger throwing the horns, no headphones, when DIRTY is selected. The two front footswitches select CLEAN and DIRTY. |

## Install

1. Download `release/MetalGuy-2.2.0.zip` (or `MetalGuy-2.2.0-mpc-sdk.zip`, the single-folder format open-mpc uses) and unzip it.
2. Copy the `VST2 Plugins/Doctor Disco - VST - MetalGuy` folder into the `VST2 Plugins` folder on your MPC's storage, following the same layout as your other external plugins.
3. Restart the MPC and add **MetalGuy** as an insert.

## Build

Needs clang + lld. `./build.sh` builds ARM32 and ARM64 `.so` files and a native test library; `python3 tests/run_tests.py` runs the DSP tests (numpy/scipy); `python3 tools/package.py` builds the release zip.

## Honest status

- Run on an MPC Key 37 (1.5.0 tested; 2.2.0 is a test build). No other models have been tried. The DSP also has automated checks (see `tests/run_tests.py`) in a native test host.
- The plugin folder layout, `plugin.json`, and skin/Q-Link JSON are modeled on an earlier working plugin, not verified against an official spec, and no `version.xml` is included. The open-mpc catalog tooling generates its own packaging and may need adjustments.
- The animation is driven by the plugin telling the MPC to redraw (about 6 to 8 times a second). If the MPC does not redraw on those notifications, the character stays on a still pose that still follows the selected amp.
- Tempo sync (Time > Sync HOST) asks the host for the project tempo with the standard VST2 time call. That works offline in the test host, but is not yet verified on an MPC: if the MPC does not answer, the plugin falls back to the BPM knob (use Sync MAN).
- The octaver uses time-domain pitch shifting: good on chords, slightly artifacty on the lowest notes.
- Both 32-bit and 64-bit ARM builds are included.

MIT licensed.

## Windows VST3

A 64-bit Windows VST3 build of the same engine is in `docs/VST3.md` (`./build_vst3.sh`, or the `-vst3-win64.zip` when a release has one).
It has no editor window yet: the DAW shows its own parameter list.


## iPad app (Xcode project, untested)

A standalone iPad app with the same engine and the MPC skin layout: see [docs/IPAD.md](docs/IPAD.md). Needs a Mac with Xcode to build.
