# EMOBOX rev D - BRAIN board (stands behind the round screen; camera looks out above the screen).
# ESP32-S3 + OV2640 camera, PCA9685 servo/IO chip, 3.3 V supply, mic, speaker amp, balance sensor,
# RGB light, screen/touch/Qwiic/spare plugs and the 14-pin cable to the power board.
from common import *
NAME = 'EMOBOX_brain_revE'
TITLE = 'EMOBOX brain board rev E'
BOARD_W, BOARD_H = 56.0, 42.0
P = {}
part, R, C = make(P)

# ---- GPIO map (module pin -> net). GPIO35-37 belong to the octal PSRAM; 0/3/45/46 are strapping pins:
# 45/46 only drive inputs (screen DC, LED data) so they never fight the boot straps.
ESP_PINS = {
    '1': 'GND', '40': 'GND', '41': 'GND', '2': '+3V3', '3': 'ESP_EN',
    '4': 'TOUCH1', '5': 'TOUCH2', '6': 'TOUCH3', '7': 'TOUCH4',            # IO4..IO7 built-in touch
    '8': 'CAM_D5', '9': 'CAM_D6', '10': 'CAM_D7', '11': 'CAM_VSYNC',        # IO15..IO18
    '12': 'SDA', '13': 'USB_DN', '14': 'USB_DP',                             # IO8, IO19, IO20
    '15': 'BAT_ADC', '16': 'LED_DIN', '17': 'SCL',                           # IO3, IO46, IO9
    '18': 'CAM_D0', '19': 'CAM_D1', '20': 'CAM_D2', '21': 'CAM_D3', '22': 'CAM_D4',  # IO10..IO14
    '23': 'CAM_HREF', '24': 'LCD_P3', '25': 'LCD_P4', '26': 'I2S_DIN',      # IO21, IO47, IO48, IO45 (mic data: R22 holds the strap low)
    '27': 'BOOT',                                                            # IO0
    '31': 'CAM_PCLK', '32': 'I2S_BCLK', '33': 'I2S_LRCLK', '34': 'I2S_DOUT', '35': 'LCD_P7',  # IO38..IO42
    '36': 'LCD_P6', '37': 'LCD_P8', '38': 'CHRG_SENSE', '39': 'LCD_P5',      # IO44, IO43, IO2, IO1
}
GPIO_TABLE = [
    ('IO1', 'Screen socket pin 5 (RES by default)'), ('IO2', 'Charging status (from the power board)'),
    ('IO3', 'Battery voltage (half of the cell, from the power board)'), ('IO4-IO7', 'Touch pads 1-4'),
    ('IO8 / IO9', 'I2C SDA / SCL: camera control, servo chip (0x40), balance sensor (0x6A), Qwiic'),
    ('IO10-IO17', 'Camera data D0-D7 (OV2640 Y2-Y9)'), ('IO18 / IO21 / IO38', 'Camera VSYNC / HREF / PCLK'),
    ('IO39 / IO40', 'Sound clock BCLK / LRCLK'), ('IO41 / IO45', 'Sound out (amp) / in (mic)'),
    ('IO47 / IO48', 'Screen socket pins 3 / 4 (SCL / SDA by default)'), ('IO44 / IO42', 'Screen socket pins 6 / 7 (DC / CS by default)'),
    ('IO43', 'Screen socket pin 8 (BLK backlight PWM by default)'),
    ('IO46', 'RGB status LED'), ('IO19 / IO20', 'USB D- / D+ (USB-C on the power board)'), ('IO0', 'BOOT button'),
]
PCA_TABLE = [('LED0-LED3', 'Servos: hip L, hip R, ankle L, ankle R (50 Hz, 12-bit)'), ('LED4', 'Spare (free)'),
             ('LED5', 'Speaker amp on/off'), ('LED6', 'Camera power-down'), ('LED7', 'Camera reset'),
             ('LED8', 'Spare PWM output (spare header)')]

