#!/usr/bin/python3
# After routing: JLCPCB 2-layer drill sizes, solid ground on the high-current pads,
# widen the power traces wherever there is room, then extra ground vias. Re-run safe.
import os, sys, math, importlib, pcbnew
from pcbnew import VECTOR2I
MM = lambda v: pcbnew.FromMM(float(v)); TO = pcbnew.ToMM
BOARD = os.environ.get('BOARD', 'power_board'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
M = importlib.import_module(BOARD)
PCB = f'out_{BOARD}/emobox.kicad_pcb'
b = pcbnew.LoadBoard(PCB)
# 0. drop vias too close to the (rounded) board edge or inside a keep-out
outl = pcbnew.SHAPE_POLY_SET(); b.GetBoardPolygonOutlines(outl)
inner = pcbnew.SHAPE_POLY_SET(outl); inner.Inflate(-MM(0.85), 16)
kos = [z for z in b.Zones() if z.GetIsRuleArea() and z.GetDoNotAllowVias()]
for fp in b.GetFootprints(): kos += [z for z in fp.Zones() if z.GetIsRuleArea() and z.GetDoNotAllowVias()]
dropped = 0
for t in list(b.GetTracks()):
    if t.Type() == pcbnew.PCB_VIA_T and t.GetNetname() == 'GND':
        pt = t.GetPosition()
        if not inner.Contains(pt) or any(z.Outline().Contains(pt) for z in kos):
            b.Delete(t); dropped += 1
print('vias dropped near the edge / in keep-outs:', dropped)
# 1. drills: 0.3 mm hole / 0.5 mm pad minimum
for t in b.GetTracks():
    if t.Type() == pcbnew.PCB_VIA_T and t.GetDrill() < MM(0.3):
        t.SetDrill(MM(0.3)); t.SetWidth(max(t.GetWidth(), MM(0.5)))
for fp in b.GetFootprints():
    for p in fp.Pads():
        if 0 < p.GetDrillSize().x < MM(0.3):
            p.SetDrillSize(VECTOR2I(MM(0.3), MM(0.3)))
            if p.GetSize().x < MM(0.5): p.SetSize(VECTOR2I(MM(0.5), MM(0.5)))
# 2. solid ground on THT ground pins of plugs and on exposed pads
for fp in b.GetFootprints():
    for p in fp.Pads():
        if p.GetNetname() == 'GND' and (p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH or p.GetNumber() in ('9', '11', '17', '41', '5')):
            p.SetZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
# 3. widen power traces where the copper around allows it
WIDE = getattr(M, 'WIDEN', {})
widened = 0
if WIDE:
    tracks = [t for t in b.GetTracks() if t.Type() != pcbnew.PCB_VIA_T]
    others_all = list(b.GetTracks()) + list(b.GetPads())
    edge = b.GetBoardEdgesBoundingBox()
    keepouts = [z for z in b.Zones() if z.GetIsRuleArea() and z.GetDoNotAllowTracks()]
    for fp in b.GetFootprints():
        keepouts += [z for z in fp.Zones() if z.GetIsRuleArea() and z.GetDoNotAllowTracks()]
    for t in tracks:
        net = t.GetNetname()
        if net not in WIDE: continue
        L = t.GetLayer(); code = t.GetNetCode()
        for w in WIDE[net]:
            if MM(w) <= t.GetWidth(): break
            seg = pcbnew.SHAPE_SEGMENT(t.GetStart(), t.GetEnd(), MM(w))
            clash = False
            for o in others_all:
                if o.GetNetCode() == code or not o.IsOnLayer(L): continue
                if o.GetEffectiveShape(L).Collide(seg, MM(0.16)) or (o.Type() == pcbnew.PCB_PAD_T and o.GetDrillSize().x > 0 and o.GetEffectiveHoleShape().Collide(seg, MM(0.22))): clash = True; break
            for z in keepouts:
                if z.IsOnLayer(L) and z.Outline().Collide(seg, MM(0.05)): clash = True
            # keep 0.55 mm from the board edge
            for q in (t.GetStart(), t.GetEnd()):
                if q.x - MM(w / 2) < edge.GetLeft() + MM(0.55) or q.x + MM(w / 2) > edge.GetRight() - MM(0.55) or \
                   q.y - MM(w / 2) < edge.GetTop() + MM(0.55) or q.y + MM(w / 2) > edge.GetBottom() - MM(0.55): clash = True
            if not clash:
                t.SetWidth(MM(w)); widened += 1; break
pcbnew.SaveBoard(PCB, b)
print('widened', widened, 'power trace segments')
