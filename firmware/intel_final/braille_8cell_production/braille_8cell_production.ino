// ============================================================
//  BRAILLE DISPLAY — 8-CELL PRODUCTION CODE
//  ESP32  +  3 × PCA9685  +  48 × DRV8833 motor channels
//
//  PCA9685 address map:
//    0x40  →  global channels  0–15  (Left  board)
//    0x41  →  global channels 16–31  (Middle board)
//    0x42  →  global channels 32–47  (Right  board)
//
//  Cell / Dot → Global Channel lookup:
//    Each Braille cell uses 6 consecutive global channels.
//    Cell 0 → ch  0- 5   (Left PCA, pins  0-5)
//    Cell 1 → ch  6-11   (Left PCA, pins  6-11)
//    Cell 2 → ch 12-17   (Left PCA pins 12-15, Middle PCA pins 0-1)
//    Cell 3 → ch 18-23   (Middle PCA, pins  2-7)
//    Cell 4 → ch 24-29   (Middle PCA, pins  8-13)
//    Cell 5 → ch 30-35   (Middle PCA pins 14-15, Right PCA pins 0-3)
//    Cell 6 → ch 36-41   (Right PCA, pins  4-9)
//    Cell 7 → ch 42-47   (Right PCA, pins 10-15)
//
//  NOTE: After running the Mapping Tester and tracing your
//  physical wiring, update the cellDotToGlobalCh[][] table.
// ============================================================

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <FirebaseESP32.h>
#include <Adafruit_PWMServoDriver.h>

const uint32_t MOTOR_PULSE_MS = 4000; // motor uptime
bool motorsActive = false;

// --------------- DRV8833 Configuration ---------------
const int DIR_PIN = 26;

// ===================== Configuration ========================

#define NUM_CELLS         8
#define DOTS_PER_CELL     6

// Set to true  → manually press BUTTON_PIN to advance the window.
// Set to false → automatically advance every AUTO_ADVANCE_MS ms.
const bool     USE_BUTTON_PAGING = false;
const uint32_t AUTO_ADVANCE_MS   = 3000;

#define BUTTON_PIN 25

// ===================== Wi-Fi ================================

struct WiFiNetwork { const char* ssid; const char* password; };

WiFiNetwork networks[] = {
  {"YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD"}
};
const int networkCount = sizeof(networks) / sizeof(networks[0]);
WiFiMulti wifiMulti;

// ===================== Firebase =============================

#define FIREBASE_HOST "braille-display-b87be-default-rtdb.asia-southeast1.firebasedatabase.app"
#define FIREBASE_AUTH "YOUR_DATABASE_SECRET"

FirebaseData   fbdo;
FirebaseAuth   auth;
FirebaseConfig firebaseConfig;

// ===================== PCA9685 drivers ======================

Adafruit_PWMServoDriver pcaLeft   = Adafruit_PWMServoDriver(0x40);
Adafruit_PWMServoDriver pcaMiddle = Adafruit_PWMServoDriver(0x41);
Adafruit_PWMServoDriver pcaRight  = Adafruit_PWMServoDriver(0x42);

const uint16_t PWM_SPEED = 2000; // adjust for your motor speed

// ============================================================
//  CELL / DOT → GLOBAL CHANNEL LOOKUP TABLE
//
//  cellDotToGlobalCh[cell][dot] = global channel (0-47)
//
//  The table below assumes perfectly sequential wiring:
//    cell 0, dot 0 → ch 0
//    cell 0, dot 1 → ch 1  … etc.
//
//  If physical wiring is different, replace the numbers in the table.
// ============================================================

