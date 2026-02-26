#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <time.h>

#include "Settings.h"
#include "CalendarManager.h"
#include "DisplayDriver.h"
#include "WebInterface.h"
#include "Config.h"
#include "ConfigMode.h"
#include "BuzzerDriver.h"

// Time settings
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 3600;
const int daylightOffset_sec = 0;

// Track recently reminded events to avoid re-triggering
static time_t lastRemindedEvents[3] = {0, 0, 0};
static int lastRemindedCount = 0;

bool alreadyReminded(time_t ts) {
    for (int i = 0; i < lastRemindedCount; i++) {
        if (lastRemindedEvents[i] == ts) return true;
    }
    return false;
}

void markReminded(time_t ts) {
    if (lastRemindedCount < 3) {
        lastRemindedEvents[lastRemindedCount++] = ts;
    } else {
        // Shift out oldest
        lastRemindedEvents[0] = lastRemindedEvents[1];
        lastRemindedEvents[1] = lastRemindedEvents[2];
        lastRemindedEvents[2] = ts;
    }
}

void clearOldReminders(time_t now) {
    // Remove entries for events that have already started (no longer relevant)
    int write = 0;
    for (int i = 0; i < lastRemindedCount; i++) {
        if (lastRemindedEvents[i] > now) {
            lastRemindedEvents[write++] = lastRemindedEvents[i];
        }
    }
    lastRemindedCount = write;
}

int findCalendarIndex(const String& calName) {
    for (int i = 0; i < 3; i++) {
        if (SystemSettings.calendarNames[i].length() > 0 && SystemSettings.calendarNames[i] == calName) {
            return i;
        }
    }
    return -1;
}

void checkMeetingReminders() {
    time_t now;
    time(&now);
    
    clearOldReminders(now);

    for (int i = 0; i < CalManager.eventCount; i++) {
        CalendarEvent& evt = CalManager.events[i];
        
        // Skip all-day events
        if (evt.isAllDay) continue;
        
        // Skip events that have already started
        if (evt.startTimestamp <= now) continue;
        
        // Find which calendar this event belongs to
        int calIdx = findCalendarIndex(evt.calendarName);
        if (calIdx < 0) continue;
        
        // Check if reminders are enabled for this calendar
        int advanceMin = SystemSettings.reminderAdvance[calIdx];
        if (advanceMin == 0) continue;
        
        // Check if we're in the reminder window
        time_t reminderTime = evt.startTimestamp - (advanceMin * 60);
        if (now >= reminderTime && now < evt.startTimestamp) {
            // Don't re-trigger for the same event
            if (alreadyReminded(evt.startTimestamp)) continue;
            
            Serial.printf("REMINDER: %s in %d minutes (calendar: %s)\n",
                evt.summary.c_str(), (int)((evt.startTimestamp - now) / 60), evt.calendarName.c_str());
            
            Buzzer.playTune(SystemSettings.reminderTune[calIdx]);
            markReminded(evt.startTimestamp);
            break;  // Only play one tune per minute tick
        }
        
        // Events are sorted by time — if this event's reminder is still in the future, stop
        if (reminderTime > now) break;
    }
}

void handleMinuteTasks() {
  Serial.println("\n--- MINUTE TASK: Starting ---");
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
      Serial.println("MINUTE TASK: ERROR - Failed to obtain time");
      return;
  }
  
  Serial.printf("MINUTE TASK: Current time %02d:%02d\n", timeinfo.tm_hour, timeinfo.tm_min);

  // Calculate sync intervals in minutes
  int ntpSyncMinutes = SystemSettings.ntpSyncInterval / 60;
  int calSyncMinutes = SystemSettings.calSyncInterval / 60;
  
  // Determine current minute of the day for interval checking
  int currentMinuteOfDay = timeinfo.tm_hour * 60 + timeinfo.tm_min;
  
  bool shouldSyncNtp = (ntpSyncMinutes > 0) && (currentMinuteOfDay % ntpSyncMinutes == 0);
  bool shouldSyncCal = (calSyncMinutes > 0) && (currentMinuteOfDay % calSyncMinutes == 0);
  
  bool heavySync = shouldSyncNtp || shouldSyncCal;
  
  if (heavySync) {
      Serial.println("MINUTE TASK: Triggering heavy sync...");
      
      if (shouldSyncNtp && WiFi.status() == WL_CONNECTED) {
          Serial.println("Syncing NTP...");
          configTime(SystemSettings.gmtOffsetSec, SystemSettings.dstOffsetSec, ntpServer);
      }
      
      if (shouldSyncCal) {
          CalManager.syncCalendar();
      }
      
      Display.displayFullUpdate();
  } else {
      Display.displayPartialUpdate();
  }

  if (SystemSettings.alarmEnabled && timeinfo.tm_hour == SystemSettings.alarmHour && timeinfo.tm_min == SystemSettings.alarmMinute) {
       Serial.println("MINUTE TASK: Alarm Triggered (Audio Disabled)");
  }

  // Check meeting reminders
  checkMeetingReminders();

  Serial.println("--- MINUTE TASK: Completed ---\n");
}