# ---- ESP32-S3 (antenna over the top edge, nothing under it)
part('U1', ('RF_Module', 'ESP32-S3-WROOM-1'), 'ESP32-S3-WROOM-1-N16R8', 'C2913202', ESP_PINS, (BOARD_W - 10.3, 7.0, 0))
C('C1', '10uF', '+3V3', 'GND', (33.6, 4.6, 90))
C('C2', '100nF', '+3V3', 'GND', (33.6, 8.2, 90))
R('R1', '10k', '+3V3', 'ESP_EN', (33.6, 11.4, 90))
C('C3', '1uF', 'ESP_EN', 'GND', (33.6, 14.6, 90))
R('R2', '10k', '+3V3', 'BOOT', (33.6, 17.8, 90))
part('SW1', ('Button_Switch_SMD', 'SW_Push_1P1T_XKB_TS-1187A'), 'RESET', 'C318884', {'1': 'ESP_EN', '2': 'GND'}, (31.0, 28.4, 0))
part('SW2', ('Button_Switch_SMD', 'SW_Push_1P1T_XKB_TS-1187A'), 'BOOT', 'C318884', {'1': 'BOOT', '2': 'GND'}, (31.0, 34.4, 0))
C('C32', '100nF', 'BAT_ADC', 'GND', (21.6, 31.2, 0))

# ---- camera: OV2640 module on a 24-pin 0.5 mm ribbon (same pinout as ESP32-CAM / ESP32-S3-EYE modules)
CAM = {'2': 'GND', '3': 'SDA', '4': 'CAM_2V8', '5': 'SCL', '6': 'CAM_RST', '7': 'CAM_VSYNC', '8': 'CAM_PWDN',
       '9': 'CAM_HREF', '10': 'CAM_1V2', '11': '+3V3', '12': 'CAM_D7', '13': 'CAM_XCLK', '14': 'CAM_D6', '15': 'GND',
       '16': 'CAM_D5', '17': 'CAM_PCLK', '18': 'CAM_D4', '19': 'CAM_D0', '20': 'CAM_D3', '21': 'CAM_D1', '22': 'CAM_D2',
       'MP': None}      # ribbon latch tabs: mechanical only
part('J13', ('Connector_FFC-FPC', 'Jushuo_AFC07-S24FCA-00_1x24-1MP_P0.50_Horizontal'), 'CAMERA OV2640', 'C262567', CAM, (11.5, 3.4, 180))
part('U11', ('Package_TO_SOT_SMD', 'SOT-23-3'), 'XC6206P282MR (2.8 V)', 'C347374', {'1': 'GND', '2': 'CAM_2V8', '3': '+3V3'}, (24.4, 7.2, 0))
part('U12', ('Package_TO_SOT_SMD', 'SOT-23-3'), 'XC6206P122MR (1.2 V)', 'C424699', {'1': 'GND', '2': 'CAM_1V2', '3': '+3V3'}, (29.4, 7.2, 0))
C('C26', '1uF', 'CAM_2V8', 'GND', (24.4, 10.4, 0))
C('C27', '1uF', 'CAM_1V2', 'GND', (29.4, 10.4, 0))
C('C28', '100nF', '+3V3', 'GND', (27.0, 2.0, 0))
part('Y1', ('Oscillator', 'Oscillator_SMD_Abracon_ASE-4Pin_3.2x2.5mm'), '24MHz 3.3V oscillator', 'C295524',
     {'1': '+3V3', '2': 'GND', '3': 'CAM_XCLK', '4': '+3V3'}, (23.4, 2.4, 0))
C('C29', '100nF', '+3V3', 'GND', (30.2, 2.0, 0))

# ---- PCA9685: 4 servos + screen reset + amp on/off + camera power-down/reset + spare (address 0x40)
PCA = {str(i): 'GND' for i in (1, 2, 3, 4, 5, 14, 23, 24, 25)}
PCA.update({'6': 'PWM_HIP_L', '7': 'PWM_HIP_R', '8': 'PWM_ANK_L', '9': 'PWM_ANK_R', '11': 'AMP_SD',
            '12': 'CAM_PWDN', '13': 'CAM_RST', '15': 'SPARE_PWM', '26': 'SCL', '27': 'SDA', '28': '+3V3'})
