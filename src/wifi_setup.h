#ifndef WIFI_SETUP_H
#define WIFI_SETUP_H

#include <Arduino.h>

extern bool wifiFailsafeMode; // True while the clock has its own network instead of a connection
extern String apPassword;     // Password of that network, new at every start

void setupWiFi();
void monitorWiFi();
void openConfigPortal();
void connectToNetwork(const String &ssid, const String &password);
void factoryReset(); // Erases the settings and the WiFi network, then restarts

#endif
