#ifndef DISPLAY_H
#define DISPLAY_H

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

class Scale; // Forward declaration
class FlowRate; // Forward declaration
class BluetoothScale; // Forward declaration
class PowerManager; // Forward declaration
class BatteryMonitor; // Forward declaration

class Display {
public:
    Display(uint8_t sdaPin, uint8_t sclPin, Scale* scale, FlowRate* flowRate);
    bool begin();
    bool isConnected() const { return displayConnected; } // Check if display is available
    void update();
    void showWeight(float weight);
    void showMessage(const String& message, int duration = 2000);
    void showBatteryLowMessage(float voltage, int duration = 3000);
    void showSleepCountdown(int seconds); // Show sleep countdown in large format
    void showSleepMessage(); // Show initial sleep message with big/small text format
    void showGoingToSleepMessage(); // Show "Touch To / Wake Up" message like WeighMyBru Ready
    void showSleepCancelledMessage(); // Show "Sleep / Cancelled" message like WeighMyBru Ready
    void showTareBars();
    void tareFromPage(uint8_t samples);
    void animateTareComplete();
    bool isAnimating() const {
        return tarePhase == TarePhase::Collapse || tarePhase == TarePhase::Expand || clearedTimerMs != 0;
    }
    void showWiFiStatusMessage(bool isEnabled); // Show WiFi status message like WeighMyBru Ready
    void clearMessageState(); // Clear message state to return to weight display
    void showIPAddresses(); // Show startup ready message
    void showStatusPage(); // Show status page with BLE, WiFi, and scale status
    bool isStatusPageActive() const { return displayConnected && showingStatusPage; }
    void toggleStatusPage(); // Toggle between main display and status page
    void clear();
    void powerOff(); // Display off + charge pump off (for deep sleep)
    void setIdleDimmed(bool dimmed);
    
    // Bluetooth connection status
    void setBluetoothScale(BluetoothScale* bluetooth);
    
    // Power manager reference for timer state synchronization
    void setPowerManager(PowerManager* powerManager);
    
    // Battery monitor reference for battery status display
    void setBatteryMonitor(BatteryMonitor* battery);
    
    // WiFi manager reference for network status display  
    void setWiFiManager(class WiFiManager* wifi);
    
    // Timer management
    void startTimer();
    void stopTimer();
    void resetTimer();
    bool isTimerRunning() const;
    bool isTimerIdle() const { return !timerRunning; } // Paused timers retain their time.
    float getTimerSeconds() const;
    unsigned long getElapsedTime() const; // Get current elapsed time in milliseconds
    
private:
    uint8_t sdaPin;
    uint8_t sclPin;
    Scale* scalePtr;
    FlowRate* flowRatePtr;
    BluetoothScale* bluetoothPtr;
    PowerManager* powerManagerPtr;
    BatteryMonitor* batteryPtr;
    class WiFiManager* wifiManagerPtr;
    Adafruit_SSD1306* display;
    bool displayConnected = false;
    bool idleDimmed = false;
    void setBrightness(uint8_t brightness);
    void present();
    
    static const uint8_t SCREEN_WIDTH = 128;
    static const uint8_t SCREEN_HEIGHT = 32;
    uint8_t lastFrame[SCREEN_WIDTH * SCREEN_HEIGHT / 8] = {};
    bool frameSent = false;
    static const uint8_t OLED_RESET = -1; // Reset pin not used
    static const uint8_t SCREEN_ADDRESS = 0x3C; // Common I2C address for SSD1306
    
    enum class TarePhase { Idle, Collapse, Bars, Expand };
    TarePhase tarePhase = TarePhase::Idle;
    uint32_t tareAnimationStart = 0;
    float tareStartWeight = 0.0f;
    unsigned long messageStartTime;
    int messageDuration; // Store the duration for each message
    bool showingMessage;
    String currentMessage;
    
    // Timer system
    uint32_t clearedTimerMs = 0; // Display-only snapshot during reset
    uint32_t timerResetStart = 0;
    static constexpr uint32_t timerResetDuration = 320;
    unsigned long timerStartTime;
    unsigned long timerPausedTime;
    bool timerRunning;
    bool timerPaused;
    float lastFlowRate; // Store last flow rate for comparison
    
    // Status page system
    bool showingStatusPage;
    
    void drawWeight(float weight);
    void showWeightWithFlowAndTimer(float weight); // Main display showing weight, flow rate, and timer
    void setupDisplay();
    void drawBluetoothStatus(); // Draw Bluetooth connection status icon
    void drawBatteryStatus(int16_t y);
};

#endif
