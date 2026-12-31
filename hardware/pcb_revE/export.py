#!/usr/bin/python3
# Make the JLCPCB files from out/emobox.kicad_pcb:
#   gerbers + drill (zipped), BOM (JLCPCB format), CPL (placement), hand-solder list.
import csv, os, subprocess, sys, zipfile, collections, importlib
import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
BRD = os.environ.get('BOARD', 'power_board')
B = importlib.import_module(BRD)
OUT = os.path.join(HERE, 'out_' + BRD)
FAB = os.path.join(OUT, 'jlcpcb')
PCB = os.path.join(OUT, 'emobox.kicad_pcb')
os.makedirs(FAB, exist_ok=True)

def run(*a):
    r = subprocess.run(a, capture_output=True, text=True)
    if r.returncode: print(r.stdout, r.stderr); raise SystemExit('failed: ' + ' '.join(a))
    return r.stdout

# ---- gerbers + drill
g = os.path.join(FAB, 'gerbers'); os.makedirs(g, exist_ok=True)
for f in os.listdir(g): os.remove(os.path.join(g, f))
layers = 'F.Cu,B.Cu,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts'
run('kicad-cli', 'pcb', 'export', 'gerbers', '-l', layers, '--subtract-soldermask', '--use-drill-file-origin', '-o', g + '/', PCB)
run('kicad-cli', 'pcb', 'export', 'drill', '--format', 'excellon', '--excellon-separate-th', '--generate-map',
    '--map-format', 'gerberx2', '-o', g + '/', PCB)
zp = os.path.join(FAB, B.NAME + '_gerbers.zip')
with zipfile.ZipFile(zp, 'w', zipfile.ZIP_DEFLATED) as z:
    for f in sorted(os.listdir(g)): z.write(os.path.join(g, f), f)
print('gerbers:', len(os.listdir(g)), 'files ->', os.path.basename(zp))

# ---- BOM + CPL (only parts the factory places: those with an LCSC number)
board = pcbnew.LoadBoard(PCB)
groups = collections.OrderedDict(); cpl = []; hand = []
for fp in sorted(board.GetFootprints(), key=lambda f: (f.GetReference()[0], int(''.join(c for c in f.GetReference() if c.isdigit()) or 0))):
    ref = fp.GetReference()
    if ref.startswith('H'): continue
    lcsc = fp.GetProperty('LCSC') if fp.HasProperty('LCSC') else ''
    name = fp.GetFPID().GetLibItemName().wx_str() if hasattr(fp.GetFPID().GetLibItemName(), 'wx_str') else str(fp.GetFPID().GetLibItemName())
    val = fp.GetValue()
    if val.startswith('DNP'): continue          # not fitted (alternative resistor positions)
    if not lcsc:
        hand.append((ref, val, name)); continue
    key = (val, name, lcsc)
    groups.setdefault(key, []).append(ref)
    pos = fp.GetPosition()
    cpl.append([ref, f'{pcbnew.ToMM(pos.x):.3f}mm', f'{-pcbnew.ToMM(pos.y):.3f}mm',
                'Top' if fp.GetLayer() == pcbnew.F_Cu else 'Bottom', f'{fp.GetOrientationDegrees() % 360:.0f}'])

with open(os.path.join(FAB, '' + B.NAME + '_BOM.csv'), 'w', newline='') as f:
    w = csv.writer(f); w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #'])
    for (val, name, lcsc), refs in groups.items(): w.writerow([val, ','.join(refs), name, lcsc])
with open(os.path.join(FAB, '' + B.NAME + '_CPL.csv'), 'w', newline='') as f:
    w = csv.writer(f); w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation']); w.writerows(cpl)
with open(os.path.join(FAB, '' + B.NAME + '_hand_solder.csv'), 'w', newline='') as f:
    w = csv.writer(f); w.writerow(['Ref', 'What', 'Footprint']); w.writerows(hand)
print(f'BOM: {len(groups)} lines, {len(cpl)} placed parts; hand-solder: {len(hand)} headers')
