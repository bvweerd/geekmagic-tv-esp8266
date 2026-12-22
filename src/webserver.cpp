// The libraries first: display.h includes TFT_eSPI, which switches off names that they need (FS_NO_GLOBALS)
#include <ArduinoJson.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>

#include "webserver.h"
#include "config.h"
#include "display.h"
#include "logger.h"
#include "settings.h"
#include "storage.h"
#include "web_pages.h"
#include "wifi_setup.h"

static ESP8266WebServer server(WEB_SERVER_PORT);

int currentBrightness = 70;
int currentTheme = 0;
char currentImage[DISPLAY_PATH_BUFFER_SIZE];

static File uploadFile;
static String uploadPath;       // File being uploaded; empty when the upload was refused
static const char *uploadError; // Why the upload failed, or nullptr
static String firmwareError;    // Why the firmware update failed; empty when it did not
static bool firmwareReceived = false;

static void sendText(int code, const String &text) {
    server.send(code, "text/plain", text);
}

static void sendJson(const JsonDocument &doc) {
    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
}

// Is this address (an Origin or Referer header) a page of this clock?
static bool isOwnPage(const String &address) {
    int start = address.indexOf("://");
    if (start < 0) {
        return false; // Among others "null", the origin of a sandboxed page
    }
    start += 3;
    int end = address.indexOf('/', start);
    return address.substring(start, end < 0 ? address.length() : end).equalsIgnoreCase(server.hostHeader());
}

// The clock has no login, so any website open in a browser on the same network could send it commands. A browser
// tells which page a request comes from; Home Assistant and scripts send neither header.
static bool fromOtherSite() {
    const String &origin = server.header("Origin");
    const String &referer = server.header("Referer");
    return (origin.length() && !isOwnPage(origin)) || (referer.length() && !isOwnPage(referer));
}

// Wraps a handler that changes something.
static ESP8266WebServer::THandlerFunction protect(void (*handler)()) {
    return [handler]() {
        if (fromOtherSite()) {
            sendText(403, F("Request from another website refused"));
        } else {
            handler();
        }
    };
}

// Reads a whole number; false when the text is anything else.
static bool parseNumber(const String &text, long &value) {
    char *end;
    value = strtol(text.c_str(), &end, 10);
    return text.length() && *end == '\0';
}

static void handleAppJson() {
    JsonDocument doc;
    doc["theme"] = currentTheme;
    doc["brt"] = currentBrightness;
    doc["img"] = currentImage;
    doc["gmtOffset"] = appSettings.gmtOffset;
    sendJson(doc);
}

static void handleSpaceJson() {
    FSInfo info;
    LittleFS.info(info);
    JsonDocument doc;
    doc["total"] = info.totalBytes;
    doc["free"] = info.totalBytes - info.usedBytes;
    sendJson(doc);
}

static void handleBrtJson() {
    JsonDocument doc;
    doc["brt"] = String(currentBrightness); // Text, as in the GeekMagic API
    sendJson(doc);
}

static void handleVersionJson() {
    JsonDocument doc;
    doc["version"] = FIRMWARE_VERSION_STRING;
    sendJson(doc);
}

static void handleSet() {
    long brightness = 0, theme = 0, gmtOffset = 0;

    // Check everything first: a refused request changes nothing.
    if (server.hasArg("brt") && !parseNumber(server.arg("brt"), brightness)) {
        return sendText(400, F("brt must be a number from 0 to 100"));
    }
    if (server.hasArg("theme") && (!parseNumber(server.arg("theme"), theme) || theme < 0 || theme > THEME_MAX)) {
        return sendText(400, F("theme must be a number from 0 to 10"));
    }
    if (server.hasArg("gmt") && (!parseNumber(server.arg("gmt"), gmtOffset) ||
                                 gmtOffset < GMT_OFFSET_MIN || gmtOffset > GMT_OFFSET_MAX)) {
        return sendText(400, F("gmt must be a number of seconds from -43200 to 50400"));
    }
    if (server.hasArg("img") && server.arg("img").length() >= sizeof(currentImage)) {
        return sendText(400, F("img is too long"));
    }
    if (server.arg("img").length() && !LittleFS.exists(server.arg("img"))) {
        return sendText(404, F("img not found"));
    }

    bool updated = false;
    if (server.hasArg("brt")) {
        currentBrightness = constrain(brightness, 0L, 100L);
        displaySetBrightness(currentBrightness);
        appSettings.brightness = currentBrightness;
        updated = true;
    }
    if (server.hasArg("theme")) {
        currentTheme = theme;
        appSettings.theme = currentTheme;
        updated = true;
    }
    if (server.hasArg("gmt")) {
        appSettings.gmtOffset = gmtOffset;
        updated = true;
    }
    if (server.hasArg("img")) {
        strlcpy(currentImage, server.arg("img").c_str(), sizeof(currentImage));
        strlcpy(displayState.imagePath, currentImage, sizeof(displayState.imagePath));
        strlcpy(appSettings.lastImage, currentImage, sizeof(appSettings.lastImage));
        displayState.showImage = currentImage[0] != '\0'; // Empty: back to the clock
        displayUpdate();
        updated = true;
    }
    if (updated) {
        settingsSave(appSettings);
    }
    if (server.arg("clear") == "image") {
        clearImageDirectory();
        updated = true;
    }

    sendText(200, updated ? F("OK") : F("No action"));
}

