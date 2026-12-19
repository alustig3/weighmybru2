#include "Display.h"
#include "Scale.h"
#include "FlowRate.h"
#include "BluetoothScale.h"
#include "PowerManager.h"
#include "BatteryMonitor.h"
#include <WiFi.h>
#include "WiFiManager.h"

Display::Display(uint8_t sdaPin, uint8_t sclPin, Scale* scale, FlowRate* flowRate)
    : sdaPin(sdaPin), sclPin(sclPin), scalePtr(scale), flowRatePtr(flowRate), bluetoothPtr(nullptr), powerManagerPtr(nullptr), batteryPtr(nullptr), wifiManagerPtr(nullptr),
      messageStartTime(0), messageDuration(2000), showingMessage(false), 
      timerStartTime(0), timerPausedTime(0), timerRunning(false), timerPaused(false),
      lastFlowRate(0.0), showingStatusPage(false) {
    display = new Adafruit_SSD1306(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
}

bool Display::begin() {
    Serial.println("Initializing display...");
    
    // Initialize I2C with custom pins
    Wire.begin(sdaPin, sclPin);
    
    // Test I2C connection first with timeout
    Serial.println("Testing I2C connection to display...");
    unsigned long startTime = millis();
    const unsigned long I2C_TIMEOUT = 300; // Retry briefly on a headless board
    
    bool i2cResponding = false;
    Wire.beginTransmission(SCREEN_ADDRESS);
    
    // Wait for I2C response with timeout
    while (millis() - startTime < I2C_TIMEOUT) {
        if (Wire.endTransmission() == 0) {
            i2cResponding = true;
            Serial.println("I2C device found at display address");
            break;
        }
        delay(100);
        Wire.beginTransmission(SCREEN_ADDRESS);
    }
    
    if (!i2cResponding) {
        Serial.println("ERROR: No I2C device found at display address");
        Serial.println("Display will be disabled - running headless mode");
        Serial.println("Check connections:");
        Serial.printf("- SDA to GPIO %d\n", sdaPin);
        Serial.printf("- SCL to GPIO %d\n", sclPin);
        Serial.println("- VCC to 3.3V");
        Serial.println("- GND to GND");
        displayConnected = false;
        return false;
    }
    
    // Initialize the display
    if (!display->begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
        Serial.println("ERROR: SSD1306 initialization failed");
        Serial.println("Display will be disabled - running headless mode");
        displayConnected = false;
        return false;
    }
    
    Serial.println("Display connected and initialized successfully");
    displayConnected = true;
#ifdef BOARD_XIAO
    display->setRotation(2); // OLED mounted 180 degrees from the default orientation.
#endif
    setupDisplay();
    setBrightness(128);
    
    // Show startup message in same format as welcome message
    display->clearDisplay();
    display->setTextSize(2);
    display->setTextColor(SSD1306_WHITE);
    
    String line1 = "WeighMyBru";
    String line2 = "Starting";
    
    int16_t x1, y1;
    uint16_t w1, h1, w2, h2;
    
    // Get text bounds for both lines
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    
    // Calculate centered positions
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position lines to fit in 32 pixels
    int line1Y = 0;  // Start at top
    int line2Y = 16; // Second line at pixel 16
    
    // Display first line
    display->setCursor(centerX1, line1Y);
    display->print(line1);
    
    // Display second line
    display->setCursor(centerX2, line2Y);
    display->print(line2);
    
    present();
    
    Serial.println("SSD1306 display initialized on SDA:" + String(sdaPin) + " SCL:" + String(sclPin));
    
    return true;
}

void Display::setupDisplay() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    display->clearDisplay();
    display->setTextColor(SSD1306_WHITE);
    display->cp437(true); // Use full 256 char 'Code Page 437' font
}

