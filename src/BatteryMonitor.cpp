#include "BatteryMonitor.h"
#include <driver/adc.h>
#include <driver/rtc_io.h>

BatteryMonitor::BatteryMonitor(uint8_t batteryPin) : batteryPin(batteryPin) {
    lastVoltage = 0.0f;
    lastUpdate = 0;
}

void BatteryMonitor::begin() {
    Serial.println("Initializing Battery Monitor...");
    
    // Configure ADC pin and settings
    pinMode(batteryPin, INPUT);
    analogReadResolution(12);  // Use 12-bit resolution (0-4095)
    analogSetPinAttenuation(batteryPin, ADC_11db);
    if (preferences.begin("battery", true)) {
        loadCalibration();
        preferences.end();
    }

    // Read before probing so a high-impedance divider with a filter capacitor
    // has a full update interval to recover from the temporary pull-down.
    const float initialVoltage = readRawVoltage();

    // A floating ADC can look like a depleted cell on a USB bench board.
    // Probe ADC1 with a weak pull-down. The 100k/100k divider still drives
    // the input well above ground. The probe is never used as a voltage reading.
    adcAttachPin(batteryPin);
    const auto pin = (gpio_num_t)batteryPin;
    rtc_gpio_pulldown_en(pin);
    delay(5);
    const int probe = adc1_get_raw((adc1_channel_t)digitalPinToAnalogChannel(batteryPin));
    rtc_gpio_pulldown_dis(pin);
    dividerPresent = probe > 32;
    if (!dividerPresent) {
        Serial.println("No battery divider detected. Battery sampling disabled.");
        return;
    }
    lastVoltage = initialVoltage;
    lastUpdate = millis();
    if (lastVoltage < BATTERY_EMPTY) lowReadings = LOW_SAMPLE_COUNT;

    Serial.printf("Battery Monitor initialized on GPIO%d\n", batteryPin);
    Serial.printf("Initial voltage: %.2fV (%d%%)\n", getBatteryVoltage(), getBatteryPercentage());
}

void BatteryMonitor::update() {
    unsigned long currentTime = millis();
    
    // Limit update frequency to reduce noise
    if (!dividerPresent || currentTime - lastUpdate < UPDATE_INTERVAL) {
        return;
    }
    
    float newVoltage = readRawVoltage();
    
    // Simple smoothing filter (exponential moving average)
    if (lastVoltage == 0.0f) {
        lastVoltage = newVoltage;  // First reading
    } else {
        lastVoltage = (lastVoltage * 0.8f) + (newVoltage * 0.2f);  // 80/20 smoothing
    }
    
    // Require consecutive low samples while running to ignore radio load spikes.
    if (lastVoltage >= BATTERY_EMPTY) lowReadings = 0;
    else if (lowReadings < LOW_SAMPLE_COUNT) ++lowReadings;
    lastUpdate = currentTime;
}

float BatteryMonitor::readRawVoltage() {
    // Use the chip's ADC calibration for new installations. Keep the old
    // conversion for offsets originally calibrated against the 3.3 V formula.
    uint32_t sum = 0;
    constexpr int samples = 10;
    for (int i = 0; i < samples; i++) {
        sum += legacyCalibration ? analogRead(batteryPin) : analogReadMilliVolts(batteryPin);
        delayMicroseconds(100);
    }
    const float volts = legacyCalibration ? (sum / samples) * (3.3f / 4095) : sum / (1000.0f * samples);
    return volts * VOLTAGE_DIVIDER_RATIO + calibrationOffset;
}

float BatteryMonitor::getBatteryVoltage() {
    return lastVoltage;
}

