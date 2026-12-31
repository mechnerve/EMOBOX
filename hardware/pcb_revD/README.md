# EMOBOX boards, rev D: camera + two smaller boards

> **Newer:** rev E keeps this design but makes every plug fit the printed head: see [`hardware/pcb_revE`](../pcb_revE/README.md).

Rev D splits the single 70 x 52 mm rev C board into **two boards joined by one 14-wire cable**
and adds an **OV2640 camera**. Every rev C feature is kept: touch pads, balance sensor (with its
alert pin), screen backlight dimming, charging status, battery level, mic, speaker, RGB light,
Qwiic port and a spare output.

| Board | Size | Sits | What is on it |
|---|---|---|---|
| **Brain** | 60 x 46 mm | upright, behind the round screen | ESP32-S3-WROOM-1-N16R8, OV2640 camera socket + 2.8 V / 1.2 V supplies + 24 MHz clock, PCA9685 servo chip, 3.3 V supply (TPS63001), balance sensor, mic, 3 W speaker amp, RGB light, reset/boot buttons, plugs for screen, touch, Qwiic, spare, speaker |
| **Power** | 56 x 36 mm | flat, where the charger and boost modules were | USB-C (charging + USB data), TP4056 charger, DW01A + 2 x AO8814 protection, power path, power switch, TPS61089 5 V servo supply, battery level divider, 4 servo plugs |

Both are 2-layer boards, 1.6 mm, 1 oz copper. Each passes the full KiCad rule check with **0 errors and
0 unconnected items** (only silkscreen notes are left; JLCPCB trims those). All holes are 0.3 mm or
larger and all via pads 0.5 mm or larger (JLCPCB 2-layer standard).

![brain](docs/EMOBOX_brain_revD_top.png)
![power](docs/EMOBOX_power_revD_top.png)

## How the camera fits in without losing anything

The ESP32-S3 has 30 usable pins (GPIO 35-37 belong to its PSRAM). Rev C used 25; the camera needs 12
more. Rev D frees them by moving the slow outputs to a **PCA9685** (I2C, address 0x40):

| PCA9685 channel | Use |
|---|---|
| 0-3 | servos: hip L, hip R, ankle L, ankle R (50 Hz, 12-bit, ~0.5 deg steps) |
| 4 | screen reset |
| 5 | speaker amp on/off |
| 6 / 7 | camera power-down / reset |
| 8 | spare PWM output (on the SPARE header: a 5th servo or a light) |

The camera clock comes from a 24 MHz oscillator on the board, so it needs no pin either. The backlight
stays on a real ESP32 pin (IO43) because the PCA9685 runs at 50 Hz for the servos and would flicker.

### ESP32-S3 pin map (brain board)

| GPIO | Use |
|---|---|
| 1 | balance sensor alert (LSM6DS3TR-C INT1) |
| 2 | charging status (from the power board) |
| 3 | battery voltage (half the cell, from the power board) |
| 4-7 | touch pads 1-4 |
| 8 / 9 | I2C SDA / SCL: camera control (0x30), PCA9685 (0x40), balance sensor (0x6A), Qwiic |
| 10-17 | camera data D0-D7 (OV2640 Y2-Y9) |
| 18 / 21 / 38 | camera VSYNC / HREF / PCLK |
| 39 / 40 | sound clock BCLK / LRCLK |
| 41 / 42 | sound out (amp) / in (mic) |
| 43 | screen backlight (PWM) |
| 44 / 45 | screen CS / DC |
| 47 / 48 | screen SCK / MOSI |
| 46 | RGB light |
| 19 / 20 | USB D- / D+ (USB-C is on the power board, through the cable) |
| 0 | BOOT button |

Strapping pins are safe: IO45 and IO46 only drive inputs (screen DC, LED data), IO3 only reads the
battery, IO0 is the BOOT button. `EMOBOX_Firmware/config.h` already has this map, and the firmware
drives the servos, screen reset, amp and camera lines through the PCA9685 (`pca9685.h`).

### The 14-wire cable (JST SH 1.0 mm, pin 1 to pin 1, ~100 mm)

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1, 2 | +5 V (amp, LED) | 9 | charging status |
| 3, 5, 8 | GND | 10 | battery level |
| 4 | VSW (switched battery/USB, for the 3.3 V supply) | 11-14 | servo signals hip L, hip R, ankle L, ankle R |
| 6 / 7 | USB D+ / D- | | |

Buy "same direction" (A-A) SH cables, or crimp them; pin 1 must meet pin 1.

### Camera

Any OV2640 module with the common **24-pin 0.5 mm ribbon** sold for ESP32-CAM / ESP32-S3 camera
boards fits (same pinout as `J13` in the schematic). A **75 mm ribbon** lets the lens sit in a hole above
the screen while the socket stays on the brain board. The socket (JUSHUO AFC07-S24FCA-00) has
**bottom contacts**: the ribbon goes in with its gold contacts facing the board. The camera gets
2.8 V and 1.2 V from its own small regulators and 3.3 V for its I/O. It starts powered down; the
firmware turns it on when it is used. ESP32-S3 can run face detection on it (esp-who / esp32-camera),
which is what lets the robot follow a face like EMO.