void Display::update() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    if (clearedTimerMs && millis() - timerResetStart >= timerResetDuration) {
        clearedTimerMs = 0;
    }
    const uint32_t tareAge = millis() - tareAnimationStart;
    if (tarePhase == TarePhase::Collapse && tareAge >= 120) {
        tarePhase = TarePhase::Bars;
    } else if (tarePhase == TarePhase::Expand && tareAge >= 160) {
        tarePhase = TarePhase::Idle;
    }

    if (showingMessage && millis() - messageStartTime > messageDuration) {
        showingMessage = false;
        Serial.println("Message cleared, returning to main display");
    }

    // A remote tare temporarily overlays the status page.
    if (showingStatusPage && tarePhase == TarePhase::Idle) {
        showStatusPage();
    }
    // Show normal weight display when not showing message or status page
    else if (!showingMessage && scalePtr != nullptr) {
        float weight = scalePtr->getCurrentWeight();
        showWeightWithFlowAndTimer(weight);
    }
}

void Display::showWeight(float weight) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }

    if (showingMessage) return; // Don't override messages
    
    // Use the unified display showing weight, flow rate, and timer
    showWeightWithFlowAndTimer(weight);
}

void Display::showMessage(const String& message, int duration) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    currentMessage = message;
    messageStartTime = millis();
    messageDuration = duration; // Store the duration
    showingMessage = true;
    
    display->clearDisplay();
    display->setTextSize(1);
    display->setCursor(0, 0);
    
    // Word wrap for longer messages
    int lineHeight = 8;
    int maxCharsPerLine = 21; // For 128px width
    int currentLine = 0;
    
    for (int i = 0; i < message.length() && currentLine < 4; i += maxCharsPerLine) {
        String line = message.substring(i, min(i + maxCharsPerLine, (int)message.length()));
        display->setCursor(0, currentLine * lineHeight);
        display->print(line);
        currentLine++;
    }
    
    present();
    
    // Update duration for this message
    if (duration > 0) {
        // We'll check this in update() method
    }
}

void Display::showBatteryLowMessage(float voltage, int duration) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Show battery low message in same format as WeighMyBru Starting message
    display->clearDisplay();
    display->setTextSize(2);
    display->setTextColor(SSD1306_WHITE);
    
    String line1 = "Bat Low";
    String line2 = String(voltage, 1) + "V";
    
    int16_t x1, y1;
    uint16_t w1, h1, w2, h2;
    
    // Get text bounds for both lines
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    
    // Calculate centered positions
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position lines to fit in 32 pixels
    int line1Y = 0;  // Start at top
    int line2Y = 16; // Second line at pixel 16
    
    // Display first line
    display->setCursor(centerX1, line1Y);
    display->print(line1);
    
    // Display second line
    display->setCursor(centerX2, line2Y);
    display->print(line2);
    
    present();
    
    // Set message state for auto-clearing
    currentMessage = line1 + " " + line2;
    messageStartTime = millis();
    messageDuration = duration;
    showingMessage = true;
}

void Display::showSleepCountdown(int seconds) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Set message state to prevent weight display interference
    currentMessage = "Sleep countdown active";
    messageStartTime = millis();
    showingMessage = true;
    
    // Show countdown in same large format as WeighMyBru Ready
    display->clearDisplay();
    display->setTextSize(2);
    display->setTextColor(SSD1306_WHITE);
    
    String line1 = "Sleep in";
    String line2 = String(seconds) + "...";
    
    int16_t x1, y1;
    uint16_t w1, h1, w2, h2;
    
    // Get text bounds for both lines
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    
    // Calculate centered positions
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position lines to fit in 32 pixels
    int line1Y = 0;  // Start at top
    int line2Y = 16; // Second line at pixel 16
    
    // Display first line
    display->setCursor(centerX1, line1Y);
    display->print(line1);
    
    // Display second line
    display->setCursor(centerX2, line2Y);
    display->print(line2);
    
    present();
}

