#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiMulti.h> 
#include <FirebaseESP32.h>
#include <Adafruit_PWMServoDriver.h>

#define NUM_CELLS 4
const bool USE_BUTTON_PAGING = false;

struct WiFiNetwork {
  const char* ssid;
  const char* password;
};

WiFiNetwork networks[] = {
  {"YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD"}
};
const int networkCount = sizeof(networks) / sizeof(networks[0]);

WiFiMulti wifiMulti; 

#define FIREBASE_HOST "braille-display-b87be-default-rtdb.asia-southeast1.firebasedatabase.app"
#define FIREBASE_AUTH "YOUR_DATABASE_SECRET"

#define BUTTON_PIN 35

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

Adafruit_PWMServoDriver pca1 = Adafruit_PWMServoDriver(0x40);
Adafruit_PWMServoDriver pca2 = Adafruit_PWMServoDriver(0x41);

uint16_t pwmSpeed = 2000;
int currentPos = 0;          
int lastButtonState = LOW;   
String fullText = "";        

unsigned long lastWindowUpdateTime = 0; 
bool textFullyCompleted = false;

struct BrailleChar { bool dots[6]; };

BrailleChar brailleAlphabet[] = {
  {{1,0,0,0,0,0}}, {{1,0,1,0,0,0}}, {{1,1,0,0,0,0}}, {{1,1,0,1,0,0}}, 
  {{1,0,0,1,0,0}}, {{1,1,1,0,0,0}}, {{1,1,1,1,0,0}}, {{1,0,1,1,0,0}}, 
  {{0,1,1,0,0,0}}, {{0,1,1,1,0,0}}, {{1,0,0,0,1,0}}, {{1,0,1,0,1,0}}, 
  {{1,1,0,0,1,0}}, {{1,1,0,1,1,0}}, {{1,0,0,1,1,0}}, {{1,1,1,0,1,0}}, 
  {{1,1,1,1,1,0}}, {{1,0,1,1,1,0}}, {{0,1,1,0,1,0}}, {{0,1,1,1,1,0}}, 
  {{1,0,0,0,1,1}}, {{1,0,1,0,1,1}}, {{0,1,1,1,0,1}}, {{1,1,0,0,1,1}}, 
  {{1,1,0,1,1,1}}, {{1,0,0,1,1,1}}                                    
};

int getSwappedPin(int pin) {
  if (pin % 2 == 0) return pin + 1; 
  else return pin - 1;             
}

void stopAllMotors() {
  for (int i = 8; i < 16; i++) pca1.setPWM(i, 0, 0);
  for (int i = 0; i < 16; i++) pca2.setPWM(i, 0, 0);
}

void driveBrailleCell(int cellIndex, char c, uint16_t pwmValue) {
  if (c >= 'A' && c <= 'Z') c += 32; 

  BrailleChar b;
  if (c < 'a' || c > 'z') {
    for (int i = 0; i < 6; i++) b.dots[i] = 0;
  } else {
    b = brailleAlphabet[c - 'a'];
  }

  for (int dot = 0; dot < 6; dot++) {
    int virtualIndex = (cellIndex * 6) + dot; 
    
    if (virtualIndex < 8) {
      int physicalPin = getSwappedPin(virtualIndex + 8);
      pca1.setPWM(physicalPin, 0, b.dots[dot] ? pwmValue : 0);
    } 
    else {
      int physicalPin = getSwappedPin(virtualIndex - 8);
      pca2.setPWM(physicalPin, 0, b.dots[dot] ? pwmValue : 0);
    }
  }
}

String filterText(String input) {
  String filtered = "";
  for (int i = 0; i < input.length(); i++) {
    char c = input[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ' ') {
      filtered += c;
    }
  }
  return filtered;
}

void displayCurrentWindow() {
  Serial.printf("\n--- Cell number: %d to %d ---\n", currentPos, currentPos + (NUM_CELLS - 1));
  
  stopAllMotors();
  delay(100); 

  for (int i = 0; i < NUM_CELLS; i++) {
    int charIdx = currentPos + i;
    char c = (charIdx < fullText.length()) ? fullText[charIdx] : ' ';
    
    driveBrailleCell(i, c, pwmSpeed);
    Serial.print(c);
  }
  
  lastWindowUpdateTime = millis(); 
}

void advanceTextWindow() {
  if (fullText.length() > 0) {
    if (currentPos + NUM_CELLS >= fullText.length()) {
      if (!USE_BUTTON_PAGING) {
        textFullyCompleted = true; 
        stopAllMotors();
        Serial.println("\n----------------------------");
        Serial.println("       End of text");
      } else {
        currentPos = 0;
        displayCurrentWindow();
      }
    } else {
      if (!USE_BUTTON_PAGING) {
        stopAllMotors();
        delay(1500);
      }
      
      currentPos += NUM_CELLS;
      displayCurrentWindow();
    }
  }
}

bool checkRealInternet() {
  IPAddress result;
  int lookupResult = WiFi.hostByName("www.youtube.com", result);
  return (lookupResult == 1); 
}

void handleReconnection() {
  Serial.println("No wifi, reconnecting...");
  Firebase.reconnectWiFi(false); 
  WiFi.disconnect();             
  delay(500);

  bool connectedAndVerified = false;

  while (!connectedAndVerified) {
    if (wifiMulti.run() == WL_CONNECTED) {
      Serial.printf("Connected to wifi: %s (Signal: %d dBm)\n", WiFi.SSID().c_str(), WiFi.RSSI());
      delay(1000); 

      if (checkRealInternet()) {
        connectedAndVerified = true;
      } else {
        Serial.println("Disconnected");
        WiFi.disconnect(); 
        delay(5000); 
      }
    } else {
      Serial.print("...");
      delay(2000);
    }
  }

  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
  Firebase.reconnectWiFi(true); 
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLDOWN);

  pca1.begin();
  pca1.setPWMFreq(200);
  pca2.begin();
  pca2.setPWMFreq(200);

  stopAllMotors();
  
  WiFi.mode(WIFI_STA);

  for (int i = 0; i < networkCount; i++) {
    wifiMulti.addAP(networks[i].ssid, networks[i].password);
    Serial.printf("AP: %s\n", networks[i].ssid);
  }

  handleReconnection();

  config.host = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
}

void loop() {
  if (WiFi.status() == WL_CONNECTED && checkRealInternet()) {
    if (Firebase.getString(fbdo, "/brailleText")) {
      String cleaned = filterText(fbdo.stringData());
      if (cleaned != fullText) {
        fullText = cleaned;
        currentPos = 0; 
        textFullyCompleted = false;
        displayCurrentWindow();
      }
    }
  } else {
    handleReconnection();
  }

  if (USE_BUTTON_PAGING) {
    int currentButtonState = digitalRead(BUTTON_PIN);
    if (currentButtonState == HIGH && lastButtonState == LOW) {
      advanceTextWindow();
    }
    lastButtonState = currentButtonState;
  } else {
    if (!textFullyCompleted && fullText.length() > 0) {
      if (millis() - lastWindowUpdateTime >= 2000) {
        advanceTextWindow();
      }
    }
  }

  delay(50); 
}