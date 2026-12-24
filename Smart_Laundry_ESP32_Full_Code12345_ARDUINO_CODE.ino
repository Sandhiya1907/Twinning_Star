#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <ESP32Servo.h>
#include <time.h>

// ---------- Wi-Fi credentials ----------
const char* ssid = "Sandhiya";
const char* password = "dhiyaraj8501";

// ---------- Firebase Realtime Database ----------
const char* COMMAND_URL =
  "https://smart-laundry-f055d-default-rtdb.firebaseio.com/machineCommands/machine-01.json";
const char* STATUS_URL =
  "https://smart-laundry-f055d-default-rtdb.firebaseio.com/machineStatus/machine-01.json";

// ---------- ESP32 pins ----------
#define SDA_PIN 21
#define SCL_PIN 22
#define VIB_PIN 12
#define SERVO_PIN 13

// Adjust these angles for your physical latch.
const int SERVO_LOCK_ANGLE = 180;
const int SERVO_OPEN_ANGLE = 0;
const bool DEMO_RESERVATION_ACTIVE = false;

// ---------- Devices ----------
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
Servo lockServo;
WiFiClientSecure secureClient;

// ---------- State ----------
bool doorLocked = false;
bool machineRunning = false;
bool candidateRunning = false;
bool reservationActive = false;
bool remoteUnlockActive = false;
int sensorValue = 0;

unsigned long candidateSince = 0;
unsigned long lastStatusTime = 0;
unsigned long lastCommandTime = 0;
unsigned long lastDisplayTime = 0;
unsigned long lastSerialTime = 0;
unsigned long lastWiFiAttempt = 0;

const unsigned long SENSOR_DEBOUNCE_MS = 1200;
const unsigned long STATUS_INTERVAL = 5000;
const unsigned long COMMAND_INTERVAL = 2000;
const unsigned long DISPLAY_INTERVAL = 500;
const unsigned long SERIAL_INTERVAL = 2000;
const unsigned long WIFI_RETRY_MS = 10000;

String lastProcessedRequestId = "";
String lastProcessedCommandBody = "";

// ---------- Door control ----------
void setDoorLocked(bool lockIt) {
  if (doorLocked == lockIt) {
    return;
  }

  doorLocked = lockIt;
  lockServo.write(doorLocked ? SERVO_LOCK_ANGLE : SERVO_OPEN_ANGLE);

  Serial.print("Door changed to: ");
  Serial.println(doorLocked ? "LOCKED" : "OPEN");
}

// ---------- Wi-Fi ----------
void startWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(ssid, password);
  lastWiFiAttempt = millis();
  Serial.println("Connecting to Wi-Fi...");
}

void maintainWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  if (millis() - lastWiFiAttempt >= WIFI_RETRY_MS) {
    Serial.println("Retrying Wi-Fi...");
    WiFi.disconnect();
    WiFi.begin(ssid, password);
    lastWiFiAttempt = millis();
  }
}

// ---------- Firebase HTTP request ----------
bool firebaseRequest(const char* url, const char* method,
                     const String* payload, String* responseBody) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Firebase skipped: Wi-Fi disconnected");
    return false;
  }

  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(10000);
  http.setReuse(false);

  // Prototype only. For production, validate the TLS server certificate.
  secureClient.setInsecure();

  if (!http.begin(secureClient, url)) {
    Serial.println("HTTP begin failed");
    return false;
  }

  http.addHeader("Content-Type", "application/json");
  int code = -1;

  if (strcmp(method, "GET") == 0) {
    code = http.GET();
  } else if (strcmp(method, "PUT") == 0 && payload != nullptr) {
    code = http.PUT(*payload);
  } else if (strcmp(method, "PATCH") == 0 && payload != nullptr) {
    code = http.PATCH(*payload);
  }

  String body;
  if (code > 0) {
    body = http.getString();
    Serial.print("Firebase ");
    Serial.print(method);
    Serial.print(" HTTP: ");
    Serial.println(code);
  } else {
    Serial.print("Firebase request failed: ");
    Serial.println(http.errorToString(code));
  }

  http.end();
  if (responseBody != nullptr) {
    *responseBody = body;
  }

  return code >= 200 && code < 300;
}

// ---------- Publish machine status ----------
void publishMachineStatus() {
  StaticJsonDocument<256> doc;
  doc["running"] = machineRunning;
  doc["sensor"] = sensorValue;
  doc["doorLocked"] = doorLocked;
  doc["door"] = doorLocked ? "LOCKED" : "OPEN";
  doc["wifi"] = (WiFi.status() == WL_CONNECTED) ? "CONNECTED" : "OFFLINE";
  doc["reservationActive"] = reservationActive;
  // This is device uptime, not epoch time.
  doc["updatedAt"] = (unsigned long)millis();

  String payload;
  serializeJson(doc, payload);
  firebaseRequest(STATUS_URL, "PUT", &payload, nullptr);
}

