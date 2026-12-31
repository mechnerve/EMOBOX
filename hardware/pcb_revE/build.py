#!/usr/bin/python3
# Build the EMOBOX board: place parts, assign nets, set up 2 layers and net classes.
# stage 'place'  -> out/emobox.kicad_pcb (unrouted) + out/emobox.dsn for Freerouting
# stage 'finish' -> import out/emobox.ses, add copper pours, fill, save
import sys, os, importlib
import pcbnew
from pcbnew import VECTOR2I, FromMM as MM

sys.path.insert(0, os.path.dirname(__file__))
B = importlib.import_module(os.environ.get('BOARD', 'power_board'))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out_' + os.environ.get('BOARD', 'power_board'))
os.makedirs(OUT, exist_ok=True)
PCB = os.path.join(OUT, 'emobox.kicad_pcb')


def outline(board):
    W, H = B.BOARD_W, B.BOARD_H
    r = 2.0  # rounded corners
    pts = []
    import math
    def arc(cx, cy, a0):
        for k in range(7):
            a = math.radians(a0 + k * 15)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    arc(W - r, H - r, 0); arc(r, H - r, 90); arc(r, r, 180); arc(W - r, r, 270)
    for i in range(len(pts)):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        a, b = pts[i], pts[(i + 1) % len(pts)]
        s.SetStart(VECTOR2I(MM(a[0]), MM(a[1]))); s.SetEnd(VECTOR2I(MM(b[0]), MM(b[1])))
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(MM(0.1)); board.Add(s)


def zone(board, net, layer, prio=0, margin=0.4, poly=None, solid=False):
    W, H = B.BOARD_W, B.BOARD_H
    z = pcbnew.ZONE(board)
    z.SetLayer(layer); z.SetNet(net); z.SetAssignedPriority(prio)
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THT_THERMAL)
    z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    z.SetThermalReliefGap(MM(0.3)); z.SetThermalReliefSpokeWidth(MM(0.4))
    z.SetLocalClearance(MM(0.25)); z.SetMinThickness(MM(0.3))
    for x, y in poly or [(margin, margin), (W - margin, margin), (W - margin, H - margin), (margin, H - margin)]:
        z.AppendCorner(VECTOR2I(MM(x), MM(y)), -1)
    if solid: z.SetPadConnection(pcbnew.ZONE_CONNECTION_FULL)
    board.Add(z)
    return z


def write_project():
    # net classes live in the project file; KiCad loads them with the board
    import json
    classes = [{'name': 'Default', 'track_width': 0.2, 'clearance': 0.15, 'via_diameter': 0.6, 'via_drill': 0.3,
                'diff_pair_gap': 0.2, 'diff_pair_width': 0.2, 'microvia_diameter': 0.3, 'microvia_drill': 0.1,
                'wire_width': 6, 'bus_width': 12, 'line_style': 0, 'schematic_color': 'rgba(0, 0, 0, 0.000)',
                'pcb_color': 'rgba(0, 0, 0, 0.000)'}]
    patterns = []
    for cname, (w, vd, vdr, members) in B.CLASSES.items():
        c = dict(classes[0]); c.update(name=cname, track_width=w, clearance=0.15, via_diameter=vd, via_drill=vdr)
        classes.append(c)
        patterns += [{'netclass': cname, 'pattern': m} for m in members]
    pro = {'board': {'design_settings': {'rules': {
               'min_clearance': 0.15, 'min_track_width': 0.15, 'min_via_diameter': 0.5, 'min_via_annular_width': 0.1,
               'min_through_hole_diameter': 0.3, 'min_hole_to_hole': 0.25, 'min_copper_edge_clearance': 0.5,
               'min_hole_clearance': 0.2, 'min_microvia_diameter': 0.2, 'min_microvia_drill': 0.1,
               'min_silk_clearance': 0.0, 'min_text_height': 0.6, 'min_text_thickness': 0.1, 'solder_mask_min_width': 0.0},
               'defaults': {'board_outline_line_width': 0.1}}}, 'meta': {'filename': 'emobox.kicad_pro', 'version': 1},
           'net_settings': {'classes': classes, 'meta': {'version': 3}, 'net_colors': None,
                            'netclass_assignments': None, 'netclass_patterns': patterns}}
    json.dump(pro, open(os.path.join(OUT, 'emobox.kicad_pro'), 'w'), indent=2)


