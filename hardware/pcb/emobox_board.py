# EMOBOX main board, rev C: the single source of truth.
# Every part (footprint, value, LCSC number), every connection and every position
# is defined here; build.py turns it into a KiCad board, routes it and makes the
# JLCPCB files. Coordinates in mm, origin = board top-left, y grows downwards.

BOARD_W, BOARD_H = 70.0, 52.0

# ---------------------------------------------------------------- GPIO map
# (module pin -> net). ESP32-S3-WROOM-1-N16R8: GPIO35-37 belong to the octal
# PSRAM and are not used; GPIO0/3/45/46 are strapping pins.
ESP_PINS = {
    '1': 'GND', '40': 'GND', '41': 'GND', '2': '+3V3', '3': 'ESP_EN',
    # left side
    '4': 'TOUCH1', '5': 'TOUCH2', '6': 'TOUCH3', '7': 'TOUCH4',          # IO4..IO7 touch (header on the left edge)
    '9': 'I2S_LRCLK', '10': 'I2S_DOUT', '11': 'I2S_DIN',                  # IO16..IO18 (IO15 left free in rev C)
    '12': 'SDA', '13': 'USB_DN', '14': 'USB_DP',                           # IO8, IO19, IO20
    # bottom row
    '15': 'BAT_ADC', '17': 'SCL',                                          # IO3, IO9
    '18': 'SERVO_HIP_L', '19': 'SERVO_HIP_R', '20': 'SERVO_ANK_L', '21': 'SERVO_ANK_R',  # IO10..IO13
    '22': 'LED_DIN', '23': 'IO21', '24': 'CHRG_SENSE', '25': 'AMP_SD',     # IO14, IO21, IO47, IO48
    # right side (next to the display header)
    '27': 'BOOT',                                                          # IO0
    '36': 'I2S_BCLK',                                                      # IO44 (RXD0; rev C: shorter path to mic + amp)
    '31': 'LCD_RST', '32': 'LCD_DC', '33': 'LCD_SCK', '34': 'LCD_MOSI', '35': 'LCD_CS',  # IO38..IO42
    '38': 'LCD_BL', '39': 'IMU_INT',                                       # IO2, IO1 (TX0/RX0 unused: USB is the console)
}

GPIO_TABLE = [  # for the firmware and the docs
    ('IO1', 'Balance sensor interrupt (LSM6DS3TR-C INT1)'),
    ('IO2', 'Display backlight'),
    ('IO3', 'Battery voltage (ADC, half of the cell voltage)'),
    ('IO4-IO7', 'Touch pads 1-4 (built-in touch sensing)'),
    ('IO8 / IO9', 'I2C SDA / SCL: balance sensor + Qwiic port'),
    ('IO10 / IO11', 'Left hip / right hip servo'),
    ('IO12 / IO13', 'Left ankle / right ankle servo'),
    ('IO14', 'RGB status LED'),
    ('IO44 / IO16', 'Sound clock BCLK / LRCLK (speaker amp + mic)'),
    ('IO17', 'Sound out to the amplifier'),
    ('IO18', 'Sound in from the microphone'),
    ('IO19 / IO20', 'USB D- / D+ (program and charge over one cable)'),
    ('IO38-IO42', 'Display: RST, DC, SCK, MOSI, CS'),
    ('IO47', 'Charging status'),
    ('IO48', 'Speaker amp on/off'),
    ('IO21', 'Spare header (with 3.3 V and GND)'),
]

L = '/usr/share/kicad/footprints/'
R0603 = ('Resistor_SMD', 'R_0603_1608Metric')
C0603 = ('Capacitor_SMD', 'C_0603_1608Metric')
C0805 = ('Capacitor_SMD', 'C_0805_2012Metric')
C1206 = ('Capacitor_SMD', 'C_1206_3216Metric')
LED0603 = ('LED_SMD', 'LED_0603_1608Metric')
HDR = lambda n: ('Connector_PinHeader_2.54mm', f'PinHeader_1x{n:02d}_P2.54mm_Vertical')

