// BrailleVerse test actuator: ONE scaled-up 2-phase linear actuator on one DRV8833.
// Board: ESP32-S3 (Arduino "esp32" core, board "ESP32S3 Dev Module"). Works on other Arduinos if you change the pins
// and remove analogSetAttenuation / analogReadMilliVolts.
//
// Wiring (DRV8833 breakout pin names: Pololu-style / purple module):
//   AIN1/IN1 -> GPIO5   AIN2/IN2 -> GPIO6   BIN1/IN3 -> GPIO7   BIN2/IN4 -> GPIO15
//   nSLEEP/EEP -> GPIO9 nFAULT/ULT -> GPIO8   VM/VCC -> 5 V (30 SWG) or 5-8.4 V (30 AWG)   GND -> GND
//   AOUT1, AOUT2 -> phase A coil ends   BOUT1, BOUT2 -> phase B coil ends
// Sense (lets you see the pin being pushed):
//   VREF: two 10 k from 3.3 V to GND, 10 uF across the bottom one = 1.65 V
//   AOUT2 -> 100 k -> VREF      AOUT1 -> 22 k -> GPIO1 (with 10 nF to GND and 2 x 1N4148/BAT54S clamps to 3.3 V and GND)
//   BOUT2 -> 100 k -> VREF      BOUT1 -> 22 k -> GPIO2 (same)
//
// Serial commands (115200 baud, newline):
//   U / D        move up / down (kick, listen, finish if needed)
//   F n          hold field state n (0..7) for 300 ms: the mover jumps to line up with it (coil check)
//   W            walk through all 8 states slowly (watch the pin step up and down)
//   CAL          try the 8 commutation offsets, keep the best
//   O n          set the offset (0..7)
//   T ms         half-step time (default 5 ms for this big mover)
//   K n          kick steps before listening (1..3, default 2)
//   H counts     press threshold (default 60)
//   M            toggle streaming phase A,B EMF for the Serial Plotter
//   ?            status
// Events: MOVED UP|DOWN verified|UNVERIFIED, PRESS, FAULT

#include <Arduino.h>

const uint8_t PIN_AIN1 = 5, PIN_AIN2 = 6, PIN_BIN1 = 7, PIN_BIN2 = 15, PIN_NSLEEP = 9, PIN_NFAULT = 8;
const uint8_t PIN_SENSE_A = 1, PIN_SENSE_B = 2;

const int8_t HALF[8][2] = {{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}};
const int8_t SEQ_UP[3] = {2, 3, 4};      // field 90, 135, 180 deg ahead of the down position
const int8_t SEQ_DOWN[3] = {0, -1, -2};  // field 0, -45, -90 deg

uint8_t offs = 0, kickSteps = 2;
uint16_t stepMs = 5;
int pressThreshold = 60;
bool up = false, stream = false;
int8_t downSign[2] = {0, 0};
float baseA = 2048, baseB = 2048;
uint32_t blankUntil = 0;

void phaseOut(uint8_t in1, uint8_t in2, int8_t s) { digitalWrite(in1, s > 0); digitalWrite(in2, s < 0); }
void setState(int st) { st = ((st % 8) + 8) % 8; phaseOut(PIN_AIN1, PIN_AIN2, HALF[st][0]); phaseOut(PIN_BIN1, PIN_BIN2, HALF[st][1]); }
void busOff() { digitalWrite(PIN_AIN1, LOW); digitalWrite(PIN_AIN2, LOW); digitalWrite(PIN_BIN1, LOW); digitalWrite(PIN_BIN2, LOW); }
void wake() { digitalWrite(PIN_NSLEEP, HIGH); delay(1); }
void sleepDrv() { busOff(); digitalWrite(PIN_NSLEEP, LOW); }   // outputs float: the coils can be heard

void drive(bool toUp, uint8_t n) {
  const int8_t *seq = toUp ? SEQ_UP : SEQ_DOWN;
  for (uint8_t i = 0; i < n && i < 3; i++) { setState(offs + seq[i]); delay(stepMs); }
  busOff();
}

void listen(uint32_t ms, float &pa, float &pb) {
  pa = pb = 0; float best = 0; uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    float a = analogRead(PIN_SENSE_A) - baseA, b = analogRead(PIN_SENSE_B) - baseB, m = a * a + b * b;
    if (m > best) { best = m; pa = a; pb = b; }
  }
}
int8_t sgn(float x) { return x > 0 ? 1 : (x < 0 ? -1 : 0); }

