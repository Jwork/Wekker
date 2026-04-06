#include "DisplayDriver.h"
#include "Config.h"
#include <WiFi.h>
#include <SPI.h>
#include "media/jk.h"
#include <qrcode.h>

// Define the display instance
// 3.97" 480x800 display.
GxEPD2_BW<GxEPD2_397_GDEM0397T81, GxEPD2_397_GDEM0397T81::HEIGHT> epd(GxEPD2_397_GDEM0397T81(/*CS=*/ 15, /*DC=*/ 27, /*RST=*/ 26, /*BUSY=*/ 25));

DisplayDriver Display;

DisplayDriver::DisplayDriver() {
}

void DisplayDriver::init() {
    Serial.println("Initializing DisplayDriver (GxEPD2)...");
    
    // Power on the display
    pinMode(33, OUTPUT);
    digitalWrite(33, HIGH);
    delay(100); 

    // Initialize SPI
    SPI.end(); 
    SPI.begin(13, 12, 14, 15);

    epd.init(115200, true, 20, false);
    
    // Rotation 3 (Portrait Inverted 480x800 based on user feedback)
    epd.setRotation(3);
    
    epd.setFullWindow();
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
    } while (epd.nextPage());

    Serial.println("DisplayDriver initialized successfully.");
}

void DisplayDriver::showBootScreen() {
    Serial.println("Showing Boot Screen...");
    epd.setFullWindow();
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
        
        // Draw Logo
        // Image 300x300. Screen 480x800.
        // X Center: (480 - 300) / 2 = 90
        // Y Pos: 200
        // Using (White, Black) to invert standard '1=Black' behavior if the source assumes 1=White
        epd.drawBitmap(90, 200, epd_bitmap_JK_LOGO, 300, 300, GxEPD_WHITE, GxEPD_BLACK);
        
        // Draw Text
        epd.setFont(&FreeMonoBold18pt7b);
        epd.setTextColor(GxEPD_BLACK);
        const char* text = "Booting...";
        
        int16_t tbx, tby; uint16_t tbw, tbh;
        epd.getTextBounds(text, 0, 0, &tbx, &tby, &tbw, &tbh);
        
        int x = (epd.width() - tbw) / 2;
        int y = 550;
        
        epd.setCursor(x, y);
        epd.print(text);
        
    } while (epd.nextPage());
    Serial.println("Boot Screen displayed.");
}

void DisplayDriver::updateBootStatus(String text) {
    Serial.println("Boot Status: " + text);
    
    // Partial update area for text
    // Text was at 550. Height of 18pt font is approx 25-30px.
    // Area 520 to 580.
    uint16_t x = 0;
    uint16_t y = 520;
    uint16_t w = epd.width();
    uint16_t h = 60;
    
    epd.setPartialWindow(x, y, w, h);
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
        
        epd.setFont(&FreeMonoBold12pt7b); // Slightly smaller for status updates
        epd.setTextColor(GxEPD_BLACK);
        
        int16_t tbx, tby; uint16_t tbw, tbh;
        epd.getTextBounds(text.c_str(), 0, 0, &tbx, &tby, &tbw, &tbh);
        
        int tx = (epd.width() - tbw) / 2;
        int ty = 550; // Same baseline
        
        epd.setCursor(tx, ty);
        epd.print(text);
        
    } while (epd.nextPage());
}

void DisplayDriver::displayFullUpdate() {
    Serial.println("Performing full display update...");
    time_t now;
    time(&now);
    struct tm timeinfo;
    gmtime_r(&now, &timeinfo);  // falls back to epoch 0 (00:00) if not yet synced
    localtime_r(&now, &timeinfo);

    epd.setFullWindow();
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
        drawContent(&timeinfo, now, false);
    } while (epd.nextPage());
    
    this->previousMinute = timeinfo.tm_min;
    Serial.println("Full display update complete.");
}

void DisplayDriver::displayPartialUpdate() {
    time_t now;
    time(&now);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);

    if (timeinfo.tm_min == this->previousMinute) {
        return; // No change
    }
    
    Serial.printf("Performing partial update for minute: %d\n", timeinfo.tm_min);

    // Partial Update for Time Area
    // Moved up to reduce margin. 
    // Window Y: 10 to 120.
    
    uint16_t x = 0;
    uint16_t y = 10;
    uint16_t w = epd.width(); 
    uint16_t h = 110; 

    epd.setPartialWindow(x, y, w, h);
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE); 
        drawTime(&timeinfo);
    } while (epd.nextPage());

    this->previousMinute = timeinfo.tm_min;
}

