/**
 * ============================================================================
 * Project: ESP32-S3-N16R8 Autonomous Line-Following Waiter Robot
 * File:    ESP32_S3_Waiter_Robot.ino
 * Target:  ESP32-S3-WROOM-1-N16R8 (16MB Flash, 8MB Octal PSRAM)
 * Core:    ESP32 Arduino Core 3.x
 * ============================================================================
 */

// ============================================================================
// 1. LIBRARY IMPORTS
// ============================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <QTRSensors.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>

// ============================================================================
// 2. HARDWARE PIN CONFIGURATION (ESP32-S3-N16R8 SAFE GPIOs ONLY)
// ============================================================================
// NOTE:
// - GPIO 26-32 (Flash) and GPIO 35-37 (Octal PSRAM on N16R8) are strictly avoided.
// - GPIO 19-20 (Native USB D-/D+) and GPIO 0,3,45,46 (Strapping) are avoided.
// - All GPIOs are 3.3V logic ONLY. Power QTR-8RC VCC from 3.3V!

// QTR-8RC Reflectance Sensor Array (8 digital RC channels + emitter control)
constexpr uint8_t QTR_SENSOR_COUNT = 8;
const uint8_t QTR_PINS[QTR_SENSOR_COUNT] = {4, 5, 6, 7, 15, 16, 17, 18};
constexpr uint8_t PIN_QTR_EMITTER = 8;   // LEDON pin on QTR-8RC

// L298N Dual H-Bridge Motor Driver
constexpr uint8_t PIN_MOTOR_L_PWM = 9;   // ENA (Left Motor Speed PWM)
constexpr uint8_t PIN_MOTOR_L_IN1 = 10;  // IN1 (Left Motor Direction A)
constexpr uint8_t PIN_MOTOR_L_IN2 = 11;  // IN2 (Left Motor Direction B)

constexpr uint8_t PIN_MOTOR_R_PWM = 12;  // ENB (Right Motor Speed PWM)
constexpr uint8_t PIN_MOTOR_R_IN3 = 13;  // IN3 (Right Motor Direction A)
constexpr uint8_t PIN_MOTOR_R_IN4 = 14;  // IN4 (Right Motor Direction B)

// User Interface & Alerts
constexpr uint8_t PIN_BUZZER      = 1;   // Active Buzzer (via transistor or 3.3V buzzer)
constexpr uint8_t PIN_MODE_BUTTON = 21;  // Tactile Push Button (wired to GND, INPUT_PULLUP)

// PWM (LEDC) Configuration (ESP32 Core 3.x API)
constexpr uint32_t PWM_FREQ_HZ    = 20000; // 20 kHz silent ultrasonic PWM
constexpr uint8_t  PWM_RES_BITS   = 8;     // 0 - 255 duty cycle

// ============================================================================
// 3. GLOBAL CONFIGURATION AND VARIABLES
// ============================================================================
constexpr uint8_t  MAX_TABLES       = 16;
constexpr uint8_t  MAX_ROUTE_STEPS  = 24;
constexpr uint16_t AP_HOLD_TIME_MS  = 2000; // Hold button 2s at boot for AP mode
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 15000;
constexpr uint16_t DEBOUNCE_MS      = 50;
constexpr uint16_t QTR_TIMEOUT_US   = 2500;
constexpr uint16_t HOME_CONFIRM_MS  = 260;  // Sustained full-black duration to confirm Home Zone

// ============================================================================
// 4. OPERATING STATE DEFINITIONS
// ============================================================================
enum RobotState : uint8_t {
  STATE_BOOT = 0,
  STATE_AP_CONFIG,
  STATE_CALIBRATION,
  STATE_MAPPING,
  STATE_IDLE,
  STATE_CONNECTING,
  STATE_MANUAL,
  STATE_DELIVERING,
  STATE_WAITING_AT_TABLE,
  STATE_RETURNING_HOME,
  STATE_ERROR,
  STATE_EMERGENCY_STOP
};

enum RouteAction : uint8_t {
  ACT_NONE = 0,
  ACT_FORWARD,
  ACT_LEFT,
  ACT_RIGHT,
  ACT_INTERSECTION,
  ACT_STOP_AT_MARKER,
  ACT_RETURN_HOME
};

enum DeliverySubPhase : uint8_t {
  SUB_LEAVING_HOME = 0,
  SUB_FOLLOWING_LINE,
  SUB_EXECUTING_TURN,
  SUB_CROSSING_MARKER
};

enum BuzzerPattern : uint8_t {
  BUZ_OFF = 0,
  BUZ_STARTUP,
  BUZ_AP_MODE,
  BUZ_WIFI_CONNECTED,
  BUZ_WS_CONNECTED,
  BUZ_CALIB_DONE,
  BUZ_ORDER_ACCEPTED,
  BUZ_DEST_ARRIVED,
  BUZ_DELIVERY_DONE,
  BUZ_LINE_LOSS,
  BUZ_ERROR,
  BUZ_ESTOP
};

// ============================================================================
// 5. DATA STRUCTURES
// ============================================================================
struct TableRoute {
  char tableId[16];
  uint8_t stepCount;
  RouteAction steps[MAX_ROUTE_STEPS];
};

struct RobotConfig {
  // PID & Motor Settings
  float    kp;
  float    ki;
  float    kd;
  int16_t  baseSpeed;
  int16_t  maxSpeed;
  int16_t  minSpeed;
  uint16_t pidIntervalMs;
  int16_t  turnCorrection;
  bool     invertLeftMotor;
  bool     invertRightMotor;

  // Restaurant Settings
  char     robotId[24];
  char     homeStationId[16];
  uint8_t  tableCount;
  TableRoute tables[MAX_TABLES];

  // Network Settings
  char     wifiSsid[33];
  char     wifiPass[65];
  char     wsHost[64];
  uint16_t wsPort;
  char     wsPath[64];
  uint32_t wsReconnectMs;

  // Sensor & Behavioral Settings
  bool     whiteLineOnBlack;     // false = black line on white floor
  uint16_t sensorThreshold;      // Calibrated threshold (0..1000)
  uint32_t lineLossTimeoutMs;
  uint32_t destWaitTimeMs;
  uint32_t manualTimeoutMs;
  bool     buzzerEnabled;
  uint8_t  homeMinActiveSensors; // e.g., 7 or 8 sensors active simultaneously
};

struct ActiveDelivery {
  bool     active;
  char     orderId[32];
  char     tableId[16];
  int8_t   tableIndex;
  uint8_t  currentStep;
  bool     returning;
  bool     completionPendingSync;
};

struct RuntimeStatus {
  RobotState       state;
  RobotState       previousState;
  DeliverySubPhase subPhase;

  // Sensor state
  uint16_t sensorValues[QTR_SENSOR_COUNT];
  uint16_t linePosition;
  uint8_t  activeSensorCount;
  uint8_t  sensorBitmask;
  bool     sensorsCalibrated;
  bool     sensorFault;
  bool     onLine;
  bool     onIntersection;
  bool     onHomeZone;

  // Timing trackers
  uint32_t lastPidMs;
  uint32_t lastLineSeenMs;
  uint32_t homeDetectStartMs;
  uint32_t phaseStartMs;
  uint32_t waitStartMs;
  uint32_t lastManualCmdMs;
  uint32_t lastMotorCmdMs;
  uint32_t lastHeartbeatMs;
  uint32_t lastWifiAttemptMs;

  // PID memory
  float    integralError;
  float    lastError;

  // Network & Order state
  bool     wifiConnected;
  bool     wsConnected;
  char     lastCompletedOrderId[32];
  char     errorMessage[64];

  // Calibration progress state
  bool     calibRunning;
  uint16_t calibStep;
  uint16_t calibTotalSteps;
};

// Global Instances
RobotConfig      cfg;
RuntimeStatus    rt;
ActiveDelivery   activeJob;
Preferences      prefs;
QTRSensors       qtr;
WebServer        webServer(80);
WebSocketsClient wsClient;

// Button Debounce State
bool     btnLastRawState   = HIGH;
bool     btnStableState    = HIGH;
uint32_t btnLastDebounceMs = 0;
uint32_t wifiConnectStartMs = 0;
bool     wifiConnectInProgress = false;

// Non-blocking Buzzer State
BuzzerPattern currentBuzPattern = BUZ_OFF;
uint8_t       buzStepIndex      = 0;
uint32_t      buzStepStartMs    = 0;
bool          buzPinState       = false;

// ============================================================================
// FUNCTION PROTOTYPES
// ============================================================================
void initializeHardware();
void loadDefaultConfiguration();
void loadConfiguration();
void saveConfiguration();
void saveCalibrationData();
bool loadCalibrationData();
void saveActiveJobState();
void loadActiveJobState();
void handleBootSelection();
void handleButton();
void startAccessPoint();
void handleWebConfiguration();
void connectWiFi();
void connectWebSocket();
void handleWebSocket();
void webSocketEvent(WStype_t type, uint8_t* payload, size_t length);
void startCalibration(uint16_t steps);
void stepCalibration();
void readLinePosition();
void updatePID();
void setMotorSpeed(int16_t leftSpeed, int16_t rightSpeed);
void stopMotors();
void executeRoute();
void handleManualControl();
void handleDelivery();
bool detectHomeStation();
void handleSafety();
void triggerBuzzer(BuzzerPattern pattern);
void updateBuzzer();
void updateRobotState(RobotState newState, const char* reason = nullptr);
const char* stateToString(RobotState s);
const char* actionToString(RouteAction a);
RouteAction stringToAction(const char* str);
void sendStatusJson();
void sendAckJson(const char* orderId, bool accepted, const char* msg);
void sendDeliveryCompleteJson(const char* orderId, const char* tableId);

