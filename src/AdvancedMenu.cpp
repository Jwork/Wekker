#include "AdvancedMenu.h"
#include "Config.h"
#include "Settings.h"
#include "DisplayDriver.h"
#include "BuzzerDriver.h"
#include "ConfigPortal.h"   // auto-generated from src/portal/index.html

#include <WiFi.h>
#include <DNSServer.h>

// Defined in main.cpp
extern TaskHandle_t clockTaskHandle;
extern void resyncAfterMenuExit();

AdvancedMenuManager AdvancedMenu;

// ─── Constructor ───────────────────────────────────────────────────────────────
AdvancedMenuManager::AdvancedMenuManager()
    : isActive(false), exitRequested(false), _taskHandle(nullptr),
      _server(nullptr), _hadStaConnection(false), _lastClientTime(0),
      _lastTimeoutCheck(0), _everHadClient(false) {}

// ─── FreeRTOS task creation ────────────────────────────────────────────────────
void AdvancedMenuManager::createTask() {
    if (_taskHandle != nullptr) {
        Serial.println("[AdvMenu] Task already exists — skipping createTask()");
        return;
    }
    xTaskCreatePinnedToCore(
        taskFunction,
        "AdvMenu",
        8192,       // Stack size
        this,       // Pass this pointer
        1,          // Priority (same as loop)
        &_taskHandle,
        1           // Core 1 (same as Arduino loop)
    );
    // Start suspended — will be resumed when entering advanced menu
    vTaskSuspend(_taskHandle);
    Serial.println("[AdvMenu] Task created (suspended)");
}

// ─── Enter from clock task ─────────────────────────────────────────────────────
void AdvancedMenuManager::enterFromClockTask(bool staConnected) {
    Serial.println("[AdvMenu] Entering advanced menu...");
    _hadStaConnection = staConnected;
    exitRequested = false;
    isActive = true;
    _everHadClient = false;
    _lastClientTime = millis();
    _lastTimeoutCheck = millis();

    if (staConnected) {
        // Already on LAN — just serve on the existing STA IP, no AP needed
        Serial.printf("[AdvMenu] STA mode — serving on http://%s\n",
            WiFi.localIP().toString().c_str());
        Display.showIPScreen(WiFi.localIP().toString());
    } else {
        // No credentials — start AP for first-time setup
        startAP();
        Display.showConfigModeScreen();
    }

    // Start web server
    setupWebServer();

    // Resume the advanced menu task
    vTaskResume(_taskHandle);

    // Suspend the clock task (this call doesn't return until resumed)
    Serial.println("[AdvMenu] Suspending clock task");
    vTaskSuspend(NULL);

    // --- Execution resumes here when clock task is resumed by exitToClockMode() ---
    Serial.println("[AdvMenu] Clock task resumed");
}

// ─── Static task wrapper ───────────────────────────────────────────────────────
void AdvancedMenuManager::taskFunction(void* param) {
    AdvancedMenuManager* self = static_cast<AdvancedMenuManager*>(param);
    for (;;) {
        self->taskLoop();
        // After taskLoop returns (exit requested), suspend self
        Serial.println("[AdvMenu] Task suspending self");
        vTaskSuspend(NULL);
    }
}

// ─── Main task loop ────────────────────────────────────────────────────────────
void AdvancedMenuManager::taskLoop() {
    Serial.println("[AdvMenu] Task loop started");

    // DNS captive portal only needed when running as AP
    DNSServer dnsServer;
    if (!_hadStaConnection) {
        dnsServer.start(53, "*", WiFi.softAPIP());
    }

    while (!exitRequested) {
        if (!_hadStaConnection) {
            dnsServer.processNextRequest();
        }
        if (_server) _server->handleClient();

        // Timeout logic every 2 seconds
        if (millis() - _lastTimeoutCheck > 2000) {
            _lastTimeoutCheck = millis();

            if (_hadStaConnection) {
                // STA mode: auto-exit after timeout (no client tracking needed —
                // HTTP keep-alive resets _lastClientTime via handleClient activity)
                // Use a simple wall-clock timeout from last web interaction.
                if (millis() - _lastClientTime > ADVANCED_MENU_TIMEOUT_MS) {
                    Serial.printf("[AdvMenu] Timeout — no activity for %ds, auto-exiting\n",
                        ADVANCED_MENU_TIMEOUT_MS / 1000);
                    exitRequested = true;
                }
            } else {
                // AP mode: track connected clients
                int clients = WiFi.softAPgetStationNum();
                if (clients > 0) {
                    _lastClientTime = millis();
                    _everHadClient = true;
                }
                // Only timeout on AP after a client has connected and left,
                // so first-boot waits indefinitely until the user saves.
                if (_everHadClient && millis() - _lastClientTime > ADVANCED_MENU_TIMEOUT_MS) {
                    Serial.printf("[AdvMenu] Timeout — no AP clients for %ds, auto-exiting\n",
                        ADVANCED_MENU_TIMEOUT_MS / 1000);
                    exitRequested = true;
                }
            }
        }

        delay(10);
    }

    if (!_hadStaConnection) {
        dnsServer.stop();
    }
    Serial.println("[AdvMenu] Task loop exiting");
    exitToClockMode();
}

