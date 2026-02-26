#include "ConfigMode.h"
#include "Config.h"
#include "Settings.h"
#include "DisplayDriver.h"

#include <WiFi.h>
#include <WiFiManager.h>

ConfigModeManager ConfigMode;

// Custom WiFiManager parameters
WiFiManagerParameter* paramTimezone;
WiFiManagerParameter* paramNtpInterval;
WiFiManagerParameter* paramCalInterval;
WiFiManagerParameter* paramCal1Url;
WiFiManagerParameter* paramCal1Name;
WiFiManagerParameter* paramCal2Url;
WiFiManagerParameter* paramCal2Name;
WiFiManagerParameter* paramCal3Url;
WiFiManagerParameter* paramCal3Name;

// HTML for custom config page sections
const char* CUSTOM_HTML_HEAD = R"(
<style>
  body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; }
  .wrap { max-width: 95%; margin: 0 auto; padding: 10px; }
  input[type='text'], input[type='password'], select { 
    width: 100%; 
    padding: 12px; 
    margin: 8px 0; 
    box-sizing: border-box;
    font-size: 16px;
    border: 1px solid #ccc;
    border-radius: 4px;
  }
  label { font-weight: bold; display: block; margin-top: 15px; }
  h2 { color: #333; border-bottom: 2px solid #007bff; padding-bottom: 10px; }
  h3 { color: #555; margin-top: 25px; }
  .section { background: #f9f9f9; padding: 15px; margin: 15px 0; border-radius: 8px; }
  button, input[type='submit'] { 
    background: #007bff; 
    color: white; 
    padding: 15px 30px; 
    border: none; 
    border-radius: 4px; 
    font-size: 18px;
    cursor: pointer;
    width: 100%;
    margin-top: 20px;
  }
  button:hover, input[type='submit']:hover { background: #0056b3; }
  .info { background: #e7f3ff; padding: 10px; border-radius: 4px; margin: 10px 0; font-size: 14px; }
</style>
)";

const char* CUSTOM_HTML_BEFORE_PARAMS = R"(
<h2>JK Smart Clock Setup</h2>
<div class='info'>Configure your clock settings below. WiFi credentials are required.</div>

<div class='section'>
<h3>Time Settings</h3>
)";

const char* CUSTOM_HTML_AFTER_TIMEZONE = R"(
</div>

<div class='section'>
<h3>Calendar Settings</h3>
<p style='font-size:14px;color:#666;'>Enter iCal URLs (Google Calendar, Outlook, etc.)</p>
)";

const char* CUSTOM_HTML_AFTER_PARAMS = R"(
</div>
)";

// Timezone options HTML
const char* TIMEZONE_SELECT = R"(
<label for='tz'>Timezone</label>
<select name='tz' id='tz'>
  <option value='-43200'>UTC-12:00 (Baker Island)</option>
  <option value='-39600'>UTC-11:00 (Samoa)</option>
  <option value='-36000'>UTC-10:00 (Hawaii)</option>
  <option value='-32400'>UTC-09:00 (Alaska)</option>
  <option value='-28800'>UTC-08:00 (Pacific Time)</option>
  <option value='-25200'>UTC-07:00 (Mountain Time)</option>
  <option value='-21600'>UTC-06:00 (Central Time)</option>
  <option value='-18000'>UTC-05:00 (Eastern Time)</option>
  <option value='-14400'>UTC-04:00 (Atlantic Time)</option>
  <option value='-10800'>UTC-03:00 (Buenos Aires)</option>
  <option value='-7200'>UTC-02:00 (Mid-Atlantic)</option>
  <option value='-3600'>UTC-01:00 (Azores)</option>
  <option value='0'>UTC+00:00 (London, Dublin)</option>
  <option value='3600' selected>UTC+01:00 (Amsterdam, Berlin, Paris)</option>
  <option value='7200'>UTC+02:00 (Cairo, Athens)</option>
  <option value='10800'>UTC+03:00 (Moscow, Istanbul)</option>
  <option value='14400'>UTC+04:00 (Dubai)</option>
  <option value='18000'>UTC+05:00 (Karachi)</option>
  <option value='19800'>UTC+05:30 (Mumbai)</option>
  <option value='21600'>UTC+06:00 (Dhaka)</option>
  <option value='25200'>UTC+07:00 (Bangkok)</option>
  <option value='28800'>UTC+08:00 (Singapore, Beijing)</option>
  <option value='32400'>UTC+09:00 (Tokyo, Seoul)</option>
  <option value='36000'>UTC+10:00 (Sydney)</option>
  <option value='39600'>UTC+11:00 (Solomon Islands)</option>
  <option value='43200'>UTC+12:00 (Auckland)</option>
</select>
)";

