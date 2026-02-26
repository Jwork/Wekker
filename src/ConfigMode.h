#ifndef CONFIG_MODE_H
#define CONFIG_MODE_H

#include <Arduino.h>

class ConfigModeManager {
public:
    // Initialize config button GPIO
    void initButton();
    
    // Check if config button is held during boot
    bool isButtonHeld();
    
    // Check if we should enter config mode (not configured OR button held)
    bool shouldEnterConfigMode();
    
    // Enter and run config mode (does not return until config is saved)
    void runConfigMode();

private:
    // Start WiFi Access Point
    void startAccessPoint();
    
    // Setup WiFiManager with custom parameters
    void setupWiFiManager();
};

extern ConfigModeManager ConfigMode;

#endif
