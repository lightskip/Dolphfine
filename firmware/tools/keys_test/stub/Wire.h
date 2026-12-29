#pragma once
#include <cstdint>
struct FakeWire {                                       // the key chip: register 3 = how many are waiting, 4 = the next one
    uint8_t reg = 0; int n = 0;
    void begin(int, int, int) {} void beginTransmission(uint8_t) { n = 0; }
    void write(uint8_t v) { if (!n++) reg = v; }
    int endTransmission(bool = true) { return 0; } int requestFrom(uint8_t, uint8_t) { return 1; } int read();
};
extern FakeWire Wire;
