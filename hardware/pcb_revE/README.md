# EMOBOX rev E: plug-in boards that fit the head

Rev E is rev D (two boards + OV2640 camera, every feature kept) re-laid out so that **everything plugs in
and everything fits in the printed head**, checked part by part against the head CAD. The matching head
parts are in [`../head_revE`](../head_revE/).

![inside](../head_revE/renders/revE_inside_head.png)

## What changed from rev D, and why

| Problem found in the rev D fit check | Rev E fix |
|---|---|
| The display's own 8-pin header hit the brain board | The display **plugs straight into a socket (J3) under the brain board**. No wires. |
| Display makers use different pin orders | Socket pins 3-8 each go to their own ESP32 pin, so the order is set in firmware (`DISPLAY_PINOUT`). Pins 1/2 (power) are set by two 0-ohm resistors (R40/R41 fitted = GND, VCC; R42/R43 = VCC, GND). |
| Speaker, Qwiic, touch and spare plugs faced the side walls (no room for the plug) | Every brain-board plug now **opens downward** along the bottom edge: J12 spare, J20 cable, J5 speaker, J10 Qwiic, J4 touch (now a latching JST SH 5-pin). |
| Board cable plug and battery plug had no room to go in | J21 (cable) and J2 (battery) are **top-entry** plugs in the front strip of the power board, the only place the 18650 is not overhead. |
| The 10.5 mm servo capacitor hit the 18650 by 3.9 mm | Two low 220 uF 6.3 x 5.4 mm capacitors (C15, C33): 1.15 mm under the cell. |
| Power board in the way of the brain board | Power board is 34 mm deep (was 36); the brain board sits 6.8 mm further back. |
| USB-C, switch and cover holes didn't line up | Back cover has a USB-C opening and a power-switch slot exactly at J1 and SW3. |

Boards: **brain 60 x 46 mm**, **power 56 x 34 mm**, 2 layers, 1.6 mm, 1 oz. KiCad DRC on both:
**0 errors, 0 unconnected** (silkscreen notes only, `docs/DRC_*.txt`). Cross-board check: PASS
(`docs/design_checks.txt`).

## Brain board pin map (ESP32-S3-WROOM-1-N16R8)

| GPIO | Use |
|---|---|
| 47 / 48 / 1 / 44 / 42 / 43 | Display socket pins 3 / 4 / 5 / 6 / 7 / 8 (default SCL / SDA / RES / DC / CS / BLK) |
| 2 / 3 | Charging status / battery voltage (from the power board) |
| 4-7 | Touch pads 1-4 (J4) |
| 8 / 9 | I2C: camera (0x30), PCA9685 (0x40), balance sensor (0x6A, read over I2C), Qwiic |
| 10-17, 18, 21, 38 | Camera D0-D7, VSYNC, HREF, PCLK (24 MHz clock from the on-board oscillator) |
| 39 / 40 / 41 / 45 | Sound BCLK / LRCLK / amp data / mic data (the mic's 100k pull-down keeps the IO45 strap low) |
| 46 | RGB light |
| 19 / 20 | USB (USB-C is on the power board) |
| 0 | BOOT button |

PCA9685 (0x40): channels 0-3 servos hip L, hip R, ankle L, ankle R; 5 amp on/off; 6/7 camera power-down/reset;
8 spare PWM (J12); 4 free.

## Display pin order (check before you plug it in)

Read the labels printed next to your display's 8 pins, starting at the pin that sits **highest** when the
display is in the head (its pin tab is on your right as you look at the face):

| Labels | Board | Firmware |
|---|---|---|
| GND VCC SCL SDA RES DC CS BLK | as ordered (R40 + R41) | `DISPLAY_PINOUT 1` (default) |
| VCC GND SCL SDA RES DC CS BLK | move the two 0-ohm parts to R42 + R43 | `DISPLAY_PINOUT 2` |
| VCC GND SCL SDA DC CS RST BLK | move the two 0-ohm parts to R42 + R43 | `DISPLAY_PINOUT 3` |

If your display shows VCC first, you can also order the boards that way: in the BOM, give R42/R43 the
`C21189` part and remove R40/R41. If the order is something else, tell me the labels and I'll add it.

## Plugs

| Plug | Board | Opens | Goes to |
|---|---|---|---|
| J3 socket | brain (underside) | toward the display | display (plugs straight in) |
| J13 0.5 mm 24-pin ribbon | brain | up | OV2640 above the screen |
| J20 SH 14 | brain | down | J21 on the power board (A-A cable) |
| J5 PH 2 | brain | down | speaker in the head floor |
| J4 SH 5 | brain | down | touch pads (copper tape) |
| J10 SH 4 (Qwiic) / J12 SH 3 | brain | down | optional sensors / spare output |
| J21 SH 14 | power | up | brain board |
| J2 PH 2 | power | up | 18650 contact plates |
| J6-J9 2.54 mm 3-pin | power | up | servos hip L, hip R, ankle L, ankle R (middle pin is +5 V, so a reversed plug does no harm) |
| J1 USB-C, SW3 switch | power | back cover | charging, USB data, on/off |

## Ordering 5 sets at JLCPCB

1. Two orders, one per board: upload `fab/brain/EMOBOX_brain_revE_gerbers.zip` and
   `fab/power/EMOBOX_power_revE_gerbers.zip`. 2 layers, 1.6 mm, 1 oz, quantity 5.
2. Assembly: top side, **Standard**, quantity 5, upload the matching `*_BOM.csv` and `*_CPL.csv`.
3. Through-hole parts (`*_hand_solder.csv`): the display socket J3 (under the brain board) and the four
   servo headers J6-J9. Solder them yourself (8 + 12 joints), or add JLCPCB's through-hole assembly so the
   boards arrive ready to plug.
4. `fab/EMOBOX_revE_ORDER_5_sets.csv`: every part for 5 sets, how much stock to look for, alternates for the
   parts with swinging stock, and the list of what you buy yourself (display, camera, cables, speaker,
   cell, contact plates, servos, screws).

## Checks

- KiCad DRC, both boards: 0 errors, 0 unconnected.
- Cross-board check: every cable signal used on both boards, no one-pin nets, all 30 usable GPIOs assigned,
  no strap pin can be pulled the wrong way, no I2C clash, 3.3 V budget 542 mA of ~800 mA.
- Fit check against the rev E head (`../head_revE/fit_check.txt`): every board part, plug, cable and
  bought part against every printed part. No clashes. Contacts that are meant to be there: the camera
  clip presses the camera with 0.2 mm preload, the speaker clicks past three 0.45 mm lips, and the
  display glass sits in the same tight pocket as before.
- Copper: power paths are widened traces plus pours that follow them (`docs/current_check.txt`).
  Same 5 V converter, protection and values as rev B-D, so those power simulations still hold.

## Not done yet

Not built or tested in hardware. Build one set first: rails, then display, camera picture, servos.
Firmware drives servos, display (any pin order), amp and camera lines; camera features, sound, touch and
the balance sensor still need firmware.

## Rebuild

Same pipeline as rev D: `BOARD=brain_board ./route.sh`, `./post.sh`, `export.py`, `schematic.py`,
`render.py` (and `pours.py` for the power board). Placements are the `_AT` / `_fix` blocks at the end of
`brain_board.py` and `power_board.py`. On the brain board the IMU's inner ground pins get their own
via (pre-route), and one ground trace next to the mic's sound hole was set to 0.25 mm by hand.