void DisplayDriver::drawContent(const struct tm* timeinfo, time_t now, bool partial) {
    drawTime(timeinfo);
    if (!partial) {
        drawDate(timeinfo);
        drawEvents(now, eventScrollOffset);
        drawFooter();
    }
}

void DisplayDriver::drawTime(const struct tm* timeinfo) {
    char timeStr[6];
    strftime(timeStr, sizeof(timeStr), "%H:%M", timeinfo);
    
    // Retro Mono Font
    epd.setFont(&FreeMonoBold24pt7b);
    epd.setTextSize(2); // Scale 2x
    epd.setTextColor(GxEPD_BLACK);
    
    int16_t tbx, tby; uint16_t tbw, tbh;
    epd.getTextBounds(timeStr, 0, 0, &tbx, &tby, &tbw, &tbh);
    
    // Center X dynamically
    int x = (epd.width() - tbw) / 2 - tbx;
    // Moved up from 150 to 90
    int y = 90; 
    
    epd.setCursor(x, y);
    epd.print(timeStr);
    
    epd.setTextSize(1);
}

void DisplayDriver::drawDate(const struct tm* timeinfo) {
    char dateStr[30];
    strftime(dateStr, sizeof(dateStr), "%A, %B %d", timeinfo);
    
    epd.setFont(&FreeMonoBold12pt7b);
    epd.setTextColor(GxEPD_BLACK);
    
    int16_t tbx, tby; uint16_t tbw, tbh;
    epd.getTextBounds(dateStr, 0, 0, &tbx, &tby, &tbw, &tbh);
    
    int x = (epd.width() - tbw) / 2 - tbx;
    // Moved up from 200 to 140
    int y = 140;
    
    epd.setCursor(x, y);
    epd.print(dateStr);
    
    // Separator
    int line_w = 400;
    int line_x = (epd.width() - line_w) / 2;
    epd.drawLine(line_x, 160, line_x + line_w, 160, GxEPD_BLACK);
    epd.drawLine(line_x, 163, line_x + line_w, 163, GxEPD_BLACK);
}

void DisplayDriver::drawEvents(time_t now, int startIndex) {
    // Moved up from 260 to 190
    int y_cursor = 190;
    int event_count = 0;   // how many events have been drawn
    int validSeen  = 0;    // how many valid events have been counted total

    int x_margin = 20;
    int line_height = 30;

    // First pass: count total valid events so we know whether to show arrows
    int totalValid = 0;
    for (int i = 0; i < CalManager.eventCount; i++) {
        if (CalManager.events[i].startTimestamp >= (now - 900)) totalValid++;
    }

    // Second pass: draw events starting from startIndex
    for (int i = 0; i < CalManager.eventCount && event_count < 8; i++) {
        if (CalManager.events[i].startTimestamp >= (now - 900)) {
            if (validSeen < startIndex) {
                validSeen++;
                continue; // skip events before the scroll window
            }
            validSeen++;

            // Summary
            epd.setFont(&FreeMonoBold12pt7b);
            String summary = CalManager.events[i].summary;
            if (summary.length() > 35) summary = summary.substring(0, 32) + "...";
            epd.setCursor(x_margin, y_cursor + 20);
            epd.print(summary);
            y_cursor += line_height;

            // Time line
            struct tm evtTm;
            localtime_r(&CalManager.events[i].startTimestamp, &evtTm);
            char timeBuf[64];
            String relativeDate = CalManager.getRelativeDateLabel(CalManager.events[i].startTimestamp);

            if (CalManager.events[i].isAllDay) {
                snprintf(timeBuf, sizeof(timeBuf), "%s, All Day", relativeDate.c_str());
            } else {
                char timePart[6];
                strftime(timePart, sizeof(timePart), "%H:%M", &evtTm);
                snprintf(timeBuf, sizeof(timeBuf), "%s, %s", relativeDate.c_str(), timePart);
            }

            epd.setFont(&FreeMono9pt7b);
            epd.setCursor(x_margin, y_cursor + 15);
            epd.print(timeBuf);
            y_cursor += line_height + 10; // Extra gap

            // Dashed separator
            for (int lx = x_margin; lx < (epd.width() - x_margin); lx += 10) {
                epd.drawPixel(lx,   y_cursor, GxEPD_BLACK);
                epd.drawPixel(lx+1, y_cursor, GxEPD_BLACK);
            }
            y_cursor += 10;

            event_count++;
        }
    }

    // Scroll indicator arrows
    int arrowX = epd.width() - 18;
    if (startIndex > 0) {
        // Up arrow ▲ at top of event area
        epd.fillTriangle(arrowX,     195,
                         arrowX - 9, 213,
                         arrowX + 9, 213, GxEPD_BLACK);
    }
    if (startIndex + 8 < totalValid) {
        // Down arrow ▼ near bottom of screen
        epd.fillTriangle(arrowX,     785,
                         arrowX - 9, 767,
                         arrowX + 9, 767, GxEPD_BLACK);
    }

    if (event_count == 0 && startIndex == 0) {
        epd.setFont(&FreeMonoBold18pt7b);
        const char* msg = "NO EVENTS";
        int16_t tbx, tby; uint16_t tbw, tbh;
        epd.getTextBounds(msg, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw) / 2, 400);
        epd.print(msg);
    }
}

