/*
 * ESP32 SoftAP robot side for the gesture-controlled system.
 * Receives F/B/L/R/S over TCP and drives L298N motors.
 * Pair with the TM4C123 + MPU-6050 controller firmware.
 */

#include <WiFi.h>

const int IN1 = 32;
const int IN2 = 33;
const int IN3 = 25;
const int IN4 = 26;

const char *AP_SSID = "ESP32-ROBOT";
const char *AP_PASS = "change_me_123";

WiFiServer server(23);
WiFiClient client;

void stopMotors() {
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);
}

void applyCommand(const String &cmd) {
  if (cmd == "F") {
    digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW);
    digitalWrite(IN3, HIGH); digitalWrite(IN4, LOW);
  } else if (cmd == "B") {
    digitalWrite(IN1, LOW);  digitalWrite(IN2, HIGH);
    digitalWrite(IN3, LOW);  digitalWrite(IN4, HIGH);
  } else if (cmd == "L") {
    digitalWrite(IN1, LOW);  digitalWrite(IN2, LOW);
    digitalWrite(IN3, HIGH); digitalWrite(IN4, LOW);
  } else if (cmd == "R") {
    digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW);
    digitalWrite(IN3, LOW);  digitalWrite(IN4, LOW);
  } else if (cmd == "S") {
    stopMotors();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  stopMotors();

  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.print("Robot SoftAP IP: ");
  Serial.println(WiFi.softAPIP());
  server.begin();
}

void loop() {
  client = server.available();
  if (!client) return;

  while (client.connected()) {
    if (client.available()) {
      String cmd = client.readStringUntil('\n');
      cmd.trim();
      applyCommand(cmd);
    }
  }
  client.stop();
  stopMotors();
}
