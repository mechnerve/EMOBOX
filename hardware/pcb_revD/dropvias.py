# delete the vias a DRC report lists as dangling (left stranded inside a power pour)
import sys, re, pcbnew
pcb, rpt = sys.argv[1], sys.argv[2]
txt = open(rpt).read(); pts = []
for blk in re.findall(r'^\[via_dangling\]:(.*?)(?=^\[|\Z)', txt, re.M | re.S):
    for m in re.finditer(r'@\(([-\d.]+) mm, ([-\d.]+) mm\): Via', blk): pts.append((float(m.group(1)), float(m.group(2))))
b = pcbnew.LoadBoard(pcb); TO = pcbnew.ToMM; n = 0
for t in list(b.GetTracks()):
    if t.Type() == pcbnew.PCB_VIA_T and any(abs(TO(t.GetPosition().x) - x) < 0.01 and abs(TO(t.GetPosition().y) - y) < 0.01 for x, y in pts):
        b.Delete(t); n += 1
pcbnew.ZONE_FILLER(b).Fill(b.Zones()); pcbnew.SaveBoard(pcb, b); print('dangling vias removed', n)
