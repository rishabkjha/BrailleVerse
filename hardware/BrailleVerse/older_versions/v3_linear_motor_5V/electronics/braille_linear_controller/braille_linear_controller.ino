// BrailleVerse v3: 2x4 cell of vertical 2-phase linear motors
// Board: Raspberry Pi Pico (RP2040), Arduino IDE with the "Raspberry Pi Pico/RP2040" core (earlephilhower).
//
// Each actuator is a tubular moving-magnet linear motor with two phases (A, B), driven by its own
// DRV8833 (bridge A = phase A, bridge B = phase B). The four DRV8833 inputs are a shared PWM bus;
// only the driver whose nSLEEP is high responds, every other driver is asleep with its outputs
// floating, so its coils can be listened to.
//
// Moving a dot: the field angle is stepped smoothly from the start position to the end position,
// kept 90 electrical degrees ahead of the mover (maximum force), like microstepping a stepper motor.
// Pole pitch 1.3 mm and stroke 0.7 mm, so one move is ~97 electrical degrees.
//
// Sensing: when a mover moves, phases A and B produce EMFs 90 degrees apart (like an encoder).
// Their size gives speed, the vector direction gives which way it moved.
//
// Serial commands (115200 baud):
//   U n / D n      raise / lower dot n (1..8)
//   S bbbbbbbb     set all dots ('1' = up, left char = dot 1)
//   CAL n          find the commutation offset for dot n (moves it up and down 12 times)
//   O n deg        set dot n's commutation offset by hand
//   ?              status
//   H counts       press-detect threshold (default 150)
//   R              toggle auto re-raise after a press
// Events: MOVED n UP|DOWN verified|UNVERIFIED, PRESS n, FAULT

#include <Arduino.h>
#include <math.h>

const uint8_t NDOTS = 8;
const uint8_t PIN_AIN1 = 0, PIN_AIN2 = 1, PIN_BIN1 = 2, PIN_BIN2 = 3;   // PWM bus to all drivers
const uint8_t PIN_SLEEP0 = 4;                                         // nSLEEP of dot n on GP(3+n)
const uint8_t PIN_MUX_S0 = 12, PIN_MUX_S1 = 13, PIN_MUX_S2 = 14;
const uint8_t PIN_NFAULT = 15;
const uint8_t PIN_SENSE_A = 26, PIN_SENSE_B = 27;

const float POLE_PITCH_MM = 1.3f, STROKE_MM = 0.7f;
const float TRAVEL_DEG = 180.0f * STROKE_MM / POLE_PITCH_MM;   // ~96.9 electrical degrees
const uint16_t PWM_RANGE = 1000;

// Tunables
float moveMs = 3.0f;           // full open-loop move time
float kickFraction = 0.6f;     // drive this share of the travel, then release and listen
float amplitude = 1.0f;        // 0..1 of full PWM
int pressThreshold = 150;      // ADC counts of EMF vector magnitude
bool autoReraise = false;

const uint32_t WAKE_US = 1000;   // DRV8833 nSLEEP wake-up time
const uint32_t LISTEN_US = 5000;
const uint32_t BLANK_MS = 15;

bool dotUp[NDOTS];
float offsetDeg[NDOTS];          // electrical angle of the mover in the DOWN position (per dot, from CAL)
float downVecA[NDOTS], downVecB[NDOTS];   // learned EMF direction for a downward move
float baseA[NDOTS], baseB[NDOTS];
uint32_t blankUntil = 0;

void setMux(uint8_t k) {
  digitalWrite(PIN_MUX_S0, k & 1); digitalWrite(PIN_MUX_S1, (k >> 1) & 1); digitalWrite(PIN_MUX_S2, (k >> 2) & 1);
  delayMicroseconds(15);
}
void readEmf(uint8_t k, float &a, float &b) {   // EMF in ADC counts relative to rest level
  a = analogRead(PIN_SENSE_A) - baseA[k];
  b = analogRead(PIN_SENSE_B) - baseB[k];
}

void phaseOut(uint8_t in1, uint8_t in2, float v) {     // v in -1..1, fast decay
  int duty = (int)(fabsf(v) * PWM_RANGE);
  if (v >= 0) { analogWrite(in1, duty); analogWrite(in2, 0); }
  else        { analogWrite(in1, 0);    analogWrite(in2, duty); }
}
void setField(float deg, float amp) {
  float r = deg * (float)M_PI / 180.0f;
  phaseOut(PIN_AIN1, PIN_AIN2, amp * cosf(r));
  phaseOut(PIN_BIN1, PIN_BIN2, amp * sinf(r));
}
void busOff() { analogWrite(PIN_AIN1, 0); analogWrite(PIN_AIN2, 0); analogWrite(PIN_BIN1, 0); analogWrite(PIN_BIN2, 0); }
void wake(uint8_t k) { digitalWrite(PIN_SLEEP0 + k, HIGH); delayMicroseconds(WAKE_US); }
void sleepAll() { busOff(); for (uint8_t k = 0; k < NDOTS; k++) digitalWrite(PIN_SLEEP0 + k, LOW); }

