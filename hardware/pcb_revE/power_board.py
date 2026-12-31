# EMOBOX rev D - POWER board (sits flat in the head where the charger and boost modules were).
# USB-C charging, 18650 protection, power path, power switch, 5 V servo/speaker supply,
# battery voltage divider, the 4 servo plugs and the 14-pin cable to the brain board.
from common import *
NAME = 'EMOBOX_power_revE'
TITLE = 'EMOBOX power board rev E'
BOARD_W, BOARD_H = 56.0, 36.0
P = {}
part, R, C = make(P)

# ---- cable to the brain board (top edge, opening up)
part('J21', ('Connector_JST', 'JST_SH_BM14B-SRSS-TB_1x14-1MP_P1.00mm_Vertical'), 'TO BRAIN (top entry)', 'C20089177', dict(CABLE), (11.0, 3.4, 180))
# ---- servo plugs (G + S from the top), signals come from the brain board's PCA9685 over the cable
for i, (ref, sig) in enumerate([('J6', 'SERVO_HIP_L'), ('J7', 'SERVO_HIP_R'), ('J8', 'SERVO_ANK_L'), ('J9', 'SERVO_ANK_R')]):
    part(ref, HDR(3), ['HIP L', 'HIP R', 'ANKLE L', 'ANKLE R'][i], None, {'1': 'GND', '2': '+5V', '3': sig}, (39.0 + 4 * i, 2.2, 0))

# ---- USB-C (charge + the brain board's USB data, passed through the cable)
part('J1', ('Connector_USB', 'USB_C_Receptacle_HRO_TYPE-C-31-M-12'), 'USB-C', 'C165948',
     {'A4': 'VBUS', 'A9': 'VBUS', 'B4': 'VBUS', 'B9': 'VBUS', 'A1': 'GND', 'A12': 'GND', 'B1': 'GND', 'B12': 'GND',
      'S1': 'GND', 'A5': 'CC1', 'B5': 'CC2', 'A6': 'USB_DP', 'B6': 'USB_DP', 'A7': 'USB_DN', 'B7': 'USB_DN'},
     (13.0, BOARD_H - 3.6, 0))
R('R3', '5.1k', 'CC1', 'GND', (6.6, 27.0, 90))
R('R4', '5.1k', 'CC2', 'GND', (19.6, 28.6, 90))
part('U7', ('Package_TO_SOT_SMD', 'SOT-23-6'), 'USBLC6-2SC6', 'C7519',
     {'1': 'USB_DN', '6': 'USB_DN', '3': 'USB_DP', '4': 'USB_DP', '2': 'GND', '5': 'VBUS'}, (13.0, 24.4, 0))
R('R5', '100k', 'VBUS', 'GND', (8.6, 22.0, 0))

# ---- battery + protection (DW01A + 2 x AO8814 in parallel, as rev B/C)
part('J2', ('Connector_JST', 'JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical'), 'BATTERY 18650', 'C160352', {'1': 'VBAT', '2': 'BATN', 'MP': None}, (5.1, 15.4, 0))
part('U5', ('Package_TO_SOT_SMD', 'SOT-23-6'), 'DW01A', 'C351410',
     {'1': 'DW_OD', '2': 'DW_CS', '3': 'DW_OC', '5': 'DW_VCC', '6': 'BATN'}, (14.0, 10.8, 0))
for _q, _x in (('Q3', 12.4), ('Q4', 16.4)):
    part(_q, ('Package_SO', 'TSSOP-8_4.4x3mm_P0.65mm'), 'AO8814', 'C357843',
         {'1': 'DW_DQ', '8': 'DW_DQ', '2': 'BATN', '3': 'BATN', '4': 'DW_OD', '5': 'DW_OC', '6': 'GND', '7': 'GND'},
         (_x, 18.4, 90))
