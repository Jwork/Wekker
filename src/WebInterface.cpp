#include "WebInterface.h"
#include "Settings.h"
#include "BuzzerDriver.h"
#include <WiFi.h>

WebInterface WebUI;
WebServer server(80);

void WebInterface::begin() {
    server.on("/", handleRoot);
    server.on("/save", handleSave);
    server.on("/reboot", handleReboot);
    server.on("/test-audio", handleTestAudio);
    server.on("/test-buzzer", handleTestBuzzer);
    server.begin();
}

void WebInterface::handleClient() {
    server.handleClient();
}

void WebInterface::handleRoot() {
  if (!server.authenticate("admin", SystemSettings.webPassword.c_str())) {
    return server.requestAuthentication();
  }
  String html = "<html><head><title>Smart Clock Config</title>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<style>body{font-family:sans-serif;margin:20px} input[type=text],input[type=number],input[type=password],select{width:100%;margin-bottom:10px;padding:8px} label{font-weight:bold;display:block;margin-top:10px} .group{border:1px solid #ccc;padding:10px;margin-bottom:10px;border-radius:5px} .inline{display:flex;gap:10px;align-items:center} .inline select{width:auto;flex:1} .inline a{white-space:nowrap} .btn-preview{background:#6c757d;color:#fff;border:none;padding:6px 12px;border-radius:4px;cursor:pointer;white-space:nowrap} .btn-preview:disabled{opacity:.5;cursor:wait}</style>";
  html += "<script>function preview(btn,sel){btn.disabled=true;btn.textContent='Playing...';fetch('/test-buzzer?tune='+document.querySelector(sel).value).then(()=>{btn.textContent='\u266B Preview';btn.disabled=false;}).catch(()=>{btn.textContent='Error';setTimeout(()=>{btn.textContent='\u266B Preview';btn.disabled=false;},1500);});}</script>";
  html += "</head><body>";
  html += "<h1>Smart Clock Settings</h1>";
  html += "<form action='/save' method='POST'>";
  
  html += "<div class='group'><h3>Daily Alarm</h3>";
  html += "<label>Enable Alarm <input type='checkbox' name='alarm_on' " + String(SystemSettings.alarmEnabled ? "checked" : "") + "></label>";
  html += "<label>Hour (0-23)</label><input type='number' name='alarm_h' min='0' max='23' value='" + String(SystemSettings.alarmHour) + "'>";
  html += "<label>Minute (0-59)</label><input type='number' name='alarm_m' min='0' max='59' value='" + String(SystemSettings.alarmMinute) + "'>";
  html += "</div>";

  html += "<div class='group'><h3>Calendars</h3>";
  html += "<label>Calendar 1 URL</label><input type='text' name='cal1' value='" + SystemSettings.calendarURLs[0] + "'>";
  html += "<label>Calendar 1 Name</label><input type='text' name='name1' value='" + SystemSettings.calendarNames[0] + "'>";
  
  html += "<label>Calendar 2 URL</label><input type='text' name='cal2' value='" + SystemSettings.calendarURLs[1] + "'>";
  html += "<label>Calendar 2 Name</label><input type='text' name='name2' value='" + SystemSettings.calendarNames[1] + "'>";
  
  html += "<label>Calendar 3 URL</label><input type='text' name='cal3' value='" + SystemSettings.calendarURLs[2] + "'>";
  html += "<label>Calendar 3 Name</label><input type='text' name='name3' value='" + SystemSettings.calendarNames[2] + "'>";
  html += "</div>";

  // Meeting Reminders section
  html += "<div class='group'><h3>Meeting Reminders</h3>";
  html += "<p style='color:#666;font-size:0.9em'>Play a gentle tune before upcoming meetings. Set per calendar.</p>";
  
  const int advanceOptions[] = {0, 1, 3, 5, 10, 15};
  const char* advanceLabels[] = {"Off", "1 min", "3 min", "5 min", "10 min", "15 min"};
  const int numAdvanceOptions = 6;

  for (int i = 0; i < 3; i++) {
    String calName = SystemSettings.calendarNames[i];
    if (calName.length() == 0 && SystemSettings.calendarURLs[i].length() == 0) continue;
    if (calName.length() == 0) calName = "Calendar " + String(i + 1);
    
    html += "<label>" + calName + " - Advance</label>";
    html += "<div class='inline'>";
    html += "<select name='rem_adv" + String(i + 1) + "'>";
    for (int j = 0; j < numAdvanceOptions; j++) {
      html += "<option value='" + String(advanceOptions[j]) + "'";
      if (SystemSettings.reminderAdvance[i] == advanceOptions[j]) html += " selected";
      html += ">" + String(advanceLabels[j]) + "</option>";
    }
    html += "</select>";
    
    html += "<select name='rem_tune" + String(i + 1) + "'>";
    for (int t = 0; t < BUZZER_NUM_TUNES; t++) {
      html += "<option value='" + String(t + 1) + "'";
      if (SystemSettings.reminderTune[i] == t + 1) html += " selected";
      html += ">" + String(BUZZER_TUNE_NAMES[t]) + "</option>";
    }
    html += "</select>";
    html += "<button type='button' class='btn-preview' onclick=\"preview(this,'[name=rem_tune" + String(i + 1) + "]')\">&\#9835; Preview</button>";
    html += "</div>";
  }
  html += "</div>";

  html += "<div class='group'><h3>Security</h3>";
  html += "<label>Web Password (leave empty to keep current)</label><input type='password' name='web_pass' placeholder='New Password'>";
  html += "</div>";
  
  html += "<input type='submit' value='Save Settings' style='background:#007bff;color:white;border:none;padding:10px 20px;cursor:pointer'></form>";
  
  html += "<div class='group'><h3>Actions</h3>";
  html += "<p><a href='/test-audio' target='_blank'>Test Audio (Beep & Chime)</a></p>";
  html += "<p><a href='/reboot' onclick=\"return confirm('Reboot device?')\">Reboot Device</a></p>";
  html += "</div>";
  
  html += "<p>IP Address: " + WiFi.localIP().toString() + "</p>";
  html += "</body></html>";
  
  server.send(200, "text/html", html);
}

