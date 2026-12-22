#!/usr/bin/env python3
"""Builds the Windows VST3 and writes release/MetalGuy-<ver>-vst3-win64.zip (the .vst3 bundle plus an install note)."""
import os, subprocess, sys, zipfile
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
VER = '2.2.0'
subprocess.run([os.path.join(ROOT, 'build_vst3.sh')], check=True, cwd=ROOT, stdout=subprocess.DEVNULL)
dll = os.path.join(ROOT, 'build/vst3/MetalGuy.vst3/Contents/x86_64-win/MetalGuy.vst3')
note = """MetalGuy %s - VST3 for 64-bit Windows

Install: copy the folder MetalGuy.vst3 (the whole folder) to
    C:\\Program Files\\Common Files\\VST3
then rescan plug-ins in your DAW. It shows up as an effect named MetalGuy (Fx > Distortion).

The sound is the same engine as the MPC version. Tempo sync (Time > Sync HOST) follows your DAW's tempo.
Presets are in the Preset list. Source: https://github.com/DoctorDisco92/metalguy (MIT).
""" % VER
out = os.path.join(ROOT, 'release', 'MetalGuy-%s-vst3-win64.zip' % VER)
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for name, data in (('MetalGuy.vst3/Contents/x86_64-win/MetalGuy.vst3', open(dll, 'rb').read()), ('README.txt', note.encode())):
        zi = zipfile.ZipInfo(name, (2026, 12, 22, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED; zi.external_attr = 0o644 << 16
        z.writestr(zi, data)
print('wrote', out, os.path.getsize(out), 'bytes')
