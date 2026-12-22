// The libraries first: display.h includes TFT_eSPI, which switches off names that they need (FS_NO_GLOBALS)
#include <LittleFS.h>

#include "storage.h"
#include "config.h"
#include "display.h"
#include "logger.h"

void clearImageDirectory() {
    Dir dir = LittleFS.openDir(IMAGE_DIR);
    int filesDeleted = 0;
    while (dir.next()) {
        String path = String(IMAGE_DIR) + dir.fileName(); // fileName() is without the directory
        if (LittleFS.remove(path)) {
            filesDeleted++;
        } else {
            logPrintf("Failed to delete: %s", path.c_str());
        }
    }
    logPrintf("Cleared %d files from image directory.", filesDeleted);
}

void storageInit() {
    if (!LittleFS.begin()) {
        Serial.println(F("LittleFS mount failed. Formatting LittleFS..."));
        displayShowMessage(F("Formatting FS..."));
        LittleFS.format();
        Serial.println(F("LittleFS formatted. Restarting..."));
        delay(3000);
        ESP.restart();
    }

    if (!LittleFS.exists(IMAGE_DIR)) {
        LittleFS.mkdir(IMAGE_DIR);
    }
    clearImageDirectory(); // Images are temporary
}
