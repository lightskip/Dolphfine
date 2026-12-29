// Just enough Arduino to run src/keys.cpp on the PC.
#pragma once
#include <cstdint>
#define IRAM_ATTR
#define INPUT_PULLUP 0
#define HIGH 1
#define LOW 0
#define FALLING 0
extern uint32_t now;
inline uint32_t millis() { return now; }
inline uint32_t micros() { return now * 1000; }
inline void pinMode(int, int) {}
inline void attachInterrupt(int, void (*)(), int) {}
int digitalRead(int pin);
