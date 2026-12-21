"""Layout of the AMP HEAD page (gold faceplate amp head): amp knobs, channel and effect-bypass lamp buttons, Aggression.
Shared by gen_skin.py (artwork) and gen_ui.py (controls). Coordinates are on the 1280 x 628 screen."""

KNOB_CX = [130 + i * 140 for i in range(8)]
KNOB_CY = 330
CELL_W, CELL_H = 112, 128            # knob cell: 84 px knob, value read-out below (plate under it in the art)
KNOBS = (('IN GAIN', 'INGAIN'), ('GATE THR', 'GTHR'), ('DRIVE', 'DRIVE'), ('BASS', 'BASS'),
         ('MID', 'MID'), ('TREBLE', 'TREB'), ('VOLUME', 'VOL'), ('HI-Z AMT', 'HIZAMT'))

# lamp buttons: key, text, parameter, x, y, w, h, lamp colour, font size
RED, BLUE, GREEN, GREY = (255, 40, 50), (70, 140, 255), (60, 230, 100), (205, 205, 212)
CHANNEL = [('clean', 'CLEAN', 560, 134, 200, 56, BLUE, 24), ('dirty', 'DIRTY', 780, 134, 200, 56, RED, 24)]
SWITCH_Y = 454
SWITCHES = [('amp', 'AMP', 'AMP'), ('cab', 'CAB', 'CAB'), ('gate', 'GATE', 'GATE'), ('hiz', 'HI-Z', 'HIZ'), ('cut', 'CUT', 'CUT'), ('boost', 'BOOST', 'BOOST')]
SW_W, SW_H = 140, 40
AGG_Y = 472
AGG = [('off', 'OFF', 550, GREY), ('green', 'GREEN', 718, GREEN), ('blue', 'BLUE', 886, BLUE), ('red', 'RED', 1054, RED)]
AGG_W, AGG_H = 158, 52


def switch_rect(i):
    return 70 + (i % 3) * 150, SWITCH_Y + (i // 3) * 46, SW_W, SW_H
