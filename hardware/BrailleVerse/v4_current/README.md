# BrailleVerse v4: standard braille cells on a 2S battery, made in India

Same idea as v3: every dot has its own vertical 2-phase linear motor directly under it (N-N / S-S magnet stack with iron poles moving inside the stator). v4 changes it for the three requirements:

| Requirement | How v4 meets it |
|---|---|
| **Standard 2x4 cell** | 2.5 mm dot pitch, 6.0 mm cell pitch, 0.7 mm dot height, 1.3 mm dot head, ~20 g hold per dot (commercial cells: >= 17 g). Each actuator is 2.4 mm wide, so it fits under its own dot. |
| **10+ cells on one 2S battery for a long time** | Zero power to hold a dot (magnetic latch). Coils run straight from the battery with no regulator or PWM. Idle draw is just the controller. 10 cells (80 dots) on 2 x 18650 2600 mAh: **~68 h of reading at a new line every 2 s, ~200 h at every 10 s** (table below). |
| **Manufacturable in India** | Only turned steel parts, wound coils, 2-layer PCBs and common ICs. Everything except the tiny magnets and the Li-ion cells is made in India; those two are imported through Indian distributors. See "Making it in India". |

All numbers come from `motor_cal_v4.xlsx`: tabs **Design spec** (row L5 of **Linear motor**) and **Power budget**. Change a yellow cell and everything updates.

## The actuator (L5)

| | |
|---|---|
| Mover | 8 N52 discs 1.5 x 0.5 mm + 7 soft-iron (EN1A) poles 1.5 x 1.2 mm, like poles facing, pole pitch 1.7 mm, 12.4 mm long, 0.17 g |
| Stator | 16 coils 0.85 mm wide, 4 layers / 44 turns of 42 AWG (= 46 SWG), order A, B, -A, -B repeating, 12.4 ohm per phase |
| Size | 2.4 mm OD, 14.2 mm tall including latch washers |
| Force | 0.28 N with an **empty** battery (6.0 V); more when charged |
| Hold | 0.195 N (~20 g) up, through a 0.15 mm Kapton shim. Force / hold = 1.44 |
| Move | 3 half-steps, ~2 ms, at most 12 mJ, zero power after |

**Why wider coils and finer wire than v3.** At 6.0 - 8.4 V a 12 ohm phase draws 0.5 - 0.7 A by itself. No PWM is needed, and PWM on a coil this small wastes energy. The 0.85 mm coils are also easier to wind than v3's 0.65 mm ones.

If the magnetic field turns out weaker than modelled (the "K_flux = 0.5" row: 0.20 N), use a 0.2 mm top shim. The hold drops to 0.167 N (17 g), still the commercial minimum.

![section](images/actuator_section_v4.png)
![line](images/line_10_cells.png)

## Battery life (10 cells, 80 dots, 2 x 18650 2600 mAh, 40 % of dots change per new line)

| New line every | Actuators | Electronics | Runtime | Days at 8 h/day |
|---|---|---|---|---|
| 2 s | 198 mW | 41 mW | 68 h | 8.5 |
| 5 s | 79 mW | 41 mW | 136 h | 17 |
| 10 s | 40 mW | 41 mW | 202 h | 25 |
| 60 s | 7 mW | 41 mW | 342 h | 43 |

The controller scanning for finger presses dominates when reading slowly. With press input switched off (`P`) and the Pico put into dormant sleep between lines (a later firmware step), slow reading runs much longer. A bigger pack (2 x 3500 mAh) scales runtime by 1.35.

## CAD (opens in SolidWorks: File > Open the `.step`)

| File | What it is |
|---|---|
| `cad/actuator_assembly.step` | One actuator: 16 coils, tube, 8 magnets, 7 poles, pin, washers, shims, housing |
| `cad/braille_cell_assembly.step` / `..._all_dots_up.step` | One 2x4 cell, dots down / up |
| `cad/braille_line_10_cells.step` | 10 cells at the standard 6.0 mm pitch |
| `cad/parts/*.step` | One of each part |
| `cad/generate_cad.py` | CadQuery script; change a dimension and re-run |

Both cell states were checked for interference: nothing overlaps. Pins stand 0.7 mm proud when up and sit flush when down.

## Electronics: one main board + one small board under each cell

![system](electronics/system_block_diagram.png)

- **Cell board (repeat 10x):** 8 DRV8833 (one per dot, VM straight from the battery), 2 x 74HC595 (8 driver nSLEEP lines + mux enable), 2 x 74HC4051 (phase A and B sense), 32 BAT54S-style clamps, resistors. Boards chain with one FFC cable, so 10, 20 or 40 cells all use the same parts.
- **Main board:** Raspberry Pi Pico, AP63203 3.3 V buck (22 uA idle), battery divider, two x21 sense amps (MCP6002) and VREF, 470 uF on the battery line.
- **One dot moves at a time.** The battery never sees more than ~1.4 A, so small cells and thin cables are fine. A whole new line (32 dot changes) takes ~0.25 s.
- **Idle:** all 80 drivers asleep (~1.6 uA each), all muxes off, dots held by magnets.

