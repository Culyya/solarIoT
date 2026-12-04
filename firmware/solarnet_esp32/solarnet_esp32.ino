/*
  SolarNet Access - ESP32 IoT Firmware (starter)
  Komponen sesuai BAB II/BAB III:
  - ESP32
  - 2x INA219 (alamat I2C harus berbeda)
  - 2x LDR + voltage divider
  - 2x limit switch
  - Relay 2-channel untuk motor DC gear JGY-370
  - Wi-Fi (router/hotspot; modem 4G menyediakan Wi-Fi)

  PENTING:
  1. Sesuaikan pin dan polaritas relay dengan modul serta wiring fisik.
  2. Pastikan motor tidak pernah ditenagai langsung dari GPIO ESP32.
  3. Uji tracker tanpa panel/beban mekanis terlebih dahulu.
  4. Dua relay harus dirangkai sebagai pembalik polaritas motor sesuai skema
     relay SPDT yang benar. Jangan menganggap semua modul relay punya logika sama.
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_INA219.h>
#include <ArduinoJson.h>

// ---------- KONFIGURASI PENGGUNA ----------
const char* WIFI_SSID = "NAMA_WIFI";
const char* WIFI_PASSWORD = "PASSWORD_WIFI";

// Ganti dengan IP komputer/server pada jaringan yang dapat dijangkau ESP32.
// Contoh: http://192.168.1.10:3000/api/telemetry
const char* API_URL = "http://192.168.1.10:3000/api/telemetry";

// ---------- PIN ESP32 (CONTOH AWAL, BOLEH DISESUAIKAN) ----------
constexpr int PIN_LDR_LEFT  = 34; // ADC1
constexpr int PIN_LDR_RIGHT = 35; // ADC1

constexpr int PIN_RELAY_A = 25;
constexpr int PIN_RELAY_B = 26;

constexpr int PIN_LIMIT_LEFT  = 32; // switch ke GND, INPUT_PULLUP
constexpr int PIN_LIMIT_RIGHT = 33; // switch ke GND, INPUT_PULLUP

constexpr int I2C_SDA = 21;
constexpr int I2C_SCL = 22;

// Banyak modul relay aktif LOW. Ubah jika modul Anda aktif HIGH.
constexpr int RELAY_ON  = LOW;
constexpr int RELAY_OFF = HIGH;

// ---------- PARAMETER TRACKER ----------
constexpr int LDR_DEADBAND = 180;          // kalibrasi dari hasil pengujian
constexpr unsigned long TRACK_INTERVAL_MS = 500;
constexpr unsigned long MOTOR_PULSE_MS = 250;
constexpr unsigned long MOTOR_COOLDOWN_MS = 1200;

// ---------- INTERVAL DATA ----------
constexpr unsigned long SENSOR_INTERVAL_MS = 1000;
constexpr unsigned long SEND_INTERVAL_MS = 3000;

// INA219. Atur alamat modul kedua melalui pin/jumper A0/A1 sesuai datasheet modul.
Adafruit_INA219 ina1(0x40);
Adafruit_INA219 ina2(0x41);
bool ina1Ready = false;
bool ina2Ready = false;

float energy1Wh = 0.0f;
float energy2Wh = 0.0f;
float v1 = 0, i1 = 0, p1 = 0;
float v2 = 0, i2 = 0, p2 = 0;

int ldrLeft = 0;
int ldrRight = 0;

bool limitLeftActive = false;
bool limitRightActive = false;
String trackerState = "STOP";
String lastSendState = "NOT_SENT";
unsigned long lastSensorMs = 0;
unsigned long lastSendMs = 0;
unsigned long lastTrackMs = 0;
unsigned long lastMotorMs = 0;
unsigned long motorStopAt = 0;
bool motorPulseRunning = false;

void stopMotor() {
  // Asumsi wiring silang SPDT:
  // A=OFF, B=ON menghubungkan kedua terminal motor ke potensial yang sama (STOP).
  // Verifikasi dengan multimeter dan rangkaian aktual sebelum memasang motor.
  digitalWrite(PIN_RELAY_A, RELAY_OFF);
  digitalWrite(PIN_RELAY_B, RELAY_ON);
  trackerState = "STOP";
  motorPulseRunning = false;
  motorStopAt = 0;
}

void driveLeft() {
  // POLA RELAY INI HARUS DIVERIFIKASI DENGAN WIRING SPDT ANDA.
  // Contoh asumsi: kedua relay aktif bersama membalik polaritas ke satu arah.
  digitalWrite(PIN_RELAY_A, RELAY_ON);
  digitalWrite(PIN_RELAY_B, RELAY_ON);
  trackerState = "LEFT";
}

void driveRight() {
  // Asumsi wiring silang SPDT: kedua relay OFF memberi polaritas arah kanan.
  // Jika modul/wiring Anda berbeda, ubah fungsi ini dan driveLeft().
  digitalWrite(PIN_RELAY_A, RELAY_OFF);
  digitalWrite(PIN_RELAY_B, RELAY_OFF);
  trackerState = "RIGHT";
}

void beginMotorPulse(const String& direction) {
  // Break-before-make: matikan relay sebelum mengganti arah.
  stopMotor();
  delay(80);

  if (direction == "LEFT") {
    if (limitLeftActive) return;
    driveLeft();
  } else if (direction == "RIGHT") {
    if (limitRightActive) return;
    driveRight();
  } else {
    return;
  }

  motorPulseRunning = true;
  motorStopAt = millis() + MOTOR_PULSE_MS;
  lastMotorMs = millis();
}

void updateLimitSwitches() {
  // INPUT_PULLUP: LOW berarti switch ditekan/aktif.
  limitLeftActive = (digitalRead(PIN_LIMIT_LEFT) == LOW);
  limitRightActive = (digitalRead(PIN_LIMIT_RIGHT) == LOW);

  // Hentikan motor bila batas yang sedang dituju aktif.
  if ((trackerState == "LEFT" && limitLeftActive) ||
      (trackerState == "RIGHT" && limitRightActive)) {
    stopMotor();
  }
}

void updateTracker() {
  if (millis() - lastTrackMs < TRACK_INTERVAL_MS) return;
  lastTrackMs = millis();

  updateLimitSwitches();

  if (motorPulseRunning && (long)(millis() - motorStopAt) >= 0) {
    stopMotor();
    return;
  }

  if (motorPulseRunning) return;
  if (millis() - lastMotorMs < MOTOR_COOLDOWN_MS) return;

  const int diff = ldrLeft - ldrRight;

  if (abs(diff) <= LDR_DEADBAND) {
    stopMotor();
    return;
  }

  // Arah ini bergantung pada orientasi LDR dan divider.
  // Lakukan uji cahaya kiri/kanan dan tukar LEFT/RIGHT jika gerak terbalik.
  if (diff > LDR_DEADBAND) {
    if (!limitLeftActive) beginMotorPulse("LEFT");
    else stopMotor();
  } else if (diff < -LDR_DEADBAND) {
    if (!limitRightActive) beginMotorPulse("RIGHT");
    else stopMotor();
  }
}

void readElectricalSensors(float dtSeconds) {
  if (ina1Ready) {
    v1 = ina1.getBusVoltage_V();
    i1 = ina1.getCurrent_mA() / 1000.0f;
    p1 = v1 * i1;
    if (p1 > 0) energy1Wh += p1 * (dtSeconds / 3600.0f);
  }

  if (ina2Ready) {
    v2 = ina2.getBusVoltage_V();
    i2 = ina2.getCurrent_mA() / 1000.0f;
    p2 = v2 * i2;
    if (p2 > 0) energy2Wh += p2 * (dtSeconds / 3600.0f);
  }
}

void readSensors() {
  const unsigned long now = millis();
  float dt = 1.0f;
  if (lastSensorMs > 0) dt = (now - lastSensorMs) / 1000.0f;
  lastSensorMs = now;

  ldrLeft = analogRead(PIN_LDR_LEFT);
  ldrRight = analogRead(PIN_LDR_RIGHT);

  readElectricalSensors(dt);
  updateLimitSwitches();
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 12000) {
    delay(250);
  }
}

void sendTelemetry() {
  if (WiFi.status() != WL_CONNECTED) {
    lastSendState = "OFFLINE";
    return;
  }

  StaticJsonDocument<768> doc;
  doc["device_id"] = "SOLARNET-ESP32-01";
  doc["uptime_ms"] = millis();

  JsonObject point1 = doc.createNestedObject("point1");
  point1["voltage_v"] = v1;
  point1["current_a"] = i1;
  point1["power_w"] = p1;
  point1["energy_wh"] = energy1Wh;
  point1["sensor_ok"] = ina1Ready;

  JsonObject point2 = doc.createNestedObject("point2");
  point2["voltage_v"] = v2;
  point2["current_a"] = i2;
  point2["power_w"] = p2;
  point2["energy_wh"] = energy2Wh;
  point2["sensor_ok"] = ina2Ready;

  JsonObject tracker = doc.createNestedObject("tracker");
  tracker["ldr_left"] = ldrLeft;
  tracker["ldr_right"] = ldrRight;
  tracker["ldr_difference"] = ldrLeft - ldrRight;
  tracker["direction"] = trackerState;
  tracker["limit_left"] = limitLeftActive;
  tracker["limit_right"] = limitRightActive;

  doc["wifi_rssi_dbm"] = WiFi.RSSI();

  String body;
  serializeJson(doc, body);

  HTTPClient http;
  http.setTimeout(2500);
  http.begin(API_URL);
  http.addHeader("Content-Type", "application/json");

  int status = http.POST(body);
  lastSendState = (status >= 200 && status < 300) ? "SENT" : "FAILED";
  http.end();

  Serial.printf("POST status=%d, state=%s\n", status, lastSendState.c_str());
}

void setup() {
  Serial.begin(115200);

  pinMode(PIN_RELAY_A, OUTPUT);
  pinMode(PIN_RELAY_B, OUTPUT);
  stopMotor();

  pinMode(PIN_LIMIT_LEFT, INPUT_PULLUP);
  pinMode(PIN_LIMIT_RIGHT, INPUT_PULLUP);

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_LDR_LEFT, ADC_11db);
  analogSetPinAttenuation(PIN_LDR_RIGHT, ADC_11db);

  Wire.begin(I2C_SDA, I2C_SCL);
  ina1Ready = ina1.begin();
  ina2Ready = ina2.begin();

  Serial.printf("INA219 #1 (0x40): %s\n", ina1Ready ? "OK" : "NOT FOUND");
  Serial.printf("INA219 #2 (0x41): %s\n", ina2Ready ? "OK" : "NOT FOUND");

  connectWiFi();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi connected. ESP32 IP: ");
    Serial.println(WiFi.localIP());
  }
}

void loop() {
  const unsigned long now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    static unsigned long lastReconnect = 0;
    if (now - lastReconnect > 10000) {
      lastReconnect = now;
      connectWiFi();
    }
  }

  if (now - lastSensorMs >= SENSOR_INTERVAL_MS) {
    readSensors();
  }

  updateTracker();

  if (now - lastSendMs >= SEND_INTERVAL_MS) {
    lastSendMs = now;
    sendTelemetry();
  }

  delay(5);
}
