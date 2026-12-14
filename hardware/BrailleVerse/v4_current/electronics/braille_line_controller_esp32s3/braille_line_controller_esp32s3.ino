// BrailleVerse v4: a line of 2x4 braille cells (default 10 cells = 80 dots) on a 2S Li-ion battery
// Board: ESP32-S3 (e.g. ESP32-S3-DevKitC-1 or any ESP32-S3-WROOM-1 module), Arduino IDE with the
// "esp32" core by Espressif, board "ESP32S3 Dev Module". Set Tools > CPU Frequency to 80 MHz to save battery.
// Wi-Fi and Bluetooth stay off unless you add them (they cost far more battery than the motors).
// Uses 15 GPIOs for any number of cells: the dots are reached through shift registers and muxes.
//
// Every dot is a vertical 2-phase moving-magnet linear motor with its own DRV8833 (bridge A = phase A,
// bridge B = phase B). The DRV8833s run straight from the battery (6.0 - 8.4 V) with NO PWM: the 42 AWG
// coils (~12 ohm per phase) set the current themselves. A move is three half-steps of a stepper sequence.
//
// All DRV8833 inputs (AIN1, AIN2, BIN1, BIN2) are one shared bus. Only the driver whose nSLEEP is high
// listens; nSLEEP lines come from a chain of 74HC595 shift registers, two per cell:
//   register 2c   : nSLEEP of dots 1..8 of cell c (bit 0 = dot 1)
//   register 2c+1 : bit 0 = INH of that cell's two 74HC4051 sense muxes (1 = off), bits 1..7 spare
// One dot moves at a time, so the battery never sees more than one actuator (~1.4 A peak).
//
// Sensing: a sleeping DRV8833 leaves its coils floating. Each cell has a phase-A mux and a phase-B mux;
// all cells' mux outputs join on two sense lines that feed two x21 amplifiers (ADC0, ADC1).
// After a move the mover's arrival pulse confirms it ("kick and listen"); a finger pushing a raised dot
// down makes a pulse too, reported as PRESS.
//
// Serial commands (115200 baud), cells 1..NCELLS, dots 1..8 in braille order:
//   U c d / D c d        raise / lower one dot
//   S c bbbbbbbb         set one cell ('1' = up, first char = dot 1)
//   L hh hh ...          set the whole line, one hex byte per cell (bit 0 = dot 1)
//   CAL c d / CALALL     find the commutation offset of one dot / every dot (saved to flash)
//   O c d n              set the offset by hand (n = 0..7, in 45 degree steps)
//   P                    toggle press detection (off saves a little power)
//   H counts             press threshold (default 150)
//   R                    toggle auto re-raise after a press
//   V                    battery voltage
//   ?                    status
// Events: MOVED c d UP|DOWN verified|UNVERIFIED, PRESS c d, FAULT, LOWBAT

#include <Arduino.h>
#include <EEPROM.h>
#include <math.h>

const uint8_t NCELLS = 10;
const uint8_t NDOTS = NCELLS * 8;
const uint8_t NREG = NCELLS * 2;

// ESP32-S3 pins. Analog inputs are on ADC1 (GPIO1-10), which keeps working if Wi-Fi is turned on.
// Avoided: strapping pins 0, 3, 45, 46; USB 19, 20; flash/PSRAM 26-37.
const uint8_t PIN_SENSE_A = 1, PIN_SENSE_B = 2, PIN_VBAT = 4;          // ADC1_CH0, CH1, CH3
const uint8_t PIN_AIN1 = 5, PIN_AIN2 = 6, PIN_BIN1 = 7, PIN_BIN2 = 15; // shared drive bus
const uint8_t PIN_SER = 11, PIN_SRCLK = 12, PIN_RCLK = 10, PIN_NOE = 9; // 74HC595 chain
const uint8_t PIN_MUX_S0 = 16, PIN_MUX_S1 = 17, PIN_MUX_S2 = 18;       // all muxes
const uint8_t PIN_NFAULT = 8;                                          // all DRV8833 nFAULT, wired-OR

