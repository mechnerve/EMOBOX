# 5-set order list for rev E from the two JLCPCB BOMs (+ notes and classes carried over from rev D)
import csv, math
old = {}
for r in csv.reader(open('EMOBOX_revD_ORDER_5_sets.csv')):
    if len(r) > 9 and r[4].startswith('C'): old[r[4]] = (r[5], r[9])
CLASS = {'C21189': 'Basic', 'C275499': 'Extended', 'C136657': 'Extended', 'C160403': 'Extended', 'C160352': 'Extended', 'C20089177': 'Extended'}
NOTE = {'C275499': 'low 6.3 x 5.4 mm can (fits under the 18650); alternate DMBJ RVT1A221M0605 C970694',
        'C20089177': 'top-entry SH 14 (BM14B-SRSS-TBT); check the footprint preview at upload',
        'C160352': 'top-entry PH 2 (B2B-PH-SM4-TB)', 'C136657': 'touch plug, opens downward', 'C160403': 'spare plug, opens downward'}
rows = []
for b, f in (('Power', 'out_power_board/jlcpcb/EMOBOX_power_revE_BOM.csv'), ('Brain', 'out_brain_board/jlcpcb/EMOBOX_brain_revE_BOM.csv')):
    rd = list(csv.reader(open(f)))[1:]
    for val, refs, fp, lcsc in rd:
        n = len(refs.split(',')); cls = CLASS.get(lcsc) or old.get(lcsc, ('Extended', ''))[0]
        stock = 5 * n + (max(5, math.ceil(0.1 * 5 * n)) if cls == 'Basic' else 2)
        rows.append([b, val, refs, fp, lcsc, cls, n, 5 * n, stock, NOTE.get(lcsc) or old.get(lcsc, ('', ''))[1]])
BUY = [
 ['"GC9A01 1.28"" round display module, 8-pin 2.54 mm header fitted"', 'J3', 1, 'plugs straight into J3; check its pin labels (see README: DISPLAY_PINOUT)'],
 ['OV2640 camera module, 24-pin 0.5 mm ribbon (ESP32-CAM type), 75 mm ribbon', 'J13', 1, 'mounted upside down above the screen; fold the spare ribbon above the brain board'],
 ['2.54 mm female header 1x8, 8.5 mm tall (through-hole)', 'J3', 1, 'solder under the brain board, or ask JLCPCB for THT assembly'],
 ['2.54 mm male header 1x3 (straight)', 'J6-J9', 4, 'servo plugs; or JLCPCB THT assembly'],
 ['JST SH 1.0 mm 14-pin cable, both ends, pin 1 to pin 1 (A-A), 100 mm', 'J20-J21', 1, 'needs about 50 mm; fold the rest under the brain board'],
 ['JST SH 1.0 mm 5-pin cable, one end (pigtail)', 'J4', 1, 'to the 4 touch pads (copper tape)'],
 ['JST PH 2.0 2-pin female plug with leads (pigtail)', 'J2', 1, 'battery: solder the two leads to the contact plates once'],
 ['Speaker 15 mm round, 8 ohm 0.5-1 W, with JST PH 2.0 plug', 'J5', 1, 'clicks into the ring in the head floor'],
 ['18650 cell, flat or button top, unprotected (the board protects it)', 'J2', 1, ''],
 ['18650 contact plates (spring + flat, 12 x 12 mm)', '', 1, 'pair per robot'],
 ['MG90S servo', 'J6-J9', 4, ''],
 ['M2 x 6 self-tapping screw', '', 13, 'brain board 3, camera clip 2, head base 4, back cover 4'],
 ['M2 x 6 machine screw + M2 nut', '', 3, 'power board to the tray'],
 ['JST SH 3-pin / Qwiic 4-pin cables (optional)', 'J12 / J10', 0, 'spare output / extra sensors'],
]
with open('EMOBOX_revE_ORDER_5_sets.csv', 'w', newline='') as fo:
    w = csv.writer(fo)
    w.writerow(['Board', 'Part', 'Refs', 'Footprint', 'LCSC', 'JLC class', 'Per board', 'For 5 boards', 'Have in stock at least', 'Note'])
    w.writerows(rows); w.writerow([])
    w.writerow(['BUY YOURSELF (not placed by JLCPCB)', '', '', '', '', '', 'Per robot', 'For 5 robots', 'Order', 'Note'])
    for what, refs, n, note in BUY:
        w.writerow([what.strip('"'), '', refs, '', '', '', n, 5 * n, 5 * n + (1 if n else 0) if n < 10 else 5 * n + 5, note])
print(len(rows), 'BOM lines;', sum(r[7] for r in rows), 'placements for 5 sets')
