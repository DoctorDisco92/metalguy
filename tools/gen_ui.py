#!/usr/bin/env python3
"""Writes TUI.json and Q-Links.json for the MetalGuy MPC screen skin.
Usage: gen_ui.py <output dir>     (images come from gen_skin.py)"""
import copy, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from params import P
import pedals as PD
import rack as RK
import head as HD

HERE = os.path.dirname(os.path.abspath(__file__))
COLX = [23, 343, 663, 983]
ROWY = [45, 196, 346, 496]


def bounds(x, y, w, h, hw=False, show='Hide', vis='Always'):
    return {"version": 1, "acceptsHWFocus": "Yes" if hw else "No", "showWhenDataModelInvalid": show,
            "whenVisible": vis, "boundsType": "Absolute", "bounds": f"{x} {y} {w} {h}"}


def comp(name, ctype, data, rect, remap=None, hw=False, show='Hide'):
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": ctype, "data": data},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": f"Parameter {remap}"}] if remap is not None else []},
            "bounds": bounds(*rect, hw=hw, show=show)}


def image(name, file, rect):
    return comp(name, 'Image', {"version": 2, "imageType": "Regular", "colour": "0", "image": file}, rect, show='Show')


def button(name, stem, rect, param, idx=1, n=1, on=None, off=None, hw=True):
    return comp(name, 'Button', {"version": 2, "onImage": on or f"{stem}_on.png", "offImage": off or f"{stem}_off.png",
                                  "buttonId": idx, "numButtonsInGroup": n, "handleName": "Data",
                                  "gestureBehaviour": "Instant"}, rect, remap=param, hw=hw)


def knob(name, param, col, row):
    return comp(name, 'knobWithFocus', {"version": 1, "handleName": "Data"}, (COLX[col], ROWY[row], 278, 107), remap=param, hw=True)


def header(name, text, w=900):
    return comp(name, 'Label', {"version": 1, "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "SemiBold", "height": 20.0},
                                                          "colour": "ff8a8078", "justification": "left verticallyCentred", "case": "Upper Case"},
                                "type": "Text", "handleName": "Invalid", "text": text}, (40, 2, w, 28), show='Show')


def value_label(name, param, rect, size, style, colour):
    return comp(name, 'Label', {"version": 1, "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": style, "height": size},
                                                          "colour": colour, "justification": "horizontallyCentred verticallyCentred", "case": "Original"},
                                "type": "Value", "handleName": "Data"}, rect, remap=param, show='Show')


def toggle(name, stem, param, col, row):
    return button(name, f"tog_{stem}", (COLX[col] + 29, ROWY[row] + 22, 220, 64), param)


def page(components, bg='ff131211'):
    return {"version": 2, "actions": [],
            "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": bg, "image": ""}, "unfocussed": {"version": 1, "colour": bg, "image": ""}},
            "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": components}


QCOLS = ["10 35 320 557", "322 35 320 557", "634 35 320 557", "946 35 325 557"]


def tab(name, idx, comps, qb=None, sub=0):
    return {"version": 1, "tabName": name, "fnKeyIndex": idx, "fnKeySubIndex": sub,
            "componentDefinition": page(comps), "qlinkBoundsData": qb if qb is not None else []}


# Five-column grid for the two control pages. Only three tabs are used: on a
# Key 37 the fourth tab does not open, so everything has to fit in the first three.
CW, CH = 256, 118


def bank(col, row, n):
    """Q-Link outline around n knobs in one row."""
    return f"{col * CW + 2} {34 + row * CH + 2} {n * CW - 4} 105"


TONE_BANKS = [bank(1, 0, 4), bank(1, 1, 4), bank(1, 3, 4), bank(1, 4, 4)]
PEDAL_BANKS = [bank(1, 0, 4), bank(2, 2, 3), bank(1, 3, 1), bank(1, 4, 4)]


def cell(col, row):
    return col * CW, 34 + row * CH


def cknob(name, param, col, row):
    x, y = cell(col, row)
    return comp(name, 'knobCompact', {"version": 1, "handleName": "Data"}, (x, y, CW, 107), remap=param, hw=True)


def ctoggle(name, stem, param, col, row):
    x, y = cell(col, row)
    return button(name, f"tog_{stem}", (x + 18, y + 22, 220, 64), param)


def caption(name, text, col, row):
    x, y = cell(col, row)
    return comp(name, 'Label', {"version": 1, "textStyle": {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": "SemiBold", "height": 19.0},
                                                          "colour": "ff8a8078", "justification": "horizontallyCentred verticallyCentred", "case": "Upper Case"},
                                "type": "Text", "handleName": "Invalid", "text": text}, (x + 8, y + 4, CW - 16, 26), show='Show')


