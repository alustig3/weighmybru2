#include "WebServer.h"
#include "Scale.h"
#include "WiFiManager.h"
#include <esp_wifi.h>
#include "FlowRate.h"
#include "Calibration.h"
#include "BluetoothScale.h"
#include "TouchSensor.h"
#include "Display.h"
#include "PowerManager.h"
#include "BatteryMonitor.h"
#include "BoardConfig.h"
#include "Version.h"
#include "SmbComms.h"

// Board-specific pin configuration
uint8_t dataPin = HX711_DATA_PIN;     // HX711 Data pin
uint8_t clockPin = HX711_CLOCK_PIN;   // HX711 Clock pin  
uint8_t touchPin = TOUCH_TARE_PIN;    // Touch sensor for tare
uint8_t sleepTouchPin = TOUCH_SLEEP_PIN;  // Touch sensor for sleep functionality
uint8_t batteryPin = BATTERY_PIN;     // Battery voltage monitoring
uint8_t sdaPin = I2C_SDA_PIN;         // I2C Data pin for display
uint8_t sclPin = I2C_SCL_PIN;         // I2C Clock pin for display
// This XIAO's load cell produces decreasing counts as weight is added.
// A saved calibration from a known mass still takes precedence.
#ifdef BOARD_TYPE_XIAO
float calibrationFactor = -4195.712891f;
#else
float calibrationFactor = 4195.712891f;
#endif
Scale scale(dataPin, clockPin, calibrationFactor);
FlowRate flowRate;
BluetoothScale bluetoothScale;
TouchSensor touchSensor(touchPin, &scale);
Display oledDisplay(sdaPin, sclPin, &scale, &flowRate);
PowerManager powerManager(sleepTouchPin, &oledDisplay);
BatteryMonitor batteryMonitor(batteryPin);
SmbComms smbComms;

static void checkBattery() {
  if (!batteryMonitor.shouldSleep()) return;
  float voltage = batteryMonitor.getBatteryVoltage();
  Serial.printf("Battery low (%.2fV), entering sleep\n", voltage);
  if (oledDisplay.isConnected()) {
    oledDisplay.setIdleDimmed(false);
    oledDisplay.showBatteryLowMessage(voltage, 3000);
    delay(3000);
  }
  powerManager.enterDeepSleep(false);
}

void setup() {
#if defined(BOARD_TYPE_XIAO) && ARDUINO_USB_MODE
  Serial.setTxBufferSize(1024);
#endif
  Serial.begin(115200);
  powerManager.begin();
  
  // Set CPU frequency explicitly for power optimization
  setCpuFrequencyMhz(80);
  Serial.printf("CPU frequency set to: %dMHz for power optimization\n", getCpuFrequencyMhz());
  
  // Version and board identification
  Serial.println("=================================");
  Serial.printf("WeighMyBru² v%s\n", WEIGHMYBRU_VERSION_STRING);
  Serial.printf("Board: %s\n", WEIGHMYBRU_BOARD_NAME);
  Serial.printf("Build: %s %s\n", WEIGHMYBRU_BUILD_DATE, WEIGHMYBRU_BUILD_TIME);
  Serial.printf("Full Version: %s\n", WEIGHMYBRU_FULL_VERSION);
  Serial.printf("Flash Size: %dMB\n", FLASH_SIZE_MB);
  Serial.printf("CPU Frequency: %dMHz (Power Optimized)\n", getCpuFrequencyMhz());
  Serial.println("=================================");
  
  Serial.printf("Wake cause: %d\n", esp_sleep_get_wakeup_cause());
  // Check the cell before starting either radio or initializing the scale.
  batteryMonitor.begin();
  oledDisplay.begin();
  checkBattery();

  // Link scale and flow rate for tare operation coordination
  scale.setFlowRatePtr(&flowRate);
  
  // Use the same tare polarity at boot and during normal operation.
  touchSensor.begin();
  if (touchSensor.isTouched()) {
    Serial.println("FACTORY RESET: Tare held during boot - clearing WiFi credentials");
    clearWiFiCredentials();
    delay(1000);
  }
  
  // Keep BLE available independently of WiFi, including on a headless XIAO.
  bluetoothScale.setActivityCallback([]() { powerManager.notifyActivity(); });
  bluetoothScale.setDisplay(&oledDisplay);
  bluetoothScale.begin();
  oledDisplay.setBluetoothScale(&bluetoothScale);
  oledDisplay.setPowerManager(&powerManager);
  oledDisplay.setBatteryMonitor(&batteryMonitor);

  // Initialize scale with error handling - don't block web server if HX711 fails
  Serial.println("Initializing scale...");
  if (!scale.begin()) {
    Serial.println("WARNING: Scale (HX711) initialization failed!");
    Serial.println("Scale readings unavailable. Bluetooth and WiFi controls remain available.");
    Serial.println("Check HX711 wiring and connections.");
  } else {
    Serial.println("Scale initialized successfully");
    // Now that scale is ready, set the reference in BluetoothScale
    bluetoothScale.setScale(&scale);
  }
  
  touchSensor.setDisplay(&oledDisplay);
  touchSensor.setFlowRate(&flowRate);

  // A bare XIAO has no wake button. Keep its USB console reachable on the
  // bench. Explicit auto-sleep preferences always take precedence.
  bool defaultAutoSleep = false;
#ifdef BOARD_TYPE_XIAO
  defaultAutoSleep = scale.isHX711Connected() || oledDisplay.isConnected() || batteryMonitor.hasDivider();
#endif
  powerManager.loadAutoSleepSettings(defaultAutoSleep);
  setupWiFi([]() {
    smbComms.begin();
    setupWebServer(scale, flowRate, bluetoothScale, oledDisplay, batteryMonitor, smbComms, powerManager);
  }, []() {
    stopWebServer();
    smbComms.end();
  });
  powerManager.setBeforeSleepCallback([]() {
    stopWiFi();
    bluetoothScale.end();
  });

  // Wire timer start/stop events to StopMyBru relay
  powerManager.setRelayOnCallback( [](){ smbComms.sendRelayOn();  });
  powerManager.setRelayOffCallback([](){ smbComms.sendRelayOff(); });

  oledDisplay.showIPAddresses();
  Serial.printf("Ready at %lu ms. WiFi mode: %d, CPU: %u MHz\n",
                millis(), WiFi.getMode(), getCpuFrequencyMhz());
}

