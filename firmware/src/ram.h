// Code that has to run while the memory inside the chip is being erased (see loader.cpp) must sit in RAM.
#pragma once
#ifdef ARDUINO
#include <esp_attr.h>
#else
#define IRAM_ATTR
#define DRAM_ATTR
#endif
extern float SINE[256];                                // one round of sin(), for all the waves
inline __attribute__((always_inline)) float ripple(float a) { return SINE[(int)(a * 40.743665f + 25600.0f) & 255]; }