void Display::showSleepMessage() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Set message state to prevent weight display interference
    currentMessage = "Sleep message active";
    messageStartTime = millis();
    showingMessage = true;
    
    // Show sleep message with large top line and small bottom line
    display->clearDisplay();
    display->setTextColor(SSD1306_WHITE);
    
    // First line: "Sleep in 3" in large text (size 2)
    display->setTextSize(2);
    String line1 = "Sleeping..";
    
    int16_t x1, y1;
    uint16_t w1, h1;
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    
    display->setCursor(centerX1, 0);
    display->print(line1);
    
    // Second line: "Touch to cancel" in small text (size 1)
    display->setTextSize(1);
    String line2 = "Touch to cancel";
    
    uint16_t w2, h2;
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position small text at bottom (24 pixels from top gives us 8 pixels for the text)
    display->setCursor(centerX2, 24);
    display->print(line2);
    
    present();
}

void Display::showGoingToSleepMessage() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Set message state to prevent weight display interference
    currentMessage = "Going to sleep message";
    messageStartTime = millis();
    showingMessage = true;
    
    // Show "Touch To / Wake Up" in same format as WeighMyBru Ready
    display->clearDisplay();
    display->setTextSize(2);
    display->setTextColor(SSD1306_WHITE);
    
    // Calculate text positioning for centering
    String line1 = "Touch To";
    String line2 = "Wake Up";
    
    int16_t x1, y1;
    uint16_t w1, h1, w2, h2;
    
    // Get text bounds for both lines
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    
    // Calculate centered positions - tighter spacing for size 2 text
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position lines closer together to fit in 32 pixels
    int line1Y = 0;  // Start at top
    int line2Y = 16; // Second line at pixel 16
    
    // Display first line
    display->setCursor(centerX1, line1Y);
    display->print(line1);
    
    // Display second line
    display->setCursor(centerX2, line2Y);
    display->print(line2);
    
    present();
}

void Display::showSleepCancelledMessage() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Set message state to prevent weight display interference
    currentMessage = "Sleep cancelled message";
    messageStartTime = millis();
    showingMessage = true;
    
    // Show "Sleep / Cancelled" in same format as WeighMyBru Ready
    display->clearDisplay();
    display->setTextSize(2);
    display->setTextColor(SSD1306_WHITE);
    
    // Calculate text positioning for centering
    String line1 = "Sleep";
    String line2 = "Cancelled";
    
    int16_t x1, y1;
    uint16_t w1, h1, w2, h2;
    
    // Get text bounds for both lines
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    
    // Calculate centered positions - tighter spacing for size 2 text
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position lines closer together to fit in 32 pixels
    int line1Y = 0;  // Start at top
    int line2Y = 16; // Second line at pixel 16
    
    // Display first line
    display->setCursor(centerX1, line1Y);
    display->print(line1);
    
    // Display second line
    display->setCursor(centerX2, line2Y);
    display->print(line2);
    
    present();
}

void Display::showTareBars() {
    if (!displayConnected) return;
    clearMessageState();
    tareStartWeight = scalePtr ? scalePtr->getCurrentWeight() : 0.0f;
    tareAnimationStart = millis();
    tarePhase = TarePhase::Collapse;
    showWeightWithFlowAndTimer(tareStartWeight);
}

void Display::tareFromPage(uint8_t samples) {
    setIdleDimmed(false);
    resetTimer();
    showTareBars();
    // Button taring already has a settling window. Remote requests go
    // straight to the blocking HX711 average, so finish the collapse first.
    while (tarePhase == TarePhase::Collapse) {
        delay(15);
        update();
    }
    scalePtr->tare(samples);
    animateTareComplete();
}

void Display::animateTareComplete() {
    if (!displayConnected) return;
    clearMessageState();
    tareAnimationStart = millis();
    tarePhase = TarePhase::Expand;
    showWeightWithFlowAndTimer(0.0f);
}