// Drive the field so the mover goes from its current end to the other; fraction < 1 stops early.
void drive(uint8_t k, bool up, float fraction) {
  float from = offsetDeg[k] + (up ? 0 : TRAVEL_DEG);
  float span = (up ? TRAVEL_DEG : -TRAVEL_DEG) * fraction;
  float lead = up ? 90.0f : -90.0f;
  const int steps = 60;
  uint32_t stepUs = (uint32_t)(moveMs * 1000.0f * fraction / steps);
  for (int i = 0; i <= steps; i++) {
    float s = (float)i / steps;
    float pos = from + span * (0.5f - 0.5f * cosf((float)M_PI * s));   // smooth start and stop
    setField(pos + lead, amplitude);
    delayMicroseconds(stepUs);
  }
  if (fraction >= 1.0f) { setField(from + span, amplitude * 0.5f); delay(1); }   // settle aligned at the end
  busOff();
}

// Returns the peak EMF vector seen while listening.
void listen(uint8_t k, uint32_t us, float &pa, float &pb) {
  setMux(k); pa = pb = 0; float best = 0;
  uint32_t t0 = micros();
  while (micros() - t0 < us) {
    float a, b; readEmf(k, a, b);
    float m = a * a + b * b;
    if (m > best) { best = m; pa = a; pb = b; }
  }
}

bool moveDot(uint8_t k, bool up, bool force = false) {
  if (dotUp[k] == up && !force) return true;
  wake(k);
  drive(k, up, kickFraction);
  digitalWrite(PIN_SLEEP0 + k, LOW);           // outputs float: the coils can be heard
  float a, b; listen(k, LISTEN_US, a, b);
  float mag = sqrtf(a * a + b * b);
  bool verified = mag >= pressThreshold;
  if (verified) {
    float sgn = up ? -1.0f : 1.0f;             // learn the EMF direction of a downward move
    if (downVecA[k] == 0 && downVecB[k] == 0) { downVecA[k] = sgn * a / mag; downVecB[k] = sgn * b / mag; }
    else verified = sgn * (a * downVecA[k] + b * downVecB[k]) > 0;
  }
  if (!verified) { wake(k); drive(k, up, 1.0f); digitalWrite(PIN_SLEEP0 + k, LOW); }
  dotUp[k] = up;
  blankUntil = millis() + BLANK_MS;
  Serial.printf("MOVED %u %s %s\n", k + 1, up ? "UP" : "DOWN", verified ? "verified" : "UNVERIFIED");
  return verified;
}

// Try 12 commutation offsets and keep the one that gives the strongest arrival pulse.
void calibrate(uint8_t k) {
  float bestOff = offsetDeg[k], bestMag = -1;
  float savedThr = pressThreshold;
  for (int i = 0; i < 12; i++) {
    offsetDeg[k] = i * 30.0f;
    downVecA[k] = downVecB[k] = 0;
    float total = 0;
    for (int dir = 0; dir < 2; dir++) {
      bool up = dir == 0;
      wake(k); drive(k, up, kickFraction); digitalWrite(PIN_SLEEP0 + k, LOW);
      float a, b; listen(k, LISTEN_US, a, b); total += sqrtf(a * a + b * b);
      wake(k); drive(k, up, 1.0f); digitalWrite(PIN_SLEEP0 + k, LOW);   // make sure it got there
      delay(5);
    }
    Serial.printf("CAL %u offset %3d deg: pulse %.0f\n", k + 1, i * 30, total);
    if (total > bestMag) { bestMag = total; bestOff = offsetDeg[k]; }
  }
  offsetDeg[k] = bestOff; downVecA[k] = downVecB[k] = 0; pressThreshold = savedThr;
  dotUp[k] = false;
  Serial.printf("CAL %u done: offset %.0f deg (use 'O %u %.0f' to set it again after reset)\n", k + 1, bestOff, k + 1, bestOff);
}

