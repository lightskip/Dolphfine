// The loading picture. It keeps moving even while the memory inside the chip gets erased: then both cores of the
// chip stand still for up to half a second, because no code can be read. Everything here that ends up in
// loaderPaint() therefore sits in RAM. tools/ram_check.py proves it.
#pragma once
#include <stdint.h>

struct Loader {
    bool ice = false;                    // ORCUS: seen from above, an orca around the floe
    int bottom = 121;                    // here the line with the keys starts
    float want = 0, shown = 0;           // progress 0..1, and the one you see gliding after it
    float t = 0; uint32_t at = 0;        // seconds since it opened, time of the last picture (us)
    int round = -1;                      // which jump we are in
    uint16_t sky, back, deep, abyss, foam, ink, body[4], under[4];
    uint32_t art[108][3]; uint8_t tone[27][13];              // the dolphin: 108 x 78 dots, 4 x 6 for every letter
    int16_t top[240];                    // where the water starts, for the part of the dolphin below it
    uint8_t from[240], to[240];          // ice: what lies between is not painted
    uint8_t* words = nullptr;            // one bit per dot, 17 bytes a column: text in front of the water
};
extern Loader* loader;                   // only there while something loads

// The orca from above, nose to the right, one entry for each of its columns (loader.cpp makes it when it is needed first)
struct OrcaSlice { uint8_t half, finFrom, finTo, eyeFrom, eyeTo, saddle; };
constexpr int ORCA = 96;
extern OrcaSlice orcaSlice[ORCA];
void orcaMake();
struct OrcaInk { uint16_t body, white, grey; };              // colours the way the picture stores them (bytes swapped)
// y = its spine, dir 1 = to the right, size 1 = 96 long. skipFrom/skipTo = columns' covered part or null
void orcaPaint(uint16_t* picture, float x, float y, int dir, float size, float beat, const OrcaInk& ink, int bottom, const uint8_t* skipFrom, const uint8_t* skipTo);

void loaderPaint(Loader& l, uint16_t* picture, uint32_t now);     // one step of the animation and the picture above the key line
void loaderEnd();
bool loaderErase(uint32_t at, uint32_t size);                     // erases like esp_flash_erase_region, the picture goes on. true = worked
void loaderStats(uint32_t& pictures, uint32_t& gap);                // for testing: painted during erasing, longest wait in ms
void loaderSeen(uint32_t now);                                       // a picture reached the display
void loaderBegin();                                               // once at the start
struct Hold { Hold(); ~Hold(); };                                 // while one of these exists nobody else touches picture or water