void Display::showWiFiStatusMessage(bool isEnabled) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Set message state to prevent weight display interference
    currentMessage = isEnabled ? "WiFi enabling" : "WiFi disabling";
    messageStartTime = millis();
    showingMessage = true;
    
    // Show WiFi status in same format as WeighMyBru Ready
    display->clearDisplay();
    display->setTextSize(2);
    display->setTextColor(SSD1306_WHITE);
    
    String line1, line2;
    if (isEnabled) {
        line1 = "Turning";
        line2 = "WiFi On";
    } else {
        line1 = "Turning";
        line2 = "WiFi Off";
    }
    
    int16_t x1, y1;
    uint16_t w1, h1, w2, h2;
    
    // Get text bounds for both lines
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    
    // Calculate centered positions
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position lines to fit in 32 pixels
    int line1Y = 0;  // Start at top
    int line2Y = 16; // Second line at pixel 16
    
    // Display first line
    display->setCursor(centerX1, line1Y);
    display->print(line1);
    
    // Display second line
    display->setCursor(centerX2, line2Y);
    display->print(line2);
    
    present();
}

void Display::clearMessageState() {
    tarePhase = TarePhase::Idle;
    showingMessage = false;
    currentMessage = "";
    messageStartTime = 0;
}

void Display::showIPAddresses() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Leave the ready message visible without blocking input or sampling.
    display->clearDisplay();
    display->setTextSize(2);
    display->setTextColor(SSD1306_WHITE);
    
    // Calculate text positioning for centering
    String line1 = "WeighMyBru";
    String line2 = "Ready";
    
    int16_t x1, y1;
    uint16_t w1, h1, w2, h2;
    
    // Get text bounds for both lines
    display->getTextBounds(line1, 0, 0, &x1, &y1, &w1, &h1);
    display->getTextBounds(line2, 0, 0, &x1, &y1, &w2, &h2);
    
    // Calculate centered positions - tighter spacing for size 2 text
    int centerX1 = (SCREEN_WIDTH - w1) / 2;
    int centerX2 = (SCREEN_WIDTH - w2) / 2;
    
    // Position lines closer together to fit in 32 pixels
    int line1Y = 0;  // Start at top
    int line2Y = 16; // Second line at pixel 16
    
    // Display first line
    display->setCursor(centerX1, line1Y);
    display->print(line1);
    
    // Display second line
    display->setCursor(centerX2, line2Y);
    display->print(line2);
    
    present();
    currentMessage = "Ready";
    messageStartTime = millis();
    messageDuration = 1000;
    showingMessage = true;
}

void Display::clear() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    display->clearDisplay();
    present();
}

void Display::present() {
    // The SSD1306 retains its framebuffer. Avoid retransmitting 512 bytes
    // over I2C every 100 ms when the visible digits have not changed.
    const uint8_t* frame = display->getBuffer();
    if (frameSent && memcmp(frame, lastFrame, sizeof(lastFrame)) == 0) return;
    display->display();
    memcpy(lastFrame, frame, sizeof(lastFrame));
    frameSent = true;
}

void Display::setIdleDimmed(bool dimmed) {
    if (!displayConnected || idleDimmed == dimmed) return;
    idleDimmed = dimmed;
    setBrightness(dimmed ? 16 : 128);
}

void Display::powerOff() {
    if (!displayConnected) {
        return;
    }
    display->ssd1306_command(SSD1306_DISPLAYOFF);   // 0xAE: panel off
    display->ssd1306_command(SSD1306_CHARGEPUMP);   // 0x8D
    display->ssd1306_command(0x10);                 // disable charge pump
}

void Display::setBrightness(uint8_t brightness) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // SSD1306 doesn't have brightness control, but we can simulate with contrast
    display->ssd1306_command(SSD1306_SETCONTRAST);
    display->ssd1306_command(brightness);
}

void Display::setBluetoothScale(BluetoothScale* bluetooth) {
    bluetoothPtr = bluetooth;
}

void Display::setPowerManager(PowerManager* powerManager) {
    powerManagerPtr = powerManager;
}

void Display::setBatteryMonitor(BatteryMonitor* battery) {
    batteryPtr = battery;
}

void Display::setWiFiManager(WiFiManager* wifi) {
    wifiManagerPtr = wifi;
}

void Display::drawBluetoothStatus() {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // Draw "BT" text with rectangle border when connected
    if (bluetoothPtr) {
        display->setTextSize(1);
        display->setCursor(115, 0); // Position at top right
        display->print("BT");
        
        // If connected, draw rectangle around "BT"
        if (bluetoothPtr->isConnected()) {
            display->drawRect(113, -1, 16, 10, SSD1306_WHITE); // Rectangle around "BT"
        }
    }
}

