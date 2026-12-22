# MetalGuy as a VST3 for Windows

The same engine as the MPC build (`src/metalguy.cpp`), wrapped as a 64-bit Windows VST3 effect. No Steinberg SDK is used: the VST3
interfaces are hand-written in `src/vst3_abi.h` (derived from mpc-vst-plugins' `wrapper/vst3_abi.h`, MIT) and the plugin side is
`src/vst3.inc`, compiled into the same file with `-DMD_VST3`.

```sh
./build_vst3.sh                  # build/vst3/MetalGuy.vst3/Contents/x86_64-win/MetalGuy.vst3 + a Linux test library
./tests/run_vst3_tests.sh        # offline host test (44 checks) and a check of the DLL's structure
python3 tools/package_vst3.py    # release/MetalGuy-<ver>-vst3-win64.zip
```

Needs only clang and lld (`lld-link`); it cross-builds on Linux. The DLL is freestanding: no C runtime, no imports at all.

**Install:** copy the `MetalGuy.vst3` folder to `C:\Program Files\Common Files\VST3` and rescan in the DAW.

What it does:
- Stereo effect, 32-bit float, any sample rate. Latency is the gate's look-ahead (about 1.5 ms), reported to the host.
- Parameter IDs are the engine's parameter numbers (the same order as the VST2 build) plus one: the preset list. The animation frame and
  the per-amp copies of the amp knobs are hidden; the shared knobs follow whichever amp is selected, as on the MPC.
- Time > Sync HOST uses the host's tempo (`ProcessContext`), which the plugin asks for through `IProcessContextRequirements`.
- State is saved as the parameter values (`MGV3` header, count, values, preset).

What it does not do:
- **No editor.** The DAW shows its generic parameter list. The MPC skin (TUI.json and its PNGs) is not drawn.
- Parameters are applied at the start of each block, not sample-accurately.
- 64-bit Windows only (no 32-bit, no macOS, no Linux bundle).

**Verified (2026-12-22, offline):** the Linux build of the same code, with the Windows (COM) IID byte order and result codes switched on,
passes `tests/vst3_test.cpp`: factory and class info, interfaces, buses, parameter list and text, audio at three sample rates,
tempo sync at 100 bpm, state, amp switch notification, presets. The Windows DLL is checked for its machine type, exports, no imports and
no start-up code. **Not verified:** nobody has loaded the DLL in a Windows DAW yet (no Windows or Wine here).
