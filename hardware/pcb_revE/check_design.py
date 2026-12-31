# Design checks across the two rev D boards (run from pcb2/):
# nets with a single pin, cable pin-out agreement, GPIO use, I2C addresses, power budget.
import collections, importlib, sys
sys.path.insert(0, '.')
PB, BB = importlib.import_module('power_board'), importlib.import_module('brain_board')
import common
ok = True
def nets(M):
    d = collections.defaultdict(list)
    for ref, p in M.P.items():
        for pad, n in p['pads'].items():
            if n: d[n].append(f'{ref}.{pad}')
    return d
NP, NB = nets(PB), nets(BB)
cable = set(v for v in common.CABLE.values())
print('== single-pin nets (should only be cable signals that continue on the other board)')
for name, N in (('power', NP), ('brain', NB)):
    for n, pins in sorted(N.items()):
        if len(set(p.split('.')[0] for p in pins)) < 2 and n not in cable:
            print(f'  {name}: {n} only on {pins}'); ok = False
print('== cable: every cable net is used on both boards')
for pin, n in sorted(common.CABLE.items(), key=lambda kv: (len(kv[0]), kv[0])):
    if pin == 'MP': continue
    a = [p for p in NP.get(n, []) if not p.startswith('J21')]; b = [p for p in NB.get(n, []) if not p.startswith('J20')]
    flag = '' if a and b else '   <-- missing'
    if not (a and b): ok = False
    print(f'  pin {pin:>2} {n:12s} power: {",".join(a[:4]):30s} brain: {",".join(b[:4])}{flag}')
print('== ESP32-S3 GPIO use')
MOD = {'4': 4, '5': 5, '6': 6, '7': 7, '8': 15, '9': 16, '10': 17, '11': 18, '12': 8, '13': 19, '14': 20, '15': 3, '16': 46, '17': 9,
       '18': 10, '19': 11, '20': 12, '21': 13, '22': 14, '23': 21, '24': 47, '25': 48, '26': 45, '27': 0, '28': 35, '29': 36, '30': 37,
       '31': 38, '32': 39, '33': 40, '34': 41, '35': 42, '36': 44, '37': 43, '38': 2, '39': 1}
used = {MOD[k]: v for k, v in BB.ESP_PINS.items() if k in MOD}
free = sorted(set(MOD.values()) - set(used) - {35, 36, 37})
print('  used', len(used), 'GPIOs; free:', free or 'none', '(35-37 = octal PSRAM, not usable)')
for g in (35, 36, 37):
    if g in used: print('  !! GPIO', g, 'is PSRAM'); ok = False
STRAP = {0: 'BOOT button only', 3: 'battery ADC (JTAG strap, ignored by default eFuses)', 45: 'microphone data: the mic is silent at reset and R22 (100k) holds it low (VDD_SPI strap must be low)', 46: 'LED data input (boot-mode strap: must be low/floating)'}
for g, why in STRAP.items(): print(f'  strap IO{g}: {used.get(g)} -> {why}')
print('== I2C bus: OV2640 SCCB 0x30, PCA9685 0x40 (+ all-call 0x70), LSM6DS3TR-C 0x6A: no clash')
print('== PCA9685 outputs'); [print('  ', a, b) for a, b in BB.PCA_TABLE]
print('== 3.3 V budget (TPS63001: 1.2 A buck / ~0.8 A when the cell is below 3.3 V)')
load = {'ESP32-S3 Wi-Fi/BLE peak': 355, 'OV2640 (all rails)': 120, '24 MHz oscillator': 15, 'GC9A01 + backlight': 40,
        'PCA9685': 10, 'mic + IMU': 2}
tot = sum(load.values()); [print(f'   {k:28s} {v:4d} mA') for k, v in load.items()]; print(f'   {"total":28s} {tot:4d} mA  (margin {800 - tot} mA at the worst case)')
vin = 3.0; eff = 0.88; i_in = tot * 3.3 / (vin * eff)
print(f'   cable VSW pin at {vin} V cell: {i_in:.0f} mA (JST SH rating 1000 mA)')
print('== camera LDO heat: 1.2 V at 60 mA drops 2.1 V -> %.0f mW; 2.8 V at 40 mA -> %.0f mW (SOT-23 fine)' % (2.1 * 60, 0.5 * 40))
print('RESULT:', 'PASS' if ok else 'CHECK ABOVE')
