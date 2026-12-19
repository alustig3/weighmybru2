#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

// Seeed XIAO ESP32S3
#define BOARD_NAME "XIAO ESP32S3"
#define HX711_DATA_PIN      5   // GPIO5 - HX711 Data pin
#define HX711_CLOCK_PIN     6   // GPIO6 - HX711 Clock pin  
#define TOUCH_TARE_PIN      3   // Left - tare / status
#define TOUCH_SLEEP_PIN     4   // Right - timer / sleep / wake
#define BATTERY_PIN         7   // GPIO7 - Battery voltage monitoring (ADC1_CH6)
#define I2C_SDA_PIN         8   // GPIO8 - I2C Data pin for display
#define I2C_SCL_PIN         9   // GPIO9 - I2C Clock pin for display

// Normally open switches connect the inputs to ground when pressed.
#define BUTTON_INPUT_MODE INPUT_PULLUP
#define BUTTON_PRESSED_LEVEL LOW

#define FLASH_SIZE_MB       8
#define BOARD_DESCRIPTION   "XIAO ESP32S3 with 8MB Flash"
#define HAS_WIFI            true
#define HAS_BLUETOOTH       true
#define HAS_PSRAM           true
#define HAS_TOUCH_SENSOR    true
#define ADC_RESOLUTION      12    // 12-bit ADC
#define PWM_RESOLUTION      8     // 8-bit PWM

#endif // BOARD_CONFIG_H