// BrailleVerse 2x4 cell controller
// Board: Raspberry Pi Pico (RP2040), Arduino IDE with the "Raspberry Pi Pico/RP2040" core (earlephilhower).
//
// Drives 8 bistable latching actuators through 4x DRV8833 dual H-bridges and listens to the
// coils for the voltage a moving magnet core induces (Faraday). That voltage is used for:
//   1. confirming that a commanded dot actually moved ("kick and listen"), and
//   2. detecting a finger pressing a raised dot down hard enough to break the latch (input).
//
// Serial commands (115200 baud, newline terminated):
//   U n        raise dot n (1..8)
//   D n        lower dot n
//   S bbbbbbbb set all dots, '1' = up, left char = dot 1   e.g. S 10110000
//   ?          print state, learned polarity, live sense levels
//   K us       set kick length in microseconds (default 1000)
//   P ms       set full fallback pulse length in milliseconds (default 3)
//   H counts   set press-detect threshold in ADC counts (default 120)
//   R          re-raise dots automatically after a press: toggle (default off)
// Events printed:
//   MOVED n UP|DOWN [verified|UNVERIFIED]
//   PRESS n            (a raised dot was pushed down by a finger; the dot is now down)
//   FAULT              (DRV8833 nFAULT asserted: over-current or over-temperature)

#include <Arduino.h>

const uint8_t NDOTS = 8;
// Coil k is driven by IN1 = GP(2k), IN2 = GP(2k+1). Dot n uses coil n-1.
const uint8_t PIN_IN1[NDOTS] = {0, 2, 4, 6, 8, 10, 12, 14};
const uint8_t PIN_IN2[NDOTS] = {1, 3, 5, 7, 9, 11, 13, 15};
const uint8_t PIN_MUX_S0 = 16, PIN_MUX_S1 = 17, PIN_MUX_S2 = 18;
const uint8_t PIN_NSLEEP = 20;   // to SLP/nSLEEP of all DRV8833 boards
const uint8_t PIN_NFAULT = 21;   // wired-OR nFAULT of all boards (open drain)
const uint8_t PIN_SENSE  = 26;   // ADC0, output of the gain-21 amplifier

// Tunables (change from serial too)
uint32_t kickUs = 1000;          // short drive to launch the core, then listen
uint32_t fullPulseMs = 3;        // fallback full-strength pulse if the kick is not confirmed
int pressThreshold = 120;        // ADC counts above/below baseline (~5.6 mV coil EMF at gain 21)
int moveThreshold = 120;
bool autoReraise = false;

const uint32_t LISTEN_US = 6000; // how long to listen after a kick
const uint32_t BLANK_MS = 15;    // ignore all sense channels this long after any drive

bool dotUp[NDOTS];
int8_t upSign[NDOTS];            // learned sign of the EMF when a core moves toward UP (0 = unknown)
float baseline[NDOTS];
uint32_t blankUntil = 0;

void setMux(uint8_t ch) {
  digitalWrite(PIN_MUX_S0, ch & 1);
  digitalWrite(PIN_MUX_S1, (ch >> 1) & 1);
  digitalWrite(PIN_MUX_S2, (ch >> 2) & 1);
  delayMicroseconds(15);         // mux + amp settle
}

int readSense(uint8_t ch) { setMux(ch); return analogRead(PIN_SENSE); }

void coast(uint8_t k) { digitalWrite(PIN_IN1[k], LOW); digitalWrite(PIN_IN2[k], LOW); }

void driveCoil(uint8_t k, bool up) {
  // IN1=1, IN2=0 is defined as UP. If a dot moves the wrong way, swap that coil's two wires.
  digitalWrite(PIN_IN1[k], up ? HIGH : LOW);
  digitalWrite(PIN_IN2[k], up ? LOW : HIGH);
}

// Listen to coil k for a motion pulse; returns signed peak deviation from baseline (ADC counts).
int listen(uint8_t k, uint32_t us) {
  setMux(k);
  int peak = 0;
  uint32_t t0 = micros();
  while (micros() - t0 < us) {
    int d = analogRead(PIN_SENSE) - (int)baseline[k];
    if (abs(d) > abs(peak)) peak = d;
  }
  return peak;
}

