#include "AdvancedMenu.h"
#include "Config.h"
#include "Settings.h"
#include "DisplayDriver.h"
#include "BuzzerDriver.h"

#include <WiFi.h>
#include <DNSServer.h>

// Defined in main.cpp
extern TaskHandle_t clockTaskHandle;
extern void resyncAfterMenuExit();

AdvancedMenuManager AdvancedMenu;

// ─── IANA timezone list (PROGMEM) ──────────────────────────────────────────────
// Grouped by region, stored in flash to save RAM.
static const char TIMEZONE_OPTIONS[] PROGMEM =
    "<optgroup label='Africa'>"
    "<option value='Africa/Cairo'>Africa/Cairo</option>"
    "<option value='Africa/Casablanca'>Africa/Casablanca</option>"
    "<option value='Africa/Johannesburg'>Africa/Johannesburg</option>"
    "<option value='Africa/Lagos'>Africa/Lagos</option>"
    "<option value='Africa/Nairobi'>Africa/Nairobi</option>"
    "</optgroup>"
    "<optgroup label='America'>"
    "<option value='America/Anchorage'>America/Anchorage</option>"
    "<option value='America/Argentina/Buenos_Aires'>America/Argentina/Buenos_Aires</option>"
    "<option value='America/Bogota'>America/Bogota</option>"
    "<option value='America/Chicago'>America/Chicago</option>"
    "<option value='America/Denver'>America/Denver</option>"
    "<option value='America/Halifax'>America/Halifax</option>"
    "<option value='America/Los_Angeles'>America/Los_Angeles</option>"
    "<option value='America/Mexico_City'>America/Mexico_City</option>"
    "<option value='America/New_York'>America/New_York</option>"
    "<option value='America/Phoenix'>America/Phoenix</option>"
    "<option value='America/Santiago'>America/Santiago</option>"
    "<option value='America/Sao_Paulo'>America/Sao_Paulo</option>"
    "<option value='America/St_Johns'>America/St_Johns</option>"
    "<option value='America/Toronto'>America/Toronto</option>"
    "<option value='America/Vancouver'>America/Vancouver</option>"
    "</optgroup>"
    "<optgroup label='Asia'>"
    "<option value='Asia/Baghdad'>Asia/Baghdad</option>"
    "<option value='Asia/Bangkok'>Asia/Bangkok</option>"
    "<option value='Asia/Colombo'>Asia/Colombo</option>"
    "<option value='Asia/Dhaka'>Asia/Dhaka</option>"
    "<option value='Asia/Dubai'>Asia/Dubai</option>"
    "<option value='Asia/Hong_Kong'>Asia/Hong_Kong</option>"
    "<option value='Asia/Istanbul'>Asia/Istanbul</option>"
    "<option value='Asia/Jakarta'>Asia/Jakarta</option>"
    "<option value='Asia/Karachi'>Asia/Karachi</option>"
    "<option value='Asia/Kolkata'>Asia/Kolkata</option>"
    "<option value='Asia/Kuala_Lumpur'>Asia/Kuala_Lumpur</option>"
    "<option value='Asia/Manila'>Asia/Manila</option>"
    "<option value='Asia/Riyadh'>Asia/Riyadh</option>"
    "<option value='Asia/Seoul'>Asia/Seoul</option>"
    "<option value='Asia/Shanghai'>Asia/Shanghai</option>"
    "<option value='Asia/Singapore'>Asia/Singapore</option>"
    "<option value='Asia/Taipei'>Asia/Taipei</option>"
    "<option value='Asia/Tehran'>Asia/Tehran</option>"
    "<option value='Asia/Tokyo'>Asia/Tokyo</option>"
    "</optgroup>"
    "<optgroup label='Atlantic'>"
    "<option value='Atlantic/Azores'>Atlantic/Azores</option>"
    "<option value='Atlantic/Reykjavik'>Atlantic/Reykjavik</option>"
    "</optgroup>"
    "<optgroup label='Australia'>"
    "<option value='Australia/Adelaide'>Australia/Adelaide</option>"
    "<option value='Australia/Brisbane'>Australia/Brisbane</option>"
    "<option value='Australia/Darwin'>Australia/Darwin</option>"
    "<option value='Australia/Hobart'>Australia/Hobart</option>"
    "<option value='Australia/Melbourne'>Australia/Melbourne</option>"
    "<option value='Australia/Perth'>Australia/Perth</option>"
    "<option value='Australia/Sydney'>Australia/Sydney</option>"
    "</optgroup>"
    "<optgroup label='Europe'>"
    "<option value='Europe/Amsterdam'>Europe/Amsterdam</option>"
    "<option value='Europe/Athens'>Europe/Athens</option>"
    "<option value='Europe/Belgrade'>Europe/Belgrade</option>"
    "<option value='Europe/Berlin'>Europe/Berlin</option>"
    "<option value='Europe/Brussels'>Europe/Brussels</option>"
    "<option value='Europe/Bucharest'>Europe/Bucharest</option>"
    "<option value='Europe/Budapest'>Europe/Budapest</option>"
    "<option value='Europe/Copenhagen'>Europe/Copenhagen</option>"
    "<option value='Europe/Dublin'>Europe/Dublin</option>"
    "<option value='Europe/Helsinki'>Europe/Helsinki</option>"
    "<option value='Europe/Kyiv'>Europe/Kyiv</option>"
    "<option value='Europe/Lisbon'>Europe/Lisbon</option>"
    "<option value='Europe/London'>Europe/London</option>"
    "<option value='Europe/Madrid'>Europe/Madrid</option>"
    "<option value='Europe/Moscow'>Europe/Moscow</option>"
    "<option value='Europe/Oslo'>Europe/Oslo</option>"
    "<option value='Europe/Paris'>Europe/Paris</option>"
    "<option value='Europe/Prague'>Europe/Prague</option>"
    "<option value='Europe/Rome'>Europe/Rome</option>"
    "<option value='Europe/Stockholm'>Europe/Stockholm</option>"
    "<option value='Europe/Vienna'>Europe/Vienna</option>"
    "<option value='Europe/Warsaw'>Europe/Warsaw</option>"
    "<option value='Europe/Zurich'>Europe/Zurich</option>"
    "</optgroup>"
    "<optgroup label='Pacific'>"
    "<option value='Pacific/Auckland'>Pacific/Auckland</option>"
    "<option value='Pacific/Fiji'>Pacific/Fiji</option>"
    "<option value='Pacific/Guam'>Pacific/Guam</option>"
    "<option value='Pacific/Honolulu'>Pacific/Honolulu</option>"
    "</optgroup>"
    "<optgroup label='Other'>"
    "<option value='UTC'>UTC</option>"
    "</optgroup>";

