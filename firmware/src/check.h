// Setup > Check-up: try every part of the Cardputer and see if it works.
#pragma once
#include <Arduino.h>
#include "keys.h"

enum Part : uint8_t { C_SCREEN, C_KEYS, C_LIGHT, C_SPEAKER, C_MIC, C_IR, C_MOTION, C_CARD, C_WIFI, C_BATTERY, C_RADIO, C_GPS, PARTS };
struct CheckView {
    Part part = C_SCREEN;
    int pick = 0;                  // what the arrows choose
    float t = 0;                   // seconds since it opened
    int state = 0;                 // 0 = not known yet, 1 = fine, 2 = something is wrong
    String big, small;             // the answer in words
    int16_t wave[240] = {}; float loud = 0, hz = 0, sent = -9;
    float x = 0, y = 0, z = 1;
    uint8_t air[14] = {};          // Wi-Fi: the strongest network on every channel, 0..100
};
extern CheckView check;
extern uint16_t checkFine, checkBad;                 // one bit for every part
void checkOpen(Part p);
bool checkKey(const Key& k);                         // false = leave
void checkStep(float dt);
void checkClose();
bool checkCard();                                    // jobs, they always work out, the answer is in `check`
bool checkAir();
uint32_t checkLight();                               // colour for the light
struct Remote { const char* name; uint32_t code; uint8_t kind; };    // kind: 0 only blinks, 1 NEC, 2 Samsung, 3 Sony
constexpr int REMOTES = 4;
extern const Remote REMOTE_KEYS[REMOTES];
void paintCheckup(int sel, float t);
void paintPart();
