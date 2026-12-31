# Small two-layer grid router for a single leftover connection.
# usage: maze.py board.kicad_pcb NET x1 y1 x2 y2   (mm; start pad / end point)
import sys, heapq, math
import numpy as np, pcbnew
from PIL import Image, ImageDraw
MM = lambda v: pcbnew.FromMM(float(v)); TO = pcbnew.ToMM
OUTS = getattr(pcbnew, "ERROR_OUTSIDE", None) or getattr(pcbnew, "ERROR_LOC_ERROR_OUTSIDE", 1)
pcb, NETN = sys.argv[1], sys.argv[2]
sx, sy, ex, ey = map(float, sys.argv[3:7])
b = pcbnew.LoadBoard(pcb)
G = 0.05
_bb = b.GetBoardEdgesBoundingBox(); W = TO(_bb.GetRight()); H = TO(_bb.GetBottom())
nx, ny = int(W / G) + 1, int(H / G) + 1
import os
TW, CL, VD = float(os.environ.get("TW", 0.2)), float(os.environ.get("CL", 0.17)), 0.6
LAY = [pcbnew.F_Cu, pcbnew.B_Cu]
imgs = [Image.new('1', (nx, ny), 0) for _ in LAY]      # blocked for track centre
vimg = Image.new('1', (nx, ny), 0)                     # blocked for via centre
dr = [ImageDraw.Draw(i) for i in imgs]; dv = ImageDraw.Draw(vimg)
def P(x, y): return (x / G, y / G)
def circ(d, x, y, r): d.ellipse([ (x - r) / G, (y - r) / G, (x + r) / G, (y + r) / G ], fill=1)
def seg(d, a, c, r):
    d.line([P(*a), P(*c)], fill=1, width=max(1, int(round(2 * r / G))))
    circ(d, a[0], a[1], r); circ(d, c[0], c[1], r)
def poly(d, ps, infl):
    sh = pcbnew.SHAPE_POLY_SET(); ps(sh, infl)
    for i in range(sh.OutlineCount()):
        o = sh.Outline(i); pts = [P(TO(o.CPoint(j).x), TO(o.CPoint(j).y)) for j in range(o.PointCount())]
        if len(pts) > 2: d.polygon(pts, fill=1)
net = b.FindNet(NETN).GetNetCode()
gimg = [Image.new('1', (nx, ny), 0) for _ in LAY]; dg = [ImageDraw.Draw(i) for i in gimg]
for t in b.GetTracks():
    if t.GetNetCode() == net:
        if t.Type() == pcbnew.PCB_VIA_T:
            if math.hypot(TO(t.GetPosition().x) - sx, TO(t.GetPosition().y) - sy) < 0.5: continue
            for d in dg: circ(d, TO(t.GetPosition().x), TO(t.GetPosition().y), 0.1)
        elif t.GetLayer() in LAY:
            if min(math.hypot(TO(q.x) - sx, TO(q.y) - sy) for q in (t.GetStart(), t.GetEnd())) < 1.0: continue
            seg(dg[LAY.index(t.GetLayer())], (TO(t.GetStart().x), TO(t.GetStart().y)), (TO(t.GetEnd().x), TO(t.GetEnd().y)), 0.05)
        continue
    if t.Type() == pcbnew.PCB_VIA_T:
        x, y = TO(t.GetPosition().x), TO(t.GetPosition().y); r = TO(t.GetWidth()) / 2
        for d in dr: circ(d, x, y, r + CL + TW / 2)
        circ(dv, x, y, r + CL + VD / 2)
        continue
    li = LAY.index(t.GetLayer()) if t.GetLayer() in LAY else None
    if li is None: continue
    a = (TO(t.GetStart().x), TO(t.GetStart().y)); c = (TO(t.GetEnd().x), TO(t.GetEnd().y)); r = TO(t.GetWidth()) / 2
    seg(dr[li], a, c, r + CL + TW / 2); seg(dv, a, c, r + CL + VD / 2)
for fp in b.GetFootprints():
    for p in fp.Pads():
        if p.GetNetCode() == net and p.GetNetCode() != 0:
            px, py = TO(p.GetPosition().x), TO(p.GetPosition().y)
            if abs(px - sx) > 0.3 or abs(py - sy) > 0.3:
                for li, L in enumerate(LAY):
                    if p.IsOnLayer(L): circ(dg[li], px, py, 0.1)
            continue
        for li, L in enumerate(LAY):
            if p.IsOnLayer(L):
                poly(dr[li], lambda sh, k, p=p, L=L: p.TransformShapeToPolygon(sh, L, MM(k), MM(0.01)), CL + TW / 2)
                poly(dv, lambda sh, k, p=p, L=L: p.TransformShapeToPolygon(sh, L, MM(k), MM(0.01)), CL + VD / 2)
        if p.GetDrillSize().x > 0:
            x, y = TO(p.GetPosition().x), TO(p.GetPosition().y)
            circ(dv, x, y, TO(p.GetDrillSize().x) / 2 + 0.25 + VD / 2)
