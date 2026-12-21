#!/usr/bin/env python3
"""Builds release/MetalGuy-<ver>.zip containing the SDK-style plugin folder
'VST2 Plugins/Doctor Disco - VST - MetalGuy/'.  Run ./build.sh first."""
import json, os, shutil, subprocess, sys, zipfile, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from params import P
VER = '2.2.0'
NAME = 'Doctor Disco - VST - MetalGuy'


def main():
    stage = tempfile.mkdtemp()
    top = os.path.join(stage, 'VST2 Plugins', NAME)
    os.makedirs(os.path.join(top, 'VST')); skin = os.path.join(top, 'Plugin Skins'); os.makedirs(skin)
    for a in ('arm32', 'arm64'):
        shutil.copy(os.path.join(ROOT, 'build', f'metalguy-{a}.so'), os.path.join(top, 'VST'))
    subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'gen_skin.py'), skin])
    subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'gen_ui.py'), skin])
    os.rename(os.path.join(skin, 'Q-Links.json'), os.path.join(top, 'Q-Links.json'))
    meta = {"name": "MetalGuy", "manufacturer": "Doctor Disco", "version": VER, "format": "vst2", "kind": "effect",
            "uid": "DdMg", "numInputs": 2, "numOutputs": 2, "category": "Effect", "shortName": "MetalGuy",
            "knobs": [{"parameter": P['FDRIVE'], "label": "Boost Drive"}, {"parameter": P['FLEVEL'], "label": "Boost Level"}, {"parameter": P['COMP'], "label": "Comp Mix"}],
            "shiftKnobs": [{"parameter": P['DTIME'], "label": "Time Delay"}, {"parameter": P['RMIX'], "label": "Space Level"}, {"parameter": P['TONE'], "label": "Tone"}],
            "file32": "VST/metalguy-arm32.so", "file64": "VST/metalguy-arm64.so",
            "description": "MetalGuy: Rockman X100 style insert processor. Chain: Hi-Z > gate > compressor > octaver (poly, or Angry Orange style distortion) > Fluff Drive style pedal > amp (DIRTY with CUT switch, or CLEAN) > cab > RAD chorus > Time delay (Halo with 5 rhythms and tempo sync, or Crystal) > Space reverb (Nocturne, Plate, Bloom) > Vibe radio/vinyl, with an animated character on the AMP page and amp-head and FX rack pages.",
            "author": "Doctor Disco", "url": "https://github.com/DoctorDisco92/metalguy", "license": "MIT"}
    json.dump(meta, open(os.path.join(top, 'plugin.json'), 'w'), indent=2)
    open(os.path.join(top, 'version.xml'), 'w').write(
        "<?xml version='1.0' encoding='utf-8'?>\n<plugincontent version=\"1.0\">\n"
        "\t<identifier>doctordisco.vst.metalguy</identifier>\n\t<version>%s.0</version>\n</plugincontent>\n" % VER)
    out = os.path.join(ROOT, 'release'); os.makedirs(out, exist_ok=True)
    zp = os.path.join(out, f'MetalGuy-{VER}.zip')
    with zipfile.ZipFile(zp, 'w', zipfile.ZIP_DEFLATED) as z:
        for d, _, fs in os.walk(stage):
            for f in sorted(fs):
                full = os.path.join(d, f); z.write(full, os.path.relpath(full, stage))
    # open-mpc 'SDK zip': exactly one '<Maker> - VST - <Name>' folder at the top level
    sz = os.path.join(out, f'MetalGuy-{VER}-mpc-sdk.zip')
    with zipfile.ZipFile(sz, 'w', zipfile.ZIP_DEFLATED) as z:
        for d, _, fs in os.walk(top):
            for f in sorted(fs):
                full = os.path.join(d, f); z.write(full, os.path.join(NAME, os.path.relpath(full, top)))
    shutil.rmtree(stage); print('wrote', zp, sz)


main()