void moveTo(bool toUp) {
  wake(); drive(toUp, kickSteps); sleepDrv();
  float a, b; listen(4 * stepMs + 10, a, b);
  bool ok = sqrtf(a * a + b * b) >= pressThreshold;
  if (ok) {
    int8_t s = toUp ? -1 : 1;
    if (!downSign[0] && !downSign[1]) { downSign[0] = s * sgn(a); downSign[1] = s * sgn(b); }
    else ok = s * (a * downSign[0] + b * downSign[1]) > 0;
  }
  if (!ok) { wake(); drive(toUp, 3); sleepDrv(); }
  up = toUp; blankUntil = millis() + 50;
  Serial.printf("MOVED %s %s (pulse %.0f,%.0f)\n", toUp ? "UP" : "DOWN", ok ? "verified" : "UNVERIFIED", a, b);
}

void calibrate() {
  uint8_t best = 0; float bestMag = -1;
  for (uint8_t o = 0; o < 8; o++) {
    offs = o; float total = 0;
    for (int dir = 0; dir < 2; dir++) {
      bool toUp = dir == 0;
      wake(); drive(toUp, kickSteps); sleepDrv();
      float a, b; listen(4 * stepMs + 10, a, b); total += sqrtf(a * a + b * b);
      wake(); drive(toUp, 3); sleepDrv(); delay(50);
    }
    Serial.printf("CAL offset %u (%u deg): pulse %.0f\n", o, o * 45, total);
    if (total > bestMag) { bestMag = total; best = o; }
  }
  offs = best; downSign[0] = downSign[1] = 0;
  wake(); drive(false, 3); sleepDrv(); up = false;
  Serial.printf("CAL done: offset %u. Set it after a reset with 'O %u'\n", best, best);
}

void handleLine(char *p) {
  while (*p == ' ') p++;
  if (!strncasecmp(p, "CAL", 3)) { calibrate(); return; }
  int n = atoi(p + 1);
  switch (toupper(p[0])) {
    case 'U': moveTo(true); break;
    case 'D': moveTo(false); break;
    case 'F': wake(); setState(n); delay(300); sleepDrv(); Serial.printf("held state %d\n", n & 7); break;
    case 'W': wake(); for (int s = 0; s < 16; s++) { setState(s); Serial.printf("state %d\n", s & 7); delay(400); } sleepDrv(); break;
    case 'O': offs = n & 7; downSign[0] = downSign[1] = 0; break;
    case 'T': if (n > 0) stepMs = n; break;
    case 'K': if (n >= 1 && n <= 3) kickSteps = n; break;
    case 'H': if (n > 0) pressThreshold = n; break;
    case 'M': stream = !stream; break;
    case '?': Serial.printf("%s offset=%u step=%ums kick=%u thr=%d A=%.0f B=%.0f\n", up ? "UP" : "DOWN", offs, stepMs, kickSteps, pressThreshold,
                            analogRead(PIN_SENSE_A) - baseA, analogRead(PIN_SENSE_B) - baseB); break;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_AIN1, OUTPUT); pinMode(PIN_AIN2, OUTPUT); pinMode(PIN_BIN1, OUTPUT); pinMode(PIN_BIN2, OUTPUT);
  pinMode(PIN_NSLEEP, OUTPUT); pinMode(PIN_NFAULT, INPUT_PULLUP);
  sleepDrv();
  analogReadResolution(12); analogSetAttenuation(ADC_11db);
  delay(100);
  float sa = 0, sb = 0; for (int i = 0; i < 256; i++) { sa += analogRead(PIN_SENSE_A); sb += analogRead(PIN_SENSE_B); }
  baseA = sa / 256; baseB = sb / 256;
  wake(); drive(false, 3); sleepDrv();
  Serial.println("Test actuator ready. Try: W (coil check), CAL, U, D, M (plot), ?");
}

void loop() {
  static char buf[32]; static uint8_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') { if (len) { buf[len] = 0; handleLine(buf); len = 0; } }
    else if (len < sizeof(buf) - 1) buf[len++] = c;
  }
  if (digitalRead(PIN_NFAULT) == LOW) { Serial.println("FAULT"); sleepDrv(); delay(200); }
  float a = analogRead(PIN_SENSE_A) - baseA, b = analogRead(PIN_SENSE_B) - baseB;
  if (stream) { Serial.printf("A:%.0f,B:%.0f\n", a, b); delay(2); }
  if ((int32_t)(millis() - blankUntil) < 0) return;
  float mag = sqrtf(a * a + b * b);
  if (mag < pressThreshold / 2) { baseA += 0.002f * a; baseB += 0.002f * b; return; }
  if (up && mag >= pressThreshold) {
    bool downward = (!downSign[0] && !downSign[1]) || (a * downSign[0] + b * downSign[1]) > 0;
    if (downward) { up = false; blankUntil = millis() + 100; Serial.println("PRESS"); }
  }
}
