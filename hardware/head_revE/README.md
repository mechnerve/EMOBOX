# EMOBOX head rev E (for the rev E brain + power boards)

Same outside shape and colours as head v3.1; the inside is re-done for the rev E boards, the OV2640 camera
above the screen and plug-in wiring. Board files: [`../pcb_revE`](../pcb_revE/).

| Front | Back | Exploded |
|---|---|---|
| ![](renders/revE_front.png) | ![](renders/revE_back.png) | ![](renders/revE_exploded.png) |

## Print (PLA, 0.2 mm layers, 3 walls, 20 % infill)

| File | Orientation | Support | What's new |
|---|---|---|---|
| `EMOBOX_head_shell.stl` | face down | none | 7.2 mm camera window above the screen, square camera socket with 2 screw bosses, 3 bosses that carry the brain board, no side switch hole |
| `EMOBOX_head_base.stl` | floor down | none | ring with 3 snap lips for a 15 mm speaker + floor grill, front screw pair moved 2 mm forward |
| `EMOBOX_electronics_tray.stl` | plate down | none | flat seat for the power board (3 holes + nut pockets underneath), cable notches, same 18650 cradle |
| `EMOBOX_back_cover.stl` | outside face down | none | USB-C opening and power-switch slot at the power board's J1 / SW3 |
| `EMOBOX_camera_clip.stl` | flat | none | holds the camera in its socket |

Legs, feet, ears and antenna are unchanged (use the v3.1 files).

## Put it together (front to back)

1. **Hip servos** into the head base as before (shaft down). Click the **speaker** into its ring; its lead goes out through the gap toward the front.
2. **Display** into its round pocket in the shell, pin tab toward the robot's left side (on your right when you face the robot).
3. **Camera**: lens first into the square socket above the screen, **upside down** (ribbon pointing up). Fit the clip with 2 x M2 x 6.
4. **Brain board**: line its socket up with the display's 8 pins and press it on, then 3 x M2 x 6 into the bosses. Open the latch of J13, slide the camera ribbon in (contacts toward the board), close it; fold any spare ribbon above the board.
5. Plug the **speaker** (J5), **touch** (J4) and the **14-pin cable** (J20) into the brain board's bottom edge (they go in from below).
6. **Power board** on the tray outside the head: 3 x M2 x 6 screws with nuts. Put the 18650 contact plates in the cradle and plug their lead into J2.
7. Plug the other end of the 14-pin cable into **J21** (top of the power board), slide the tray in from the back; the cable runs down in front of the power board.
8. Servo plugs onto **J6-J9** (hip L, hip R, ankle L, ankle R; brown wire toward the front of the head). Leads run down beside the side wall at the ESP32 end.
9. Join base and shell (4 x M2 x 6 from below), fit the 18650, then the back cover (4 x M2 x 6).

## Fit check

`source/fitcheck.py` places every board part (heights from the parts' data), every mated plug with room
for its wires, the cables, display, camera, cell, servos and speaker, and intersects them with each printed
part and with each other. Result (`fit_check.txt`): no clashes. Contacts that are meant to be there: camera
clip preload 0.2 mm, speaker snap lips, display glass pocket (unchanged from v3.1).

Key clearances: servo capacitor to the 18650 1.15 mm; power board to the ESP32 shield 0.4 mm sideways (they
are at different heights); servo plugs to the ESP32 1.3 mm; brain board 11 mm behind the display (the socket fills the gap). Ribbon route about 30 mm plus a fold; board cable about 50 mm.

Not test-printed yet: print the shell and check the display, camera and brain board before printing the rest.