R('R10', '100', 'VBAT', 'DW_VCC', (12.6, 7.9, 0))
C('C6', '100nF', 'DW_VCC', 'BATN', (17.6, 11.4, 90))
R('R11', '1k', 'DW_CS', 'GND', (14.0, 13.6, 0))

# ---- charger TP4056 (1 A) + LEDs
part('U4', ('Package_SO', 'HSOP-8-1EP_3.9x4.9mm_P1.27mm_EP2.3x2.3mm_ThermalVias'), 'TP4056', 'C16581',
     {'1': 'GND', '2': 'PROG', '3': 'GND', '4': 'VBUS', '5': 'VBAT', '6': 'STDBY', '7': 'CHRG', '8': 'VBUS', '9': 'GND'},
     (23.6, 16.0, 90))
R('R6', '1.2k', 'PROG', 'GND', (28.2, 12.2, 0))
C('C4', '10uF', 'VBUS', 'GND', (16.4, 24.4, 90))
C('C5', '10uF', 'VBAT', 'GND', (27.4, 19.6, 90))
part('D3', LED0603, 'RED charging', 'C2286', {'1': 'CHRG', '2': 'LEDR_A'}, (24.4, 31.8, 0))
part('D4', LED0603, 'GREEN full', 'C12624', {'1': 'STDBY', '2': 'LEDG_A'}, (24.4, 34.0, 0))
R('R7', '1k', 'VBUS', 'LEDR_A', (21.2, 31.8, 0))
R('R8', '1k', 'VBUS', 'LEDG_A', (21.2, 34.0, 0))
R('R9', '10k', 'CHRG', 'CHRG_SENSE', (25.8, 8.6, 0))

# ---- power path: USB runs the robot when plugged in, battery otherwise
part('D2', ('Diode_SMD', 'D_SMA'), 'SS34', 'C8678', {'1': 'VSYS', '2': 'VBUS'}, (24.4, 24.4, 0))
part('Q1', ('Package_SO', 'Vishay_PowerPAK_1212-8_Single'), 'SI7615ADN (power path)', 'C553966',
     {'1': 'VSYS', '2': 'VSYS', '3': 'VSYS', '4': 'VBUS', '5': 'VBAT'}, (24.4, 28.0, 180))
R('R25', '10k', 'VBUS', 'GND', (19.2, 25.0, 90))

# ---- power switch (load switch: the slide switch only carries the gate current)
part('Q2', ('Package_SO', 'Vishay_PowerPAK_1212-8_Single'), 'SI7615ADN (power switch)', 'C553966',
     {'1': 'VSYS', '2': 'VSYS', '3': 'VSYS', '4': 'PWR_G', '5': 'VSW'}, (31.0, 25.0, 0))
R('R12', '100k', 'VSYS', 'PWR_G', (31.0, 27.6, 0))
part('SW3', ('Button_Switch_SMD', 'SW_SPDT_PCM12'), 'POWER', 'C221841', {'1': 'GND', '2': 'PWR_G'}, (35.6, BOARD_H - 2.8, 180))

# ---- 5 V servo + speaker supply (TPS61089, 5.15 A switch limit, as rev B/C)
part('U2', ('Package_DFN_QFN', 'Texas_VQFN-RNR0011A-11'), 'TPS61089', 'C165129',
     {'1': 'FSW5', '2': 'VCC5', '3': 'FB5', '4': 'COMP5', '5': 'GND', '6': '+5V', '7': 'VSW', '8': 'ILIM5',
      '9': 'VSW', '10': 'BOOT5', '11': 'SW5'}, (39.0, 18.6, 0))