#ifdef BOARD_TYPE_XIAO
// The configurator renews this short lease with its periodic status read.
// A closed tab or unplugged cable stops streaming without a stop command.
static bool streaming = false;
static uint32_t lastStreamRequest = 0;

static void streamWeight(float grams) {
  if (!streaming) return;
  if (millis() - lastStreamRequest >= 8000) {
    streaming = false;
    return;
  }
  static uint32_t sent = 0;
  const uint32_t sample = scale.lastSampleTime();
  if (sample == sent || !scale.hasRecentHX711Reading()) return;
  sent = sample;
  // One short frame per new HX711 sample. Never queue a backlog.
  if (Serial.availableForWrite() >= 48) {
    Serial.printf("\n~%lu,%.2f;\n", (unsigned long)sample, grams);
  }
}

// USB requests use @<sequence>:<command> and one matching reply line.
static String configRequest(const char *request) {
  if (!isdigit(request[1])) return "#0:Invalid request";
  char *end;
  const unsigned long id = strtoul(request + 1, &end, 10);
  if (*end != ':' || id > 999) return "#0:Invalid request";
  const String prefix = "#" + String(id) + ":";
  const char *cmd = end + 1;
  powerManager.notifyActivity();
  if (!strcmp(cmd, "live")) {
    streaming = true;
    lastStreamRequest = millis();
  } else if (strcmp(cmd, "read")) {
    unsigned a, b, c, d;
    char extra;
    if (!strncmp(cmd, "start", 5)) {
      const unsigned long tenths = strtoul(cmd + 5, &end, 10);
      if (*end || tenths < 1 || tenths > 10000) return prefix + "Use 0.1 to 1000 g.";
      if (!powerManager.saveTimerThreshold(tenths)) return prefix + "Could not save timer setting.";
    } else if (*cmd == 's' && sscanf(cmd, "s%u,%u,%u%c", &a, &b, &c, &extra) == 3 &&
        a <= 1 && b >= 10 && b <= 86400 && c <= 1000) {
      powerManager.setAutoSleepEnabled(a);
      powerManager.setAutoSleepTime(b);
      powerManager.setAutoSleepDrift(c / 10.0f);
      powerManager.saveAutoSleepSettings();
    } else if (*cmd == 'f' && sscanf(cmd, "f%u,%u,%u,%u%c", &a, &b, &c, &d, &extra) == 4 &&
               a >= 5 && a <= 100 && b >= 500 && b <= 10000 &&
               c >= 1 && c <= 10 && d >= 1 && d <= 10) {
      scale.setBrewingThreshold(a / 100.0f);
      scale.setStabilityTimeout(b);
      scale.setMedianSamples(c);
      scale.setAverageSamples(d);
    } else if (!strcmp(cmd, "tare") || *cmd == 'c') {
      if (!scale.hasRecentHX711Reading()) return prefix + "No recent load cell reading.";
      if (*cmd == 't') {
        oledDisplay.tareFromPage(20);
      } else {
        float grams = strtof(cmd + 1, &end);
        if (*end || !isfinite(grams) || grams < 1 || grams > 10000)
          return prefix + "Invalid reference mass.";
        const long raw = scale.getRawValue();
        if (!raw) return prefix + "Check the reference mass.";
        scale.set_scale(raw / grams);
      }
    } else if (*cmd == 'v' && batteryMonitor.hasDivider()) {
      float volts = strtof(cmd + 1, &end);
      if (*end || !isfinite(volts) || volts < 2.5 || volts > 4.5)
        return prefix + "Invalid voltage.";
      batteryMonitor.calibrateVoltage(volts);
    } else {
      return prefix + "Invalid setting.";
    }
  }
  char json[384];
  snprintf(json, sizeof(json),
    "{\"stream\":1,\"weight\":%.2f,\"factor\":%.6f,\"volts\":%.3f,\"percent\":%d,\"ready\":%d,"
    "\"sleep\":%d,\"seconds\":%d,\"drift\":%.1f,\"threshold\":%.2f,\"timeout\":%lu,"
    "\"timerStart\":%.1f,\"median\":%d,\"average\":%d,\"wifi\":%d}",
    scale.getCurrentWeight(), scale.getCalibrationFactor(),
    batteryMonitor.hasDivider() ? batteryMonitor.getBatteryVoltage() : 0.0f,
    batteryMonitor.hasDivider() ? batteryMonitor.getBatteryPercentage() : -1,
    scale.hasRecentHX711Reading(), powerManager.getAutoSleepEnabled(),
    powerManager.getAutoSleepTime(), powerManager.getAutoSleepDrift(),
    scale.getBrewingThreshold(), scale.getStabilityTimeout(), powerManager.timerThreshold(), scale.getMedianSamples(),
    scale.getAverageSamples(), WiFi.getMode());
  return prefix + json;
}