// clang-format off
const int cellDotToGlobalCh[NUM_CELLS][DOTS_PER_CELL] = {
  //  dot0  dot1  dot2  dot3  dot4  dot5
  {   1,    0,    3,    2,    5,    4  },  // Cell 0
  {   7,    6,    9,    8,   11,   10  },  // Cell 1
  {  13,   12,   14,   15,   17,   16  },  // Cell 2
  {  19,   18,   21,   20,   23,   22  },  // Cell 3
  {  25,   24,   27,   26,   29,   28  },  // Cell 4
  {  31,   30,   33,   32,   35,   34  },  // Cell 5 
  {  37,   36,   39,   38,   41,   40  },  // Cell 6
  {  43,   42,   45,   44,   47,   46  },  // Cell 7
};
// clang-format on

// ============================================================
//  Braille alphabet  (standard Grade-1, dots 1-6)
//  Index 0 = 'a', index 25 = 'z'
//  Dot order: { dot1, dot2, dot3, dot4, dot5, dot6 }
// ============================================================

struct BrailleChar { bool dots[DOTS_PER_CELL]; };

// clang-format off
const BrailleChar brailleAlphabet[26] = {
  {{1,0,0,0,0,0}}, // a
  {{1,0,1,0,0,0}}, // b
  {{1,1,0,0,0,0}}, // c
  {{1,1,0,1,0,0}}, // d
  {{1,0,0,1,0,0}}, // e
  {{1,1,1,0,0,0}}, // f
  {{1,1,1,1,0,0}}, // g
  {{1,0,1,1,0,0}}, // h
  {{0,1,1,0,0,0}}, // i
  {{0,1,1,1,0,0}}, // j
  {{1,0,0,0,1,0}}, // k
  {{1,0,1,0,1,0}}, // l
  {{1,1,0,0,1,0}}, // m
  {{1,1,0,1,1,0}}, // n
  {{1,0,0,1,1,0}}, // o
  {{1,1,1,0,1,0}}, // p
  {{1,1,1,1,1,0}}, // q
  {{1,0,1,1,1,0}}, // r
  {{0,1,1,0,1,0}}, // s
  {{0,1,1,1,1,0}}, // t
  {{1,0,0,0,1,1}}, // u
  {{1,0,1,0,1,1}}, // v
  {{0,1,1,1,0,1}}, // w
  {{1,1,0,0,1,1}}, // x
  {{1,1,0,1,1,1}}, // y
  {{1,0,0,1,1,1}}, // z
};
// clang-format on

// ===================== State ================================

String   fullText          = "";
int      currentPos        = 0;
bool     textFullyCompleted = false;
uint32_t lastWindowUpdateTime = 0;
int      lastButtonState   = LOW;

// ===================== Low-level driver helpers =============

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

void stopAllMotors() {
  for (int ch = 0; ch < 48; ch++) setGlobalChannel(ch, 0);
}

// ===================== Braille rendering ====================
void driveBrailleCell(int cellIndex, char c, uint16_t pwmValue) {
  if (c >= 'A' && c <= 'Z') c += 32; // normalise to lowercase

  BrailleChar b;
  if (c >= 'a' && c <= 'z') {
    b = brailleAlphabet[c - 'a'];
  } else {
    // Space or unsupported character → all dots down
    for (int i = 0; i < DOTS_PER_CELL; i++) b.dots[i] = false;
  }

  for (int dot = 0; dot < DOTS_PER_CELL; dot++) {
    int globalCh = cellDotToGlobalCh[cellIndex][dot];
    setGlobalChannel(globalCh, b.dots[dot] ? pwmValue : 0);
  }
}

// Display NUM_CELLS characters starting at currentPos.
void displayCurrentWindow() {
  Serial.printf("\n--- Window: chars %d to %d ---\n",
                currentPos, currentPos + NUM_CELLS - 1);

  stopAllMotors();
  delay(1000);

  for (int i = 0; i < NUM_CELLS; i++) {
    int   charIdx = currentPos + i;
    char  c       = (charIdx < (int)fullText.length()) ? fullText[charIdx] : ' ';
    driveBrailleCell(i, c, PWM_SPEED);
    Serial.print(c);
  }
  Serial.println();

  lastWindowUpdateTime = millis();
  motorsActive = true;
}

