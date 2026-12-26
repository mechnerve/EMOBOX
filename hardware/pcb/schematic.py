#!/usr/bin/python3
# Draw a net-label schematic (PDF, one page per block) straight from emobox_board.py,
# so the drawing can never disagree with the board.
import importlib, os, sys, re
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from matplotlib.patches import FancyBboxPatch

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
B = importlib.import_module('emobox_board')

def kicad_pin_names(lib, name):
    s = open(f'/usr/share/kicad/symbols/{lib}.kicad_sym').read()
    i = s.find(f'(symbol "{name}"'); j = s.find('\n  (symbol "', i + 10)
    return {m.group(2): m.group(1) for m in re.finditer(r'\(name "([^"]*)".*?\(number "([^"]*)"', s[i:j], re.S)}

NAMES = {
    'U1': kicad_pin_names('RF_Module', 'ESP32-S3-WROOM-1'),
    'U2': kicad_pin_names('Regulator_Switching', 'TPS61089'),
    'U3': kicad_pin_names('Regulator_Switching', 'TPS63001'),
    'U8': kicad_pin_names('Audio', 'MAX98357A'),
    'U9': kicad_pin_names('Sensor_Motion', 'LSM6DS3'),
    'U10': kicad_pin_names('Sensor_Audio', 'ICS-43434'),
    'D1': kicad_pin_names('LED', 'WS2812B-2020'),
    'U4': {'1': 'TEMP', '2': 'PROG', '3': 'GND', '4': 'VCC', '5': 'BAT', '6': 'STDBY', '7': 'CHRG', '8': 'CE', '9': 'EP'},
    'U5': {'1': 'OD', '2': 'CS', '3': 'OC', '4': 'TD', '5': 'VCC', '6': 'GND'},
    'Q3': {'1': 'D', '2': 'S1', '3': 'S1', '4': 'G1', '5': 'G2', '6': 'S2', '7': 'S2', '8': 'D'},
    'U7': {'1': 'IO1', '2': 'GND', '3': 'IO2', '4': 'IO2', '5': 'VBUS', '6': 'IO1'},
    'Q1': {'1': 'G', '2': 'S', '3': 'D'}, 'Q2': {'1': 'G', '2': 'S', '3': 'D'},
    'D2': {'1': 'K', '2': 'A'}, 'D3': {'1': 'K', '2': 'A'}, 'D4': {'1': 'K', '2': 'A'},
    'SW3': {'1': 'ON', '2': 'COM', '3': 'OFF'},
}
for k in ['U1']:
    NAMES[k] = {n: v.replace('~{', '').replace('}', '') for n, v in NAMES[k].items()}

PAGES = [
    ('1  Brain: ESP32-S3 module, reset and boot', ['U1', 'C1', 'C2', 'R1', 'C3', 'R2', 'SW1', 'SW2']),
    ('2  USB-C, charging and power path', ['J1', 'R3', 'R4', 'U7', 'R5', 'U4', 'R6', 'C4', 'C5', 'D3', 'D4', 'R7', 'R8', 'R9', 'D2', 'Q1']),
    ('3  Battery, protection, power switch, battery level', ['J2', 'U5', 'Q3', 'R10', 'C6', 'R11', 'Q2', 'R12', 'SW3', 'J11', 'R18', 'R19', 'C19']),
    ('4  5 V supply for servos, speaker and LED (TPS61089, up to ~3 A)', ['U2', 'L1', 'C7', 'C8', 'C9', 'C10', 'R13', 'R14', 'R15', 'R16', 'R17', 'C11', 'C12', 'C13', 'C14', 'C15']),
    ('5  3.3 V logic supply (TPS63001 buck-boost)', ['U3', 'L2', 'C16', 'C17', 'C18']),
    ('6  Balance sensor, microphone, speaker amp, RGB LED', ['U9', 'C20', 'C21', 'R20', 'R21', 'U10', 'C22', 'R22', 'U8', 'C23', 'C24', 'R23', 'J5', 'D1', 'R24', 'C25']),
    ('7  Connectors to the robot', ['J3', 'J6', 'J7', 'J8', 'J9', 'J4', 'J10', 'J12']),
]

def color(net):
    if net == 'GND' or net == 'BATN': return '#222222'
    if net in ('VBUS', 'VBAT', 'VSYS', 'VSW', '+5V', '+3V3', 'DW_VCC'): return '#c0392b'
    return '#1f5fa8'