// Interval options HTML
const char* NTP_INTERVAL_SELECT = R"(
<label for='ntp_int'>NTP Sync Interval</label>
<select name='ntp_int' id='ntp_int'>
  <option value='1800' selected>Every 30 minutes</option>
  <option value='3600'>Every 1 hour</option>
  <option value='21600'>Every 6 hours</option>
  <option value='86400'>Every 24 hours</option>
</select>
)";

const char* CAL_INTERVAL_SELECT = R"(
<label for='cal_int'>Calendar Sync Interval</label>
<select name='cal_int' id='cal_int'>
  <option value='1800' selected>Every 30 minutes</option>
  <option value='3600'>Every 1 hour</option>
  <option value='21600'>Every 6 hours</option>
  <option value='86400'>Every 24 hours</option>
</select>
)";

void ConfigModeManager::initButton() {
    pinMode(CONFIG_BUTTON_PIN, INPUT_PULLUP);
    Serial.printf("Config button initialized on GPIO %d\n", CONFIG_BUTTON_PIN);
}

bool ConfigModeManager::isButtonHeld() {
    // Check if button is pressed (LOW = pressed with pullup)
    if (digitalRead(CONFIG_BUTTON_PIN) == LOW) {
        Serial.println("Config button pressed, checking hold duration...");
        
        unsigned long startTime = millis();
        
        // Wait for either button release or hold threshold
        while (digitalRead(CONFIG_BUTTON_PIN) == LOW) {
            if (millis() - startTime >= CONFIG_BUTTON_HOLD_MS) {
                Serial.println("Config button held for required duration!");
                return true;
            }
            delay(50);
        }
        
        Serial.println("Config button released before threshold");
    }
    
    return false;
}

bool ConfigModeManager::shouldEnterConfigMode() {
    // Check 1: Device not configured yet (first boot)
    if (!SystemSettings.isConfigured) {
        Serial.println("Device not configured - entering config mode");
        return true;
    }
    
    // Check 2: Config button held during boot
    if (isButtonHeld()) {
        Serial.println("Config button held - entering config mode");
        return true;
    }
    
    return false;
}

void saveConfigCallback() {
    Serial.println("=== Save Config Callback ===");
    
    // Save timezone from the HTML select
    // Note: WiFiManager doesn't directly support <select>, we use a hidden input trick
    // For now, we'll handle this in the web server callback
}

void configModeCallback(WiFiManager *wm) {
    Serial.println("=== Entered Config Portal ===");
    Serial.printf("AP IP: %s\n", WiFi.softAPIP().toString().c_str());
}

