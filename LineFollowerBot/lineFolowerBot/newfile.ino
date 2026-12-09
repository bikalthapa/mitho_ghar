
/*
  ESP32-S3 LINE FOLLOWER
  QTR-8RC + L298N + WiFi Access Point

  ESP32 Arduino Core 3.x

  Dashboard: http://192.168.4.1
  WiFi: LineBot-Setup
  Password: 12345678
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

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
#define CALIBRATION_TIME 5000

// =================================================
// 3. GLOBAL VARIABLES
// =================================================

WebServer server(80);

uint16_t raw[SENSOR_COUNT];
uint16_t sensorMin[SENSOR_COUNT];
uint16_t sensorMax[SENSOR_COUNT];

int sensorValue[SENSOR_COUNT];

int linePosition = 3500;
int activeSensors = 0;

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

bool invertLeft = false;
bool invertRight = false;
bool swapMotors = false;

uint32_t lastPID = 0;
uint32_t calibrationStart = 0;

bool lastButton = HIGH;
uint32_t buttonTime = 0;

// =================================================
// 4. SENSOR READING
// =================================================

// QTR-8RC readings are discharge times in microseconds.
// Higher reading generally means darker surface.

void readSensors() {

  bool finished[SENSOR_COUNT] = {false};
  int remaining = SENSOR_COUNT;

  // Charge all sensor capacitors.
  for (int i = 0; i < SENSOR_COUNT; i++) {
    pinMode(sensorPins[i], OUTPUT);
    digitalWrite(sensorPins[i], HIGH);
  }

  delayMicroseconds(10);

  // Start measuring discharge time.
  for (int i = 0; i < SENSOR_COUNT; i++) {
    pinMode(sensorPins[i], INPUT);
  }

  uint32_t start = micros();

  while (remaining > 0 &&
         micros() - start < SENSOR_TIMEOUT) {

    uint32_t elapsed = micros() - start;

    for (int i = 0; i < SENSOR_COUNT; i++) {

      if (!finished[i] &&
          digitalRead(sensorPins[i]) == LOW) {

        raw[i] = elapsed;
        finished[i] = true;
        remaining--;
      }
    }
  }

  // Sensors that did not discharge within timeout.
  for (int i = 0; i < SENSOR_COUNT; i++) {
    if (!finished[i]) {
      raw[i] = SENSOR_TIMEOUT;
    }
  }
}

// =================================================
// 5. CALIBRATION
// =================================================

void startCalibration() {

  running = false;
  calibrating = true;

  calibrationStart = millis();

  for (int i = 0; i < SENSOR_COUNT; i++) {
    sensorMin[i] = 65535;
    sensorMax[i] = 0;
  }

  calibrated = false;

  Serial.println("Calibration started.");
  Serial.println("Move sensors over black line and white floor.");
}

void calibrationTask() {

  readSensors();

  for (int i = 0; i < SENSOR_COUNT; i++) {

    if (raw[i] < sensorMin[i])
      sensorMin[i] = raw[i];

    if (raw[i] > sensorMax[i])
      sensorMax[i] = raw[i];
  }

  if (millis() - calibrationStart >= CALIBRATION_TIME) {

    calibrating = false;

    calibrated = true;

    for (int i = 0; i < SENSOR_COUNT; i++) {

      Serial.printf(
        "S%d MIN=%u MAX=%u RANGE=%u\n",
        i + 1,
        sensorMin[i],
        sensorMax[i],
        sensorMax[i] - sensorMin[i]
      );

      if (sensorMax[i] - sensorMin[i] < MIN_RANGE) {
        calibrated = false;
      }
    }

    Serial.println(calibrated ?
      "Calibration successful." :
      "Calibration failed. Check sensor readings.");

    digitalWrite(BUZZER, HIGH);
    delay(100);
    digitalWrite(BUZZER, LOW);
  }
}

// =================================================
// 6. LINE POSITION
// =================================================

// OUT1 = 0
// OUT8 = 7000
// Black line on white floor.

int calculatePosition() {

  readSensors();

  long weighted = 0;
  long total = 0;

  activeSensors = 0;

  for (int i = 0; i < SENSOR_COUNT; i++) {

    sensorValue[i] = 0;

    int range = sensorMax[i] - sensorMin[i];

    if (range >= MIN_RANGE) {

      sensorValue[i] = constrain(
        (long)(raw[i] - sensorMin[i]) * 1000 / range,
        0,
        1000
      );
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
// 7. MOTOR CONTROL
// =================================================

void motorChannel(
  uint8_t pwm,
  uint8_t a,
  uint8_t b,
  int speed,
  bool invert
) {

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
// 8. START / STOP
// =================================================

void startBot() {

  if (!calibrated || calibrating) return;

  integral = 0;
  lastError = 0;

  lastPID = millis();

  running = true;

  Serial.println("Robot started.");
}

void stopBot() {

  running = false;

  stopMotors();

  Serial.println("Robot stopped.");
}

// =================================================
// 9. PID LINE FOLLOWING
// =================================================

void followLine() {

  uint32_t now = millis();

  if (now - lastPID < PID_INTERVAL) return;

  float dt = (now - lastPID) / 1000.0;

  lastPID = now;

  int position = calculatePosition();

  // Line lost: rotate toward last known direction.
  if (activeSensors == 0) {

    integral = 0;

    if (lastError < 0) {
      drive(-90, 90);
    } else {
      drive(90, -90);
    }

    return;
  }

  // Error: positive means line is on the right.
  float error = position - 3500.0;

  integral = constrain(
    integral + error * dt,
    -20000.0,
    20000.0
  );

  float derivative = (error - lastError) / dt;

  lastError = error;

  float correction =
    Kp * error +
    Ki * integral +
    Kd * derivative;

  int left = constrain(
    baseSpeed + correction,
    -maxSpeed,
    maxSpeed
  );

  int right = constrain(
    baseSpeed - correction,
    -maxSpeed,
    maxSpeed
  );

  drive(left, right);
}

// =================================================
// 10. PHYSICAL BUTTON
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
// 11. WEB DASHBOARD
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

  <button class="green" onclick="request('/start')">
    START
  </button>

  <button class="red" onclick="request('/stop')">
    STOP
  </button>

</div>

<div class="card">

  <h3>Sensor Calibration</h3>

  <button class="orange" onclick="request('/calibrate')">
    Calibrate (5 seconds)
  </button>

  <p><small>
  Move the sensor bar over both the black line and white floor.
  Keep the robot's motors stopped.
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
    Apply Settings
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
    Apply Motor Settings
  </button>

</div>

<script>

const $ = id => document.getElementById(id);

function request(url) {
  fetch(url);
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

  await fetch('/settings?' + params);

}

async function update() {

  try {

    let s = await (await fetch('/status')).json();

    $('status').textContent =
      s.running ? 'RUNNING' : 'STOPPED';

    $('cal').textContent =
      s.calibrated ? 'YES' : 'NO';

    $('pos').textContent = s.position;

    $('kp').value = s.kp;
    $('ki').value = s.ki;
    $('kd').value = s.kd;

    $('base').value = s.base;
    $('max').value = s.max;

    $('left').checked = s.left;
    $('right').checked = s.right;
    $('swap').checked = s.swap;

    $('sensors').innerHTML = s.raw.map((v,i) => `

      <div class="sensor ${s.value[i] > 250 ? 'active' : ''}">

        <small>S${i+1}</small>

        <div class="value">${v}</div>

        <small>${s.value[i]}</small>

      </div>

    `).join('');

  } catch(e) {}

}

setInterval(update, 200);

update();

</script>

</body>
</html>

)rawliteral";

// =================================================
// 12. WEB SERVER HANDLERS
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

    server.send(200, "text/plain", "Settings applied");
  });

  server.on("/status", []() {

    if (!running && !calibrating) {
      calculatePosition();
    }

    String json = "{";

    json += "\"running\":" + String(running ? "true" : "false");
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
// 13. SETUP
// =================================================

void setup() {

  Serial.begin(115200);

  // Sensor emitter
  pinMode(LEDON, OUTPUT);
  digitalWrite(LEDON, HIGH);

  // Motors
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);

  ledcAttach(ENA, 10000, 8);
  ledcAttach(ENB, 10000, 8);

  // Button and buzzer
  pinMode(BUTTON, INPUT_PULLUP);

  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, LOW);

  stopMotors();

  // Initial sensor calibration values
  for (int i = 0; i < SENSOR_COUNT; i++) {
    sensorMin[i] = 65535;
    sensorMax[i] = 0;
  }

  // Access Point ONLY. No router connection.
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
// 14. MAIN LOOP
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