static void failUpload(const char *reason) {
    uploadError = reason;
    if (uploadFile) {
        uploadFile.close();
    }
    if (uploadPath.length()) {
        LittleFS.remove(uploadPath); // Half a file is of no use and takes up space
        uploadPath = "";
    }
    logPrintf("Upload failed: %s", reason);
}

// Runs while the file comes in, before handleUploadDone. Only files directly in IMAGE_DIR are accepted: that
// directory is emptied at every start, a file elsewhere would take up space for ever.
static void handleFileUpload() {
    HTTPUpload &upload = server.upload();

    if (upload.status == UPLOAD_FILE_START) {
        uploadError = nullptr;
        uploadPath = "";
        String dir = server.hasArg("dir") ? server.arg("dir") : String(IMAGE_DIR);
        if (!dir.endsWith("/")) {
            dir += '/';
        }
        String path = dir + upload.filename;
        if (fromOtherSite()) {
            return failUpload("request from another website");
        }
        if (dir != IMAGE_DIR || upload.filename.isEmpty() || upload.filename.indexOf('/') >= 0 ||
            path.length() >= sizeof(currentImage)) {
            return failUpload("only files in /image/ with a short name are accepted");
        }
        uploadFile = LittleFS.open(path, "w");
        if (!uploadFile) {
            return failUpload("could not create the file");
        }
        uploadPath = path;
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (uploadFile && uploadFile.write(upload.buf, upload.currentSize) != upload.currentSize) {
            failUpload("the storage is full");
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (uploadFile) {
            uploadFile.close();
            logPrintf("Uploaded %s (%u bytes)", uploadPath.c_str(), (unsigned)upload.totalSize);
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        failUpload("connection lost");
    }
}

static void handleUploadDone() {
    if (uploadPath.length()) {
        sendText(200, F("OK"));
    } else {
        sendText(400, uploadError ? uploadError : "no file received");
    }
    uploadError = nullptr;
    uploadPath = "";
}

static void handleDelete() {
    if (!server.hasArg("file")) {
        sendText(400, F("Missing file parameter"));
    } else if (LittleFS.remove(server.arg("file"))) {
        sendText(200, F("Deleted"));
    } else {
        sendText(404, F("Not found"));
    }
}

static void handleApiUpdate() {
    JsonDocument doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.is<JsonObject>()) {
        return sendText(400, F("The body must be a JSON object"));
    }

    // Shown below the date until the next update; without line1 the text disappears. as<String>() also takes a
    // number or a boolean.
    String message = doc["line1"].isNull() ? String() : doc["line1"].as<String>();
    strlcpy(displayState.line2, message.c_str(), sizeof(displayState.line2));
    displayState.showImage = false;
    displayUpdate();
    sendText(200, F("OK"));
}

static void handleReconfigureWiFi() {
    sendText(200, F("The clock opens its setup network; the name and password are on the display."));
    delay(100); // Give time for response to send
    openConfigPortal();
}

static void handleFactoryReset() {
    sendText(200, F("Factory reset: the clock erases everything and restarts."));
    delay(100); // Give time for response to send
    LittleFS.format();
    factoryReset();
}

static void handleUpdatePage() {
    server.send_P(200, "text/html", UPDATE_HTML);
}

static void failFirmware(const String &reason) {
    firmwareError = reason;
    if (Update.isRunning()) {
        Update.end(); // Forgets the unfinished update; otherwise a new one is refused until the next restart
    }
    logPrintf("Firmware update failed: %s", reason.c_str());
}

static String updaterError() {
    return Update.getError() == UPDATE_ERROR_MAGIC_BYTE ? String(F("this is not a firmware file")) : Update.getErrorString();
}

// Runs while the file comes in, before handleFirmwareDone.
static void handleFirmwareUpload() {
    HTTPUpload &upload = server.upload();

    if (upload.status == UPLOAD_FILE_START) {
        if (fromOtherSite()) {
            return failFirmware("request from another website");
        }
        firmwareError = "";
        logPrintf("Firmware update: %s", upload.filename.c_str());
        displayShowMessage(F("OTA Update..."));
        uint32_t space = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
        if (!Update.begin(space)) {
            failFirmware(updaterError());
        }
    } else if (firmwareError.length()) {
        return; // Refused or failed: skip the rest of the file
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            failFirmware(updaterError());
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {
            firmwareReceived = true;
        } else {
            failFirmware(updaterError());
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        failFirmware("connection lost");
        displayShowMessage(F("OTA Failed!"));
    }
}

static void handleFirmwareDone() {
    if (!firmwareReceived) {
        displayShowMessage(F("OTA Failed!"));
        sendText(400, String(F("FAIL: ")) + (firmwareError.length() ? firmwareError : String(F("no file received"))));
        firmwareError = "";
        return;
    }
    displayShowMessage(F("Success!"));
    sendText(200, F("OK - Rebooting..."));
    delay(1000);
    ESP.restart();
}

static void handleLog() {
    sendText(200, logGetAll());
}

static void handleWiFiScan() {
    int count = WiFi.scanNetworks(false, true); // Waits for the result; includes hidden networks
    JsonDocument doc;
    JsonArray networks = doc.to<JsonArray>();
    for (int i = 0; i < count; i++) {
        JsonObject network = networks.add<JsonObject>();
        network["ssid"] = WiFi.SSID(i);
        network["rssi"] = WiFi.RSSI(i);
        network["encryption"] = WiFi.encryptionType(i);
    }
    WiFi.scanDelete();
    logPrintf("WiFi scan complete. Found %d networks", count);
    sendJson(doc);
}

static void handleWiFiConnect() {
    String ssid = server.arg("ssid");
    if (ssid.isEmpty() || ssid.length() > 32 || server.arg("password").length() > 64) {
        return sendText(400, F("ssid must have 1 to 32 characters, password at most 64"));
    }
    sendText(200, "Connecting to " + ssid + "... Device will restart if successful.");
    delay(100); // Give time for response to send
    connectToNetwork(ssid, server.arg("password"));
}

static void handleRoot() {
    server.send_P(200, "text/html", INDEX_HTML);
}

// These were GET requests up to version 2.2.4, which any website could trigger with an image or a link.
static void handlePostOnly() {
    server.sendHeader("Allow", "POST");
    sendText(405, F("Use POST"));
}

void webserverInit() {
    server.collectHeaders("Origin", "Referer");

    server.on("/", HTTP_GET, handleRoot);
    server.on("/app.json", HTTP_GET, handleAppJson);
    server.on("/space.json", HTTP_GET, handleSpaceJson);
    server.on("/brt.json", HTTP_GET, handleBrtJson);
    server.on("/version.json", HTTP_GET, handleVersionJson);
    server.on("/log", HTTP_GET, handleLog);
    server.on("/scan", HTTP_GET, handleWiFiScan);

    // GeekMagic API: these change something, but the integration sends them as GET.
    server.on("/set", HTTP_GET, protect(handleSet));
    server.on("/delete", HTTP_GET, protect(handleDelete));
    server.on("/doUpload", HTTP_POST, protect(handleUploadDone), handleFileUpload);

    server.on("/api/update", HTTP_POST, protect(handleApiUpdate));
    for (const char *path : {"/reconfigurewifi", "/factoryreset", "/connect"}) {
        server.on(path, HTTP_GET, handlePostOnly);
    }
    server.on("/reconfigurewifi", HTTP_POST, protect(handleReconfigureWiFi));
    server.on("/factoryreset", HTTP_POST, protect(handleFactoryReset));
    server.on("/connect", HTTP_POST, protect(handleWiFiConnect));

    server.on("/update", HTTP_GET, handleUpdatePage);
    server.on("/update", HTTP_POST, protect(handleFirmwareDone), handleFirmwareUpload);

    server.begin();
    Serial.println(F("Web server started"));
}

void webserverHandle() {
    server.handleClient();
}