void ConfigModeManager::runConfigMode() {
    Serial.println("\n========================================");
    Serial.println("      ENTERING CONFIG MODE");
    Serial.println("========================================\n");
    
    // Show config screen on display
    Display.showConfigModeScreen();
    
    // Create WiFiManager instance
    WiFiManager wm;
    
    // Set dark theme and mobile-friendly settings
    wm.setCustomHeadElement(CUSTOM_HTML_HEAD);
    wm.setTitle("JK Smart Clock");
    
    // Set callbacks
    wm.setAPCallback(configModeCallback);
    
    // Set config portal timeout to 0 (no timeout - wait forever)
    wm.setConfigPortalTimeout(0);
    
    // Enable captive portal popup
    wm.setCaptivePortalEnable(true);
    
    // Create custom parameters with labels included in HTML
    // We use custom HTML to create proper dropdowns since WiFiManager only supports text inputs natively
    
    // Build timezone parameter with select HTML
    String tzHtml = String(CUSTOM_HTML_BEFORE_PARAMS) + String(TIMEZONE_SELECT);
    WiFiManagerParameter customTzHtml(tzHtml.c_str());
    wm.addParameter(&customTzHtml);
    
    // NTP interval parameter with select  
    WiFiManagerParameter customNtpHtml(NTP_INTERVAL_SELECT);
    wm.addParameter(&customNtpHtml);
    
    // Cal interval parameter with select
    String calIntHtml = String(CAL_INTERVAL_SELECT) + String(CUSTOM_HTML_AFTER_TIMEZONE);
    WiFiManagerParameter customCalIntHtml(calIntHtml.c_str());
    wm.addParameter(&customCalIntHtml);
    
    // Calendar URL fields
    paramCal1Name = new WiFiManagerParameter("cal1_name", "Calendar 1 Name", SystemSettings.calendarNames[0].c_str(), 64);
    paramCal1Url = new WiFiManagerParameter("cal1_url", "Calendar 1 URL", SystemSettings.calendarURLs[0].c_str(), 256);
    wm.addParameter(paramCal1Name);
    wm.addParameter(paramCal1Url);
    
    paramCal2Name = new WiFiManagerParameter("cal2_name", "Calendar 2 Name", SystemSettings.calendarNames[1].c_str(), 64);
    paramCal2Url = new WiFiManagerParameter("cal2_url", "Calendar 2 URL", SystemSettings.calendarURLs[1].c_str(), 256);
    wm.addParameter(paramCal2Name);
    wm.addParameter(paramCal2Url);
    
    paramCal3Name = new WiFiManagerParameter("cal3_name", "Calendar 3 Name", SystemSettings.calendarNames[2].c_str(), 64);
    paramCal3Url = new WiFiManagerParameter("cal3_url", "Calendar 3 URL", SystemSettings.calendarURLs[2].c_str(), 256);
    wm.addParameter(paramCal3Name);
    wm.addParameter(paramCal3Url);
    
    // End section HTML
    WiFiManagerParameter customEndHtml(CUSTOM_HTML_AFTER_PARAMS);
    wm.addParameter(&customEndHtml);
    
    // Set save params callback to extract custom select values
    wm.setSaveParamsCallback([&wm]() {
        Serial.println("=== Saving Parameters ===");
        
        // Get custom parameters
        String cal1Name = wm.server->arg("cal1_name");
        String cal1Url = wm.server->arg("cal1_url");
        String cal2Name = wm.server->arg("cal2_name");
        String cal2Url = wm.server->arg("cal2_url");
        String cal3Name = wm.server->arg("cal3_name");
        String cal3Url = wm.server->arg("cal3_url");
        
        // Get select values
        String tzValue = wm.server->arg("tz");
        String ntpIntValue = wm.server->arg("ntp_int");
        String calIntValue = wm.server->arg("cal_int");
        
        Serial.printf("Timezone: %s\n", tzValue.c_str());
        Serial.printf("NTP Interval: %s\n", ntpIntValue.c_str());
        Serial.printf("Cal Interval: %s\n", calIntValue.c_str());
        Serial.printf("Cal1: %s - %s\n", cal1Name.c_str(), cal1Url.c_str());
        Serial.printf("Cal2: %s - %s\n", cal2Name.c_str(), cal2Url.c_str());
        Serial.printf("Cal3: %s - %s\n", cal3Name.c_str(), cal3Url.c_str());
        
        // Save to settings
        if (tzValue.length() > 0) {
            SystemSettings.gmtOffsetSec = tzValue.toInt();
        }
        if (ntpIntValue.length() > 0) {
            SystemSettings.ntpSyncInterval = ntpIntValue.toInt();
        }
        if (calIntValue.length() > 0) {
            SystemSettings.calSyncInterval = calIntValue.toInt();
        }
        
        SystemSettings.calendarNames[0] = cal1Name;
        SystemSettings.calendarURLs[0] = cal1Url;
        SystemSettings.calendarNames[1] = cal2Name;
        SystemSettings.calendarURLs[1] = cal2Url;
        SystemSettings.calendarNames[2] = cal3Name;
        SystemSettings.calendarURLs[2] = cal3Url;
        
        // Persist settings
        SystemSettings.saveTimeSettings();
        SystemSettings.saveCalendars();
        SystemSettings.saveConfigured(true);
        
        Serial.println("Settings saved successfully!");
    });
    
    // Start the config portal - this blocks until WiFi is configured
    Serial.printf("Starting config portal with SSID: %s\n", CONFIG_MODE_SSID);
    
    bool connected = wm.startConfigPortal(CONFIG_MODE_SSID);
    
    if (connected) {
        Serial.println("WiFi connected successfully!");
        Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
        
        // Clean up dynamic allocations
        delete paramCal1Name;
        delete paramCal1Url;
        delete paramCal2Name;
        delete paramCal2Url;
        delete paramCal3Name;
        delete paramCal3Url;
        
        // Reboot to start normal operation
        Serial.println("Rebooting to apply settings...");
        delay(1000);
        ESP.restart();
    } else {
        Serial.println("Config portal failed or timed out");
        // Stay in config mode - restart portal
        ESP.restart();
    }
}