LCSC_R = {'100': 'C22775', '1k': 'C21190', '1.2k': 'C22765', '4.7k': 'C23162', '5.1k': 'C23186', '10k': 'C25804', '200k': 'C25811',
          '56k': 'C23206', '100k': 'C25803', '150k': 'C22807', '180k': 'C22827', '300k': 'C23024'}
LCSC_C = {'100nF': 'C14663', '10nF': 'C57112', '1uF': 'C1592', '2.2uF': 'C23630', '10uF': 'C15850', '22uF': 'C12891'}

# ref: (footprint, value, LCSC or None (hand-solder), {pad: net}, (x, y, rot), side)
P = {}
def part(ref, fp, value, lcsc, pads, at, side='F'):
    P[ref] = dict(fp=fp, value=value, lcsc=lcsc, pads=pads, at=at, side=side)
def R(ref, val, a, b, at): part(ref, R0603, val, LCSC_R[val], {'1': a, '2': b}, at)
def C(ref, val, a, b, at, fp=None):
    part(ref, fp or (C1206 if val == '22uF' else C0805 if val == '10uF' else C0603), val, LCSC_C[val], {'1': a, '2': b}, at)

# ---------------------------------------------------------------- brain
part('U1', ('RF_Module', 'ESP32-S3-WROOM-1'), 'ESP32-S3-WROOM-1-N16R8', 'C2913202', ESP_PINS, (12.5, 7.4, 0))
C('C1', '10uF', '+3V3', 'GND', (23.6, 3.6, 90))
C('C2', '100nF', '+3V3', 'GND', (23.6, 6.9, 90))
R('R1', '10k', '+3V3', 'ESP_EN', (23.6, 10.0, 90))
C('C3', '1uF', 'ESP_EN', 'GND', (23.6, 13.1, 90))
R('R2', '10k', '+3V3', 'BOOT', (23.6, 16.2, 90))
part('SW1', ('Button_Switch_SMD', 'SW_Push_1P1T_XKB_TS-1187A'), 'RESET', 'C318884', {'1': 'ESP_EN', '2': 'GND'}, (29.0, 23.8, 0))
part('SW2', ('Button_Switch_SMD', 'SW_Push_1P1T_XKB_TS-1187A'), 'BOOT', 'C318884', {'1': 'BOOT', '2': 'GND'}, (37.6, 23.8, 0))

# ---------------------------------------------------------------- USB-C, ESD
part('J1', ('Connector_USB', 'USB_C_Receptacle_HRO_TYPE-C-31-M-12'), 'USB-C', 'C165948',
     {'A4': 'VBUS', 'A9': 'VBUS', 'B4': 'VBUS', 'B9': 'VBUS', 'A1': 'GND', 'A12': 'GND', 'B1': 'GND', 'B12': 'GND',
      'S1': 'GND', 'A5': 'CC1', 'B5': 'CC2', 'A6': 'USB_DP', 'B6': 'USB_DP', 'A7': 'USB_DN', 'B7': 'USB_DN'},
     (11.0, BOARD_H - 3.6, 0))
R('R3', '5.1k', 'CC1', 'GND', (4.6, 41.6, 90))
R('R4', '5.1k', 'CC2', 'GND', (17.4, 41.6, 90))
part('U7', ('Package_TO_SOT_SMD', 'SOT-23-6'), 'USBLC6-2SC6', 'C7519',
     {'1': 'USB_DN', '6': 'USB_DN', '3': 'USB_DP', '4': 'USB_DP', '2': 'GND', '5': 'VBUS'}, (11.0, 35.4, 0))
R('R5', '100k', 'VBUS', 'GND', (6.6, 36.2, 0))