part('L1', ('Inductor_SMD', 'L_Taiyo-Yuden_NR-80xx'), '1uH 9.8A', 'C341071', {'1': 'VSW', '2': 'SW5'}, (50.6, 13.6, 90))
C('C7', '22uF', 'VSW', 'GND', (44.4, 20.4, 90))
C('C8', '100nF', 'VSW', 'GND', (42.4, 21.4, 90))
C('C9', '100nF', 'BOOT5', 'SW5', (40.6, 16.0, 0))
C('C10', '2.2uF', 'VCC5', 'GND', (36.2, 16.4, 0))
R('R13', '300k', 'FSW5', 'SW5', (40.0, 21.4, 0))
R('R14', '200k', 'ILIM5', 'GND', (40.8, 23.8, 0))
R('R15', '180k', '+5V', 'FB5', (35.0, 20.9, 0))
R('R16', '56k', 'FB5', 'GND', (35.0, 19.2, 180))
R('R17', '10k', 'COMP5', 'COMP5_RC', (35.0, 22.6, 180))
C('C11', '10nF', 'COMP5_RC', 'GND', (35.4, 24.4, 0))
C('C12', '22uF', '+5V', 'GND', (39.6, 25.9, 0))
C('C13', '22uF', '+5V', 'GND', (39.6, 28.4, 0))
part('C14', C0805, '22uF', 'C45783', {'1': '+5V', '2': 'GND'}, (35.4, 27.6, 90))
# servo bulk capacitance: two low 6.3 x 5.4 mm cans (the 18650 sits right above this board)
part('C15', ('Capacitor_SMD', 'CP_Elec_6.3x5.4'), '220uF 10V', 'C275499', {'1': '+5V', '2': 'GND'}, (51.2, 21.6, 90))
part('C33', ('Capacitor_SMD', 'CP_Elec_6.3x5.4'), '220uF 10V', 'C275499', {'1': '+5V', '2': 'GND'}, (51.2, 29.0, 90))

# ---- battery voltage (half of the cell) for the brain board
R('R18', '100k', 'VBAT', 'BAT_ADC', (19.4, 8.6, 0))
R('R19', '100k', 'BAT_ADC', 'GND', (22.6, 8.6, 0))
C('C19', '100nF', 'BAT_ADC', 'GND', (22.6, 10.6, 0))

HOLES = [(27.6, 3.0), (BOARD_W - 2.6, BOARD_H - 2.6), (2.6, BOARD_H - 2.6)]

CLASSES = {
    'Batt':  (1.0, 0.8, 0.4, ['VBAT', 'BATN']),
    'Power': (0.4, 0.6, 0.3, ['DW_DQ', 'VSYS', 'VSW', 'VBUS', '+5V', 'SW5', 'GND']),
}
PREROUTE = [
    ('U4', '3', 0.4, [(0, -1.7)]), ('U4', '1', 0.4, [(0, -1.7), (1.2, 0)]),    # TP4056 GND and TEMP
    ('J1', 'A7', 0.2, [(0, -1.85), (-1.0, 0), (0, 1.85)]),                    # USB-C D- joined over the top
    # TPS61089: VIN pins 9 and 7 sit either side of ILIM (pin 8): ILIM drops through a via, VIN joins beyond it
    ('U2', '8', 0.2, [(0.75, 0), ('via',)]), ('U2', '9', 0.2, [(1.6, 0), (0, 1.0)]), ('U2', '7', 0.2, [(1.6, 0)]),
    ('J1', 'A6', 0.2, [(0, -1.1), ('via',), (1.0, 0), ('via',), (0, 1.1)]),  # D+ underneath
]
POWER_POURS = []      # filled in after the first placement check
LABELS = [('EMOBOX power rev E', 16.0, 21.6, 0, 1.0)]
LOGO = None
GND_VIA_TARGETS = [('U2', '5', 4), ('C7', '2', 3), ('C8', '2', 2), ('Q3', '6', 3), ('Q3', '7', 2), ('Q4', '6', 3), ('Q4', '7', 2),
                   ('C12', '2', 3), ('C13', '2', 3), ('C14', '2', 3), ('C15', '2', 2), ('C33', '2', 2), ('J21', 'MP', 2)]
