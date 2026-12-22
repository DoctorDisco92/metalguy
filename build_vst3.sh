#!/usr/bin/env bash
# Builds MetalGuy as a VST3: a 64-bit Windows bundle (cross-built, freestanding: no libc, no imports) and a Linux test library.
# Needs clang + lld only. Output: build/vst3/MetalGuy.vst3/Contents/x86_64-win/MetalGuy.vst3 and build/vst3/libmetalguy_vst3_test.so
set -euo pipefail
cd "$(dirname "$0")"
OUT="${1:-build/vst3}"; B="$OUT/MetalGuy.vst3/Contents/x86_64-win"; mkdir -p "$B"
CXX="${CXX:-clang++}"
F=(-std=c++17 -O3 -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-math-errno -fno-trapping-math
   -ffp-contract=fast -ffunction-sections -fdata-sections -fno-stack-protector -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -DMD_VST3 -Isrc)
"$CXX" --target=x86_64-pc-windows-msvc "${F[@]}" -c src/metalguy.cpp -o "$OUT/metalguy_win.obj"
lld-link /dll /noentry /nodefaultlib /subsystem:windows /opt:ref /export:GetPluginFactory /export:InitDll /export:ExitDll \
    /out:"$B/MetalGuy.vst3" "$OUT/metalguy_win.obj" >/dev/null
# Linux build of the same VST3 code (COM layout on), loaded by tests/vst3_test.cpp
"$CXX" -std=c++17 -O2 -fPIC -shared -DMD_HOSTED -DMD_VST3 -DMD_VST3_COM -fno-exceptions -fno-rtti -fvisibility=hidden \
    -fno-math-errno -fno-trapping-math -Wno-unused-function -Isrc -o "$OUT/libmetalguy_vst3_test.so" src/metalguy.cpp
echo "built: $B/MetalGuy.vst3 ($(stat -c %s "$B/MetalGuy.vst3") bytes), $OUT/libmetalguy_vst3_test.so"