static void handleSetupCommand(char *line) {
  if (*line == '@') {
    // Keep the terminator in the same USB write as the response. A leading
    // newline separates it from any truncated previous frame or log output.
    String frame = "\n" + configRequest(line) + "\n";
    Serial.write(reinterpret_cast<const uint8_t*>(frame.c_str()), frame.length());
    return;
  }
  powerManager.notifyActivity();
  if (!strcmp(line, "wifi on")) {
    enableWiFi();
  } else if (!strcmp(line, "wifi off")) {
    disableWiFi();
  } else if (!strcmp(line, "wifi scan")) {
    if (WiFi.getMode() != WIFI_AP || WiFi.softAPgetStationNum()) {
      Serial.println("ERR scan requires AP mode with no clients");
      return;
    }
    // Compare reception with a nearby device without logging network names.
    const int count = WiFi.scanNetworks(false, true, true, 250);
    int strongest = -127;
    for (int i = 0; i < count; ++i) {
      if (WiFi.RSSI(i) > strongest) strongest = WiFi.RSSI(i);
    }
    WiFi.scanDelete();
    WiFi.mode(WIFI_AP);
    if (count < 0) Serial.println("ERR scan failed");
    else if (!count) Serial.println("OK no networks detected");
    else Serial.printf("OK networks=%d strongest=%d dBm\n", count, strongest);
    return;
  } else if (!strncmp(line, "wifi channel ", 13)) {
    const char *value = line + 13;
    if (strcmp(value, "1") && strcmp(value, "6") && strcmp(value, "11")) {
      Serial.println("ERR choose 1, 6 or 11");
      return;
    }
    if (WiFi.getMode() != WIFI_AP || WiFi.softAPgetStationNum()) {
      Serial.println("ERR channel change requires AP mode with no clients");
      return;
    }
    if (esp_wifi_set_channel(atoi(value), WIFI_SECOND_CHAN_NONE) != ESP_OK) {
      Serial.println("ERR channel change failed");
      return;
    }
    Serial.printf("OK AP channel=%d\n", WiFi.channel());
    return;
  } else if (!strncmp(line, "join ", 5)) {
    // A tab separates SSID and passphrase so spaces are preserved.
    char *ssid = line + 5;
    char *password = strchr(ssid, '\t');
    if (password) *password++ = 0;
    if (!password || !*ssid || strlen(ssid) > 32 || strlen(password) > 63 ||
        (*password && strlen(password) < 8)) {
      Serial.println("ERR invalid Wi-Fi credentials");
      return;
    }
    enableWiFi();
    if (!attemptSTAConnection(ssid, password)) {
      switchToAPMode();
      Serial.println("ERR connection failed, credentials unchanged");
      return;
    }
    saveWiFiCredentials(ssid, password);
  } else if (!strcmp(line, "tare") || !strncmp(line, "calibrate ", 10)) {
    if (!scale.isHX711Connected()) {
      Serial.println("ERR no load cell");
      return;
    }
    if (!strcmp(line, "tare")) {
      oledDisplay.tareFromPage(20);
      Serial.println("OK tared");
      return;
    }
    char *end;
    float grams = strtof(line + 10, &end);
    if (*end || !isfinite(grams) || grams <= 0) {
      Serial.println("ERR expected positive grams");
      return;
    }
    float factor = scale.getRawValue() / grams;
    if (!isfinite(factor) || !factor) {
      Serial.println("ERR invalid reading");
      return;
    }
    scale.set_scale(factor);
  } else if (strcmp(line, "status")) {
    Serial.println("Commands: status, wifi on, wifi off, wifi scan, wifi channel <1|6|11>, tare, calibrate <grams>, join <ssid><TAB><password>");
    return;
  }
  const auto mode = WiFi.getMode();
  Serial.printf("OK WiFi=%s IP=%s weight=%.2fg factor=%.6f\n",
                mode == WIFI_OFF ? "off" : (mode & WIFI_AP) ? "AP" : "station",
                (mode == WIFI_OFF ? String("-") : (mode & WIFI_AP) ?
                 WiFi.softAPIP().toString() : WiFi.localIP().toString()).c_str(),
                scale.getCurrentWeight(), scale.getCalibrationFactor());
}

