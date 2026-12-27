# EMOBOX main board: power-supply simulation

The simulation checks the battery path, the 5 V servo supply and its control loop. Each
result below changed the board or confirmed a value on it.

## What was modelled

`boost_sim.c` is a cycle-by-cycle model with 2 ns steps. It covers this chain:

- the 18650 cell
- the DW01A protection FETs
- the power-path FET and the power-switch FET
- the TPS61089 boost (constant off-time, peak-current control, error amplifier gm 190 µS, R17/C11 compensation, current limit)
- the 5 V rail (ceramic capacitors plus the 470 µF electrolytic and its ESR)
- the servo load

`emobox_power_simulation.ipynb` runs the model and also holds the DC analysis and the loop-gain analysis.

### Values taken from datasheets and part listings

- TPS61089: gm 190 µS, 0.08 Ω current-sense equivalent, Vref 1.212 V, ILIM = 1 030 000 / R14, UVLO 2.5 V, switch resistances 19 mΩ (low side) and 27 mΩ (high side).
- Inductor YNR8040-1R0N: 1 µH, 8 mΩ.
- DW01A: over-current threshold 0.12 / 0.15 / 0.18 V (min / typ / max), delay 10 ms.
- 8205A: 23 mΩ at 4.5 V gate, 37 mΩ at 2.5 V gate.
- AO3401A: 60 mΩ at 4.5 V gate, 85 mΩ at 2.5 V gate (maximum).
- AO8814: 18 mΩ at 4.5 V gate, 24 mΩ at 2.5 V gate (maximum).
- SI7615ADN: 6.0 mΩ at 4.5 V gate, 9.8 mΩ at 2.5 V gate (maximum).

### Assumptions

- Cell resistance 50 mΩ when new, 80 mΩ when aged.
- Effective ceramic capacitance 36 µF at 5 V.
- Electrolytic ESR 0.2 Ω. The supplier does not publish it, so 0.05–0.4 Ω was swept.
- Servo start: 0.7 A per servo (MG90S stall rating), falling to 0.25 A with a 15 ms time constant.
- The 3.3 V rail draws 0.35 A.

## Results

| Check | Rev A | Rev B |
|---|---|---|
| Battery current at which the protection trips (typ / worst) | 3.0 A / 1.8 A | 11.5 A / 5.6 A |
| Four servos start at a 3.4, 3.7 or 4.1 V cell | protection trips 10 ms later; whole robot resets | no trip; 5 V rail dips to 4.2–4.8 V |
| Four servos held stalled for 80 ms | resets | no trip; 5 V rail at 4.0–4.8 V (boost in current limit) |
| Same, at the worst stack of tolerances | — | no trip; battery current peaks at 5.5 A against a 5.6 A trip |
| Steady 2 A on the 5 V rail at a 3.7 V cell | trips; switch FETs dissipate about 1 W each in SOT-23 | 3.5 A from the battery, 0.07 W per switch FET |
| 5 V loop (R17 10k, C11 10 nF) | phase margin ≥ 53°, crossover 1.4–23 kHz, always inside TI's limit (lower of fsw/10 or fRHPZ/5) | same, kept |
| 1 A load step | — | 0.12–0.15 V dip, settles in 0.35 ms, overshoot under 30 mV |

Raising R17 to 22–47k would cut the load-step dip to 50–95 mV. It was rejected because it
breaks TI's crossover limit when the electrolytic's ESR is high.

![Servo start, rev A vs rev B](power_sim_servo_start.png)

The figure shows a 3.7 V cell, 0.3 A idle, and four servos starting at 5 ms. Panel a is the
5 V rail, panel b is the supply after the switches (boost input), and panel c is the battery
current with the trip levels.

## Changes made on the board

| Change | Part |
|---|---|
| Protection FETs | Q3 8205A → AO8814 (C357843), plus Q4, a second AO8814 in parallel |
| Power-path and power-switch FETs | Q1 and Q2 AO3401A → SI7615ADN-T1-GE3 (C553966) |
| Boost current limit | R14 150k → 200k (C25811): 5.15 A, below the protection trip |
| Q1 gate pull-down | R25 10k from VBUS to GND (new) |
| Battery traces | VBAT on a 1 mm class, doubled on B.Cu; BATN copper pour |

## Files

- `dc_power_path.csv`: steady-state battery current, drops and margins for each design and battery level.
- `servo_event_sim.csv`: the start and stall events.
- `loop_margins.csv`: crossover and phase margin for every combination.
- `load_step_sim.csv`: time-domain step results.

## Not covered

- The model has no thermal behaviour, no inductor saturation and no PFM light-load mode.
- The servo model is not a measurement. Measure the 5 V rail and the battery current on the first built board.