// ─── WiFi AP management ───────────────────────────────────────────────────────
void AdvancedMenuManager::startAP() {
    Serial.println("[AdvMenu] Starting AP-only mode");
    WiFi.mode(WIFI_AP);
    WiFi.softAP(CONFIG_MODE_SSID);
    delay(100);
    Serial.printf("[AdvMenu] AP started — SSID: %s  IP: %s\n",
        CONFIG_MODE_SSID, WiFi.softAPIP().toString().c_str());
}

void AdvancedMenuManager::stopAP() {
    Serial.println("[AdvMenu] Stopping AP");
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
}

// ─── Web Server ────────────────────────────────────────────────────────────────
void AdvancedMenuManager::setupWebServer() {
    if (_server) {
        delete _server;
    }
    _server = new WebServer(80);
    _server->on("/", HTTP_GET, [this]() { handleRoot(); });
    _server->on("/save", HTTP_POST, [this]() { handleSave(); });
    _server->on("/scan", HTTP_GET, [this]() { handleScan(); });
    _server->on("/test-buzzer", HTTP_GET, [this]() { handleTestBuzzer(); });
    _server->on("/status", HTTP_GET, [this]() { handleStatus(); });
    _server->on("/reboot", HTTP_GET, [this]() { handleReboot(); });
    _server->on("/ping",   HTTP_GET, [this]() { handlePing(); });
    // Captive portal: redirect any unknown path to /
    _server->onNotFound([this]() {
        _server->sendHeader("Location", "/", true);
        _server->send(302, "text/plain", "");
    });
    _server->begin();
    Serial.println("[AdvMenu] Web server started on port 80");
}

void AdvancedMenuManager::stopWebServer() {
    if (_server) {
        _server->stop();
        delete _server;
        _server = nullptr;
        Serial.println("[AdvMenu] Web server stopped");
    }
}

// ─── Handler: GET /ping ──────────────────────────────────────────────────────
void AdvancedMenuManager::handlePing() {
    if (!requireAuth()) return;
    _lastClientTime = millis();
    _server->send(200, "text/plain", "ok");
}

// ─── Authentication helper ────────────────────────────────────────────────────
// In AP mode (first-boot captive portal) no password exists yet — allow all.
// In STA mode require HTTP Basic Auth with username "admin".
bool AdvancedMenuManager::requireAuth() {
    if (!_hadStaConnection) return true;
    if (SystemSettings.webPassword.length() == 0) return true;
    if (!_server->authenticate("admin", SystemSettings.webPassword.c_str())) {
        _server->requestAuthentication();
        return false;
    }
    return true;
}

// ─── Handler: GET / ────────────────────────────────────────────────────────────
void AdvancedMenuManager::handleRoot() {
    if (!requireAuth()) return;
    _lastClientTime = millis();
    String page = buildConfigPage();
    _server->send(200, "text/html", page);
}

