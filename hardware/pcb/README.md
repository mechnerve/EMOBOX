# EMOBOX main board, rev A

One 70 × 52 mm, 4-layer board that replaces the ESP32-C3 Super Mini, the charger
module, the MT3608 boost module and the loose wiring. Everything is defined in
`emobox_board.py` (parts, LCSC numbers, connections, positions); `build.py` makes the
KiCad board, Freerouting routes it, and `export.py` makes the JLCPCB files.

## What is on it

| Block | Part | Why |
|---|---|---|
| Brain | ESP32-S3-WROOM-1-N16R8 (16 MB flash, 8 MB PSRAM) | enough pins for everything, built-in touch, memory for sound and AI, Wi-Fi + Bluetooth. Antenna hangs over the top edge |
| USB-C | HRO TYPE-C-31-M-12 + USBLC6-2SC6 | charging **and** programming over one cable (native USB, no adapter) |
| Charger | TP4056, 1 A | red LED = charging, green = full; status also on GPIO47 |
| Battery protection | DW01A + 8205A | cuts off on over-charge, over-discharge and short circuit |
| Power path | SS34 + AO3401A | runs from USB when plugged in; charges with the robot switched off |
| Power switch | AO3401A load switch + slide switch, or your panel switch on EXT SW | the switch only carries a tiny control current, so it never limits the servos |
| 5 V supply | TPS61089, 1 µH, 470 µF + 3 × 22 µF | ~3 A for 4 servos + speaker + LED (the MT3608 was a ~1 A part; servo current dips were a likely cause of resets) |
| 3.3 V supply | TPS63001 buck-boost | steady 3.3 V from 4.2 V down to 3.0 V; separate from the servo supply |
| Balance sensor | LSM6DS3TR-C (accelerometer + gyroscope) | tilt and fall detection. Same job as an MPU6050, current part, not counterfeit-prone |
| Microphone | ICS-43434 digital (I²S) | hears through the small hole in the board |
| Speaker | MAX98357A 3 W amp, JST-PH plug | 4–8 Ω speaker |
| Status light | WS2812B-2020 RGB LED | |
| Battery level | 100k/100k divider on GPIO1 | |

## Connectors

| Label | Pins | Goes to |
|---|---|---|
| DISPLAY (J3) | 3V3, GND, SCL, SDA, RES, DC, CS, BLK | GC9A01 round display (same order as the module's header) |
| HIP L / HIP R / ANK L / ANK R (J6–J9) | GND, +5V, signal (top to bottom: G + S) | servo plugs: brown, red, orange |
| BATTERY (J2) | +, − | 18650 holder (JST-PH 2.0) |
| SPEAKER (J5) | +, − | speaker (JST-PH 2.0) |
| TOUCH (J4) | T1–T4, GND | copper tape or foil pads inside the head/body |
| QWIIC (J10) | GND, 3V3, SDA, SCL | extra I²C sensors |
| SPARE (J12) | 3V3, GND, TX, RX, IO21 | serial log / extra pin |
| EXT SW (J11) | 2 pins | your existing panel switch (leave the on-board switch OFF) |

## GPIO map

| GPIO | Use |
|---|---|
| 1 | balance sensor interrupt |
| 2 | display backlight |
| 3 | battery voltage (half of the cell) |
| 4, 5, 6, 7 | touch pads 1–4 |
| 8 / 9 | I²C SDA / SCL |
| 10 / 11 | hip left / right |
| 12 / 13 | ankle left / right |
| 14 | RGB LED |
| 15 / 16 | sound BCLK / LRCLK |
| 17 | sound to the amplifier |
| 18 | sound from the microphone |
| 19 / 20 | USB D− / D+ |
| 38, 39, 40, 41, 42 | display RST, DC, SCK, MOSI, CS |
| 47 | charging status (low = charging) |
| 48 | amplifier on/off |
| TX0, RX0, 21 | spare header |

The firmware already knows this map: `EMOBOX_Firmware/config.h` switches to it when it is
built for the ESP32-S3.

## Ordering at JLCPCB

1. **PCB**: upload `EMOBOX_mainboard_revA_gerbers.zip`. Choose 4 layers, 1.6 mm, any
   colour, *HASL lead-free* or *ENIG*. Minimum via hole 0.2 mm is needed (the regulators'
   thermal vias); JLCPCB's 4-layer service supports it.
2. Turn on **PCB Assembly**, top side, *Standard* (the RGB LED is a Standard-only part).
3. Upload `EMOBOX_mainboard_revA_BOM.csv` and `EMOBOX_mainboard_revA_CPL.csv`.
4. **Check the placement preview carefully**: JLCPCB sometimes shows chips turned 90° or
   180° (KiCad and JLCPCB number rotations differently for some footprints). Look at the pin-1
   dot of U1–U10, Q1–Q3, D1–D4 and the USB-C. Fix any in the preview; their engineers also review it.
5. The pin headers (display, servos, touch, spare, EXT SW) are left for you to solder
   (2.54 mm male headers), so you can choose straight or right-angle.

## First power-up checklist

1. Before fitting the battery: plug USB-C. Red LED should light within a second (no cell = it may flicker).
2. Measure 3.3 V on SPARE pin 1 and about 5 V on the middle pin of any servo header, with the slide switch ON.
3. Flash the firmware over USB-C (board "ESP32S3 Dev Module", USB CDC on boot, PSRAM OPI, 16 MB flash).
   If it doesn't show up: hold BOOT, tap RESET, release BOOT.
4. Then fit the battery and the servos, and run the leg check from the app.

## Rev A: known limits, read before ordering

- This is a first revision, designed and checked in software (rule check clean, see `DRC_report.txt`).
  It has not been built yet. Order 5 boards (JLCPCB's minimum) and expect possible small fixes in rev B.
- The compensation of the 5 V regulator (R17/C11) is calculated, not bench-tuned. If the 5 V
  rings or hums with all servos moving, it's the first thing to adjust.
- The new hardware (microphone, speaker, balance sensor, touch, battery level) needs firmware
  support that comes next; the current firmware runs the face, servos, Bluetooth and updates on it.

## Rebuilding / editing

Open `kicad/emobox.kicad_pcb` in KiCad 7 or newer to look at or change the board by hand.
To regenerate it from the scripts (Linux, KiCad 7, Java, Freerouting 1.9):
`build.py place` → `build.py dsn` → Freerouting on `out/emobox.dsn` → `build.py finish` →
(`drc.py` + `build.py stitch`, twice) → `fixups.py` → `export.py`, `schematic.py`, `render.py`.
