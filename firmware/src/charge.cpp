#include "charge.h"
#include <math.h>

void Charge::step(float mv, bool pc, bool busy, bool full) {
    for (int i = 5; i; i--) past[i] = past[i - 1];
    past[0] = mv; seconds++;
    bool fresh = seconds <= 6;
    float jump = fresh ? 0 : (past[0] + past[1] - past[4] - past[5]) / 2;                 // now against 4 seconds ago
    float big = fminf(75, fmaxf(25, (4190 - fmaxf(mv, past[5])) * 0.6f));                                 // nearly full it takes less, so the jump is smaller
    if (fresh) smooth = smooth ? smooth + (mv - smooth) / seconds : mv;
    else if (fabsf(jump) > big) smooth = (past[0] + past[1]) / 2;
    else smooth += (mv - smooth) / 12;

    // Once full the charger stops and the voltage sinks a little. That is not charging, until it is really lower or plugged in again.
    if (pc && !wasPc) wasFull = false;
    if (full) wasFull = true; else if (smooth < 4050) wasFull = false;

    if (pc) { on = true; trial = 0; }
    else if (jump > big) { on = true; trial = 0; wasFull = false; }
    else if (jump < -100 && past[5] > 4190) { on = true; trial = 0; wasFull = false; }    // the switch was just turned on, with the cable in
    else if (jump < -big && past[5] <= 4190) { on = false; trial = 0; }
    else if (seconds == 6 && before > 0 && smooth - before > 75) { on = true; trial = 240; guessed = smooth; }
    if (trial && --trial == 0 && smooth < guessed + 2) on = false;                        // the guess was wrong: a charger would have lifted it by now

    // The slow way, for a cable that was already in: on battery alone it does not climb
    if (busy || fresh || fabsf(jump) > big || pc != wasPc) { calm = 0; low = high = smooth; }
    else if (++calm < 45) low = high = smooth;
    else if (!on) { low = fminf(low, smooth); if (smooth - low > 8) { on = true; high = smooth; } }
    else if (!pc) { high = fmaxf(high, smooth); if (high - smooth > 45) { on = false; low = smooth; } }
    if (wasFull) on = false;
    wasPc = pc;
}
