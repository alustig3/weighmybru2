#ifndef BATTERYMONITOR_H
#define BATTERYMONITOR_H

#include <Arduino.h>
#include <Preferences.h>

class BatteryMonitor {
public:
    BatteryMonitor(uint8_t batteryPin);
    void begin();
    
    // Battery readings
    float getBatteryVoltage();
    int getBatteryPercentage();
    String getBatteryStatus();  // "Full", "Good", "Low", "Critical"
    
    // Battery state indicators
    bool hasDivider() const { return dividerPresent; }
    bool shouldSleep() const { return dividerPresent && lowReadings >= LOW_SAMPLE_COUNT; }
    bool isCharging();  // Future expansion for charge detection
    bool isLowBattery();
    bool isCriticalBattery();
    
    // Configuration and calibration
    void calibrateVoltage(float actualVoltage);  // For fine-tuning readings
    float getCalibrationOffset() const { return calibrationOffset; }
    
    // Update method for periodic readings
    void update();
    
    // OLED display helper - returns battery segments (0-3)
    int getBatterySegments();
    
private:
    uint8_t batteryPin;
    Preferences preferences;
    
    // Li-ion voltage thresholds optimized for ESP32 operation (700mAh battery)
    static constexpr float BATTERY_FULL = 4.2f;      // 100% - Fresh charge
    static constexpr float BATTERY_GOOD = 4.0f;      // ~75% - Reliable ESP32 operation
    static constexpr float BATTERY_NOMINAL = 3.8f;   // ~50% - Normal operation
    static constexpr float BATTERY_LOW = 3.6f;       // ~25% - Consider charging soon
    static constexpr float BATTERY_CRITICAL = 3.4f;  // ~5%  - Charge immediately
    static constexpr float BATTERY_EMPTY = 3.2f;     // 0%   - Lower discharge threshold
    
    // Hardware configuration
    static constexpr float VOLTAGE_DIVIDER_RATIO = 2.0f;  // 100k + 100k resistors
    static constexpr uint8_t LOW_SAMPLE_COUNT = 5;
    bool legacyCalibration = false;
    
    // Calibration and smoothing
    float calibrationOffset = 0.0f;  // Voltage adjustment for accuracy
    bool dividerPresent = false;
    uint8_t lowReadings = 0;
    float lastVoltage = 0.0f;        // For smoothing readings
    unsigned long lastUpdate = 0;
    static constexpr unsigned long UPDATE_INTERVAL = 1000; // Update every 1 second
    
    // Internal methods
    float readRawVoltage();
    void loadCalibration();
    void saveCalibration();
};

#endif