part('U13', ('Package_SO', 'TSSOP-28_4.4x9.7mm_P0.65mm'), 'PCA9685PW', 'C2678753', PCA, (6.0, 13.0, 0))
C('C30', '100nF', '+3V3', 'GND', (11.0, 8.8, 90))
for i, (sig, pwm) in enumerate([('SERVO_HIP_L', 'PWM_HIP_L'), ('SERVO_HIP_R', 'PWM_HIP_R'), ('SERVO_ANK_L', 'PWM_ANK_L'), ('SERVO_ANK_R', 'PWM_ANK_R')]):
    R(f'R{30 + i}', '100', pwm, sig, (12.0, 11.6 + 1.6 * i, 0))     # series resistors: protect the outputs on the long cable

# ---- 3.3 V logic supply (TPS63001 buck-boost, from the switched battery/USB rail)
part('U3', ('Package_SON', 'Texas_DRC0010J_ThermalVias'), 'TPS63001', 'C28060',
     {'1': '+3V3', '2': 'SW3B', '3': 'GND', '4': 'SW3A', '5': 'VSW', '6': 'VSW', '7': 'VSW', '8': 'VSW',
      '9': 'GND', '10': '+3V3', '11': 'GND'}, (25.0, 17.4, 0))
part('L2', ('Inductor_SMD', 'L_Taiyo-Yuden_NR-40xx'), '1.5uH 5.2A', 'C98360', {'1': 'SW3A', '2': 'SW3B'}, (29.8, 17.4, 90))
C('C16', '10uF', 'VSW', 'GND', (25.0, 13.6, 0))
C('C17', '22uF', '+3V3', 'GND', (24.6, 21.6, 0))
C('C18', '22uF', '+3V3', 'GND', (29.4, 21.6, 0))

# ---- balance sensor
part('U9', ('Package_LGA', 'LGA-14_3x2.5mm_P0.5mm_LayoutBorder3x4y'), 'LSM6DS3TR-C', 'C967633',
     {'1': 'GND', '2': 'GND', '3': 'GND', '5': '+3V3', '6': 'GND', '7': 'GND', '8': '+3V3',
      '12': '+3V3', '13': 'SCL', '14': 'SDA'}, (17.4, 10.6, 0))
C('C20', '100nF', '+3V3', 'GND', (17.0, 14.0, 0))
C('C21', '100nF', '+3V3', 'GND', (20.4, 14.0, 90))
R('R20', '4.7k', '+3V3', 'SDA', (20.4, 7.6, 0))
R('R21', '4.7k', '+3V3', 'SCL', (21.0, 10.6, 90))

# ---- microphone (sound hole through the board)
part('U10', ('Sensor_Audio', 'InvenSense_ICS-43434-6_3.5x2.65mm'), 'ICS-43434', 'C5656610',
     {'1': 'I2S_LRCLK', '2': 'GND', '3': 'GND', '4': 'I2S_BCLK', '5': '+3V3', '6': 'I2S_DIN'}, (17.4, 23.6, 0))
C('C22', '100nF', '+3V3', 'GND', (17.4, 27.0, 0))
R('R22', '100k', 'I2S_DIN', 'GND', (20.8, 27.0, 0))

# ---- speaker amplifier (5 V from the power board, 3 W)
part('U8', ('Package_DFN_QFN', 'TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm'), 'MAX98357A', 'C910544',
     {'1': 'I2S_DOUT', '3': 'GND', '11': 'GND', '15': 'GND', '17': 'GND', '4': 'AMP_SD', '7': '+5V', '8': '+5V',
      '9': 'SPK_P', '10': 'SPK_N', '14': 'I2S_LRCLK', '16': 'I2S_BCLK'}, (40.6, 26.6, 0))
C('C23', '10uF', '+5V', 'GND', (40.6, 30.6, 0))
C('C24', '100nF', '+5V', 'GND', (37.2, 26.6, 90))
R('R23', '100k', 'AMP_SD', 'GND', (44.0, 26.6, 90))
part('J5', PH2, 'SPEAKER', 'C295747', {'1': 'SPK_P', '2': 'SPK_N', 'MP': None}, (BOARD_W - 5.1, 33.0, 90))