def place():
    board = pcbnew.BOARD()
    board.SetCopperLayerCount(2)                               # rev C: 2-layer board
    ds = board.GetDesignSettings()
    ds.SetCopperLayerCount(2)
    ds.m_TrackMinWidth = MM(0.15); ds.m_ViasMinSize = MM(0.5); ds.m_MinThroughDrill = MM(0.3)
    ds.m_MinClearance = MM(0.15); ds.m_CopperEdgeClearance = MM(0.5)
    ns = ds.m_NetSettings
    dflt = ns.m_DefaultNetClass
    dflt.SetTrackWidth(MM(0.2)); dflt.SetClearance(MM(0.15)); dflt.SetViaDiameter(MM(0.6)); dflt.SetViaDrill(MM(0.3))

    outline(board)
    nets = {}
    def net(name):
        if name not in nets:
            n = pcbnew.NETINFO_ITEM(board, name); board.Add(n); nets[name] = n
        return nets[name]

    for ref, p in B.P.items():
        lib, name = p['fp']
        fp = pcbnew.FootprintLoad(B.L + lib + '.pretty', name)
        if fp is None: raise SystemExit(f'footprint missing: {lib}:{name}')
        fp.SetReference(ref); fp.SetValue(p['value'])
        fp.SetProperty('LCSC', p['lcsc'] or '')
        x, y, rot = p['at']
        board.Add(fp)
        fp.SetPosition(VECTOR2I(MM(x), MM(y)))
        fp.SetOrientationDegrees(rot)
        if p['side'] == 'B': fp.Flip(fp.GetPosition(), False)
        for pad in fp.Pads():
            n = p['pads'].get(pad.GetNumber())
            if n: pad.SetNet(net(n))
        # keep reference text small and on silk
        fp.Reference().SetTextSize(VECTOR2I(MM(0.8), MM(0.8))); fp.Reference().SetTextThickness(MM(0.12))
        fp.Value().SetVisible(False)

    for i, (x, y) in enumerate(B.HOLES):
        h = pcbnew.FootprintLoad(B.L + 'MountingHole.pretty', 'MountingHole_2.2mm_M2')
        h.SetReference(f'H{i+1}'); h.SetPosition(VECTOR2I(MM(x), MM(y))); board.Add(h)

    W, H, e = B.BOARD_W, B.BOARD_H, 0.7
    for (x0, y0, x1, y1) in [(0, 0, W, e), (0, H - e, W, H), (0, 0, e, H), (W - e, 0, W, H)]:
        k = pcbnew.ZONE(board); k.SetIsRuleArea(True); k.SetDoNotAllowTracks(True); k.SetDoNotAllowVias(True)
        k.SetDoNotAllowCopperPour(False); k.SetDoNotAllowPads(False); k.SetDoNotAllowFootprints(False)
        ls = pcbnew.LSET()
        for L in (pcbnew.F_Cu, pcbnew.B_Cu): ls.AddLayer(L)
        k.SetLayerSet(ls)
        for x, y in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]: k.AppendCorner(VECTOR2I(MM(x), MM(y)), -1)
        board.Add(k)
    fps = {f.GetReference(): f for f in board.GetFootprints()}
    def padpos(ref, num):
        ps = [p for p in fps[ref].Pads() if p.GetNumber() == num]
        if num in ('11', '9') and len(ps) > 1:                 # exposed pad: use the SMD one (centre)
            ps = [p for p in ps if p.GetAttribute() == pcbnew.PAD_ATTRIB_SMD] or ps
        return ps[0]
    for ref, num, w, steps in B.PREROUTE:
        a = padpos(ref, num); pt = a.GetPosition(); layer = pcbnew.F_Cu
        for st in steps:
            if st[0] == 'via':
                v = pcbnew.PCB_VIA(board); v.SetPosition(pt); v.SetWidth(MM(0.5)); v.SetDrill(MM(0.3))
                v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(a.GetNet()); v.SetLocked(True); board.Add(v)
                layer = pcbnew.B_Cu if layer == pcbnew.F_Cu else pcbnew.F_Cu
                continue
            nx = VECTOR2I(pt.x + MM(st[0]), pt.y + MM(st[1]))
            t = pcbnew.PCB_TRACK(board); t.SetStart(pt); t.SetEnd(nx)
            t.SetWidth(MM(w)); t.SetLayer(layer); t.SetNet(a.GetNet()); t.SetLocked(True); board.Add(t)
            pt = nx
    board.BuildConnectivity()
    pcbnew.SaveBoard(PCB, board)
    write_project()
    print('placed', len(B.P), 'parts,', len(nets), 'nets')
    return board