void scanForPresses() {
  if ((int32_t)(millis() - blankUntil) < 0) return;
  for (uint8_t k = 0; k < NDOTS; k++) {
    setMux(k);
    float a, b; readEmf(k, a, b);
    float mag = sqrtf(a * a + b * b);
    if (mag < pressThreshold / 2) { baseA[k] += 0.01f * a; baseB[k] += 0.01f * b; continue; }
    if (!dotUp[k] || mag < pressThreshold) continue;
    bool downward = (downVecA[k] == 0 && downVecB[k] == 0) || (a * downVecA[k] + b * downVecB[k]) > 0;
    if (downward) {
      dotUp[k] = false; blankUntil = millis() + BLANK_MS;
      Serial.printf("PRESS %u\n", k + 1);
      if (autoReraise) { delay(150); moveDot(k, true); }
    }
  }
}

void printStatus() {
  Serial.print("state ");
  for (uint8_t k = 0; k < NDOTS; k++) Serial.print(dotUp[k] ? '1' : '0');
  Serial.printf("  move=%.1fms kick=%.2f amp=%.2f thr=%d reraise=%d\n", moveMs, kickFraction, amplitude, pressThreshold, autoReraise);
  for (uint8_t k = 0; k < NDOTS; k++) {
    setMux(k); float a, b; readEmf(k, a, b);
    Serial.printf("dot %u: offset=%.0f emf=(%.0f,%.0f) downVec=(%.2f,%.2f)\n", k + 1, offsetDeg[k], a, b, downVecA[k], downVecB[k]);
  }
}

void handleLine(char *line) {
  char *p = line; while (*p == ' ') p++;
  if (!strncasecmp(p, "CAL", 3)) { int n = atoi(p + 3); if (n >= 1 && n <= 8) calibrate(n - 1); return; }
  char c = toupper(p[0]); char *rest = p + 1;
  int n = atoi(rest);
  switch (c) {
    case 'U': if (n >= 1 && n <= 8) moveDot(n - 1, true); break;
    case 'D': if (n >= 1 && n <= 8) moveDot(n - 1, false); break;
    case 'S': { while (*rest == ' ') rest++; for (uint8_t k = 0; k < NDOTS && rest[k]; k++) { if (rest[k] == '0' || rest[k] == '1') moveDot(k, rest[k] == '1'); } } break;
    case 'O': { char *q; long d = strtol(rest, &q, 10); float deg = strtof(q, nullptr); if (d >= 1 && d <= 8) offsetDeg[d - 1] = deg; } break;
    case 'H': if (n > 0) pressThreshold = n; break;
    case 'R': autoReraise = !autoReraise; break;
    case '?': printStatus(); break;
  }
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogWriteFreq(40000); analogWriteRange(PWM_RANGE);
  pinMode(PIN_AIN1, OUTPUT); pinMode(PIN_AIN2, OUTPUT); pinMode(PIN_BIN1, OUTPUT); pinMode(PIN_BIN2, OUTPUT);
  for (uint8_t k = 0; k < NDOTS; k++) { pinMode(PIN_SLEEP0 + k, OUTPUT); offsetDeg[k] = 0; downVecA[k] = downVecB[k] = 0; }
  sleepAll();
  pinMode(PIN_MUX_S0, OUTPUT); pinMode(PIN_MUX_S1, OUTPUT); pinMode(PIN_MUX_S2, OUTPUT);
  pinMode(PIN_NFAULT, INPUT_PULLUP);
  delay(10);
  for (uint8_t k = 0; k < NDOTS; k++) {                  // resting level of each sense channel
    setMux(k); float sa = 0, sb = 0;
    for (int i = 0; i < 64; i++) { sa += analogRead(PIN_SENSE_A); sb += analogRead(PIN_SENSE_B); }
    baseA[k] = sa / 64; baseB[k] = sb / 64;
  }
  for (uint8_t k = 0; k < NDOTS; k++) { dotUp[k] = true; wake(k); drive(k, false, 1.0f); digitalWrite(PIN_SLEEP0 + k, LOW); dotUp[k] = false; }
  blankUntil = millis() + BLANK_MS;
  Serial.println("BrailleVerse v3 ready. Run 'CAL n' once per dot. Commands: U n, D n, S bbbbbbbb, CAL n, O n deg, ?, H counts, R");
}

void loop() {
  static char buf[40]; static uint8_t len = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') { if (len) { buf[len] = 0; handleLine(buf); len = 0; } }
    else if (len < sizeof(buf) - 1) buf[len++] = ch;
  }
  if (digitalRead(PIN_NFAULT) == LOW) { Serial.println("FAULT"); sleepAll(); delay(100); }
  scanForPresses();
}
