#!/usr/bin/python3
# Last touches after routing, kept as code so the board can be rebuilt the same way.
#  1. balance sensor: the router ran +3V3 diagonally under the LGA, walling off three
#     ground pins. Remove that diagonal (by editing the file: KiCad 7's Python breaks
#     after deleting items), feed pin 5 around the bottom, tie the ground pins together
#     and drop a small via to the ground plane in the free space under the chip.
#  2. silkscreen: hide reference text where a plain-language label is printed instead,
#     and move the labels to clear spots.
import re, sys, os
import pcbnew
from pcbnew import VECTOR2I, FromMM as MM

PCB = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out', 'emobox.kicad_pcb')

def near(a, b, t=0.02): return abs(a - b) < t

# ---- 1a: remove the diagonal (file edit)
s = open(PCB).read()
diag = [(30.7, 16.31, 30.7, 15.89), (30.7, 15.89, 31.7, 14.89), (31.7, 14.89, 31.7, 14.49)]
removed = 0
for m in list(re.finditer(r'\s*\(segment \(start ([\d.]+) ([\d.]+)\) \(end ([\d.]+) ([\d.]+)\) \(width [\d.]+\) \(layer "F.Cu"\) \(net \d+\)[^)]*?\(tstamp [^)]*\)\)', s)):
    x1, y1, x2, y2 = map(float, m.groups())
    for ax, ay, bx, by in diag:
        if (near(x1, ax) and near(y1, ay) and near(x2, bx) and near(y2, by)) or (near(x1, bx) and near(y1, by) and near(x2, ax) and near(y2, ay)):
            s = s.replace(m.group(0), '', 1); removed += 1
open(PCB, 'w').write(s)

b = pcbnew.LoadBoard(PCB)
nets = {n: b.FindNet(n) for n in ('GND', '+3V3')}
have_via = any(t.Type() == pcbnew.PCB_VIA_T and near(pcbnew.ToMM(t.GetPosition().x), 31.6) and near(pcbnew.ToMM(t.GetPosition().y), 15.3)
               for t in b.GetTracks())
def track(pts, w, net):
    for a, c in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(b); t.SetStart(VECTOR2I(MM(a[0]), MM(a[1]))); t.SetEnd(VECTOR2I(MM(c[0]), MM(c[1])))
        t.SetWidth(MM(w)); t.SetLayer(pcbnew.F_Cu); t.SetNet(net); b.Add(t)
if removed and not have_via:
    track([(30.04, 15.65), (31.2, 15.65), (31.2, 16.31)], 0.2, nets['GND'])              # ground pins 3 -> 6
    track([(30.7, 16.31), (30.7, 17.3), (33.42, 17.3), (33.42, 17.0)], 0.25, nets['+3V3'])  # pin 5 around the bottom
    v = pcbnew.PCB_VIA(b); v.SetPosition(VECTOR2I(MM(31.6), MM(15.3))); v.SetWidth(MM(0.45)); v.SetDrill(MM(0.2))
    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(nets['GND']); b.Add(v)
    track([(31.6, 15.3), (31.6, 15.65)], 0.2, nets['GND'])
print('sensor fix:', 'applied' if removed else 'not needed / already done')

# ---- 2: silkscreen
for fp in b.GetFootprints():
    ref = fp.GetReference()
    if ref[0] in 'JH' or ref.startswith('SW'):
        fp.Reference().SetVisible(False)          # these have printed labels
MOVE = {'EMOBOX  rev A': (63.2, 40.0, 0, 1.0), 'mechnerve': (63.2, 42.4, 0, 0.9), 'G + S': (42.0, 45.0, 0, 0.7), 'G': (42.0, 45.0, 0, 0.7),
        'BATTERY': (2.6, 24.4, 0, 0.6), 'SPEAKER': (63.6, 24.6, 0, 0.8), 'MIC': (26.0, 7.0, 0, 0.6),
        'POWER': (33.0, 44.4, 0, 0.8)}
for d in b.GetDrawings():
    if d.Type() == pcbnew.PCB_TEXT_T and d.GetText() in MOVE:
        x, y, r, h = MOVE[d.GetText()]
        d.SetPosition(VECTOR2I(MM(x), MM(y))); d.SetTextAngleDegrees(r)
        d.SetTextSize(VECTOR2I(MM(h), MM(h))); d.SetTextThickness(MM(max(0.12, h * 0.15)))
texts = [d for d in b.GetDrawings() if d.Type() == pcbnew.PCB_TEXT_T]
for d in texts:
    if d.GetText() == 'G + S': d.SetText('G')          # servo pin order: one letter per row
have = {(d.GetText(), round(pcbnew.ToMM(d.GetPosition().x))) for d in texts}
for txt, y in (('+', 47.54), ('S', 50.08)):
    if (txt, 42) not in have:
        t = pcbnew.PCB_TEXT(b); t.SetText(txt); t.SetLayer(pcbnew.F_SilkS); t.SetPosition(VECTOR2I(MM(42.0), MM(y)))
        t.SetTextSize(VECTOR2I(MM(0.7), MM(0.7))); t.SetTextThickness(MM(0.12)); b.Add(t)
b.BuildConnectivity()
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(PCB, b)
print('silkscreen tidied, saved')
