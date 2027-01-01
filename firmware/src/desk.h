// PC desk: a program on the PC sends pictures over USB, we show them and send the keys back.
// The words both sides speak are in the plan of the PC program (Dolphfine Desk).
#pragma once
#include <Arduino.h>

struct Desk {
    bool on = false;                   // the mode is open
    bool asked = false;                // the PC said hello since the last look
    bool leave = false;                // somebody wants out: the PC, or a key on the clock
    bool byHand = false;               // closed with the button on top, so don't come back at once
    bool alone = false;                // nobody talks to us: our own clock
    uint8_t bright = 3; uint32_t light = 0; bool fresh = false;      // what the PC wants, fresh = it changed
};
extern Desk desk;

// Bytes from the PC. They wait inside the USB chip until we have time, and the PC has to wait too, so nothing gets lost.
void usbBegin();                       // once, after Serial.begin()
bool usbHas();
int usbRead();                         // -1 = nothing there

bool deskOpen();                       // false = not enough memory
void deskClose();
void deskPacket();                     // the byte 0xD5 came in, here comes the rest. Works in every mode
void deskStep(int battery, int mv, bool charging);     // in the main loop while it is open
void deskHello(const char* version);   // sign of life, once a second, if anybody listens
void deskKey(int key, bool down);      // key = row * 14 + column, 56 = the button on top
void paintDeskClock(uint32_t now, bool twelve = false);     // local time as seconds since 1970, 0 = unknown
