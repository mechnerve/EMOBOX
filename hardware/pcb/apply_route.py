# apply maze.py output (stdin) to a board: apply_route.py board NET [width]
import sys, pcbnew
MM = lambda v: pcbnew.FromMM(float(v))
b = pcbnew.LoadBoard(sys.argv[1]); net = b.FindNet(sys.argv[2]); w = float(sys.argv[3]) if len(sys.argv) > 3 else 0.2
for line in sys.stdin:
    p = line.split()
    if not p: continue
    if p[0] == 'VIA':
        v = pcbnew.PCB_VIA(b); v.SetPosition(pcbnew.VECTOR2I(MM(p[1]), MM(p[2]))); v.SetWidth(MM(0.6)); v.SetDrill(MM(0.3))
        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(net); b.Add(v)
    elif p[0] == 'SEG':
        L = pcbnew.F_Cu if p[1] == 'F' else pcbnew.B_Cu
        pts = [tuple(map(float, q.split(','))) for q in p[2:]]
        for a, c in zip(pts, pts[1:]):
            t = pcbnew.PCB_TRACK(b); t.SetStart(pcbnew.VECTOR2I(MM(a[0]), MM(a[1]))); t.SetEnd(pcbnew.VECTOR2I(MM(c[0]), MM(c[1])))
            t.SetWidth(MM(w)); t.SetLayer(L); t.SetNet(net); b.Add(t)
b.Save(sys.argv[1]); print('applied')
