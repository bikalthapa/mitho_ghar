/*
  ESP32-S3 LINE FOLLOWER
  QTR-8RC + L298N + WiFi Access Point/Station + Permanent Flash Storage
  + Dead-End 360° Line Search + Marker-Count Table Delivery
  + Sensor-based U-turn (spins until the return line is found)

  ESP32 Arduino Core 3.x

  Dashboard: http://192.168.4.1
  WiFi: LineBot-Setup
  Password: 12345678

  Configure station Wi-Fi and the API endpoint from the dashboard.
  Set BOT_KEY below to the same value configured in config/database.php.
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <sys/time.h>
#include <time.h>

// =================================================
// 1. PIN CONFIGURATION
// =================================================

#define SENSOR_COUNT 8

const uint8_t sensorPins[SENSOR_COUNT] = {
  4, 5, 6, 7, 1, 2, 9, 10
};

#define LEDON 8

#define ENA 15
#define IN1 16
#define IN2 11

#define ENB 12
#define IN3 13
#define IN4 14

#define BUZZER 17
#define BUTTON 21

// =================================================
// 2. SETTINGS
// =================================================

#define WIFI_NAME "LineBot-Setup"
#define WIFI_PASS "12345678"

// Configure the station Wi-Fi and API URL from the dashboard's AP network panel.
String wifiSsid;
String wifiPassword;
String botApiUrl;
String botApiMode = "direct";
String botToken;
const char BOT_KEY[] = "a1b2c3d4e5f6g7h8"; // must match config/database.php
const char BOT_ROOT_CA[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIB3DCCAYOgAwIBAgINAgPlfvU/k/2lCSGypjAKBggqhkjOPQQDAjBQMSQwIgYD
VQQLExtHbG9iYWxTaWduIEVDQyBSb290IENBIC0gUjQxEzARBgNVBAoTCkdsb2Jh
bFNpZ24xEzARBgNVBAMTCkdsb2JhbFNpZ24wHhcNMTIxMTEzMDAwMDAwWhcNMzgw
MTE5MDMxNDA3WjBQMSQwIgYDVQQLExtHbG9iYWxTaWduIEVDQyBSb290IENBIC0g
UjQxEzARBgNVBAoTCkdsb2Jh
bFNpZ24xEzARBgNVBAMTCkdsb2JhbFNpZ24wWTAT
BgcqhkjOPQIBBggqhkjOPQMBBwNCAAS4xnnTj2wlDp8uORkcA6SumuU5BwkWymOx
uYb4ilfBV85C+nOh92VC/x7BALJucw7/xyHlGKSq2XE/qNS5zowdo0IwQDAOBgNV
HQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4EFgQUVLB7rUW44kB/
+wpu+74zyTyjhNUwCgYIKoZIzj0EAwIDRwAwRAIgIk90crlgr/HmnKAWBVBfw147
bmF0774BxL4YSFlhgjICICadVGNA3jdgUM/I2O2dgq43mLyjj0xMqTQrbO/7lZsm
-----END CERTIFICATE-----
)PEM";

#define SENSOR_TIMEOUT 2500
#define MIN_RANGE 100

#define PID_INTERVAL 10
#define CALIBRATION_SPEED 100
#define CALIBRATION_MOVE_TIMEOUT_MS 500

// Dead-end / line-lost 360° search settings
#define SEARCH_SPEED 95
#define SEARCH_TIMEOUT 2500

// U-turn at the destination marker
#define DEFAULT_TURN_SPEED 130   // adjustable from the dashboard
#define MIN_TURN_SPEED 60
#define MAX_TURN_SPEED 255
#define TURN_MAX_TIME 6000       // give up spinning after this many ms
#define TURN_MAX_BLACK_SENSORS 4 // more black sensors than this = wide marker, not a line
#define TURN_LINE_THRESHOLD 300  // calibrated value (0-1000) that counts as "on line"
#define TURN_LINE_CONFIRM_COUNT 5
#define TURN_MARKER_CLEAR_CONFIRM_COUNT 5
#define TURN_BRAKE_MS 80         // active brake time after a turn ends

// Arena: 5 full-width black markers. The FIRST one is the kitchen (robot starts on it),
// the other four are tables T01..T04, counted outward from the kitchen.
#define MAX_TABLES 4
// 1 = after reaching the kitchen marker, spin until the line is found (faces outward), then stop
// 0 = just stop on the kitchen marker
#define KITCHEN_UTURN 1

// Route marker and turnaround settings
#define FULL_BLACK_MIN_SENSORS SENSOR_COUNT
#define FULL_BLACK_CONFIRM_COUNT 5
#define MARKER_CLEAR_CONFIRM_COUNT 5
#define DEAD_END_CONFIRM_COUNT 5
#define DEFAULT_TURNAROUND_TIME 700   // kept for dashboard/flash compatibility (no longer used for the turn)
#define MIN_TURNAROUND_TIME 300
#define MAX_TURNAROUND_TIME 3000

// NVS keys and namespace must be <= 15 characters
#define NVS_NAMESPACE "linebot"
#define WIFI_RETRY_INTERVAL_MS 15000
#define WIFI_CONNECT_TIMEOUT_MS 20000

const char BOT_API_PATH[] = "/api/index.php";

#define FW_VERSION "arena-5-markers v17 (updated GPIO map)"

// Motor PWM frequency. 10 kHz gives the L298N better low-speed torque than 20 kHz.
// If the motors whine, raise the U-turn speed in the dashboard.
#define PWM_FREQ 10000

// =================================================
// 3. GLOBAL VARIABLES
// =================================================

WebServer server(80);
Preferences prefs;

uint16_t raw[SENSOR_COUNT];
uint16_t sensorMin[SENSOR_COUNT];
uint16_t sensorMax[SENSOR_COUNT];
uint16_t previousSensorMin[SENSOR_COUNT];
uint16_t previousSensorMax[SENSOR_COUNT];
bool previousCalibrationValid = false;
bool calibrationMoveActive = false;
uint32_t lastCalibrationMove = 0;

int sensorValue[SENSOR_COUNT];

int linePosition = 3500;
int activeSensors = 0;
int fullBlackSensors = 0;
int fullBlackStreak = 0;
float lastPidCorrection = 0;
int lastLeftMotorRequest = 0;
int lastRightMotorRequest = 0;
int lastMotorASpeed = 0;
int lastMotorBSpeed = 0;

float Kp = 0.06;
float Ki = 0.0;
float Kd = 0.001;

float baseSpeed = 110;
int turnSpeed = DEFAULT_TURN_SPEED;
float maxSpeed = 220;

float integral = 0;
float lastError = 0;

bool running = false;
bool calibrated = false;
bool calibrating = false;

enum MissionState {
  MISSION_IDLE,
  MISSION_OUTBOUND,
  MISSION_WAITING_RETURN,
  MISSION_TURNING,
  MISSION_RETURNING,
  MISSION_KITCHEN_TURNING   // U-turn at the kitchen dead end
};

MissionState missionState = MISSION_IDLE;
int targetMarkerCount = 1;
int markersPassed = 0;
int returnMarkersSeen = 0;
uint32_t turnaroundTime = DEFAULT_TURNAROUND_TIME;
bool markerArmed = true;
int markerClearStreak = 0;
bool returnLineSeen = false;
int returnDeadEndStreak = 0;
uint32_t turnaroundStart = 0;
bool turnLeftOldLine = false;
int turnLineStreak = 0;
bool turnMarkerCleared = false;
int turnMarkerClearStreak = 0;

// Line search state for dead ends
bool searching = false;
int searchDir = 1; // 1 = spin right, -1 = spin left
uint32_t searchStart = 0;

bool invertLeft = false;
bool invertRight = false;
bool swapMotors = false;

uint32_t lastPID = 0;

bool lastButton = HIGH;
uint32_t buttonTime = 0;

int activeOrderId = 0;
String activeWorkerTaskId;
bool orderServePending = false;
uint32_t lastOrderRetry = 0;
uint32_t lastWiFiRetry = 0;
uint32_t stationConnectStartedAt = 0;
bool stationReconnectRequested = false;
bool stationConnectPending = false;
String startError;
bool testMovementMode = false;

// Forward declarations for motor helpers used in calibration
void drive(int left, int right);
void stopMotors();
void stopBot();
bool startBot(bool testMode = false);
const char* missionName(MissionState m);

// =================================================
// 4. PERMANENT STORAGE (NVS / PREFERENCES)
// =================================================

void saveCalibrationToFlash() {
  prefs.begin(NVS_NAMESPACE, false);
  prefs.putBytes("sMin", sensorMin, sizeof(sensorMin));
  prefs.putBytes("sMax", sensorMax, sizeof(sensorMax));
  prefs.putBool("calOk", calibrated);
  prefs.end();
  Serial.println("Calibration saved to flash.");
}

void saveSettingsToFlash() {
  prefs.begin(NVS_NAMESPACE, false);
  prefs.putFloat("kp", Kp);
  prefs.putFloat("ki", Ki);
  prefs.putFloat("kd", Kd);
  prefs.putFloat("baseSpd", baseSpeed);
  prefs.putFloat("maxSpd", maxSpeed);
  prefs.putInt("turnSpd", turnSpeed);
  prefs.putBool("invLeft", invertLeft);
  prefs.putBool("invRight", invertRight);
  prefs.putBool("swapMot", swapMotors);
  prefs.putUInt("target", targetMarkerCount);
  prefs.putUInt("turnMs", turnaroundTime);
  prefs.end();
  Serial.println("Route, PID & motor settings saved to flash.");
}

bool saveNetworkSettingsToFlash() {
  if (!prefs.begin(NVS_NAMESPACE, false)) return false;
  bool saved = prefs.putString("wifiSsid", wifiSsid) > 0;
  bool passwordSaved = wifiPassword.length() > 0
    ? prefs.putString("wifiPass", wifiPassword) > 0
    : (prefs.remove("wifiPass") || !prefs.isKey("wifiPass"));
  saved = passwordSaved && saved;
  saved = (prefs.putString("apiUrl", botApiUrl) > 0) && saved;
  saved = (prefs.putString("apiMode", botApiMode) > 0) && saved;
  saved = (prefs.putString("botToken", botToken) > 0) && saved;
  prefs.remove("apiToken");
  prefs.remove("rootCa");
  prefs.end();
  if (saved) {
    Serial.println("Wi-Fi and API settings saved to flash.");
  }
  return saved;
}

void loadAllFromFlash() {
  prefs.begin(NVS_NAMESPACE, true);

  wifiSsid = prefs.getString("wifiSsid", "");
  wifiPassword = prefs.getString("wifiPass", "");
  botApiUrl = prefs.getString("apiUrl", "");
  botApiMode = prefs.getString("apiMode", "direct");
  if (botApiMode != "direct" && botApiMode != "bridge") {
    botApiMode = "direct";
  }
  botToken = prefs.getString("botToken", "");

  Kp = prefs.getFloat("kp", Kp);
  Ki = prefs.getFloat("ki", Ki);
  Kd = prefs.getFloat("kd", Kd);
  baseSpeed = prefs.getFloat("baseSpd", baseSpeed);
  maxSpeed = prefs.getFloat("maxSpd", maxSpeed);
  turnSpeed = constrain(prefs.getInt("turnSpd", turnSpeed), MIN_TURN_SPEED, MAX_TURN_SPEED);

  invertLeft = prefs.getBool("invLeft", invertLeft);
  invertRight = prefs.getBool("invRight", invertRight);
  swapMotors = prefs.getBool("swapMot", swapMotors);

  targetMarkerCount = constrain((int)prefs.getUInt("target", targetMarkerCount), 1, MAX_TABLES);
  turnaroundTime = constrain(
    prefs.getUInt("turnMs", turnaroundTime),
    (uint32_t)MIN_TURNAROUND_TIME,
    (uint32_t)MAX_TURNAROUND_TIME
  );

  bool savedCal = prefs.getBool("calOk", false);
  size_t minLen = prefs.getBytesLength("sMin");
  size_t maxLen = prefs.getBytesLength("sMax");

  if (savedCal && minLen == sizeof(sensorMin) && maxLen == sizeof(sensorMax)) {
    prefs.getBytes("sMin", sensorMin, sizeof(sensorMin));
    prefs.getBytes("sMax", sensorMax, sizeof(sensorMax));
    calibrated = true;
    Serial.println("Loaded saved calibration from flash.");
  } else {
    for (int i = 0; i < SENSOR_COUNT; i++) {
      sensorMin[i] = 65535;
      sensorMax[i] = 0;
    }
    calibrated = false;
    Serial.println("No valid saved calibration in flash.");
  }

  prefs.end();
  if (prefs.begin(NVS_NAMESPACE, false)) {
    prefs.remove("apiToken");
    prefs.remove("rootCa");
    prefs.end();
  }
  Serial.println("All stored parameters loaded.");
}

// =================================================
// 5. SENSOR READING
// =================================================

void readSensors() {
  for (int i = 0; i < SENSOR_COUNT; i++) {
    raw[i] = analogRead(sensorPins[i]);
  }
}

// =================================================
// 6. CALIBRATION
// =================================================

void startCalibration() {
  if (running || calibrating) return;

  running = false;
  missionState = MISSION_IDLE;
  searching = false;
  fullBlackStreak = 0;
  markerArmed = true;
  markerClearStreak = 0;
  returnLineSeen = false;
  returnDeadEndStreak = 0;
  turnLeftOldLine = false;
  returnMarkersSeen = 0;
  stopMotors();

  previousCalibrationValid = calibrated;
  for (int i = 0; i < SENSOR_COUNT; i++) {
    previousSensorMin[i] = sensorMin[i];
    previousSensorMax[i] = sensorMax[i];
  }

  calibrating = true;
  calibrated = false;
  calibrationMoveActive = false;
  lastCalibrationMove = millis();

  for (int i = 0; i < SENSOR_COUNT; i++) {
    sensorMin[i] = 65535;
    sensorMax[i] = 0;
  }

  Serial.println("Manual calibration started. Use dashboard direction controls.");
}

void sampleCalibrationSensors() {
  readSensors();

  for (int i = 0; i < SENSOR_COUNT; i++) {
    if (raw[i] < sensorMin[i]) sensorMin[i] = raw[i];
    if (raw[i] > sensorMax[i]) sensorMax[i] = raw[i];
  }
}

void restorePreviousCalibration() {
  for (int i = 0; i < SENSOR_COUNT; i++) {
    sensorMin[i] = previousSensorMin[i];
    sensorMax[i] = previousSensorMax[i];
  }
  calibrated = previousCalibrationValid;
}

bool finishCalibration() {
  calibrationMoveActive = false;
  stopMotors();
  sampleCalibrationSensors();
  calibrating = false;

  bool calibrationValid = true;
  Serial.println("\nCalibration Results:");

  for (int i = 0; i < SENSOR_COUNT; i++) {
    uint16_t range = sensorMax[i] - sensorMin[i];

    Serial.printf(
      "S%d MIN=%u MAX=%u RANGE=%u\n",
      i + 1,
      sensorMin[i],
      sensorMax[i],
      range
    );

    if (range < MIN_RANGE) {
      calibrationValid = false;
    }
  }

  if (calibrationValid) {
    calibrated = true;
    saveCalibrationToFlash();
  } else {
    restorePreviousCalibration();
  }

  Serial.println(
    calibrationValid ?
    "Calibration successful!" :
    "Calibration failed: each sensor must see both dark and light."
  );

  digitalWrite(BUZZER, HIGH);
  delay(100);
  digitalWrite(BUZZER, LOW);
  return calibrationValid;
}

void cancelCalibration() {
  if (!calibrating) return;

  calibrationMoveActive = false;
  calibrating = false;
  stopMotors();
  restorePreviousCalibration();
  Serial.println("Calibration cancelled; previous calibration restored.");
}

void calibrationTask() {
  sampleCalibrationSensors();

  if (calibrationMoveActive &&
      millis() - lastCalibrationMove >= CALIBRATION_MOVE_TIMEOUT_MS) {
    calibrationMoveActive = false;
    stopMotors();
    Serial.println("Calibration movement timed out; motors stopped.");
  }
}

// =================================================
// 7. LINE POSITION & FULL-BLACK DETECTION
// =================================================

int calculatePosition() {
  readSensors();

  long weighted = 0;
  long total = 0;

  activeSensors = 0;
  fullBlackSensors = 0;

  for (int i = 0; i < SENSOR_COUNT; i++) {
    sensorValue[i] = 0;

    int range = (int)sensorMax[i] - (int)sensorMin[i];

    if (range >= MIN_RANGE) {
      sensorValue[i] = constrain(
        ((long)raw[i] - (long)sensorMin[i]) * 1000 / range,
        0,
        1000);

      uint16_t blackThreshold = sensorMin[i] + range / 2;
      if (raw[i] >= blackThreshold) {
        fullBlackSensors++;
      }
    }

    if (sensorValue[i] > 250) {
      total += sensorValue[i];
      weighted += (long)sensorValue[i] * i * 1000;
      activeSensors++;
    }
  }

  if (total > 0) {
    linePosition = weighted / total;
  }

  return linePosition;
}

// =================================================
// 8. MOTOR CONTROL
// =================================================

void motorChannel(
  uint8_t pwm,
  uint8_t a,
  uint8_t b,
  int speed,
  bool invert) {

  if (invert) speed = -speed;

  speed = constrain(speed, -255, 255);

  digitalWrite(a, speed > 0);
  digitalWrite(b, speed < 0);

  ledcWrite(pwm, abs(speed));
}

void drive(int left, int right) {
  lastLeftMotorRequest = left;
  lastRightMotorRequest = right;

  if (swapMotors) {
    int temp = left;
    left = right;
    right = temp;
  }

  lastMotorASpeed = invertLeft ? -left : left;
  lastMotorBSpeed = invertRight ? -right : right;

  motorChannel(ENA, IN1, IN2, left, invertLeft);
  motorChannel(ENB, IN3, IN4, right, invertRight);
}

void stopMotors() {
  drive(0, 0);
}

// Actively brake (L298N: both inputs HIGH + full enable shorts the motor),
// so the robot does not coast past the line after the turn.
void brakeMotors() {
  digitalWrite(IN1, HIGH);
  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, HIGH);
  digitalWrite(IN4, HIGH);
  ledcWrite(ENA, 255);
  ledcWrite(ENB, 255);
  delay(TURN_BRAKE_MS);
  stopMotors();
}

// =================================================
// 9. START / STOP
// =================================================

String botApiBaseUrl(const String& configuredUrl) {
  String baseUrl = configuredUrl;
  while (baseUrl.endsWith("/")) {
    baseUrl.remove(baseUrl.length() - 1);
  }
  if (baseUrl.endsWith(BOT_API_PATH)) {
    baseUrl.remove(baseUrl.length() - strlen(BOT_API_PATH));
  }
  while (baseUrl.endsWith("/")) {
    baseUrl.remove(baseUrl.length() - 1);
  }
  return baseUrl;
}

String botApiEndpointUrl(const String& configuredUrl, const char* action) {
  String baseUrl = botApiBaseUrl(configuredUrl);
  if (baseUrl.length() == 0) return "";
  if (botApiMode == "bridge") {
    if (strcmp(action, "next_ready") == 0) {
      return baseUrl + "/v1/robot/tasks";
    }
    if (strcmp(action, "served") == 0) {
      return baseUrl + "/v1/robot/complete";
    }
    return "";
  }
  return baseUrl + BOT_API_PATH;
}

bool botApiRequest(const char* action, const char* method, const String& body,
                   String& responseBody, String& error) {
  if (!WiFi.isConnected()) {
    error = "Station Wi-Fi is not connected.";
    return false;
  }

  bool useBridge = botApiMode == "bridge";
  String endpointUrl = botApiEndpointUrl(botApiUrl, action);
  bool useHttps = endpointUrl.startsWith("https://");
  if ((!useHttps && !endpointUrl.startsWith("http://")) ||
      endpointUrl.length() > 255 ||
      botApiUrl.indexOf('?') >= 0) {
    error = "Configure a valid HTTP or HTTPS API base URL for the selected mode.";
    return false;
  }
  if (useBridge && botToken.length() == 0) {
    error = "Set the Cloudflare Worker bot token in the dashboard.";
    return false;
  }
  if (!useBridge && strlen(BOT_KEY) < 16) {
    error = "Set the same 16+ character BOT_KEY in the firmware and config/database.php.";
    return false;
  }

  static bool httpsClockSynchronized = false;
  if (useHttps && !httpsClockSynchronized) {
    // Discard a stale RTC value so SNTP runs even if it is newer than the old cutoff.
    struct timeval resetTime = {};
    if (settimeofday(&resetTime, nullptr) != 0) {
      error = "Could not reset the clock before HTTPS time synchronization.";
      return false;
    }
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    uint32_t syncStarted = millis();
    while (time(nullptr) < 1700000000 && millis() - syncStarted < 10000) {
      delay(100);
    }
    if (time(nullptr) < 1700000000) {
      error = "Could not synchronize the clock for HTTPS certificate validation.";
      return false;
    }
    httpsClockSynchronized = true;
  }

  WiFiClient client;
  WiFiClientSecure secureClient;
  if (useHttps) {
      secureClient.setInsecure();
  }
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  String url = useBridge
    ? endpointUrl
    : endpointUrl + "?resource=bot&action=" + action;
  bool initialized = useHttps
    ? http.begin(secureClient, url)
    : http.begin(client, url);
  if (!initialized) {
    error = "Could not initialize the API request.";
    return false;
  }

  http.addHeader("Accept", "application/json");
  if (useBridge) {
    http.addHeader("Authorization", "Bearer " + botToken);
  } else {
    http.addHeader("X-Bot-Key", BOT_KEY);
  }
  int statusCode;
  if (strcmp(method, "POST") == 0) {
    http.addHeader("Content-Type", "application/json");
    statusCode = http.POST(body);
  } else {
    statusCode = http.GET();
  }

  if (statusCode < 0) {
    error = "API transport failure: " + http.errorToString(statusCode);
    if (useHttps) {
      char tlsError[160] = {};
      int tlsErrorCode = secureClient.lastError(tlsError, sizeof(tlsError));
      tlsError[sizeof(tlsError) - 1] = '\0';
      if (tlsErrorCode != 0 || tlsError[0] != '\0') {
        error += " (TLS " + String(tlsErrorCode);
        if (tlsError[0] != '\0') {
          error += ": " + String(tlsError);
        }
        error += ")";
      }
    }
    error += " [Wi-Fi IP " + WiFi.localIP().toString() +
      ", RSSI " + String(WiFi.RSSI()) + " dBm, UTC epoch " +
      String((long)time(nullptr)) + "]";
    http.end();
    return false;
  }

  responseBody = http.getString();
  http.end();
  if (statusCode < 200 || statusCode >= 300) {
    error = "API HTTP " + String(statusCode) + ": " + responseBody;
    return false;
  }
  return true;
}

bool jsonFieldValueStart(const String& json, const char* key, int& valueStart) {
  String marker = "\"" + String(key) + "\"";
  int keyStart = json.indexOf(marker);
  if (keyStart < 0) return false;

  int colon = keyStart + marker.length();
  while (colon < (int)json.length() && isspace(json[colon])) colon++;
  if (colon >= (int)json.length() || json[colon] != ':') return false;
  valueStart = colon + 1;
  while (valueStart < (int)json.length() && isspace(json[valueStart])) valueStart++;
  return valueStart < (int)json.length();
}

bool jsonIntField(const String& json, const char* key, int& value) {
  int start = 0;
  if (!jsonFieldValueStart(json, key, start)) return false;

  int end = start;
  while (end < (int)json.length() && isDigit(json[end])) end++;
  if (end == start) return false;

  value = json.substring(start, end).toInt();
  return value > 0;
}

bool jsonNullField(const String& json, const char* key) {
  int start = 0;
  return jsonFieldValueStart(json, key, start) &&
         json.substring(start, start + 4) == "null";
}

bool jsonBoolField(const String& json, const char* key, bool& value) {
  int start = 0;
  if (!jsonFieldValueStart(json, key, start)) return false;
  if (json.substring(start, start + 4) == "true") {
    value = true;
    return true;
  }
  if (json.substring(start, start + 5) == "false") {
    value = false;
    return true;
  }
  return false;
}

bool jsonStringField(const String& json, const char* key, String& value) {
  int start = 0;
  if (!jsonFieldValueStart(json, key, start)) return false;
  if (start >= (int)json.length() || json[start] != '"') return false;

  int end = start + 1;
  while (end < (int)json.length()) {
    if (json[end] == '\\') {
      end += 2;
      continue;
    }
    if (json[end] == '"') break;
    end++;
  }
  if (end >= (int)json.length()) return false;
  value = json.substring(start + 1, end);
  return true;
}

bool validWorkerTaskId(const String& taskId) {
  if (taskId.length() == 0 || taskId.length() > 64) return false;
  for (size_t i = 0; i < taskId.length(); i++) {
    char c = taskId[i];
    if (!isDigit(c) && !(c >= 'a' && c <= 'f') &&
        !(c >= 'A' && c <= 'F') && c != '-') {
      return false;
    }
  }
  return true;
}

bool fetchNextReadyOrder(int& orderId, int& destination, String& error) {
  String responseBody;
  if (!botApiRequest("next_ready", "GET", "", responseBody, error)) {
    return false;
  }

  bool noMission = botApiMode == "bridge"
    ? jsonNullField(responseBody, "task")
    : jsonNullField(responseBody, "data") ||
      jsonNullField(responseBody, "mission");
  if (noMission) {
    error = "No ready orders for supported tables T01-T04.";
    return false;
  }

  if (botApiMode == "bridge") {
    String taskId;
    String orderIdText;
    if (!jsonStringField(responseBody, "id", taskId) ||
        !validWorkerTaskId(taskId) ||
        !jsonStringField(responseBody, "order_id", orderIdText) ||
        orderIdText.length() == 0 || orderIdText.length() > 10 ||
        !jsonIntField(responseBody, "table_number", destination) ||
        destination > MAX_TABLES) {
      error = "Worker response did not contain a valid task, order ID, and T01-T04 table.";
      return false;
    }
    for (size_t i = 0; i < orderIdText.length(); i++) {
      if (!isDigit(orderIdText[i])) {
        error = "Worker response contained an invalid order ID.";
        return false;
      }
    }
    if (orderIdText.toInt() < 1) {
      error = "Worker response contained an invalid order ID.";
      return false;
    }

    activeWorkerTaskId = taskId;
    orderId = orderIdText.toInt();
    return true;
  }

  String tableNumber;
  if (!jsonIntField(responseBody, "order_id", orderId) ||
      !jsonStringField(responseBody, "table_number", tableNumber) ||
      tableNumber.length() != 3 || tableNumber[0] != 'T') {
    String responsePreview = responseBody;
    if (responsePreview.length() > 256) responsePreview = responsePreview.substring(0, 256);
    Serial.println("Unexpected ready-order API response: " + responsePreview);
    error = "Expected order_id and table_number in the API response; see Serial Monitor for the response.";
    return false;
  }

  destination = tableNumber.substring(1).toInt();
  if (destination < 1 || destination > MAX_TABLES ||
      !isDigit(tableNumber[1]) || !isDigit(tableNumber[2])) {
    error = "The ready order table is outside the robot's T01-T04 route.";
    return false;
  }
  activeWorkerTaskId = "";
  return true;
}

bool markActiveOrderServed(String& error) {
  if (botApiMode == "bridge") {
    if (activeWorkerTaskId.length() == 0) {
      activeOrderId = 0;
      orderServePending = false;
      return true;
    }

    String responseBody;
    String body = "{\"task_id\":\"" + activeWorkerTaskId +
                  "\",\"result\":\"served\"}";
    if (!botApiRequest("served", "POST", body, responseBody, error)) {
      return false;
    }

    bool confirmed = false;
    if (!jsonBoolField(responseBody, "ok", confirmed) || !confirmed) {
      error = "The Worker did not confirm delivery completion.";
      return false;
    }

    Serial.printf("Worker task %s marked served.\n", activeWorkerTaskId.c_str());
    activeWorkerTaskId = "";
    activeOrderId = 0;
    orderServePending = false;
    return true;
  }

  if (activeOrderId < 1) {
    orderServePending = false;
    return true;
  }

  String responseBody;
  String body = "{\"order_id\":" + String(activeOrderId) + "}";
  if (!botApiRequest("served", "POST", body, responseBody, error)) {
    return false;
  }

  int servedOrderId = 0;
  if (!jsonIntField(responseBody, "order_id", servedOrderId) ||
      servedOrderId != activeOrderId) {
    error = "The API response did not confirm the served order.";
    return false;
  }

  const char* apiProtocol = botApiUrl.startsWith("https://") ? "HTTPS" : "HTTP";
  Serial.printf("Order %d marked served through %s API.\n", activeOrderId, apiProtocol);
  activeOrderId = 0;
  orderServePending = false;
  return true;
}

bool startBot(bool testMode) {
  if (running) return true;
  if (!calibrated || calibrating) {
    startError = "Calibrate the sensors before starting a delivery.";
    return false;
  }
  if (orderServePending) {
    startError = "The previous order still needs a served-status update.";
    return false;
  }
  if (testMode) {
    activeOrderId = 0;
    activeWorkerTaskId = "";
  } else {
    int selectedOrderId = 0;
    int selectedDestination = 0;
    if (!fetchNextReadyOrder(selectedOrderId, selectedDestination, startError)) {
      Serial.println("Robot start blocked: " + startError);
      return false;
    }
    activeOrderId = selectedOrderId;
    targetMarkerCount = selectedDestination;
  }
  testMovementMode = testMode;

  integral = 0;
  lastError = 0;
  searching = false;
  fullBlackStreak = 0;
  markerClearStreak = 0;
  markerArmed = false;
  returnLineSeen = false;
  returnDeadEndStreak = 0;
  turnLeftOldLine = false;
  turnLineStreak = 0;
  turnMarkerCleared = false;
  turnMarkerClearStreak = 0;
  markersPassed = 0;
  returnMarkersSeen = 0;
  missionState = MISSION_OUTBOUND;

  uint32_t now = millis();
  lastPID = now;

  running = true;

  if (testMode) {
    Serial.printf("Test movement started with configured destination T%02d (no order).\n",
                  targetMarkerCount);
  } else {
    Serial.printf("Robot started for order %d, destination T%02d.\n",
                  activeOrderId, targetMarkerCount);
  }
  return true;
}

void stopBot() {
  cancelCalibration();
  running = false;
  testMovementMode = false;
  missionState = MISSION_IDLE;
  searching = false;
  fullBlackStreak = 0;
  markerArmed = true;
  markerClearStreak = 0;
  returnLineSeen = false;
  returnDeadEndStreak = 0;
  turnLeftOldLine = false;
  turnLineStreak = 0;
  turnMarkerCleared = false;
  turnMarkerClearStreak = 0;
  returnMarkersSeen = 0;

  stopMotors();

  Serial.println("Robot stopped.");
}

// =================================================
// 10. PID LINE FOLLOWING + MARKER COUNTING + 360° SEARCH
// =================================================

void followLine() {
  uint32_t now = millis();

  // During U-turns, read sensors on every loop pass.
  bool turningNow =
      (missionState == MISSION_TURNING ||
       missionState == MISSION_KITCHEN_TURNING);

  if (!turningNow && now - lastPID < PID_INTERVAL) return;

  float dt = (now - lastPID) / 1000.0f;
  lastPID = now;

  int position = calculatePosition();

  // -------------------------------------------------
  // 1. WAITING AT DESTINATION
  // -------------------------------------------------

  if (missionState == MISSION_WAITING_RETURN) {
    stopMotors();
    return;
  }

  // -------------------------------------------------
  // 2. U-TURN: EQUAL PWM, OPPOSITE MOTOR DIRECTIONS
  // -------------------------------------------------

  if (turningNow) {
    bool kitchenTurn =
        (missionState == MISSION_KITCHEN_TURNING);

    uint32_t elapsed = now - turnaroundStart;

    // First require the robot to leave the wide black marker.
    // This prevents the marker itself from being mistaken for the line.
    if (!turnMarkerCleared) {
      if (fullBlackSensors <= TURN_MAX_BLACK_SENSORS) {
        if (turnMarkerClearStreak < TURN_MARKER_CLEAR_CONFIRM_COUNT) {
          turnMarkerClearStreak++;
        }

        if (turnMarkerClearStreak >= TURN_MARKER_CLEAR_CONFIRM_COUNT) {
          turnMarkerCleared = true;
          turnMarkerClearStreak = 0;
          Serial.println("U-turn: marker cleared; now searching for line.");
        }
      } else {
        turnMarkerClearStreak = 0;
      }
    }

    // Count calibrated sensors that currently see the black line.
    int lineSensors = 0;
    for (int i = 0; i < SENSOR_COUNT; i++) {
      if (sensorValue[i] > TURN_LINE_THRESHOLD) {
        lineSensors++;
      }
    }

    // Accept a narrow line only after the wide marker has been cleared.
    bool lineCandidate =
        turnMarkerCleared &&
        lineSensors > 0 &&
        fullBlackSensors <= TURN_MAX_BLACK_SENSORS;

    if (lineCandidate) {
      if (turnLineStreak < TURN_LINE_CONFIRM_COUNT) {
        turnLineStreak++;
      }
    } else {
      turnLineStreak = 0;
    }

    bool lineFound =
        turnLineStreak >= TURN_LINE_CONFIRM_COUNT;

    // Sensor diagnostics every 200 ms.
    static uint32_t lastTurnLog = 0;
    if (now - lastTurnLog >= 200) {
      lastTurnLog = now;

      Serial.printf(
        "TURN %s t=%lu clear=%s clearStreak=%d lineStreak=%d black=%d vals:",
        kitchenTurn ? "KITCHEN" : "TABLE",
        (unsigned long)elapsed,
        turnMarkerCleared ? "YES" : "NO",
        turnMarkerClearStreak,
        turnLineStreak,
        fullBlackSensors
      );

      for (int i = 0; i < SENSOR_COUNT; i++) {
        Serial.printf(" %d", sensorValue[i]);
      }
      Serial.println();
    }

    // Line found: brake immediately.
    if (lineFound) {
      brakeMotors();

      turnLineStreak = 0;
      turnMarkerClearStreak = 0;
      turnMarkerCleared = false;

      if (kitchenTurn) {
        Serial.println("Kitchen U-turn complete. Robot parked.");
        stopBot();

        digitalWrite(BUZZER, HIGH);
        delay(400);
        digitalWrite(BUZZER, LOW);
        return;
      }

      // Continue following the line back to the kitchen.
      missionState = MISSION_RETURNING;
      searching = false;
      returnLineSeen = true;
      returnDeadEndStreak = 0;
      integral = 0;
      lastError = 0;

      Serial.println("Return line found. Following it to the kitchen.");
      return;
    }

    // Safety timeout.
    if (elapsed >= TURN_MAX_TIME) {
      stopMotors();

      turnLineStreak = 0;
      turnMarkerClearStreak = 0;
      turnMarkerCleared = false;

      if (kitchenTurn) {
        Serial.println("Kitchen U-turn failed: no line found.");
        stopBot();
      } else {
        Serial.println("U-turn failed. Waiting for return command.");
        missionState = MISSION_WAITING_RETURN;
      }
      return;
    }

    // Spin in place: left motor forward, right motor backward.
    // Both motors receive exactly the same PWM magnitude.
    drive(turnSpeed, -turnSpeed);
    return;
  }

  // -------------------------------------------------
  // 3. FULL-WIDTH MARKER COUNTING
  // -------------------------------------------------

  if (fullBlackSensors >= FULL_BLACK_MIN_SENSORS) {
    fullBlackStreak++;
    markerClearStreak = 0;

    if ((missionState == MISSION_OUTBOUND ||
         missionState == MISSION_RETURNING) &&
        markerArmed &&
        fullBlackStreak >= FULL_BLACK_CONFIRM_COUNT) {

      markerArmed = false;

      if (missionState == MISSION_OUTBOUND) {
        markersPassed++;

        Serial.printf(
          "Table marker %d of %d.\n",
          markersPassed,
          targetMarkerCount
        );

        if (markersPassed >= targetMarkerCount) {
          missionState = MISSION_WAITING_RETURN;
          stopMotors();
          orderServePending = activeOrderId > 0;
          lastOrderRetry = now;

          Serial.println("Destination reached. Waiting for return command.");
          if (orderServePending) {
            String error;
            if (!markActiveOrderServed(error)) {
              Serial.println("Could not update order status: " + error);
            }
          }

          digitalWrite(BUZZER, HIGH);
          delay(120);
          digitalWrite(BUZZER, LOW);
          return;
        }

      } else {
        // On the return journey, count markers until the kitchen.
        returnMarkersSeen++;

        Serial.printf(
          "Return marker %d of %d.\n",
          returnMarkersSeen,
          targetMarkerCount
        );

        if (returnMarkersSeen >= targetMarkerCount) {
          Serial.println("Kitchen marker reached.");
          stopMotors();

#if KITCHEN_UTURN
          missionState = MISSION_KITCHEN_TURNING;
          turnaroundStart = millis();

          turnLineStreak = 0;
          turnMarkerClearStreak = 0;
          turnMarkerCleared = false;

          turnLeftOldLine = false;
          searching = false;
          integral = 0;
          lastError = 0;
#else
          stopBot();

          digitalWrite(BUZZER, HIGH);
          delay(400);
          digitalWrite(BUZZER, LOW);
#endif
          return;
        }
      }
    }

  } else {
    fullBlackStreak = 0;

    if (!markerArmed) {
      markerClearStreak++;

      if (markerClearStreak >= MARKER_CLEAR_CONFIRM_COUNT) {
        markerArmed = true;
        markerClearStreak = 0;
      }
    }
  }

  // -------------------------------------------------
  // 4. LINE LOST: DEAD-END / 360-DEGREE SEARCH
  // -------------------------------------------------

  if (activeSensors == 0) {
    integral = 0;

    if (!searching) {
      searching = true;
      searchStart = now;

      // Rotate toward the last known line side.
      searchDir = (lastError < 0) ? -1 : 1;

      Serial.println("Dead end / line lost: starting 360-degree search.");
    }

    if (now - searchStart >= SEARCH_TIMEOUT) {
      Serial.println("360-degree search complete: no line found. Stopping.");
      stopBot();
      return;
    }

    drive(
      searchDir * SEARCH_SPEED,
      -searchDir * SEARCH_SPEED
    );
    return;
  }

  // -------------------------------------------------
  // 5. LINE REACQUIRED
  // -------------------------------------------------

  if (searching) {
    searching = false;
    Serial.println("Line reacquired! Resuming PID.");
  }

  if (missionState == MISSION_RETURNING) {
    returnLineSeen = true;
    returnDeadEndStreak = 0;
  }

  // -------------------------------------------------
  // 6. PID LINE FOLLOWING
  // -------------------------------------------------

  float error = position - 3500.0f;

  integral = constrain(
    integral + error * dt,
    -20000.0f,
    20000.0f
  );

  float derivative = 0;
  if (dt > 0.0001f) {
    derivative = (error - lastError) / dt;
  }

  lastError = error;

  float correction =
      Kp * error +
      Ki * integral +
      Kd * derivative;
  lastPidCorrection = correction;

  int left = constrain(
    (int)(baseSpeed + correction),
    -(int)maxSpeed,
    (int)maxSpeed
  );

  int right = constrain(
    (int)(baseSpeed - correction),
    -(int)maxSpeed,
    (int)maxSpeed
  );

  drive(left, right);
}

// =================================================
// 11. PHYSICAL BUTTON
// =================================================

void buttonTask() {
  bool current = digitalRead(BUTTON);

  if (current != lastButton) {
    if (millis() - buttonTime > 40) {
      buttonTime = millis();
      lastButton = current;

      if (current == LOW) {
        if (calibrating) {
          cancelCalibration();
        } else if (running) {
          stopBot();
        } else {
          if (!startBot()) {
            Serial.println("Robot start blocked: " + startError);
          }
        }
      }
    }
  } else {
    if (millis() - buttonTime > 40) {
      buttonTime = millis();
    }
  }
}

// =================================================
// 12. WEB DASHBOARD
// =================================================

const char webpage[] PROGMEM = R"rawliteral(

    <!DOCTYPE html>
    <html>
    <head>
    <meta name="viewport" content="width=device-width,initial-scale=1">

    <title>LineBot Dashboard</title>

    <style>

    body {
      font-family: Arial;
      background: #111827;
      color: white;
      padding: 15px;
      max-width: 600px;
      margin: auto;
    }

    .card {
      background: #1f2937;
      padding: 15px;
      border-radius: 10px;
      margin-bottom: 12px;
    }

    button {
      padding: 11px 15px;
      border: 0;
      border-radius: 6px;
      color: white;
      background: #2563eb;
      margin: 3px;
      cursor: pointer;
    }

    .green { background: #16a34a; }
    .red { background: #dc2626; }
    .orange { background: #d97706; }

    input[type=number],
    input[type=text],
    input[type=password],
    input[type=url],
    select {
      width: 95px;
      padding: 7px;
      border-radius: 5px;
      border: 0;
    }

    input[type=text],
    input[type=password],
    input[type=url],
    select {
      width: 62%;
    }

    textarea {
      box-sizing: border-box;
      width: 100%;
      min-height: 150px;
      padding: 8px;
      border: 0;
      border-radius: 5px;
      font-family: monospace;
    }

    label {
      display: flex;
      justify-content: space-between;
      align-items: center;
      margin: 12px 0;
    }

    .sensors {
      display: grid;
      grid-template-columns: repeat(4,1fr);
      gap: 8px;
    }

    .sensor {
      background: #374151;
      padding: 10px 4px;
      border-radius: 7px;
      text-align: center;
    }

    .sensor.active {
      background: #15803d;
    }

    .calibration-moves {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 8px;
      max-width: 360px;
      margin: 12px auto;
    }

    .calibration-moves button {
      touch-action: none;
      user-select: none;
    }

    .value {
      font-size: 20px;
      font-weight: bold;
    }

    small {
      color: #9ca3af;
    }

    </style>
    </head>

    <body>

    <h2>🤖 LineBot</h2>

    <div class="card">

      <h3>Status: <span id="status">STOPPED</span></h3>

      <p>Calibration: <b id="cal">No</b></p>

      <p>Line Position: <b id="pos">3500</b></p>
      <p>Route: <b id="route">IDLE</b> (<span id="progress">0 / 1</span> markers)</p>

      <div class="sensors" id="sensors"></div>

      <br>

      <button class="green" onclick="startRobot()">
        START
      </button>

      <button class="red" onclick="stopRobot()">
        STOP
      </button>

      <button class="orange" id="returnBtn" onclick="returnToKitchen()" hidden>
        Return to Kitchen
      </button>

    </div>

    <div class="card">

      <h3>Wi-Fi & API Configuration</h3>

      <label>
        Wi-Fi SSID
        <input type="text" id="wifiSsid" maxlength="32" autocomplete="off">
      </label>

      <label>
        Wi-Fi password
        <input type="password" id="wifiPassword" maxlength="63" autocomplete="new-password">
      </label>
      <p><small>
      Leave the password blank to keep the saved password for the same SSID.
      Select open Wi-Fi to clear it or connect to a network without a password.
      </small></p>

      <label>
        <span>Use an open Wi-Fi network</span>
        <input type="checkbox" id="openNetwork">
      </label>

      <label>
        Bot connection mode
        <select id="apiMode" onchange="updateApiModeFields()">
          <option value="direct">Direct PHP API</option>
          <option value="bridge">Cloudflare Worker bridge</option>
        </select>
      </label>

      <label>
        API / Worker base URL
        <input type="url" id="apiUrl" placeholder="https://host">
      </label>

      <label id="botTokenLabel">
        Worker bot token
        <input type="password" id="botToken" autocomplete="new-password">
      </label>
      <p><small>Direct mode calls <code>/api/index.php</code> with the firmware BOT_KEY and requires PHP <code>BOT_MODE=direct</code>. Bridge mode calls the Worker's <code>/v1/robot/tasks</code> and <code>/v1/robot/complete</code> routes with its BOT_TOKEN; PHP must use <code>BOT_MODE=bridge</code> and have the Worker bridge settings configured. Leave the token blank to keep the saved token. HTTPS validates against the bundled ISRG Root X1 and GlobalSign ECC Root R4 certificates.</small></p>

      <p><small id="networkMessage"></small></p>

      <button class="green" onclick="saveNetworkConfiguration()">
        Save Network Settings
      </button>

    </div>

    <div class="card">

      <h3>Route Configuration</h3>

      <label>
        Destination table (T01-T04)
        <input type="number" id="target" min="1" max="4">
      </label>

      <label>
        Legacy turn-time setting (unused)
        <input type="number" id="turnMs" min="300" max="3000" step="50">
      </label>

      <p><small>
      The first black marker is the kitchen; tables T01-T04 are counted outward
      from it. At the selected table, use Return to Kitchen. The robot turns
      around, follows the line back and stops on the kitchen marker.
      Stop the robot before changing route settings.
      </small></p>

      <button class="green" onclick="apply()">
        Save Route Settings
      </button>

      <button class="orange" onclick="testRobotMovement()">
        Test Configured Route (No Order)
      </button>

    </div>

    <div class="card">

      <h3>Sensor Calibration</h3>

      <button class="orange" id="calibrateButton" onclick="calibrateRobot()">
        Start Manual Calibration
      </button>

      <p><small>
      Hold a direction button to move; release it to stop. Sensor readings and
      min/max values are collected until you finish. Move across the darkest
      and lightest surfaces under every sensor.
      </small></p>

      <div id="calibrationControls" hidden>
        <div class="calibration-moves">
          <span></span>
          <button type="button" onpointerdown="startCalibrationMove(event, 'forward')"
            onpointerup="stopCalibrationMove()" onpointerleave="stopCalibrationMove()"
            onpointercancel="stopCalibrationMove()">Forward</button>
          <span></span>
          <button type="button" onpointerdown="startCalibrationMove(event, 'left')"
            onpointerup="stopCalibrationMove()" onpointerleave="stopCalibrationMove()"
            onpointercancel="stopCalibrationMove()">Left</button>
          <button type="button" class="red" onclick="stopCalibrationMove()">Stop</button>
          <button type="button" onpointerdown="startCalibrationMove(event, 'right')"
            onpointerup="stopCalibrationMove()" onpointerleave="stopCalibrationMove()"
            onpointercancel="stopCalibrationMove()">Right</button>
          <span></span>
          <button type="button" onpointerdown="startCalibrationMove(event, 'backward')"
            onpointerup="stopCalibrationMove()" onpointerleave="stopCalibrationMove()"
            onpointercancel="stopCalibrationMove()">Backward</button>
          <span></span>
        </div>
        <button type="button" class="green" onclick="finishCalibration()">
          Finish & Save Calibration
        </button>
        <button type="button" class="red" onclick="cancelDashboardCalibration()">
          Cancel Calibration
        </button>
      </div>

      <p><small id="calibrationMessage"></small></p>

    </div>

    <div class="card">

      <h3>PID Tuning</h3>

      <label>
        Kp
        <input type="number" step="0.001" id="kp">
      </label>

      <label>
        Ki
        <input type="number" step="0.001" id="ki">
      </label>

      <label>
        Kd
        <input type="number" step="0.0001" id="kd">
      </label>

      <label>
        Base Speed
        <input type="number" id="base" min="0" max="255">
      </label>

      <label>
        Maximum Speed
        <input type="number" id="max" min="0" max="255">
      </label>

      <label>
        U-turn Speed (60-255)
        <input type="number" id="turnSpd" min="60" max="255">
      </label>

      <button class="green" onclick="apply()">
        Save & Apply Settings
      </button>

    </div>

    <div class="card">

      <h3>Motor Configuration</h3>

      <label>
        Invert Left Motor
        <input type="checkbox" id="left">
      </label>

      <label>
        Invert Right Motor
        <input type="checkbox" id="right">
      </label>

      <label>
        Swap Left / Right Motors
        <input type="checkbox" id="swap">
      </label>

      <button class="green" onclick="apply()">
        Save & Apply Motor Settings
      </button>

    </div>

    <div class="card">

      <h3>Diagnostic Log</h3>
      <p><small>
      Start capture before a test run, then copy the timestamped sensor, PID,
      route, and motor-output samples to share. Wi-Fi credentials are not included.
      The log keeps the newest 600 entries.
      </small></p>

      <button class="orange" id="diagnosticCaptureButton" onclick="toggleDiagnosticCapture()">
        Start Capture
      </button>
      <button class="green" onclick="copyDiagnosticLog()">
        Copy Log
      </button>
      <button class="red" onclick="clearDiagnosticLog()">
        Clear Log
      </button>

      <p><small id="diagnosticMessage"></small></p>
      <textarea id="diagnosticLog" rows="12" readonly spellcheck="false"
        placeholder="Start capture to collect dashboard diagnostics."></textarea>

    </div>

    <script>

      const $ = id => document.getElementById(id);

      let pollingTimer = null;
      let robotRunning = false;
      let calibrationActive = false;
      let calibrationMoveDirection = null;
      let calibrationMoveTimer = null;
      let calibrationCommandPending = false;
      let calibrationCommandQueue = Promise.resolve();
      const MAX_DIAGNOSTIC_ENTRIES = 600;
      let diagnosticCapture = false;
      let diagnosticEntries = [];
      let droppedDiagnosticEntries = 0;

      const appendDiagnosticEntry = (type, details) => {
        diagnosticEntries.push(
          `${new Date().toISOString()} ${type} ${JSON.stringify(details)}`
        );
        if (diagnosticEntries.length > MAX_DIAGNOSTIC_ENTRIES) {
          diagnosticEntries.shift();
          droppedDiagnosticEntries++;
        }

        const dropped = droppedDiagnosticEntries > 0
          ? `# Older entries omitted: ${droppedDiagnosticEntries}\n`
          : '';
        $('diagnosticLog').value = dropped + diagnosticEntries.join('\n');
        $('diagnosticLog').scrollTop = $('diagnosticLog').scrollHeight;
      };

      const toggleDiagnosticCapture = () => {
        diagnosticCapture = !diagnosticCapture;
        $('diagnosticCaptureButton').textContent =
          diagnosticCapture ? 'Stop Capture' : 'Start Capture';
        $('diagnosticMessage').textContent = diagnosticCapture
          ? 'Capturing dashboard samples.'
          : 'Capture stopped; current log is ready to copy.';

        appendDiagnosticEntry('event', {
          event: diagnosticCapture ? 'capture_started' : 'capture_stopped'
        });

        if (diagnosticCapture) startLiveUpdates();
      };

      const copyDiagnosticLog = async () => {
        const text = $('diagnosticLog').value;
        if (!text) {
          $('diagnosticMessage').textContent = 'There is no log to copy yet.';
          return;
        }

        try {
          if (navigator.clipboard && window.isSecureContext) {
            await navigator.clipboard.writeText(text);
            $('diagnosticMessage').textContent = 'Log copied to clipboard.';
            return;
          }
        } catch (e) {
          console.warn('Clipboard API unavailable; trying selection copy.', e);
        }

        const field = $('diagnosticLog');
        field.focus();
        field.select();
        let copied = false;
        try {
          copied = document.execCommand('copy');
        } catch (e) {
          console.warn('Clipboard copy was blocked.', e);
        }
        $('diagnosticMessage').textContent = copied
          ? 'Log copied to clipboard.'
          : 'Copy was blocked. The log is selected; copy it manually.';
      };

      const clearDiagnosticLog = () => {
        diagnosticEntries = [];
        droppedDiagnosticEntries = 0;
        $('diagnosticLog').value = '';
        $('diagnosticMessage').textContent = 'Log cleared.';
        if (diagnosticCapture) {
          appendDiagnosticEntry('event', { event: 'capture_continues' });
        }
      };

      const queueCalibrationCommand = (direction) => {
        calibrationCommandQueue = calibrationCommandQueue
          .catch(() => {})
          .then(async () => {
            const response = await fetch(
              '/calibration/move',
              {
                method: 'POST',
                headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
                body: new URLSearchParams({ direction }).toString()
              }
            );
            const message = await response.text();
            if (!response.ok) throw new Error(message);
          })
          .catch(e => {
            console.error(e);
            $('calibrationMessage').textContent =
              e.message || 'Calibration movement command failed.';
          });
        return calibrationCommandQueue;
      };

      const sendCalibrationMove = (direction) => {
        if (calibrationMoveDirection !== direction || calibrationCommandPending) return;
        calibrationCommandPending = true;
        queueCalibrationCommand(direction).finally(() => {
          calibrationCommandPending = false;
        });
      };

      const startCalibrationMove = (event, direction) => {
        event.preventDefault();
        if (!calibrationActive) return;

        if (calibrationMoveDirection !== direction) {
          stopCalibrationMove();
          calibrationMoveDirection = direction;
        }
        sendCalibrationMove(direction);
        if (calibrationMoveTimer === null) {
          calibrationMoveTimer = setInterval(
            () => sendCalibrationMove(direction),
            150
          );
        }
      };

      const stopCalibrationMove = async () => {
        if (calibrationMoveTimer !== null) {
          clearInterval(calibrationMoveTimer);
          calibrationMoveTimer = null;
        }
        if (calibrationMoveDirection !== null) {
          calibrationMoveDirection = null;
          queueCalibrationCommand('stop');
        }
        await calibrationCommandQueue;
      };

      window.addEventListener('pointerup', stopCalibrationMove);
      window.addEventListener('pointercancel', stopCalibrationMove);
      window.addEventListener('blur', stopCalibrationMove);
      document.addEventListener('visibilitychange', () => {
        if (document.hidden) stopCalibrationMove();
      });

      const updateApiModeFields = () => {
        $('botTokenLabel').hidden = $('apiMode').value !== 'bridge';
      };

      const request = async (url) => {
        try {
          const response = await fetch(url);
          return await response.text();
        } catch (e) {
          console.error(e);
        }
      };

      const calibrateRobot = async () => {
        try {
          const response = await fetch('/calibrate');
          const message = await response.text();
          if (!response.ok) throw new Error(message);
          calibrationActive = true;
          $('calibrationMessage').textContent = message;
          startLiveUpdates();
        } catch (e) {
          console.error(e);
          $('calibrationMessage').textContent =
            e.message || 'Could not start calibration.';
        }
      };

      const finishCalibration = async () => {
        await stopCalibrationMove();
        try {
          const response = await fetch('/calibration/finish', { method: 'POST' });
          const message = await response.text();
          $('calibrationMessage').textContent = message;
          await updateLiveData();
        } catch (e) {
          console.error(e);
          $('calibrationMessage').textContent =
            e.message || 'Could not finish calibration.';
        }
      };

      const cancelDashboardCalibration = async () => {
        await stopCalibrationMove();
        try {
          const response = await fetch('/calibration/cancel', { method: 'POST' });
          const message = await response.text();
          if (!response.ok) throw new Error(message);
          $('calibrationMessage').textContent = message;
          await updateLiveData();
        } catch (e) {
          console.error(e);
          $('calibrationMessage').textContent =
            e.message || 'Could not cancel calibration.';
        }
      };

      const updateRouteStatus = (s) => {
        $('route').textContent =
          s.waitingForReturn ? (s.testMode ? 'TEST AT TABLE - WAITING' : 'AT TABLE - WAITING') :
          s.returning ? (s.testMode ? 'TEST RETURNING TO KITCHEN' : 'RETURNING TO KITCHEN') :
          s.running ? (s.testMode ? 'TEST OUTBOUND' : 'OUTBOUND') : 'IDLE';
        $('progress').textContent = `${s.markers} / ${s.target}`;
        $('returnBtn').hidden = !s.waitingForReturn;
        $('target').disabled = s.running;
        $('turnMs').disabled = s.running;
      };

      const loadNetworkSettings = async () => {
        try {
          const response = await fetch('/network');
          if (!response.ok) throw new Error(await response.text());
          const settings = await response.json();
          $('wifiSsid').value = settings.ssid;
          $('apiUrl').value = settings.apiUrl;
          $('apiMode').value = settings.apiMode;
          $('botToken').value = '';
          $('botTokenLabel').hidden = settings.apiMode !== 'bridge';
          $('botToken').placeholder = settings.botTokenConfigured
            ? 'Saved; leave blank to keep current token'
            : 'Enter the Worker BOT_TOKEN';
          $('networkMessage').textContent = settings.wifiConnected
            ? 'Station Wi-Fi connected.'
            : 'Station Wi-Fi disconnected. The setup access point remains available.';
        } catch (e) {
          console.error(e);
          $('networkMessage').textContent = e.message || 'Could not load network settings.';
        }
      };

      const saveNetworkConfiguration = async () => {
        const params = new URLSearchParams({
          ssid: $('wifiSsid').value,
          password: $('wifiPassword').value,
          openNetwork: $('openNetwork').checked ? '1' : '0',
          apiUrl: $('apiUrl').value,
          apiMode: $('apiMode').value,
          botToken: $('botToken').value
        });

        try {
          const response = await fetch('/network', {
            method: 'POST',
            headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
            body: params.toString()
          });
          const message = await response.text();
          if (!response.ok) throw new Error(message);
          $('wifiPassword').value = '';
          $('botToken').value = '';
          $('openNetwork').checked = false;
          await loadNetworkSettings();
          $('networkMessage').textContent = message;
        } catch (e) {
          console.error(e);
          $('networkMessage').textContent = e.message || 'Could not save network settings.';
        }
      };

      const returnToKitchen = async () => {
        try {
          const response = await fetch('/return');
          if (!response.ok) {
            throw new Error(await response.text());
          }
        } catch (e) {
          console.error(e);
          alert(e.message || 'Could not start the return trip.');
        }
      };

      const loadInitialSettings = async () => {
        try {
          let s = await (await fetch('/status')).json();

          $('status').textContent =
            s.running ? (s.testMode ? 'RUNNING (TEST)' : 'RUNNING') : 'STOPPED';

          $('cal').textContent =
            s.calibrating ? 'IN PROGRESS' : s.calibrated ? 'YES' : 'NO';

          $('kp').value = s.kp;
          $('ki').value = s.ki;
          $('kd').value = s.kd;

          $('base').value = s.base;
          $('max').value = s.max;
          $('turnSpd').value = s.turnSpd;
          $('target').value = s.target;
          $('turnMs').value = s.turnMs;

          $('left').checked = s.left;
          $('right').checked = s.right;
          $('swap').checked = s.swap;

          updateRouteStatus(s);
          robotRunning = s.running;
          calibrationActive = s.calibrating;
          $('calibrationControls').hidden = !s.calibrating;
          $('calibrateButton').disabled = s.running || s.calibrating;

          if (robotRunning || calibrationActive) {
            startLiveUpdates();
          }

        } catch(e) {
          console.error(e);
        }
      };

      const apply = async () => {
        let params = new URLSearchParams({
          kp: $('kp').value,
          ki: $('ki').value,
          kd: $('kd').value,
          base: $('base').value,
          max: $('max').value,
          turnSpd: $('turnSpd').value,
          left: +$('left').checked,
          right: +$('right').checked,
          swap: +$('swap').checked
        });

        if (!robotRunning) {
          params.set('target', $('target').value);
          params.set('turnMs', $('turnMs').value);
        }

        try {
          const response = await fetch('/settings?' + params);
          const message = await response.text();
          if (!response.ok) {
            throw new Error(message);
          }
          console.log(message);
        } catch (e) {
          console.error(e);
          alert(e.message || 'Settings could not be saved.');
        }
      };

      const startRobot = async () => {
        try {
          const response = await fetch('/start');
          const message = await response.text();
          if (!response.ok) throw new Error(message);
          let s = await (await fetch('/status')).json();
          robotRunning = s.running;
          if (robotRunning) {
            startLiveUpdates();
          }
          updateRouteStatus(s);
          $('status').textContent =
            robotRunning ? 'RUNNING' : 'STOPPED';
        } catch (e) {
          alert(e.message || 'No ready order could be started.');
        }
      };

      const testRobotMovement = async () => {
        try {
          const routeParams = new URLSearchParams({
            target: $('target').value,
            turnMs: $('turnMs').value
          });
          const settingsResponse = await fetch('/settings?' + routeParams);
          const settingsMessage = await settingsResponse.text();
          if (!settingsResponse.ok) throw new Error(settingsMessage);

          const response = await fetch('/teststart');
          const message = await response.text();
          if (!response.ok) throw new Error(message);
          let s = await (await fetch('/status')).json();
          robotRunning = s.running;
          if (robotRunning) {
            startLiveUpdates();
          }
          updateRouteStatus(s);
          $('status').textContent =
            robotRunning ? 'RUNNING (TEST)' : 'STOPPED';
        } catch (e) {
          alert(e.message || 'Configured route test could not be started.');
        }
      };

      const stopRobot = async () => {
        await request('/stop');
        robotRunning = false;
        await updateLiveData();
      };

      const startLiveUpdates = () => {
        if (pollingTimer !== null) return;
        updateLiveData();
        pollingTimer = setInterval(updateLiveData, 200);
      };

      const stopLiveUpdates = () => {
        if (pollingTimer !== null) {
          clearInterval(pollingTimer);
          pollingTimer = null;
        }
      };

      const updateLiveData = async () => {
        try {
          let response = await fetch('/status');
          let s = await response.json();

          if (diagnosticCapture) {
            appendDiagnosticEntry('sample', {
              firmware: s.firmware,
              running: s.running,
              testMode: s.testMode,
              mission: s.mission,
              calibrating: s.calibrating,
              calibrated: s.calibrated,
              position: s.position,
              raw: s.raw,
              sensors: s.value,
              pid: { kp: s.kp, ki: s.ki, kd: s.kd },
              base: s.base,
              max: s.max,
              correction: s.pidCorrection,
              leftRequest: s.leftRequest,
              rightRequest: s.rightRequest,
              motorA: s.motorA,
              motorB: s.motorB,
              invertLeft: s.left,
              invertRight: s.right,
              swapMotors: s.swap,
              markers: s.markers,
              target: s.target,
              calibrationMin: s.calMin,
              calibrationMax: s.calMax,
              wifiConnected: s.wifiConnected
            });
          }

          robotRunning = s.running;
          let isCalibrating = s.calibrating;
          calibrationActive = isCalibrating;

          $('status').textContent =
            isCalibrating ? 'CALIBRATING' :
            s.running ? (s.testMode ? 'RUNNING (TEST)' : 'RUNNING') : 'STOPPED';

          $('cal').textContent =
            isCalibrating ? 'IN PROGRESS' :
            s.calibrated ? 'YES' : 'NO';

          $('pos').textContent = s.position;
          $('calibrationControls').hidden = !isCalibrating;
          $('calibrateButton').disabled = s.running || isCalibrating;
          updateRouteStatus(s);

          $('sensors').innerHTML = s.raw.map((v,i) => {
            const isActive = isCalibrating
              ? s.calMin[i] !== 65535 &&
                v >= (s.calMin[i] + s.calMax[i]) / 2
              : s.value[i] > 250;
            const calibrationRange = s.calMin[i] === 65535
              ? 'MIN -- / MAX --'
              : `MIN ${s.calMin[i]} / MAX ${s.calMax[i]}`;
            return `
              <div class="sensor ${isActive ? 'active' : ''}">
                <small>S${i+1}</small>
                <div class="value">${v}</div>
                <small>${isCalibrating ? calibrationRange : s.value[i]}</small>
              </div>
            `;
          }).join('');

          if (!s.running && !isCalibrating) {
            stopLiveUpdates();
          }

        } catch(e) {
          console.error(e);
          if (diagnosticCapture) {
            appendDiagnosticEntry('error', { message: e.message || String(e) });
          }
        }
      };

      loadInitialSettings();
      loadNetworkSettings();

    </script>

    </body>
    </html>

    )rawliteral";

String escapeJson(const String& value) {
  String escaped;
  for (size_t i = 0; i < value.length(); i++) {
    char c = value[i];
    switch (c) {
      case '"': escaped += "\\\""; break;
      case '\\': escaped += "\\\\"; break;
      case '\b': escaped += "\\b"; break;
      case '\f': escaped += "\\f"; break;
      case '\n': escaped += "\\n"; break;
      case '\r': escaped += "\\r"; break;
      case '\t': escaped += "\\t"; break;
      default:
        if ((uint8_t)c < 0x20) {
          char escapedControl[7];
          snprintf(escapedControl, sizeof(escapedControl), "\\u%04x", (uint8_t)c);
          escaped += escapedControl;
        } else {
          escaped += c;
        }
    }
  }
  return escaped;
}

bool hasControlCharacters(const String& value) {
  for (size_t i = 0; i < value.length(); i++) {
    uint8_t c = (uint8_t)value[i];
    if (c < 0x20 || c == 0x7f) return true;
  }
  return false;
}

void connectStationWifi() {
  stationReconnectRequested = true;
  lastWiFiRetry = millis();
  if (wifiSsid.length() == 0) {
    Serial.println("Station Wi-Fi is not configured; dashboard AP remains available.");
    return;
  }

  Serial.println("Station Wi-Fi reconnect queued; setup AP clients will not be interrupted.");
}

void maintainStationWifi(uint32_t now) {
  bool stationConnected = WiFi.isConnected();
  if (WiFi.softAPgetStationNum() > 0) {
    if (!stationConnected && stationConnectPending) {
      WiFi.disconnect(false, false);
      stationConnectPending = false;
      lastWiFiRetry = now;
      Serial.println("Paused station Wi-Fi attempt while a dashboard client is using the setup AP.");
    }
    return;
  }

  if (stationReconnectRequested) {
    WiFi.disconnect(false, false);
    stationReconnectRequested = false;
    stationConnectPending = false;
    lastWiFiRetry = now;
    if (wifiSsid.length() == 0) {
      Serial.println("Station Wi-Fi is not configured; dashboard AP remains available.");
      return;
    }

    WiFi.begin(wifiSsid.c_str(), wifiPassword.c_str());
    stationConnectStartedAt = now;
    stationConnectPending = true;
    Serial.print("Connecting to station Wi-Fi: ");
    Serial.println(wifiSsid);
    return;
  }

  if (stationConnected) {
    stationConnectPending = false;
    return;
  }

  if (stationConnectPending) {
    if (now - stationConnectStartedAt < WIFI_CONNECT_TIMEOUT_MS) return;

    WiFi.disconnect(false, false);
    stationConnectPending = false;
    lastWiFiRetry = now;
    Serial.println("Station Wi-Fi attempt timed out; setup AP remains available.");
    return;
  }

  if (wifiSsid.length() == 0 || now - lastWiFiRetry < WIFI_RETRY_INTERVAL_MS) return;

  WiFi.begin(wifiSsid.c_str(), wifiPassword.c_str());
  stationConnectStartedAt = now;
  lastWiFiRetry = now;
  stationConnectPending = true;
  Serial.print("Retrying station Wi-Fi: ");
  Serial.println(wifiSsid);
}

// =================================================
// 13. WEB SERVER HANDLERS
// =================================================

void setupWebServer() {

  server.on("/", []() {
    server.send_P(200, "text/html", webpage);
  });

  server.on("/network", HTTP_GET, []() {
    String apiBaseUrl = botApiBaseUrl(botApiUrl);
    String json = "{\"ssid\":\"" + escapeJson(wifiSsid) +
      "\",\"apiUrl\":\"" + escapeJson(apiBaseUrl) +
      "\",\"apiMode\":\"" + escapeJson(botApiMode) +
      "\",\"botTokenConfigured\":" + String(botToken.length() > 0 ? "true" : "false") +
      ",\"wifiConnected\":" + String(WiFi.isConnected() ? "true" : "false") + "}";
    server.send(200, "application/json", json);
  });

  server.on("/network", HTTP_POST, []() {
    if (running || calibrating) {
      server.send(409, "text/plain", "Stop the robot before changing network settings.");
      return;
    }
    if (!server.hasArg("ssid") || !server.hasArg("password") ||
        !server.hasArg("openNetwork") || !server.hasArg("apiUrl") ||
        !server.hasArg("apiMode") || !server.hasArg("botToken")) {
      server.send(400, "text/plain", "Wi-Fi and API fields are required.");
      return;
    }

    String requestedSsid = server.arg("ssid");
    String requestedPassword = server.arg("password");
    String requestedApiUrl = server.arg("apiUrl");
    String requestedApiMode = server.arg("apiMode");
    String requestedBotToken = server.arg("botToken");
    bool openNetwork = server.arg("openNetwork") == "1";

    if (requestedSsid.length() == 0 || requestedSsid.length() > 32 ||
        hasControlCharacters(requestedSsid)) {
      server.send(400, "text/plain", "Wi-Fi SSID must contain 1 to 32 printable bytes.");
      return;
    }
    if (requestedApiMode != "direct" && requestedApiMode != "bridge") {
      server.send(400, "text/plain", "Select direct PHP API or Cloudflare Worker bridge mode.");
      return;
    }

    if (requestedBotToken.length() == 0) {
      requestedBotToken = botToken;
    }
    if (requestedBotToken.length() > 256 || hasControlCharacters(requestedBotToken)) {
      server.send(400, "text/plain", "Worker bot token must be at most 256 printable characters.");
      return;
    }
    if (requestedApiMode == "bridge" && requestedBotToken.length() == 0) {
      server.send(400, "text/plain", "Enter the Worker BOT_TOKEN to use bridge mode.");
      return;
    }

    String requestedApiBaseUrl = botApiBaseUrl(requestedApiUrl);
    const char* apiPath = requestedApiMode == "bridge"
      ? "/v1/robot/complete"
      : BOT_API_PATH;
    if (requestedApiBaseUrl.length() + strlen(apiPath) > 255 ||
        (!requestedApiBaseUrl.startsWith("http://") &&
         !requestedApiBaseUrl.startsWith("https://")) ||
        requestedApiBaseUrl.endsWith(BOT_API_PATH) ||
        requestedApiBaseUrl.indexOf('?') >= 0 ||
        requestedApiBaseUrl.indexOf('#') >= 0 ||
        hasControlCharacters(requestedApiBaseUrl) ||
        requestedApiBaseUrl.indexOf(' ') >= 0) {
      server.send(400, "text/plain", "Enter a valid HTTP or HTTPS API base URL without a query or fragment.");
      return;
    }
    if (requestedApiMode == "bridge" &&
        !requestedApiBaseUrl.startsWith("https://")) {
      server.send(400, "text/plain", "Cloudflare Worker bridge mode requires HTTPS.");
      return;
    }
    requestedApiUrl = requestedApiBaseUrl;

    if (openNetwork) {
      requestedPassword = "";
    } else if (requestedPassword.length() == 0 && requestedSsid == wifiSsid) {
      requestedPassword = wifiPassword;
    } else if (requestedPassword.length() < 8 || requestedPassword.length() > 63) {
      server.send(400, "text/plain", "Enter a Wi-Fi password of 8 to 63 characters, or select open Wi-Fi.");
      return;
    }

    String oldSsid = wifiSsid;
    String oldPassword = wifiPassword;
    String oldApiUrl = botApiUrl;
    String oldApiMode = botApiMode;
    String oldBotToken = botToken;
    wifiSsid = requestedSsid;
    wifiPassword = requestedPassword;
    botApiUrl = requestedApiUrl;
    botApiMode = requestedApiMode;
    botToken = requestedBotToken;
    if (!saveNetworkSettingsToFlash()) {
      wifiSsid = oldSsid;
      wifiPassword = oldPassword;
      botApiUrl = oldApiUrl;
      botApiMode = oldApiMode;
      botToken = oldBotToken;
      server.send(500, "text/plain", "Could not save network settings to flash.");
      return;
    }

    connectStationWifi();
    server.send(200, "text/plain", "Settings saved. Station Wi-Fi will reconnect when the setup AP is idle.");
  });

  server.on("/start", []() {
    if (!startBot()) {
      server.send(503, "text/plain", startError);
      return;
    }
    server.send(200, "text/plain", "Delivery started.");
  });

  server.on("/teststart", []() {
    if (!startBot(true)) {
      server.send(503, "text/plain", startError);
      return;
    }
    server.send(200, "text/plain", "Configured route test started.");
  });

  server.on("/stop", []() {
    stopBot();
    server.send(200, "text/plain", "OK");
  });

  server.on("/return", []() {
    if (!running || missionState != MISSION_WAITING_RETURN) {
      server.send(409, "text/plain", "Robot is not waiting at the destination.");
      return;
    }

    missionState = MISSION_TURNING;
    turnaroundStart = millis();
    turnLineStreak = 0;
    turnMarkerCleared = false;
    turnMarkerClearStreak = 0;
    turnLeftOldLine = false;
    returnMarkersSeen = 0;
    markerArmed = false;        // we are standing on the table marker
    markerClearStreak = 0;
    searching = false;
    fullBlackStreak = 0;
    returnLineSeen = false;
    returnDeadEndStreak = 0;
    Serial.println("Return requested. Turning around.");
    server.send(200, "text/plain", "Return trip started.");
  });

  server.on("/calibrate", []() {
    if (running || calibrating) {
      server.send(409, "text/plain", "Stop the robot before starting calibration.");
      return;
    }

    startCalibration();
    server.send(200, "text/plain", "Manual calibration started. Use the direction buttons.");
  });

  server.on("/calibration/move", HTTP_POST, []() {
    if (!calibrating) {
      server.send(409, "text/plain", "Start calibration before moving.");
      return;
    }
    if (!server.hasArg("direction")) {
      server.send(400, "text/plain", "A calibration movement direction is required.");
      return;
    }

    String direction = server.arg("direction");
    int left = 0;
    int right = 0;
    if (direction == "forward") {
      left = CALIBRATION_SPEED;
      right = CALIBRATION_SPEED;
    } else if (direction == "backward") {
      left = -CALIBRATION_SPEED;
      right = -CALIBRATION_SPEED;
    } else if (direction == "left") {
      left = -CALIBRATION_SPEED;
      right = CALIBRATION_SPEED;
    } else if (direction == "right") {
      left = CALIBRATION_SPEED;
      right = -CALIBRATION_SPEED;
    } else if (direction != "stop") {
      server.send(400, "text/plain", "Use forward, backward, left, right, or stop.");
      return;
    }

    calibrationMoveActive = direction != "stop";
    lastCalibrationMove = millis();
    drive(left, right);
    server.send(200, "text/plain", "OK");
  });

  server.on("/calibration/finish", HTTP_POST, []() {
    if (!calibrating) {
      server.send(409, "text/plain", "There is no active calibration.");
      return;
    }
    if (!finishCalibration()) {
      server.send(422, "text/plain",
                  "Calibration range was too small for one or more sensors; previous calibration was restored.");
      return;
    }
    server.send(200, "text/plain", "Calibration saved successfully.");
  });

  server.on("/calibration/cancel", HTTP_POST, []() {
    if (!calibrating) {
      server.send(409, "text/plain", "There is no active calibration.");
      return;
    }
    cancelCalibration();
    server.send(200, "text/plain", "Calibration cancelled; previous calibration restored.");
  });

  server.on("/settings", []() {
    int requestedTarget = targetMarkerCount;
    uint32_t requestedTurnaroundTime = turnaroundTime;

    if (server.hasArg("target") || server.hasArg("turnMs")) {
      if (running) {
        server.send(409, "text/plain", "Stop the robot before changing route settings.");
        return;
      }

      if (server.hasArg("target")) {
        requestedTarget = server.arg("target").toInt();
        if (requestedTarget < 1 || requestedTarget > MAX_TABLES) {
          server.send(400, "text/plain", "Destination table must be between 1 and 4.");
          return;
        }
      }

      if (server.hasArg("turnMs")) {
        long requestedMs = server.arg("turnMs").toInt();
        if (requestedMs < MIN_TURNAROUND_TIME ||
            requestedMs > MAX_TURNAROUND_TIME) {
          server.send(400, "text/plain", "Turn time must be between 300 and 3000 ms.");
          return;
        }
        requestedTurnaroundTime = requestedMs;
      }
    }

    if (server.hasArg("kp"))
      Kp = constrain(server.arg("kp").toFloat(), 0, 2);

    if (server.hasArg("ki"))
      Ki = constrain(server.arg("ki").toFloat(), 0, 2);

    if (server.hasArg("kd"))
      Kd = constrain(server.arg("kd").toFloat(), 0, 1);

    if (server.hasArg("base"))
      baseSpeed = constrain(server.arg("base").toFloat(), 0, 255);

    if (server.hasArg("max"))
      maxSpeed = constrain(server.arg("max").toFloat(), 0, 255);

    if (server.hasArg("turnSpd"))
      turnSpeed = constrain(server.arg("turnSpd").toInt(), MIN_TURN_SPEED, MAX_TURN_SPEED);

    if (server.hasArg("left"))
      invertLeft = server.arg("left") == "1";

    if (server.hasArg("right"))
      invertRight = server.arg("right") == "1";

    if (server.hasArg("swap"))
      swapMotors = server.arg("swap") == "1";

    targetMarkerCount = requestedTarget;
    turnaroundTime = requestedTurnaroundTime;

    integral = 0;
    lastError = 0;

    saveSettingsToFlash();

    server.send(200, "text/plain", "Settings saved and applied");
  });

  server.on("/status", []() {
    String json = "{";

    json += "\"running\":" + String(running ? "true" : "false");
    json += ",\"testMode\":" + String(testMovementMode ? "true" : "false");
    json += ",\"calibrating\":" + String(calibrating ? "true" : "false");
    json += ",\"calibrated\":" + String(calibrated ? "true" : "false");
    json += ",\"orderId\":" + String(activeOrderId);
    json += ",\"orderUpdatePending\":" + String(orderServePending ? "true" : "false");
    json += ",\"wifiConnected\":" + String(WiFi.isConnected() ? "true" : "false");
    json += ",\"firmware\":\"" + String(FW_VERSION) + "\"";
    json += ",\"mission\":\"" + String(missionName(missionState)) + "\"";
    json += ",\"target\":" + String(targetMarkerCount);
    json += ",\"markers\":" + String(missionState == MISSION_RETURNING || missionState == MISSION_KITCHEN_TURNING ? returnMarkersSeen : markersPassed);
    json += ",\"turnMs\":" + String(turnaroundTime);
    json += ",\"waitingForReturn\":" +
      String(missionState == MISSION_WAITING_RETURN ? "true" : "false");
    json += ",\"returning\":" +
      String(missionState == MISSION_TURNING || missionState == MISSION_RETURNING ||
        missionState == MISSION_KITCHEN_TURNING ?
        "true" : "false");

    json += ",\"position\":" + String(linePosition);
    json += ",\"pidCorrection\":" + String(lastPidCorrection, 3);
    json += ",\"leftRequest\":" + String(lastLeftMotorRequest);
    json += ",\"rightRequest\":" + String(lastRightMotorRequest);
    json += ",\"motorA\":" + String(lastMotorASpeed);
    json += ",\"motorB\":" + String(lastMotorBSpeed);

    json += ",\"kp\":" + String(Kp, 4);
    json += ",\"ki\":" + String(Ki, 4);
    json += ",\"kd\":" + String(Kd, 4);

    json += ",\"base\":" + String(baseSpeed);
    json += ",\"max\":" + String(maxSpeed);
    json += ",\"turnSpd\":" + String(turnSpeed);

    json += ",\"left\":" + String(invertLeft ? "true" : "false");
    json += ",\"right\":" + String(invertRight ? "true" : "false");
    json += ",\"swap\":" + String(swapMotors ? "true" : "false");

    json += ",\"raw\":[";
    for (int i = 0; i < SENSOR_COUNT; i++) {
      json += String(raw[i]);
      if (i < SENSOR_COUNT - 1) json += ",";
    }

    json += "],\"value\":[";
    for (int i = 0; i < SENSOR_COUNT; i++) {
      json += String(sensorValue[i]);
      if (i < SENSOR_COUNT - 1) json += ",";
    }

    json += "],\"calMin\":[";
    for (int i = 0; i < SENSOR_COUNT; i++) {
      json += String(sensorMin[i]);
      if (i < SENSOR_COUNT - 1) json += ",";
    }

    json += "],\"calMax\":[";
    for (int i = 0; i < SENSOR_COUNT; i++) {
      json += String(sensorMax[i]);
      if (i < SENSOR_COUNT - 1) json += ",";
    }

    json += "]}";

    server.send(200, "application/json", json);
  });

  server.begin();
}

// =================================================
// 14. SETUP
// =================================================

void setup() {
  Serial.begin(115200);

  pinMode(LEDON, OUTPUT);
  digitalWrite(LEDON, HIGH);

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  ledcAttach(ENA, PWM_FREQ, 8);
  ledcAttach(ENB, PWM_FREQ, 8);

  pinMode(BUTTON, INPUT_PULLUP);

  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, LOW);

  stopMotors();

  loadAllFromFlash();

  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);
  WiFi.softAP(WIFI_NAME, WIFI_PASS, 1, 0, 4);
  lastWiFiRetry = millis();

  Serial.println();
  Serial.println("LineBot Started");
  Serial.print("Firmware: ");
  Serial.println(FW_VERSION);
  Serial.print("WiFi Name: ");
  Serial.println(WIFI_NAME);
  Serial.print("Dashboard: http://");
  Serial.println(WiFi.softAPIP());
  Serial.print("API endpoint: ");
  Serial.println(botApiUrl);

  setupWebServer();

  digitalWrite(BUZZER, HIGH);
  delay(100);
  digitalWrite(BUZZER, LOW);
}

// =================================================
// 15. MAIN LOOP
// =================================================

const char* missionName(MissionState m) {
  switch (m) {
    case MISSION_IDLE:            return "IDLE";
    case MISSION_OUTBOUND:        return "OUTBOUND";
    case MISSION_WAITING_RETURN:  return "WAITING_RETURN";
    case MISSION_TURNING:         return "TURNING (table)";
    case MISSION_RETURNING:       return "RETURNING";
    case MISSION_KITCHEN_TURNING: return "KITCHEN_TURNING";
  }
  return "?";
}

void loop() {
  // Log every mission state change so the Serial Monitor shows exactly what happened
  static MissionState loggedState = MISSION_IDLE;
  static bool loggedSearching = false;
  if (missionState != loggedState) {
    Serial.printf("STATE -> %s\n", missionName(missionState));
    loggedState = missionState;
  }
  if (searching != loggedSearching) {
    Serial.printf("SEARCH %s (state %s)\n",
                  searching ? "started" : "ended", missionName(missionState));
    loggedSearching = searching;
  }

  server.handleClient();

  uint32_t now = millis();
  maintainStationWifi(now);

  if (orderServePending &&
      (missionState == MISSION_WAITING_RETURN || !running) &&
      now - lastOrderRetry >= 15000) {
    lastOrderRetry = now;
    String error;
    if (!markActiveOrderServed(error)) {
      Serial.println("Retrying served-status update failed: " + error);
    }
  }

  buttonTask();

  if (calibrating) {
    calibrationTask();
  }

  if (running) {
    followLine();
  } else if (!calibrating) {
    // Safety net: whenever the robot is not running, keep the motors off
    static uint32_t lastOff = 0;
    if (millis() - lastOff >= 100) {
      lastOff = millis();
      stopMotors();
    }
  }
}