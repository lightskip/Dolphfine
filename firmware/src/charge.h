// Is it charging? No wire tells us, so we look at the voltage. Measured on 2026-12-28: a cable lifts it by 110 mV within
// 2 seconds, pulling it out drops it again. A PC we can also see on the data lines.
// Only the thinking is here, tools/charge_test checks it with a real recording.
#pragma once

struct Charge {
    static constexpr float LIFT = 108;                 // mV more on the cable than without it
    bool on = false;
    float smooth = 0;                                  // mV, average
    // Once a second. busy = something heavy runs or just started (Wi-Fi, download), then small changes mean nothing.
    // full = too high for a battery: it is full, or the power switch is off
    void step(float mv, bool pc, bool busy, bool full);
    // After switching on: what the battery had last time, without a cable. Much more now = the cable is already in.
    void remember(float mv) { before = mv; }
    float bare() const { return on ? smooth - LIFT : smooth; }     // what it would be without the cable
private:
    float past[6] = {}, low = 0, high = 0, before = 0, guessed = 0;
    int seconds = 0, calm = 0, trial = 0;
    bool wasFull = false, wasPc = false;
};
