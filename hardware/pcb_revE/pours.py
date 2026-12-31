#!/usr/bin/python3
# Copper pours that hug the high-current traces: each listed net gets a zone shaped like its own
# traces grown by GROW mm, on the layers it uses. The fill keeps clearance to every other net, so
# the pour only widens the path where there is room. Priority above the ground pour.
import os, sys, importlib, pcbnew
MM = lambda v: pcbnew.FromMM(float(v))
BOARD = os.environ.get('BOARD', 'power_board'); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
M = importlib.import_module(BOARD)
PCB = f'out_{BOARD}/emobox.kicad_pcb'
GROW = float(os.environ.get('GROW', 1.4))
import math
def capsule(poly, a, c, r, n=10):
    ax, ay, cx, cy = a.x, a.y, c.x, c.y
    ang = math.atan2(cy - ay, cx - ax)
    pts = [(cx + r * math.cos(ang - math.pi / 2 + math.pi * k / n), cy + r * math.sin(ang - math.pi / 2 + math.pi * k / n)) for k in range(n + 1)]
    pts += [(ax + r * math.cos(ang + math.pi / 2 + math.pi * k / n), ay + r * math.sin(ang + math.pi / 2 + math.pi * k / n)) for k in range(n + 1)]
    poly.NewOutline()
    for x, y in pts: poly.Append(int(x), int(y))
b = pcbnew.LoadBoard(PCB)
for z in list(b.Zones()):                     # re-run safe: drop earlier hugging pours
    if z.GetZoneName().startswith('hug_'): b.Delete(z)
made = 0
for net in getattr(M, 'HUG', []):
    n = b.FindNet(net)
    for L in (pcbnew.F_Cu, pcbnew.B_Cu):
        poly = pcbnew.SHAPE_POLY_SET()
        for t in b.GetTracks():
            if t.GetNetCode() == n.GetNetCode() and t.Type() != pcbnew.PCB_VIA_T and t.GetLayer() == L:
                capsule(poly, t.GetStart(), t.GetEnd(), t.GetWidth() / 2 + MM(GROW))
        for p in b.GetPads():
            if p.GetNetCode() == n.GetNetCode() and p.IsOnLayer(L):
                p.TransformShapeToPolygon(poly, L, MM(GROW * 0.6), MM(0.02))
        if poly.OutlineCount() == 0: continue
        poly.Simplify(pcbnew.SHAPE_POLY_SET.PM_STRICTLY_SIMPLE)
        for i in range(poly.OutlineCount()):
            o = poly.Outline(i)
            z = pcbnew.ZONE(b); z.SetLayer(L); z.SetNet(n); z.SetAssignedPriority(6); z.SetZoneName(f'hug_{net}')
            z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL); z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
            z.SetLocalClearance(MM(0.25)); z.SetMinThickness(MM(0.3))
            for j in range(o.PointCount()):
                z.AppendCorner(o.CPoint(j), -1)
            b.Add(z); made += 1
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
pcbnew.SaveBoard(PCB, b)
print('hugging pours:', made)
