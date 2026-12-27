#include "game.h"
#include <math.h>

constexpr float LIFT = 200, FALL = 440;                // one jump: 45 pixels high, 0.9 seconds long

void Game::start(uint32_t newSeed) {
    int b = best; *this = Game(); best = b;
    seed = newSeed | 1; on = true; gap = 60;
}
void Game::jump() { if (!over && up <= 6 && rise <= 0) { rise = LIFT; } }      // a tiny bit too early counts too

Game::Event Game::step(float dt) {
    if (over) return NOTHING;
    time += dt;
    if (rise || up > 0) {
        up += rise * dt; rise -= FALL * dt;
        if (up <= 0) up = rise = 0;
    }
    float way = speed() * dt;
    Event e = NOTHING;
    for (auto& t : things) {
        if (!t.kind) continue;
        t.x -= way;
        float dx = fabsf(t.x - DOLPHIN_X);
        if (t.kind == 1 && dx < 15 && up < 17) { over = true; if (score > best) best = score; return CRASH; }
        if (t.kind == 2 && dx < 20 && fabsf(t.up - up) < 15) { t.kind = 0; score += 2; e = FISH; }
        else if (t.x < -12) { if (t.kind == 1) score++; t.kind = 0; }
    }
    if ((gap -= way) <= 0) {                           // always room to land and jump again
        add(256, 0, 1);
        bool two = time > 20 && chance() < 0.4f;
        if (two) add(274, 0, 1);
        if (chance() < 0.6f) add(256 + (chance() - 0.5f) * 30, 36 + chance() * 10, 2);
        gap = speed() * (fmaxf(1.02f, 1.3f - time * 0.004f) + chance() * 0.9f) + (two ? 18 : 0);
        if (chance() < 0.3f) add(256 + gap / 2, 3, 2);
    }
    return e;
}