def switch(name, col, row, param, opts):
    """Radio group of stamped segments (a 3-way or 2-way switch) under a caption."""
    x, y = cell(col, row)
    w = 78 if len(opts) == 3 else 118; gap = 3 if len(opts) == 3 else 4
    return [button(f"{name} {o}", f"sw_{o}", (x + 9 + i * (w + gap), y + 38, w, 64), param, i, len(opts)) for i, o in enumerate(opts)]


def _knob_def(defs, key, cw, ch, knob, value, vsize):
    """knobWithFocus with the parameter name label replaced by a small value read-out under the knob (names are baked into the art)."""
    lst = defs['localComponentDefinitions']
    d = copy.deepcopy(next(e for e in lst if e['key'] == 'knobWithFocus'))
    d['key'] = key
    for c in d['value']['componentsData']:
        n = c['componentData']['name']
        c['bounds']['bounds'] = {'focus': f'0 0 {cw} {ch}', 'knob': knob, 'name': value}[n]
        if n == 'name':
            c['componentData']['data']['type'] = 'Value'
            c['componentData']['data']['textStyle']['font']['height'] = vsize
            c['componentData']['data']['textStyle']['justification'] = 'horizontallyCentred verticallyCentred'
            c['componentData']['data']['textStyle']['case'] = 'Original'
    lst.append(d)


def compact_def(defs):
    _knob_def(defs, 'knobPedal', PD.CELL_W, 112, '15 0 80 80', '0 84 110 26', 17.0)
    _knob_def(defs, 'knobRack', RK.CELL_W, 72, '17 0 48 48', '0 52 82 20', 14.0)
    _knob_def(defs, 'knobRackS', 70, 72, '11 0 48 48', '0 52 70 20', 13.0)
    _knob_def(defs, 'knobRackT', 66, 72, '9 0 48 48', '0 52 66 20', 13.0)
    _knob_def(defs, 'knobVibe', 140, 52, '4 2 48 48', '58 10 80 32', 22.0)
    _knob_def(defs, 'knobHead', HD.CELL_W, HD.CELL_H, '14 0 84 84', '22 104 68 22', 14.0)
    return defs


