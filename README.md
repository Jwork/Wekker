# JK Smart Clock

An ESP32-powered desk clock with a 3.97" e-paper display that shows the current time, date, and upcoming calendar events. It syncs with up to 3 iCal calendars over WiFi, plays gentle buzzer reminders before meetings, and is fully configurable via a web interface.

![Board: LOLIN D32 Pro v2](https://img.shields.io/badge/board-LOLIN_D32_Pro-v2-blue)
![Framework: Arduino](https://img.shields.io/badge/framework-Arduino-green)
![Display: Waveshare 3.97 EPD"](https://img.shields.io/badge/display-Waveshare%203.97%20EPD%22-black)

## Features

- **E-Paper display** — 3.97" 480×800 B/W (GDEM0397T81). Partial updates every minute for the clock; full refresh on sync.
- **iCal calendar sync** — Up to 3 iCal feed URLs (Google Calendar, Outlook, etc.) with recurring event support. Up to 100 events stored in PSRAM.
- **Meeting reminders** — Per-calendar configurable advance time (1 / 3 / 5 / 10 / 15 minutes) with 5 gentle ~1-second buzzer tunes.
- **Daily alarm** — Configurable hour and minute, enable/disable.
- **NTP time sync** — Configurable timezone (UTC-12 to UTC+12) and sync interval.
- **WiFi config portal** — First-boot captive portal via WiFiManager, or re-enter by holding the BOOT button for 3 seconds.
- **Web interface** — Password-protected settings page for ongoing configuration.

## Hardware

### Components

| Component | Details |
|-----------|---------|
| Microcontroller | LOLIN D32 Pro (ESP32 with PSRAM, 16 MB flash) |
| Display | GDEM0397T81 — 3.97" 480×800 B/W e-paper |
| Buzzer | Passive buzzer |
| Button | BOOT button (GPIO 0, built-in on most ESP32 boards) |

### Wiring

```
ESP32 LOLIN D32 Pro          Peripheral
──────────────────────────────────────────
GPIO 0  (BOOT)         →  Config button (internal pullup, active LOW)
GPIO 13                →  Display SPI CLK
GPIO 12                →  Display SPI MISO
GPIO 14                →  Display SPI MOSI
GPIO 15                →  Display SPI CS
GPIO 27                →  Display DC
GPIO 26                →  Display RST
GPIO 25                →  Display BUSY
GPIO 33                →  Display power enable (HIGH = on)
GPIO 32                →  Passive buzzer (+ leg)
GND                    →  Passive buzzer (- leg)
```

## Building & Flashing

### Prerequisites

- [PlatformIO](https://platformio.org/) (CLI or VS Code extension)
- USB cable connected to the LOLIN D32 Pro

### Build

```bash
pio run
```

### Upload

```bash
pio run -t upload
```

> **Note:** The upload port is configured as `COM3` in `platformio.ini`. Change this to match your system's port if needed.

### Serial Monitor

```bash
pio device monitor
```

Baud rate: 115200.

### Dependencies

All dependencies are managed by PlatformIO and downloaded automatically on first build:

| Library | Purpose |
|---------|---------|
| [WiFiManager](https://github.com/tzapu/WiFiManager) ^2.0.17 | WiFi provisioning & captive portal |
| [GxEPD2](https://github.com/ZinggJM/GxEPD2) | E-paper display driver |
| [Adafruit GFX Library](https://github.com/adafruit/Adafruit-GFX-Library) | Graphics primitives & fonts |

## Usage

### First Boot

1. Power on the clock. Since it has no saved configuration, it will automatically enter **Config Mode**.
2. The display will show a setup screen. The clock creates a WiFi access point named **`JK_SMART_CLOCK`**.
3. Connect to the `JK_SMART_CLOCK` WiFi network from your phone or laptop. A captive portal will open automatically.
4. Configure the following settings:
   - **WiFi credentials** — select your home network and enter the password
   - **Timezone** — choose your UTC offset
   - **NTP sync interval** — how often to sync the clock (30 min / 1 hr / 6 hr / 24 hr)
   - **Calendar sync interval** — how often to fetch new events
   - **Calendars** — enter up to 3 iCal feed URLs with display names
5. Click **Save**. The clock will reboot and connect to your WiFi network.

### Re-entering Config Mode

Hold the **BOOT button** (GPIO 0) for **3 seconds** during startup to re-enter the WiFiManager config portal. This is useful if you need to change WiFi networks or reconfigure base settings.

### Web Interface

Once the clock is running and connected to WiFi, open a browser and navigate to:

```
http://<device-ip>/
```

The IP address is shown on the clock's display footer. Log in with username `admin` and the configured password (default: `admin`).

#### Available Settings

| Section | Settings |
|---------|----------|
| **Daily Alarm** | Enable/disable, hour (0–23), minute (0–59) |
| **Calendars** | 3× calendar name and iCal URL |
| **Meeting Reminders** | Per-calendar advance time (Off / 1 / 3 / 5 / 10 / 15 min) and tune selection with live preview |
| **Security** | Change the web interface password |

#### Available Actions

| Action | URL |
|--------|-----|
| Settings page | `/` |
| Test buzzer tune | `/test-buzzer?tune=1` (1–5) |
| Reboot device | `/reboot` |

### Meeting Reminder Tunes

The buzzer offers 5 gentle tunes, each approximately 1 second long:

| # | Name | Description |
|---|------|-------------|
| 1 | Soft Chime | Two ascending notes — minimal and gentle |
| 2 | Wind Down | Three descending notes — calming |
| 3 | Ripple | Four quick ascending notes — playful but calm |
| 4 | Gentle Ping | Repeated note with pauses |
| 5 | Bell Toll | Low-high-low — church-bell inspired |

Use the **Preview** button in the web interface to hear each tune before choosing.

### Getting iCal URLs

- **Google Calendar** — Settings → Calendar → Integrate → Secret address in iCal format
- **Outlook / Office 365** — Calendar Settings → Shared Calendars → Publish a calendar → ICS link
- **Apple iCloud** — Calendar → Share Calendar → Public Calendar → copy the webcal:// URL (change `webcal://` to `https://`)

## Project Structure

```
├── platformio.ini             # PlatformIO build configuration
├── boards/                    # Custom board definitions
├── src/
│   ├── main.cpp               # Entry point, setup/loop, minute tasks, reminder logic
│   ├── Config.h               # Pin definitions and constants
│   ├── Settings.h/cpp         # NVS-persisted settings (Preferences library)
│   ├── CalendarManager.h/cpp  # iCal fetching, parsing, recurring events
│   ├── DisplayDriver.h/cpp    # E-paper display rendering (GxEPD2)
│   ├── BuzzerDriver.h/cpp     # Passive buzzer tunes via LEDC PWM
│   ├── WebInterface.h/cpp     # HTTP web server for settings
│   ├── ConfigMode.h/cpp       # WiFiManager captive portal for first-boot setup
│   ├── lv_conf.h              # LVGL config (unused)
│   └── media/                 # Bitmap assets
└── lib/                       # Local libraries
```

## License

This project is licensed under the **Creative Commons Attribution-NonCommercial 4.0 International (CC BY-NC 4.0)** license. See [LICENSE](LICENSE) for full details.

- **Attribution required** — Give credit to the original author (Joost Kok) and link to this repository.
- **Non-commercial use only** — You may not sell, license for profit, or incorporate this project into a commercial product without express written permission from the author.
- **Adaptations welcome** — You are free to remix, modify, and build upon this project for non-commercial purposes.
