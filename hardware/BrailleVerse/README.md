# BrailleVerse: all project files

Start with **v4_current/README.md**. v4 is the design that meets the three requirements: a standard 2x4 cell, 10+ cells on one 2S battery, and made in India.

| Folder | What it is |
|---|---|
| `v4_current/` | **Current design.** Vertical 2-phase linear motor under each dot, 2S battery, 80-dot driver boards. Contains the README (power table, India sourcing), `motor_cal_v4.xlsx`, SolidWorks-ready STEP CAD (actuator, cell, 10-cell line), schematics, and firmware for the Raspberry Pi Pico and the ESP32-S3. |
| `older_versions/v3_linear_motor_5V/` | First vertical linear-motor version, 5 V supply, 40 AWG. Superseded by v4. |
| `older_versions/v2_flat_lever_superseded/` | Flat actuator with a wedge, which was the wrong concept. Kept for reference only. |
| `older_versions/motor_cal_original.xlsx` | Your original spreadsheet. |

The firmware compiles but has not been run on hardware. The forces come from a first-order model, so build and measure one actuator before ordering parts for 80.