void advanceTextWindow() {
  if (fullText.length() == 0) return;

  bool atEnd = (currentPos + NUM_CELLS >= (int)fullText.length());

  if (atEnd) {
    if (USE_BUTTON_PAGING) {
      currentPos = 0;
      displayCurrentWindow();
    } else {
      textFullyCompleted = true;
      stopAllMotors();
      motorsActive = false;
      Serial.println("\n--- End of text ---");
    }
  } else {
    currentPos += NUM_CELLS;
    displayCurrentWindow();
  }
}

// ===================== Networking ===========================

bool checkRealInternet() {
  IPAddress result;
  return (WiFi.hostByName("www.google.com", result) == 1);
}

void handleReconnection() {
  Serial.println("Wi-Fi lost — reconnecting...");
  Firebase.reconnectWiFi(false);
  WiFi.disconnect();
  delay(500);

  bool verified = false;
  while (!verified) {
    if (wifiMulti.run() == WL_CONNECTED) {
      Serial.printf("Connected: %s (%d dBm)\n",
                    WiFi.SSID().c_str(), WiFi.RSSI());
      delay(1000);
      if (checkRealInternet()) {
        verified = true;
      } else {
        Serial.println("No internet on this network — trying next...");
        WiFi.disconnect();
        delay(5000);
      }
    } else {
      Serial.print(".");
      delay(2000);
    }
  }

  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
  Firebase.reconnectWiFi(true);
}

// ===================== Text filtering =======================

String filterText(const String& input) {
  String out = "";
  for (int i = 0; i < (int)input.length(); i++) {
    char c = input[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ' ') {
      out += c;
    }
  }
  return out;
}

// ===================== setup ================================

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLDOWN);
  pinMode(DIR_PIN, OUTPUT);
  digitalWrite(DIR_PIN, LOW);

  pcaLeft.begin();   pcaLeft.setPWMFreq(400);
  pcaMiddle.begin(); pcaMiddle.setPWMFreq(400);
  pcaRight.begin();  pcaRight.setPWMFreq(400);

  stopAllMotors();

  WiFi.mode(WIFI_STA);
  for (int i = 0; i < networkCount; i++) {
    wifiMulti.addAP(networks[i].ssid, networks[i].password);
    Serial.printf("Added AP: %s\n", networks[i].ssid);
  }
  handleReconnection();

  firebaseConfig.host                          = FIREBASE_HOST;
  firebaseConfig.signer.tokens.legacy_token    = FIREBASE_AUTH;
  Firebase.begin(&firebaseConfig, &auth);
  Firebase.reconnectWiFi(true);

  Serial.println("=== 8-Cell Braille Display Ready ===");
}

// ===================== loop =================================

void loop() {
  // ---- Firebase polling ----
  if (WiFi.status() == WL_CONNECTED && checkRealInternet()) {
    if (Firebase.getString(fbdo, "/brailleText")) {
      String cleaned = filterText(fbdo.stringData());
      if (cleaned != fullText) {
        fullText           = cleaned;
        currentPos         = 0;
        textFullyCompleted = false;
        Serial.printf("New text (%d chars): %s\n",
                      fullText.length(), fullText.c_str());
        displayCurrentWindow();
      }
    }
  } else {
    handleReconnection();
  }

  // ---- Advance logic ----
  if (USE_BUTTON_PAGING) {
    int btnState = digitalRead(BUTTON_PIN);
    if (btnState == HIGH && lastButtonState == LOW) {
      advanceTextWindow();
    }
    lastButtonState = btnState;
  } else {
    if (!textFullyCompleted && fullText.length() > 0) {
      if (millis() - lastWindowUpdateTime >= AUTO_ADVANCE_MS) {
        advanceTextWindow();
      }
    }
  }

  // ---- NEW: Automatic Motor Timeout Shutoff ----
  if (motorsActive && (millis() - lastWindowUpdateTime >= MOTOR_PULSE_MS)) {
    stopAllMotors();
    motorsActive = false;
    Serial.println("[Motors relaxed]");
  }

  delay(50);
}