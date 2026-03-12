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

      Display.eventScrollOffset = 0; // reset scroll position after any sync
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

    Serial.printf("[MENU] GPIO levels after release-wait — UP=%d  DOWN=%d  CENTER=%d\n",
        digitalRead(BTN_UP_PIN), digitalRead(BTN_DOWN_PIN), digitalRead(BTN_CENTER_PIN));

    unsigned long menuStart   = millis();
    const unsigned long MENU_TIMEOUT_MS = 30000UL;

    // Seed edge-detect state from actual current levels
    bool lastUp     = (bool)digitalRead(BTN_UP_PIN);
    bool lastDown   = (bool)digitalRead(BTN_DOWN_PIN);
    bool lastCenter = (bool)digitalRead(BTN_CENTER_PIN);
    Serial.printf("[MENU] Seeded last states — lastUp=%d  lastDown=%d  lastCenter=%d\n",
        lastUp, lastDown, lastCenter);
    Serial.println("[MENU] Inner loop running — timeout 30 s");

    while (millis() - menuStart < MENU_TIMEOUT_MS) {
        WebUI.handleClient();

        bool curUp     = (bool)digitalRead(BTN_UP_PIN);
        bool curDown   = (bool)digitalRead(BTN_DOWN_PIN);
        bool curCenter = (bool)digitalRead(BTN_CENTER_PIN);

        if (!curUp && lastUp) {
            Serial.printf("[MENU] UP edge — selected %d -> ", selected);
            if (selected > 0) {
                selected--;
                Display.showMenuScreen(selected, false);
                Serial.printf("%d\n", selected);
            } else {
                Serial.println("(already at top)");
            }
            menuStart = millis();
        }
        if (!curDown && lastDown) {
            Serial.printf("[MENU] DOWN edge — selected %d -> ", selected);
            if (selected < 3) {
                selected++;
                Display.showMenuScreen(selected, false);
                Serial.printf("%d\n", selected);
            } else {
                Serial.println("(already at bottom)");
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
                Serial.println("[MENU] Showing IP screen");
                // Advanced options — first show the device's current dynamic IP
                // with a QR code so the user can connect while still on WiFi.
                // CENTER confirms → enter config portal (AP at 192.168.4.1).
                // UP or DOWN goes back to the menu without entering config mode.
                Display.showIPScreen(WiFi.localIP().toString());

                Serial.printf("[MENU] IP screen — GPIO before release-wait: UP=%d  DOWN=%d  CENTER=%d\n",
                    digitalRead(BTN_UP_PIN), digitalRead(BTN_DOWN_PIN), digitalRead(BTN_CENTER_PIN));

                // Same bounded release-wait before the IP-screen inner loop.
                unsigned long releaseDeadline2 = millis() + 500UL;
                while (millis() < releaseDeadline2) {
                    if (digitalRead(BTN_CENTER_PIN) == HIGH &&
                        digitalRead(BTN_DOWN_PIN)   == HIGH) break;
                    delay(10);
                }
                delay(BTN_DEBOUNCE_MS);

                // Seed edge-detect state from actual current levels
                bool lastC2 = (bool)digitalRead(BTN_CENTER_PIN);
                bool lastU2 = (bool)digitalRead(BTN_UP_PIN);
                bool lastD2 = (bool)digitalRead(BTN_DOWN_PIN);
                Serial.printf("[MENU] IP screen — seeded: lastC2=%d  lastU2=%d  lastD2=%d\n",
                    lastC2, lastU2, lastD2);
                unsigned long ipScreenStart = millis();
                bool goConfig = false;
                while (millis() - ipScreenStart < 30000UL) {
                    WebUI.handleClient();
                    bool cC = (bool)digitalRead(BTN_CENTER_PIN);
                    bool cU = (bool)digitalRead(BTN_UP_PIN);
                    bool cD = (bool)digitalRead(BTN_DOWN_PIN);
                    if (!cC && lastC2) {
                        Serial.println("[MENU] IP screen — CENTER: entering config portal");
                        goConfig = true; break;
                    }
                    if ((!cU && lastU2) || (!cD && lastD2)) {
                        Serial.println("[MENU] IP screen — UP/DOWN: returning to menu");
                        // Go back to menu — full refresh since we came from IP screen
                        Display.showMenuScreen(selected, true);
                        menuStart = millis();
                        lastC2 = cC; lastU2 = cU; lastD2 = cD;
                        goto continueMenu;
                    }
                    lastC2 = cC; lastU2 = cU; lastD2 = cD;
                    delay(BTN_DEBOUNCE_MS);
                }
                if (goConfig) {
                    ConfigMode.runConfigMode(); // never returns — reboots on exit
                    ESP.restart();              // safety net
                } else {
                    Serial.println("[MENU] IP screen — timed out, returning to menu");
                    // Timed out on IP screen — restore menu with full refresh
                    Display.showMenuScreen(selected, true);
                    menuStart = millis();
                    goto continueMenu;
                }
            } else if (selected == 3) {
                // Reset device — wipe WiFi credentials and all app settings,
                // then reboot into the first-run config flow
                Serial.println("[MENU] FACTORY RESET triggered.");
                Display.showMessage("Factory Reset", "Clearing settings...", "Please wait");
                WiFiManager wm;
                wm.resetSettings();          // erase WiFi credentials from NVS
                SystemSettings.clearAll();   // erase app settings (calendars, alarm, etc.)
                delay(1500);
                ESP.restart();
            }
            Serial.println("[MENU] Action done — exiting menu mode");
            return;
        }
        continueMenu:;

        lastUp     = curUp;
        lastDown   = curDown;
        lastCenter = curCenter;

        // Heartbeat every 5 s so we can confirm the inner loop is actually running
        static unsigned long lastMenuHb = 0;
        if (millis() - lastMenuHb > 5000) {
            Serial.printf("[MENU] alive — selected=%d  remaining=%lus  GPIO UP=%d DOWN=%d CTR=%d\n",
                selected,
                (MENU_TIMEOUT_MS - (millis() - menuStart)) / 1000UL,
                curUp, curDown, curCenter);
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
  
  // 1. Init Settings (Preferences)
  SystemSettings.begin();
  
  // 2. Init Buzzer
  Buzzer.init();

  // 3. Init Navigation Buttons (active-LOW with internal pull-ups)
  pinMode(BTN_UP_PIN,     INPUT_PULLUP);
  pinMode(BTN_DOWN_PIN,   INPUT_PULLUP);
  pinMode(BTN_CENTER_PIN, INPUT_PULLUP);

  // 4. Init Config Button early (before display to catch button during boot)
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
  // ── Navigation button polling (edge-detect, active-LOW) ──────────────────
  static bool lastBtnUp     = HIGH;
  static bool lastBtnDown   = HIGH;
  static bool lastBtnCenter = HIGH;

  bool curBtnUp     = (bool)digitalRead(BTN_UP_PIN);
  bool curBtnDown   = (bool)digitalRead(BTN_DOWN_PIN);
  bool curBtnCenter = (bool)digitalRead(BTN_CENTER_PIN);

  // Print raw GPIO states every 3 seconds so we can see baseline levels
  static unsigned long lastBtnDebug = 0;
  if (millis() - lastBtnDebug > 3000) {
      Serial.printf("[BTN] raw levels  UP(GPIO%d)=%d  DOWN(GPIO%d)=%d  CENTER(GPIO%d)=%d\n",
          BTN_UP_PIN,     curBtnUp,
          BTN_DOWN_PIN,   curBtnDown,
          BTN_CENTER_PIN, curBtnCenter);
      lastBtnDebug = millis();
  }

  if (!curBtnUp && lastBtnUp) {
      Serial.printf("[BTN] UP pressed  — offset before: %d\n", Display.eventScrollOffset);
      if (Display.eventScrollOffset > 0) {
          Display.eventScrollOffset--;
          Display.displayEventsUpdate();
          Serial.printf("[BTN] UP applied  — offset now:   %d\n", Display.eventScrollOffset);
      } else {
          Serial.println("[BTN] UP ignored  — already at top");
      }
  }
  if (!curBtnDown && lastBtnDown) {
      time_t bnow; time(&bnow);
      int validCount = 0;
      for (int i = 0; i < CalManager.eventCount; i++) {
          if (CalManager.events[i].startTimestamp >= (bnow - 900)) validCount++;
      }
      Serial.printf("[BTN] DOWN pressed — offset: %d  validCount: %d\n",
          Display.eventScrollOffset, validCount);
      if (Display.eventScrollOffset + 8 < validCount) {
          Display.eventScrollOffset++;
          Display.displayEventsUpdate();
          Serial.printf("[BTN] DOWN applied — offset now: %d\n", Display.eventScrollOffset);
      } else {
          Serial.println("[BTN] DOWN ignored — already at bottom");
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


