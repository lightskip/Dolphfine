// Plays a real recording (second, mV, old guess, pc, Enter) and some made-up days into the charging rule.
#include "../../src/charge.h"
#include <math.h>
#include <random>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
struct Row { int t, mv, old, pc, mark; };
static int bad = 0; static std::mt19937 dice(3); static std::normal_distribution<float> bell;
static void check(const char* n, bool ok, int extra = -1) { bad += !ok; printf("%s %s", ok ? "ok  " : "FAIL", n); if (extra >= 0) printf(" (%d s)", extra); puts(""); }
int main(int, char** a) {
    std::vector<Row> rows; FILE* f = fopen(a[1], "r"); char line[99]; Row r;
    while (fgets(line, 99, f)) if (sscanf(line, "%d %d %d %d %d", &r.t, &r.mv, &r.old, &r.pc, &r.mark) == 5 && r.mv > 3000 && r.mv < 5000) {      // USB lost some lines, fill them in
        while (rows.size() && rows.back().t + 2 < r.t) { Row m = rows.back(); m.t += 2; m.mark = 0; rows.push_back(m); }
        rows.push_back(r);
    }
    int IN = 0, OUT = 0;                                        // when the wall charger really moved, from the jumps
    for (size_t i = 1; i < rows.size(); i++) if (!rows[i].pc && !rows[i - 1].pc) { if (rows[i].mv - rows[i - 1].mv > 80) IN = rows[i].t; if (rows[i].mv - rows[i - 1].mv < -80) OUT = rows[i].t; }
    printf("wall charger in at %d s, out at %d s\n", IN, OUT);
    auto play = [&](Charge& c, int from, int to, auto seen, bool hidePc = false) { for (auto& x : rows) if (x.t >= from && x.t < to) for (int k = 0; k < 2; k++) { c.step(x.mv, x.pc && !hidePc, false, x.mv > 4190); seen(x.t + k, c.on); } };
    { Charge c; int wrong = 0, late = 0; play(c, 0, 9999, [&](int t, bool on) { bool real = !(t >= 215 && t < IN) && !(t >= OUT && t < 1134); if (real != on) { wrong++; late = t; } }); (void)late; check("the whole recording, seconds wrong at most 14", wrong <= 14, wrong); }
    { Charge c; int at = -1; play(c, IN, OUT, [&](int t, bool on) { if (on && at < 0) at = t - IN; }); check("cable already in, nothing remembered (first start ever): under 7 minutes", at >= 0 && at < 420, at); }
    { Charge c; c.remember(3585); int at = -1, off = 0; play(c, IN, OUT, [&](int t, bool on) { if (on && at < 0) at = t - IN; if (at >= 0 && !on) off++; }); check("cable already in, last voltage remembered", at >= 0 && at < 10 && !off, at); }
    { Charge c; int off = 0; for (auto& x : rows) if (x.t >= IN - 40 && x.t < OUT) for (int k = 0; k < 2; k++) { c.step(x.mv - (x.t / 60 % 2 ? 25 : 0), false, x.t % 60 < 4, false); if (x.t > IN + 8 && !c.on) { off++; if (getenv("SHOW")) printf("off at %d %.0f\n", x.t, c.smooth); } } check("Wi-Fi on and off while it charges changes nothing", !off, off); }
    auto day = [&](Charge& c, int s, auto mv, auto busy) { int on = 0; for (int t = 0; t < s; t++) { c.step(mv(t) + bell(dice) * 2, false, busy(t), false); on += c.on; } return on; };
    auto no = [](int) { return false; };
    { Charge c; check("8 hours on battery", !day(c, 28800, [](int t) { return 4100 - t * 0.02f; }, no)); }
    { Charge c; check("battery, screen dims and wakes every 2 minutes", !day(c, 7200, [](int t) { return 3900 - t * 0.02f + (t / 120 % 2 ? 5 : 0); }, no)); }
    { Charge c; check("battery, big download, then it recovers", !day(c, 1200, [](int t) { return t < 300 ? 3800.f : t < 500 ? 3765.f : 3800 - 20 * expf(-(t - 500) / 25.f); }, [](int t) { return t >= 300 && t < 505; })); }
    { Charge c; c.remember(3600); int on = day(c, 1500, [](int t) { return 3690 - t * 0.01f; }, no); check("charged in another app, cable gone: wrong for 4 minutes at most", on <= 245, on); }
    { Charge c; int on = 0; for (int t = 0; t < 1200; t++) { float mv = t < 100 ? 4180 : t < 200 ? 4196 : 4196 - fminf(40, (t - 200) * 0.1f); c.step(mv, true, false, mv > 4190); if (t > 210) on += c.on; } check("full on the PC cable, voltage sinks", !on, on); }
    { Charge c; for (int t = 0; t < 400; t++) c.step(t < 200 ? 4120 : 4060 + bell(dice), t < 200, false, false); check("PC cable out, nearly full", !c.on); }
    { Charge c; for (int t = 0; t < 200; t++) c.step((t < 60 ? 4224 : 3700) + bell(dice), false, false, t < 60); check("wall cable in, then the switch goes on", c.on); }
    return bad;
}