void Display::drawBatteryStatus(int16_t y) {
    if (!displayConnected || !batteryPtr || !batteryPtr->hasDivider()) return;

    const int percent = batteryPtr->getBatteryPercentage();
    display->drawRect(0, y, 14, 7, SSD1306_WHITE);
    display->drawFastVLine(14, y + 2, 3, SSD1306_WHITE);
    const int fill = (percent + 5) / 10;
    if (fill > 0) display->fillRect(2, y + 2, fill, 3, SSD1306_WHITE);

    // The classic font leaves the first column of a leading 1 blank.
    const bool startsWithOne = percent == 1 || (percent >= 10 && percent < 20) || percent == 100;
    const bool invert = batteryPtr->isCriticalBattery() && millis() % 1000 < 500;
    display->setTextSize(1);
    display->setCursor(startsWithOne ? 16 : 17, y);
    if (invert) display->setTextColor(SSD1306_BLACK, SSD1306_WHITE);
    display->print(percent);
    display->print('%');
    display->setTextColor(SSD1306_WHITE);
}

void Display::drawWeight(float weight) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    display->clearDisplay();
    
    // Apply deadband to prevent flickering between 0.0g and -0.0g
    // Show 0.0g (without negative sign) when weight is between -0.1g and +0.1g
    float displayWeight = weight;
    if (weight >= -0.1 && weight <= 0.1) {
        displayWeight = 0.0; // Force to exactly 0.0 to avoid negative sign
    }
    
    // Format weight string with consistent spacing (without "g" unit)
    String weightStr;
    if (displayWeight < 0) {
        weightStr = String(displayWeight, 1); // Keep negative sign for values below -0.1g
    } else {
        weightStr = " " + String(displayWeight, 1); // Add space where negative sign would be
    }
    
    // Calculate text width for centering weight
    display->setTextSize(2);
    int16_t x1, y1;
    uint16_t textWidth, textHeight;
    display->getTextBounds(weightStr, 0, 0, &x1, &y1, &textWidth, &textHeight);
    
    // Center the weight text horizontally
    int centerX = (SCREEN_WIDTH - textWidth) / 2;
    
    // Large weight display - centered at top
    display->setCursor(centerX, 0);
    display->print(weightStr);
    
    // Get flow rate and format it
    float currentFlowRate = 0.0;
    if (flowRatePtr != nullptr) {
        currentFlowRate = flowRatePtr->getFlowRate();
    }
    
    // Apply deadband to prevent flickering between 0.0g/s and -0.0g/s
    // Show 0.0g/s (without negative sign) when flow rate is between -0.1g/s and +0.1g/s
    float displayFlowRate = currentFlowRate;
    if (currentFlowRate >= -0.1 && currentFlowRate <= 0.1) {
        displayFlowRate = 0.0; // Force to exactly 0.0 to avoid negative sign
    }
    
    // Format flow rate string with consistent spacing (shorter format like Auto mode)
    String flowRateStr = "";
    if (displayFlowRate < 0) {
        flowRateStr += String(displayFlowRate, 1); // Keep negative sign for values below -0.1g/s
    } else {
        flowRateStr += String(displayFlowRate, 1); // No extra space needed for shorter format
    }
    flowRateStr += "g/s";

    // Small flow rate text at bottom left (same as Auto mode)
    display->setTextSize(1);
    display->setCursor(0, 24);
    display->print(flowRateStr);
    
    // Draw Bluetooth status if connected
    drawBluetoothStatus();
    
    // Draw battery status
    drawBatteryStatus(0);
    
    present();
}

/*
void Display::showWeightWithTimer(float weight) - REMOVED FUNCTION
Function removed as part of mode simplification - unified into showWeightWithFlowAndTimer()
*/