void WebInterface::handleSave() {
  if (!server.authenticate("admin", SystemSettings.webPassword.c_str())) {
    return server.requestAuthentication();
  }
  
  SystemSettings.alarmEnabled = server.hasArg("alarm_on");
  if (server.hasArg("alarm_h")) SystemSettings.alarmHour = server.arg("alarm_h").toInt();
  if (server.hasArg("alarm_m")) SystemSettings.alarmMinute = server.arg("alarm_m").toInt();
  SystemSettings.saveAlarm();

  if (server.hasArg("cal1")) SystemSettings.calendarURLs[0] = server.arg("cal1");
  if (server.hasArg("name1")) SystemSettings.calendarNames[0] = server.arg("name1");
  
  if (server.hasArg("cal2")) SystemSettings.calendarURLs[1] = server.arg("cal2");
  if (server.hasArg("name2")) SystemSettings.calendarNames[1] = server.arg("name2");
  
  if (server.hasArg("cal3")) SystemSettings.calendarURLs[2] = server.arg("cal3");
  if (server.hasArg("name3")) SystemSettings.calendarNames[2] = server.arg("name3");
  SystemSettings.saveCalendars();

  // Meeting reminder settings
  for (int i = 0; i < 3; i++) {
    String advKey = "rem_adv" + String(i + 1);
    String tuneKey = "rem_tune" + String(i + 1);
    if (server.hasArg(advKey)) SystemSettings.reminderAdvance[i] = server.arg(advKey).toInt();
    if (server.hasArg(tuneKey)) SystemSettings.reminderTune[i] = server.arg(tuneKey).toInt();
  }
  SystemSettings.saveReminders();

  if (server.hasArg("web_pass") && server.arg("web_pass").length() > 0) {
    SystemSettings.webPassword = server.arg("web_pass");
    SystemSettings.savePassword();
  }
  
  String html = "<html><body><h1>Settings Saved</h1><p>Redirecting...</p><script>setTimeout(function(){window.location.href='/';}, 2000);</script></body></html>";
  server.send(200, "text/html", html);
}

void WebInterface::handleReboot() {
  if (!server.authenticate("admin", SystemSettings.webPassword.c_str())) {
    return server.requestAuthentication();
  }
  server.send(200, "text/plain", "Rebooting...");
  delay(1000);
  ESP.restart();
}

void WebInterface::handleTestAudio() {
  if (!server.authenticate("admin", SystemSettings.webPassword.c_str())) {
    return server.requestAuthentication();
  }
  server.send(200, "text/plain", "Audio is disabled on this hardware configuration.");
}

void WebInterface::handleTestBuzzer() {
  if (!server.authenticate("admin", SystemSettings.webPassword.c_str())) {
    return server.requestAuthentication();
  }
  int tune = 1;
  if (server.hasArg("tune")) tune = server.arg("tune").toInt();
  if (tune < 1 || tune > BUZZER_NUM_TUNES) tune = 1;
  
  Buzzer.playTune(tune);
  
  String name = BUZZER_TUNE_NAMES[tune - 1];
  server.send(200, "text/html", "<html><body><h2>Played: " + name + "</h2><p><a href='/'>Back to settings</a></p></body></html>");
}