void moveDot(uint8_t k, bool up) {
  if (dotUp[k] == up) return;
  digitalWrite(PIN_NSLEEP, HIGH);
  delayMicroseconds(50);                  // DRV8833 wake-up time
  // 1) kick: break the latch and launch the core
  driveCoil(k, up);
  delayMicroseconds(kickUs);
  coast(k);                               // outputs Hi-Z: the coil can now be heard
  // 2) listen for the core arriving (the destination latch pulls it home)
  int peak = listen(k, LISTEN_US);
  bool seen = abs(peak) >= moveThreshold;
  bool verified = false;
  if (seen) {
    int8_t s = (peak > 0) ? 1 : -1;
    if (upSign[k] == 0) upSign[k] = up ? s : -s;          // learn polarity on first move
    verified = (up ? s : -s) == upSign[k];
  }
  // 3) if not confirmed, give a full-strength pulse so the dot ends up in the right place anyway
  if (!verified) {
    driveCoil(k, up);
    delay(fullPulseMs);
    coast(k);
  }
  dotUp[k] = up;
  blankUntil = millis() + BLANK_MS;
  Serial.printf("MOVED %u %s %s\n", k + 1, up ? "UP" : "DOWN", verified ? "verified" : "UNVERIFIED");
}

void setPattern(const char *bits) {
  for (uint8_t k = 0; k < NDOTS && bits[k]; k++) {
    if (bits[k] == '1' || bits[k] == '0') moveDot(k, bits[k] == '1');
    delay(2);                             // one coil at a time keeps supply current at ~1 A
  }
}

void scanForPresses() {
  if ((int32_t)(millis() - blankUntil) < 0) return;
  for (uint8_t k = 0; k < NDOTS; k++) {
    int v = readSense(k);
    float d = v - baseline[k];
    if (fabs(d) < pressThreshold / 2) baseline[k] += 0.01f * d;   // slow drift tracking
    if (!dotUp[k] || fabs(d) < pressThreshold) continue;
    int8_t s = d > 0 ? 1 : -1;
    // A press moves the core toward DOWN, so its sign is the opposite of upSign.
    if (upSign[k] == 0 || s == -upSign[k]) {
      dotUp[k] = false;
      blankUntil = millis() + BLANK_MS;
      Serial.printf("PRESS %u\n", k + 1);
      if (autoReraise) { delay(150); moveDot(k, true); }
    }
  }
}

void printStatus() {
  Serial.print("state ");
  for (uint8_t k = 0; k < NDOTS; k++) Serial.print(dotUp[k] ? '1' : '0');
  Serial.printf("  kick=%luus pulse=%lums thr=%d reraise=%d\n", kickUs, fullPulseMs, pressThreshold, autoReraise);
  for (uint8_t k = 0; k < NDOTS; k++)
    Serial.printf("dot %u: upSign=%d baseline=%.0f now=%d\n", k + 1, upSign[k], baseline[k], readSense(k));
}

void handleLine(char *line) {
  char c = toupper(line[0]);
  int n = atoi(line + 1);
  switch (c) {
    case 'U': if (n >= 1 && n <= 8) moveDot(n - 1, true); break;
    case 'D': if (n >= 1 && n <= 8) moveDot(n - 1, false); break;
    case 'S': { char *p = line + 1; while (*p == ' ') p++; setPattern(p); } break;
    case 'K': if (n > 0) kickUs = n; break;
    case 'P': if (n > 0) fullPulseMs = n; break;
    case 'H': if (n > 0) pressThreshold = moveThreshold = n; break;
    case 'R': autoReraise = !autoReraise; break;
    case '?': printStatus(); break;
  }
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  for (uint8_t k = 0; k < NDOTS; k++) {
    pinMode(PIN_IN1[k], OUTPUT); pinMode(PIN_IN2[k], OUTPUT); coast(k);
    upSign[k] = 0;
  }
  pinMode(PIN_MUX_S0, OUTPUT); pinMode(PIN_MUX_S1, OUTPUT); pinMode(PIN_MUX_S2, OUTPUT);
  pinMode(PIN_NSLEEP, OUTPUT); digitalWrite(PIN_NSLEEP, HIGH);   // awake, outputs coast (Hi-Z)
  pinMode(PIN_NFAULT, INPUT_PULLUP);
  delay(10);
  for (uint8_t k = 0; k < NDOTS; k++) {          // measure each channel's resting level
    long sum = 0; for (int i = 0; i < 64; i++) sum += readSense(k);
    baseline[k] = sum / 64.0f;
  }
  // Put every dot in a known (down) state: full pulse, no verification needed.
  for (uint8_t k = 0; k < NDOTS; k++) { driveCoil(k, false); delay(fullPulseMs); coast(k); dotUp[k] = false; delay(2); }
  blankUntil = millis() + BLANK_MS;
  Serial.println("BrailleVerse cell ready. Commands: U n, D n, S bbbbbbbb, ?, K us, P ms, H counts, R");
}

void loop() {
  static char buf[32]; static uint8_t len = 0;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') { if (len) { buf[len] = 0; handleLine(buf); len = 0; } }
    else if (len < sizeof(buf) - 1) buf[len++] = ch;
  }
  if (digitalRead(PIN_NFAULT) == LOW) { Serial.println("FAULT"); delay(100); }
  scanForPresses();
}