// ============================================================================
// 6. CONFIGURATION MANAGEMENT (ESP32 PREFERENCES)
// ============================================================================
void loadDefaultConfiguration() {
  memset(&cfg, 0, sizeof(RobotConfig));

  cfg.kp               = 0.08f;
  cfg.ki               = 0.0005f;
  cfg.kd               = 0.45f;
  cfg.baseSpeed        = 135;
  cfg.maxSpeed         = 210;
  cfg.minSpeed         = 70;
  cfg.pidIntervalMs    = 15;
  cfg.turnCorrection   = 130;
  cfg.invertLeftMotor  = false;
  cfg.invertRightMotor = false;

  strlcpy(cfg.robotId, "BOT001", sizeof(cfg.robotId));
  strlcpy(cfg.homeStationId, "HOME_01", sizeof(cfg.homeStationId));
  cfg.tableCount = 2;

  // Default Route for Table T01
  strlcpy(cfg.tables[0].tableId, "T01", sizeof(cfg.tables[0].tableId));
  cfg.tables[0].stepCount = 4;
  cfg.tables[0].steps[0]  = ACT_FORWARD;
  cfg.tables[0].steps[1]  = ACT_LEFT;
  cfg.tables[0].steps[2]  = ACT_STOP_AT_MARKER;
  cfg.tables[0].steps[3]  = ACT_RETURN_HOME;

  // Default Route for Table T02
  strlcpy(cfg.tables[1].tableId, "T02", sizeof(cfg.tables[1].tableId));
  cfg.tables[1].stepCount = 5;
  cfg.tables[1].steps[0]  = ACT_FORWARD;
  cfg.tables[1].steps[1]  = ACT_INTERSECTION;
  cfg.tables[1].steps[2]  = ACT_RIGHT;
  cfg.tables[1].steps[3]  = ACT_STOP_AT_MARKER;
  cfg.tables[1].steps[4]  = ACT_RETURN_HOME;

  strlcpy(cfg.wifiSsid, "Restaurant_WiFi", sizeof(cfg.wifiSsid));
  strlcpy(cfg.wifiPass, "", sizeof(cfg.wifiPass));
  strlcpy(cfg.wsHost, "192.168.1.100", sizeof(cfg.wsHost));
  cfg.wsPort        = 8080;
  strlcpy(cfg.wsPath, "/ws/robot", sizeof(cfg.wsPath));
  cfg.wsReconnectMs = 3000;

  cfg.whiteLineOnBlack     = false;
  cfg.sensorThreshold      = 550;
  cfg.lineLossTimeoutMs    = 1500;
  cfg.destWaitTimeMs       = 10000;
  cfg.manualTimeoutMs      = 600;
  cfg.buzzerEnabled        = true;
  cfg.homeMinActiveSensors = 7;
}

void loadConfiguration() {
  loadDefaultConfiguration();

  if (!prefs.begin("waiter_cfg", true)) {
    return;
  }

  if (!prefs.getBool("initialized", false)) {
    prefs.end();
    saveConfiguration();
    return;
  }

  cfg.kp               = prefs.getFloat("kp", cfg.kp);
  cfg.ki               = prefs.getFloat("ki", cfg.ki);
  cfg.kd               = prefs.getFloat("kd", cfg.kd);
  cfg.baseSpeed        = prefs.getShort("baseSpd", cfg.baseSpeed);
  cfg.maxSpeed         = prefs.getShort("maxSpd", cfg.maxSpeed);
  cfg.minSpeed         = prefs.getShort("minSpd", cfg.minSpeed);
  cfg.pidIntervalMs    = prefs.getUShort("pidMs", cfg.pidIntervalMs);
  cfg.turnCorrection   = prefs.getShort("turnCor", cfg.turnCorrection);
  cfg.invertLeftMotor  = prefs.getBool("invL", cfg.invertLeftMotor);
  cfg.invertRightMotor = prefs.getBool("invR", cfg.invertRightMotor);

  prefs.getString("robotId", cfg.robotId, sizeof(cfg.robotId));
  prefs.getString("homeId", cfg.homeStationId, sizeof(cfg.homeStationId));
  cfg.tableCount = prefs.getUChar("tblCnt", cfg.tableCount);
  if (cfg.tableCount > MAX_TABLES) cfg.tableCount = MAX_TABLES;

  size_t expectedBytes = sizeof(TableRoute) * MAX_TABLES;
  if (prefs.getBytesLength("routes") == expectedBytes) {
    prefs.getBytes("routes", cfg.tables, expectedBytes);
  }

  prefs.getString("ssid", cfg.wifiSsid, sizeof(cfg.wifiSsid));
  prefs.getString("pass", cfg.wifiPass, sizeof(cfg.wifiPass));
  prefs.getString("wsHost", cfg.wsHost, sizeof(cfg.wsHost));
  cfg.wsPort        = prefs.getUShort("wsPort", cfg.wsPort);
  prefs.getString("wsPath", cfg.wsPath, sizeof(cfg.wsPath));
  cfg.wsReconnectMs = prefs.getUInt("wsRecMs", cfg.wsReconnectMs);

  cfg.whiteLineOnBlack     = prefs.getBool("wLine", cfg.whiteLineOnBlack);
  cfg.sensorThreshold      = prefs.getUShort("sThresh", cfg.sensorThreshold);
  cfg.lineLossTimeoutMs    = prefs.getUInt("lossMs", cfg.lineLossTimeoutMs);
  cfg.destWaitTimeMs       = prefs.getUInt("waitMs", cfg.destWaitTimeMs);
  cfg.manualTimeoutMs      = prefs.getUInt("manMs", cfg.manualTimeoutMs);
  cfg.buzzerEnabled        = prefs.getBool("buzEn", cfg.buzzerEnabled);
  cfg.homeMinActiveSensors = prefs.getUChar("homeMin", cfg.homeMinActiveSensors);

  prefs.end();
}

void saveConfiguration() {
  // Clamp critical configuration bounds before persisting
  cfg.baseSpeed     = constrain(cfg.baseSpeed, 40, 255);
  cfg.maxSpeed      = constrain(cfg.maxSpeed, cfg.baseSpeed, 255);
  cfg.minSpeed      = constrain(cfg.minSpeed, 0, cfg.baseSpeed);
  cfg.pidIntervalMs = constrain(cfg.pidIntervalMs, 5, 100);
  cfg.turnCorrection = constrain(cfg.turnCorrection, 40, 255);
  cfg.sensorThreshold = constrain(cfg.sensorThreshold, 100, 900);
  cfg.homeMinActiveSensors = constrain(cfg.homeMinActiveSensors, 6, 8);
  if (cfg.tableCount > MAX_TABLES) cfg.tableCount = MAX_TABLES;

  if (!prefs.begin("waiter_cfg", false)) return;

  prefs.putBool("initialized", true);
  prefs.putFloat("kp", cfg.kp);
  prefs.putFloat("ki", cfg.ki);
  prefs.putFloat("kd", cfg.kd);
  prefs.putShort("baseSpd", cfg.baseSpeed);
  prefs.putShort("maxSpd", cfg.maxSpeed);
  prefs.putShort("minSpd", cfg.minSpeed);
  prefs.putUShort("pidMs", cfg.pidIntervalMs);
  prefs.putShort("turnCor", cfg.turnCorrection);
  prefs.putBool("invL", cfg.invertLeftMotor);
  prefs.putBool("invR", cfg.invertRightMotor);

  prefs.putString("robotId", cfg.robotId);
  prefs.putString("homeId", cfg.homeStationId);
  prefs.putUChar("tblCnt", cfg.tableCount);
  prefs.putBytes("routes", cfg.tables, sizeof(TableRoute) * MAX_TABLES);

  prefs.putString("ssid", cfg.wifiSsid);
  prefs.putString("pass", cfg.wifiPass);
  prefs.putString("wsHost", cfg.wsHost);
  prefs.putUShort("wsPort", cfg.wsPort);
  prefs.putString("wsPath", cfg.wsPath);
  prefs.putUInt("wsRecMs", cfg.wsReconnectMs);

  prefs.putBool("wLine", cfg.whiteLineOnBlack);
  prefs.putUShort("sThresh", cfg.sensorThreshold);
  prefs.putUInt("lossMs", cfg.lineLossTimeoutMs);
  prefs.putUInt("waitMs", cfg.destWaitTimeMs);
  prefs.putUInt("manMs", cfg.manualTimeoutMs);
  prefs.putBool("buzEn", cfg.buzzerEnabled);
  prefs.putUChar("homeMin", cfg.homeMinActiveSensors);

  prefs.end();
}

void saveCalibrationData() {
  if (!qtr.calibrationOn.initialized) return;
  if (!prefs.begin("waiter_cal", false)) return;

  prefs.putBool("valid", true);
  prefs.putBytes("minVals", qtr.calibrationOn.minimum, sizeof(uint16_t) * QTR_SENSOR_COUNT);
  prefs.putBytes("maxVals", qtr.calibrationOn.maximum, sizeof(uint16_t) * QTR_SENSOR_COUNT);
  prefs.end();
}