# ---------------------------------------------------------------- charger + power path
part('U4', ('Package_SO', 'HSOP-8-1EP_3.9x4.9mm_P1.27mm_EP2.3x2.3mm_ThermalVias'), 'TP4056', 'C16581',
     {'1': 'GND', '2': 'PROG', '3': 'GND', '4': 'VBUS', '5': 'VBAT', '6': 'STDBY', '7': 'CHRG', '8': 'VBUS', '9': 'GND'},
     (20.6, 34.0, 90))
R('R6', '1.2k', 'PROG', 'GND', (25.6, 31.6, 0))
C('C4', '10uF', 'VBUS', 'GND', (15.6, 36.6, 0))
C('C5', '10uF', 'VBAT', 'GND', (21.2, 40.4, 0))
part('D3', LED0603, 'RED charging', 'C2286', {'1': 'CHRG', '2': 'LEDR_A'}, (26.4, 42.2, 0))
part('D4', LED0603, 'GREEN full', 'C12624', {'1': 'STDBY', '2': 'LEDG_A'}, (26.4, 44.6, 0))
R('R7', '1k', 'VBUS', 'LEDR_A', (22.8, 42.2, 0))
R('R8', '1k', 'VBUS', 'LEDG_A', (22.8, 44.6, 0))
R('R9', '10k', 'CHRG', 'CHRG_SENSE', (26.9, 30.0, 0))
part('D2', ('Diode_SMD', 'D_SMA'), 'SS34', 'C8678', {'1': 'VSYS', '2': 'VBUS'}, (21.4, 28.3, 0))
# rev B: power-path FET is a 6 mOhm PowerPAK part (was AO3401A, 60-85 mOhm): at 5 A the old part
# dropped ~0.3 V and dissipated ~1.5 W in a SOT-23 (simulation, hardware/pcb/sim)
part('Q1', ('Package_SO', 'Vishay_PowerPAK_1212-8_Single'), 'SI7615ADN (power path)', 'C553966',
     {'1': 'VSYS', '2': 'VSYS', '3': 'VSYS', '4': 'VBUS', '5': 'VBAT'}, (20.0, 24.6, 180))
R('R25', '10k', 'VBUS', 'GND', (24.0, 23.6, 90))   # rev B: pulls Q1's gate low as soon as USB is unplugged
# ---------------------------------------------------------------- battery protection
part('J2', ('Connector_JST', 'JST_PH_S2B-PH-SM4-TB_1x02-1MP_P2.00mm_Horizontal'), 'BATTERY 18650', 'C295747',
     {'1': 'VBAT', '2': 'BATN'}, (3.9, 28.0, 270))
part('U5', ('Package_TO_SOT_SMD', 'SOT-23-6'), 'DW01A', 'C351410',
     {'1': 'DW_OD', '2': 'DW_CS', '3': 'DW_OC', '5': 'DW_VCC', '6': 'BATN'}, (9.4, 22.0, 0))
# rev B: two AO8814 (pin-compatible with 8205A) in parallel: ~13 mOhm instead of ~50 mOhm, so the
# DW01A over-current trip moves from ~3 A to >= 5.6 A worst case (simulation, hardware/pcb/sim)
for _q, _x in (('Q3', 12.0), ('Q4', 15.6)):
  part(_q, ('Package_SO', 'TSSOP-8_4.4x3mm_P0.65mm'), 'AO8814', 'C357843',
     {'1': 'DW_DQ', '8': 'DW_DQ', '2': 'BATN', '3': 'BATN', '4': 'DW_OD', '5': 'DW_OC', '6': 'GND', '7': 'GND'},
     (_x, 30.6, 90))
R('R10', '100', 'VBAT', 'DW_VCC', (6.0, 23.6, 90))
C('C6', '100nF', 'DW_VCC', 'BATN', (8.6, 21.6, 0))
R('R11', '1k', 'DW_CS', 'GND', (16.2, 24.6, 0))
# ---------------------------------------------------------------- power switch (load switch)
part('Q2', ('Package_SO', 'Vishay_PowerPAK_1212-8_Single'), 'SI7615ADN (power switch)', 'C553966',
     {'1': 'VSYS', '2': 'VSYS', '3': 'VSYS', '4': 'PWR_G', '5': 'VSW'}, (36.4, 31.0, 0))
