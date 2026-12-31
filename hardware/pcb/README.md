# EMOBOX main board, rev C (2 layers)

> **Newer:** rev D adds a camera and splits the board into a brain board and a power board: see [`hardware/pcb_revD`](../pcb_revD/README.md).

One 70 × 52 mm, 2-layer board that replaces the ESP32-C3 Super Mini, the charger
module, the MT3608 boost module and the loose wiring. Everything is defined in
`emobox_board.py` (parts, LCSC numbers, connections, positions); `build.py` makes the
KiCad board, Freerouting routes it, and `export.py` makes the JLCPCB files.

## What is on it

| Block | Part | Why |
|---|---|---|
| Brain | ESP32-S3-WROOM-1-N16R8 (16 MB flash, 8 MB PSRAM) | enough pins for everything, built-in touch, memory for sound and AI, Wi-Fi + Bluetooth. Antenna hangs over the top edge |
| USB-C | HRO TYPE-C-31-M-12 + USBLC6-2SC6 | charging **and** programming over one cable (native USB, no adapter) |
| Charger | TP4056, 1 A | red LED = charging, green = full; status also on GPIO47 |
| Battery protection | DW01A + 2 × AO8814 in parallel | cuts off on over-charge, over-discharge and short circuit; trips only above 5.6 A (worst case), so servo surges don't reset the robot |
| Power path | SS34 + SI7615ADN (6 mΩ) + 10k gate pull-down | runs from USB when plugged in; charges with the robot switched off |
| Power switch | SI7615ADN load switch + slide switch, or your panel switch on EXT SW | the switch only carries a tiny control current, so it never limits the servos |
| 5 V supply | TPS61089, 1 µH, 470 µF + 3 × 22 µF, 5.15 A switch limit | about 2.5 A for 4 servos + speaker + LED at a half-full cell (the MT3608 was a ~1 A part; servo current dips were a likely cause of resets) |
| 3.3 V supply | TPS63001 buck-boost | steady 3.3 V from 4.2 V down to 3.0 V; separate from the servo supply |
| Balance sensor | LSM6DS3TR-C (accelerometer + gyroscope) | tilt and fall detection. Same job as an MPU6050, current part, not counterfeit-prone |
| Microphone | ICS-43434 digital (I²S) | hears through the small hole in the board |
| Speaker | MAX98357A 3 W amp, JST-PH plug | 4–8 Ω speaker |
| Status light | WS2812B-2020 RGB LED | |
| Battery level | 100k/100k divider on GPIO3 | |

## Connectors