void DisplayDriver::drawFooter() {
    if (CalManager.hasSyncError) {
        // Draw Warning Triangle at top right
        int x_center = epd.width() - 30; // Center X for icon from right edge
        int y_bottom = 40; // Bottom Y of icon (from top edge)
        int size = 20; // Size of triangle
        
        // Triangle pointing down: (x_center - size/2, y_bottom - size), (x_center + size/2, y_bottom - size), (x_center, y_bottom)
        epd.fillTriangle(x_center - (size/2), y_bottom - size, 
                         x_center + (size/2), y_bottom - size, 
                         x_center, y_bottom, 
                         GxEPD_BLACK);
        
        // Draw Exclamation Mark (White on Black)
        // Vertical line: (x_center, y_bottom - size + 5) to (x_center, y_bottom - 7)
        // Dot: (x_center, y_bottom - 3)
        epd.drawLine(x_center, y_bottom - size + 5, x_center, y_bottom - 8, GxEPD_WHITE);
        epd.drawLine(x_center+1, y_bottom - size + 5, x_center+1, y_bottom - 8, GxEPD_WHITE); // Thicker
        
        epd.drawPixel(x_center, y_bottom - 4, GxEPD_WHITE);
        epd.drawPixel(x_center+1, y_bottom - 4, GxEPD_WHITE);
        epd.drawPixel(x_center, y_bottom - 3, GxEPD_WHITE);
        epd.drawPixel(x_center+1, y_bottom - 3, GxEPD_WHITE);
    }
}

void DisplayDriver::showMessage(String line1, String line2, String line3) {
    epd.setFullWindow();
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
        
        epd.setTextColor(GxEPD_BLACK);
        int16_t tbx, tby; uint16_t tbw, tbh;
        
        epd.setFont(&FreeMonoBold18pt7b);
        epd.getTextBounds(line1.c_str(), 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 100);
        epd.print(line1);
        
        epd.setFont(&FreeMonoBold12pt7b);
        epd.getTextBounds(line2.c_str(), 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 140);
        epd.print(line2);
        
        epd.setFont(&FreeMono9pt7b);
        epd.getTextBounds(line3.c_str(), 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 180);
        epd.print(line3);
        
    } while (epd.nextPage());
}

