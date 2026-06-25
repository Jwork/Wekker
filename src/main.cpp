#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include "Settings.h"
#include "CalendarManager.h"
#include "DisplayDriver.h"
#include "Config.h"
#include "AdvancedMenu.h"
#include "BuzzerDriver.h"

// FreeRTOS handle for the clock task (Arduino's loopTask)
TaskHandle_t clockTaskHandle = nullptr;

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

// ─── IANA → POSIX timezone string lookup ─────────────────────────────────────────────
static String ianaToPositix(const String& iana) {
    if (iana == "Africa/Cairo")          return "EET-2EEST,M4.5.5/0,M10.5.5/1";
    if (iana == "Africa/Casablanca")     return "<+01>-1";
    if (iana == "Africa/Johannesburg")   return "SAST-2";
    if (iana == "Africa/Lagos")          return "WAT-1";
    if (iana == "Africa/Nairobi")        return "EAT-3";
    if (iana == "America/Anchorage")     return "AKST9AKDT,M3.2.0,M11.1.0";
    if (iana == "America/Argentina/Buenos_Aires") return "<-03>3";
    if (iana == "America/Bogota")        return "<-05>5";
    if (iana == "America/Chicago")       return "CST6CDT,M3.2.0,M11.1.0";
    if (iana == "America/Denver")        return "MST7MDT,M3.2.0,M11.1.0";
    if (iana == "America/Halifax")       return "AST4ADT,M3.2.0,M11.1.0";
    if (iana == "America/Los_Angeles")   return "PST8PDT,M3.2.0,M11.1.0";
    if (iana == "America/Mexico_City")   return "CST6CDT,M4.1.0,M10.5.0";
    if (iana == "America/New_York")      return "EST5EDT,M3.2.0,M11.1.0";
    if (iana == "America/Phoenix")       return "MST7";
    if (iana == "America/Santiago")      return "<-04>4<-03>,M9.1.6/24,M4.1.6/24";
    if (iana == "America/Sao_Paulo")     return "<-03>3";
    if (iana == "America/St_Johns")      return "NST3:30NDT,M3.2.0,M11.1.0";
    if (iana == "America/Toronto")       return "EST5EDT,M3.2.0,M11.1.0";
    if (iana == "America/Vancouver")     return "PST8PDT,M3.2.0,M11.1.0";
    if (iana == "Asia/Baghdad")          return "<+03>-3";
    if (iana == "Asia/Bangkok")          return "<+07>-7";
    if (iana == "Asia/Colombo")          return "<+0530>-5:30";
    if (iana == "Asia/Dhaka")            return "<+06>-6";
    if (iana == "Asia/Dubai")            return "<+04>-4";
    if (iana == "Asia/Hong_Kong")        return "HKT-8";
    if (iana == "Asia/Istanbul")         return "<+03>-3";
    if (iana == "Asia/Jakarta")          return "WIB-7";
    if (iana == "Asia/Karachi")          return "PKT-5";
    if (iana == "Asia/Kolkata")          return "IST-5:30";
    if (iana == "Asia/Kuala_Lumpur")     return "<+08>-8";
    if (iana == "Asia/Manila")           return "<+08>-8";
    if (iana == "Asia/Riyadh")           return "<+03>-3";
    if (iana == "Asia/Seoul")            return "KST-9";
    if (iana == "Asia/Shanghai")         return "CST-8";
    if (iana == "Asia/Singapore")        return "<+08>-8";
    if (iana == "Asia/Taipei")           return "CST-8";
    if (iana == "Asia/Tehran")           return "<+0330>-3:30<+0430>,80/0,264/0";
    if (iana == "Asia/Tokyo")            return "JST-9";
    if (iana == "Atlantic/Azores")       return "<-01>1AZOST,M3.5.0/0,M10.5.0/1";
    if (iana == "Atlantic/Reykjavik")    return "GMT0";
    if (iana == "Australia/Adelaide")    return "ACST-9:30ACDT,M10.1.0,M4.1.0/3";
    if (iana == "Australia/Brisbane")    return "AEST-10";
    if (iana == "Australia/Darwin")      return "ACST-9:30";
    if (iana == "Australia/Hobart")      return "AEST-10AEDT,M10.1.0,M4.1.0/3";
    if (iana == "Australia/Melbourne")   return "AEST-10AEDT,M10.1.0,M4.1.0/3";
    if (iana == "Australia/Perth")       return "AWST-8";
    if (iana == "Australia/Sydney")      return "AEST-10AEDT,M10.1.0,M4.1.0/3";
    if (iana == "Europe/Amsterdam")      return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Athens")         return "EET-2EEST,M3.5.0/3,M10.5.0/4";
    if (iana == "Europe/Belgrade")       return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Berlin")         return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Brussels")       return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Bucharest")      return "EET-2EEST,M3.5.0/3,M10.5.0/4";
    if (iana == "Europe/Budapest")       return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Copenhagen")     return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Dublin")         return "IST-1GMT0,M10.5.0,M3.5.0/1";
    if (iana == "Europe/Helsinki")       return "EET-2EEST,M3.5.0/3,M10.5.0/4";
    if (iana == "Europe/Kyiv")           return "EET-2EEST,M3.5.0/3,M10.5.0/4";
    if (iana == "Europe/Lisbon")         return "WET0WEST,M3.5.0/1,M10.5.0";
    if (iana == "Europe/London")         return "GMT0BST,M3.5.0/1,M10.5.0";
    if (iana == "Europe/Madrid")         return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Moscow")         return "MSK-3";
    if (iana == "Europe/Oslo")           return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Paris")          return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Prague")         return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Rome")           return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Stockholm")      return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Vienna")         return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Warsaw")         return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Europe/Zurich")         return "CET-1CEST,M3.5.0,M10.5.0/3";
    if (iana == "Pacific/Auckland")      return "NZST-12NZDT,M9.5.0,M4.1.0/3";
    if (iana == "Pacific/Fiji")          return "<+12>-12";
    if (iana == "Pacific/Guam")          return "ChST-10";
    if (iana == "Pacific/Honolulu")      return "HST10";
    return "UTC0"; // fallback
}

