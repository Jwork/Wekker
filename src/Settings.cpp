#include "Settings.h"
#include "Config.h"

Settings SystemSettings;

void Settings::begin() {
    // Open preferences with namespace "clock"
    // RW mode (false)
    preferences.begin("clock", false);
    load();
}

void Settings::load() {
    Serial.println("Loading settings...");
    
    // Check if device is configured
    isConfigured = preferences.getBool("configured", false);
    Serial.printf("Loaded isConfigured: %d\n", isConfigured);
    
    // WiFi credentials
    wifiSSID = preferences.getString("wifi_ssid", "");
    wifiPassword = preferences.getString("wifi_pass", "");
    Serial.printf("Loaded WiFi SSID: %s\n", wifiSSID.c_str());
    
    alarmHour = preferences.getInt("alarm_h", 7);
    Serial.printf("Loaded Alarm Hour: %d\n", alarmHour);
    
    alarmMinute = preferences.getInt("alarm_m", 0);
    Serial.printf("Loaded Alarm Minute: %d\n", alarmMinute);
    
    alarmEnabled = preferences.getBool("alarm_on", false);
    Serial.printf("Loaded Alarm Enabled: %d\n", alarmEnabled);

    alarmTune = preferences.getInt("alarm_tune", 1);
    Serial.printf("Loaded Alarm Tune: %d\n", alarmTune);

    // Time settings
    timezoneIANA = preferences.getString("tz_iana", "Europe/Amsterdam");
    Serial.printf("Loaded Timezone: %s\n", timezoneIANA.c_str());
    
    ntpSyncInterval = preferences.getInt("ntp_interval", DEFAULT_NTP_SYNC_INTERVAL);
    Serial.printf("Loaded NTP Sync Interval: %d\n", ntpSyncInterval);
    
    calSyncInterval = preferences.getInt("cal_interval", DEFAULT_CAL_SYNC_INTERVAL);
    Serial.printf("Loaded Calendar Sync Interval: %d\n", calSyncInterval);

    // Calendars
    Serial.println("Loading Calendars...");
    calendarURLs[0] = preferences.getString("cal1", "");
    calendarNames[0] = preferences.getString("name1", "");
    
    calendarURLs[1] = preferences.getString("cal2", "");
    calendarNames[1] = preferences.getString("name2", "");
    
    calendarURLs[2] = preferences.getString("cal3", "");
    calendarNames[2] = preferences.getString("name3", "");
    
    // Meeting reminder settings (per calendar)
    Serial.println("Loading Reminder Settings...");
    reminderAdvance[0] = preferences.getInt("rem_adv1", 0);
    reminderAdvance[1] = preferences.getInt("rem_adv2", 0);
    reminderAdvance[2] = preferences.getInt("rem_adv3", 0);
    reminderTune[0] = preferences.getInt("rem_tune1", 1);
    reminderTune[1] = preferences.getInt("rem_tune2", 1);
    reminderTune[2] = preferences.getInt("rem_tune3", 1);
    Serial.printf("Loaded Reminders: [%d/%d] [%d/%d] [%d/%d]\n",
        reminderAdvance[0], reminderTune[0],
        reminderAdvance[1], reminderTune[1],
        reminderAdvance[2], reminderTune[2]);

    Serial.println("Loading Password...");
    if (!preferences.isKey("web_pass")) {
        Serial.println("Password not found, setting default.");
        preferences.putString("web_pass", "admin");
        webPassword = "admin";
    } else {
        webPassword = preferences.getString("web_pass", "admin");
    }
    
    Serial.println("Settings loaded successfully.");
    Serial.flush();
}

void Settings::saveWiFi() {
    preferences.putString("wifi_ssid", wifiSSID);
    preferences.putString("wifi_pass", wifiPassword);
}

void Settings::saveAlarm() {
    preferences.putInt("alarm_h", alarmHour);
    preferences.putInt("alarm_m", alarmMinute);
    preferences.putBool("alarm_on", alarmEnabled);
    preferences.putInt("alarm_tune", alarmTune);
}

void Settings::saveCalendars() {
    preferences.putString("cal1", calendarURLs[0]);
    preferences.putString("name1", calendarNames[0]);
    preferences.putString("cal2", calendarURLs[1]);
    preferences.putString("name2", calendarNames[1]);
    preferences.putString("cal3", calendarURLs[2]);
    preferences.putString("name3", calendarNames[2]);
}

void Settings::saveReminders() {
    preferences.putInt("rem_adv1", reminderAdvance[0]);
    preferences.putInt("rem_adv2", reminderAdvance[1]);
    preferences.putInt("rem_adv3", reminderAdvance[2]);
    preferences.putInt("rem_tune1", reminderTune[0]);
    preferences.putInt("rem_tune2", reminderTune[1]);
    preferences.putInt("rem_tune3", reminderTune[2]);
}

void Settings::savePassword() {
    preferences.putString("web_pass", webPassword);
}

void Settings::saveTimeSettings() {
    preferences.putString("tz_iana", timezoneIANA);
    preferences.putInt("ntp_interval", ntpSyncInterval);
    preferences.putInt("cal_interval", calSyncInterval);
}

void Settings::saveConfigured(bool configured) {
    isConfigured = configured;
    preferences.putBool("configured", configured);
}

void Settings::clearAll() {
    Serial.println("Clearing all settings (factory reset)...");
    preferences.clear();
    load();  // Reload defaults
}