def head_page():
    comps = [image('bg', 'headbg.png', (0, 0, 1280, 628))]
    for i, (key, _t, x, y, w, h, _c, _f) in enumerate(HD.CHANNEL):
        comps.append(button(f"tone {key}", f"hd_{key}", (x, y, w, h), P['TONE'], 1 if key == 'clean' else 0, 2))
    for i, (key, _t, pa) in enumerate(HD.SWITCHES):
        comps.append(button(f"switch {key}", f"hd_{key}", HD.switch_rect(i), P[pa]))
    for i, (key, _t, x, _c) in enumerate(HD.AGG):
        comps.append(button(f"agg {key}", f"hd_ag{key}", (x, HD.AGG_Y, HD.AGG_W, HD.AGG_H), P['AGG'], i, 4))
    pos = {}
    for (lab, key), cx in zip(HD.KNOBS, HD.KNOB_CX):
        comps.append(comp(f"amp {lab.lower()}", 'knobHead', {"version": 1, "handleName": "Data"},
                          (cx - HD.CELL_W // 2, HD.KNOB_CY - 42, HD.CELL_W, HD.CELL_H), remap=P[key], hw=True))
        pos[key] = cx
    return comps, pos


def head_banks():
    """Two Q-Link outlines: the left four and the right four knobs."""
    out = []
    for i in (0, 4):
        x1, x2 = HD.KNOB_CX[i] - HD.CELL_W // 2, HD.KNOB_CX[i + 3] + HD.CELL_W // 2
        out.append(f"{x1} {HD.KNOB_CY - 46} {x2 - x1} {HD.CELL_H + 4}")
    return out


def rack_page():
    comps = [image('bg', 'rackbg.png', (0, 0, 1280, 628))]
    pos = {}
    for u in RK.layout():
        comps.append(image(f"unit {u['id']}", f"rack_{u['id']}.png", (u['x'], u['y'], RK.UW, RK.UH)))
        for it in u['items']:
            if it['kind'] == 'k':
                comps.append(comp(f"{u['id']} {it['label'].lower()}", {RK.CELL_W: 'knobRack', 70: 'knobRackS', 66: 'knobRackT'}[it['w']], {"version": 1, "handleName": "Data"},
                                  (u['x'] + it['x'], u['y'] + RK.KNOB_Y, it['w'], 72), remap=P[it['key']], hw=True))
                pos[it['key']] = (u['x'] + it['x'], u['y'], it['w'])
            elif it['kind'] == 't':
                comps.append(button(f"{u['id']} {it['label'].lower()}", 'rs_frz', (u['x'] + it['x'], u['y'] + RK.SWY, it['w'], RK.SWH), P[it['key']]))
            elif it['kind'] == 's':
                n = len(it['opts'])
                for i, o in enumerate(it['opts']):
                    comps.append(button(f"{u['id']} {it['label'].lower()} {o}", f'rs_{o}', (u['x'] + it['x'] + i * (it['w1'] + 2), u['y'] + RK.SWY, it['w1'], RK.SWH), P[it['key']], i, n))
        on = RK.ON
        if u['foot']: comps.append(button(f"{u['id']} on-off", 'rack_on', (u['x'] + on['x'], u['y'] + on['y'], on['w'], on['h']), P[u['foot']]))
    return comps, pos


def rack_banks(pos, banks):
    """Q-Link outline per bank: the rectangle around the knobs of that bank's parameters."""
    out = []
    for names in banks:
        pts = [pos[P_] for P_ in names]
        x1 = min(p[0] for p in pts); x2 = max(p[0] + p[2] for p in pts)
        y1 = min(p[1] for p in pts); y2 = max(p[1] for p in pts) + RK.UH
        out.append(f"{x1 - 2} {y1 + 2} {x2 - x1 + 4} {y2 - y1 - 4}")
    return out


def pedal_page(keys):
    comps = [image('bg', 'dark.png', (0, 0, 1280, 628))]
    banks = []
    for key in keys:
        sp = PD.PEDALS[key]; x0, y0 = sp['x'], PD.PY
        comps.append(image(f'pedal {key}', f'pedal_{key}.png', (x0, y0, sp['w'], PD.PH)))
        for k in sp['knobs']:
            comps.append(comp(f"{key} {k['label'].lower()}", 'knobPedal', {"version": 1, "handleName": "Data"},
                              (x0 + k['cx'] - PD.CELL_W // 2, y0 + k['ky'], PD.CELL_W, 112), remap=P[k['key']], hw=True))
        for s_ in sp['switches']:
            n = len(s_['opts']); w = PD.SW3 if n == 3 else PD.SW2
            for i, o in enumerate(s_['opts']):
                comps.append(button(f"{key} {s_['label'].lower()} {o}", f'ps_{o}', (x0 + s_['x'] + i * (w + 2), y0 + s_['y'], w, PD.SWH), P[s_['key']], i, n))
        comps.append(button(f"{key} on-off", 'pfoot', (x0 + sp['w'] // 2 - PD.FOOT_W // 2, y0 + PD.FOOT_TOP, PD.FOOT_W, PD.FOOT_H), P[sp['foot']]))
    return comps


def pedal_banks(keys):
    """One Q-Link outline per row of knobs (the first row of the octaver's two, both rows of Space, ...)."""
    out = []
    for key in keys:
        sp = PD.PEDALS[key]; rows = {}
        for k in sp['knobs']: rows.setdefault(k['ky'], []).append(k)
        if key in ('time', 'chorus'):
            ks = sp['knobs']
            rows = {0: ks}
        for ky, ks in sorted(rows.items()):
            xs = [k['cx'] for k in ks]
            kys = [k['ky'] for k in ks]
            x1, x2 = sp['x'] + min(xs) - PD.CELL_W // 2, sp['x'] + max(xs) + PD.CELL_W // 2
            y1, y2 = PD.PY + min(kys) - 30, PD.PY + max(kys) + 114
            out.append(f"{x1} {y1} {x2 - x1} {y2 - y1}")
    return out


# Q-Link banks of the AMP HEAD tab (left four and right four knobs) and of the FX RACK tab (max 4 per tab)
HEAD_BANKS = [['INGAIN', 'GTHR', 'DRIVE', 'BASS'], ['MID', 'TREB', 'VOL', 'HIZAMT']]
RACK_BANKS = [['FDRIVE', 'FTONE', 'FLEVEL', 'FMID'], ['DTIME', 'DMIX', 'DFB', 'HALO'], ['RTONE', 'RMIX', 'RDECAY', 'RMOD'], ['RADRATE', 'RADDEPTH', 'RADMIX']]


def build():
    # ---- AMP (the pedal face, with the animated character in the middle)
    amp = [image('panel', 'panel.png', (0, 0, 1280, 628))]
    for i, n in enumerate(('dirty', 'clean')):
        amp.append(button(f"tone {n}", f"tone_{n}", (48, 22 + 78 * i, 300, 64), P['TONE'], i, 2))
    amp.append(button('cut', 'tog_cut', (88, 22 + 78 * 2, 220, 64), P['CUT']))
    amp.append(button('boost', 'tog_boost', (88, 22 + 78 * 3, 220, 64), P['BOOST']))
    for i, (n, pa) in enumerate((('chorus', 'RAD'), ('time', 'DLY'), ('space', 'REV'), ('vibe', 'VIBE'))):
        amp.append(button(f"top {n}", f"top_{n}", (1042, 22 + 78 * i, 200, 64), P[pa]))
    amp.append(comp('vibe tone', 'knobVibe', {"version": 1, "handleName": "Data"}, (1050, 328, 140, 52), remap=P['VTONE'], hw=True))
    amp.append(button('foot clean', 'foot_clean', (110, 412, 170, 170), P['TONE'], 1, 2))
    amp.append(button('foot dirty', 'foot_dirty', (1000, 412, 170, 170), P['TONE'], 0, 2))
    # The window in the middle: a bezel, then the static pose of the selected amp (follows the Tone parameter, which the player
    # sets), then the animation frames on top (the plugin steps the Animation parameter, 0 = blank so only the pose shows).
    amp.append(image('screen frame', 'screen_bg.png', (370, 24, 650, 296)))
    fx, fy, fw, fh = 380, 34, 630, 276
    for i, n in enumerate(('dirty', 'clean')):
        amp.append(button(f"pose {n}", f"fig_{n}", (fx, fy, fw, fh), P['TONE'], i, 2, on=f"fig_{n}_0.png", off='anim_blank.png', hw=False))
    for amp_name, first, count in (('dirty', 1, 8), ('clean', 9, 6)):
        for k in range(count):
            amp.append(button(f"frame {amp_name[0]}{k}", '', (fx, fy, fw, fh), P['FRAME'], first + k, 15,
                              on=f"fig_{amp_name}_{k}.png", off='anim_blank.png', hw=False))

    head, _ = head_page()
    rack, rpos = rack_page()

    defs = compact_def(json.load(open(os.path.join(HERE, 'ui_defs.json'))))
    repl = []   # every read-out (note, cents, ...) is plain parameter text from the plugin
    tabs = [tab('AMP', 0, amp, ['1046 324 148 60']), tab('AMP HEAD', 1, head, head_banks()), tab('FX RACK', 2, rack, rack_banks(rpos, RACK_BANKS))]
    return {"pageData": {"version": 1, "componentDefinitions": defs, "replacementStrings": repl,
                         "info": {"version": 1, "type": "CompleteDescription"}, "tabs": tabs}}


def qlinks():
    def row(tab_i, names):
        q = {f"Q-Link {i}": -1 for i in range(1, 17)}
        for i, n in enumerate(names, 1): q[f"Q-Link {i}"] = P[n]
        return {"Tab": tab_i, "SubTab": 1, "Bank Direction": "Column", "Q-Links": q}
    def bank_row(tab_i, banks):
        r = row(tab_i, [])
        for b, names in enumerate(banks):
            for i, n in enumerate(names): r["Q-Links"][f"Q-Link {b * 4 + i + 1}"] = P[n]
        return r
    screen = [row(1, ['VTONE']),
              bank_row(2, HEAD_BANKS),
              bank_row(3, RACK_BANKS)]
    prog = ['DRIVE', 'BASS', 'TREB', 'VOL', 'RADMIX', 'RADRATE', 'DTIME', 'DMIX',
            'RMIX', 'RDECAY', 'FLEVEL', 'OCT1', 'OCTUP', 'ODIR', 'COMP', 'INGAIN']
    return {"version": 4, "info": {"version": 1, "type": "CompleteDescription"},
            "Screen Mode Q-Links": {"version": 4, "map": screen},
            "Program Mode Q-Links": {f"Q-Link {i}": P[n] for i, n in enumerate(prog, 1)}}


if __name__ == '__main__':
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    json.dump(build(), open(os.path.join(out, 'TUI.json'), 'w'), indent=1)
    json.dump(qlinks(), open(os.path.join(out, 'Q-Links.json'), 'w'), indent=1)
    print('TUI.json and Q-Links.json written')
