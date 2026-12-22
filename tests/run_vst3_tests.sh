#!/usr/bin/env bash
# Builds the VST3 and runs the offline VST3 host test (tests/vst3_test.cpp). From the repo root.
set -euo pipefail
cd "$(dirname "$0")/.."
./build_vst3.sh >/dev/null
clang++ -std=c++17 -O1 -g -DMD_VST3_COM ${SAN:-} -o build/vst3/vst3_test tests/vst3_test.cpp -ldl
build/vst3/vst3_test build/vst3/libmetalguy_vst3_test.so
# the Windows DLL: a 64-bit PE with exactly the VST3 exports, no imports (it needs nothing from Windows), no C runtime start-up code
D=build/vst3/MetalGuy.vst3/Contents/x86_64-win/MetalGuy.vst3
llvm-readobj --file-headers "$D" | grep -q "IMAGE_FILE_MACHINE_AMD64" && echo "PASS: DLL is 64-bit x86 Windows" || { echo "FAIL: not AMD64"; exit 1; }
E=$(llvm-readobj --coff-exports "$D" | grep "Name:" | sed 's/ *Name: //' | sort | tr '\n' ' ')
[ "$E" = "ExitDll GetPluginFactory InitDll " ] && echo "PASS: exports $E" || { echo "FAIL: exports $E"; exit 1; }
[ -z "$(llvm-readobj --coff-imports "$D" | grep -i 'Name:')" ] && echo "PASS: DLL imports nothing" || { echo "FAIL: DLL has imports"; exit 1; }
[ -z "$(llvm-objdump -h build/vst3/metalguy_win.obj | grep -i 'CRT')" ] && echo "PASS: no C runtime initialisers" || { echo "FAIL: CRT initialisers"; exit 1; }