void Display::showWeightWithFlowAndTimer(float weight) {
    // Return early if display is not connected
    if (!displayConnected) {
        return;
    }
    
    // If we're showing a message, don't override it with weight display
    if (showingMessage) {
        return;
    }
    
    display->clearDisplay();
    const bool showBattery = batteryPtr && batteryPtr->hasDivider();
    const int weightY = showBattery ? 1 : 5;
    const int signWidth = 5;
    const int charWidth = 6;
    const uint32_t age = millis() - tareAnimationStart;

    // Apply deadband to prevent flickering between 0.0g and -0.0g
    float displayWeight = weight;
    if (tarePhase == TarePhase::Collapse) displayWeight = tareStartWeight;
    else if (tarePhase != TarePhase::Idle) displayWeight = 0.0f;
    if (displayWeight >= -0.1 && displayWeight <= 0.1) {
        displayWeight = 0.0;
    }
    
    // Split weight into integer and decimal parts for custom rendering
    bool isNegative = displayWeight < 0;
    float absWeight = abs(displayWeight);
    int integerPart = (int)absWeight;
    int decimalPart = (int)((absWeight - integerPart) * 10 + 0.5); // Round to 1 decimal
    
    // Handle carry-over when decimal part rounds to 10 (e.g., 4.95 -> 5.0)
    if (decimalPart >= 10) {
        integerPart += 1;
        decimalPart = 0;
    }
    
    if (isNegative) {
        display->drawFastHLine(0, weightY + 9, 4, SSD1306_WHITE);
        display->drawFastHLine(0, weightY + 10, 4, SSD1306_WHITE);
    }

    // Both digits shrink toward the same row, then expand in reverse.
    const int centerY = weightY + 10;
    const int integerScale = integerPart >= 1000 ? 2 : 3;
    const bool bars = tarePhase == TarePhase::Bars;
    int integerHeight = 3;
    if (tarePhase == TarePhase::Collapse) integerHeight = age < 40 ? 3 : age < 80 ? 2 : 1;
    if (tarePhase == TarePhase::Expand) integerHeight = age < 40 ? 1 : age < 80 ? 2 : 3;
    const int decimalHeight = integerHeight == 3 ? 2 : 1;
    if (bars) {
        display->fillRect(signWidth, centerY - 1, 15, 3, SSD1306_WHITE);
    } else {
        display->setTextSize(integerScale, integerHeight);
        display->setCursor(signWidth, centerY - (7 * integerHeight) / 2);
        display->print(integerPart);
    }

    const int pointX = bars ? signWidth + 3 * charWidth : display->getCursorX();
    display->setTextSize(1);
    display->setCursor(pointX, weightY + 11);
    display->print('.');
    const int decimalX = pointX + charWidth;
    if (bars) {
        display->fillRect(decimalX, centerY - 1, 10, 3, SSD1306_WHITE);
    } else {
        display->setTextSize(2, decimalHeight);
        display->setCursor(decimalX, centerY - (7 * decimalHeight) / 2);
        display->print(decimalPart);
    }
    const int rightWidth = SCREEN_WIDTH - (decimalX + 2 * charWidth);

    // Collapse the previous reading into dashes, then expand zero in its place.
    const uint32_t resetAge = clearedTimerMs ? millis() - timerResetStart : timerResetDuration;
    const bool timerBars = resetAge >= 100 && resetAge < 220;
    const bool compressed = resetAge >= 40 && resetAge < 280;
    const int timerHeight = compressed ? 1 : 2;
    const int timerY = compressed ? 4 : 0;
    const uint32_t elapsedMs = resetAge < 100 ? clearedTimerMs : getElapsedTime();
    const unsigned long seconds = elapsedMs / 1000;
    const unsigned long minutes = seconds / 60;
    // Five-digit minutes and a wide weight can need the entire row.
    const int iconWidth = (minutes >= 10000 && rightWidth < 56) ? 0 : 10;
    const int timerRight = SCREEN_WIDTH - iconWidth;
    if (iconWidth) {
        const int faceX = SCREEN_WIDTH - 5;
        display->drawCircle(faceX, 8, 4, SSD1306_WHITE);
        display->drawFastHLine(faceX - 1, 2, 3, SSD1306_WHITE);
        display->drawPixel(faceX, 3, SSD1306_WHITE);
        display->drawLine(faceX, 8, faceX + 2, 6, SSD1306_WHITE);
    }

    // Show elapsed tenths until the full first minute, then whole m:ss.
    if (timerBars) {
        display->fillRect(timerRight - 4 * charWidth, 6, 10, 3, SSD1306_WHITE);
        display->drawPixel(timerRight - 2 * charWidth + 2, 9, SSD1306_WHITE);
        display->fillRect(timerRight - charWidth, 7, 5, 2, SSD1306_WHITE);
    } else if (seconds < 60) {
        const int timerPointX = timerRight - 2 * charWidth;
        const int secondsWidth = (seconds < 10 ? 1 : 2) * 2 * charWidth;
        display->setTextSize(2, timerHeight);
        display->setCursor(timerPointX - secondsWidth, timerY);
        display->print(seconds);
        display->setTextSize(1);
        display->setCursor(timerPointX, compressed ? 4 : 7);
        display->print('.');
        display->print((elapsedMs / 100) % 10);
    } else {
        // A four-pixel colon keeps 1:00 full size even beside a wide weight.
        const int digits = String(minutes).length() + 2;
        const int available = rightWidth - iconWidth;
        const int scaleX = digits * 2 * charWidth + 4 <= available ? 2 : 1;
        const int colonX = timerRight - 2 * scaleX * charWidth - 4;
        display->setTextSize(scaleX, timerHeight);
        display->setCursor(timerRight - digits * scaleX * charWidth - 4, timerY);
        display->print(minutes);
        display->fillRect(colonX, 4, 2, 2, SSD1306_WHITE);
        display->fillRect(colonX, 10, 2, 2, SSD1306_WHITE);
        display->setCursor(colonX + 4, timerY);
        if (seconds % 60 < 10) display->print('0');
        display->print(seconds % 60);
    }

    // Get the current flow rate in grams per second.
    float currentFlowRate = 0.0;
    if (flowRatePtr != nullptr) {
        currentFlowRate = flowRatePtr->getFlowRate();
    }
    
    // Apply deadband to flow rate
    float displayFlowRate = currentFlowRate;
    if (currentFlowRate >= -0.1 && currentFlowRate <= 0.1) {
        displayFlowRate = 0.0;
    }
    
    // === CUSTOM FLOW RATE RENDERING (like weight) ===
    bool flowNegative = displayFlowRate < 0;
    float absFlow = abs(displayFlowRate);
    int flowInteger = (int)absFlow;
    int flowDecimal = (int)((absFlow - flowInteger) * 10 + 0.5);
    
    // Handle flow rate carry-over
    if (flowDecimal >= 10) {
        flowInteger += 1;
        flowDecimal = 0;
    }
    
    // Stack g/s above the decimal and tenth in the same three cells
    // so wide or negative readings retain their space beside the weight.
    String flowIntStr = String(flowInteger);
    if (flowNegative) flowIntStr = "-" + flowIntStr;
    const int flowDigits = flowIntStr.length();
    const int flowScaleX = (2 * flowDigits + 3) * charWidth <= rightWidth ? 2 : 1;
    const int flowIntWidth = flowDigits * flowScaleX * charWidth;
    const int flowLabelX = SCREEN_WIDTH - 3 * charWidth;
    const int flowStartX = flowLabelX - flowIntWidth;

    display->setTextSize(flowScaleX, 2);
    display->setCursor(flowStartX, 16); // Below timer
    display->print(flowIntStr);
    
    display->setTextSize(1);
    display->setCursor(flowLabelX, 16);
    display->print("g/s");
    display->setCursor(flowLabelX, 24);
    display->print('.');
    display->print(flowDecimal);

    // The classic digits and percent sign occupy seven lit rows.
    if (showBattery) drawBatteryStatus(SCREEN_HEIGHT - 7);

    present();
}