static void pollSetupConsole() {
  static char line[112];
  static size_t used = 0;
  static bool invalid = false;
  for (int i = 0; i < 64 && Serial.available(); ++i) {
    int c = Serial.read();
    if (c < 0) break;
    if (c == '\r' || c == '\n') {
      if (invalid) Serial.println("ERR invalid command");
      else if (used) handleSetupCommand(line);
      memset(line, 0, sizeof(line));
      used = 0;
      invalid = false;
    } else if (!c || used == sizeof(line) - 1) {
      invalid = true;
    } else {
      line[used++] = c;
    }
  }
}
#endif

void loop() {
#ifdef BOARD_TYPE_XIAO
  pollSetupConsole();
  const bool liveUSB = streaming;
#else
  const bool liveUSB = false;
#endif
  serviceWebTare(oledDisplay);
  static unsigned long lastWeightUpdate = 0;
  static unsigned long lastDisplayUpdate = 0;

  // During a USB session check DOUT every loop. Only a fresh conversion
  // produces a frame. Keep the normal cadence for flow and relay traffic.
  const bool updateDue = millis() - lastWeightUpdate >= 50;
  if (liveUSB || updateDue) {
    const float sample = scale.getWeight();
#ifdef BOARD_TYPE_XIAO
    if (liveUSB) streamWeight(sample);
#endif
  }
  if (updateDue) {
    const float weight = scale.getCurrentWeight();
    flowRate.update(weight);
    // Broadcast live weight to StopMyBru relay module (no-op if not paired)
    smbComms.sendWeightUpdate(weight);
    powerManager.notifyWeight(weight, touchSensor.isTarePending());
    lastWeightUpdate = millis();
  }
  
  static unsigned long lastBLEUpdate = 0;
  
  // Maintain WiFi AP stability
  maintainWiFi();
  
  // Update Bluetooth less frequently to reduce BLE interference and power usage
  if (millis() - lastBLEUpdate >= 100) { // Reduced from 50ms to 100ms (10Hz from 20Hz)
    bluetoothScale.update();
    lastBLEUpdate = millis();
  }
  
  // Drive StopMyBru pairing state machine
  smbComms.update();

  // Update touch sensor
  touchSensor.update();
  
  // Update power manager
  powerManager.update(touchSensor.isPressed());
  
  // Update battery monitor
  batteryMonitor.update();
  checkBattery();
  
  // Keep the normal 10 Hz refresh except during tare and timer animations.
  if (millis() - lastDisplayUpdate >= (oledDisplay.isAnimating() ? 30 : 100)) {
    oledDisplay.update();
    lastDisplayUpdate = millis();
  }
  
  delay(liveUSB ? 1 : 10);
}
