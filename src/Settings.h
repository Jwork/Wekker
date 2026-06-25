#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>
#include <Preferences.h>

class Settings {
public:
    // WiFi credentials
    String wifiSSID;
    String wifiPassword;
    
    // Alarm settings
    int alarmHour;
    int alarmMinute;
    bool alarmEnabled;
    int alarmTune;         // buzzer tune 1–5
    
    // Calendar settings
    String calendarURLs[3];
    String calendarNames[3];
    
    // Per-calendar meeting reminder settings
    int reminderAdvance[3];   // minutes before event (0 = disabled, 1, 3, 5, 10, 15)
    int reminderTune[3];      // tune index 1-5
    
    // Web interface
    String webPassword;
    
    // Config mode settings
    bool isConfigured;
    String timezoneIANA;       // IANA timezone (e.g. "Europe/Amsterdam")
    int ntpSyncInterval;       // in seconds
    int calSyncInterval;       // in seconds

    void begin();
    void load();
    void saveWiFi();
    void saveAlarm();
    void saveCalendars();
    void saveReminders();
    void savePassword();
    void saveTimeSettings();
    void saveConfigured(bool configured);
    void clearAll();  // Factory reset

private:
    Preferences preferences;
};

extern Settings SystemSettings;

#endif