// Timer management methods
void Display::startTimer() {
    clearedTimerMs = 0;
    if (powerManagerPtr) powerManagerPtr->notifyActivity();
    if (!timerRunning) {
        // Fresh start
        timerStartTime = millis();
        timerRunning = true;
        timerPaused = false;
        
        // Start flow rate averaging when timer starts
        if (flowRatePtr != nullptr) {
            flowRatePtr->startTimerAveraging();
        }
    } else if (timerPaused) {
        // Resume from paused state
        timerStartTime = millis() - timerPausedTime;
        timerPaused = false;
        
        // Resume flow rate averaging when timer resumes
        if (flowRatePtr != nullptr) {
            flowRatePtr->startTimerAveraging();
        }
    }
    // If timer is already running and not paused, do nothing
}

void Display::stopTimer() {
    if (powerManagerPtr) powerManagerPtr->notifyActivity();
    if (timerRunning && !timerPaused) {
        timerPausedTime = millis() - timerStartTime;
        timerPaused = true;
        
        // Stop flow rate averaging when timer stops
        if (flowRatePtr != nullptr) {
            flowRatePtr->stopTimerAveraging();
        }
    }
}

void Display::resetTimer() {
    if (powerManagerPtr) powerManagerPtr->notifyActivity();
    if (displayConnected && timerRunning) {
        clearedTimerMs = getElapsedTime();
        timerResetStart = millis();
    }
    timerStartTime = 0;
    timerPausedTime = 0;
    timerRunning = false;
    timerPaused = false;
    
    // Reset flow rate averaging when timer is reset
    if (flowRatePtr != nullptr) {
        flowRatePtr->resetTimerAveraging();
    }
}

