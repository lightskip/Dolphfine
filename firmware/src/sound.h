#pragma once
#include <Arduino.h>
enum Sound : uint8_t { S_MOVE, S_TAB, S_ENTER, S_BACK, S_TOGGLE, S_DONE, S_ERROR, S_START, SOUND_COUNT };
void soundBegin();            // call after keysBegin (same wires to the chips)
void soundLoud(int level);    // 0 off, 1 quiet, 2 loud
void soundDeep(bool deep);     // lower and slower, for ORCUS
void soundPlay(Sound s);      // returns at once; a new sound cuts off the old one
void soundOwn(uint8_t* data); // the same for a sound that came over USB: malloc()ed, 4 bytes length, then steps like SOUND_DATA. It gets freed here
void soundTone(float hz);     // a steady tone, also when sounds are off. 0 = quiet
bool soundEar(bool on);       // microphone on or off
int soundHear(int16_t* out, int most);   // what it heard since last time, 48000 a second. 0 = nothing new
