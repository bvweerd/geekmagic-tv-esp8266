// Stand-in for the JPEG decoder: accepts every file that starts with the JPEG marker.
#pragma once
#include <Arduino.h>
#include <FS.h>

typedef enum { JDR_OK = 0,
               JDR_FMT1 = 6 } JRESULT;

class TJpg_DecoderStub {
public:
    typedef bool (*Callback)(int16_t, int16_t, uint16_t, uint16_t, uint16_t *);
    void setJpgScale(uint8_t) {}
    void setSwapBytes(bool) {}
    void setCallback(Callback) {}
    JRESULT drawFsJpg(int32_t, int32_t, fs::File file) {
        bool jpeg = file.read() == 0xFF && file.read() == 0xD8;
        fprintf(stdout, "[tft] image %s %s\n", file.name(), jpeg ? "ok" : "invalid");
        fflush(stdout);
        return jpeg ? JDR_OK : JDR_FMT1;
    }
};
static TJpg_DecoderStub TJpgDec;
