# BrailleVerse test model: one actuator, ~6.7x real size

This is a single big version of the v4 actuator, built from hardware-store parts, three 3D-printed parts, your 30 gauge wire and your DRV8833. It works the same way as the real one:
- a mover of magnets with like poles facing (N-N, S-S) and steel poles between them, sliding up and down;
- 8 coils in the order A+, B+, A-, B-, driven by one DRV8833;
- a magnetic latch at the top and bottom, holding with no power;
- the same 3 half-step move, the same kick-and-listen check, and the same press detection.

The stroke is 2.5 mm, which is the same fraction of the pole pitch as the real 0.7 mm. That means the drive sequence and the firmware logic carry over unchanged.

**What it proves:** that the N-N mover and 2-phase stator move and latch the way we expect, that pushing the pin produces a readable pulse, and that the firmware works. **What it does not prove:** the real cell's forces. At bigger size the latch grows faster than the motor force, so this model uses thick spacers to weaken its latch. Real-size forces still need the real-size part (or FEMM).

![section](test_actuator_section.png)

## Shopping list

| Qty | Part | Notes |
|---|---|---|
| 4 (+2 spare) | Ring magnet 10 x 3 mm, 3 mm hole, N35 or N52, axially magnetised | Robu, Amazon India, local magnet shops |
| 12 (+4) | M3 large washers DIN 9021 (9 OD x 3.2 x 0.8), plain steel | 4 stacked make one 3.2 mm pole |
| 2 | M5 plain washers DIN 125 (10 OD x 5.3 x 1.0), steel | The two latch plates |
| 2 | M3 nylon nuts | Non-magnetic; they clamp the mover and set part of the latch gap |
| 1 | M3 brass threaded rod, 60 mm (or stainless 304) | The "pin". Brass is best (not magnetic) |
| ~60 m (30 AWG) or ~45 m (30 SWG) | Your 30 gauge enamelled wire | About 30 g |
| 1 | Your DRV8833 breakout | |
| 1 | ESP32-S3 board | Or any Arduino; change the pins in the sketch |
| 2, 2, 2 | 22 k, 100 k, 10 k resistors | Sense and VREF |
| 4 | 1N4148 (or 2 x BAT54S) | Protects the ADC pins from the drive voltage |
| 2, 1, 1 | 10 nF, 10 uF, 470 uF (16 V) capacitors | |
| 1 | Supply: 5 V USB (2 A) or a 2S battery | See "Which gauge" |

## Printed parts (`print/`, STL and STEP)

Print in PETG or PLA with 0.2 mm layers and 4 walls.
- **bobbin**: stand it upright, no supports. Check that a magnet slides freely in the 10.6 mm bore, and ream it with a 10.5 mm drill by hand if it is tight.
- **top_cap**
- **bottom_spacer** and **top_spacer**, 5 mm each.
- **spacer_0.5mm … spacer_4.0mm**: these set the latch strength.

## Which gauge do you have? (both fit the same bobbin)

| | 30 AWG (0.255 mm) | 30 SWG (0.315 mm) |
|---|---|---|
| Per coil | 8 turns x 17 layers = 136 turns, ~7.3 m | 7 turns x 14 layers = 98 turns, ~5.2 m |
| Per phase (4 coils) | ~10 ohm | ~4.7 ohm |
| Supply | 5 V: 0.5 A, ~0.9 N. 2S (7.4 V): 0.74 A, ~1.4 N | **5 V only**: 1.07 A, ~1.4 N (2S would exceed the DRV8833's 1.5 A) |
| Press signal | ~1.8 V per m/s per phase | ~1.3 V per m/s per phase |

A firm press (~0.05 m/s) gives 65-90 mV per phase, so the ESP32 ADC reads it directly with no amplifier. Forces are estimates from the same model as the spreadsheet.

## Build

1. **Wind the stator.** Fill each 2.5 mm slot to the rib edge (22 mm). Slots run from 1 at the bottom to 8 at the top.
   - **Phase A** is one continuous wire: slot 1 clockwise, carry the wire up the notch in the ribs to slot 3 and wind it counter-clockwise, slot 5 clockwise, slot 7 counter-clockwise.
   - **Phase B** goes the same way on slots 2, 4, 6, 8.
   - Mount the bobbin on an M10 bolt wrapped in tape, in a hand drill or a slow winder, and count turns.
   - A drop of superglue at each slot change helps. Measure A and B; they should match within ~10 %.
2. **Build the mover on the rod.** Order: nylon nut, magnet (N up), 4 washers, magnet (N **down**), 4 washers, magnet (N up), 4 washers, magnet (N down), nylon nut.
   - Each new magnet repels hard. Push it on with the nut, holding the stack in a vise or pliers. Keep fingers out of the gap.
   - Mark N with a compass or a known magnet first.
   - Tighten until there are no gaps. Leave ~6 mm of rod below the bottom nut and the rest above.
3. **Stack it up.** From the bottom of the bore: M5 washer, bottom spacer, mover (rod pointing up), top spacer, M5 washer, cap (tape it on). The rod sticks out through the cap, which is your braille dot.

## Wire it

![wiring](test_wiring.png)

On the purple DRV8833 module:
- **Phase A:** OUT1 and OUT2.
- **Phase B:** OUT3 and OUT4.
- **EEP** is nSLEEP and goes to GPIO9. If the module has an EEP jumper to VCC, remove it.
- **ULT** is nFAULT and goes to GPIO8.

## Test it (sketch: `test_actuator/test_actuator.ino`, Serial Monitor at 115200)

1. **`W`** walks the field through all 8 states twice. The pin should jump between up and down. If it only twitches, one coil is wound backwards or a phase lead is swapped.
2. **`CAL`** finds the best commutation offset.
3. **`U` / `D`** move the pin. You want `verified` every time.
4. **Tune the latch.**
   - Swap the 5 mm spacers for thinner ones (4, 3, 2 mm …) to make the latch stronger. Keep going until U/D start failing, then go back one step.
   - Measure the hold by pressing the pin down on a kitchen scale until it lets go.
5. **`M`**, then open Tools > Serial Plotter and press the raised pin firmly. You will see the two phase pulses, 90 degrees apart, and the sketch prints `PRESS`.
6. **`T ms`** sets the step time; try 3 to 8 ms. The mover here is ~14 g against 0.17 g in the real cell, so it needs slower steps.

The sketch compiles cleanly against a stub of the Arduino API; it has not been run on hardware.
