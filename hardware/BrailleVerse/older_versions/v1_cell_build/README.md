# BrailleVerse 2x4 cell: build package

Design C1 from `motor_cal_v2.xlsx` (Design spec tab): about 0.2 N (21 g) passive hold per dot, 0.7 mm dot lift, 5 V / ~1 A / 3 ms pulses, actuators lying flat behind the cell like commercial piezo cells.

## 1. Can a finger press make an electrical pulse?

Yes. The coil cannot tell who moves the magnet core. If a finger pushes a raised dot down hard enough to break the latch (more than ~0.2 N), the core slides 0.7 mm back through the coil and induces a voltage `V = k x v`.

- k (force constant, which equals the EMF constant) is ~0.34 V per m/s, or 0.24 in the pessimistic case, from the spreadsheet.
- A deliberate press moves the core at roughly 0.02 to 0.2 m/s, so expect a **pulse of about 5 to 70 mV lasting a few to ~30 ms**. Its polarity is opposite to the pulse seen when the dot is raised. This is an estimate; measure it on the prototype.
- That is too small to read directly, so the circuit below amplifies it x21 before the microcontroller's ADC.
- Normal reading touches stay below the 0.2 N latch force, so they move nothing and make no pulse. Only a firm press counts as input, and afterwards that dot is physically down (the firmware can re-raise it).
- This only works because the wedge is a plain 45 degree ramp that a press can push back. A wedge with a flat "dwell" at the top would lock the dot mechanically: stronger hold, but no press input.

## 2. CAD (opens in SolidWorks)

All files are STEP (AP214, millimetres). In SolidWorks use **File > Open** and pick the `.step` file. An assembly STEP opens as a SolidWorks assembly with one part per body; save it as `.SLDASM` and the parts as `.SLDPRT`.

| File | What it is |
|---|---|
| `cad/actuator_assembly.step` | One actuator, 12 bodies, core in the down (back) position |
| `cad/braille_cell_assembly.step` | Full 2x4 cell, all dots down |
| `cad/braille_cell_assembly_all_dots_up.step` | Same cell, all dots up (cores forward, sliders moved, pins raised) |
| `cad/parts/*.step` | Every part on its own (the 8 pins and 8 sliders differ in length) |
| `cad/generate_cad.py` | CadQuery script that generated everything; change a number and re-run |

Both cell states were checked for interference: no two parts overlap.

**Layout.** X runs along the braille line, Y up the page (row 1 at y = 0, row 4 at y = -7.5), Z up; the reading surface is z = 0. Dot pitch 2.5 mm, cell width 6.4 mm (metec uses 6.42). Each actuator lies along Y behind the cell and pushes a slider (pushrod plus 45 degree wedge) under its pin. The four actuators of a column stack 3.3 mm apart in Z, and the right column is offset half a step so the bores clear each other. Each pin is long enough to reach its own layer: 4.8 / 8.1 / 11.4 / 14.7 mm for dots 1, 2, 3, 7 and 6.45 / 9.75 / 13.05 / 16.35 mm for dots 4, 5, 6, 8.

**Actuator stack (axial, from the back):** rear soft-iron washer 0.3, rear shim 0.8, core (N52 2x1 mm magnet, 0.8 mm iron spacer, N52 2x1 mm magnet, like poles facing), 0.7 mm free travel, front shim 0.5, front soft-iron washer 0.3 with a 1.4 mm hole. A 2.2 mm polyimide guide tube, a 2.0 mm coil centred on the spacer's mid-travel, and sleeves either side. OD 2.8 mm, length 5.4 mm.

![section](images/actuator_section.png)
![inside](images/cell_internal_up.png)

## 3. Parts list (one cell)

**Mechanical**

| Qty | Part | Notes |
|---|---|---|
| 16 | N52 NdFeB disc 2.0 x 1.0 mm, axially magnetised | Two per actuator, glued like poles facing onto the spacer (use a jig, they repel hard) |
| 8 | Soft iron disc 2.0 x 0.8 mm | Cut from 2 mm DT4 / 1018 rod |
| 16 | Soft iron washer 2.8 OD x 0.3 mm | 8 solid (rear), 8 with a 1.4 mm hole (front); laser-cut or etched from 0.3 mm low-carbon steel |
| 8 | Polyimide tube 2.2 OD / 2.1 ID x 4.8 mm | |
| ~7 m | 42 AWG enamelled copper (0.064 mm bare) | ~0.85 m per coil plus leads |
| 1 roll | 0.05 mm Kapton film or tape | Shim stacks: start with 0.8 mm rear and 0.5 mm front |
| 8 | Pins, 1.3 mm dia, lengths above | Non-magnetic: PTFE, acetal, or 300-series stainless |
| 8 | Sliders (pushrod + wedge) | SLA resin print, or glue a 1.3 mm PTFE rod into a printed wedge |
| 1 each | `cell_body`, `top_plate` | SLA resin print (0.05 mm accuracy); thinnest walls are ~0.25 mm |