R('R12', '100k', 'VSYS', 'PWR_G', (36.4, 34.0, 0))
part('SW3', ('Button_Switch_SMD', 'SW_SPDT_PCM12'), 'POWER', 'C221841', {'1': 'GND', '2': 'PWR_G'}, (33.0, 47.4, 180))
part('J11', HDR(2), 'EXT SWITCH', None, {'1': 'PWR_G', '2': 'GND'}, (24.0, 49.2, 90))
# ---------------------------------------------------------------- 5 V servo / speaker supply (TPS61089)
part('U2', ('Package_DFN_QFN', 'Texas_VQFN-RNR0011A-11'), 'TPS61089', 'C165129',
     {'1': 'FSW5', '2': 'VCC5', '3': 'FB5', '4': 'COMP5', '5': 'GND', '6': '+5V', '7': 'VSW', '8': 'ILIM5',
      '9': 'VSW', '10': 'BOOT5', '11': 'SW5'}, (44.0, 30.4, 0))
part('L1', ('Inductor_SMD', 'L_Taiyo-Yuden_NR-80xx'), '1uH 9.8A', 'C341071', {'1': 'VSW', '2': 'SW5'}, (46.0, 25.4, 90))
C('C7', '22uF', 'VSW', 'GND', (52.0, 32.6, 90))
C('C8', '100nF', 'VSW', 'GND', (50.0, 32.6, 90))
C('C9', '100nF', 'BOOT5', 'SW5', (47.4, 31.4, 0))
C('C10', '2.2uF', 'VCC5', 'GND', (42.6, 35.6, 90))
R('R13', '300k', 'FSW5', 'SW5', (43.2, 32.0, 90))
R('R14', '200k', 'ILIM5', 'GND', (49.6, 36.4, 0))   # rev B: 5.15 A limit, kept below the battery protection trip
R('R15', '180k', '+5V', 'FB5', (40.4, 38.8, 90))
R('R16', '56k', 'FB5', 'GND', (42.2, 38.8, 90))
R('R17', '10k', 'COMP5', 'COMP5_RC', (40.4, 32.6, 90))
C('C11', '10nF', 'COMP5_RC', 'GND', (40.4, 35.6, 90))
C('C12', '22uF', '+5V', 'GND', (45.6, 39.6, 0))
C('C13', '22uF', '+5V', 'GND', (50.2, 39.6, 0))
C('C14', '22uF', '+5V', 'GND', (54.8, 39.6, 0))
part('C15', ('Capacitor_SMD', 'CP_Elec_8x10.5'), '470uF 10V', 'C310836', {'1': '+5V', '2': 'GND'}, (56.8, 33.4, 90))

# ---------------------------------------------------------------- 3.3 V logic supply (TPS63001)
part('U3', ('Package_SON', 'Texas_DRC0010J_ThermalVias'), 'TPS63001', 'C28060',
     {'1': '+3V3', '2': 'SW3B', '3': 'GND', '4': 'SW3A', '5': 'VSW', '6': 'VSW', '7': 'VSW', '8': 'VSW',
      '9': 'GND', '10': '+3V3', '11': 'GND'}, (31.4, 37.4, 0))
part('L2', ('Inductor_SMD', 'L_Taiyo-Yuden_NR-40xx'), '1.5uH 5.2A', 'C98360', {'1': 'SW3A', '2': 'SW3B'}, (28.2, 37.4, 90))
C('C16', '10uF', 'VSW', 'GND', (32.4, 33.8, 0))
C('C17', '22uF', '+3V3', 'GND', (35.8, 39.0, 90))
C('C18', '22uF', '+3V3', 'GND', (38.2, 39.0, 90))
# ---------------------------------------------------------------- battery voltage
R('R18', '100k', 'VBAT', 'BAT_ADC', (15.0, 22.0, 0))
R('R19', '100k', 'BAT_ADC', 'GND', (18.0, 22.0, 0))
C('C19', '100nF', 'BAT_ADC', 'GND', (21.0, 22.0, 0))
# ---------------------------------------------------------------- balance sensor
part('U9', ('Package_LGA', 'LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y'), 'LSM6DS3TR-C', 'C967633',
     {'1': 'GND', '2': 'GND', '3': 'GND', '4': 'IMU_INT', '5': '+3V3', '6': 'GND', '7': 'GND', '8': '+3V3',
      '12': '+3V3', '13': 'SCL', '14': 'SDA'}, (31.0, 11.0, 0))