bool loadCalibrationData() {
  if (!prefs.begin("waiter_cal", true)) return false;
  if (!prefs.getBool("valid", false)) {
    prefs.end();
    return false;
  }

  // Allocate calibration arrays inside QTRSensors by running one dummy calibrate cycle
  qtr.calibrate();
  if (prefs.getBytesLength("minVals") == sizeof(uint16_t) * QTR_SENSOR_COUNT &&
      prefs.getBytesLength("maxVals") == sizeof(uint16_t) * QTR_SENSOR_COUNT) {
    prefs.getBytes("minVals", qtr.calibrationOn.minimum, sizeof(uint16_t) * QTR_SENSOR_COUNT);
    prefs.getBytes("maxVals", qtr.calibrationOn.maximum, sizeof(uint16_t) * QTR_SENSOR_COUNT);

    // Validate minimum dynamic range across all 8 channels
    bool validRange = true;
    for (uint8_t i = 0; i < QTR_SENSOR_COUNT; i++) {
      if (qtr.calibrationOn.maximum[i] <= qtr.calibrationOn.minimum[i] + 150) {
        validRange = false;
      }
    }
    prefs.end();
    rt.sensorsCalibrated = validRange;
    return validRange;
  }

  prefs.end();
  return false;
}

void saveActiveJobState() {
  if (!prefs.begin("waiter_job", false)) return;
  prefs.putBytes("job", &activeJob, sizeof(ActiveDelivery));
  prefs.putString("lastOrd", rt.lastCompletedOrderId);
  prefs.end();
}

void loadActiveJobState() {
  memset(&activeJob, 0, sizeof(ActiveDelivery));
  if (!prefs.begin("waiter_job", true)) return;
  if (prefs.getBytesLength("job") == sizeof(ActiveDelivery)) {
    prefs.getBytes("job", &activeJob, sizeof(ActiveDelivery));
  }
  prefs.getString("lastOrd", rt.lastCompletedOrderId, sizeof(rt.lastCompletedOrderId));
  prefs.end();
}

// ============================================================================
// 7. MOTOR CONTROL FUNCTIONS
// ============================================================================
void setMotorSpeed(int16_t leftSpeed, int16_t rightSpeed) {
  // Block any motor motion during unsafe or non-driving states
  if (rt.state == STATE_BOOT ||
      rt.state == STATE_AP_CONFIG ||
      rt.state == STATE_IDLE ||
      rt.state == STATE_CONNECTING ||
      rt.state == STATE_WAITING_AT_TABLE ||
      rt.state == STATE_ERROR ||
      rt.state == STATE_EMERGENCY_STOP) {
    leftSpeed  = 0;
    rightSpeed = 0;
  }

  leftSpeed  = constrain(leftSpeed, -255, 255);
  rightSpeed = constrain(rightSpeed, -255, 255);

  if (cfg.invertLeftMotor)  leftSpeed  = -leftSpeed;
  if (cfg.invertRightMotor) rightSpeed = -rightSpeed;

  // Left Motor Direction & PWM
  if (leftSpeed > 0) {
    digitalWrite(PIN_MOTOR_L_IN1, HIGH);
    digitalWrite(PIN_MOTOR_L_IN2, LOW);
    ledcWrite(PIN_MOTOR_L_PWM, (uint8_t)leftSpeed);
  } else if (leftSpeed < 0) {
    digitalWrite(PIN_MOTOR_L_IN1, LOW);
    digitalWrite(PIN_MOTOR_L_IN2, HIGH);
    ledcWrite(PIN_MOTOR_L_PWM, (uint8_t)(-leftSpeed));
  } else {
    digitalWrite(PIN_MOTOR_L_IN1, LOW);
    digitalWrite(PIN_MOTOR_L_IN2, LOW);
    ledcWrite(PIN_MOTOR_L_PWM, 0);
  }

  // Right Motor Direction & PWM
  if (rightSpeed > 0) {
    digitalWrite(PIN_MOTOR_R_IN3, HIGH);
    digitalWrite(PIN_MOTOR_R_IN4, LOW);
    ledcWrite(PIN_MOTOR_R_PWM, (uint8_t)rightSpeed);
  } else if (rightSpeed < 0) {
    digitalWrite(PIN_MOTOR_R_IN3, LOW);
    digitalWrite(PIN_MOTOR_R_IN4, HIGH);
    ledcWrite(PIN_MOTOR_R_PWM, (uint8_t)(-rightSpeed));
  } else {
    digitalWrite(PIN_MOTOR_R_IN3, LOW);
    digitalWrite(PIN_MOTOR_R_IN4, LOW);
    ledcWrite(PIN_MOTOR_R_PWM, 0);
  }

  if (leftSpeed != 0 || rightSpeed != 0) {
    rt.lastMotorCmdMs = millis();
  }
}

void stopMotors() {
  digitalWrite(PIN_MOTOR_L_IN1, LOW);
  digitalWrite(PIN_MOTOR_L_IN2, LOW);
  digitalWrite(PIN_MOTOR_R_IN3, LOW);
  digitalWrite(PIN_MOTOR_R_IN4, LOW);
  ledcWrite(PIN_MOTOR_L_PWM, 0);
  ledcWrite(PIN_MOTOR_R_PWM, 0);
}

// ============================================================================
// 8. QTR-8RC SENSOR FUNCTIONS
// ============================================================================
void readLinePosition() {
  if (!rt.sensorsCalibrated) {
    qtr.read(rt.sensorValues);
    rt.linePosition = 3500;
    return;
  }

  if (cfg.whiteLineOnBlack) {
    rt.linePosition = qtr.readLineWhite(rt.sensorValues);
  } else {
    rt.linePosition = qtr.readLineBlack(rt.sensorValues);
  }

  uint8_t activeCount = 0;
  uint8_t mask = 0;
  uint8_t saturatedCount = 0;

  for (uint8_t i = 0; i < QTR_SENSOR_COUNT; i++) {
    if (rt.sensorValues[i] >= cfg.sensorThreshold) {
      activeCount++;
      mask |= (1 << i);
    }
    if (rt.sensorValues[i] == 1000 || rt.sensorValues[i] == 0) {
      saturatedCount++;
    }
  }

  rt.activeSensorCount = activeCount;
  rt.sensorBitmask     = mask;
  rt.onLine            = (activeCount >= 1 && activeCount <= 4);
  rt.onIntersection    = (activeCount >= 5);

  if (activeCount > 0) {
    rt.lastLineSeenMs = millis();
  }

  // Detect disconnected/shorted sensor array (all 8 channels pinned identically)
  static uint32_t faultStartMs = 0;
  if (saturatedCount == QTR_SENSOR_COUNT && activeCount == 0) {
    if (faultStartMs == 0) faultStartMs = millis();
    if (millis() - faultStartMs > 4000 &&
        (rt.state == STATE_DELIVERING || rt.state == STATE_RETURNING_HOME)) {
      rt.sensorFault = true;
    }
  } else {
    faultStartMs = 0;
    rt.sensorFault = false;
  }

  detectHomeStation();
}

bool detectHomeStation() {
  // Home station is a distinctive black rectangular pad (e.g. >= 7 sensors active)
  // sustained continuously for at least HOME_CONFIRM_MS to distinguish from thin crossbars.
  bool wideBlack = (rt.activeSensorCount >= cfg.homeMinActiveSensors);

  if (wideBlack) {
    if (rt.homeDetectStartMs == 0) {
      rt.homeDetectStartMs = millis();
    }
    if (millis() - rt.homeDetectStartMs >= HOME_CONFIRM_MS) {
      rt.onHomeZone = true;
      return true;
    }
  } else {
    rt.homeDetectStartMs = 0;
    rt.onHomeZone = false;
  }
  return rt.onHomeZone;
}

// ============================================================================
// 9. PID CONTROLLER
// ============================================================================
void updatePID() {
  uint32_t now = millis();
  if (now - rt.lastPidMs < cfg.pidIntervalMs) return;
  float dt = (now - rt.lastPidMs) / 1000.0f;
  rt.lastPidMs = now;

  // Center of 8 sensors (0..7000) is 3500
  float error = (float)rt.linePosition - 3500.0f;

  // Handle line loss recovery using last known line side
  if (rt.activeSensorCount == 0) {
    if (rt.lastError < -500.0f) {
      setMotorSpeed(-cfg.minSpeed, cfg.turnCorrection);
    } else if (rt.lastError > 500.0f) {
      setMotorSpeed(cfg.turnCorrection, -cfg.minSpeed);
    } else {
      setMotorSpeed(cfg.minSpeed, cfg.minSpeed);
    }
    return;
  }

  // Proportional + Anti-Windup Integral + Derivative
  rt.integralError += error * dt;
  rt.integralError = constrain(rt.integralError, -1500.0f, 1500.0f);

  float derivative = (dt > 0.0f) ? ((error - rt.lastError) / dt) : 0.0f;
  rt.lastError = error;

  float correction = (cfg.kp * error) + (cfg.ki * rt.integralError) + (cfg.kd * derivative);

  // Reduce base speed dynamically on sharp curves
  int16_t dynamicBase = cfg.baseSpeed;
  if (fabsf(error) > 2200.0f) {
    dynamicBase = max((int16_t)cfg.minSpeed, (int16_t)(cfg.baseSpeed - 30));
  }

  int16_t leftSpeed  = constrain((int16_t)(dynamicBase + correction), -cfg.maxSpeed, cfg.maxSpeed);
  int16_t rightSpeed = constrain((int16_t)(dynamicBase - correction), -cfg.maxSpeed, cfg.maxSpeed);

  setMotorSpeed(leftSpeed, rightSpeed);
}

