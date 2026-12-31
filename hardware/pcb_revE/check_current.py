# Trace current check (IPC-2221, outer layer, 1 oz copper, 20 C rise) for the high-current nets.
# Narrow necks shorter than 2 mm next to fine-pitch pins are reported but not failed: they heat little.
import sys, math, collections, pcbnew
TO = pcbnew.ToMM
NEED = {'power_board': {'VBAT': 5.5, 'BATN': 5.5, 'DW_DQ': 5.5, 'VSYS': 5.5, 'VSW': 5.2, '+5V': 4.0, 'SW5': 5.2, 'VBUS': 1.2},
        'brain_board': {'VSW': 0.8, '+3V3': 0.6, '+5V': 1.2, 'SW3A': 1.2, 'SW3B': 1.2}}
def amps(w_mm, dT=20.0, oz=1.0):
    area = w_mm / 0.0254 * oz * 1.378            # mil^2
    return 0.048 * dT ** 0.44 * area ** 0.725
for B, need in NEED.items():
    b = pcbnew.LoadBoard(f'out_{B}/emobox.kicad_pcb')
    zones = collections.defaultdict(float)
    for z in b.Zones():
        if not z.GetIsRuleArea(): zones[z.GetNetname()] += TO(TO(z.GetFilledArea()))
    print(f'== {B}')
    for net, I in need.items():
        segs = [t for t in b.GetTracks() if t.GetNetname() == net and t.Type() != pcbnew.PCB_VIA_T]
        if not segs: print(f'   {net:6s} no traces'); continue
        long_bad = [(TO(t.GetWidth()), TO(t.GetLength())) for t in segs if amps(TO(t.GetWidth())) < I and TO(t.GetLength()) > 2.0]
        short_bad = [t for t in segs if amps(TO(t.GetWidth())) < I and TO(t.GetLength()) <= 2.0]
        wmin = min(TO(t.GetWidth()) for t in segs)
        print(f'   {net:6s} {I:4.1f} A  widest {max(TO(t.GetWidth()) for t in segs):.2f} mm  narrowest {wmin:.2f} mm ({amps(wmin):.1f} A)'
              f'  long narrow runs: {len(long_bad)}  short necks: {len(short_bad)}' + (f'  pour {zones[net]:.0f} mm2' if zones.get(net) else ''))
        for w, l in long_bad[:4]: print(f'        {w:.2f} mm x {l:.1f} mm carries {amps(w):.1f} A')
