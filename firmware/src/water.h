// The water in Dolphfine is real: 61 columns that push each other and bounce off the edges of the screen.
// Tilt the Cardputer and it leans, press a key and a ring runs through it.
#pragma once
#include "ram.h"

struct Water {
    static constexpr int N = 61, STEP = 4;             // one column every 4 pixels
    float h[N] = {}, flow[N + 1] = {};                 // height in pixels (up = more), and what runs to the next column
    float lean = 0;                                    // how steep it wants to lie, 0.5 = half a pixel up per pixel
    void step(float dt);
    void push(float x, float force);                   // something drops in at x
    float at(float x) const;
    bool moving() const;                               // false = nothing to see, no need to paint again
};
extern Water water;
