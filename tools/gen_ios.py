#!/usr/bin/env python3
"""Writes the iPad app's screen description (layout.json) and skin pictures from the same generators as the MPC skin, so the
app and the MPC screen never drift apart. Usage: gen_ios.py [resources dir]   (default ios/MetalGuy/Resources)"""
import json, os, re, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gen_ui, pedals as PD, rack as RK, head as HD
from params import P

# Where the dial and the read-out sit inside each knob component (the same numbers gen_ui.compact_def gives the MPC)
KNOBS = {
    'knobPedal': ((15, 0, 80, 80), (0, 84, 110, 26), 17.0),
    'knobRack': ((17, 0, 48, 48), (0, 52, 82, 20), 14.0),
    'knobRackS': ((11, 0, 48, 48), (0, 52, 70, 20), 13.0),
    'knobRackT': ((9, 0, 48, 48), (0, 52, 66, 20), 13.0),
    'knobVibe': ((4, 2, 48, 48), (58, 10, 80, 32), 22.0),
    'knobHead': ((14, 0, 84, 84), (22, 104, 68, 22), 14.0),
}


def convert(c):
    cd = c['componentData']; t = cd['type']; d = cd['data']
    x, y, w, h = [float(v) for v in c['bounds']['bounds'].split()]
    m = c['handle remapping']['map']
    p = int(m[0]['value'].split()[-1]) if m else -1
    o = {'x': x, 'y': y, 'w': w, 'h': h}
    if t == 'Image':
        o.update(t='img', f=d['image']); return o
    if t == 'Button':
        o.update(t='btn', on=d['onImage'], off=d['offImage'], p=p, id=d['buttonId'], n=d['numButtonsInGroup'],
                 touch=c['bounds']['acceptsHWFocus'] == 'Yes'); return o
    if t in KNOBS:
        dial, val, fs = KNOBS[t]
        o.update(t='knob', p=p, dial=dial, val=val, fs=fs); return o
    return None


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'ios', 'MetalGuy', 'Resources')
    skin = os.path.join(out, 'skin'); os.makedirs(skin, exist_ok=True)
    subprocess.check_call([sys.executable, os.path.join(HERE, 'gen_skin.py'), skin])
    ui = gen_ui.build()['pageData']
    tabs = []
    for tb in ui['tabs']:
        items = [i for i in (convert(c) for c in tb['componentDefinition']['componentsData']) if i]
        tabs.append({'name': tb['tabName'], 'items': items})
    json.dump({'width': 1280, 'height': 628, 'tone': P['TONE'], 'tabs': tabs}, open(os.path.join(out, 'layout.json'), 'w'), separators=(',', ':'))
    missing = {i[k] for tb in tabs for i in tb['items'] for k in ('f', 'on', 'off') if k in i and not os.path.exists(os.path.join(skin, i[k]))}
    if missing: sys.exit('missing pictures: ' + ', '.join(sorted(missing)))
    pngs = [f for f in os.listdir(skin) if f.endswith('.png')]
    print(f'layout.json: {sum(len(t["items"]) for t in tabs)} items on {len(tabs)} pages, {len(pngs)} pictures in {skin}')


if __name__ == '__main__':
    main()