const float VBAT_DIVIDER = (1000.0f + 330.0f) / 330.0f;   // 1 M over 330 k
const float VBAT_MIN = 6.0f;                             // design checked down to here
const float VBAT_NOM = 7.4f;
const uint16_t STEP_US_NOM = 700;   // half-step time at 7.4 V, scaled by 7.4 / Vbat

// Half-step field states in 45 degree steps: phase A, phase B current direction
const int8_t HALF[8][2] = {{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}};
// Pole pitch 1.7 mm, stroke 0.7 mm: one stroke is ~74 electrical degrees.
// Up:   field at off+2, off+3, off+4 (90, 135, 180 deg)    Down: off+0, off-1, off-2 (0, -45, -90 deg)
const int8_t SEQ_UP[3] = {2, 3, 4};
const int8_t SEQ_DOWN[3] = {0, -1, -2};

// Tunables
int pressThreshold = 150;
bool pressDetect = true, autoReraise = false;
uint8_t kickSteps = 2;            // drive this many of the 3 half-steps, then release and listen
const uint32_t WAKE_US = 1000;    // DRV8833 wake-up time
const uint32_t LISTEN_US = 4000;
const uint32_t BLANK_MS = 15;

uint8_t reg[NREG];                // shift register image
bool dotUp[NDOTS];
uint8_t offs[NDOTS];              // commutation offset in 45 degree steps (0..7)
int8_t downSign[NDOTS][2];        // learned EMF signs of a downward move (0 = unknown)
float baseA[NCELLS][8], baseB[NCELLS][8];
uint32_t blankUntil = 0;
float vbat = VBAT_NOM;

// ---------- shift registers ----------
void shiftAll() {
  for (int r = NREG - 1; r >= 0; r--)              // last register in the chain goes first
    for (int b = 7; b >= 0; b--) {
      digitalWrite(PIN_SER, (reg[r] >> b) & 1);
      digitalWrite(PIN_SRCLK, HIGH); digitalWrite(PIN_SRCLK, LOW);
    }
  digitalWrite(PIN_RCLK, HIGH); digitalWrite(PIN_RCLK, LOW);
}
void setSleepBit(uint8_t d, bool awake) {
  uint8_t c = d / 8, k = d % 8;
  if (awake) reg[2 * c] |= (1 << k); else reg[2 * c] &= ~(1 << k);
}
void selectMuxCell(int c) {                        // c < 0: all muxes off
  for (uint8_t i = 0; i < NCELLS; i++) reg[2 * i + 1] |= 1;
  if (c >= 0) reg[2 * c + 1] &= ~1;
}
void setMuxChannel(uint8_t k) {
  digitalWrite(PIN_MUX_S0, k & 1); digitalWrite(PIN_MUX_S1, (k >> 1) & 1); digitalWrite(PIN_MUX_S2, (k >> 2) & 1);
  delayMicroseconds(15);
}
void listenTo(uint8_t d) { selectMuxCell(d / 8); shiftAll(); setMuxChannel(d % 8); }

// ---------- battery ----------
float readVbat() {   // analogReadMilliVolts uses the chip's factory ADC calibration
  uint32_t s = 0; for (int i = 0; i < 16; i++) s += analogReadMilliVolts(PIN_VBAT);
  return (s / 16.0f) / 1000.0f * VBAT_DIVIDER;
}

