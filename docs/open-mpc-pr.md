# PR title
Add MetalGuy (effect, tested on MPC Key 37)

# PR body

## What and why
Adds `catalog/plugins/metalguy.json`: MetalGuy, a guitar insert effect for the MPC Key 37 (Gen 1) and other MPCs, in the style of a Rockman X100. Two amps (DIRTY with a Revv style CUT switch, and CLEAN), each with its own Drive, Bass, Mid, Treble, Volume and noise gate keyed from the guitar input, through a modeled oversized 4x12 cab (V30 and Greenback style blend), Hi-Z input compensation, one-knob compressor, octaver (Dry / Down / Up, POLY or RAGE (Angry Orange style) distortion mode with its own gate), Boost (Fluff Drive style) pedal (Drive, Tone, Level, Mid Enhance, Pre/Off/Post, Classic/Low Boost, 9V/18V, gate), stereo chorus, delay (Halo and Crystal, a Strymon Ice style pitch-slicing delay), a Vibe radio and vinyl filter, a Space reverb (Nocturne, Plate and Bloom algorithms with shared Level, Decay, Tone, Mod, HPF and Pre-Delay), an FX rack page, an amp-head page for the amp knobs and the Aggression switch, and an animated character on the AMP page. MIT, source in the repo. No ROMs, samples or third-party content.

**Testing.** 157 automated DSP checks pass in a native test host, and the author tested 1.5.0 on an MPC Key 37 (see `tested.json`); 2.2.0 is awaiting a hardware test. No other MPC models have been tried.

Distribution: the release carries only `MetalGuy-2.2.0-mpc-sdk.zip` (one `Doctor Disco - VST - MetalGuy/` folder with `plugin.json`, `version.xml`, `VST/` with arm32 and arm64 builds, `Plugin Skins/`, `Q-Links.json`), so the entry has no `asset_pattern` and the catalog converts it. The binaries are freestanding (no libc, no NEEDED libraries) and build from `src/metalguy.cpp` with `build.sh`.

Naming and branding: the name and skin art are original (MetalGuy logo, generic stamped labels). "Rockman X100 style" appears only as a description in the summary. No manufacturer logos are in the skin or screenshot. Pedal and amp references appear only as style descriptions. The screenshot is an offline render of the skin, not a device capture (knobs are placeholders), and is pinned to a commit.

## Checks
- [x] Offline: native DSP tests (`tests/run_tests.py`, 148 checks) and an offline skin render
- [x] Device-tested by the author on an MPC Key 37 (1.5.0; 2.2.0 not yet)
- [ ] `catalog_check.py --catalog` has not been re-run for 2.2.0 (leaving this to CI)
- [x] No manufacturer logos in the skin art, screenshot or plugin name
- [x] `style` is `multi-fx`; 7 tags from `catalog/tags.json`
- [x] One entry, screenshot pinned to a commit

SHA-256 of `MetalGuy-2.2.0-mpc-sdk.zip` (the release asset): `c4dd7a52e797f9945cc36a7a736351af7b33fe9a5507c512b8bb2411d8bbf04f`