def dsn():
    board = pcbnew.LoadBoard(PCB)
    ok = pcbnew.ExportSpecctraDSN(board, os.path.join(OUT, 'emobox.dsn'))
    print('dsn exported', ok)


def import_ses(board, path):
    # Freerouting session: (network_out (net NAME (wire (path LAYER W x y ...)) (via PADSTACK x y)))
    import re
    txt = open(path).read()
    res = float(re.search(r'\(resolution um (\d+)\)', txt).group(1))
    k = 1000.0 / res                       # file units -> KiCad nm
    layers = {board.GetLayerName(l): l for l in range(pcbnew.PCB_LAYER_ID_COUNT)}
    layers.update({'F.Cu': pcbnew.F_Cu, 'B.Cu': pcbnew.B_Cu})
    body = txt[txt.index('(network_out'):]
    n_t = n_v = 0
    for m in re.finditer(r'\(net "?([^"\s)]+)"?\s(.*?)(?=\n\s*\(net |\Z)', body, re.S):
        net = board.FindNet(m.group(1))
        if net is None: print('unknown net', m.group(1)); continue
        blk = m.group(2)
        for w in re.finditer(r'\(path (\S+) ([\d.]+)\s+([-\d.\s]+)\)', blk):
            layer = layers[w.group(1)]; width = int(float(w.group(2)) * k)
            v = [float(x) for x in w.group(3).split()]
            pts = [(int(v[i] * k), int(-v[i + 1] * k)) for i in range(0, len(v) - 1, 2)]
            for a, b in zip(pts, pts[1:]):
                t = pcbnew.PCB_TRACK(board); t.SetStart(VECTOR2I(*a)); t.SetEnd(VECTOR2I(*b))
                t.SetWidth(width); t.SetLayer(layer); t.SetNet(net); board.Add(t); n_t += 1
        for vv in re.finditer(r'\(via "?Via\[0-\d\]_(\d+):(\d+)_um"? ([-\d.]+) ([-\d.]+)', blk):
            via = pcbnew.PCB_VIA(board)
            via.SetPosition(VECTOR2I(int(float(vv.group(3)) * k), int(-float(vv.group(4)) * k)))
            via.SetWidth(MM(int(vv.group(1)) / 1000)); via.SetDrill(MM(int(vv.group(2)) / 1000))
            via.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); via.SetNet(net); board.Add(via); n_v += 1
    return n_t, n_v


def finish():
    board = pcbnew.LoadBoard(os.path.join(OUT, 'emobox_placed.kicad_pcb'))
    n_t, n_v = import_ses(board, os.path.join(OUT, 'emobox.ses'))
    print('ses imported:', n_t, 'track segments,', n_v, 'vias')
    gnd = board.FindNet('GND')
    NETS = {n: board.FindNet(n) for n, _, _ in B.POWER_POURS}   # look nets up before any fill
    LAY = {'F.Cu': pcbnew.F_Cu, 'B.Cu': pcbnew.B_Cu}
    for net, layer, poly in B.POWER_POURS:          # wide copper for the high-current paths
        zone(board, NETS[net], LAY[layer], 5, poly=poly, solid=True)
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        zone(board, gnd, layer, 1)
    fill(board)
    for text, x, y, rot, h in B.LABELS:              # connector names on the silkscreen
        t = pcbnew.PCB_TEXT(board); t.SetText(text); t.SetLayer(pcbnew.F_SilkS)
        t.SetPosition(VECTOR2I(MM(x), MM(y))); t.SetTextAngleDegrees(rot)
        t.SetTextSize(VECTOR2I(MM(h), MM(h))); t.SetTextThickness(MM(max(0.12, h * 0.15))); board.Add(t)
    n = grid_stitch(board, gnd)
    print('grid stitching:', n, 'ground vias')
    fill(board)
    pcbnew.SaveBoard(PCB, board)
    print('zones filled')


