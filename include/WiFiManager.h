#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <WiFi.h>
#include <Preferences.h>
#include <ESPmDNS.h>

// Configuration for SuperMini antenna fix
// Set to true to enable maximum power mode for boards with poor antenna design
#define ENABLE_SUPERMINI_ANTENNA_FIX true

void saveWiFiCredentials(const char* ssid, const char* password);
void clearWiFiCredentials(); // Clear stored WiFi credentials
bool loadWiFiCredentialsFromEEPROM(); // Load and cache WiFi credentials from EEPROM
String getStoredSSID();
String getStoredPassword();
// Start web/ESP-NOW services only when the radio is available.
void setupWiFi(void (*onStarted)(), void (*onStopping)());
void stopWiFi(); // Shutdown without changing the saved preference
void setupmDNS(); // Setup mDNS for weighmybru.local hostname
void printWiFiStatus(); // Print detailed WiFi status for debugging
void maintainWiFi(); // Periodic WiFi maintenance to ensure AP stability
bool attemptSTAConnection(const char* ssid, const char* password); // Attempt STA connection and switch from AP mode
void switchToAPMode(); // Switch back to AP mode if STA connection fails
int getWiFiSignalStrength(); // Get current WiFi signal strength in dBm
String getWiFiSignalQuality(); // Get WiFi signal quality description
String getWiFiConnectionInfo(); // Get detailed WiFi connection information
String scanWiFiNetworks(); // Scan for available WiFi networks and return JSON

// WiFi Power Management
bool isWiFiEnabled(); // Check if WiFi is currently enabled
void enableWiFi(); // Enable WiFi and restore previous mode
void disableWiFi(); // Disable WiFi completely to save battery
void toggleWiFi(); // Toggle WiFi on/off
bool loadWiFiEnabledState(); // Load WiFi enabled state from preferences
void saveWiFiEnabledState(bool enabled); // Save WiFi enabled state to preferences
void resetWiFiEnabledState(); // Clear WiFi state from all storage (debug function)

#endif