gm = [np.array(i, dtype=bool) for i in gimg]
if os.environ.get('GOALPT'):
    gm = [np.zeros_like(gm[0]) for _ in LAY]; el0 = int(sys.argv[7]) if len(sys.argv) > 7 else 0
    gm[el0][int(round(ey / G)), int(round(ex / G))] = True
blk = [np.array(i, dtype=bool) for i in imgs]; vb = np.array(vimg, dtype=bool)
for spec in filter(None, os.environ.get('BLOCK', '').split(';')):      # L:x0,y0,x1,y1  (L = F, B or *)
    L, box = spec.split(':'); x0, y0, x1, y1 = [float(v) for v in box.split(',')]
    sl = (slice(int(y0 / G), int(y1 / G) + 1), slice(int(x0 / G), int(x1 / G) + 1))
    for li, nm in enumerate('FB'):
        if L in (nm, '*'): blk[li][sl] = True
    vb[sl] = True
edge = int(round((0.7 + CL + VD / 2) / G))
for a in blk: a[:edge+0, :] = a[-edge:, :] = True; a[:, :edge] = a[:, -edge:] = True
vb[:edge, :] = vb[-edge:, :] = True; vb[:, :edge] = vb[:, -edge:] = True
S = (int(round(sy / G)), int(round(sx / G))); E = (int(round(ey / G)), int(round(ex / G)))
for a, g in zip(blk, gm): a[g] = False
blk[0][S] = False
# start on F.Cu (pad is SMD on F.Cu), end on layer given by argv[7] (0=F,1=B)
el = int(sys.argv[7]) if len(sys.argv) > 7 else 0
SL = int(os.environ.get('SL', 0)); blk[SL][S] = False
start = (SL, S[0], S[1]); goal = (el, E[0], E[1])
VIA = 40.0; DIRS = [(-1,0,1),(1,0,1),(0,-1,1),(0,1,1),(-1,-1,1.414),(-1,1,1.414),(1,-1,1.414),(1,1,1.414)]
def h(n): return math.hypot(n[1] - goal[1], n[2] - goal[2]) + (VIA if n[0] != goal[0] else 0)
dist = {start: 0}; prev = {}; pq = [(h(start), 0, start)]
# allow leaving the start pad: clear a small disc around start/end on own layers
for (l, r0, c0) in (start, goal):
    rr = int(0.5 / G)
    for dy in range(-rr, rr + 1):
        for dx in range(-rr, rr + 1):
            if dx*dx + dy*dy <= rr*rr: pass
found = None
while pq:
    f, g, n = heapq.heappop(pq)
    if gm[n[0]][n[1], n[2]]: found = n; break
    if g > dist.get(n, 1e18): continue
    l, r, c = n
    for dy, dx, w in DIRS:
        rr, cc = r + dy, c + dx
        if not (0 <= rr < ny and 0 <= cc < nx) or blk[l][rr, cc]: continue
        m = (l, rr, cc); ng = g + w
        if ng < dist.get(m, 1e18): dist[m] = ng; prev[m] = n; heapq.heappush(pq, (ng + h(m), ng, m))
    if not vb[r, c] and not blk[1 - l][r, c]:
        m = (1 - l, r, c); ng = g + VIA
        if ng < dist.get(m, 1e18): dist[m] = ng; prev[m] = n; heapq.heappush(pq, (ng + h(m), ng, m))
if not found: print('NO ROUTE'); sys.exit(1)
path = [found]
while path[-1] != start: path.append(prev[path[-1]])
path.reverse()
# compress into segments and vias
out = []; cur = [path[0]]
for a, c in zip(path, path[1:]):
    if a[0] != c[0]: out.append(('seg', cur)); out.append(('via', a)); cur = [c]
    else: cur.append(c)
out.append(('seg', cur))
segs = []
for kind, v in out:
    if kind == 'via': print('VIA %.3f %.3f' % (v[2] * G, v[1] * G)); continue
    pts = v; keep = [pts[0]]
    for i in range(1, len(pts) - 1):
        d1 = (pts[i][1] - pts[i-1][1], pts[i][2] - pts[i-1][2]); d2 = (pts[i+1][1] - pts[i][1], pts[i+1][2] - pts[i][2])
        if d1 != d2: keep.append(pts[i])
    keep.append(pts[-1])
    print('SEG %s %s' % ('F' if pts[0][0] == 0 else 'B', ' '.join('%.3f,%.3f' % (p[2] * G, p[1] * G) for p in keep)))