void DisplayDriver::showConfigModeScreen() {
    Serial.println("Showing Config Mode Screen...");
    epd.setFullWindow();
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
        
        // Draw Logo at top
        // Image 300x300. Screen 480x800.
        // X Center: (480 - 300) / 2 = 90
        // Y Pos: 80 (higher to make room for text)
        epd.drawBitmap(90, 80, epd_bitmap_JK_LOGO, 300, 300, GxEPD_WHITE, GxEPD_BLACK);
        
        epd.setTextColor(GxEPD_BLACK);
        int16_t tbx, tby; uint16_t tbw, tbh;
        
        // Title
        epd.setFont(&FreeMonoBold18pt7b);
        const char* title = "Config Mode";
        epd.getTextBounds(title, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 420);
        epd.print(title);
        
        // Separator line
        int line_w = 400;
        int line_x = (epd.width() - line_w) / 2;
        epd.drawLine(line_x, 440, line_x + line_w, 440, GxEPD_BLACK);
        
        // Instructions
        epd.setFont(&FreeMonoBold12pt7b);
        const char* line1 = "1. Connect to WiFi:";
        epd.getTextBounds(line1, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 490);
        epd.print(line1);
        
        // SSID (larger, bold)
        epd.setFont(&FreeMonoBold18pt7b);
        const char* ssid = CONFIG_MODE_SSID;
        epd.getTextBounds(ssid, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 535);
        epd.print(ssid);
        
        epd.setFont(&FreeMonoBold12pt7b);
        const char* line2 = "2. Open browser";
        epd.getTextBounds(line2, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 590);
        epd.print(line2);
        
        // IP Address
        epd.setFont(&FreeMono9pt7b);
        const char* line3 = "(or go to 192.168.4.1)";
        epd.getTextBounds(line3, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 625);
        epd.print(line3);
        
        epd.setFont(&FreeMonoBold12pt7b);
        const char* line4 = "3. Configure your clock";
        epd.getTextBounds(line4, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 680);
        epd.print(line4);

        // QR code — scans to http://192.168.4.1 (the WiFiManager portal)
        // Version 3 QR = 29 modules × 3px = 87×87px, centered on 480px wide screen
        epd.setFont(&FreeMono9pt7b);
        const char* qrHint = "Scan QR to open portal:";
        epd.getTextBounds(qrHint, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw) / 2, 705);
        epd.print(qrHint);

        int qrPixelSize = 3;
        int qrDim = 29 * qrPixelSize; // 87px
        int qrX = (epd.width() - qrDim) / 2; // 196
        int qrY = 712;
        drawQRCode("http://192.168.4.1", qrX, qrY, qrPixelSize);
        
    } while (epd.nextPage());
    Serial.println("Config Mode Screen displayed.");
}

void DisplayDriver::sleep() {
    epd.hibernate();
}

// ─── New methods ─────────────────────────────────────────────────────────────

void DisplayDriver::displayEventsUpdate() {
    time_t now;
    time(&now);

    // Partial window covering the events area only (below date separator line)
    uint16_t x = 0;
    uint16_t y = 164;
    uint16_t w = epd.width();
    uint16_t h = 626; // down to y≈790

    epd.setPartialWindow(x, y, w, h);
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
        drawEvents(now, eventScrollOffset);
    } while (epd.nextPage());
}

void DisplayDriver::showIPScreen(String ip) {
    Serial.println("Showing IP screen: " + ip);
    String url = "http://" + ip;

    epd.setFullWindow();
    epd.firstPage();
    do {
        epd.fillScreen(GxEPD_WHITE);
        epd.setTextColor(GxEPD_BLACK);
        int16_t tbx, tby; uint16_t tbw, tbh;

        // Title
        epd.setFont(&FreeMonoBold18pt7b);
        const char* title = "Web Interface";
        epd.getTextBounds(title, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw) / 2, 80);
        epd.print(title);

        // Separator
        int line_w = 400;
        int line_x = (epd.width() - line_w) / 2;
        epd.drawLine(line_x, 100, line_x + line_w, 100, GxEPD_BLACK);

        // QR code — 3px/module, version 3 = 29 modules → 87×87 px
        int qrPixelSize = 5; // larger for easy scanning
        int qrDim = 29 * qrPixelSize; // 145px
        int qrX = (epd.width() - qrDim) / 2;
        int qrY = 130;
        drawQRCode(url.c_str(), qrX, qrY, qrPixelSize);

        // URL text below QR
        epd.setFont(&FreeMonoBold12pt7b);
        epd.getTextBounds(url.c_str(), 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw) / 2, qrY + qrDim + 36);
        epd.print(url);

        // Hint
        epd.setFont(&FreeMono9pt7b);
        const char* hint1 = "Scan QR or type URL in browser";
        epd.getTextBounds(hint1, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw) / 2, qrY + qrDim + 65);
        epd.print(hint1);

        const char* hint2 = "CENTER = enter config portal";
        epd.getTextBounds(hint2, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw) / 2, qrY + qrDim + 88);
        epd.print(hint2);

        const char* hint3 = "UP/DOWN = go back to menu";
        epd.getTextBounds(hint3, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw) / 2, qrY + qrDim + 111);
        epd.print(hint3);

    } while (epd.nextPage());
}

