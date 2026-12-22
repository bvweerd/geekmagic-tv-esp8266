// Host build: setup() and loop() are in src/main.cpp. Only what the emulator of the ESP8266 core lacks is here.
#include <random>

bool EspClass::eraseConfig() {
    puts("[esp] eraseConfig");
    fflush(stdout);
    return true;
}

uint32_t EspClass::random() {
    return std::random_device{}();
}

extern "C" void analogWriteFreq(uint32_t) {}