// ---------- drive ----------
void busOff() { digitalWrite(PIN_AIN1, LOW); digitalWrite(PIN_AIN2, LOW); digitalWrite(PIN_BIN1, LOW); digitalWrite(PIN_BIN2, LOW); }
void phaseOut(uint8_t in1, uint8_t in2, int8_t s) {
  digitalWrite(in1, s > 0 ? HIGH : LOW); digitalWrite(in2, s < 0 ? HIGH : LOW);
}
void setState(int st) {
  st = ((st % 8) + 8) % 8;
  phaseOut(PIN_AIN1, PIN_AIN2, HALF[st][0]);
  phaseOut(PIN_BIN1, PIN_BIN2, HALF[st][1]);
}
void wake(uint8_t d) { setSleepBit(d, true); selectMuxCell(-1); shiftAll(); delayMicroseconds(WAKE_US); }
void sleepDot(uint8_t d) { busOff(); setSleepBit(d, false); shiftAll(); }
void sleepAllDrivers() { busOff(); for (uint8_t c = 0; c < NCELLS; c++) reg[2 * c] = 0; shiftAll(); }

// Runs the first n half-steps of the move. Step time follows the battery: same energy per step.
void drive(uint8_t d, bool up, uint8_t n) {
  uint32_t stepUs = (uint32_t)(STEP_US_NOM * VBAT_NOM / vbat);
  const int8_t *seq = up ? SEQ_UP : SEQ_DOWN;
  for (uint8_t i = 0; i < n && i < 3; i++) { setState(offs[d] + seq[i]); delayMicroseconds(stepUs); }
  busOff();
}

// Peak EMF seen while listening (ADC counts around the resting level)
void listen(uint8_t d, uint32_t us, float &pa, float &pb) {
  uint8_t c = d / 8, k = d % 8;
  listenTo(d);
  pa = pb = 0; float best = 0;
  uint32_t t0 = micros();
  while (micros() - t0 < us) {
    float a = analogRead(PIN_SENSE_A) - baseA[c][k], b = analogRead(PIN_SENSE_B) - baseB[c][k];
    float m = a * a + b * b;
    if (m > best) { best = m; pa = a; pb = b; }
  }
  selectMuxCell(-1); shiftAll();
}

int8_t sgn(float x) { return x > 0 ? 1 : (x < 0 ? -1 : 0); }

bool moveDot(uint8_t d, bool up, bool force = false) {
  if (dotUp[d] == up && !force) return true;
  if (vbat < VBAT_MIN) { Serial.println("LOWBAT"); return false; }
  wake(d); drive(d, up, kickSteps); sleepDot(d);
  float a, b; listen(d, LISTEN_US, a, b);
  bool verified = sqrtf(a * a + b * b) >= pressThreshold;
  if (verified) {
    int8_t s = up ? -1 : 1;     // store the signs of a DOWNWARD move
    if (downSign[d][0] == 0 && downSign[d][1] == 0) { downSign[d][0] = s * sgn(a); downSign[d][1] = s * sgn(b); }
    else verified = s * (a * downSign[d][0] + b * downSign[d][1]) > 0;
  }
  if (!verified) { wake(d); drive(d, up, 3); sleepDot(d); }
  dotUp[d] = up;
  blankUntil = millis() + BLANK_MS;
  Serial.printf("MOVED %u %u %s %s\n", d / 8 + 1, d % 8 + 1, up ? "UP" : "DOWN", verified ? "verified" : "UNVERIFIED");
  return verified;
}

// ---------- calibration (offsets saved in flash) ----------
const uint16_t EE_MAGIC = 0xB4A1;
void saveOffsets() { EEPROM.put(0, EE_MAGIC); for (uint8_t d = 0; d < NDOTS; d++) EEPROM.write(2 + d, offs[d]); EEPROM.commit(); }
void loadOffsets() {
  uint16_t m = 0; EEPROM.get(0, m);
  for (uint8_t d = 0; d < NDOTS; d++) offs[d] = (m == EE_MAGIC) ? (EEPROM.read(2 + d) & 7) : 0;
}