def fill(board):
    board.BuildConnectivity()
    pcbnew.ZONE_FILLER(board).Fill(board.Zones())
    board.BuildConnectivity()


def stitch_pieces(board, gnd):
    # any piece of a ground pour with no via in it gets one, at the first free spot inside it
    code = gnd.GetNetCode()
    vias = [t.GetPosition() for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T and t.GetNetCode() == code]
    others = [t for t in board.GetTracks() if t.GetNetCode() != code]
    pads = [p for p in board.GetPads() if p.GetNetCode() != code or p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH]
    vias += [p.GetPosition() for p in board.GetPads() if p.GetNetCode() == code and p.GetAttribute() == pcbnew.PAD_ATTRIB_PTH]
    drills = [(p.GetPosition(), p.GetDrillSize().x / 2) for p in board.GetPads() if p.GetDrillSize().x > 0] + \
             [(t.GetPosition(), t.GetDrill() / 2) for t in board.GetTracks() if t.Type() == pcbnew.PCB_VIA_T]
    allL = [pcbnew.F_Cu, pcbnew.B_Cu]
    n = 0
    for z in list(board.Zones()):
        if z.GetNetCode() != code or z.GetIsRuleArea() or False: continue
        L = z.GetLayer(); polys = z.GetFilledPolysList(L)
        for i in range(polys.OutlineCount()):
            ch = polys.Outline(i)
            if any(ch.PointInside(v) for v in vias): continue
            bb = ch.BBox(); placed = False
            y = bb.GetTop() + MM(0.4)
            while y < bb.GetBottom() and not placed:
                x = bb.GetLeft() + MM(0.4)
                while x < bb.GetRight() and not placed:
                    pt = VECTOR2I(int(x), int(y))
                    if ch.PointInside(pt) and polys.Contains(pt, -1, MM(0.24)) and \
                       all((d - pt).EuclideanNorm() > r + MM(0.15 + 0.3) for d, r in drills) and \
                       not any(it.IsOnLayer(LL) and it.GetEffectiveShape(LL).Collide(pt, MM(0.41)) for it in others + pads for LL in allL):
                        v = pcbnew.PCB_VIA(board); v.SetPosition(pt); v.SetWidth(MM(0.5)); v.SetDrill(MM(0.3))
                        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(gnd); board.Add(v)
                        vias.append(pt); drills.append((pt, MM(0.15))); n += 1; placed = True
                    x += MM(0.1)
                y += MM(0.1)
    return n


def grid_stitch(board, gnd, pitch=3.0):
    # ground vias on a grid wherever there is ground copper on both outer layers and room
    code = gnd.GetNetCode()
    zs = {L: [z for z in board.Zones() if z.GetNetCode() == code and z.GetLayer() == L] for L in (pcbnew.F_Cu, pcbnew.B_Cu)}
    others = [t for t in board.GetTracks() if t.GetNetCode() != code]
    pads = [p for p in board.GetPads() if p.GetNetCode() != code or p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH]
    drills = [p.GetPosition() for p in board.GetPads() if p.GetDrillSize().x > 0]
    gv = [t for t in board.GetTracks() if t.GetNetCode() == code and t.Type() == pcbnew.PCB_VIA_T]
    allL = [pcbnew.F_Cu, pcbnew.B_Cu]
    n = 0
    y = 1.6
    while y < B.BOARD_H - 1.4:
        x = 1.6 + (0.0 if int(y / pitch) % 2 == 0 else pitch / 2)
        while x < B.BOARD_W - 1.4:
            pt = VECTOR2I(MM(x), MM(y))
            inside = all(any(z.GetFilledPolysList(L).Contains(pt) for z in zs[L]) for L in zs)
            if inside:
                ok = True
                for it in others + pads:
                    for L in allL:
                        if it.IsOnLayer(L) and it.GetEffectiveShape(L).Collide(pt, MM(0.3 + 0.2)):
                            ok = False; break
                    if not ok: break
                if ok and all((v.GetPosition() - pt).EuclideanNorm() > MM(1.0) for v in gv) and \
                        all((d - pt).EuclideanNorm() > MM(0.9) for d in drills):
                    v = pcbnew.PCB_VIA(board); v.SetPosition(pt); v.SetWidth(MM(0.6)); v.SetDrill(MM(0.3))
                    v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(gnd); board.Add(v); gv.append(v); n += 1
            x += pitch
        y += pitch * 0.866
    return n


