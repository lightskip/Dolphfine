// A little game for while something downloads: the dolphin jumps over buoys and catches fish.
// Only the rules are here, paintGame() in screen.cpp draws it.
#pragma once
#include <stdint.h>

struct Game {
    struct Thing { float x, up; uint8_t kind; };       // up = height over the water. kind: 0 nothing, 1 buoy, 2 fish
    static constexpr int THINGS = 10, DOLPHIN_X = 48;
    enum Event { NOTHING, FISH, CRASH };

    bool on = false, over = false;
    float up = 0, rise = 0, time = 0, gap = 0;         // dolphin: height over the water and how fast it rises
    int score = 0, best = 0;
    Thing things[THINGS] = {};
    uint32_t seed = 1;

    void start(uint32_t newSeed);
    void jump();
    Event step(float dt);
    float speed() const { return time < 80 ? 95 + time * 1.6f : 223; }     // pixels per second, gets faster for 80 seconds
private:
    float chance() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; }
    void add(float x, float up, uint8_t kind) { for (auto& t : things) if (!t.kind) { t = {x, up, kind}; return; } }
};