// ─── Handler: POST /save ───────────────────────────────────────────────────────
void AdvancedMenuManager::handleSave() {
    if (!requireAuth()) return;
    _lastClientTime = millis();
    Serial.println("[AdvMenu] === Saving Settings ===");

    // WiFi credentials
    String newSSID = _server->arg("wifi_ssid");
    String newPass = _server->arg("wifi_pass");
    if (newSSID.length() > 0) {
        SystemSettings.wifiSSID = newSSID;
        SystemSettings.wifiPassword = newPass;
        SystemSettings.saveWiFi();
        Serial.printf("[AdvMenu] WiFi: %s\n", newSSID.c_str());
    }

    // Timezone
    String tz = _server->arg("timezone");
    if (tz.length() > 0) {
        SystemSettings.timezoneIANA = tz;
        Serial.printf("[AdvMenu] Timezone: %s\n", tz.c_str());
    }

    // Sync intervals
    String ntpInt = _server->arg("ntp_interval");
    if (ntpInt.length() > 0) {
        SystemSettings.ntpSyncInterval = ntpInt.toInt();
    }
    String calInt = _server->arg("cal_interval");
    if (calInt.length() > 0) {
        SystemSettings.calSyncInterval = calInt.toInt();
    }
    SystemSettings.saveTimeSettings();

    // Alarm
    SystemSettings.alarmEnabled = _server->hasArg("alarm_enabled");
    String ah = _server->arg("alarm_hour");
    String am = _server->arg("alarm_minute");
    String at = _server->arg("alarm_tune");
    if (ah.length() > 0) SystemSettings.alarmHour = constrain(ah.toInt(), 0, 23);
    if (am.length() > 0) SystemSettings.alarmMinute = constrain(am.toInt(), 0, 59);
    if (at.length() > 0) SystemSettings.alarmTune = constrain(at.toInt(), 1, 5);
    SystemSettings.saveAlarm();

    // Calendars
    for (int i = 0; i < 3; i++) {
        SystemSettings.calendarNames[i] = _server->arg("cal" + String(i + 1) + "_name");
        SystemSettings.calendarURLs[i] = _server->arg("cal" + String(i + 1) + "_url");
    }
    SystemSettings.saveCalendars();

    // Reminders
    for (int i = 0; i < 3; i++) {
        String advKey = "rem_adv" + String(i + 1);
        String tuneKey = "rem_tune" + String(i + 1);
        if (_server->hasArg(advKey))
            SystemSettings.reminderAdvance[i] = _server->arg(advKey).toInt();
        if (_server->hasArg(tuneKey))
            SystemSettings.reminderTune[i] = constrain(_server->arg(tuneKey).toInt(), 1, 5);
    }
    SystemSettings.saveReminders();

    // Password
    String newPw = _server->arg("web_password");
    if (newPw.length() > 0) {
        SystemSettings.webPassword = newPw;
        SystemSettings.savePassword();
    }

    // Mark as configured
    SystemSettings.saveConfigured(true);

    Serial.println("[AdvMenu] All settings saved");

    // Respond with a confirmation page
    String html = "<!DOCTYPE html><html><head><meta charset='utf-8'>"
                  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
                  "<style>body{font-family:sans-serif;text-align:center;padding:40px;background:#1a1a2e;color:#eee;}"
                  "h2{color:#0f0;}</style></head><body>"
                  "<h2>Settings Saved!</h2>"
                  "<p>Returning to clock mode...</p>"
                  "</body></html>";
    _server->send(200, "text/html", html);

    // Signal exit after short delay to let response send
    delay(500);
    exitRequested = true;
}

// ─── Handler: GET /scan ────────────────────────────────────────────────────────
void AdvancedMenuManager::handleScan() {
    if (!requireAuth()) return;
    Serial.println("[AdvMenu] Scanning WiFi networks...");
    int n = WiFi.scanNetworks();
    String json = "[";
    for (int i = 0; i < n; i++) {
        if (i > 0) json += ",";
        json += "{\"ssid\":\"" + WiFi.SSID(i) + "\","
                "\"rssi\":" + String(WiFi.RSSI(i)) + ","
                "\"enc\":" + String(WiFi.encryptionType(i)) + "}";
    }
    json += "]";
    WiFi.scanDelete();
    _server->send(200, "application/json", json);
}

// ─── Handler: GET /test-buzzer ─────────────────────────────────────────────────
void AdvancedMenuManager::handleTestBuzzer() {
    if (!requireAuth()) return;
    int tune = _server->arg("tune").toInt();
    if (tune >= 1 && tune <= 5) {
        Buzzer.playTune(tune);
        _server->send(200, "text/plain", "OK");
    } else {
        _server->send(400, "text/plain", "Invalid tune (1-5)");
    }
}

// ─── Handler: GET /status ──────────────────────────────────────────────────────
void AdvancedMenuManager::handleStatus() {
    if (!requireAuth()) return;
    String json = "{";
    json += "\"sta_connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
    json += "\"sta_ip\":\"" + WiFi.localIP().toString() + "\",";
    json += "\"ap_clients\":" + String(WiFi.softAPgetStationNum()) + ",";
    json += "\"heap\":" + String(ESP.getFreeHeap());
    json += "}";
    _server->send(200, "application/json", json);
}

