# BrailleVerse v3: vertical 2-phase linear motor cell

This replaces the flat-layout v2 design. Each dot now has its own **linear motor standing directly under it**: a stack of magnets with like poles facing (N-N, S-S, ...) and iron poles between them moves straight up and down inside a 2-phase stator. Nothing converts motion: the pin is glued to the top of the mover.

All numbers below come from the **Linear motor** and **Design spec** tabs of `motor_cal_v3.xlsx` (row L1).

## The design in one table

| | |
|---|---|
| Fits | 2.4 mm OD on the 2.5 mm dot grid, 13.9 mm tall, 8 side by side under one cell |
| Mover | 10 N52 discs 1.5 x 0.5 mm + 9 soft-iron poles 1.5 x 0.8 mm, pole pitch 1.3 mm, 12.2 mm long, 0.17 g |
| Field | Each iron pole throws a radial field into the coils, alternating out / in along the mover (the "2D radial field") |
| Stator | 20 coils, each 0.65 mm wide (half a pole pitch), 3 layers x 7 turns of 40 AWG, order A+, B+, A-, B- repeating; ~4.8 ohm per phase |
| Force | ~0.41 N at 1 A per phase, about the same at every position (0.30 N if the magnet field is 30 % weaker than modelled) |
| Hold | ~0.23 N (23 g) latched up: top magnet sticks to a soft-iron washer through a 0.1 mm Kapton shim |
| Down latch | Bottom magnet on a solid iron washer through a 0.3 mm shim (~0.13 N) |
| Stroke / move | 0.7 mm in ~3 ms, ~14 mJ per move, coil warms ~0.3 C per move, zero power while latched |

**Why 2-phase and not 3-phase.** The spreadsheet compares them on the same mover: 2-phase gives ~0.41 N, 3-phase ~0.33 N. On a 5 V supply, a 3-phase star connection only puts ~2.9 V across each phase. 2-phase also needs just one DRV8833 per actuator (a 2-phase stepper driver). 3-phase is row L2 if you want to compare.

**Why it works at 2.4 mm wide.** Force grows with the number of poles, and the space under the cell is free in height. More poles means more force without getting wider. Row L4 shows a short 4-pole version: it is not strong enough.

![section](images/actuator_section_v3.png)
![inside](images/cell_v3_inside_up.png)

## CAD (opens in SolidWorks)

STEP files (AP214, mm). In SolidWorks, **File > Open** the `.step` file; assemblies open as SolidWorks assemblies with one part per body.

| File | What it is |
|---|---|
| `cad/actuator_assembly.step` | One actuator: 20 coils (coloured by phase), tube, 10 magnets, 9 poles, pin, washers, shims, skin |
| `cad/braille_cell_assembly.step` | 8 actuators on the 2.5 mm grid, frame and top plate, all dots down |
| `cad/braille_cell_assembly_all_dots_up.step` | Same with every mover raised 0.7 mm |
| `cad/parts/*.step` | One of each part |
| `cad/generate_cad.py` | CadQuery script; change a dimension and re-run |

Both cell states were checked for interference: no parts overlap. The pin top is flush with the reading surface when down and stands 0.7 mm proud when up. Cell pitch is 6.0 mm. The frame has four 0.3 mm lead holes under each actuator (A+, A-, B+, B-).

## Parts list (one cell)

| Qty | Part | Notes |
|---|---|---|
| 80 | N52 disc 1.5 x 0.5 mm, axially magnetised | 10 per mover |
| 72 | Soft iron disc 1.5 x 0.8 mm | cut from 1.5 mm DT4 / 1018 rod |
| 8 | Polyimide tube 1.7 OD / 1.6 ID x 13.3 mm | mover guide and coil former |
| ~22 m | 40 AWG enamelled wire (0.080 bare) | ~2.6 m per actuator |
| 8 + 8 | Soft iron washers 2.3 OD x 0.3: with 0.9 mm hole (top), solid (bottom) | |
| 1 roll | 0.05 mm Kapton film | shims 0.1 top, 0.3 bottom to start |
| 8 | Pins: 0.8 stem + 1.3 head, ~3.7 mm | non-magnetic (303 stainless or PEEK) |
| 1 + 1 | `cell_frame`, `top_plate` | SLA resin print |
| 1 | Raspberry Pi Pico | |
| 8 | DRV8833 breakout (Pololu 2130 / Adafruit 3297) | one per actuator |
| 2 | 74HC4051 | phase A mux and phase B mux |
| 1 + 1 | MCP6002 (two sense amps), MCP6001 (VREF buffer) | |
| 16 | BAT54S | input clamps |
| 16 + 16 | 10 k, 100 k | sense series, coil bias |
| misc | 10 k x 4, 200 k x 2, 1 k x 2, 1 nF x 2, 1 uF, 100 uF per driver | |
| 1 | 5 V 2 A supply | only one actuator moves at a time |