// ============================================================================
// 10. CALIBRATION FUNCTIONS
// ============================================================================
void startCalibration(uint16_t steps) {
  stopMotors();
  qtr.resetCalibration();
  rt.sensorsCalibrated = false;
  rt.calibRunning      = true;
  rt.calibStep         = 0;
  rt.calibTotalSteps   = steps;
  updateRobotState(STATE_CALIBRATION, "Calibration started");
}

void stepCalibration() {
  if (!rt.calibRunning) return;

  static uint32_t lastCalibStepMs = 0;
  if (millis() - lastCalibStepMs < 20) return;
  lastCalibStepMs = millis();

  qtr.calibrate();
  rt.calibStep++;

  if (rt.calibStep >= rt.calibTotalSteps) {
    rt.calibRunning = false;

    bool valid = true;
    for (uint8_t i = 0; i < QTR_SENSOR_COUNT; i++) {
      if (qtr.calibrationOn.maximum[i] <= qtr.calibrationOn.minimum[i] + 150) {
        valid = false;
      }
    }

    if (valid) {
      rt.sensorsCalibrated = true;
      saveCalibrationData();
      triggerBuzzer(BUZ_CALIB_DONE);
    } else {
      rt.sensorsCalibrated = false;
      triggerBuzzer(BUZ_ERROR);
    }

    // Return to AP_CONFIG if started from web portal, else IDLE/ERROR
    if (rt.previousState == STATE_AP_CONFIG) {
      updateRobotState(STATE_AP_CONFIG, "Calibration finished");
    } else if (rt.sensorsCalibrated) {
      updateRobotState(STATE_IDLE, "Calibration valid");
    } else {
      updateRobotState(STATE_ERROR, "Calibration contrast too low");
    }
  }
}

// ============================================================================
// 11. WI-FI MANAGEMENT
// ============================================================================
void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!rt.wifiConnected) {
      rt.wifiConnected = true;
      wifiConnectInProgress = false;
      Serial.print("[WiFi] Connected to ");
      Serial.print(cfg.wifiSsid);
      Serial.print(" - IP: ");
      Serial.println(WiFi.localIP());
      triggerBuzzer(BUZ_WIFI_CONNECTED);
    }
    return;
  }

  rt.wifiConnected = false;
  rt.wsConnected   = false;

  if (wifiConnectInProgress &&
      millis() - wifiConnectStartMs >= WIFI_CONNECT_TIMEOUT_MS) {
    Serial.print("[WiFi] Could not connect to ");
    Serial.print(cfg.wifiSsid);
    Serial.println(". Starting access point mode.");
    wifiConnectInProgress = false;
    startAccessPoint();
    return;
  }

  if (!wifiConnectInProgress) {
    wifiConnectStartMs = millis();
    wifiConnectInProgress = true;
    Serial.print("[WiFi] Connecting to ");
    Serial.print(cfg.wifiSsid);
    Serial.print(" (");
    Serial.print(WIFI_CONNECT_TIMEOUT_MS / 1000);
    Serial.println(" second timeout)...");
  } else {
    if (millis() - rt.lastWifiAttemptMs < 5000) return;
    Serial.println("[WiFi] Still connecting; retrying...");
  }

  rt.lastWifiAttemptMs = millis();
  WiFi.mode(WIFI_STA);
  WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
}