# ---- RGB status light (5 V)
part('D1', ('LED_SMD', 'LED_WS2812B-2020_PLCC4_2.0x2.0mm'), 'WS2812B-2020', 'C965555',
     {'4': '+5V', '2': 'GND', '3': 'LED_DIN_R'}, (25.0, 26.2, 0))
R('R24', '100', 'LED_DIN', 'LED_DIN_R', (25.0, 29.0, 0))
C('C25', '100nF', '+5V', 'GND', (25.0, 31.4, 0))

# ---- plugs
part('J20', SH14, 'TO POWER', 'C20089339', dict(CABLE), (14.2, BOARD_H - 3.3, 0))
# screen socket: 8-pin female header on the BOTTOM, right under the display's own pins, so the display plugs straight in.
# Pins 3-8 each go to an ESP32 GPIO, so any maker's signal order is set in firmware; pins 1/2 power order is picked by
# two 0-ohm resistors (GND, VCC fitted; swap to R42/R43 for VCC, GND modules).
part('J3', ('Connector_PinSocket_2.54mm', 'PinSocket_1x08_P2.54mm_Vertical'), 'DISPLAY SOCKET 1x8 female', None,
     {'1': 'LCD_P1', '2': 'LCD_P2', '3': 'LCD_P3', '4': 'LCD_P4', '5': 'LCD_P5', '6': 'LCD_P6', '7': 'LCD_P7', '8': 'LCD_P8'},
     (9.0, 13.4, 0), side='B')
R('R40', '0', 'LCD_P1', 'GND', (14.0, 26.0, 90))
R('R41', '0', 'LCD_P2', '+3V3', (15.6, 26.0, 90))
part('R42', R0603, 'DNP 0R (VCC first)', None, {'1': 'LCD_P1', '2': '+3V3'}, (14.0, 29.2, 90))
part('R43', R0603, 'DNP 0R (VCC first)', None, {'1': 'LCD_P2', '2': 'GND'}, (15.6, 29.2, 90))
part('J4', ('Connector_JST', 'JST_SH_SM05B-SRSS-TB_1x05-1MP_P1.00mm_Horizontal'), 'TOUCH 1-4', 'C136657',
     {'1': 'TOUCH1', '2': 'TOUCH2', '3': 'TOUCH3', '4': 'TOUCH4', '5': 'GND', 'MP': 'GND'}, (46.0, 40.0, 0))
part('J10', ('Connector_JST', 'JST_SH_SM04B-SRSS-TB_1x04-1MP_P1.00mm_Horizontal'), 'QWIIC I2C', 'C160404',
     {'1': 'GND', '2': '+3V3', '3': 'SDA', '4': 'SCL', 'MP': 'GND'}, (BOARD_W - 3.3, 24.4, 90))
part('J12', ('Connector_JST', 'JST_SH_SM03B-SRSS-TB_1x03-1MP_P1.00mm_Horizontal'), 'SPARE 3V3 GND PWM', 'C160403', {'1': '+3V3', '2': 'GND', '3': 'SPARE_PWM', 'MP': 'GND'}, (47.0, BOARD_H - 2.2, 90))

HOLES = [(2.6, 35.2), (43.0, 35.0), (12.6, 32.0)]

