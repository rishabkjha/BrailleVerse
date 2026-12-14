// ============================================================
//  BRAILLE DISPLAY — CELL-WIDE PATTERN TESTER
//  3 × PCA9685  |  48 channels total (0–47)
//
//  Usage:
//    Open Serial Monitor at 115200 baud.
//    Type '1' -> Fires dots 1, 2, 3 (Left Column) in ALL 8 cells for 4 seconds.
//    Type '2' -> Fires dots 4, 5, 6 (Right Column) in ALL 8 cells for 4 seconds.
// ============================================================

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>

// --------------- DRV8833 Configuration ---------------
const int DIR_PIN = 26;

// --------------- PCA9685 instances ---------------
Adafruit_PWMServoDriver pcaLeft   = Adafruit_PWMServoDriver(0x40); // channels  0-15
Adafruit_PWMServoDriver pcaMiddle = Adafruit_PWMServoDriver(0x41); // channels 16-31
Adafruit_PWMServoDriver pcaRight  = Adafruit_PWMServoDriver(0x42); // channels 32-47

const uint16_t PWM_ON  = 2000;
const uint16_t PWM_OFF = 0;
const uint32_t PULSE_MS = 4000;

#define NUM_CELLS     8
#define DOTS_PER_CELL 6

// Mapping table updated to your calibrated layout mapping
const int cellDotToGlobalCh[NUM_CELLS][DOTS_PER_CELL] = {
  {   1,    0,    3,    2,    5,    4  },  // Cell 0
  {   7,    6,    9,    8,   11,   10  },  // Cell 1
  {  13,   12,   14,   15,   17,   16  },  // Cell 2
  {  19,   18,   21,   20,   23,   22  },  // Cell 3
  {  25,   24,   27,   26,   29,   28  },  // Cell 4
  {  31,   30,   33,   32,   35,   34  },  // Cell 5
  {  37,   36,   39,   38,   41,   40  },  // Cell 6
  {  43,   42,   45,   44,   47,   46  },  // Cell 7
};

// --------------- Low-level channel router ---------------
void setGlobalChannel(int globalCh, uint16_t pwmValue) {
  if (globalCh < 0 || globalCh > 47) return;

  if (globalCh < 16) {
    pcaLeft.setPWM(globalCh, 0, pwmValue);
  } else if (globalCh < 32) {
    pcaMiddle.setPWM(globalCh - 16, 0, pwmValue);
  } else {
    pcaRight.setPWM(globalCh - 32, 0, pwmValue);
  }
}

// --------------- Silence every driver ---------------
void stopAll() {
  for (int ch = 0; ch < 48; ch++) {
    setGlobalChannel(ch, PWM_OFF);
  }
}

// --------------- Pulse cell wide combinations ---------------
void pulsePattern(int mode) {
  stopAll();
  
  Serial.printf("\n[PULSE] Activating pattern %d across all cells — HIGH for %lu ms\n", mode, PULSE_MS);

  for (int cell = 0; cell < NUM_CELLS; cell++) {
    if (mode == 1) {
      setGlobalChannel(cellDotToGlobalCh[cell][0], PWM_ON);
      setGlobalChannel(cellDotToGlobalCh[cell][1], PWM_ON);
      setGlobalChannel(cellDotToGlobalCh[cell][2], PWM_ON);
    } else if (mode == 2) {
      setGlobalChannel(cellDotToGlobalCh[cell][3], PWM_ON);
      setGlobalChannel(cellDotToGlobalCh[cell][4], PWM_ON);
      setGlobalChannel(cellDotToGlobalCh[cell][5], PWM_ON);
    }
  }

  delay(PULSE_MS);
  stopAll();

  Serial.println("[DONE]  All pins returned to LOW.");
  Serial.println("Enter next command ('1' or '2'):");
}

// ===================== setup ========================
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(DIR_PIN, OUTPUT);
  digitalWrite(DIR_PIN, LOW);

  pcaLeft.begin();     pcaLeft.setPWMFreq(750);
  pcaMiddle.begin();   pcaMiddle.setPWMFreq(750);
  pcaRight.begin();    pcaRight.setPWMFreq(750);

  stopAll();

  Serial.println("===========================================");
  Serial.println("  Braille Display — Group Pattern Tester   ");
  Serial.println("===========================================");
  Serial.println("Commands:");
  Serial.println("  Type '1'  → Fires column dots 1, 2, 3 in ALL cells");
  Serial.println("  Type '2'  → Fires column dots 4, 5, 6 in ALL cells");
  Serial.println("-------------------------------------------");
  Serial.println("Enter '1' or '2' and press Enter:");
}

// ===================== loop =========================
String inputBuffer = "";

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();

    if (c == '\n' || c == '\r') {
      inputBuffer.trim();
      if (inputBuffer.length() > 0) {
        int command = inputBuffer.toInt();
        if (command == 1 || command == 2) {
          pulsePattern(command);
        } else {
          Serial.printf("[ERROR] '%s' is invalid. Enter '1' or '2'.\n", inputBuffer.c_str());
          Serial.println("Enter next command ('1' or '2'):");
        }
      }
      inputBuffer = "";
    } else {
      inputBuffer += c;
    }
  }
}