void calibrate(uint8_t d) {
  uint8_t best = offs[d]; float bestMag = -1;
  for (uint8_t o = 0; o < 8; o++) {
    offs[d] = o; float total = 0;
    for (int dir = 0; dir < 2; dir++) {
      bool up = dir == 0;
      wake(d); drive(d, up, kickSteps); sleepDot(d);
      float a, b; listen(d, LISTEN_US, a, b); total += sqrtf(a * a + b * b);
      wake(d); drive(d, up, 3); sleepDot(d); delay(5);
    }
    Serial.printf("CAL %u %u offset %u (%u deg): pulse %.0f\n", d / 8 + 1, d % 8 + 1, o, o * 45, total);
    if (total > bestMag) { bestMag = total; best = o; }
  }
  offs[d] = best; downSign[d][0] = downSign[d][1] = 0;
  wake(d); drive(d, false, 3); sleepDot(d); dotUp[d] = false;
  saveOffsets();
  Serial.printf("CAL %u %u done: offset %u, saved\n", d / 8 + 1, d % 8 + 1, best);
}

// ---------- finger presses: only raised dots can be pressed ----------
void scanForPresses() {
  if (!pressDetect || (int32_t)(millis() - blankUntil) < 0) return;
  for (uint8_t c = 0; c < NCELLS; c++) {
    uint8_t up = 0; for (uint8_t k = 0; k < 8; k++) if (dotUp[c * 8 + k]) up |= 1 << k;
    if (!up) continue;
    selectMuxCell(c); shiftAll();
    for (uint8_t k = 0; k < 8; k++) {
      if (!(up & (1 << k))) continue;
      setMuxChannel(k);
      float a = analogRead(PIN_SENSE_A) - baseA[c][k], b = analogRead(PIN_SENSE_B) - baseB[c][k];
      float mag = sqrtf(a * a + b * b);
      if (mag < pressThreshold / 2) { baseA[c][k] += 0.01f * a; baseB[c][k] += 0.01f * b; continue; }
      if (mag < pressThreshold) continue;
      uint8_t d = c * 8 + k;
      bool downward = (downSign[d][0] == 0 && downSign[d][1] == 0) || (a * downSign[d][0] + b * downSign[d][1]) > 0;
      if (downward) {
        dotUp[d] = false; blankUntil = millis() + BLANK_MS;
        Serial.printf("PRESS %u %u\n", c + 1, k + 1);
        if (autoReraise) { selectMuxCell(-1); shiftAll(); delay(150); moveDot(d, true); selectMuxCell(c); shiftAll(); }
      }
    }
  }
  selectMuxCell(-1); shiftAll();
}

void measureBaselines() {
  for (uint8_t c = 0; c < NCELLS; c++) {
    selectMuxCell(c); shiftAll();
    for (uint8_t k = 0; k < 8; k++) {
      setMuxChannel(k); float sa = 0, sb = 0;
      for (int i = 0; i < 32; i++) { sa += analogRead(PIN_SENSE_A); sb += analogRead(PIN_SENSE_B); }
      baseA[c][k] = sa / 32; baseB[c][k] = sb / 32;
    }
  }
  selectMuxCell(-1); shiftAll();
}

void setCell(uint8_t c, uint8_t bits) { for (uint8_t k = 0; k < 8; k++) moveDot(c * 8 + k, (bits >> k) & 1); }

void printStatus() {
  Serial.printf("vbat=%.2fV thr=%d press=%d reraise=%d kick=%u\n", vbat, pressThreshold, pressDetect, autoReraise, kickSteps);
  for (uint8_t c = 0; c < NCELLS; c++) {
    Serial.printf("cell %2u: ", c + 1);
    for (uint8_t k = 0; k < 8; k++) Serial.print(dotUp[c * 8 + k] ? '1' : '0');
    Serial.print("  offsets ");
    for (uint8_t k = 0; k < 8; k++) Serial.printf("%u", offs[c * 8 + k]);
    Serial.println("");
  }
}

bool cellDot(char *s, uint8_t &d, char **end) {
  char *q; long c = strtol(s, &q, 10); long k = strtol(q, &q, 10);
  if (end) *end = q;
  if (c < 1 || c > NCELLS || k < 1 || k > 8) return false;
  d = (c - 1) * 8 + (k - 1); return true;
}