# post-routing trace widening: net -> widths to try (mm), widest first
WIDEN = {n: (1.2, 1.0, 0.8, 0.6) for n in ('VBAT', 'BATN', 'DW_DQ', 'VSYS', 'VSW', 'VBUS', '+5V', 'SW5', 'GND')}
HUG = ['VBAT', 'BATN', 'DW_DQ', 'VSYS', 'VSW', '+5V', 'SW5']     # high-current nets get hugging pours (pours.py)
COVER_LEFT_TITLE = 'Plugs on this board'
COVER_LEFT = [('J1', 'USB-C: charging + USB data for the brain board'), ('J2', 'Battery 18650 (JST PH, + is pin 1)'),
              ('J6-J9', 'Servos: hip L, hip R, ankle L, ankle R (G, +5V, S)'),
              ('J21', '14-pin cable to the brain board (JST SH 1.0 mm)'), ('SW3', 'Power slide switch')]
SCH_PAGES = [
    ('1  USB-C, charging and power path', ['J1', 'R3', 'R4', 'U7', 'R5', 'U4', 'R6', 'C4', 'C5', 'D3', 'D4', 'R7', 'R8', 'R9', 'D2', 'Q1', 'R25']),
    ('2  Battery, protection, power switch, battery level', ['J2', 'U5', 'Q3', 'Q4', 'R10', 'C6', 'R11', 'Q2', 'R12', 'SW3', 'R18', 'R19', 'C19']),
    ('3  5 V supply for servos, speaker and LED (TPS61089)', ['U2', 'L1', 'C7', 'C8', 'C9', 'C10', 'R13', 'R14', 'R15', 'R16', 'R17', 'C11', 'C12', 'C13', 'C14', 'C15', 'C33']),
    ('4  Servo plugs and the cable to the brain board', ['J21', 'J6', 'J7', 'J8', 'J9']),
]

# ---- rev E: 34 mm deep so the board clears the brain board (which now sits 7 mm further back)
_SY = 34.0 / BOARD_H
for _p in P.values():
    _x, _y, _r = _p['at']; _p['at'] = (_x, round(_y * _SY, 2), _r)
HOLES = [(x, round(y * _SY, 2)) for x, y in HOLES]
LABELS = [(t, x, round(y * _SY, 2), r, h) for t, x, y, r, h in LABELS] if 'LABELS' in dir() else []
BOARD_H = 34.0
# small rev E fixes after the squeeze; C33 sits in the front strip, out from under the 18650
_fix = {'C15': (51.0, 22.6, 90), 'C33': (33.65, 4.95, 90), 'J2': (5.4, 10.7, 0)}
for _r, _a in _fix.items(): P[_r]['at'] = _a
for _r, _dy in (('L1', 0.4), ('C10', -0.2), ('Q1', 0.2)):
    _x, _y, _a = P[_r]['at']; P[_r]['at'] = (_x, round(_y + _dy, 2), _a)
for _r, _dy in (('SW3', -0.06), ('C33', 0.15), ('Q3', 0.1), ('Q4', 0.1), ('R11', -0.1), ('U5', -0.25), ('R12', 0.25), ('C13', -0.08), ('C12', -0.06)):
    _x, _y, _a = P[_r]['at']; P[_r]['at'] = (_x, round(_y + _dy, 2), _a)
# rev E: every top-entry plug sits in the front strip (y < 3.9 in the head), clear of the 18650 above the board
for _r, _a in (('J2', (5.2, 4.5, 0)), ('J21', (19.1, 3.2, 180)), ('R6', (27.65, 10.62, 0))): P[_r]['at'] = _a
HOLES = [(31.6, 13.2), HOLES[1], HOLES[2]]
for _r in ('D3', 'D4'):                                  # pad 2 (anode) next to its resistor
    _x, _y, _a = P[_r]['at']; P[_r]['at'] = (_x, _y, 180)