def unconnected_ground_pads(rpt):
    import re
    txt = open(rpt).read()
    want = set()
    for blk in re.findall(r'^\[unconnected_items\]:(.*?)(?=^\[|\Z)', txt, re.M | re.S):
        for m in re.finditer(r'Pad (\S+) \[GND\] of (\S+) on', blk):
            want.add((m.group(2), m.group(1)))
    return want


def stitch_ground(board, want, gnd):
    """Add a via (to the bottom ground pour) next to each listed ground pad."""
    import math
    code = gnd.GetNetCode()
    edge = board.GetBoardEdgesBoundingBox()
    others = [t for t in board.GetTracks() if t.GetNetCode() != code]
    opads = [p for p in board.GetPads() if p.GetNetCode() != code]
    holes = [p for p in board.GetPads() if p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH]
    vr, cl = MM(0.3), MM(0.18)
    def free(pt, layers, extra):
        for t in others:
            for L in layers:
                if t.IsOnLayer(L) and t.GetEffectiveShape(L).Collide(pt, extra): return False
        for p in opads + holes:
            for L in layers:
                if p.IsOnLayer(L) and p.GetEffectiveShape(L).Collide(pt, extra): return False
        return True
    added = 0
    cands = [(fp.GetReference(), pad) for fp in board.GetFootprints() for pad in fp.Pads()]
    for ref, pad in cands:
        if pad.GetNetCode() != code or pad.GetAttribute() != pcbnew.PAD_ATTRIB_SMD: continue
        if ref in ('U2', 'U3', 'U4'): continue          # these ground through their exposed pad
        if (ref, pad.GetNumber()) not in want: continue
        c = pad.GetPosition(); sz = pad.GetSize(); r0 = max(sz.x, sz.y) / 2 + MM(0.5)
        done = False
        for rr in (r0, r0 + MM(0.4), r0 + MM(0.8)):
            for k in range(16):
                a = 2 * math.pi * k / 16
                pt = VECTOR2I(int(c.x + rr * math.cos(a)), int(c.y + rr * math.sin(a)))
                if not (edge.GetLeft() + MM(0.8) < pt.x < edge.GetRight() - MM(0.8) and edge.GetTop() + MM(0.8) < pt.y < edge.GetBottom() - MM(0.8)): continue
                allL = [pcbnew.F_Cu, pcbnew.B_Cu]
                if not free(pt, allL, vr + cl): continue
                ok = all(free(VECTOR2I(int(c.x + (pt.x - c.x) * f), int(c.y + (pt.y - c.y) * f)), [pad.GetLayer()], MM(0.2) + cl)
                         for f in (0.35, 0.55, 0.75, 0.9))
                if not ok: continue
                v = pcbnew.PCB_VIA(board); v.SetPosition(pt); v.SetWidth(MM(0.6)); v.SetDrill(MM(0.3))
                v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetNet(gnd); board.Add(v)
                t = pcbnew.PCB_TRACK(board); t.SetStart(c); t.SetEnd(pt); t.SetWidth(MM(0.4)); t.SetLayer(pad.GetLayer()); t.SetNet(gnd); board.Add(t)
                others_note = None
                added += 1; done = True; break
            if done: break
    return added


def stitch():
    # separate step: a DRC report (written by drc.py in its own process) lists ground pads still open
    board = pcbnew.LoadBoard(PCB)
    gnd = board.FindNet('GND')
    added = stitch_ground(board, unconnected_ground_pads(sys.argv[2]), gnd)
    added += stitch_pieces(board, gnd)
    fill(board)
    pcbnew.SaveBoard(PCB, board)
    print('ground vias added:', added)


if __name__ == '__main__':
    if len(sys.argv) < 2: raise SystemExit('give a stage: place | dsn | finish | stitch')
    stage = sys.argv[1]
    {'place': place, 'dsn': dsn, 'finish': finish, 'stitch': stitch, 'pro': write_project}[stage]()
