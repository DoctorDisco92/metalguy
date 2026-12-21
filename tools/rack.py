"""Layout of the FX RACK page: six full-width rack units, top to bottom in signal order. Shared by gen_skin.py (artwork) and gen_ui.py (controls)."""
import pedals as PD

UX, UW = 30, 1220                 # unit left edge and width on the 1280 px screen
UH, UGAP, UY0 = 84, 3, 8          # unit height, gap, y of the first unit
TITLE_W = 134                     # coloured title block inside the unit
CELL_W = 82                       # knob cell: 48 px knob, label above, value below
KNOB_Y, KNOB = 12, 48             # knob top and size relative to the unit
SW3, SW2, SWH, SWY = 46, 64, 30, 21
ON = dict(x=UW - 92, y=22, w=76, h=40)
# Algorithm colours: a mode name and the controls that only act in that mode share a colour (BLOOM: Length, Low End, Feedback;
# HALO: Rhythm, Rate, Depth, Saturate; CRYSTAL: Interval, Slice, Blend, Smear; the rest are shared)
BLOOM_RGB = (70, 220, 235)
HALO_RGB, CRYSTAL_RGB = (255, 150, 70), (150, 205, 255)
KEY_RGB = {'RTIME': BLOOM_RGB, 'RFRZ': BLOOM_RGB, 'RBFB': BLOOM_RGB,
           'HRHY': HALO_RGB, 'HRATE': HALO_RGB, 'HALO': HALO_RGB, 'HSAT': HALO_RGB,
           'CINT': CRYSTAL_RGB, 'CSLICE': CRYSTAL_RGB, 'CBLEND': CRYSTAL_RGB, 'CSMEAR': CRYSTAL_RGB}
MODE_RGB = {'rbloom': BLOOM_RGB, 'dhalo': HALO_RGB, 'dcrystal': CRYSTAL_RGB, 'ssh': CRYSTAL_RGB, 'smd': CRYSTAL_RGB, 'slg': CRYSTAL_RGB,
            'hq': HALO_RGB, 'hd': HALO_RGB, 'hh': HALO_RGB, 'hb': HALO_RGB, 'ht': HALO_RGB}
GAP, SEC = 6, 18                  # gap between items, extra gap at a section break

K = lambda label, key, w=None: ('k', label, key, w)
T = lambda label, key, w: ('t', label, key, w)
S = lambda label, key, opts, cap=True: ('s', label, key, opts, cap)
SEP = ('sep',)
UNITS = [
    dict(id='comp', title='COMP', theme='orange', foot='COMPON', items=[K('MIX', 'COMP')]),
    dict(id='oct', title='OCTAVER', theme='purple', foot='OCT',
         items=[S('MODE', 'OMODE', ('poly', 'orange'), False), K('DRY', 'ODIR'), K('DOWN', 'OCT1'), K('UP', 'OCTUP'), SEP,
                K('DIST', 'ORDIST'), K('TONE', 'ORTONE'), K('LEVEL', 'ORLVL'), K('GATE', 'ORGATE')]),
    dict(id='boost', title='BOOST', theme='green', foot='BOOST',
         items=[K('DRIVE', 'FDRIVE'), K('TONE', 'FTONE'), K('LEVEL', 'FLEVEL'), K('MID', 'FMID'), SEP,
                S('MID ENHANCE', 'FMIDPOS', ('pre', 'off', 'post')), S('LOW', 'FLOWB', ('classic', 'lowb')),
                S('VOLTAGE', 'FVOLT', ('v9', 'v18')), S('GATE', 'FGATE', ('gof', 'glow', 'ghigh'))]),
    dict(id='chorus', title='CHORUS', theme='teal', foot='RAD', items=[K('RATE', 'RADRATE'), K('DEPTH', 'RADDEPTH'), K('MIX', 'RADMIX')]),
    dict(id='time', title='TIME', theme='blue', foot='DLY',
         items=[S('MODE', 'DMODE', ('dhalo', 'dcrystal'), False),
                K('TIME', 'DTIME', 66), K('LEVEL', 'DMIX', 66), K('FDBK', 'DFB', 66), K('RATE', 'HRATE', 66), K('DEPTH', 'HALO', 66), SEP,
                K('HPF', 'HHP', 66), K('SATURATE', 'HSAT', 66), K('TONE', 'HTONE', 66), SEP, K('BPM', 'DBPM', 66)]),
    dict(id='rhythm', title='RHYTHM', theme='blue', foot=None,
         items=[S('RHYTHM', 'HRHY', ('hq', 'hd', 'hh', 'hb', 'ht')), S('SYNC', 'DSYNC', ('yfree', 'yhost', 'yman')), SEP,
                K('INTERVAL', 'CINT', 66), S('SLICE', 'CSLICE', ('ssh', 'smd', 'slg')), K('BLEND', 'CBLEND', 66), K('SMEAR', 'CSMEAR', 66)]),
    dict(id='space', title='SPACE', theme='black', foot='REV',
         items=[S('MODE', 'RMODE', ('rnoct', 'rplate', 'rbloom'), False),
                K('TONE', 'RTONE', 70), K('LEVEL', 'RMIX', 70), K('DECAY', 'RDECAY', 70), K('MOD', 'RMOD', 70), K('PRE-DLY', 'RPRE', 70), K('HPF', 'RHPF', 70), SEP,
                K('LENGTH', 'RTIME', 70), K('LOW END', 'RFRZ', 70), K('FDBK', 'RBFB', 70)]),
]


def layout():
    """Give every unit its absolute geometry: {id: dict(x, y, items=[dict(kind, ..., x, w)])} (x relative to the unit)."""
    out = []
    for n, u in enumerate(UNITS):
        x = TITLE_W + 22; items = []
        for it in u['items']:
            if it[0] == 'sep': x += SEC - GAP; items.append(dict(kind='sep', x=x - SEC // 2 + 2)); continue
            if it[0] == 'k':
                cw = it[3] or CELL_W
                items.append(dict(kind='k', label=it[1], key=it[2], x=x, w=cw)); x += cw + GAP
            elif it[0] == 't':
                items.append(dict(kind='t', label=it[1], key=it[2], x=x, w=it[3])); x += it[3] + GAP
            else:
                w1 = SW3 if len(it[3]) >= 3 else SW2; w = w1 * len(it[3]) + 2 * (len(it[3]) - 1)
                items.append(dict(kind='s', label=it[1], key=it[2], opts=it[3], cap=it[4], x=x, w=w, w1=w1)); x += w + GAP
        assert x < ON['x'] - 4, (u['id'], x)
        out.append(dict(u, x=UX, y=UY0 + n * (UH + UGAP), items=items))
    return out