![channel](electronics/cell_actuator_channel.png)
![logic](electronics/cell_board_logic.png)
![power](electronics/main_board_power.png)
![sense](electronics/sense_amp_schematic.png)
![vref](electronics/vref_schematic.png)

Feed the Pico from the 3.3 V buck into its 3V3 pin and tie 3V3_EN low, so the Pico's own regulator is off. The sense resistor is 22 k (v3 had 10 k) because the coils now swing up to 8.4 V.

**Pico pins:** GP0 to GP3 = drive bus AIN1, AIN2, BIN1, BIN2. GP4 = SER, GP5 = SRCLK, GP6 = RCLK, GP7 = nOE (595 chain). GP8 to GP10 = mux select. GP11 = nFAULT (all drivers wired together, pull-up). GP26 / GP27 = phase A / B amp. GP28 = battery.

## Firmware

`electronics/braille_line_controller/braille_line_controller.ino`, Arduino IDE with the "Raspberry Pi Pico/RP2040" core; set CPU speed to 50 MHz. It compiles cleanly against a stub of the Arduino API and was run in a simulation on a PC; it has not been run on hardware.

- **Moving:** 3 half-steps of a 2-phase stepper sequence, each ~0.7 ms, stretched automatically as the battery drops (same push from a full or an empty pack). It refuses to move below 6.0 V and prints `LOWBAT`.
- **Verifying:** it drives 2 of the 3 steps, lets go, and listens. The latch pulls the mover home, and the pulse confirms it. Otherwise it finishes the move and says `UNVERIFIED`.
- **Calibrating:** `CALALL` (once, after assembly) finds each dot's commutation offset and saves it in flash.
- **Finger input:** only raised dots are scanned. Pushing one down prints `PRESS c d`.

Commands: `U c d`, `D c d`, `S c bbbbbbbb`, `L hh hh ...` (whole line, one hex byte per cell), `CAL c d`, `CALALL`, `O c d n`, `P`, `H counts`, `R`, `V`, `?`.

## Making it in India

| Part | Per 10 cells | How to make or buy it in India |
|---|---|---|
| N52 discs 1.5 x 0.5 mm, axial | 640 | Not made in India. Order through Indian magnet importers (Mumbai, Delhi, Bengaluru) or IndiaMART suppliers, who bring them from China. **N42 works too**: retune the top shim to 0.1 mm (spreadsheet row L5, set grade 42). Ask for Ni-Cu-Ni coating and +/- 0.02 mm tolerance. |
| Soft-iron poles 1.5 x 1.2 mm | 560 | EN1A or EN3B bright bar, 1.5 mm. Any CNC sliding-head (Swiss-type) shop in Rajkot, Coimbatore, Pune or Ludhiana turns these by the thousand. |
| Latch washers 1.58 OD x 0.3 | 160 | 0.3 mm CRCA sheet, photo-etched or press-blanked. Photo-etching is available in Bengaluru and Pune; stamping tool for volume. |
| Enamelled wire 46 SWG (0.064 mm) | ~360 m (~10 g) | Made in India for relay and watch coils. Buy a 50-100 g reel of grade-2 polyurethane (solderable) enamel. |
| Coil former / guide tube 1.7 / 1.6 mm | 80 x 14 mm | Polyimide tube is imported; an Indian alternative is winding on a PTFE-coated 1.6 mm mandrel over 2 wraps of Kapton tape, then potting. |
| Kapton film 0.05 mm (shims) | 1 roll | Electronics distributors (Robu, Evelta, element14 India). |
| Coil winding | 80 stators | Hand: a small geared winder and a printed comb. Volume: a semi-automatic coil winding machine (made in Gujarat, Tamil Nadu and Delhi NCR) with a 0.85 mm traverse. |
| Frame and top plate | 10 + 10 | SLA resin printing for prototypes (many Indian bureaus). Injection moulding in PC or POM once the design is frozen (tool rooms in Pune, Chennai, Faridabad). |
| Pins | 80 | 303 stainless on the same Swiss-type lathe as the poles, or moulded PEEK/POM. |
| PCBs (2-layer FR4) | 10 cell + 1 main | Fabricated and assembled in India (PCB Power, Lion Circuits, Circuit Systems India and others). |
| DRV8833, 74HC595, 74HC4051, MCP6002, AP63203, Pico | see schematics | All stocked by Indian distributors (Robu, Evelta, element14 India, Mouser/DigiKey India). DRV8833 pin-compatible clones also work. |
| 2S pack | 1 | 2 x 18650 cells imported through Indian distributors, assembled with a 2S BMS by Indian pack makers. A product sold in India needs BIS registration for the cells (IS 16046). |

**Per-dot cost driver** is labour on the coils. A 4-phase winding (A, B, -A, -B) on one continuous wire per phase keeps it to two wire ends per phase, 4 solder joints per dot.

## Limits to know

- Forces come from the first-order spreadsheet model. Build one actuator and measure force and hold (or model it in FEMM, free) before ordering 640 magnets.
- Runtime assumes 40 % of dots change per line and press scanning always on. Measure the real idle current of your build; it sets the slow-reading runtime.
- Neighbouring movers are 2.5 mm apart and pull on each other a little sideways; the tube takes it.
- The firmware has not been run on hardware.