**Electronics**

| Qty | Part |
|---|---|
| 1 | Raspberry Pi Pico (RP2040) |
| 4 | DRV8833 dual H-bridge breakout (Pololu 2130 or Adafruit 3297) |
| 1 | 74HC4051 8:1 analog mux |
| 2 | MCP6001 op-amp (one sense amp, one VREF buffer), or one MCP6002 |
| 8 | BAT54S dual Schottky diode (input clamps) |
| 8 + 8 | 10 k and 100 k resistors (sense series, coil bias) |
| 3, 1, 1 | 10 k, 200 k, 1 k resistors (VREF divider and Rg, Rf, ADC filter) |
| 1, 1, 1, 4 | 470 uF/10 V, 1 uF, 1 nF, 100 nF capacitors |
| 1 | 5 V 2 A supply (only one coil fires at a time) |

## 4. Electronics

- **Drive:** each coil sits on one H-bridge of a DRV8833. IN1 = 1, IN2 = 0 raises the dot; IN1 = 0, IN2 = 1 lowers it; both 0 lets the coil float (coast), which is when it can be listened to. Holding a dot takes zero power.
- **Sense:** one end of each coil (xOUT2) is biased to 1.65 V through 100 k. The other end (xOUT1) goes through 10 k and two Schottky clamps, which protect the 3.3 V parts from the 5 V drive, into the mux. The mux output is amplified x21 around 1.65 V and read by the Pico ADC. A 10 mV coil pulse becomes ~0.21 V, about 260 ADC counts.

![channel](electronics/channel_schematic.png)
![sense](electronics/sense_amp_schematic.png)
![vref](electronics/vref_schematic.png)

**Wiring**

| Dot | DRV8833 board / bridge | Pico IN1, IN2 | Mux input |
|---|---|---|---|
| 1 | 1 / A | GP0, GP1 | Y0 |
| 2 | 1 / B | GP2, GP3 | Y1 |
| 3 | 2 / A | GP4, GP5 | Y2 |
| 4 | 2 / B | GP6, GP7 | Y3 |
| 5 | 3 / A | GP8, GP9 | Y4 |
| 6 | 3 / B | GP10, GP11 | Y5 |
| 7 | 4 / A | GP12, GP13 | Y6 |
| 8 | 4 / B | GP14, GP15 | Y7 |

Mux S0/S1/S2 go to GP16/17/18 and the mux enable to GND. All DRV8833 SLP/nSLEEP pins go to GP20 and all nFAULT pins to GP21. The amplifier output goes to GP26 (ADC0). Grounds are common; 5 V feeds every DRV8833 VM with the 470 uF capacitor across it.

## 5. Firmware

`electronics/braille_cell_controller/braille_cell_controller.ino`, for the Arduino IDE with the "Raspberry Pi Pico/RP2040" board package (earlephilhower). It compiles cleanly against a stub of the Arduino API; it has not been run on hardware yet.

Serial commands at 115200 baud: `U 3` raises dot 3, `D 3` lowers it, `S 10110000` sets all eight, `?` prints status, `K 1000` sets the kick length (us), `P 3` the fallback pulse (ms), `H 120` the press threshold (ADC counts), and `R` toggles auto re-raise after a press.

Moving a dot uses "kick and listen". A short drive (1 ms) breaks the latch and launches the core, then the driver lets go and the firmware listens for the arrival pulse. If it hears it, the move is reported `verified`; if not, it fires a full 3 ms pulse and reports `UNVERIFIED`. The first verified move of each dot teaches it which pulse polarity means "up". While idle it scans all eight coils for presses and prints `PRESS n`.

**Bench tuning order:**
1. Adjust the front shim until a dot holds ~20 g (hang a 20 g weight on the pin).
2. Confirm a full 3 ms pulse moves the dot both ways.
3. Shorten `K` until moves stop being `verified`, then set it ~30 % above that.
4. Watch `?` while pressing a dot and set `H` about halfway between the noise and the press peak.

## Limits to know

- Forces come from the first-order spreadsheet model; the shim stack is there to correct them on the bench.
- The coil is modelled potted with no housing (2.8 mm OD), because a 0.05 mm metal housing is not practical.
- Pins return down only under finger pressure and their small weight. If they stick, a captive T-slot in the wedge can pull them down positively.
