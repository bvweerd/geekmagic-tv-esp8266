// The libraries first: display.h includes TFT_eSPI, which switches off names that they need (FS_NO_GLOBALS)
#include <ESP8266WiFi.h>
#include <WiFiManager.h>

#include "wifi_setup.h"
#include "config.h"
#include "display.h"
#include "logger.h"
#include "settings.h"

bool wifiFailsafeMode = false;
String apPassword = "";

static WiFiManager wifiManager;
static unsigned long lastWiFiCheck = 0;
static unsigned long lastWiFiReconnectAttempt = 0;

// Generate a random numeric password with the hardware random number generator
static String generateRandomPassword(int length) {
    String password = "";
    for (int i = 0; i < length; i++) {
        password += (char)('0' + ESP.random() % 10);
    }
    return password;
}

static bool tryConnectWiFi(int maxAttempts) {
    Serial.printf("Attempting WiFi connection (max %d attempts)...\n", maxAttempts);

    for (int attempt = 1; attempt <= maxAttempts; attempt++) {
        Serial.printf("WiFi attempt %d/%d\n", attempt, maxAttempts);
        char msgBuffer[64];
        snprintf(msgBuffer, sizeof(msgBuffer), "WiFi...\nAttempt %d/%d", attempt, maxAttempts);
        displayShowMessage(msgBuffer);

        WiFi.mode(WIFI_STA);
        WiFi.begin();

        unsigned long startAttempt = millis();
        while (WiFi.status() != WL_CONNECTED &&
               millis() - startAttempt < WIFI_CONNECTION_TIMEOUT) {
            delay(100);
            powerCycleWindowCheck();
        }

        // Wait for IP address to be assigned after WiFi connection
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println(F("WiFi associated, waiting for IP..."));
            unsigned long ipWaitStart = millis();
            while (WiFi.localIP() == IPAddress(0, 0, 0, 0) &&
                   millis() - ipWaitStart < 10000) { // Wait up to 10 seconds for IP
                delay(100);
            }
        }

        if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
            Serial.println(F("WiFi connected!"));
            Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());

            char ipMsgBuffer[64];
            snprintf(ipMsgBuffer, sizeof(ipMsgBuffer), "WiFi OK\n%s", WiFi.localIP().toString().c_str());
            displayShowMessage(ipMsgBuffer);
            delay(2000);
            return true;
        }

        // Exponential backoff between retries (except on last attempt)
        if (attempt < maxAttempts) {
            int delayMs = WIFI_RETRY_DELAY_MS * (1 << (attempt - 1)); // 2s, 4s, 8s, 16s...
            delayMs = min(delayMs, 30000);                            // Cap at 30 seconds
            Serial.printf("Retry in %d ms...\n", delayMs);
            delay(delayMs);
        }
    }

    return false;
}

// Starts the clock's own network and shows its name and password. The saved WiFi network stays saved:
// monitorWiFi keeps trying it. (WiFi.disconnect(true) would erase it.)
static void startFailsafeAP() {
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(WIFI_AP_NAME, apPassword.c_str())) {
        Serial.println(F("AP start failed, retrying after delay..."));
        delay(2000);
        WiFi.mode(WIFI_OFF);
        delay(500);
        WiFi.mode(WIFI_AP);
        delay(500);
        bool started = WiFi.softAP(WIFI_AP_NAME, apPassword.c_str());
        Serial.printf("Retry AP start result: %s\n", started ? "SUCCESS" : "FAILED");
    }

    wifiFailsafeMode = true;
    lastWiFiReconnectAttempt = millis();

    String ip = WiFi.softAPIP().toString();
    Serial.printf("Failsafe AP: SSID %s, password %s, IP %s\n", WIFI_AP_NAME, apPassword.c_str(), ip.c_str());
    displayShowAPScreen(WIFI_AP_NAME, apPassword.c_str(), ip.c_str());
}