// ============================================================================
// 12. AP CONFIGURATION WEBSITE
// ============================================================================
void startAccessPoint() {
  stopMotors();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);

  char apSsid[32];
  snprintf(apSsid, sizeof(apSsid), "WaiterBot-%s-Setup", cfg.robotId);
  if (!WiFi.softAP(apSsid, "12345678")) {
    Serial.println("[AP] Failed to start access point.");
    updateRobotState(STATE_ERROR, "Failed to start access point");
    return;
  }
  Serial.println("[AP] Access point mode started.");
  Serial.print("[AP] Network: ");
  Serial.println(apSsid);
  Serial.println("[AP] Password: 12345678");
  Serial.print("[AP] Configuration page: http://");
  Serial.println(WiFi.softAPIP());

  // Serve Main Responsive Dashboard
  webServer.on("/", HTTP_GET, []() {
    String html;
    html.reserve(7500);
    html += F("<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>");
    html += F("<title>WaiterBot Config</title><style>");
    html += F("body{font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0;margin:0;padding:12px}");
    html += F(".card{background:#1e293b;border-radius:10px;padding:14px;margin-bottom:14px;box-shadow:0 2px 6px #0005}");
    html += F("h2{margin:0 0 10px;font-size:1.1rem;color:#38bdf8}label{display:block;font-size:.85rem;margin-top:8px}");
    html += F("input,select,textarea{width:100%;box-sizing:border-box;padding:8px;margin-top:4px;border-radius:6px;border:1px solid #334155;background:#0f172a;color:#f8fafc}");
    html += F(".row{display:grid;grid-template-columns:1fr 1fr;gap:8px}button{background:#0284c7;color:#fff;border:none;padding:10px 14px;border-radius:6px;font-weight:600;margin-top:10px;cursor:pointer}");
    html += F(".btn-warn{background:#d97706}.btn-danger{background:#dc2626}.btn-ok{background:#16a34a}");
    html += F(".badge{display:inline-block;padding:3px 8px;border-radius:12px;background:#334155;font-size:.8rem}");
    html += F("</style></head><body>");
    html += F("<div class='card'><h2>Robot Status & Live Sensors</h2>");
    html += "<span class='badge'>ID: " + String(cfg.robotId) + "</span> ";
    html += "<span class='badge'>State: " + String(stateToString(rt.state)) + "</span> ";
    html += "<span class='badge'>Calibrated: " + String(rt.sensorsCalibrated ? "YES" : "NO") + "</span>";
    html += F("<p id='sdata' style='font-family:monospace;font-size:.85rem'>Loading sensors...</p>");
    html += F("<button class='btn-warn' onclick=\"fetch('/api/calibrate',{method:'POST'})\">Calibrate QTR-8RC (5s)</button> ");
    html += F("<button class='btn-ok' onclick=\"fetch('/api/exit_ap',{method:'POST'}).then(()=>alert('Rebooting to Normal Mode...'))\">Save & Exit AP Mode</button>");
    html += F("</div>");

    // Configuration Form
    html += F("<form class='card' method='POST' action='/save'><h2>PID & Motor Settings</h2><div class='row'>");
    html += "<div><label>Kp</label><input step='any' name='kp' value='" + String(cfg.kp, 4) + "'></div>";
    html += "<div><label>Ki</label><input step='any' name='ki' value='" + String(cfg.ki, 5) + "'></div>";
    html += "<div><label>Kd</label><input step='any' name='kd' value='" + String(cfg.kd, 4) + "'></div>";
    html += "<div><label>PID Interval (ms)</label><input type='number' name='pidMs' value='" + String(cfg.pidIntervalMs) + "'></div>";
    html += "<div><label>Base Speed (0-255)</label><input type='number' name='baseSpd' value='" + String(cfg.baseSpeed) + "'></div>";
    html += "<div><label>Max Speed (0-255)</label><input type='number' name='maxSpd' value='" + String(cfg.maxSpeed) + "'></div>";
    html += "<div><label>Min Speed (0-255)</label><input type='number' name='minSpd' value='" + String(cfg.minSpeed) + "'></div>";
    html += "<div><label>Turn Correction</label><input type='number' name='turnCor' value='" + String(cfg.turnCorrection) + "'></div>";
    html += "<div><label>Invert Left Motor</label><select name='invL'><option value='0'" + String(!cfg.invertLeftMotor ? " selected" : "") + ">No</option><option value='1'" + String(cfg.invertLeftMotor ? " selected" : "") + ">Yes</option></select></div>";
    html += "<div><label>Invert Right Motor</label><select name='invR'><option value='0'" + String(!cfg.invertRightMotor ? " selected" : "") + ">No</option><option value='1'" + String(cfg.invertRightMotor ? " selected" : "") + ">Yes</option></select></div>";
    html += F("</div><h2>Restaurant & Sensor Settings</h2><div class='row'>");
    html += "<div><label>Robot ID</label><input name='robotId' value='" + String(cfg.robotId) + "'></div>";
    html += "<div><label>Home Station ID</label><input name='homeId' value='" + String(cfg.homeStationId) + "'></div>";
    html += "<div><label>Line Polarity</label><select name='wLine'><option value='0'" + String(!cfg.whiteLineOnBlack ? " selected" : "") + ">Black Line / White Floor</option><option value='1'" + String(cfg.whiteLineOnBlack ? " selected" : "") + ">White Line / Black Floor</option></select></div>";
    html += "<div><label>Sensor Threshold (100-900)</label><input type='number' name='sThresh' value='" + String(cfg.sensorThreshold) + "'></div>";
    html += "<div><label>Line Loss Timeout (ms)</label><input type='number' name='lossMs' value='" + String(cfg.lineLossTimeoutMs) + "'></div>";
    html += "<div><label>Table Wait Time (ms)</label><input type='number' name='waitMs' value='" + String(cfg.destWaitTimeMs) + "'></div>";
    html += "<div><label>Manual Timeout (ms)</label><input type='number' name='manMs' value='" + String(cfg.manualTimeoutMs) + "'></div>";
    html += "<div><label>Buzzer Enabled</label><select name='buzEn'><option value='1'" + String(cfg.buzzerEnabled ? " selected" : "") + ">Enabled</option><option value='0'" + String(!cfg.buzzerEnabled ? " selected" : "") + ">Disabled</option></select></div>";
    html += F("</div><h2>Network & WebSocket Settings</h2><div class='row'>");
    html += "<div><label>Wi-Fi SSID</label><input name='ssid' value='" + String(cfg.wifiSsid) + "'></div>";
    html += "<div><label>Wi-Fi Password (leave blank to keep)</label><input type='password' name='pass' placeholder='********'></div>";
    html += "<div><label>WebSocket Host</label><input name='wsHost' value='" + String(cfg.wsHost) + "'></div>";
    html += "<div><label>WebSocket Port</label><input type='number' name='wsPort' value='" + String(cfg.wsPort) + "'></div>";
    html += "<div><label>WebSocket Path</label><input name='wsPath' value='" + String(cfg.wsPath) + "'></div>";
    html += "<div><label>Reconnect Interval (ms)</label><input type='number' name='wsRecMs' value='" + String(cfg.wsReconnectMs) + "'></div>";
    html += F("</div><button type='submit'>Save Configuration</button> ");
    html += F("<button type='button' class='btn-danger' onclick=\"if(confirm('Reset all settings?'))fetch('/api/reset',{method:'POST'}).then(()=>location.reload())\">Reset Defaults</button></form>");

    // Table Route Manager
    html += F("<div class='card'><h2>Table Route Mapping</h2>");
    html += F("<p style='font-size:.82rem;color:#94a3b8'>Valid steps: FORWARD, LEFT, RIGHT, INTERSECTION, STOP_AT_MARKER, RETURN_HOME</p>");
    for (uint8_t i = 0; i < cfg.tableCount; i++) {
      html += "<div style='border-top:1px solid #334155;padding:6px 0'><b>" + String(cfg.tables[i].tableId) + "</b>: ";
      for (uint8_t s = 0; s < cfg.tables[i].stepCount; s++) {
        html += String(actionToString(cfg.tables[i].steps[s])) + (s + 1 < cfg.tables[i].stepCount ? " &rarr; " : "");
      }
      html += " <button class='btn-danger' style='padding:3px 8px;margin:0 0 0 8px' onclick=\"fetch('/api/del_table?id=" + String(cfg.tables[i].tableId) + "',{method:'POST'}).then(()=>location.reload())\">Delete</button></div>";
    }
    html += F("<form method='POST' action='/api/add_table'><div class='row'>");
    html += F("<div><label>Table ID (e.g. T03)</label><input name='tid' required></div>");
    html += F("<div><label>Route Steps (comma-separated)</label><input name='steps' value='FORWARD,LEFT,STOP_AT_MARKER,RETURN_HOME' required></div>");
    html += F("</div><button type='submit'>Add / Update Table Route</button></form></div>");

    html += F("<script>setInterval(()=>{fetch('/api/status').then(r=>r.json()).then(d=>{");
    html += F("document.getElementById('sdata').innerText='Pos:'+d.pos+' | Calib:'+d.calib+'% | Sensors:['+d.s.join(',')+']';");
    html += F("})},400);</script></body></html>");
    webServer.send(200, "text/html", html);
  });

  // Save General Configuration
  webServer.on("/save", HTTP_POST, []() {
    if (webServer.hasArg("kp"))      cfg.kp = webServer.arg("kp").toFloat();
    if (webServer.hasArg("ki"))      cfg.ki = webServer.arg("ki").toFloat();
    if (webServer.hasArg("kd"))      cfg.kd = webServer.arg("kd").toFloat();
    if (webServer.hasArg("pidMs"))   cfg.pidIntervalMs = webServer.arg("pidMs").toInt();
    if (webServer.hasArg("baseSpd")) cfg.baseSpeed = webServer.arg("baseSpd").toInt();
    if (webServer.hasArg("maxSpd"))  cfg.maxSpeed = webServer.arg("maxSpd").toInt();
    if (webServer.hasArg("minSpd"))  cfg.minSpeed = webServer.arg("minSpd").toInt();
    if (webServer.hasArg("turnCor")) cfg.turnCorrection = webServer.arg("turnCor").toInt();
    if (webServer.hasArg("invL"))    cfg.invertLeftMotor = (webServer.arg("invL") == "1");
    if (webServer.hasArg("invR"))    cfg.invertRightMotor = (webServer.arg("invR") == "1");

    if (webServer.hasArg("robotId") && webServer.arg("robotId").length() > 0) {
      strlcpy(cfg.robotId, webServer.arg("robotId").c_str(), sizeof(cfg.robotId));
    }
    if (webServer.hasArg("homeId") && webServer.arg("homeId").length() > 0) {
      strlcpy(cfg.homeStationId, webServer.arg("homeId").c_str(), sizeof(cfg.homeStationId));
    }
    if (webServer.hasArg("wLine"))   cfg.whiteLineOnBlack = (webServer.arg("wLine") == "1");
    if (webServer.hasArg("sThresh")) cfg.sensorThreshold = webServer.arg("sThresh").toInt();
    if (webServer.hasArg("lossMs"))  cfg.lineLossTimeoutMs = webServer.arg("lossMs").toInt();
    if (webServer.hasArg("waitMs"))  cfg.destWaitTimeMs = webServer.arg("waitMs").toInt();
    if (webServer.hasArg("manMs"))   cfg.manualTimeoutMs = webServer.arg("manMs").toInt();
    if (webServer.hasArg("buzEn"))   cfg.buzzerEnabled = (webServer.arg("buzEn") == "1");

    if (webServer.hasArg("ssid") && webServer.arg("ssid").length() > 0) {
      strlcpy(cfg.wifiSsid, webServer.arg("ssid").c_str(), sizeof(cfg.wifiSsid));
    }
    // Only overwrite password if operator entered a new non-empty value
    if (webServer.hasArg("pass") && webServer.arg("pass").length() > 0) {
      strlcpy(cfg.wifiPass, webServer.arg("pass").c_str(), sizeof(cfg.wifiPass));
    }
    if (webServer.hasArg("wsHost"))  strlcpy(cfg.wsHost, webServer.arg("wsHost").c_str(), sizeof(cfg.wsHost));
    if (webServer.hasArg("wsPort"))  cfg.wsPort = webServer.arg("wsPort").toInt();
    if (webServer.hasArg("wsPath"))  strlcpy(cfg.wsPath, webServer.arg("wsPath").c_str(), sizeof(cfg.wsPath));
    if (webServer.hasArg("wsRecMs")) cfg.wsReconnectMs = webServer.arg("wsRecMs").toInt();

    saveConfiguration();
    webServer.sendHeader("Location", "/");
    webServer.send(303);
  });

  // Add or Update Table Route
  webServer.on("/api/add_table", HTTP_POST, []() {
    String tid = webServer.arg("tid");
    String stepsStr = webServer.arg("steps");
    tid.trim();
    if (tid.length() == 0 || stepsStr.length() == 0) {
      webServer.send(400, "text/plain", "Invalid table input");
      return;
    }

    int8_t idx = -1;
    for (uint8_t i = 0; i < cfg.tableCount; i++) {
      if (strcmp(cfg.tables[i].tableId, tid.c_str()) == 0) {
        idx = i;
        break;
      }
    }
    if (idx < 0) {
      if (cfg.tableCount >= MAX_TABLES) {
        webServer.send(400, "text/plain", "Max tables reached");
        return;
      }
      idx = cfg.tableCount++;
    }

    strlcpy(cfg.tables[idx].tableId, tid.c_str(), sizeof(cfg.tables[idx].tableId));
    cfg.tables[idx].stepCount = 0;

    int start = 0;
    while (start < (int)stepsStr.length() && cfg.tables[idx].stepCount < MAX_ROUTE_STEPS) {
      int comma = stepsStr.indexOf(',', start);
      String token = (comma == -1) ? stepsStr.substring(start) : stepsStr.substring(start, comma);
      token.trim();
      token.toUpperCase();
      RouteAction act = stringToAction(token.c_str());
      if (act != ACT_NONE) {
        cfg.tables[idx].steps[cfg.tables[idx].stepCount++] = act;
      }
      if (comma == -1) break;
      start = comma + 1;
    }

    saveConfiguration();
    webServer.sendHeader("Location", "/");
    webServer.send(303);
  });

  // Delete Table Route
  webServer.on("/api/del_table", HTTP_POST, []() {
    String tid = webServer.arg("id");
    for (uint8_t i = 0; i < cfg.tableCount; i++) {
      if (strcmp(cfg.tables[i].tableId, tid.c_str()) == 0) {
        for (uint8_t j = i; j + 1 < cfg.tableCount; j++) {
          cfg.tables[j] = cfg.tables[j + 1];
        }
        cfg.tableCount--;
        saveConfiguration();
        break;
      }
    }
    webServer.send(200, "text/plain", "OK");
  });

  // Trigger Calibration from AP Portal
  webServer.on("/api/calibrate", HTTP_POST, []() {
    startCalibration(250); // ~5 seconds at 20ms per step
    webServer.send(200, "text/plain", "Calibrating");
  });

  // Reset to Factory Defaults
  webServer.on("/api/reset", HTTP_POST, []() {
    loadDefaultConfiguration();
    saveConfiguration();
    webServer.send(200, "text/plain", "Reset");
  });

  // Exit AP Mode cleanly
  webServer.on("/api/exit_ap", HTTP_POST, []() {
    webServer.send(200, "text/plain", "Rebooting");
    delay(300);
    ESP.restart();
  });

  // Live Telemetry JSON for Web UI
  webServer.on("/api/status", HTTP_GET, []() {
    readLinePosition();
    JsonDocument doc;
    doc["pos"] = rt.linePosition;
    doc["calib"] = rt.calibRunning ? (rt.calibStep * 100 / max((uint16_t)1, rt.calibTotalSteps)) : (rt.sensorsCalibrated ? 100 : 0);
    JsonArray arr = doc["s"].to<JsonArray>();
    for (uint8_t i = 0; i < QTR_SENSOR_COUNT; i++) {
      arr.add(rt.sensorValues[i]);
    }
    String out;
    serializeJson(doc, out);
    webServer.send(200, "application/json", out);
  });

  webServer.begin();
  Serial.println("[AP] Configuration web server is ready.");
  updateRobotState(STATE_AP_CONFIG, "AP Config Portal Active");
  triggerBuzzer(BUZ_AP_MODE);
}

