#include "motion.h"
#include "motion_data.h"
#include <Wire.h>
#include <miniz.h>

static uint8_t chip = 0; static int misses = 0;

static bool put(uint8_t reg, const uint8_t* d, int n) {
    Wire.beginTransmission(chip); Wire.write(reg); Wire.write(d, n); return Wire.endTransmission() == 0;
}
static bool put(uint8_t reg, uint8_t v) { return put(reg, &v, 1); }
static int get(uint8_t reg) {
    Wire.beginTransmission(chip); Wire.write(reg);
    if (Wire.endTransmission(false)) return -1;
    return Wire.requestFrom(chip, (uint8_t)1) == 1 ? Wire.read() : -1;
}

bool motionBegin() {
    for (uint8_t a : {0x69, 0x68}) { chip = a; if (get(0x00) == 0x24) break; chip = 0; }
    if (!chip) return false;
    put(0x7C, 0x00); delay(1);                          // no power saving while we talk to it
    if ((get(0x21) & 15) != 1) {                        // fresh from the power switch: it wants its own little program first
        put(0x7E, 0xB6); delay(3);
        put(0x7C, 0x00); delay(1);
        put(0x59, 0x00);
        uint8_t* data = (uint8_t*)malloc(8192); auto z = (tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));      // 11 KB, too much for the stack
        size_t in = sizeof MOTION_DATA, out = 8192; bool ok = data && z;
        if (ok) { tinfl_init(z); ok = tinfl_decompress(z, MOTION_DATA, &in, data, data, &out, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE && out == 8192; }
        free(z); if (!ok) { free(data); chip = 0; return false; }
        for (int i = 0; i < 8192; i += 64) {
            uint8_t at[2] = {(uint8_t)(i / 2 & 15), (uint8_t)(i / 32)};
            if (!put(0x5B, at, 2) || !put(0x5E, data + i, 64)) { free(data); chip = 0; return false; }
        }
        free(data);
        put(0x59, 0x01);
        int wait = 40; while ((get(0x21) & 15) != 1 && --wait) delay(2);
        if (!wait) { chip = 0; return false; }
    }
    put(0x40, 0xA8);                                    // 100 readings a second
    put(0x41, 0x01);                                    // up to 4 g
    put(0x7D, 0x04);                                    // only this part of the chip, turning speed stays off
    return true;
}
bool motionRead(float& x, float& y, float& z) {
    if (!chip) return false;
    uint8_t b[6];
    Wire.beginTransmission(chip); Wire.write(0x0C);
    if (Wire.endTransmission(false) || Wire.requestFrom(chip, (uint8_t)6) != 6) { if (++misses > 20) chip = 0; return false; }
    for (auto& v : b) v = Wire.read();
    misses = 0;
    auto g = [&](int i) { return (int16_t)(b[i] | b[i + 1] << 8) / 8192.0f; };
    x = g(0); y = g(2); z = g(4);
    return true;
}
