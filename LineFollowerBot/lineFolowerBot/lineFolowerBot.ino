/*
  ESP32-S3 LINE FOLLOWER
  QTR-8RC + L298N + WiFi Access Point + Permanent Flash Storage
  + Dead-End 360° Line Search + Marker-Count Table Delivery
  + Sensor-based U-turn (spins until the return line is found)

  ESP32 Arduino Core 3.x

  Dashboard: http://192.168.4.1
  WiFi: LineBot-Setup
  Password: 12345678
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>

// =================================================
// 1. PIN CONFIGURATION
// =================================================

#define SENSOR_COUNT 8

const uint8_t sensorPins[SENSOR_COUNT] = {
  4, 5, 6, 7, 15, 16, 17, 18
};

#define LEDON 8

#define ENA 9
#define IN1 10
#define IN2 11

#define ENB 12
#define IN3 13
#define IN4 14

#define BUZZER 1
#define BUTTON 21

// =================================================
// 2. SETTINGS
// =================================================

#define WIFI_NAME "LineBot-Setup"
#define WIFI_PASS "12345678"

#define SENSOR_TIMEOUT 2500
#define MIN_RANGE 100

#define PID_INTERVAL 10
#define CALIBRATION_SPEED 100
#define CALIBRATION_ROTATION_TIME 3000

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

#define FW_VERSION "arena-5-markers v9 (equal-speed U-turn + marker-clear detection)"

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

int sensorValue[SENSOR_COUNT];

int linePosition = 3500;
int activeSensors = 0;
int fullBlackSensors = 0;
int fullBlackStreak = 0;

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
uint32_t calibrationStart = 0;

bool lastButton = HIGH;
uint32_t buttonTime = 0;

// Forward declarations for motor helpers used in calibration
void drive(int left, int right);
void stopMotors();
void stopBot();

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

void loadAllFromFlash() {
  prefs.begin(NVS_NAMESPACE, true);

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

  calibrating = true;
  calibrated = false;

  calibrationStart = millis();

  for (int i = 0; i < SENSOR_COUNT; i++) {
    sensorMin[i] = 65535;
    sensorMax[i] = 0;
  }

  Serial.println("Automatic calibration started.");
  Serial.println("Robot rotating 360 degrees...");

  drive(-CALIBRATION_SPEED, CALIBRATION_SPEED);
}

void calibrationTask() {
  readSensors();

  for (int i = 0; i < SENSOR_COUNT; i++) {
    if (raw[i] < sensorMin[i]) sensorMin[i] = raw[i];
    if (raw[i] > sensorMax[i]) sensorMax[i] = raw[i];
  }

  if (millis() - calibrationStart >= CALIBRATION_ROTATION_TIME) {
    stopMotors();

    calibrating = false;
    calibrated = true;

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
        calibrated = false;
      }
    }

    Serial.println(
      calibrated ?
      "Calibration successful!" :
      "Calibration failed! Check sensors."
    );

    if (calibrated) {
      saveCalibrationToFlash();
    }

    digitalWrite(BUZZER, HIGH);
    delay(100);
    digitalWrite(BUZZER, LOW);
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
  if (swapMotors) {
    int temp = left;
    left = right;
    right = temp;
  }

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

void startBot() {
  if (!calibrated || calibrating || running) return;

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

  Serial.println("Robot started.");
}

void stopBot() {
  running = false;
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

          Serial.println("Destination reached. Waiting for return command.");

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
        if (running) {
          stopBot();
        } else {
          startBot();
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

    input[type=number] {
      width: 95px;
      padding: 7px;
      border-radius: 5px;
      border: 0;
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

    </div>

    <div class="card">

      <h3>Sensor Calibration</h3>

      <button class="orange" onclick="calibrateRobot()">
        Calibrate (Automatic 360°)
      </button>

      <p><small>
      Place the robot on a surface containing both black and white areas.
      The robot will automatically rotate while collecting sensor readings.
      Keep sufficient space around the robot.
      </small></p>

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

    <script>

      const $ = id => document.getElementById(id);

      let pollingTimer = null;
      let robotRunning = false;

      async function request(url) {
        try {
          const response = await fetch(url);
          return await response.text();
        } catch (e) {
          console.error(e);
        }
      }

      async function calibrateRobot() {
        await request('/calibrate');
        robotRunning = false;
        startLiveUpdates();
      }

      function updateRouteStatus(s) {
        $('route').textContent =
          s.waitingForReturn ? 'AT TABLE - WAITING' :
          s.returning ? 'RETURNING TO KITCHEN' :
          s.running ? 'OUTBOUND' : 'IDLE';
        $('progress').textContent = `${s.markers} / ${s.target}`;
        $('returnBtn').hidden = !s.waitingForReturn;
        $('target').disabled = s.running;
        $('turnMs').disabled = s.running;
      }

      async function returnToKitchen() {
        try {
          const response = await fetch('/return');
          if (!response.ok) {
            throw new Error(await response.text());
          }
        } catch (e) {
          console.error(e);
          alert(e.message || 'Could not start the return trip.');
        }
      }

      async function loadInitialSettings() {
        try {
          let s = await (await fetch('/status')).json();

          $('status').textContent =
            s.running ? 'RUNNING' : 'STOPPED';

          $('cal').textContent =
            s.calibrated ? 'YES' : 'NO';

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

          if (robotRunning) {
            startLiveUpdates();
          }

        } catch(e) {
          console.error(e);
        }
      }

      async function apply() {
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
      }

      async function startRobot() {
        await request('/start');
        let s = await (await fetch('/status')).json();
        robotRunning = s.running;
        if (robotRunning) {
          startLiveUpdates();
        }
        updateRouteStatus(s);
        $('status').textContent =
          robotRunning ? 'RUNNING' : 'STOPPED';
      }

      async function stopRobot() {
        await request('/stop');
        robotRunning = false;
        stopLiveUpdates();
        $('status').textContent = 'STOPPED';
        $('route').textContent = 'IDLE';
        $('returnBtn').hidden = true;
      }

      function startLiveUpdates() {
        if (pollingTimer !== null) return;
        updateLiveData();
        pollingTimer = setInterval(updateLiveData, 200);
      }

      function stopLiveUpdates() {
        if (pollingTimer !== null) {
          clearInterval(pollingTimer);
          pollingTimer = null;
        }
      }

      async function updateLiveData() {
        try {
          let response = await fetch('/status');
          let s = await response.json();

          robotRunning = s.running;
          let isCalibrating = s.calibrating;

          $('status').textContent =
            isCalibrating ? 'CALIBRATING' :
            s.running ? 'RUNNING' : 'STOPPED';

          $('cal').textContent =
            s.calibrated ? 'YES' :
            isCalibrating ? 'IN PROGRESS' : 'NO';

          $('pos').textContent = s.position;
          updateRouteStatus(s);

          $('sensors').innerHTML = s.raw.map((v,i) => `
            <div class="sensor ${s.value[i] > 250 ? 'active' : ''}">
              <small>S${i+1}</small>
              <div class="value">${v}</div>
              <small>${isCalibrating ? 'Sampling...' : s.value[i]}</small>
            </div>
          `).join('');

          if (!s.running && !isCalibrating) {
            stopLiveUpdates();
          }

        } catch(e) {
          console.error(e);
        }
      }

      loadInitialSettings();

    </script>

    </body>
    </html>

    )rawliteral";

// =================================================
// 13. WEB SERVER HANDLERS
// =================================================

void setupWebServer() {

  server.on("/", []() {
    server.send_P(200, "text/html", webpage);
  });

  server.on("/start", []() {
    startBot();
    server.send(200, "text/plain", "OK");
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
    if (!running && !calibrating) {
      startCalibration();
    }
    server.send(200, "text/plain", "OK");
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
    json += ",\"calibrating\":" + String(calibrating ? "true" : "false");
    json += ",\"calibrated\":" + String(calibrated ? "true" : "false");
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

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_NAME, WIFI_PASS, 1, 0, 4);

  Serial.println();
  Serial.println("LineBot Started");
  Serial.print("Firmware: ");
  Serial.println(FW_VERSION);
  Serial.print("WiFi Name: ");
  Serial.println(WIFI_NAME);
  Serial.print("Dashboard: http://");
  Serial.println(WiFi.softAPIP());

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