static void applyTimezone(const String& iana) {
    String posix = ianaToPositix(iana);
    setenv("TZ", posix.c_str(), 1);
    tzset();
    Serial.printf("[TZ] %s \u2192 %s\n", iana.c_str(), posix.c_str());
}

// Sync NTP and apply timezone. configTime() internally resets TZ to UTC0,
// so applyTimezone() must always run after the sync wait.
// Returns true if time was obtained from NTP, false on timeout/no-wifi.
static bool syncNTP(int maxAttempts = 20) {
    if (WiFi.status() == WL_CONNECTED) {
        configTime(0, 0, NTP_SERVER);
        struct tm t;
        int attempts = 0;
        while (!getLocalTime(&t) && attempts < maxAttempts) {
            delay(500);
            attempts++;
        }
        applyTimezone(SystemSettings.timezoneIANA);
        if (attempts < maxAttempts) {
            getLocalTime(&t);
            char buf[32];
            strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
            Serial.printf("[NTP] Synced: %s\n", buf);
            return true;
        }
        Serial.println("[NTP] Sync timeout");
        return false;
    }
    applyTimezone(SystemSettings.timezoneIANA); // no WiFi — still apply stored TZ
    Serial.println("[NTP] Skipped (no WiFi)");
    return false;
}

// ─── Called by AdvancedMenu after returning to clock mode ──────────────────
void resyncAfterMenuExit() {
  Serial.println("[RESYNC] Re-syncing after Advanced Menu exit");

  // Reconnect WiFi if credentials may have changed
  if (WiFi.status() != WL_CONNECTED && SystemSettings.wifiSSID.length() > 0) {
    Serial.printf("[RESYNC] Reconnecting WiFi to %s\n", SystemSettings.wifiSSID.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.begin(SystemSettings.wifiSSID.c_str(), SystemSettings.wifiPassword.c_str());
    unsigned long timeout = millis() + 15000UL;
    while (WiFi.status() != WL_CONNECTED && millis() < timeout) {
      delay(250);
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("[RESYNC] WiFi reconnected, IP: %s\n", WiFi.localIP().toString().c_str());
    } else {
      Serial.println("[RESYNC] WiFi reconnect failed");
    }
  }

  // Update timezone and sync NTP
  syncNTP(30);

  // Re-sync calendars
  CalManager.syncCalendar();

  Serial.println("[RESYNC] Complete");
}

void handleMinuteTasks() {
  Serial.println("\n--- MINUTE TASK: Starting ---");
  
  struct tm minuteTm;
  if (!getLocalTime(&minuteTm)) {
    Serial.println("MINUTE TASK: Failed to get local time");
    return;
  }
  uint8_t curHour = minuteTm.tm_hour;
  uint8_t curMin  = minuteTm.tm_min;
  Serial.printf("MINUTE TASK: Current time %02d:%02d\n", curHour, curMin);

  // Calculate sync intervals in minutes
  int ntpSyncMinutes = SystemSettings.ntpSyncInterval / 60;
  int calSyncMinutes = SystemSettings.calSyncInterval / 60;
  
  // Determine current minute of the day for interval checking
  int currentMinuteOfDay = curHour * 60 + curMin;
  
  bool shouldSyncNtp = (ntpSyncMinutes > 0) && (currentMinuteOfDay % ntpSyncMinutes == 0);
  bool shouldSyncCal = (calSyncMinutes > 0) && (currentMinuteOfDay % calSyncMinutes == 0);
  
  bool heavySync = shouldSyncNtp || shouldSyncCal;
  
  if (heavySync) {
      Serial.println("MINUTE TASK: Triggering heavy sync...");
      
      if (shouldSyncNtp && WiFi.status() == WL_CONNECTED) {
          Serial.println("Syncing NTP...");
          syncNTP();
      }
      
      if (shouldSyncCal) {
          CalManager.syncCalendar();
      }

      Display.eventScrollOffset = 0; // reset scroll position after any sync
      Display.displayFullUpdate();
  } else {
      Display.displayPartialUpdate();
  }

  if (SystemSettings.alarmEnabled && curHour == SystemSettings.alarmHour && curMin == SystemSettings.alarmMinute) {
      Serial.println("MINUTE TASK: Alarm Triggered");
      Buzzer.playTune(SystemSettings.alarmTune);
  }

  // Check meeting reminders
  checkMeetingReminders();

  Serial.println("--- MINUTE TASK: Completed ---\n");
}

// ─── Menu mode (blocking loop, called from the main loop on center button press) ───

void runMenuMode() {
    Serial.println("\n[MENU] === Entering menu mode ===");
    int selected = 0;
    Display.showMenuScreen(selected);

    Serial.printf("[MENU] GPIO levels at entry — UP=%d  DOWN=%d  CENTER=%d\n",
        digitalRead(BTN_UP_PIN), digitalRead(BTN_DOWN_PIN), digitalRead(BTN_CENTER_PIN));

    // Wait for active buttons to physically release before the menu inner
    // loop starts. Cap at 500 ms to avoid a hang if a pin is stuck.
    unsigned long releaseDeadline = millis() + 500UL;
    while (millis() < releaseDeadline) {
        if (digitalRead(BTN_CENTER_PIN) == HIGH &&
            digitalRead(BTN_DOWN_PIN)   == HIGH) break;
        delay(10);
    }
    delay(BTN_DEBOUNCE_MS);

    unsigned long menuStart   = millis();
    const unsigned long MENU_TIMEOUT_MS = 30000UL;

    bool lastUp     = (bool)digitalRead(BTN_UP_PIN);
    bool lastDown   = (bool)digitalRead(BTN_DOWN_PIN);
    bool lastCenter = (bool)digitalRead(BTN_CENTER_PIN);
    Serial.println("[MENU] Inner loop running — timeout 30 s");

    while (millis() - menuStart < MENU_TIMEOUT_MS) {
        bool curUp     = (bool)digitalRead(BTN_UP_PIN);
        bool curDown   = (bool)digitalRead(BTN_DOWN_PIN);
        bool curCenter = (bool)digitalRead(BTN_CENTER_PIN);

        if (!curUp && lastUp) {
            if (selected > 0) {
                selected--;
                Display.showMenuScreen(selected, false);
            }
            menuStart = millis();
        }
        if (!curDown && lastDown) {
            if (selected < 3) {
                selected++;
                Display.showMenuScreen(selected, false);
            }
            menuStart = millis();
        }
        if (!curCenter && lastCenter) {
            Serial.printf("[MENU] CENTER edge — executing item %d\n", selected);
            if (selected == 0) {
                // Refresh screen — fix stuck pixels / ghosting
                Display.displayRefreshCycle();
            } else if (selected == 1) {
                // Restart
                ESP.restart();
            } else if (selected == 2) {
                // Advanced Menu — hand off to AdvancedMenu FreeRTOS task
                Serial.println("[MENU] Entering Advanced Menu");
                bool staConnected = (WiFi.status() == WL_CONNECTED);
                AdvancedMenu.enterFromClockTask(staConnected);
                // When we return here, the clock task has been resumed
                // and resyncAfterMenuExit() has already been called by AdvancedMenu
                Serial.println("[MENU] Returned from Advanced Menu");
                Display.eventScrollOffset = 0;
                Display.displayFullUpdate();
                return;
            } else if (selected == 3) {
                // Factory Reset — wipe all settings and reboot
                Serial.println("[MENU] FACTORY RESET triggered.");
                Display.showMessage("Factory Reset", "Clearing settings...", "Please wait");
                SystemSettings.clearAll();   // erase all app settings + WiFi creds from NVS
                delay(1500);
                ESP.restart();
            }
            Serial.println("[MENU] Action done — exiting menu mode");
            return;
        }

        lastUp     = curUp;
        lastDown   = curDown;
        lastCenter = curCenter;

        // Heartbeat every 5 s
        static unsigned long lastMenuHb = 0;
        if (millis() - lastMenuHb > 5000) {
            Serial.printf("[MENU] alive — selected=%d  remaining=%lus\n",
                selected, (MENU_TIMEOUT_MS - (millis() - menuStart)) / 1000UL);
            lastMenuHb = millis();
        }

        delay(BTN_DEBOUNCE_MS);
    }

    // Timeout: restore normal display
    Serial.println("[MENU] Timed out — restoring normal display.");
    Display.eventScrollOffset = 0;
    Display.displayFullUpdate();
}

void setup(void) {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== Smart Clock Starting ===");

  // Capture the Arduino loopTask handle so AdvancedMenu can suspend/resume it
  clockTaskHandle = xTaskGetCurrentTaskHandle();

  // 1. Init Settings (Preferences)
  SystemSettings.begin();
  
  // 2. Init Buzzer
  Buzzer.init();

  // 3. Init Navigation Buttons (active-LOW with internal pull-ups)
  pinMode(BTN_UP_PIN,     INPUT_PULLUP);
  pinMode(BTN_DOWN_PIN,   INPUT_PULLUP);
  pinMode(BTN_CENTER_PIN, INPUT_PULLUP);
  
  // 4. Init Display
  Display.init();

  // 5. Init Calendar Manager (memory allocation must happen before any sync)
  CalManager.init();

  // 6. First-boot check: no WiFi credentials → enter Advanced Menu and loop until saved
  if (SystemSettings.wifiSSID.length() == 0) {
    Serial.println("No WiFi credentials — entering Advanced Menu for first-time setup");
    AdvancedMenu.createTask();
    do {
      Display.showConfigModeScreen();
      AdvancedMenu.enterFromClockTask(false);
      // If user timed out / exited without saving, loop back and re-enter
      if (SystemSettings.wifiSSID.length() == 0) {
        Serial.println("[setup] No credentials saved yet — re-entering Advanced Menu");
      }
    } while (SystemSettings.wifiSSID.length() == 0);
    Serial.println("[setup] Credentials saved — continuing boot");
  }
  
  // === Normal Boot Continues ===
  Display.showBootScreen();
  
  // (CalManager already initialized above)
  
  // 7. WiFi Setup (connect if not already connected from resyncAfterMenuExit)
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi already connected (IP: %s)\n", WiFi.localIP().toString().c_str());
    Display.updateBootStatus("WiFi Connected");
  } else {
    Display.updateBootStatus("Connecting WiFi...");
    Serial.printf("Connecting to WiFi SSID: %s\n", SystemSettings.wifiSSID.c_str());
    WiFi.mode(WIFI_STA);
    WiFi.begin(SystemSettings.wifiSSID.c_str(), SystemSettings.wifiPassword.c_str());

    unsigned long wifiTimeout = millis() + 15000UL;
    while (WiFi.status() != WL_CONNECTED && millis() < wifiTimeout) {
      delay(500);
      Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("WiFi connected! IP: %s\n", WiFi.localIP().toString().c_str());
      Display.updateBootStatus("WiFi Connected");
    } else {
      Serial.println("WiFi connection failed — continuing without network");
      Display.updateBootStatus("WiFi Failed - Offline Mode");
    }
  }

  // 8. Time setup: sync NTP then apply timezone
  Display.updateBootStatus("Syncing Time...");
  if (syncNTP(20)) {
    Display.updateBootStatus("Time Synced");
  } else if (WiFi.status() == WL_CONNECTED) {
    Display.updateBootStatus("Time Sync Failed");
  }

  // 9. Ensure AdvancedMenu task exists (createTask() is idempotent)
  AdvancedMenu.createTask();

  // 10. Initial calendar sync
  bool hasCalendar = (SystemSettings.calendarURLs[0].length() > 0 || 
                      SystemSettings.calendarURLs[1].length() > 0 || 
                      SystemSettings.calendarURLs[2].length() > 0);
  
  if (hasCalendar && WiFi.status() == WL_CONNECTED) {
    Display.updateBootStatus("Syncing Calendars...");
    CalManager.syncCalendar(true); // Show progress on boot
  } else if (!hasCalendar) {
    Serial.println("No calendars configured");
  }

  Display.displayFullUpdate();
}