void DisplayDriver::displayRefreshCycle() {
    Serial.println("Performing display refresh cycle (ghosting fix)...");

    // Alternate between full-black and full-white several times to exercise all pixels
    for (int pass = 0; pass < 4; pass++) {
        uint16_t color = (pass % 2 == 0) ? GxEPD_BLACK : GxEPD_WHITE;
        epd.setFullWindow();
        epd.firstPage();
        do {
            epd.fillScreen(color);
        } while (epd.nextPage());
    }

    // Restore the normal clock face
    displayFullUpdate();
    Serial.println("Refresh cycle complete.");
}

void DisplayDriver::showMenuScreen(int selectedItem, bool initialDraw) {
    const char* items[4] = {
        "1. Refresh Screen",
        "2. Restart",
        "3. Advanced Options",
        "4. Reset Device"
    };

    // First draw: full waveform refresh clears any previous screen content.
    // Navigation updates: partial window over just the items area — ~300 ms
    // instead of ~2 s, making button presses feel instant.
    if (initialDraw) {
        epd.setFullWindow();
    } else {
        // Items area: y = 150 to 690 (covers all 4 item rows + padding)
        epd.setPartialWindow(0, 150, epd.width(), 540);
    }

    epd.firstPage();
    do {
        if (initialDraw) {
            epd.fillScreen(GxEPD_WHITE);
        } else {
            epd.fillRect(0, 150, epd.width(), 540, GxEPD_WHITE);
        }
        epd.setTextColor(GxEPD_BLACK);
        int16_t tbx, tby; uint16_t tbw, tbh;

        if (initialDraw) {
            // Title (only drawn on first open — stays visible across partial updates)
            epd.setFont(&FreeMonoBold18pt7b);
            const char* title = "MENU";
            epd.getTextBounds(title, 0, 0, &tbx, &tby, &tbw, &tbh);
            epd.setCursor((epd.width() - tbw) / 2, 80);
            epd.print(title);

            int line_w = 400;
            int line_x = (epd.width() - line_w) / 2;
            epd.drawLine(line_x, 100, line_x + line_w, 100, GxEPD_BLACK);
            epd.drawLine(line_x, 103, line_x + line_w, 103, GxEPD_BLACK);

            // Footer hints
            epd.setFont(&FreeMono9pt7b);
            const char* hint1 = "UP / DOWN = Navigate";
            const char* hint2 = "CENTER = Select  (30s auto-exit)";
            epd.getTextBounds(hint1, 0, 0, &tbx, &tby, &tbw, &tbh);
            epd.setCursor((epd.width() - tbw) / 2, 730);
            epd.print(hint1);
            epd.getTextBounds(hint2, 0, 0, &tbx, &tby, &tbw, &tbh);
            epd.setCursor((epd.width() - tbw) / 2, 760);
            epd.print(hint2);
        }

        // Menu item rows — always redrawn
        int y_start = 200;
        int y_step  = 130;
        for (int i = 0; i < 4; i++) {
            int item_y  = y_start + i * y_step;
            int box_top = item_y - 28;
            int box_h   = 38;

            epd.setFont(&FreeMonoBold12pt7b);
            epd.getTextBounds(items[i], 0, 0, &tbx, &tby, &tbw, &tbh);

            if (i == selectedItem) {
                epd.fillRect(10, box_top, epd.width() - 20, box_h, GxEPD_BLACK);
                epd.setTextColor(GxEPD_WHITE);
            } else {
                epd.setTextColor(GxEPD_BLACK);
            }
            epd.setCursor((epd.width() - tbw) / 2, item_y);
            epd.print(items[i]);
            epd.setTextColor(GxEPD_BLACK);
        }

    } while (epd.nextPage());
}

void DisplayDriver::drawQRCode(const char* url, int startX, int startY, int pixelSize) {
    QRCode qrcode;
    // Version 3 = 29×29 modules; sufficient for short http:// URLs
    uint8_t qrcodeData[qrcode_getBufferSize(3)];
    qrcode_initText(&qrcode, qrcodeData, 3, ECC_LOW, url);

    for (uint8_t gy = 0; gy < qrcode.size; gy++) {
        for (uint8_t gx = 0; gx < qrcode.size; gx++) {
            if (qrcode_getModule(&qrcode, gx, gy)) {
                epd.fillRect(startX + gx * pixelSize,
                             startY + gy * pixelSize,
                             pixelSize, pixelSize, GxEPD_BLACK);
            }
        }
    }
}
