#include "WebServer.h"
#include "Scale.h"
#include "WiFiManager.h"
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

void loop() {
  serviceWebTare(oledDisplay);
  static unsigned long lastWeightUpdate = 0;
  static unsigned long lastDisplayUpdate = 0;
  
  // Update weight at reduced frequency for power optimization
  if (millis() - lastWeightUpdate >= 50) { // Reduced from 20ms to 50ms (20Hz from 50Hz)
    float weight = scale.getWeight();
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
  
  // Increased delay for better power efficiency while maintaining responsiveness
  delay(10); // Optimized delay: 10ms for good responsiveness with power savings
}
