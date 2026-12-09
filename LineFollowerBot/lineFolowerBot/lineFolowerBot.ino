/*
  ESP32-S3 LINE FOLLOWER
  QTR-8RC + L298N + WiFi Access Point + Permanent Flash Storage
  + Dead-End 360° Line Search + Debounced Full-Black Stop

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

// Full-black stop line settings (normalized sensorValue is 0..1000)
#define FULL_BLACK_THRESHOLD 750
#define FULL_BLACK_MIN_SENSORS 7
#define FULL_BLACK_CONFIRM_COUNT 5

// NVS keys and namespace must be <= 15 characters
#define NVS_NAMESPACE "linebot"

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
float maxSpeed = 220;

float integral = 0;
float lastError = 0;

bool running = false;
bool calibrated = false;
bool calibrating = false;

// Line search state for dead ends
bool searching = false;
int searchDir = 1; // 1 = spin right, -1 = spin left
uint32_t searchStart = 0;
uint32_t runStartTime = 0;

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
  prefs.putBool("invLeft", invertLeft);
  prefs.putBool("invRight", invertRight);
  prefs.putBool("swapMot", swapMotors);
  prefs.end();
  Serial.println("PID & motor settings saved to flash.");
}

void loadAllFromFlash() {
  prefs.begin(NVS_NAMESPACE, true);

  Kp = prefs.getFloat("kp", Kp);
  Ki = prefs.getFloat("ki", Ki);
  Kd = prefs.getFloat("kd", Kd);
  baseSpeed = prefs.getFloat("baseSpd", baseSpeed);
  maxSpeed = prefs.getFloat("maxSpd", maxSpeed);

  invertLeft = prefs.getBool("invLeft", invertLeft);
  invertRight = prefs.getBool("invRight", invertRight);
  swapMotors = prefs.getBool("swapMot", swapMotors);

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
  searching = false;
  fullBlackStreak = 0;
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

    int range = sensorMax[i] - sensorMin[i];

    if (range >= MIN_RANGE) {
      sensorValue[i] = constrain(
        (long)(raw[i] - sensorMin[i]) * 1000 / range,
        0,
        1000);
    }

    if (sensorValue[i] >= FULL_BLACK_THRESHOLD) {
      fullBlackSensors++;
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

// =================================================
// 9. START / STOP
// =================================================

void startBot() {
  if (!calibrated || calibrating) return;

  integral = 0;
  lastError = 0;
  searching = false;
  fullBlackStreak = 0;

  uint32_t now = millis();
  lastPID = now;
  runStartTime = now;

  running = true;

  Serial.println("Robot started.");
}

void stopBot() {
  running = false;
  searching = false;
  fullBlackStreak = 0;

  stopMotors();

  Serial.println("Robot stopped.");
}

// =================================================
// 10. PID LINE FOLLOWING + FULL-BLACK STOP + 360° SEARCH
// =================================================

void followLine() {
  uint32_t now = millis();

  if (now - lastPID < PID_INTERVAL) return;

  float dt = (now - lastPID) / 1000.0;
  lastPID = now;

  int position = calculatePosition();

  // Confirm full black across consecutive samples after a brief start grace period
  if (now - runStartTime > 250) {
    if (fullBlackSensors >= FULL_BLACK_MIN_SENSORS) {
      fullBlackStreak++;
      if (fullBlackStreak >= FULL_BLACK_CONFIRM_COUNT) {
        Serial.printf("Full black confirmed (%d/%d sensors). Stopping.\n",
                      fullBlackSensors, SENSOR_COUNT);
        stopBot();
        digitalWrite(BUZZER, HIGH);
        delay(120);
        digitalWrite(BUZZER, LOW);
        return;
      }
    } else {
      fullBlackStreak = 0;
    }
  }

  // Dead end / line lost: rotate up to 360° until line is reacquired
  if (activeSensors == 0) {
    integral = 0;

    if (!searching) {
      searching = true;
      searchStart = now;
      // Rotate toward last known line side
      searchDir = (lastError < 0) ? -1 : 1;
      Serial.println("Dead end / line lost: starting 360° search.");
    }

    if (now - searchStart >= SEARCH_TIMEOUT) {
      Serial.println("360° search complete: no line found. Stopping.");
      stopBot();
      return;
    }

    drive(searchDir * SEARCH_SPEED, -searchDir * SEARCH_SPEED);
    return;
  }

  // Line found again
  if (searching) {
    searching = false;
    Serial.println("Line reacquired! Resuming PID.");
  }

  // Error: positive means line is on the right.
  float error = position - 3500.0;

  integral = constrain(
    integral + error * dt,
    -20000.0,
    20000.0);

  float derivative = (error - lastError) / dt;
  lastError = error;

  float correction =
    Kp * error + Ki * integral + Kd * derivative;

  int left = constrain(
    baseSpeed + correction,
    -maxSpeed,
    maxSpeed);

  int right = constrain(
    baseSpeed - correction,
    -maxSpeed,
    maxSpeed);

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

      <div class="sensors" id="sensors"></div>

      <br>

      <button class="green" onclick="startRobot()">
        START
      </button>

      <button class="red" onclick="stopRobot()">
        STOP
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

          $('left').checked = s.left;
          $('right').checked = s.right;
          $('swap').checked = s.swap;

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
          left: +$('left').checked,
          right: +$('right').checked,
          swap: +$('swap').checked
        });

        await request('/settings?' + params);
        console.log('Settings saved and applied');
      }

      async function startRobot() {
        await request('/start');
        let s = await (await fetch('/status')).json();
        robotRunning = s.running;
        if (robotRunning) {
          startLiveUpdates();
        }
        $('status').textContent =
          robotRunning ? 'RUNNING' : 'STOPPED';
      }

      async function stopRobot() {
        await request('/stop');
        robotRunning = false;
        stopLiveUpdates();
        $('status').textContent = 'STOPPED';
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

  server.on("/calibrate", []() {
    if (!running && !calibrating) {
      startCalibration();
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/settings", []() {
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

    if (server.hasArg("left"))
      invertLeft = server.arg("left") == "1";

    if (server.hasArg("right"))
      invertRight = server.arg("right") == "1";

    if (server.hasArg("swap"))
      swapMotors = server.arg("swap") == "1";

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

    json += ",\"position\":" + String(linePosition);

    json += ",\"kp\":" + String(Kp, 4);
    json += ",\"ki\":" + String(Ki, 4);
    json += ",\"kd\":" + String(Kd, 4);

    json += ",\"base\":" + String(baseSpeed);
    json += ",\"max\":" + String(maxSpeed);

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

  ledcAttach(ENA, 10000, 8);
  ledcAttach(ENB, 10000, 8);

  pinMode(BUTTON, INPUT_PULLUP);

  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, LOW);

  stopMotors();

  loadAllFromFlash();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_NAME, WIFI_PASS, 1, 0, 4);

  Serial.println();
  Serial.println("LineBot Started");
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

void loop() {
  server.handleClient();

  buttonTask();

  if (calibrating) {
    calibrationTask();
  }

  if (running) {
    followLine();
  }
}