// ─── Handler: GET /reboot ──────────────────────────────────────────────────────
void AdvancedMenuManager::handleReboot() {
    if (!requireAuth()) return;
    _server->send(200, "text/html", "<h2>Rebooting...</h2>");
    delay(500);
    ESP.restart();
}

// ─── Exit to clock mode ────────────────────────────────────────────────────────
void AdvancedMenuManager::exitToClockMode() {
    Serial.println("[AdvMenu] Exiting to clock mode...");
    stopWebServer();
    if (!_hadStaConnection) {
        stopAP();  // only tear down AP if we started one
    }
    isActive = false;

    // Re-sync WiFi / timezone / calendars with the newly saved settings.
    // This runs on the AdvancedMenu task before the clock task resumes,
    // so setup() / loop() see fresh data immediately.
    resyncAfterMenuExit();

    // Resume the clock task
    if (clockTaskHandle) {
        vTaskResume(clockTaskHandle);
    }
    // After this, taskFunction() will suspend itself
}

// ─── HTML-escape helper ────────────────────────────────────────────────────────
static String htmlEscape(const String& s) {
    String o = s;
    o.replace("&",  "&amp;");
    o.replace("<",  "&lt;");
    o.replace(">",  "&gt;");
    o.replace("\"", "&quot;");
    o.replace("'",  "&#39;");
    return o;
}

// ─── Build the HTML config page ────────────────────────────────────────────────
// Loads the PROGMEM template (generated from src/portal/index.html) and
// substitutes {{PLACEHOLDER}} tokens with live values from Settings.
String AdvancedMenuManager::buildConfigPage() {
    String html = FPSTR(PORTAL_HTML);

    // ── Timezone: mark matching option as selected ──────────────────────────
    // The HTML uses double-quoted attributes so we search for value="..."
    String tzVal = "value=\"" + SystemSettings.timezoneIANA + "\"";
    html.replace(tzVal, tzVal + " selected");

    // ── WiFi ────────────────────────────────────────────────────────────────
    html.replace("{{WIFI_SSID}}", htmlEscape(SystemSettings.wifiSSID));
    html.replace("{{WIFI_PASS}}", htmlEscape(SystemSettings.wifiPassword));
    if (WiFi.status() == WL_CONNECTED) {
        html.replace("{{WIFI_CONNECTED_INFO}}",
            "<div class=\"info\">Connected: " + htmlEscape(WiFi.SSID()) +
            " (" + WiFi.localIP().toString() + ")</div>");
    } else {
        html.replace("{{WIFI_CONNECTED_INFO}}", "");
    }

    // ── Timezone info line ───────────────────────────────────────────────────
    html.replace("{{TZ_CURRENT}}", htmlEscape(SystemSettings.timezoneIANA));

    // ── Sync intervals ───────────────────────────────────────────────────────
    html.replace("{{NTP_INTERVAL}}", String(SystemSettings.ntpSyncInterval));
    html.replace("{{CAL_INTERVAL}}", String(SystemSettings.calSyncInterval));

    // ── Alarm ────────────────────────────────────────────────────────────────
    html.replace("{{ALARM_CHECKED}}", SystemSettings.alarmEnabled ? "1" : "0");
    html.replace("{{ALARM_HOUR}}",    String(SystemSettings.alarmHour));
    html.replace("{{ALARM_MINUTE}}",  String(SystemSettings.alarmMinute));
    html.replace("{{ALARM_TUNE}}",    String(SystemSettings.alarmTune));

    // ── Calendars ────────────────────────────────────────────────────────────
    for (int i = 0; i < 3; i++) {
        String n = String(i + 1);
        html.replace("{{CAL" + n + "_NAME}}", htmlEscape(SystemSettings.calendarNames[i]));
        html.replace("{{CAL" + n + "_URL}}",  htmlEscape(SystemSettings.calendarURLs[i]));
    }

    // ── Reminders ────────────────────────────────────────────────────────────
    for (int i = 0; i < 3; i++) {
        String n = String(i + 1);
        String label = SystemSettings.calendarNames[i].length() > 0
            ? htmlEscape(SystemSettings.calendarNames[i]) : "Calendar " + n;
        html.replace("{{REM" + n + "_LABEL}}", label);
        html.replace("{{REM" + n + "_ADV}}",   String(SystemSettings.reminderAdvance[i]));
        html.replace("{{REM" + n + "_TUNE}}",  String(SystemSettings.reminderTune[i]));
    }

    return html;
}
