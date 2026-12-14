# BrailleVerse: a refreshable braille display

BrailleVerse is a low-cost, refreshable braille display. Text is typed in a web app, sent through Firebase Realtime Database, and an ESP32 raises and lowers the pins of each braille cell to show it.

This repository holds everything for the project: the web app, the firmware, the hardware design (CAD, schematics, calibration sheets) and the project report.

Team: Swastik Sharma, Aarushi Chatterjee, Ishana Chandra, Rishab Jha, Paramjyot Saini, Sahil Mangla.

## How it works

```
Web app (public/)  ->  Firebase Realtime Database  ->  ESP32  ->  PCA9685 PWM boards  ->  DRV8833 drivers  ->  braille dots
```

1. The **web app** (`public/index.html`, "Braille Text Sender") writes the text to Firebase.
2. The **ESP32** reads it, converts each character to its 6-dot braille pattern, and drives one motor channel per dot.
3. The production build drives **8 cells (48 dots)** with 3 x PCA9685 and 48 DRV8833 channels.

## Repository layout

| Folder | What is in it |
|---|---|
| `public/`, `firebase.json`, `.firebaserc` | The web app, deployed with Firebase Hosting. |
| `firmware/intel_final/` | **Final firmware.** `braille_8cell_production` (the 8-cell display), `mapping_tester` (fires each column to trace the wiring) and `i2c_scanner`. |
| `firmware/braille_intel/` | An earlier single-file version of the display firmware. |
| `firmware/capstone_esp32/` | The first capstone firmware (ESP32 + Firebase). |
| `firmware/ble_device_scan/`, `firmware/wifi/` | Small ESP32 test sketches: a BLE scan and a Wi-Fi access point text page. |
| `hardware/BrailleVerse/` | **Actuator and cell design.** Start with `v4_current/README.md`: STEP CAD, schematics, firmware for the Pico and ESP32-S3, and `motor_cal_v4.xlsx`. `older_versions/` keeps v1 to v3 for reference. |
| `hardware/test_model/` | A ~6.7x scale single-actuator test model with 3D-print files and a shopping list. |
| `hardware/capstone_pcb/` | Eagle library and source files, PCBA and Gerber files, Fusion 360 cell and coil-winding tool designs. |
| `hardware/solidworks_prototype/` | SolidWorks parts and assembly of the rotary-to-linear actuator prototype, plus a video of it working. |
| `archive/capstone_webapp_v1/` | The first version of the web app. |
| `docs/` | The project report (`BrailleVerse_Project_Report.pdf`) and the control board wiring diagram (`system_wiring_diagram.txt`). |

## Getting started

### Web app

```bash
npm install -g firebase-tools
firebase login
firebase deploy --only hosting
```

### Firmware

1. Open `firmware/intel_final/braille_8cell_production/braille_8cell_production.ino` in the Arduino IDE, with the ESP32 board package installed.
2. Install the libraries it includes: Adafruit PWM Servo Driver and Firebase ESP32 Client (`FirebaseESP32.h`).
3. Fill in your Wi-Fi networks and Firebase database secret. They are placeholders (`YOUR_...`) in this repository.
4. Run `mapping_tester` first, trace your wiring, and update `cellDotToGlobalCh[][]` in the production code to match.

## Status

The 8-cell ESP32 display (`firmware/intel_final`) is the working build. The v4 linear-motor cell in `hardware/BrailleVerse/v4_current` is a design: its firmware compiles but has not been run on hardware, and its forces come from a first-order model.