void handleWebConfiguration() {
  webServer.handleClient();
}

// ============================================================================
// 13. WEBSOCKET MANAGEMENT & JSON PROTOCOL
// ============================================================================
void connectWebSocket() {
  if (!rt.wifiConnected) return;
  wsClient.begin(cfg.wsHost, cfg.wsPort, cfg.wsPath);
  wsClient.onEvent(webSocketEvent);
  wsClient.setReconnectInterval(cfg.wsReconnectMs);
}

void handleWebSocket() {
  if (!rt.wifiConnected) return;
  wsClient.loop();

  // Periodic Heartbeat Status Report
  if (rt.wsConnected && (millis() - rt.lastHeartbeatMs >= 2000)) {
    rt.lastHeartbeatMs = millis();
    sendStatusJson();

    // Sync deferred completion if delivery finished while offline
    if (activeJob.completionPendingSync) {
      sendDeliveryCompleteJson(activeJob.orderId, activeJob.tableId);
      activeJob.completionPendingSync = false;
      memset(&activeJob, 0, sizeof(ActiveDelivery));
      saveActiveJobState();
    }
  }
}

void webSocketEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_DISCONNECTED:
      rt.wsConnected = false;
      // If driving manually, stop immediately on WebSocket loss
      if (rt.state == STATE_MANUAL) {
        stopMotors();
      }
      break;

    case WStype_CONNECTED: {
      rt.wsConnected = true;
      triggerBuzzer(BUZ_WS_CONNECTED);

      JsonDocument reg;
      reg["type"]     = "register";
      reg["robot_id"] = cfg.robotId;
      reg["state"]    = stateToString(rt.state);
      String msg;
      serializeJson(reg, msg);
      wsClient.sendTXT(msg);

      if (rt.state == STATE_CONNECTING) {
        if (activeJob.active) {
          updateRobotState(activeJob.returning ? STATE_RETURNING_HOME : STATE_DELIVERING, "Resuming stored job");
        } else if (detectHomeStation()) {
          updateRobotState(STATE_IDLE, "Ready at Home Station");
        } else {
          updateRobotState(STATE_ERROR, "Robot not at Home Station on boot");
        }
      }
      break;
    }

    case WStype_TEXT: {
      JsonDocument doc;
      DeserializationError err = deserializeJson(doc, payload, length);
      if (err) return;

      const char* msgType = doc["type"] | "";

      // 1. Emergency Stop Command (Highest Priority)
      if (strcmp(msgType, "emergency_stop") == 0) {
        stopMotors();
        updateRobotState(STATE_EMERGENCY_STOP, "Remote Emergency Stop");
        triggerBuzzer(BUZ_ESTOP);
        return;
      }

      // 2. Reset Error / E-Stop
      if (strcmp(msgType, "reset_error") == 0) {
        if (rt.state == STATE_ERROR || rt.state == STATE_EMERGENCY_STOP) {
          stopMotors();
          if (detectHomeStation()) {
            updateRobotState(STATE_IDLE, "Error cleared at Home");
          } else {
            updateRobotState(STATE_ERROR, "Place robot on Home Station first");
          }
        }
        return;
      }

      // 3. New Delivery Order
      if (strcmp(msgType, "delivery") == 0) {
        const char* orderId = doc["order_id"] | "";
        const char* tableId = doc["table_id"] | "";

        if (strlen(orderId) == 0 || strlen(tableId) == 0) {
          sendAckJson(orderId, false, "Missing order_id or table_id");
          return;
        }

        // Duplicate order protection
        if (strcmp(orderId, rt.lastCompletedOrderId) == 0 ||
            (activeJob.active && strcmp(orderId, activeJob.orderId) == 0)) {
          sendAckJson(orderId, false, "Duplicate order rejected");
          return;
        }

        // Availability & Home Station check
        if (rt.state != STATE_IDLE || activeJob.active) {
          sendAckJson(orderId, false, "Robot busy");
          return;
        }
        if (!detectHomeStation()) {
          sendAckJson(orderId, false, "Robot not in Home Zone");
          return;
        }

        // Route lookup
        int8_t foundIdx = -1;
        for (uint8_t i = 0; i < cfg.tableCount; i++) {
          if (strcmp(cfg.tables[i].tableId, tableId) == 0) {
            foundIdx = i;
            break;
          }
        }
        if (foundIdx < 0 || cfg.tables[foundIdx].stepCount == 0) {
          sendAckJson(orderId, false, "Unknown or empty table route");
          return;
        }

        // Accept and persist order locally before moving
        memset(&activeJob, 0, sizeof(ActiveDelivery));
        activeJob.active      = true;
        activeJob.tableIndex  = foundIdx;
        activeJob.currentStep = 0;
        activeJob.returning   = false;
        strlcpy(activeJob.orderId, orderId, sizeof(activeJob.orderId));
        strlcpy(activeJob.tableId, tableId, sizeof(activeJob.tableId));
        saveActiveJobState();

        sendAckJson(orderId, true, "Order accepted");
        triggerBuzzer(BUZ_ORDER_ACCEPTED);

        rt.subPhase       = SUB_LEAVING_HOME;
        rt.phaseStartMs   = millis();
        rt.lastLineSeenMs = millis();
        rt.integralError  = 0.0f;
        updateRobotState(STATE_DELIVERING, "Starting delivery");
        return;
      }

      // 4. Table Arrival Acknowledgement (Triggers Return Home early)
      if (strcmp(msgType, "table_ack") == 0) {
        if (rt.state == STATE_WAITING_AT_TABLE) {
          activeJob.returning   = true;
          activeJob.currentStep = 0;
          saveActiveJobState();
          rt.subPhase       = SUB_CROSSING_MARKER;
          rt.phaseStartMs   = millis();
          rt.lastLineSeenMs = millis();
          updateRobotState(STATE_RETURNING_HOME, "Table acknowledged, returning home");
        }
        return;
      }

      // 5. Explicit Manual Mode Activation / Deactivation
      if (strcmp(msgType, "manual_mode") == 0) {
        bool enable = doc["enabled"] | false;
        if (enable) {
          if (rt.state == STATE_IDLE) {
            stopMotors();
            rt.lastManualCmdMs = millis();
            updateRobotState(STATE_MANUAL, "Manual mode enabled");
          }
        } else {
          if (rt.state == STATE_MANUAL) {
            stopMotors();
            updateRobotState(STATE_IDLE, "Manual mode exited");
          }
        }
        return;
      }

      // 6. Manual Motion Command (Only honored when STATE_MANUAL is active)
      if (strcmp(msgType, "manual") == 0) {
        if (rt.state != STATE_MANUAL) return;

        const char* cmd = doc["command"] | "stop";
        int16_t spd = constrain((int16_t)(doc["speed"] | cfg.baseSpeed), 0, 255);
        rt.lastManualCmdMs = millis();

        if (strcmp(cmd, "forward") == 0) {
          setMotorSpeed(spd, spd);
        } else if (strcmp(cmd, "backward") == 0) {
          setMotorSpeed(-spd, -spd);
        } else if (strcmp(cmd, "left") == 0) {
          setMotorSpeed(-spd, spd);
        } else if (strcmp(cmd, "right") == 0) {
          setMotorSpeed(spd, -spd);
        } else {
          stopMotors();
        }
        return;
      }
      break;
    }

    default:
      break;
  }
}

void sendStatusJson() {
  if (!rt.wsConnected) return;
  JsonDocument doc;
  doc["type"]          = "robot_status";
  doc["robot_id"]      = cfg.robotId;
  doc["state"]         = stateToString(rt.state);
  if (activeJob.active) {
    doc["current_table"] = activeJob.tableId;
    doc["order_id"]      = activeJob.orderId;
  } else {
    doc["current_table"] = nullptr;
  }
  String out;
  serializeJson(doc, out);
  wsClient.sendTXT(out);
}