## How to build an actuator

1. **Mover.** Glue magnets and iron poles alternately in a 1.6 mm bore jig: magnet, pole, magnet flipped, pole, ... (10 magnets, 9 poles). Like poles face each other and push hard, so clamp each joint until the glue cures (e.g. Loctite 638 or slow epoxy). Glue the pin stem into the top magnet's face.
2. **Stator.** Slide the polyimide tube onto a 1.6 mm mandrel. Wind 20 coils of 0.65 mm each, using a printed comb or thin spacers. Wind phase A into slots 1, 5, 9, 13, 17 forward and slots 3, 7, 11, 15, 19 reverse as one continuous wire. Wind phase B into slots 2, 6, 10, 14, 18 forward and 4, 8, 12, 16, 20 reverse. Run crossover wires along the outside. Pot with thin epoxy and wrap in Kapton. If 0.65 mm coils are too fiddly, row L3 in the spreadsheet uses 0.85 mm coils for ~13 % less force.
3. **Close it.** Bottom washer and 0.3 shim, mover in, 0.1 shim and top washer over the pin stem.
4. **Tune.** Hang ~20 g on the raised pin. Add or remove 0.05 mm shim layers until it just holds, then check that the motor still lifts it off.

## Electronics

- **Drive:** each actuator has its own DRV8833: bridge A drives phase A, bridge B drives phase B. The four DRV8833 inputs (AIN1, AIN2, BIN1, BIN2) are one shared PWM bus from the Pico. Each driver has its own nSLEEP line, so only the woken driver responds. Sleeping drivers leave their coils floating, ready to be listened to.
- **Sense:** each phase has one end biased to 1.65 V through 100 k, and the other end runs through 10 k and clamp diodes into a mux (phase A mux and phase B mux share select lines). Each mux feeds a x21 amplifier into its own ADC, so both phases of one actuator are read together.

![driver](electronics/actuator_driver_schematic.png)
![sense](electronics/sense_amp_schematic.png)
![vref](electronics/vref_schematic.png)

**Pico pins:** GP0 to GP3 = PWM bus (AIN1, AIN2, BIN1, BIN2 to every driver). GP4 to GP11 = nSLEEP of dots 1 to 8. GP12 to GP14 = mux select (both muxes). GP15 = all nFAULT (wired together). GP26 = phase A amp. GP27 = phase B amp. Actuator k's phase A sense goes to mux A input Y(k-1), and its phase B to mux B Y(k-1).

## Firmware

`electronics/braille_linear_controller/braille_linear_controller.ino` (Arduino IDE, "Raspberry Pi Pico/RP2040" board package). It compiles cleanly against a stub of the Arduino API; it has not been run on hardware.

- **Moving** works like microstepping a stepper motor. The field angle sweeps through the ~97 electrical degrees of one stroke (0.7 mm of a 1.3 mm pole pitch), kept 90 degrees ahead of the mover for maximum force, with smooth start and stop.
- **Verifying:** it drives 60 % of the way, lets go, and listens. The destination latch pulls the mover home, and the arrival pulse on phases A and B confirms the move (`verified`). Otherwise it completes the move at full drive and says `UNVERIFIED`.
- **Calibrating:** `CAL n` tries 12 commutation offsets on dot n and keeps the one with the strongest pulse. Run it once per dot, then note the offset (`O n deg` sets it after a reset).
- **Finger input:** the two phases give EMFs 90 degrees apart, like an encoder, so the firmware can tell a press (mover pushed down) from noise. It prints `PRESS n`. At ~0.41 V per m/s per phase, a firm press at 0.05 m/s gives ~20 mV, about 0.4 V after the amplifier.

Commands: `U n`, `D n`, `S 10110000`, `CAL n`, `O n deg`, `?`, `H counts`, `R` (auto re-raise after a press).

## Limits to know

- Forces come from the first-order model. The pole-to-pole leakage term matters a lot at this size, so check one actuator in FEMM (free, axisymmetric) or on the bench before winding eight.
- Neighbouring movers are 2.5 mm apart and will pull on each other sideways a little. The tube takes it; a 0.05 mm soft-iron sleeve per actuator would shield them and raise force, but it does not fit the 2.4 mm budget as drawn.
- The 0.65 mm coils with alternating winding direction are the hardest part to make.
