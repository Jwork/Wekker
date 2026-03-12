#ifndef DISPLAY_DRIVER_H
#define DISPLAY_DRIVER_H

#include <Arduino.h>
#include <GxEPD2_BW.h>
#include <gdem/GxEPD2_397_GDEM0397T81.h>
#include <Fonts/FreeMonoBold24pt7b.h>
#include <Fonts/FreeMonoBold18pt7b.h>
#include <Fonts/FreeMonoBold12pt7b.h>
#include <Fonts/FreeMono9pt7b.h>
#include "CalendarManager.h"

class DisplayDriver {
public:
    DisplayDriver();
    void init();
    void showBootScreen();
    void updateBootStatus(String text);
    void displayFullUpdate();
    void displayEventsUpdate();
    void displayPartialUpdate();
    void displayRefreshCycle();
    void showMenuScreen(int selectedItem, bool initialDraw = true);
    void showIPScreen(String ip);
    void showMessage(String line1, String line2, String line3);
    void showConfigModeScreen();
    void sleep();

    // Current scroll offset for the event list (index of first valid event shown)
    int eventScrollOffset = 0;

private:
    int previousMinute = -1;

    void drawTime(const struct tm* timeinfo);
    void drawDate(const struct tm* timeinfo);
    void drawEvents(time_t now, int startIndex);
    void drawFooter();
    void drawContent(const struct tm* timeinfo, time_t now, bool partial);
    void drawQRCode(const char* url, int startX, int startY, int pixelSize);
};

extern DisplayDriver Display;

#endif