void sendAckJson(const char* orderId, bool accepted, const char* msg) {
  if (!rt.wsConnected) return;
  JsonDocument doc;
  doc["type"]     = "order_ack";
  doc["robot_id"] = cfg.robotId;
  doc["order_id"] = orderId;
  doc["accepted"] = accepted;
  doc["message"]  = msg;
  String out;
  serializeJson(doc, out);
  wsClient.sendTXT(out);
}

void sendDeliveryCompleteJson(const char* orderId, const char* tableId) {
  if (!rt.wsConnected) return;
  JsonDocument doc;
  doc["type"]     = "delivery_complete";
  doc["robot_id"] = cfg.robotId;
  doc["order_id"] = orderId;
  doc["table_id"] = tableId;
  String out;
  serializeJson(doc, out);
  wsClient.sendTXT(out);
}

// ============================================================================
// 14. TABLE AND ROUTE MANAGEMENT HELPERS
// ============================================================================
const char* actionToString(RouteAction a) {
  switch (a) {
    case ACT_FORWARD:        return "FORWARD";
    case ACT_LEFT:           return "LEFT";
    case ACT_RIGHT:          return "RIGHT";
    case ACT_INTERSECTION:   return "INTERSECTION";
    case ACT_STOP_AT_MARKER: return "STOP_AT_MARKER";
    case ACT_RETURN_HOME:    return "RETURN_HOME";
    default:                 return "NONE";
  }
}

RouteAction stringToAction(const char* str) {
  if (strcmp(str, "FORWARD") == 0)        return ACT_FORWARD;
  if (strcmp(str, "LEFT") == 0)           return ACT_LEFT;
  if (strcmp(str, "RIGHT") == 0)          return ACT_RIGHT;
  if (strcmp(str, "INTERSECTION") == 0)   return ACT_INTERSECTION;
  if (strcmp(str, "STOP_AT_MARKER") == 0) return ACT_STOP_AT_MARKER;
  if (strcmp(str, "RETURN_HOME") == 0)    return ACT_RETURN_HOME;
  return ACT_NONE;
}

// ============================================================================
// 15. MANUAL CONTROL
// ============================================================================
void handleManualControl() {
  // Watchdog timeout: stop motors if manual commands stop arriving
  if (millis() - rt.lastManualCmdMs > cfg.manualTimeoutMs) {
    stopMotors();
  }
}

// ============================================================================
// 16. AUTONOMOUS DELIVERY & ROUTE EXECUTION
// ============================================================================
void executeRoute() {
  if (!activeJob.active || activeJob.tableIndex < 0 || activeJob.tableIndex >= cfg.tableCount) {
    stopMotors();
    updateRobotState(STATE_ERROR, "Invalid active route");
    return;
  }

  TableRoute& route = cfg.tables[activeJob.tableIndex];

  // Phase A: Exit the black rectangular Home Zone onto the outgoing guide line
  if (rt.subPhase == SUB_LEAVING_HOME) {
    setMotorSpeed(cfg.baseSpeed, cfg.baseSpeed);
    if (!rt.onHomeZone && rt.onLine && (millis() - rt.phaseStartMs > 300)) {
      rt.subPhase     = SUB_FOLLOWING_LINE;
      rt.phaseStartMs = millis();
    } else if (millis() - rt.phaseStartMs > 3000) {
      stopMotors();
      updateRobotState(STATE_ERROR, "Failed to exit Home Zone");
    }
    return;
  }

  // Phase B: Returning Home along line until Home Marker is verified
  if (activeJob.returning) {
    if (rt.subPhase == SUB_CROSSING_MARKER) {
      // Spin 180 degrees to face back along the return line
      setMotorSpeed(cfg.turnCorrection, -cfg.turnCorrection);
      if (millis() - rt.phaseStartMs > 450 && rt.onLine) {
        rt.subPhase     = SUB_FOLLOWING_LINE;
        rt.phaseStartMs = millis();
      }
      return;
    }

    if (detectHomeStation()) {
      stopMotors();
      strlcpy(rt.lastCompletedOrderId, activeJob.orderId, sizeof(rt.lastCompletedOrderId));
      activeJob.active = false;

      if (rt.wsConnected) {
        sendDeliveryCompleteJson(activeJob.orderId, activeJob.tableId);
        memset(&activeJob, 0, sizeof(ActiveDelivery));
      } else {
        activeJob.completionPendingSync = true;
      }
      saveActiveJobState();

      triggerBuzzer(BUZ_DELIVERY_DONE);
      updateRobotState(STATE_IDLE, "Delivery complete, arrived at Home");
      return;
    }

    updatePID();
    return;
  }

  // Phase C: Outbound Navigation following configured Route Steps
  if (activeJob.currentStep >= route.stepCount) {
    stopMotors();
    updateRobotState(STATE_ERROR, "Route ended without STOP_AT_MARKER");
    return;
  }

  RouteAction currentAct = route.steps[activeJob.currentStep];

  if (rt.subPhase == SUB_EXECUTING_TURN) {
    int16_t lSpd = (currentAct == ACT_LEFT) ? -cfg.turnCorrection : cfg.turnCorrection;
    int16_t rSpd = (currentAct == ACT_LEFT) ? cfg.turnCorrection : -cfg.turnCorrection;
    setMotorSpeed(lSpd, rSpd);

    // Clear center line first (220ms), then lock onto new branch line
    if (millis() - rt.phaseStartMs > 220 && rt.onLine && abs((int)rt.linePosition - 3500) < 1200) {
      activeJob.currentStep++;
      saveActiveJobState();
      rt.subPhase      = SUB_FOLLOWING_LINE;
      rt.integralError = 0.0f;
      rt.phaseStartMs  = millis();
    } else if (millis() - rt.phaseStartMs > 2500) {
      stopMotors();
      updateRobotState(STATE_ERROR, "Turn timeout - line not found");
    }
    return;
  }

  if (rt.subPhase == SUB_CROSSING_MARKER) {
    setMotorSpeed(cfg.baseSpeed, cfg.baseSpeed);
    if (!rt.onIntersection && (millis() - rt.phaseStartMs > 180)) {
      activeJob.currentStep++;
      saveActiveJobState();
      rt.subPhase     = SUB_FOLLOWING_LINE;
      rt.phaseStartMs = millis();
    }
    return;
  }

  // Standard line following until an intersection/marker is encountered
  if (rt.onIntersection) {
    if (currentAct == ACT_STOP_AT_MARKER) {
      stopMotors();
      rt.waitStartMs = millis();
      triggerBuzzer(BUZ_DEST_ARRIVED);
      updateRobotState(STATE_WAITING_AT_TABLE, "Arrived at destination table");
      return;
    } else if (currentAct == ACT_LEFT || currentAct == ACT_RIGHT) {
      rt.subPhase     = SUB_EXECUTING_TURN;
      rt.phaseStartMs = millis();
      return;
    } else if (currentAct == ACT_FORWARD || currentAct == ACT_INTERSECTION) {
      rt.subPhase     = SUB_CROSSING_MARKER;
      rt.phaseStartMs = millis();
      return;
    }
  }

  updatePID();
}

void handleDelivery() {
  readLinePosition();

  if (rt.state == STATE_DELIVERING || rt.state == STATE_RETURNING_HOME) {
    executeRoute();
  } else if (rt.state == STATE_WAITING_AT_TABLE) {
    stopMotors();
    if (millis() - rt.waitStartMs >= cfg.destWaitTimeMs) {
      activeJob.returning   = true;
      activeJob.currentStep = 0;
      saveActiveJobState();
      rt.subPhase       = SUB_CROSSING_MARKER;
      rt.phaseStartMs   = millis();
      rt.lastLineSeenMs = millis();
      updateRobotState(STATE_RETURNING_HOME, "Wait timeout elapsed, returning home");
    }
  }
}

// ============================================================================
// 17. BUZZER MANAGEMENT (NON-BLOCKING PATTERN ENGINE)
// ============================================================================
void triggerBuzzer(BuzzerPattern pattern) {
  if (!cfg.buzzerEnabled) {
    digitalWrite(PIN_BUZZER, LOW);
    currentBuzPattern = BUZ_OFF;
    return;
  }
  currentBuzPattern = pattern;
  buzStepIndex      = 0;
  buzStepStartMs    = millis();
  buzPinState       = true;
  digitalWrite(PIN_BUZZER, HIGH);
}

