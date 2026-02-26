#include "DisplayDriver.h"
#include "Config.h"
#include <WiFi.h>
#include <SPI.h>
#include "media/jk.h"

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
    struct tm timeinfo;
    if(!getLocalTime(&timeinfo)){
        Serial.println("Failed to get time for full update.");
        return;
    }
    
    time_t now;
    time(&now);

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
    struct tm timeinfo;
    if(!getLocalTime(&timeinfo)){
        return;
    }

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
        drawEvents(now);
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

void DisplayDriver::drawEvents(time_t now) {
    // Moved up from 260 to 190
    int y_cursor = 190;
    int event_count = 0;
    
    int x_margin = 20;
    int line_height = 30;
    int max_w = epd.width() - (x_margin * 2);
    
    for (int i = 0; i < CalManager.eventCount && event_count < 8; i++) {
        if (CalManager.events[i].startTimestamp >= (now - 900)) {
            
            // Summary
            epd.setFont(&FreeMonoBold12pt7b);
            
            // Truncate logic
            // Mono font char width is approx constant.
            // Let's say 12pt mono is ~12-14px wide. 440px / 14 = ~31 chars.
            // We'll try 35 chars and ellipses.
            String summary = CalManager.events[i].summary;
            if (summary.length() > 35) summary = summary.substring(0, 32) + "...";
            
            epd.setCursor(x_margin, y_cursor + 20);
            epd.print(summary);
            y_cursor += line_height;
            
            // Time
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
            
            // Dashed Line
            for(int lx=x_margin; lx < (epd.width() - x_margin); lx+=10) {
                epd.drawPixel(lx, y_cursor, GxEPD_BLACK);
                epd.drawPixel(lx+1, y_cursor, GxEPD_BLACK);
            }
            y_cursor += 10;
            
            event_count++;
        }
    }
    
    if (event_count == 0) {
        epd.setFont(&FreeMonoBold18pt7b);
        const char* msg = "NO EVENTS";
        int16_t tbx, tby; uint16_t tbw, tbh;
        epd.getTextBounds(msg, 0, 0, &tbx, &tby, &tbw, &tbh);
        epd.setCursor((epd.width() - tbw)/2, 400);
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
        
    } while (epd.nextPage());
    Serial.println("Config Mode Screen displayed.");
}

void DisplayDriver::sleep() {
    epd.hibernate();
}