C('C20', '100nF', '+3V3', 'GND', (34.6, 14.2, 90))
C('C21', '100nF', '+3V3', 'GND', (34.6, 17.4, 90))
R('R20', '4.7k', '+3V3', 'SDA', (27.4, 13.4, 0))
R('R21', '4.7k', '+3V3', 'SCL', (27.4, 15.4, 0))

# ---------------------------------------------------------------- microphone (sound hole through the board)
part('U10', ('Sensor_Audio', 'InvenSense_ICS-43434-6_3.5x2.65mm'), 'ICS-43434', 'C5656610',
     {'1': 'I2S_LRCLK', '2': 'GND', '3': 'GND', '4': 'I2S_BCLK', '5': '+3V3', '6': 'I2S_DIN'}, (28.0, 4.6, 0))
C('C22', '100nF', '+3V3', 'GND', (31.8, 8.0, 0))
R('R22', '100k', 'I2S_DIN', 'GND', (31.8, 10.0, 0))

# ---------------------------------------------------------------- speaker amplifier (5 V, 3 W)
part('U8', ('Package_DFN_QFN', 'TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm'), 'MAX98357A', 'C910544',
     {'1': 'I2S_DOUT', '3': 'GND', '11': 'GND', '15': 'GND', '17': 'GND', '4': 'AMP_SD', '7': '+5V', '8': '+5V',
      '9': 'SPK_P', '10': 'SPK_N', '14': 'I2S_LRCLK', '16': 'I2S_BCLK'}, (45.0, 16.8, 0))
C('C23', '10uF', '+5V', 'GND', (46.6, 18.6, 0))
C('C24', '100nF', '+5V', 'GND', (46.6, 16.6, 0))
R('R23', '100k', 'AMP_SD', 'GND', (42.4, 13.4, 90))
part('J5', ('Connector_JST', 'JST_PH_S2B-PH-SM4-TB_1x02-1MP_P2.00mm_Horizontal'), 'SPEAKER', 'C295747',
     {'1': 'SPK_P', '2': 'SPK_N'}, (BOARD_W - 3.9, 16.2, 90))

# ---------------------------------------------------------------- RGB status LED
part('D1', ('LED_SMD', 'LED_WS2812B-2020_PLCC4_2.0x2.0mm'), 'WS2812B-2020', 'C965555',
     {'4': '+5V', '2': 'GND', '3': 'LED_DIN_R'}, (36.6, 4.6, 0))
R('R24', '100', 'LED_DIN', 'LED_DIN_R', (36.4, 11.4, 0))
C('C25', '100nF', '+5V', 'GND', (39.2, 8.8, 90))

# ---------------------------------------------------------------- connectors to the robot
part('J3', HDR(8), 'DISPLAY GC9A01', None,
     {'1': '+3V3', '2': 'GND', '3': 'LCD_SCK', '4': 'LCD_MOSI', '5': 'LCD_RST', '6': 'LCD_DC', '7': 'LCD_CS', '8': 'LCD_BL'},
     (42.8, 2.6, 270))
SERVO_X = [44.0, 48.0, 52.0, 56.0]
for i, (ref, sig) in enumerate([('J6', 'SERVO_HIP_L'), ('J7', 'SERVO_HIP_R'), ('J8', 'SERVO_ANK_L'), ('J9', 'SERVO_ANK_R')]):
    part(ref, HDR(3), ['HIP L', 'HIP R', 'ANKLE L', 'ANKLE R'][i], None, {'1': 'GND', '2': '+5V', '3': sig}, (SERVO_X[i], 45.0, 0))
