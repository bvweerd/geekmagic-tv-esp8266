// Stand-in for the display library: prints every draw call, so a test can see what is on the screen.
#pragma once
#include <Arduino.h>

#define TFT_BLACK 0x0000
#define TFT_WHITE 0xFFFF
#define TFT_RED 0xF800
#define TFT_GREEN 0x07E0
#define TFT_BLUE 0x001F
#define TFT_CYAN 0x07FF
#define TFT_DARKGREY 0x7BEF
#define TC_DATUM 1
#define MC_DATUM 4

class TFT_eSPI {
public:
    void init() {}
    void setRotation(uint8_t) {}
    void invertDisplay(bool) {}
    void startWrite() {}
    void endWrite() {}
    void setTextColor(uint16_t, uint16_t) {}
    void setTextDatum(uint8_t) {}
    void setTextFont(uint8_t font) { textFont = font; }
    void pushImage(int32_t, int32_t, int32_t, int32_t, uint16_t *) {}
    void drawRect(int32_t, int32_t, int32_t, int32_t, uint32_t) {}
    void fillRect(int32_t, int32_t, int32_t, int32_t, uint32_t) {}
    void fillScreen(uint32_t) { print("clear", ""); }
    int16_t width() { return 240; }
    int16_t height() { return 240; }
    int16_t fontHeight() { return textFont == 6 ? 48 : textFont == 4 ? 26
                                                   : textFont == 2   ? 16
                                                                     : 8; }
    int16_t textWidth(const String &text) { return text.length() * fontHeight() / 2; }
    int16_t drawString(const String &text, int32_t, int32_t, uint8_t) {
        print("text", text.c_str());
        return textWidth(text);
    }

private:
    uint8_t textFont = 1;
    static void print(const char *what, const char *text) {
        fprintf(stdout, "[tft] %s %s\n", what, text);
        fflush(stdout);
    }
};