def draw_part(ax, ref, x, y):
    p = B.P[ref]; pads = p['pads']
    nums = sorted(pads, key=lambda n: (len(n), n))
    names = NAMES.get(ref, {})
    big = len(nums) > 3 or ref in NAMES
    if not big:  # two/three-pin passive: compact horizontal symbol
        w = 1.5
        ax.add_patch(FancyBboxPatch((x - w / 2, y - 0.28), w, 0.56, boxstyle='round,pad=0.02', fc='#f6f6f6', ec='#555', lw=0.8))
        ax.text(x, y + 0.02, f'{ref}  {p["value"]}', ha='center', va='center', fontsize=6.2)
        for k, n in enumerate(nums[:3]):
            side = -1 if k == 0 else 1
            yy = y if k < 2 else y - 0.55
            xe = x + side * (w / 2)
            ax.plot([xe, xe + side * 0.35], [yy, yy], color='#555', lw=0.8)
            ax.text(xe + side * 0.4, yy, pads[n], ha='right' if side < 0 else 'left', va='center', fontsize=6, color=color(pads[n]), weight='bold')
        return 1.2
    left = [n for i, n in enumerate(nums) if i < (len(nums) + 1) // 2]
    right = [n for n in nums if n not in left]
    h = max(len(left), len(right)) * 0.36 + 0.6; w = 3.4
    ax.add_patch(FancyBboxPatch((x - w / 2, y - h), w, h, boxstyle='round,pad=0.03', fc='#eef4fb', ec='#335', lw=1.0))
    ax.text(x, y + 0.18, f'{ref}  {p["value"]}', ha='center', va='bottom', fontsize=7.5, weight='bold')
    if p['lcsc']: ax.text(x, y - h - 0.12, p['lcsc'], ha='center', va='top', fontsize=5.5, color='#777')
    for side, col in ((-1, left), (1, right)):
        for i, n in enumerate(col):
            yy = y - 0.45 - i * 0.36
            xe = x + side * w / 2
            ax.plot([xe, xe + side * 0.4], [yy, yy], color='#335', lw=0.8)
            ax.text(xe - side * 0.08, yy, f'{names.get(n, "")} {n}' if side < 0 else f'{n} {names.get(n, "")}',
                    ha='right' if side > 0 else 'left', va='center', fontsize=5.6)
            net = pads.get(n)
            if net:
                ax.text(xe + side * 0.48, yy, net, ha='left' if side > 0 else 'right', va='center', fontsize=6, color=color(net), weight='bold')
            else:
                ax.text(xe + side * 0.48, yy, 'x', ha='left' if side > 0 else 'right', va='center', fontsize=6, color='#999')
    return h + 0.8

out = os.path.join(HERE, 'out', 'EMOBOX_mainboard_revA_schematic.pdf')
with PdfPages(out) as pdf:
    # cover page: the GPIO map
    fig = plt.figure(figsize=(11.69, 8.27)); ax = fig.add_axes([0, 0, 1, 1]); ax.axis('off')
    ax.text(0.05, 0.93, 'EMOBOX main board  rev A', fontsize=22, weight='bold')
    ax.text(0.05, 0.885, 'ESP32-S3-WROOM-1-N16R8 · 70 x 52 mm · 4 layers · drawn from the same file as the PCB', fontsize=10, color='#555')
    ax.text(0.05, 0.82, 'What each pin of the ESP32-S3 does', fontsize=13, weight='bold')
    for i, (pin, what) in enumerate(B.GPIO_TABLE):
        ax.text(0.07, 0.78 - i * 0.035, pin, fontsize=10, family='monospace', weight='bold')
        ax.text(0.25, 0.78 - i * 0.035, what, fontsize=10)
    ax.text(0.62, 0.82, 'Power', fontsize=13, weight='bold')
    pw = ['USB-C 5 V  ->  TP4056 charger (1 A)  ->  18650 cell',
          'cell  ->  DW01A + 8205A protection (over/under-voltage, short)',
          'USB or cell  ->  power path (SS34 + AO3401A)  ->  VSYS',
          'VSYS  ->  power switch (AO3401A, slide switch or external)  ->  VSW',
          'VSW  ->  TPS61089 boost  ->  +5 V, ~3 A: servos, speaker, LED',
          'VSW  ->  TPS63001 buck-boost  ->  +3.3 V: ESP32, display, sensors',
          'Charges with the robot switched off.',
          'Red LED = charging, green = full.']
    for i, t in enumerate(pw): ax.text(0.62, 0.78 - i * 0.035, t, fontsize=9.5)
    ax.text(0.62, 0.45, 'Net colours on the next pages:', fontsize=9.5)
    ax.text(0.62, 0.42, 'red = power   black = ground   blue = signal   x = not connected', fontsize=9.5)
    pdf.savefig(fig); plt.close(fig)
    for title, refs in PAGES:
        fig = plt.figure(figsize=(11.69, 8.27)); ax = fig.add_axes([0.01, 0.01, 0.98, 0.92]); ax.axis('off')
        fig.text(0.02, 0.955, title, fontsize=14, weight='bold')
        ax.set_xlim(0, 25); ax.set_ylim(-15.5, 0)
        cols = [1.5 + 4.4 * k for k in range(7)] if len(refs) > 6 else [3.5 + 7.0 * k for k in range(4)]
        big = [r for r in refs if len(B.P[r]['pads']) > 3 or r in NAMES]
        small = [r for r in refs if r not in big]
        x0, y = 3.5, -0.6
        colx = [2.9, 9.3, 15.6, 21.9]; ci = 0; ys = [-0.6] * 4
        for r in big:
            ci = min(range(4), key=lambda k: -ys[k])
            used = draw_part(ax, r, colx[ci], ys[ci]); ys[ci] -= used
        for r in small:
            ci = min(range(4), key=lambda k: -ys[k])
            used = draw_part(ax, r, colx[ci], ys[ci]); ys[ci] -= used
        pdf.savefig(fig); plt.close(fig)
print('schematic ->', out)
