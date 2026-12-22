// Stand-in for the WiFi setup portal: only reports that it was called.
#pragma once
#include <Arduino.h>

class WiFiManager {
public:
    void setConfigPortalTimeout(unsigned long) {}
    void resetSettings() {
        puts("[wifimanager] reset");
        fflush(stdout);
    }
    bool autoConnect(const char *, const char *) { return true; }
    bool startConfigPortal(const char *, const char *) {
        puts("[wifimanager] portal");
        fflush(stdout);
        return true;
    }
};
