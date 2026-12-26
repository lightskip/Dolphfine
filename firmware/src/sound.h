#pragma once
#include <Arduino.h>
enum Sound : uint8_t { S_MOVE, S_TAB, S_ENTER, S_BACK, S_TOGGLE, S_DONE, S_ERROR, S_START, SOUND_COUNT };
void soundBegin();            // call after keysBegin (same wires to the chips)
void soundOn(bool on);
void soundPlay(Sound s);      // returns at once; a new sound cuts off the old one