void updateBuzzer() {
  if (!cfg.buzzerEnabled || currentBuzPattern == BUZ_OFF) {
    digitalWrite(PIN_BUZZER, LOW);
    return;
  }

  // Pattern durations in ms: alternating ON, OFF, ON, OFF... (0 terminates)
  static const uint16_t PAT_STARTUP[]     = {100, 80, 100, 0};
  static const uint16_t PAT_AP[]          = {60, 60, 60, 60, 180, 0};
  static const uint16_t PAT_WIFI[]        = {80, 0};
  static const uint16_t PAT_WS[]          = {80, 60, 150, 0};
  static const uint16_t PAT_CALIB[]       = {120, 80, 120, 80, 240, 0};
  static const uint16_t PAT_ACCEPT[]      = {150, 0};
  static const uint16_t PAT_ARRIVED[]     = {250, 150, 250, 0};
  static const uint16_t PAT_DONE[]        = {100, 70, 100, 70, 300, 0};
  static const uint16_t PAT_LINE_LOSS[]   = {120, 120, 120, 0};
  static const uint16_t PAT_ERROR[]       = {400, 200, 400, 0};
  static const uint16_t PAT_ESTOP[]       = {600, 150, 600, 150, 600, 0};

  const uint16_t* seq = nullptr;
  switch (currentBuzPattern) {
    case BUZ_STARTUP:        seq = PAT_STARTUP;   break;
    case BUZ_AP_MODE:        seq = PAT_AP;        break;
    case BUZ_WIFI_CONNECTED: seq = PAT_WIFI;      break;
    case BUZ_WS_CONNECTED:   seq = PAT_WS;        break;
    case BUZ_CALIB_DONE:     seq = PAT_CALIB;     break;
    case BUZ_ORDER_ACCEPTED: seq = PAT_ACCEPT;    break;
    case BUZ_DEST_ARRIVED:   seq = PAT_ARRIVED;   break;
    case BUZ_DELIVERY_DONE:  seq = PAT_DONE;      break;
    case BUZ_LINE_LOSS:      seq = PAT_LINE_LOSS; break;
    case BUZ_ERROR:          seq = PAT_ERROR;     break;
    case BUZ_ESTOP:          seq = PAT_ESTOP;     break;
    default:                 currentBuzPattern = BUZ_OFF; return;
  }

  uint16_t duration = seq[buzStepIndex];
  if (duration == 0) {
    digitalWrite(PIN_BUZZER, LOW);
    currentBuzPattern = BUZ_OFF;
    return;
  }

  if (millis() - buzStepStartMs >= duration) {
    buzStepStartMs = millis();
    buzStepIndex++;
    if (seq[buzStepIndex] == 0) {
      digitalWrite(PIN_BUZZER, LOW);
      currentBuzPattern = BUZ_OFF;
    } else {
      buzPinState = !buzPinState;
      digitalWrite(PIN_BUZZER, buzPinState ? HIGH : LOW);
    }
  }
}

// ============================================================================
// 18. SAFETY, BUTTON HANDLING & STATE MACHINE
// ============================================================================
void initializeHardware() {
  // Immediately drive motor outputs LOW before PWM attachment
  pinMode(PIN_MOTOR_L_IN1, OUTPUT);
  pinMode(PIN_MOTOR_L_IN2, OUTPUT);
  pinMode(PIN_MOTOR_R_IN3, OUTPUT);
  pinMode(PIN_MOTOR_R_IN4, OUTPUT);
  digitalWrite(PIN_MOTOR_L_IN1, LOW);
  digitalWrite(PIN_MOTOR_L_IN2, LOW);
  digitalWrite(PIN_MOTOR_R_IN3, LOW);
  digitalWrite(PIN_MOTOR_R_IN4, LOW);

  // Attach LEDC PWM channels (ESP32 Arduino Core 3.x API)
  ledcAttach(PIN_MOTOR_L_PWM, PWM_FREQ_HZ, PWM_RES_BITS);
  ledcAttach(PIN_MOTOR_R_PWM, PWM_FREQ_HZ, PWM_RES_BITS);
  stopMotors();

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  pinMode(PIN_MODE_BUTTON, INPUT_PULLUP);

  // Configure QTR-8RC Reflectance Array
  qtr.setTypeRC();
  qtr.setSensorPins(QTR_PINS, QTR_SENSOR_COUNT);
  qtr.setEmitterPin(PIN_QTR_EMITTER);
  qtr.setTimeout(QTR_TIMEOUT_US);
  qtr.emittersOn();
}

void handleBootSelection() {
  uint32_t pressStart = millis();
  bool enterApMode = false;

  // Check if tactile button is held LOW during boot window
  while (digitalRead(PIN_MODE_BUTTON) == LOW) {
    if (millis() - pressStart >= AP_HOLD_TIME_MS) {
      enterApMode = true;
      break;
    }
    delay(10);
  }

  if (enterApMode) {
    startAccessPoint();
  } else {
    if (!rt.sensorsCalibrated) {
      connectWiFi();
      updateRobotState(STATE_ERROR, "QTR sensors uncalibrated - hold button at boot for AP");
      triggerBuzzer(BUZ_ERROR);
      return;
    }
    updateRobotState(STATE_CONNECTING, "Connecting to Wi-Fi & Server");
    connectWiFi();
    connectWebSocket();
  }
}

void handleButton() {
  bool raw = digitalRead(PIN_MODE_BUTTON);
  if (raw != btnLastRawState) {
    btnLastDebounceMs = millis();
    btnLastRawState   = raw;
  }

  if ((millis() - btnLastDebounceMs) > DEBOUNCE_MS) {
    if (raw != btnStableState) {
      btnStableState = raw;
      // Active-LOW button press in normal mode triggers local Emergency Stop / Reset
      if (btnStableState == LOW && rt.state != STATE_AP_CONFIG && rt.state != STATE_BOOT) {
        if (rt.state == STATE_EMERGENCY_STOP || rt.state == STATE_ERROR) {
          readLinePosition();
          if (detectHomeStation() && rt.sensorsCalibrated) {
            updateRobotState(STATE_IDLE, "Local button reset at Home");
          }
        } else {
          stopMotors();
          updateRobotState(STATE_EMERGENCY_STOP, "Local Emergency Stop button pressed");
          triggerBuzzer(BUZ_ESTOP);
        }
      }
    }
  }
}

void handleSafety() {
  // 1. Line-loss timeout protection during autonomous navigation
  if (rt.state == STATE_DELIVERING || rt.state == STATE_RETURNING_HOME) {
    if (rt.sensorFault) {
      stopMotors();
      updateRobotState(STATE_ERROR, "QTR-8RC sensor array fault");
      triggerBuzzer(BUZ_ERROR);
      return;
    }
    if (millis() - rt.lastLineSeenMs > cfg.lineLossTimeoutMs) {
      stopMotors();
      updateRobotState(STATE_ERROR, "Line lost timeout");
      triggerBuzzer(BUZ_LINE_LOSS);
      return;
    }
  }

  // 2. Hard safety lock: enforce 0 PWM in non-moving states
  if (rt.state == STATE_IDLE ||
      rt.state == STATE_ERROR ||
      rt.state == STATE_EMERGENCY_STOP ||
      rt.state == STATE_WAITING_AT_TABLE) {
    stopMotors();
  }
}

void updateRobotState(RobotState newState, const char* reason) {
  if (rt.state == newState) return;
  rt.previousState = rt.state;
  rt.state         = newState;

  if (reason != nullptr) {
    strlcpy(rt.errorMessage, reason, sizeof(rt.errorMessage));
  } else {
    rt.errorMessage[0] = '\0';
  }

  if (newState == STATE_ERROR || newState == STATE_EMERGENCY_STOP || newState == STATE_IDLE) {
    stopMotors();
  }

  sendStatusJson();
}

const char* stateToString(RobotState s) {
  switch (s) {
    case STATE_BOOT:             return "boot";
    case STATE_AP_CONFIG:        return "ap_config";
    case STATE_CALIBRATION:      return "calibration";
    case STATE_MAPPING:          return "mapping";
    case STATE_IDLE:             return "idle";
    case STATE_CONNECTING:       return "connecting";
    case STATE_MANUAL:           return "manual";
    case STATE_DELIVERING:       return "delivering";
    case STATE_WAITING_AT_TABLE: return "waiting_at_table";
    case STATE_RETURNING_HOME:   return "returning_home";
    case STATE_ERROR:            return "error";
    case STATE_EMERGENCY_STOP:   return "emergency_stop";
    default:                     return "unknown";
  }
}

void handleCurrentMode() {
  switch (rt.state) {
    case STATE_AP_CONFIG:
      handleWebConfiguration();
      break;

    case STATE_CALIBRATION:
      if (rt.previousState == STATE_AP_CONFIG) {
        handleWebConfiguration();
      }
      stepCalibration();
      break;

    case STATE_CONNECTING:
      connectWiFi();
      if (rt.wifiConnected && !rt.wsConnected) {
        static bool wsInit = false;
        if (!wsInit) {
          connectWebSocket();
          wsInit = true;
        }
      }
      handleWebSocket();
      break;

    case STATE_IDLE:
      connectWiFi();
      handleWebSocket();
      readLinePosition();
      break;

    case STATE_MANUAL:
      connectWiFi();
      handleWebSocket();
      handleManualControl();
      break;

    case STATE_DELIVERING:
    case STATE_WAITING_AT_TABLE:
    case STATE_RETURNING_HOME:
      connectWiFi();
      handleWebSocket();
      handleDelivery();
      break;

    case STATE_ERROR:
    case STATE_EMERGENCY_STOP:
      connectWiFi();
      handleWebSocket();
      break;

    default:
      break;
  }
}

// ============================================================================
// 19. SETUP()
// ============================================================================
void setup() {
  Serial.begin(115200);
  memset(&rt, 0, sizeof(RuntimeStatus));
  rt.state = STATE_BOOT;

  initializeHardware();
  loadConfiguration();
  loadCalibrationData();
  loadActiveJobState();

  triggerBuzzer(BUZ_STARTUP);
  handleBootSelection();
}

// ============================================================================
// 20. LOOP()
// ============================================================================
void loop() {
  handleButton();
  handleCurrentMode();
  handleSafety();
  updateBuzzer();
}