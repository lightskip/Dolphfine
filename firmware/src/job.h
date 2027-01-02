// Slow work (download, copy) runs as a "job" on the second CPU core,
// so the screen and keys on the first core never freeze.
#pragma once
#include <Arduino.h>
#include <functional>

struct Job {
    volatile bool running = false, finished = false, ok = false, cancel = false, erases = false, sealed = false;      // erases = it writes into the chip, see loader.h. sealed = too late to stop
    volatile uint32_t done = 0, total = 0;
    const char* volatile step = "";
    volatile uint32_t spare = 0;                     // stack nobody used, for testing
    String error;
    bool fail(const String& why) { error = why; return false; }
};
extern Job job;
void jobStart(std::function<bool()> work);