| Label | Pins | Goes to |
|---|---|---|
| DISPLAY (J3) | 3V3, GND, SCL, SDA, RES, DC, CS, BLK | GC9A01 round display (same order as the module's header) |
| HIP L / HIP R / ANK L / ANK R (J6–J9) | GND, +5V, signal (top to bottom: G + S) | servo plugs: brown, red, orange |
| BATTERY (J2) | +, − | 18650 holder (JST-PH 2.0) |
| SPEAKER (J5) | +, − | speaker (JST-PH 2.0) |
| TOUCH (J4) | T1–T4, GND | copper tape or foil pads inside the head/body |
| QWIIC (J10) | GND, 3V3, SDA, SCL | extra I²C sensors |
| SPARE (J12) | 3V3, GND, IO21 | extra pin |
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
| 44 / 16 | sound BCLK / LRCLK (rev C: BCLK moved from 15 to 44) |
| 17 | sound to the amplifier |
| 18 | sound from the microphone |
| 19 / 20 | USB D− / D+ |
| 38, 39, 40, 41, 42 | display RST, DC, SCK, MOSI, CS |
| 47 | charging status (low = charging) |
| 48 | amplifier on/off |
| 21 | spare header (15 and TX0/43 are free, not brought out) |

The firmware already knows this map: `EMOBOX_Firmware/config.h` switches to it when it is
built for the ESP32-S3.

## Ordering at JLCPCB

1. **PCB**: upload `EMOBOX_mainboard_revC_gerbers.zip`. Choose **2 layers**, 1.6 mm, 1 oz copper,
   any colour, *HASL lead-free* or *ENIG*, quantity **5**. Every hole is 0.3 mm or bigger and every
   via pad 0.5 mm or bigger, so no small-via surcharge.
2. Turn on **PCB Assembly**, top side, *Standard* (the RGB LED is a Standard-only part), quantity 5.
   The board is under 70 × 70 mm, so JLCPCB may add break-off rails; accept them.
3. Upload `EMOBOX_mainboard_revC_BOM.csv` and `EMOBOX_mainboard_revC_CPL.csv`. On the parts page
   every line must show *confirmed* with enough stock; `EMOBOX_mainboard_revC_ORDER_5_boards.csv`
   lists the quantity for 5 boards, the parts to watch and a drop-in alternate for each.
4. **Check the placement preview carefully**: JLCPCB sometimes shows chips turned 90° or
   180° (KiCad and JLCPCB number rotations differently for some footprints). Look at the pin-1
   dot of U1–U10, Q1–Q4, D1–D4 and the USB-C. Fix any in the preview; their engineers also review it.
5. The pin headers (display, servos, touch, spare, EXT SW) are left for you to solder
   (2.54 mm male headers), so you can choose straight or right-angle.

## First power-up checklist

1. Before fitting the battery: plug USB-C. Red LED should light within a second (no cell = it may flicker).
2. Measure 3.3 V on SPARE pin 1 and about 5 V on the middle pin of any servo header, with the slide switch ON.
3. Flash the firmware over USB-C (board "ESP32S3 Dev Module", USB CDC on boot, PSRAM OPI, 16 MB flash).
   If it doesn't show up: hold BOOT, tap RESET, release BOOT.
4. Then fit the battery and the servos, and run the leg check from the app.

## Rev C: what changed (2 layers)

- **Same circuit and parts as rev B**, so the power simulation in `sim/` still applies.
- **2 copper layers** instead of 4: ground pours on both sides, joined by about 280 vias, with
  extra vias next to every high-current ground pad (5 V boost, battery FETs, bulk capacitors,
  amplifier). The 5 V pour stays on the bottom under the caps and servo headers.
- **Sound clock (BCLK) moved from IO15 to IO44** (module pin 36, beside the mic and amp) so it
  routes cleanly. `EMOBOX_Firmware/config.h` already uses 44.
- The left-ankle servo trace was routed around the 5 V converter so it does not split the
  ground under it.
- Rule check: 0 errors, 0 unconnected (only silkscreen notes that JLCPCB trims automatically).

## Rev B: what changed after simulation (details in `sim/SIMULATION.md`)

- **Battery path rebuilt.** Rev A's protection FETs (8205A, about 50 mΩ for the pair) made the
  DW01A cut the battery at about 3 A, and the two AO3401A switches (60–85 mΩ each) dropped
  another 0.2–0.3 V. In simulation, four servos starting together tripped the protection
  10 ms later at every battery level tested, so the whole robot reset. Rev B uses two AO8814
  in parallel (about 13 mΩ, pin-compatible with the 8205A) and SI7615ADN for both switches
  (about 6 mΩ each). The 1 mm battery trace is doubled on two layers.
- **5 V current limit set to 5.15 A** (R14 changed from 150k to 200k), so the boost can never
  draw more than the protection allows. In the worst case the 5 V rail sags to about 4 V
  during a hard servo surge, instead of the robot resetting.
- **Q1 gate pull-down (R25, 10k)**: when USB is unplugged, Q1 now switches on in about 0.1 s,
  instead of whenever stray leakage happens to drain the USB line.
- **5 V loop compensation checked and kept** (R17 10k, C11 10 nF): phase margin at least 53°
  in every case simulated, with crossover inside TI's limit. A 1 A load step dips 0.12–0.15 V
  and settles in 0.35 ms.
- **MechNerve logo** added on the silkscreen, bottom right.

## Known limits, read before ordering

- A 2-layer board has a weaker ground than rev B's 4 layers. Measure the 5 V rail with all four
  servos moving on the first board before building all five.
- Designed and checked in software only (rule check clean, see `DRC_report.txt`; circuit
  simulation in `sim/`). Not built yet. Order 5 boards and measure the 5 V rail with all
  servos moving.
- The servo current model (0.7 A per servo at start, falling to 0.25 A) and the cell's
  internal resistance (50 mΩ new, 80 mΩ aged) are assumptions, not measurements.
- At the worst stack of tolerances (aged cell, every FET at its maximum resistance, DW01A at
  its lowest threshold, current limit at its highest) the margin is thin: the battery current
  peaks at 5.5 A against a 5.6 A trip.
- The battery connector is JST-PH, rated 2 A continuous. Surges are short, but if the robot
  dances non-stop for long periods, a JST-XH (3 A) or soldered wires would run cooler.
- The status LED's data line at 3.3 V is fine: the WS2812B-2020 datasheets give the
  input-high level as 2.7 V or 0.55 × VDD. Rev A's notes wrongly said otherwise.
- The new hardware (microphone, speaker, balance sensor, touch, battery level) needs firmware
  support that comes next. The current firmware runs the face, servos, Bluetooth and updates on it.

## Rebuilding / editing

Open `kicad/emobox.kicad_pcb` in KiCad 7 or newer to look at or change the board by hand.
To regenerate it from the scripts (Linux, KiCad 7, Java, Freerouting 1.9; never run `build.py` without a stage name, it re-places the board):
`build.py place` → `build.py dsn` → Freerouting on `out/emobox.dsn` → `build.py finish` →
(`drc.py` + `build.py stitch`, twice) → `gnd_vias.py` → `fixups.py` → `logo_silk.py` → `export.py`, `schematic.py`, `render.py`.

The routed board in `kicad/` is the reference: after Freerouting, three nets (FB5, DW_OD, SERVO_ANK_R) were finished with `maze.py` + `apply_route.py` and the 5 V feedback trace was drawn by hand, so a fresh script run will route slightly differently.

The power-supply simulation is in `sim/`: `boost_sim.c` (cycle-by-cycle model, `gcc -O3 boost_sim.c -lm`) and the notebook that runs it.