void handleLine(char *line) {
  char *p = line; while (*p == ' ') p++;
  uint8_t d; char *q;
  if (!strncasecmp(p, "CALALL", 6)) { for (uint8_t i = 0; i < NDOTS; i++) calibrate(i); return; }
  if (!strncasecmp(p, "CAL", 3)) { if (cellDot(p + 3, d, nullptr)) calibrate(d); return; }
  char cmd = toupper(p[0]); char *rest = p + 1;
  switch (cmd) {
    case 'U': if (cellDot(rest, d, nullptr)) moveDot(d, true); break;
    case 'D': if (cellDot(rest, d, nullptr)) moveDot(d, false); break;
    case 'S': { long c = strtol(rest, &q, 10); while (*q == ' ') q++;
                if (c >= 1 && c <= NCELLS) for (uint8_t k = 0; k < 8 && q[k]; k++) if (q[k] == '0' || q[k] == '1') moveDot((c - 1) * 8 + k, q[k] == '1');
              } break;
    case 'L': { q = rest; for (uint8_t c = 0; c < NCELLS; c++) { char *e; long v = strtol(q, &e, 16); if (e == q) break; setCell(c, (uint8_t)v); q = e; } } break;
    case 'O': if (cellDot(rest, d, &q)) { offs[d] = (uint8_t)strtol(q, nullptr, 10) & 7; downSign[d][0] = downSign[d][1] = 0; saveOffsets(); } break;
    case 'P': pressDetect = !pressDetect; break;
    case 'H': { int n = atoi(rest); if (n > 0) pressThreshold = n; } break;
    case 'R': autoReraise = !autoReraise; break;
    case 'V': vbat = readVbat(); Serial.printf("VBAT %.2f\n", vbat); break;
    case '?': printStatus(); break;
  }
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);                   // 0 - ~3.1 V input range
  EEPROM.begin(256);
  const uint8_t outs[] = {PIN_AIN1, PIN_AIN2, PIN_BIN1, PIN_BIN2, PIN_SER, PIN_SRCLK, PIN_RCLK, PIN_NOE, PIN_MUX_S0, PIN_MUX_S1, PIN_MUX_S2};
  for (uint8_t i = 0; i < sizeof(outs); i++) { pinMode(outs[i], OUTPUT); digitalWrite(outs[i], LOW); }
  digitalWrite(PIN_NOE, HIGH);                      // registers off while loading (pull-ups keep muxes off)
  busOff();
  for (uint8_t c = 0; c < NCELLS; c++) { reg[2 * c] = 0; reg[2 * c + 1] = 1; }
  shiftAll();
  digitalWrite(PIN_NOE, LOW);
  pinMode(PIN_NFAULT, INPUT_PULLUP);
  loadOffsets();
  for (uint8_t d = 0; d < NDOTS; d++) { downSign[d][0] = downSign[d][1] = 0; }
  vbat = readVbat();
  delay(10);
  measureBaselines();
  for (uint8_t d = 0; d < NDOTS; d++) { dotUp[d] = true; moveDot(d, false, true); }   // start with every dot down
  Serial.println("BrailleVerse v4 (ESP32-S3) ready. First time: CALALL. Commands: U c d, D c d, S c bbbbbbbb, L hh.., CAL c d, O c d n, P, H, R, V, ?");
}

void loop() {
  static char buf[64]; static uint8_t len = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') { if (len) { buf[len] = 0; handleLine(buf); len = 0; } }
    else if (len < sizeof(buf) - 1) buf[len++] = ch;
  }
  static uint32_t lastV = 0;
  if (millis() - lastV > 1000) { lastV = millis(); vbat = readVbat(); }
  if (digitalRead(PIN_NFAULT) == LOW) { Serial.println("FAULT"); sleepAllDrivers(); delay(100); }
  scanForPresses();
}
