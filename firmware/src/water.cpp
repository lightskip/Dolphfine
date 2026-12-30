#include "water.h"
#include <math.h>

Water water;
constexpr float SPEED = 330, TICK = 0.005f;            // waves cross the screen in 0.7 seconds

void IRAM_ATTR Water::step(float dt) {
    static float rest = 0;
    for (rest += dt; rest >= TICK; rest -= TICK) {
        constexpr float K = SPEED * TICK / STEP;       // must stay below 1 or it explodes
        for (int i = 1; i < N; i++) flow[i] = (flow[i] - K * (h[i] - h[i - 1] - lean * STEP)) * 0.993f;
        float before = 0;                              // smooths the tiny zigzags away
        for (int i = 1; i < N; i++) { float now = flow[i]; flow[i] += 0.12f * (before + (i + 1 < N ? flow[i + 1] : 0) - 2 * now); before = now; }
        for (int i = 0; i < N; i++) h[i] -= K * (flow[i + 1] - flow[i]);   // nothing gets lost, it only moves
    }
}
void IRAM_ATTR Water::push(float x, float force) {
    for (int i = 1; i < N; i++) { float d = (i * STEP - 2 - x) * 0.1111f, b = 1 - d * d * 0.14f; if (b > 0) flow[i] += force * d * b * b * b; }
}
float IRAM_ATTR Water::at(float x) const {
    float p = x * (1.0f / STEP); int i = (int)p;
    if (p <= 0) return h[0];
    if (i >= N - 1) return h[N - 1];
    return h[i] + (h[i + 1] - h[i]) * (p - i);
}
bool Water::moving() const {
    for (float f : flow) if (fabsf(f) > 0.12f) return true;
    return false;
}
