#!/usr/bin/python3
# rev C (2 layers): extra ground vias next to the power-ground pads, so heavy return currents
# (boost converter, battery protection FETs, bulk caps) reach the bottom ground pour through
# several vias instead of one. Each via must sit in ground copper on BOTH layers, clear of
# every other net by 0.15 mm, and 0.25 mm hole-to-hole from other holes.
import os, sys, math, pcbnew
from pcbnew import VECTOR2I, FromMM
MM = lambda v: FromMM(float(v)); TO = pcbnew.ToMM
PCB = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out_" + os.environ.get("BOARD", "power_board"), "emobox.kicad_pcb")
TARGETS0 = [('U2', '5', 4), ('C8', '2', 3), ('C7', '2', 3), ('Q3', '6', 3), ('Q3', '7', 2), ('Q4', '6', 3), ('Q4', '7', 2),
           ('C12', '2', 3), ('C13', '2', 3), ('C14', '2', 3), ('C15', '2', 3), ('C16', '2', 2), ('R14', '2', 1),
           ('C17', '2', 2), ('C18', '2', 2), ('U3', '11', 2), ('U8', '17', 2)]
import importlib; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
TARGETS = importlib.import_module(os.environ.get('BOARD', 'power_board')).GND_VIA_TARGETS
b = pcbnew.LoadBoard(PCB)
gnd = b.FindNet('GND'); code = gnd.GetNetCode()
fills = {L: [z.GetFilledPolysList(L) for z in b.Zones() if z.GetNetCode() == code and z.GetLayer() == L and not z.GetIsRuleArea()]
         for L in (pcbnew.F_Cu, pcbnew.B_Cu)}
others = [t for t in b.GetTracks() if t.GetNetCode() != code] + \
         [p for p in b.GetPads() if p.GetNetCode() != code or p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH]
holes = [(p.GetPosition(), p.GetDrillSize().x / 2) for p in b.GetPads() if p.GetDrillSize().x > 0] + \
        [(t.GetPosition(), t.GetDrill() / 2) for t in b.GetTracks() if t.Type() == pcbnew.PCB_VIA_T]
LL = (pcbnew.F_Cu, pcbnew.B_Cu)
def ok(pt):
    for L in LL:
        if not any(f.Contains(pt, -1, MM(0.26)) for f in fills[L]): return False   # whole via pad inside the pour
    if any((h - pt).EuclideanNorm() < r + MM(0.15 + 0.25) for h, r in holes): return False
    return not any(it.IsOnLayer(L) and it.GetEffectiveShape(L).Collide(pt, MM(0.41)) for it in others for L in LL)
total = 0
for ref, num, want in TARGETS:
    fp = b.FindFootprintByReference(ref)
    if fp is None: continue
    pad = [p for p in fp.Pads() if p.GetNumber() == num and p.GetNetCode() == code]
    if not pad: print('skip', ref, num); continue
    c = pad[0].GetPosition(); cand = []
    have = sum(1 for t in b.GetTracks() if t.Type() == pcbnew.PCB_VIA_T and t.GetNetCode() == code
               and (t.GetPosition() - c).EuclideanNorm() < MM(3.1))
    want = max(0, want - have)                      # run it again and nothing changes
    for r in [x * 0.1 for x in range(6, 31)]:
        for k in range(36):
            a = k * math.pi / 18
            cand.append(VECTOR2I(int(c.x + MM(r * math.cos(a))), int(c.y + MM(r * math.sin(a)))))
    got = 0
    for pt in cand:
        if got >= want: break
        if ok(pt):
            v = pcbnew.PCB_VIA(b); v.SetPosition(pt); v.SetWidth(MM(0.5)); v.SetDrill(MM(0.3))
            v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(gnd); b.Add(v)
            holes.append((pt, MM(0.15))); got += 1
    total += got
    print('%-4s pad %-3s +%d vias' % (ref, num, got))
b.BuildConnectivity(); pcbnew.ZONE_FILLER(b).Fill(b.Zones()); pcbnew.SaveBoard(PCB, b)
print('ground vias added:', total)