CLASSES = {
    'Power': (0.4, 0.6, 0.3, ['VSW', '+5V', 'GND', 'SW3A', 'SW3B']),
    'Mid':   (0.3, 0.6, 0.3, ['+3V3', 'SPK_P', 'SPK_N']),
}
PREROUTE = [
    # ground spine down the left edge (bottom layer): the camera bus fences the top-left corner off otherwise
    ('U9', '6', 0.2, [(0.5, 0)]), ('U9', '7', 0.25, [(0, 1.1), ('via',)]),      # IMU inner ground pins: own via (else boxed in by 3V3)
    ('U3', '3', 0.3, [(0.9, 0)]), ('U3', '9', 0.25, [(-1.1, 0)]),
    ('U3', '1', 0.3, [(0, -1.2), (2.8, 0), (0, 1.2)]),
    ('U3', '8', 0.25, [(0, 1.0)]), ('U3', '5', 0.25, [(0, 1.2), (2.8, 0), (0, -1.2)]),
]
POWER_POURS = []
LABELS = [('EMOBOX brain rev D', 9.0, 27.6, 0, 1.0)]
LOGO = None
GND_VIA_TARGETS = [('U13', '1', 1), ('U13', '14', 1), ('U3', '11', 2), ('C17', '2', 2), ('C18', '2', 2), ('U8', '17', 2), ('C23', '2', 2), ('U1', '41', 4), ('J20', 'MP', 2)]
WIDEN = {n: (0.8, 0.6, 0.5) for n in ('VSW', '+5V', '+3V3', 'SW3A', 'SW3B', 'GND', 'SPK_P', 'SPK_N')}

# ---- rev D layout spread: the 56 x 42 mm first try was too tight for 2 layers (the camera bus
# fenced parts of the ground off), so every position is scaled out to 60 x 46 mm.
_SX, _SY = 60.0 / BOARD_W, 46.0 / BOARD_H
for _p in P.values():
    _x, _y, _r = _p['at']; _p['at'] = (round(_x * _SX, 2), round(_y * _SY, 2), _r)
HOLES = [(round(x * _SX, 2), round(y * _SY, 2)) for x, y in HOLES]
LABELS = [(t, round(x * _SX, 2), round(y * _SY, 2), r, h) for t, x, y, r, h in LABELS]
BOARD_W, BOARD_H = 60.0, 46.0
COVER_LEFT_TITLE = 'What each pin of the ESP32-S3 does'
COVER_LEFT = GPIO_TABLE + [('PCA9685 ' + a, b) for a, b in PCA_TABLE]
SCH_PAGES = [
    ('1  ESP32-S3 module, reset and boot, 3.3 V supply', ['U1', 'C1', 'C2', 'R1', 'C3', 'R2', 'SW1', 'SW2', 'C32', 'U3', 'L2', 'C16', 'C17', 'C18']),
    ('2  Camera: OV2640 ribbon socket, 2.8 V / 1.2 V supplies, 24 MHz clock', ['J13', 'U11', 'U12', 'C26', 'C27', 'C28', 'C29', 'Y1']),
    ('3  PCA9685: servos, screen reset, amp and camera control', ['U13', 'C30', 'R30', 'R31', 'R32', 'R33']),
    ('4  Balance sensor, microphone, speaker amp, RGB light', ['U9', 'C20', 'C21', 'R20', 'R21', 'U10', 'C22', 'R22', 'U8', 'C23', 'C24', 'R23', 'J5', 'D1', 'R24', 'C25']),
    ('5  Plugs: power cable, screen, touch, Qwiic, spare', ['J20', 'J3', 'J4', 'J10', 'J12']),
]

# ---- rev E placement (60 x 46 mm, absolute): screen socket under the display pins, every plug opening downward,
# three corner holes for M2 screws into the head's front wall.
_AT = {
    'J3': (9.75, 14.11, 180),            # display pins: x 20.25, z 82.5 +/- 8.89 in the head
    'U13': (4.9, 17.5, 0),
    'R40': (12.86, 20.6, 0), 'R41': (12.86, 22.2, 0), 'R42': (12.86, 23.8, 0), 'R43': (12.86, 25.4, 0),
    'J12': (4.2, 42.4, 0), 'J20': (16.6, 42.4, 0), 'J5': (31.0, 40.8, 0), 'J10': (40.6, 42.4, 0), 'J4': (49.6, 42.4, 0),
    'SW1': (4.6, 26.0, 0), 'SW2': (52.2, 29.4, 0),
}
for _r, _a in _AT.items(): P[_r]['at'] = _a
HOLES = [(2.6, 9.0), (2.6, 36.0), (57.4, 36.0)]
LABELS = [('EMOBOX brain rev E', 16.0, 33.6, 0, 1.0)]