## Checks that were run

- **Rule check** (KiCad DRC, both boards): 0 errors, 0 unconnected. Reports: `docs/DRC_*.txt`.
- **Cross-board check** (`check_design.py`, output in `docs/design_checks.txt`): every cable signal is
  used on both boards, no part pin is left on a one-pin net, all 30 usable GPIOs are assigned with no
  PSRAM pin used, strapping pins only drive inputs, no I2C address clash.
- **3.3 V budget**: ESP32-S3 radio peak 355 mA + camera 120 mA + clock 15 mA + screen 40 mA + PCA9685
  10 mA = about 540 mA, against ~800 mA available from the TPS63001 even with a nearly empty cell.
  The VSW cable pin then carries about 680 mA (rated 1 A).
- **Camera regulators**: the 1.2 V one drops 2.1 V at ~60 mA, about 0.13 W in a SOT-23: fine.
- **Copper for the big currents** (`check_current.py`, output in `docs/current_check.txt`): the power
  board's battery, switch and 5 V paths are traces widened after routing plus copper pours that
  follow them. Typical copper width along those paths is 2-3 mm (5-7 A at a 20 C rise for 1 oz);
  the narrowest points are short necks at the 0.5 mm-pitch converter pins. Good for the servos'
  usual 1.5-3 A with short 5 A surges, as rev B/C.
- **Power supply simulation**: the battery, protection and 5 V converter are the same parts and values
  as rev B/C, so the cycle-by-cycle results in `hardware/pcb/sim/` still hold (no protection trip when
  all four servos start; worst corner 5.5 A against a 5.6 A trip).
- **Firmware**: builds for both the ESP32-C3 robot and this ESP32-S3 board on GitHub.

## Ordering 5 sets at JLCPCB

Order the two boards as **two separate PCB + assembly orders** (one zip each):

1. **PCB**: upload `fab/brain/EMOBOX_brain_revD_gerbers.zip`, then repeat with
   `fab/power/EMOBOX_power_revD_gerbers.zip`. 2 layers, 1.6 mm, **1 oz**, quantity **5**,
   HASL lead-free or ENIG.
2. **Assembly**: top side, **Standard** (the RGB light and the camera socket need it), quantity **5**.
   JLCPCB may add break-off rails because the boards are small; accept them.
3. Upload that board's `*_BOM.csv` and `*_CPL.csv`. Every line must show *confirmed* with enough
   stock.
4. `fab/EMOBOX_revD_ORDER_5_sets.csv` lists both boards: quantity per board, for 5 boards, how much
   stock to look for, the parts to watch and a drop-in alternate for each, and everything you buy
   yourself (camera, cable, headers, JST cables, speaker, cells, servos, screens).

Parts to look at closely on the JLCPCB parts page: ESP32-S3 module (stock swings; N8R8 is a drop-in
with 8 MB flash), 1 uH and 1.5 uH inductors, the 24 MHz oscillator (any 3.3 V 3.2 x 2.5 mm CMOS
oscillator with pin 1 = enable fits), JST PH and SH connectors, WS2812B-2020.

## Known limits, read before ordering

- **Not built or tested yet.** Build one set first: check the 3.3 V and 5 V rails, then the camera
  picture, then all four servos moving, before building the other four.
- **The head needs new mounts.** The current head v3.1 was made for the module build (ESP32-C3,
  charger and boost boards). Rev D needs a camera hole and lens holder above the screen, a slot for
  the brain board behind the screen and a seat for the power board. That is a separate 3D change.
- **Firmware**: servos, screen reset, amp and camera power lines already work through the PCA9685.
  Camera features (face following, photos), sound, touch and the balance sensor still need firmware.
- The ribbon socket's latch tabs are not connected to ground on purpose (they are mechanical only).

## Rebuilding the boards

`brain_board.py` and `power_board.py` hold every part, value, LCSC number, connection and position;
`common.py` holds the cable pin-out shared by both. With Linux, KiCad 7, Java and Freerouting 1.9:

```
BOARD=power_board ./route.sh     # place, Freerouting, finish, DRC, ground stitching
BOARD=power_board ./post.sh      # drill sizes, solid ground pads, widen power traces, extra ground vias
BOARD=power_board python3 pours.py   # power board only: pours that follow the high-current traces
BOARD=power_board python3 export.py; BOARD=power_board python3 schematic.py; BOARD=power_board python3 render.py
```

(same with `BOARD=brain_board`). Freerouting does not always finish every link the same way; the
routed boards in `kicad/` are the reference. A few links were finished by hand with `maze.py` +
`apply_route.py`: on the brain board, the balance sensor's inner ground pins and one 3.3 V link to
R21 were re-routed so the 3.3 V trace no longer fenced the ground in.