void loop() {
  static int previousMinute = -1;

  struct tm loopTm;
  if (getLocalTime(&loopTm)) {
    if (loopTm.tm_min != previousMinute) {
      previousMinute = loopTm.tm_min;
      handleMinuteTasks();
    }
  }

  // ── Navigation button polling (edge-detect, active-LOW) ──────────────────
  static bool lastBtnUp     = HIGH;
  static bool lastBtnDown   = HIGH;
  static bool lastBtnCenter = HIGH;

  bool curBtnUp     = (bool)digitalRead(BTN_UP_PIN);
  bool curBtnDown   = (bool)digitalRead(BTN_DOWN_PIN);
  bool curBtnCenter = (bool)digitalRead(BTN_CENTER_PIN);

  if (!curBtnUp && lastBtnUp) {
      if (Display.eventScrollOffset > 0) {
          Display.eventScrollOffset--;
          Display.displayEventsUpdate();
      }
  }
  if (!curBtnDown && lastBtnDown) {
      time_t bnow; time(&bnow);
      int validCount = 0;
      for (int i = 0; i < CalManager.eventCount; i++) {
          if (CalManager.events[i].startTimestamp >= (bnow - 900)) validCount++;
      }
      if (Display.eventScrollOffset + 8 < validCount) {
          Display.eventScrollOffset++;
          Display.displayEventsUpdate();
      }
  }
  if (!curBtnCenter && lastBtnCenter) {
      Serial.println("[BTN] CENTER pressed — entering menu mode");
      runMenuMode();
  }

  lastBtnUp     = curBtnUp;
  lastBtnDown   = curBtnDown;
  lastBtnCenter = curBtnCenter;

  delay(BTN_DEBOUNCE_MS);
}


