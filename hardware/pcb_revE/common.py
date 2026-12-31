# Shared helpers for the two EMOBOX rev D boards (brain + power).
L = '/usr/share/kicad/footprints/'
R0603 = ('Resistor_SMD', 'R_0603_1608Metric')
C0603 = ('Capacitor_SMD', 'C_0603_1608Metric')
C0805 = ('Capacitor_SMD', 'C_0805_2012Metric')
C1206 = ('Capacitor_SMD', 'C_1206_3216Metric')
LED0603 = ('LED_SMD', 'LED_0603_1608Metric')
HDR = lambda n: ('Connector_PinHeader_2.54mm', f'PinHeader_1x{n:02d}_P2.54mm_Vertical')
SH14 = ('Connector_JST', 'JST_SH_SM14B-SRSS-TB_1x14-1MP_P1.00mm_Horizontal')
PH2 = ('Connector_JST', 'JST_PH_S2B-PH-SM4-TB_1x02-1MP_P2.00mm_Horizontal')
LCSC_R = {'0': 'C21189', '22': 'C23345', '100': 'C22775', '1k': 'C21190', '1.2k': 'C22765', '4.7k': 'C23162', '5.1k': 'C23186', '10k': 'C25804',
          '200k': 'C25811', '56k': 'C23206', '100k': 'C25803', '180k': 'C22827', '300k': 'C23024'}
LCSC_C = {'100nF': 'C14663', '10nF': 'C57112', '1uF': 'C1592', '2.2uF': 'C23630', '10uF': 'C15850', '22uF': 'C12891'}

# 14-pin board-to-board cable (JST SH 1.0 mm, pin 1 to pin 1, ~100 mm). Same pin list on both boards.
CABLE = {'1': '+5V', '2': '+5V', '3': 'GND', '4': 'VSW', '5': 'GND', '6': 'USB_DP', '7': 'USB_DN', '8': 'GND',
         '9': 'CHRG_SENSE', '10': 'BAT_ADC', '11': 'SERVO_HIP_L', '12': 'SERVO_HIP_R', '13': 'SERVO_ANK_L',
         '14': 'SERVO_ANK_R', 'MP': 'GND'}

def make(P):
    def part(ref, fp, value, lcsc, pads, at, side='F'):
        P[ref] = dict(fp=fp, value=value, lcsc=lcsc, pads=pads, at=at, side=side)
    def R(ref, val, a, b, at): part(ref, R0603, val, LCSC_R[val], {'1': a, '2': b}, at)
    def C(ref, val, a, b, at, fp=None):
        part(ref, fp or (C1206 if val == '22uF' else C0805 if val == '10uF' else C0603), val, LCSC_C[val], {'1': a, '2': b}, at)
    return part, R, C