bool Display::isTimerRunning() const {
    return timerRunning && !timerPaused;
}

float Display::getTimerSeconds() const {
    if (!timerRunning) {
        return 0.0;
    } else if (timerPaused) {
        return timerPausedTime / 1000.0;
    } else {
        return (millis() - timerStartTime) / 1000.0;
    }
}

void Display::showStatusPage() {
    // Resume the status page after the active message expires in update().
    if (!displayConnected || showingMessage) {
        return;
    }

    display->clearDisplay();
    display->setTextColor(SSD1306_WHITE);
    
    display->setTextSize(1);

    // The built-in font has no check mark. Draw both symbols at 8x7.
    static const uint8_t check[] PROGMEM = {0x01, 0x03, 0x06, 0x8C, 0xD8, 0x70, 0x20};
    static const uint8_t cross[] PROGMEM = {0xC6, 0xEE, 0x7C, 0x38, 0x7C, 0xEE, 0xC6};
    display->setCursor(0, 0);
    display->print("HX711");
    display->drawBitmap(32, 0, scalePtr && scalePtr->hasRecentHX711Reading() ? check : cross,
                        8, 7, SSD1306_WHITE);
    display->setCursor(105, 0);
    display->print("BT");
    display->drawBitmap(119, 0, bluetoothPtr && bluetoothPtr->isConnected() ? check : cross,
                        8, 7, SSD1306_WHITE);

    display->setCursor(0, 24);
    const auto mode = WiFi.getMode();
    if (!isWiFiEnabled() || mode == WIFI_OFF) {
        display->print("WiFi: OFF");
    } else if (WiFi.status() == WL_CONNECTED) {
        display->print("STA: ");
        display->print(WiFi.localIP().toString());
    } else if (mode == WIFI_AP || mode == WIFI_AP_STA) {
        display->print("AP: ");
        display->print(WiFi.softAPIP().toString());
    } else {
        display->print("WiFi: Not connected");
    }

    present();
}

void Display::toggleStatusPage() {
    clearMessageState();
    showingStatusPage = !showingStatusPage;
    if (showingStatusPage) {
        Serial.println("Showing status page");
    } else {
        Serial.println("Returning to main display");
    }
}

unsigned long Display::getElapsedTime() const {
    if (!timerRunning) {
        return 0;
    } else if (timerPaused) {
        return timerPausedTime;
    } else {
        return millis() - timerStartTime;
    }
}
