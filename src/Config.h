#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// NTP server
#define NTP_SERVER "pool.ntp.org"

// Config Mode Settings
#define CONFIG_MODE_SSID "JK_SMART_CLOCK"
#define CONFIG_BUTTON_PIN 0          // GPIO 0 - Boot button on most ESP32 boards
#define CONFIG_BUTTON_HOLD_MS 3000   // Hold for 3 seconds to enter config mode

// Advanced Menu auto-exit timeout (ms) — exit after no AP clients for this long
#define ADVANCED_MENU_TIMEOUT_MS 300000

// Sync Interval Options (in seconds)
#define SYNC_INTERVAL_30MIN 1800
#define SYNC_INTERVAL_1HR   3600
#define SYNC_INTERVAL_6HR   21600
#define SYNC_INTERVAL_24HR  86400

// Default sync intervals
#define DEFAULT_NTP_SYNC_INTERVAL  SYNC_INTERVAL_30MIN
#define DEFAULT_CAL_SYNC_INTERVAL  SYNC_INTERVAL_30MIN

// Default timezone (IANA)
#define DEFAULT_TIMEZONE_IANA "Europe/Amsterdam"

// Buzzer
#define BUZZER_PIN 32

// Navigation Buttons (active-LOW with INPUT_PULLUP)
#define BTN_UP_PIN     21  // GPIO 21 - Scroll Up
#define BTN_DOWN_PIN   5   // GPIO 5 - Scroll Down
#define BTN_CENTER_PIN 4   // GPIO 4 - Menu / Select
#define BTN_DEBOUNCE_MS 50 // Debounce delay in ms

#endif