void setup(void) {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== Smart Clock Starting ===");
  
  // 1. Init Settings (Preferences)
  SystemSettings.begin();
  
  // 2. Init Buzzer
  Buzzer.init();
  
  // 3. Init Config Button early (before display to catch button during boot)
  ConfigMode.initButton();
  
  // 4. Init Display
  Display.init();
  
  // 5. Check if we should enter config mode
  // (device not configured yet OR config button held)
  if (ConfigMode.shouldEnterConfigMode()) {
    // This function will not return - it runs the config portal
    // and reboots when configuration is complete
    ConfigMode.runConfigMode();
  }
  
  // === Normal Boot Continues ===
  Display.showBootScreen();
  
  // 6. Init Calendar Manager (Memory Allocation)
  CalManager.init();
  
  // 7. WiFi Setup (using saved credentials)
  Display.updateBootStatus("Connecting WiFi...");
  WiFiManager wm;
  wm.setConfigPortalTimeout(180);
  
  wm.setAPCallback([](WiFiManager *myWiFiManager) {
    Serial.println("=== Config Portal ===");
    Display.showMessage("WiFi Setup", "Connect to 'Clock_AP'", "");
  });
  
  Serial.println("Connecting WiFi...");
  if(!wm.autoConnect("Clock_AP")) {
    Serial.println("WiFi failed!");
    Display.updateBootStatus("WiFi Connection Failed");
    delay(5000); // Give time to read message
    ESP.restart();
  }
  
  Serial.println("WiFi connected!");
  Display.updateBootStatus("WiFi Connected");

  // 8. Start Web Server
  Display.updateBootStatus("Starting Web Server...");
  WebUI.begin();
  Serial.println("Web Server started");

  // 9. Initial Time Sync (use settings for timezone)
  Serial.println("Syncing time...");
  Display.updateBootStatus("Syncing Time...");
  configTime(SystemSettings.gmtOffsetSec, SystemSettings.dstOffsetSec, ntpServer);
  
  struct tm timeinfo;
  int attempts = 0;
  while(!getLocalTime(&timeinfo) && attempts < 20) {
    delay(500);
    attempts++;
  }
  
  if(attempts < 20) {
    Serial.println("Time synced!");
    Display.updateBootStatus("Time Synced");
    
    bool hasCalendar = (SystemSettings.calendarURLs[0].length() > 0 || 
                        SystemSettings.calendarURLs[1].length() > 0 || 
                        SystemSettings.calendarURLs[2].length() > 0);
    
    if (!hasCalendar) {
        Serial.println("No calendars configured!");
        Display.showMessage("No Calendar Configured", "Connect to Web Interface", WiFi.localIP().toString());
        
        while(true) {
            WebUI.handleClient();
            delay(10);
        }
    }

    CalManager.syncCalendar(true); // Show progress on boot
    Display.displayFullUpdate();
    
  } else {
    Serial.println("Time sync failed!");
    Display.updateBootStatus("Time Sync Failed!");
  }
}

void loop() {
  static int previousMinute = -1;
  WebUI.handleClient();
  
  struct tm timeinfo;
  if(getLocalTime(&timeinfo)) {
      if (timeinfo.tm_min != previousMinute) {
          previousMinute = timeinfo.tm_min;
          handleMinuteTasks();
      }
  }
  delay(500);
}