// ---------- Process Firebase commands ----------
void pollCloudCommand() {
  String body;
  if (!firebaseRequest(COMMAND_URL, "GET", nullptr, &body)) {
    return;
  }

  body.trim();
  if (body.isEmpty() || body == "null") {
    return;
  }

  StaticJsonDocument<512> doc;
  DeserializationError err = deserializeJson(doc, body);

  if (err) {
    Serial.print("Command JSON parse failed: ");
    Serial.println(err.c_str());
    Serial.println(body);
    return;
  }

  String command = doc["command"] | "";
  String action = doc["action"] | "";
  String requestId = doc["requestId"] | "";

  command.toUpperCase();
  action.toLowerCase();

  // Website format: {"command":"UNLOCK", ...} / {"command":"LOCK", ...}
  // Also support older command formats.
  if (command != "LOCK" && command != "UNLOCK") {
    if (action == "unlock" ||
        (doc["unlock"].is<bool>() && doc["unlock"].as<bool>())) {
      command = "UNLOCK";
    } else if (
        action == "lock" || action == "reserve" ||
        (doc["doorLocked"].is<bool>() && doc["doorLocked"].as<bool>()) ||
        (doc["reserved"].is<bool>() && doc["reserved"].as<bool>()) ||
        (doc["reservationActive"].is<bool>() &&
         doc["reservationActive"].as<bool>())) {
      command = "LOCK";
    } else if (
        action == "cancel" ||
        (doc["doorLocked"].is<bool>() &&
         !doc["doorLocked"].as<bool>()) ||
        (doc["reserved"].is<bool>() &&
         !doc["reserved"].as<bool>()) ||
        (doc["reservationActive"].is<bool>() &&
         !doc["reservationActive"].as<bool>())) {
      command = "UNLOCK";
    }
  }

  if (command != "LOCK" && command != "UNLOCK") {
    Serial.println("No supported command found.");
    Serial.println(body);
    return;
  }

  // Prevent repeatedly executing the same request.
  if (requestId.length() > 0) {
    if (requestId == lastProcessedRequestId) {
      return;
    }
  } else if (body == lastProcessedCommandBody) {
    return;
  }

  // If expiry is provided, check it against synchronized epoch time.
  if (!doc["expiresAt"].isNull()) {
    unsigned long long expiresAt = doc["expiresAt"].as<unsigned long long>();

    if (expiresAt > 0) {
      time_t currentTime = time(nullptr);

      if (currentTime < 1700000000) {
        Serial.println("Clock not synchronized; cannot validate expiry.");
        return;
      }

      unsigned long long nowMs =
        (unsigned long long)currentTime * 1000ULL;

      if (nowMs >= expiresAt) {
        Serial.println("Command expired; ignored.");
        return;
      }
    }
  }

  if (command == "UNLOCK") {
    reservationActive = false;
    remoteUnlockActive = true;
    setDoorLocked(false);
    Serial.println("SERVO UNLOCK command processed.");
  } else {
    reservationActive = true;
    remoteUnlockActive = false;
    setDoorLocked(true);
    Serial.println("SERVO LOCK command processed.");
  }

  if (requestId.length() > 0) {
    lastProcessedRequestId = requestId;
  } else {
    lastProcessedCommandBody = body;
  }

  Serial.print("Processed command: ");
  Serial.println(command);
}

// ---------- OLED ----------
void updateOLED() {
  oled.clearBuffer();
  oled.setFont(u8g2_font_5x8_tf);
  oled.drawStr(0, 9, "SMART LAUNDRY");
  oled.drawStr(0, 21,
    (WiFi.status() == WL_CONNECTED) ? "WiFi: CONNECTED" : "WiFi: OFFLINE");

  char line[32];
  snprintf(line, sizeof(line), "Sensor: %d", sensorValue);
  oled.drawStr(0, 32, line);
  oled.drawStr(0, 43, machineRunning ? "Machine: RUNNING" : "Machine: STOPPED");
  oled.drawStr(0, 54, doorLocked ? "Door: LOCKED" : "Door: OPEN");
  oled.drawStr(0, 63, reservationActive ? "Reservation: ACTIVE" : "Reservation: NONE");
  oled.sendBuffer();
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(VIB_PIN, INPUT);
  Wire.begin(SDA_PIN, SCL_PIN);

  oled.begin();
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x12_tf);
  oled.drawStr(0, 20, "Smart Laundry");
  oled.drawStr(0, 40, "Starting...");
  oled.sendBuffer();

  lockServo.setPeriodHertz(50);
  lockServo.attach(SERVO_PIN, 500, 2400);
  doorLocked = false;
  lockServo.write(SERVO_OPEN_ANGLE);

  startWiFi();
  configTime(0, 0, "pool.ntp.org", "time.google.com");

  Serial.println("Smart Laundry starting...");
  Serial.println("Servo signal pin: GPIO 13");
}

// ---------- Main loop ----------
void loop() {
  maintainWiFi();

  sensorValue = digitalRead(VIB_PIN);
  bool newCandidate = (sensorValue == HIGH);
  unsigned long sensorNow = millis();

  if (newCandidate != candidateRunning) {
    candidateRunning = newCandidate;
    candidateSince = sensorNow;
  }

  if (candidateRunning != machineRunning &&
      sensorNow - candidateSince >= SENSOR_DEBOUNCE_MS) {
    machineRunning = candidateRunning;
  }

  unsigned long now = millis();

  if (now - lastCommandTime >= COMMAND_INTERVAL) {
    lastCommandTime = now;
    pollCloudCommand();
  }

  bool shouldLock =
    (DEMO_RESERVATION_ACTIVE || reservationActive) && !remoteUnlockActive;
  setDoorLocked(shouldLock);

  if (now - lastStatusTime >= STATUS_INTERVAL) {
    lastStatusTime = now;
    publishMachineStatus();
  }

  if (now - lastDisplayTime >= DISPLAY_INTERVAL) {
    lastDisplayTime = now;
    updateOLED();
  }

  if (now - lastSerialTime >= SERIAL_INTERVAL) {
    lastSerialTime = now;
    Serial.print("WiFi=");
    Serial.print(WiFi.status() == WL_CONNECTED ? "CONNECTED" : "OFFLINE");
    Serial.print(" | Sensor=");
    Serial.print(sensorValue);
    Serial.print(" | Machine=");
    Serial.print(machineRunning ? "RUNNING" : "STOPPED");
    Serial.print(" | Door=");
    Serial.println(doorLocked ? "LOCKED" : "OPEN");
  }
  

  delay(10);
}