int BatteryMonitor::getBatteryPercentage() {
    float voltage = getBatteryVoltage();
    
    // Convert voltage to percentage using Li-ion discharge curve
    int percentage;
    
    if (voltage >= BATTERY_FULL) {
        percentage = 100;
    } else if (voltage >= BATTERY_GOOD) {
        // 100% to 75% range
        percentage = 75 + (int)((voltage - BATTERY_GOOD) / (BATTERY_FULL - BATTERY_GOOD) * 25);
    } else if (voltage >= BATTERY_NOMINAL) {
        // 75% to 50% range  
        percentage = 50 + (int)((voltage - BATTERY_NOMINAL) / (BATTERY_GOOD - BATTERY_NOMINAL) * 25);
    } else if (voltage >= BATTERY_LOW) {
        // 50% to 25% range
        percentage = 25 + (int)((voltage - BATTERY_LOW) / (BATTERY_NOMINAL - BATTERY_LOW) * 25);
    } else if (voltage >= BATTERY_CRITICAL) {
        // 25% to 5% range
        percentage = 5 + (int)((voltage - BATTERY_CRITICAL) / (BATTERY_LOW - BATTERY_CRITICAL) * 20);
    } else if (voltage >= BATTERY_EMPTY) {
        // 5% to 0% range
        percentage = (int)((voltage - BATTERY_EMPTY) / (BATTERY_CRITICAL - BATTERY_EMPTY) * 5);
    } else {
        percentage = 0;  // Below 3.2V threshold
    }
    
    return constrain(percentage, 0, 100);
}

String BatteryMonitor::getBatteryStatus() {
    if (!dividerPresent) return "Unavailable";
    float voltage = getBatteryVoltage();
    
    if (voltage >= BATTERY_FULL) {
        return "Full";
    } else if (voltage >= BATTERY_GOOD) {
        return "Good";        // 4.0V+ - Reliable ESP32 operation
    } else if (voltage >= BATTERY_NOMINAL) {
        return "Fair";        // 3.8V+ - Normal operation
    } else if (voltage >= BATTERY_LOW) {
        return "Low";         // 3.6V+ - Consider charging
    } else if (voltage >= BATTERY_CRITICAL) {
        return "Critical";    // 3.4V+ - Charge immediately
    } else {
        return "Empty";       // <3.4V - Below critical threshold
    }
}

bool BatteryMonitor::isCharging() {
    // Future implementation: detect if voltage is increasing over time
    // For now, return false (would need additional circuitry to detect charging)
    return false;
}

bool BatteryMonitor::isLowBattery() {
    return dividerPresent && getBatteryVoltage() < BATTERY_LOW;
}

bool BatteryMonitor::isCriticalBattery() {
    return dividerPresent && getBatteryVoltage() < BATTERY_CRITICAL;
}

int BatteryMonitor::getBatterySegments() {
    int percentage = getBatteryPercentage();
    
    // Convert percentage to 3-segment display
    if (percentage >= 75) {
        return 3;  // Full battery - 3 segments
    } else if (percentage >= 50) {
        return 2;  // Good battery - 2 segments  
    } else if (percentage >= 25) {
        return 1;  // Low battery - 1 segment
    } else {
        return 0;  // Critical battery - empty/flashing
    }
}

void BatteryMonitor::calibrateVoltage(float actualVoltage) {
    if (!dividerPresent) return;
    legacyCalibration = false;
    float measuredVoltage = readRawVoltage() - calibrationOffset;  // Get uncalibrated reading
    calibrationOffset = actualVoltage - measuredVoltage;
    lastVoltage = actualVoltage;
    lowReadings = 0;
    
    // Save calibration
    preferences.begin("battery", false);
    saveCalibration();
    preferences.end();
    
    Serial.printf("Battery calibrated: offset = %.3fV\n", calibrationOffset);
}

void BatteryMonitor::loadCalibration() {
    legacyCalibration = !preferences.isKey("cal_offset_v2") && preferences.isKey("cal_offset");
    calibrationOffset = preferences.getFloat(legacyCalibration ? "cal_offset" : "cal_offset_v2", 0.0f);
    Serial.printf("Battery calibration loaded: offset = %.3fV\n", calibrationOffset);
}

void BatteryMonitor::saveCalibration() {
    preferences.putFloat("cal_offset_v2", calibrationOffset);
    Serial.println("Battery calibration saved");
}