// ─── Constructor ───────────────────────────────────────────────────────────────
AdvancedMenuManager::AdvancedMenuManager()
    : isActive(false), exitRequested(false), _taskHandle(nullptr),
      _server(nullptr), _hadStaConnection(false), _lastClientTime(0),
      _everHadClient(false) {}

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
        static unsigned long lastCheck = 0;
        if (millis() - lastCheck > 2000) {
            lastCheck = millis();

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

// ─── Handler: GET / ────────────────────────────────────────────────────────────
void AdvancedMenuManager::handleRoot() {
    _lastClientTime = millis();
    String page = buildConfigPage();
    _server->send(200, "text/html", page);
}

// ─── Handler: POST /save ───────────────────────────────────────────────────────
void AdvancedMenuManager::handleSave() {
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
    if (ah.length() > 0) SystemSettings.alarmHour = constrain(ah.toInt(), 0, 23);
    if (am.length() > 0) SystemSettings.alarmMinute = constrain(am.toInt(), 0, 59);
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

// ─── Build the HTML config page ────────────────────────────────────────────────
String AdvancedMenuManager::buildConfigPage() {
    String tz = SystemSettings.timezoneIANA;
    // Read timezone options from PROGMEM
    String tzOptions = FPSTR(TIMEZONE_OPTIONS);
    // Mark current timezone as selected
    String searchVal = "value='" + tz + "'";
    tzOptions.replace(searchVal, searchVal + " selected");

    String html = "<!DOCTYPE html><html><head><meta charset='utf-8'>"
        "<meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>JK Smart Clock Setup</title>"
        "<style>"
        "*{box-sizing:border-box;}"
        "body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif;"
        "margin:0;padding:15px;background:#1a1a2e;color:#eee;}"
        "h1{text-align:center;color:#e94560;margin-bottom:5px;}"
        ".sub{text-align:center;color:#888;margin-bottom:20px;font-size:14px;}"
        ".section{background:#16213e;padding:15px;margin:12px 0;border-radius:8px;border:1px solid #0f3460;}"
        ".section h2{color:#e94560;margin:0 0 12px 0;font-size:18px;border-bottom:1px solid #0f3460;padding-bottom:8px;}"
        "label{display:block;margin:10px 0 4px;font-weight:bold;font-size:14px;color:#ccc;}"
        "input[type='text'],input[type='password'],input[type='number'],select{"
        "width:100%;padding:10px;border:1px solid #0f3460;border-radius:4px;font-size:15px;"
        "background:#0f3460;color:#eee;}"
        "input:focus,select:focus{outline:none;border-color:#e94560;}"
        ".row{display:flex;gap:10px;}"
        ".row>div{flex:1;}"
        ".cb{display:flex;align-items:center;gap:8px;margin:8px 0;}"
        ".cb input{width:20px;height:20px;}"
        ".btn{display:block;width:100%;padding:14px;border:none;border-radius:6px;"
        "font-size:17px;font-weight:bold;cursor:pointer;margin-top:8px;}"
        ".btn-save{background:#e94560;color:#fff;}"
        ".btn-save:hover{background:#c73650;}"
        ".btn-scan{background:#0f3460;color:#eee;padding:8px 16px;font-size:14px;width:auto;display:inline-block;}"
        ".btn-scan:hover{background:#1a4a8a;}"
        ".btn-test{background:#0f3460;color:#eee;padding:6px 12px;border:none;border-radius:4px;"
        "cursor:pointer;font-size:13px;}"
        ".btn-test:hover{background:#1a4a8a;}"
        ".info{background:#0f346033;padding:8px;border-radius:4px;font-size:13px;color:#8899aa;margin:5px 0;}"
        "#scanResults{margin-top:8px;}"
        "</style></head><body>"
        "<h1>JK Smart Clock</h1>"
        "<div class='sub'>Configuration Portal</div>"
        "<form method='POST' action='/save'>";

    // ── WiFi Section ────────────────────────────────────────────────────────
    html += "<div class='section'><h2>WiFi Network</h2>"
        "<div style='display:flex;align-items:center;gap:10px;'>"
        "<label style='margin:0;flex:1;'>SSID</label>"
        "<button type='button' class='btn btn-scan' onclick='scanWifi()'>Scan</button></div>"
        "<div id='scanResults'></div>"
        "<input type='text' name='wifi_ssid' id='wifi_ssid' value='" + SystemSettings.wifiSSID + "' placeholder='WiFi network name'>"
        "<label>Password</label>"
        "<input type='password' name='wifi_pass' value='" + SystemSettings.wifiPassword + "' placeholder='WiFi password'>";
    if (WiFi.status() == WL_CONNECTED) {
        html += "<div class='info'>Currently connected to: " + WiFi.SSID() + " (" + WiFi.localIP().toString() + ")</div>";
    }
    html += "</div>";

    // ── Timezone Section ────────────────────────────────────────────────────
    html += "<div class='section'><h2>Timezone</h2>"
        "<label>Select Timezone</label>"
        "<input type='text' id='tzFilter' placeholder='Type to filter...' oninput='filterTZ()'>"
        "<select name='timezone' id='timezone' style='margin-top:6px;'>"
        + tzOptions +
        "</select>"
        "<div class='info'>Current: " + tz + "</div>"
        "</div>";

    // ── Sync Intervals ──────────────────────────────────────────────────────
    html += "<div class='section'><h2>Sync Intervals</h2>"
        "<div class='row'><div>"
        "<label>NTP Sync</label>"
        "<select name='ntp_interval'>"
        "<option value='1800'" + String(SystemSettings.ntpSyncInterval == 1800 ? " selected" : "") + ">30 minutes</option>"
        "<option value='3600'" + String(SystemSettings.ntpSyncInterval == 3600 ? " selected" : "") + ">1 hour</option>"
        "<option value='21600'" + String(SystemSettings.ntpSyncInterval == 21600 ? " selected" : "") + ">6 hours</option>"
        "<option value='86400'" + String(SystemSettings.ntpSyncInterval == 86400 ? " selected" : "") + ">24 hours</option>"
        "</select></div><div>"
        "<label>Calendar Sync</label>"
        "<select name='cal_interval'>"
        "<option value='1800'" + String(SystemSettings.calSyncInterval == 1800 ? " selected" : "") + ">30 minutes</option>"
        "<option value='3600'" + String(SystemSettings.calSyncInterval == 3600 ? " selected" : "") + ">1 hour</option>"
        "<option value='21600'" + String(SystemSettings.calSyncInterval == 21600 ? " selected" : "") + ">6 hours</option>"
        "<option value='86400'" + String(SystemSettings.calSyncInterval == 86400 ? " selected" : "") + ">24 hours</option>"
        "</select></div></div></div>";

    // ── Alarm Section ───────────────────────────────────────────────────────
    html += "<div class='section'><h2>Alarm</h2>"
        "<div class='cb'><input type='checkbox' name='alarm_enabled'" +
        String(SystemSettings.alarmEnabled ? " checked" : "") +
        "><label style='margin:0;'>Enabled</label></div>"
        "<div class='row'><div>"
        "<label>Hour (0-23)</label>"
        "<input type='number' name='alarm_hour' min='0' max='23' value='" + String(SystemSettings.alarmHour) + "'>"
        "</div><div>"
        "<label>Minute (0-59)</label>"
        "<input type='number' name='alarm_minute' min='0' max='59' value='" + String(SystemSettings.alarmMinute) + "'>"
        "</div></div></div>";

    // ── Calendars Section ───────────────────────────────────────────────────
    html += "<div class='section'><h2>Calendars</h2>"
        "<div class='info'>Enter iCal URLs (Google Calendar, Outlook, etc.)</div>";
    for (int i = 0; i < 3; i++) {
        String idx = String(i + 1);
        html += "<label>Calendar " + idx + " Name</label>"
            "<input type='text' name='cal" + idx + "_name' value='" + SystemSettings.calendarNames[i] + "'>"
            "<label>Calendar " + idx + " URL</label>"
            "<input type='text' name='cal" + idx + "_url' value='" + SystemSettings.calendarURLs[i] + "'>";
    }
    html += "</div>";

    // ── Reminders Section ───────────────────────────────────────────────────
    html += "<div class='section'><h2>Meeting Reminders</h2>";
    for (int i = 0; i < 3; i++) {
        String idx = String(i + 1);
        String calLabel = SystemSettings.calendarNames[i].length() > 0
            ? SystemSettings.calendarNames[i] : "Calendar " + idx;
        html += "<label>" + calLabel + " — Advance</label>"
            "<div class='row'><div>"
            "<select name='rem_adv" + idx + "'>"
            "<option value='0'" + String(SystemSettings.reminderAdvance[i] == 0 ? " selected" : "") + ">Off</option>"
            "<option value='1'" + String(SystemSettings.reminderAdvance[i] == 1 ? " selected" : "") + ">1 min</option>"
            "<option value='3'" + String(SystemSettings.reminderAdvance[i] == 3 ? " selected" : "") + ">3 min</option>"
            "<option value='5'" + String(SystemSettings.reminderAdvance[i] == 5 ? " selected" : "") + ">5 min</option>"
            "<option value='10'" + String(SystemSettings.reminderAdvance[i] == 10 ? " selected" : "") + ">10 min</option>"
            "<option value='15'" + String(SystemSettings.reminderAdvance[i] == 15 ? " selected" : "") + ">15 min</option>"
            "</select></div><div>"
            "<select name='rem_tune" + idx + "'>";
        for (int t = 1; t <= 5; t++) {
            html += "<option value='" + String(t) + "'" +
                String(SystemSettings.reminderTune[i] == t ? " selected" : "") +
                ">Tune " + String(t) + "</option>";
        }
        html += "</select></div><div>"
            "<button type='button' class='btn-test' onclick=\"fetch('/test-buzzer?tune='+document.querySelector('[name=rem_tune" + idx + "]').value)\">Test</button>"
            "</div></div>";
    }
    html += "</div>";

    // ── Security Section ────────────────────────────────────────────────────
    html += "<div class='section'><h2>Security</h2>"
        "<label>New Password (leave blank to keep current)</label>"
        "<input type='password' name='web_password' placeholder='Enter new password'>"
        "</div>";

    // ── Save & Exit Button ──────────────────────────────────────────────────
    html += "<button type='submit' class='btn btn-save'>Save &amp; Exit</button>"
        "</form>";

    // ── Reboot link ─────────────────────────────────────────────────────────
    html += "<div style='text-align:center;margin:20px 0;'>"
        "<a href='/reboot' style='color:#888;font-size:13px;'onclick=\"return confirm('Reboot device?')\">Reboot Device</a>"
        "</div>";

    // ── JavaScript ──────────────────────────────────────────────────────────
    html += "<script>"
        "function scanWifi(){"
        "document.getElementById('scanResults').innerHTML='<div class=\"info\">Scanning...</div>';"
        "fetch('/scan').then(r=>r.json()).then(nets=>{"
        "if(nets.length===0){document.getElementById('scanResults').innerHTML='<div class=\"info\">No networks found</div>';return;}"
        "let h='<select onchange=\"document.getElementById(\\'wifi_ssid\\').value=this.value\" style=\"margin-top:6px;width:100%;padding:10px;background:#0f3460;color:#eee;border:1px solid #0f3460;border-radius:4px;\">';"
        "h+='<option value=\"\">Select a network...</option>';"
        "nets.sort((a,b)=>b.rssi-a.rssi);"
        "nets.forEach(n=>{h+='<option value=\"'+n.ssid+'\">'+n.ssid+' ('+n.rssi+' dBm)</option>';});"
        "h+='</select>';"
        "document.getElementById('scanResults').innerHTML=h;"
        "}).catch(()=>{document.getElementById('scanResults').innerHTML='<div class=\"info\">Scan failed</div>';});"
        "}"
        "function filterTZ(){"
        "let f=document.getElementById('tzFilter').value.toLowerCase();"
        "let sel=document.getElementById('timezone');"
        "for(let og of sel.querySelectorAll('optgroup')){"
        "let anyVisible=false;"
        "for(let o of og.querySelectorAll('option')){"
        "let show=o.value.toLowerCase().includes(f);"
        "o.style.display=show?'':'none';"
        "if(show)anyVisible=true;"
        "}"
        "og.style.display=anyVisible?'':'none';"
        "}"
        "}"
        "</script></body></html>";

    return html;
}
