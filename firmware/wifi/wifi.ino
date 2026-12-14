#include <WiFi.h>
#include <WebServer.h>

const char* ssid = "ESP32-Text-AP";
const char* password = "12345678";

WebServer server(80);

void handleRoot() {
  String html = "<html><body><form action=\"/send\" method=\"get\">"
                "Enter Text: <input name=\"message\" type=\"text\">"
                "<input type=\"submit\" value=\"Send\">"
                "</form></body></html>";
  server.send(200, "text/html", html);
}

void handleSend() {
  if (server.hasArg("message")) {
    String msg = server.arg("message");

    Serial.println("New message received (letter by letter):");
    for (int i = 0; i < msg.length(); i++) {
      Serial.println(msg[i]);
      delay(100); // Small delay for readability
    }

    // Keep the form available for more inputs
    String response = "<html><body style='font-size:75px;'>"
                  "<p>Message received: " + msg + "</p>"
                  "<form action=\"/send\" method=\"get\">"
                  "Enter Text: <input name=\"message\" type=\"text\" style='font-size:75px;'>"
                  "<input type=\"submit\" value=\"Send\" style='font-size:75px;'>"
                  "</form></body></html>";

    server.send(200, "text/html", response);
  } else {
    server.send(400, "text/plain", "No message received");
  }
}

void setup() {
  Serial.begin(115200);
  WiFi.softAP(ssid, password);
  IPAddress IP = WiFi.softAPIP();
  Serial.print("ESP32 AP IP address: ");
  Serial.println(IP);

  server.on("/", handleRoot);
  server.on("/send", handleSend);
  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  server.handleClient();
}
