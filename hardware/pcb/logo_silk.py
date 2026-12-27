#!/usr/bin/python3
# Put the MechNerve logo (gear + circuit tree) on the top silkscreen.
# The PNG is turned into filled polygons: every opaque pixel is ink, strokes thinner than
# the 0.15 mm silkscreen minimum are thickened, holes are kept (KiCad "fractures" them).
import os, sys
import numpy as np, cv2
from PIL import Image
import pcbnew
from pcbnew import VECTOR2I, FromMM as MM

HERE = os.path.dirname(os.path.abspath(__file__))
PCB = os.path.join(HERE, 'out', 'emobox.kicad_pcb')
LOGO = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'mechnerve_logo.png')
CX, CY, H = 61.3, 46.9, 6.4          # centre and height on the board, mm (free spot left of the corner hole)
PX = 0.025                           # mm per raster pixel
MIN_W = 0.16                         # thinnest printed stroke, mm (JLCPCB minimum 0.153)

im = Image.open(LOGO).convert('RGBA')
a = np.array(im)[:, :, 3]
ys, xs = np.nonzero(a > 40)
a = a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]          # crop to the ink
h_px = int(round(H / PX)); w_px = int(round(a.shape[1] * h_px / a.shape[0]))
a = cv2.resize(a, (w_px, h_px), interpolation=cv2.INTER_AREA)
mask = (a > 110).astype(np.uint8)

k = int(round(MIN_W / PX))
disk = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (k, k))
thin = mask & (1 - cv2.morphologyEx(mask, cv2.MORPH_OPEN, disk))
mask = mask | cv2.dilate(thin, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (3, 3)), iterations=1)
mask = cv2.morphologyEx(mask, cv2.MORPH_CLOSE, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (3, 3)))
# drop specks smaller than a printable dot
n, lab, st, _ = cv2.connectedComponentsWithStats(mask, 8)
for i in range(1, n):
    if st[i, cv2.CC_STAT_AREA] < (MIN_W / PX) ** 2: mask[lab == i] = 0

cnts, hier = cv2.findContours(mask, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_SIMPLE)
x0 = CX - w_px * PX / 2; y0 = CY - h_px * PX / 2
def pt(p): return VECTOR2I(MM(float(x0 + (p[0] + 0.5) * PX)), MM(float(y0 + (p[1] + 0.5) * PX)))

b = pcbnew.LoadBoard(PCB)
bbox = (x0 - 0.2, y0 - 0.2, x0 + w_px * PX + 0.2, y0 + h_px * PX + 0.2)
for d in b.GetDrawings():                                     # already there? then stop
    if d.Type() == pcbnew.PCB_SHAPE_T and d.GetLayer() == pcbnew.F_SilkS and d.GetShape() == pcbnew.SHAPE_T_POLY:
        c = d.GetCenter(); cx, cy = pcbnew.ToMM(c.x), pcbnew.ToMM(c.y)
        if bbox[0] < cx < bbox[2] and bbox[1] < cy < bbox[3]:
            print('logo already on the board'); sys.exit(0)

ps = pcbnew.SHAPE_POLY_SET()
outlines = 0
for i, c in enumerate(cnts):
    if hier[0][i][3] != -1: continue                          # holes are added with their parent
    c = cv2.approxPolyDP(c, 0.6, True)
    if len(c) < 3: continue
    ps.NewOutline()
    for p in c[:, 0, :]: ps.Append(pt(p))
    o = ps.OutlineCount() - 1; outlines += 1
    j = hier[0][i][2]
    while j != -1:
        hc = cv2.approxPolyDP(cnts[j], 0.6, True)
        if len(hc) >= 3:
            ps.NewHole(o)
            for p in hc[:, 0, :]: ps.Append(pt(p), o, ps.HoleCount(o) - 1)
        j = hier[0][j][0]
ps.Simplify(pcbnew.SHAPE_POLY_SET.PM_STRICTLY_SIMPLE)
ps.Fracture(pcbnew.SHAPE_POLY_SET.PM_STRICTLY_SIMPLE)
for o in range(ps.OutlineCount()):
    one = pcbnew.SHAPE_POLY_SET(); one.AddOutline(ps.Outline(o))
    s = pcbnew.PCB_SHAPE(b); s.SetShape(pcbnew.SHAPE_T_POLY); s.SetFilled(True); s.SetWidth(0)
    s.SetLayer(pcbnew.F_SilkS); s.SetPolyShape(one); b.Add(s)
pcbnew.SaveBoard(PCB, b)
print(f'logo added: {outlines} shapes, {w_px*PX:.2f} x {h_px*PX:.2f} mm at ({CX},{CY}); '
      f'raster {w_px}x{h_px}, min stroke {MIN_W} mm')
cv2.imwrite(os.path.join(HERE, 'out', 'logo_silk_mask.png'), (1 - mask) * 255)