part('J4', HDR(5), 'TOUCH 1-4', None, {'1': 'TOUCH1', '2': 'TOUCH2', '3': 'TOUCH3', '4': 'TOUCH4', '5': 'GND'},
     (BOARD_W - 2.6, 25.2, 0))
part('J10', ('Connector_JST', 'JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal'), 'QWIIC I2C', 'C160404',
     {'1': 'GND', '2': '+3V3', '3': 'SDA', '4': 'SCL'}, (BOARD_W - 3.4, 8.0, 90))
part('J12', HDR(3), 'SPARE 3V3 GND IO21', None, {'1': '+3V3', '2': 'GND', '3': 'IO21'},
     (1.6, BOARD_H - 15.0, 0))

# final positions (x, y, rotation) of the larger parts, applied over the defaults above
POS = {
 'J1': (11.0, BOARD_H - 3.6, 0), 'U7': (11.0, 37.6, 0), 'U4': (21.2, 34.8, 90), 'J2': (5.1, 30.0, 270),
 'U5': (12.4, 24.6, 0), 'Q3': (12.0, 30.6, 90), 'U2': (46.0, 34.6, 0), 'U3': (32.4, 37.4, 0),
 'U9': (31.2, 15.4, 0), 'U10': (28.4, 8.8, 0), 'U8': (46.0, 13.4, 0), 'J5': (BOARD_W - 5.4, 18.2, 90),
 'D1': (36.4, 8.8, 0), 'J3': (46.6, 2.6, 270), 'J4': (1.6, 37.6, 0), 'J10': (BOARD_W - 3.4, 9.0, 90), 'C15': (61.4, 32.2, 90),
 'J12': (50.8, 2.6, 90),
}
for _r, _at in POS.items():
    P[_r]['at'] = _at

HOLES = [(BOARD_W - 2.6, 2.6), (19.4, BOARD_H - 3.0), (BOARD_W - 2.6, BOARD_H - 2.6)]

# net classes: name -> (track width, via diameter, via drill) in mm
CLASSES = {
    # width chosen so the trace can still reach 0.5 mm-pitch pins; the big currents
    # are carried by the copper pours in POWER_POURS on top of these traces
    'Batt':  (1.0, 0.8, 0.4, ['VBAT']),    # rev B: battery feed carries up to ~5.5 A peaks
    'Power': (0.4, 0.6, 0.3, ['BATN', 'DW_DQ', 'VSYS', 'VSW', 'VBUS', '+5V', 'SW5', 'GND', 'SW3A', 'SW3B']),
    'Mid':   (0.3, 0.6, 0.3, ['+3V3', 'SPK_P', 'SPK_N']),
}

