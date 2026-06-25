#ifndef ADVANCED_MENU_H
#define ADVANCED_MENU_H

#include <Arduino.h>
#include <WebServer.h>

// Forward declaration — the clock task handle is set by main.cpp
extern TaskHandle_t clockTaskHandle;

class AdvancedMenuManager {
public:
    // State
    volatile bool isActive;
    volatile bool exitRequested;

    AdvancedMenuManager();

    // Called from main.cpp setup() to create the FreeRTOS task (starts suspended)
    void createTask();

    // Enter Advanced Menu mode (called from clock task context)
    //   staConnected = true  → use WIFI_AP_STA (keep STA alive)
    //   staConnected = false → use WIFI_AP only (first boot)
    void enterFromClockTask(bool staConnected);

private:
    TaskHandle_t _taskHandle;
    WebServer* _server;
    bool _hadStaConnection;
    unsigned long _lastClientTime;
    unsigned long _lastTimeoutCheck;
    bool _everHadClient;

    // FreeRTOS task function (static so it can be passed to xTaskCreate)
    static void taskFunction(void* param);

    // Internal loop that runs while Advanced Menu is active
    void taskLoop();

    // WiFi AP management
    void startAP();
    void stopAP();

    // Web server setup & handlers
    void setupWebServer();
    void stopWebServer();
    void handleRoot();
    void handleSave();
    void handleScan();
    void handleTestBuzzer();
    void handleStatus();
    void handleReboot();
    void handlePing();

    // Build the HTML config page
    String buildConfigPage();

    // Returns false (and sends 401) if the request is not authenticated.
    // Always returns true in AP mode (no password needed on a private network).
    bool requireAuth();

    // Exit back to clock mode
    void exitToClockMode();
};

extern AdvancedMenuManager AdvancedMenu;

#endif