void setupWiFi() {
    displayShowMessage(F("WiFi Setup..."));
    apPassword = generateRandomPassword(8);

    if (WiFi.SSID().isEmpty()) {
        Serial.println(F("No saved WiFi credentials - going directly to failsafe AP"));
        startFailsafeAP();
        return;
    }
    if (tryConnectWiFi(WIFI_RETRY_ATTEMPTS)) {
        return;
    }

    Serial.printf("WiFi connection failed - starting the config portal (timeout: %d seconds)\n", WIFI_TIMEOUT);
    displayShowAPScreen(WIFI_AP_NAME, apPassword.c_str(), "192.168.4.1");
    wifiManager.setConfigPortalTimeout(WIFI_TIMEOUT);
    if (!wifiManager.autoConnect(WIFI_AP_NAME, apPassword.c_str())) {
        startFailsafeAP();
        return;
    }

    displayState.apMode = false;
    displayShowMessage("WiFi OK\n" + WiFi.localIP().toString());
    delay(2000);
}

void monitorWiFi() {
    if (wifiFailsafeMode) {
        // Try the saved network now and then, but not while someone is connected to the clock's own network
        if (WiFi.SSID().isEmpty() || WiFi.softAPgetStationNum() > 0 ||
            millis() - lastWiFiReconnectAttempt <= WIFI_RECONNECT_INTERVAL) {
            return;
        }
        Serial.println(F("Failsafe mode: attempting WiFi reconnection..."));
        if (tryConnectWiFi(2)) {
            ESP.restart(); // Starts the services that need a connection
        }
        startFailsafeAP(); // Trying to connect switched it off
        return;
    }

    if (millis() - lastWiFiCheck > WIFI_MONITOR_INTERVAL) {
        lastWiFiCheck = millis();
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println(F("WiFi connection lost - attempting reconnection"));
            if (!tryConnectWiFi(3)) {
                startFailsafeAP();
            }
        }
    }
}

void openConfigPortal() {
    displayShowAPScreen(WIFI_AP_NAME, apPassword.c_str(), "192.168.4.1");
    wifiManager.setConfigPortalTimeout(WIFI_TIMEOUT);
    wifiManager.startConfigPortal(WIFI_AP_NAME, apPassword.c_str());
    // Connected, or nobody used the portal: start again with the saved network
    ESP.restart();
}

void connectToNetwork(const String &ssid, const String &password) {
    String oldSsid = WiFi.SSID();
    String oldPassword = WiFi.psk();
    logPrintf("Connecting to WiFi network %s", ssid.c_str());

    WiFi.persistent(true); // Save the network
    WiFi.setAutoReconnect(true);
    WiFi.softAPdisconnect(true);
    delay(100);
    WiFi.mode(WIFI_STA);
    delay(100);
    WiFi.begin(ssid.c_str(), password.c_str());

    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
        delay(500);
    }
    if (WiFi.status() == WL_CONNECTED) {
        delay(1000);
        ESP.restart();
    }

    logPrintf("Failed to connect to %s", ssid.c_str());
    if (oldSsid.isEmpty()) {
        startFailsafeAP();
    } else {
        WiFi.begin(oldSsid.c_str(), oldPassword.c_str(), 0, nullptr, false); // Save the old network again
        delay(100);
        ESP.restart();
    }
}

void factoryReset() {
    logPrint(F("Performing factory reset..."));
    displayState.apMode = false;
    displayShowMessage(F("Factory Reset"));

    WiFi.disconnect(true); // Also erases the saved network
    delay(100);
    wifiManager.resetSettings();
    delay(100);
    ESP.eraseConfig();
    delay(100);

    settingsReset(appSettings);
    settingsSave(appSettings);
    bootCounterReset();
    powerCycleCounterReset();

    Serial.println(F("Factory reset complete. Restarting..."));
    delay(3000);
    ESP.restart();
}
