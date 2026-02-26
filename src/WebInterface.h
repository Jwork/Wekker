#ifndef WEB_INTERFACE_H
#define WEB_INTERFACE_H

#include <WebServer.h>

class WebInterface {
public:
    void begin();
    void handleClient();

private:
    static void handleRoot();
    static void handleSave();
    static void handleReboot();
    static void handleTestAudio();
    static void handleTestBuzzer();
};

extern WebInterface WebUI;

#endif