# copper pours (net, layer, polygon) for the high-current paths, added after routing
# short fixed traces drawn before routing: (ref, pad) -> (ref, pad), width, layer
# (ref, pad, width, [(dx, dy) steps from the pad centre in mm]); the last point lands in the exposed pad
PREROUTE = [
    ('U3', '3', 0.3, [(0.9, 0)]), ('U3', '9', 0.25, [(-1.1, 0)]),              # TPS63001 ground pins
    ('U4', '3', 0.4, [(0, -1.7)]), ('U4', '1', 0.4, [(0, -1.7), (1.2, 0)]),    # TP4056 GND and TEMP
    ('L2', '1', 0.4, [(1.6, -0.9), (1.2, 0)]), ('L2', '2', 0.4, [(1.6, 0.9), (1.2, 0)]),  # TPS63001 inductor
    ('J3', '1', 0.3, [(4.2, 0)]),
    ('U3', '1', 0.3, [(0, -1.2), (2.8, 0), (0, 1.2)]),                         # TPS63001 VOUT -> FB, over the top
    ('U1', '4', 0.2, [(-2.15, 0), ('via',), (0, 31.6)]),                      # TOUCH1 down the left edge
    ('U2', '2', 0.25, [(-1.22, 0), (0, 2.05), (-1.0, 0)]),                    # TPS61089 VCC -> C10
    ('U2', '9', 0.3, [(1.4, 0), (0.8, -0.97), (0.62, 0)]),                    # TPS61089 VIN -> C8
    ('C16', '2', 0.3, [(0.9, 0), ('via',)]),                                   # C16 ground straight to the plane
    ('U3', '8', 0.25, [(0, 1.0)]), ('U3', '5', 0.25, [(0, 1.2), (2.8, 0), (0, -1.2)]),  # VIN pins 5..8 joined                                              # 3.3 V display -> spare header
    # USB-C: the plug fits both ways, so D- (A7, B7) and D+ (A6, B6) are joined at the socket:
    # D- over the top, D+ underneath through two small vias
    ('J1', 'A7', 0.2, [(0, -1.85), (-1.0, 0), (0, 1.85)]),
    ('J1', 'A6', 0.2, [(0, -1.1), ('via',), (1.0, 0), ('via',), (0, 1.1)]),
]

POWER_POURS = [
    ('VSYS', 'F.Cu', [(20.9, 22.9), (22.5, 22.9), (22.5, 26.45), (25.4, 26.45), (25.4, 29.2), (35.9, 29.2), (35.9, 32.0),
                      (34.3, 32.0), (33.6, 32.4), (19.0, 32.4), (18.0, 30.2), (18.0, 26.5), (20.9, 26.5)]),
    ('VSW', 'F.Cu', [(36.4, 28.9), (41.2, 20.8), (51.0, 20.8), (51.0, 29.4), (53.4, 29.6), (53.4, 31.0), (38.6, 31.0),
                     (38.6, 33.2), (34.2, 35.4), (29.2, 35.4), (29.2, 34.2), (33.6, 32.9), (36.4, 32.9)]),
    ('+5V', 'B.Cu', [(43.0, 37.0), (58.2, 37.0), (58.2, 26.0), (66.2, 26.0), (66.2, 40.6), (58.0, 49.4), (42.4, 49.4)]),
    # rev B: battery negative from the connector to both protection FETs
    ('BATN', 'F.Cu', [(7.4, 30.2), (9.0, 30.2), (9.8, 32.7), (17.4, 32.7), (17.4, 35.2), (7.4, 35.2)]),
]

# silkscreen labels (text, x, y, rotation, height mm), added after routing
LABELS = [
    ('EMOBOX  rev C', 37.0, 50.6, 0, 1.2),
    ('mechnerve', 56.0, 50.6, 0, 0.9),
    ('BATTERY', 2.2, 36.2, 90, 0.8), ('+', 1.4, 27.0, 0, 0.9),
    ('SPEAKER', 64.6, 12.2, 0, 0.8),
    ('DISPLAY', 37.6, 5.0, 0, 0.8),
    ('3V3 G IO21', 53.3, 5.0, 0, 0.7),
    ('QWIIC', 66.6, 4.4, 0, 0.8),
    ('TOUCH', 1.8, 35.8, 0, 0.7),
    ('HIP L', 44.0, 42.6, 0, 0.7), ('HIP R', 48.0, 42.6, 0, 0.7),
    ('ANK L', 52.0, 42.6, 0, 0.7), ('ANK R', 56.0, 42.6, 0, 0.7),
    ('G + S', 50.0, 51.0, 0, 0.7),
    ('POWER', 33.0, 45.0, 0, 0.8), ('EXT SW', 25.2, 47.0, 0, 0.7),
    ('RESET', 29.0, 20.6, 0, 0.8), ('BOOT', 37.6, 20.6, 0, 0.8),
    ('CHG', 29.2, 42.2, 0, 0.6), ('FULL', 29.4, 44.6, 0, 0.6),
    ('MIC', 28.4, 11.4, 0, 0.6),
]
