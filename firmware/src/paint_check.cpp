// The pictures for Setup > Check-up.
#include "check.h"
#include "paint.h"

static const struct { const char* name; Pic pic; uint8_t color; } PART[PARTS] = {
    {"Screen", PAGE, 0}, {"Keys", KEYB, 7}, {"Light", BULB, 6}, {"Speaker", SPEAKER, 1}, {"Mic", MIC, 5}, {"Infrared", BEAM, 2},
    {"Motion", LEVEL, 3}, {"SD card", CARD, 4}, {"Wi-Fi", WAVES, 0}, {"Battery", BATT, 1}, {"Radio", TOWER, 7}, {"GPS", PIN, 2}};
static void bar(const String& hint) { hintBar(hint, "", true); }      // these pictures need the room, so always the thin line
static void badge(int x, int y, int state) {
    if (!state) return;
    c.fillCircle(x, y, 6, SKY); c.fillCircle(x, y, 5, state == 1 ? FINE : BROKEN);
    if (state == 1) { c.drawLine(x - 2, y, x - 1, y + 2, TFT_WHITE); c.drawLine(x - 1, y + 2, x + 3, y - 2, TFT_WHITE); }
    else { c.drawLine(x - 2, y - 2, x + 2, y + 2, TFT_WHITE); c.drawLine(x + 2, y - 2, x - 2, y + 2, TFT_WHITE); }
}
static int count(uint64_t v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

void paintCheckup(int sel, float t) {
    c.fillScreen(SKY);
    int fine = count(checkFine);
    text("Check-up", 6, 10, F_BOLD, INK);
    text(fine == PARTS ? String("Everything works") : fine ? String(fine) + " of " + (int)PARTS + " work" : String("Pick a part to try"), W - 6, 10, F_SMALL, fine == PARTS ? FINE : SOFT, lgfx::middle_right);
    for (int i = 0; i < PARTS; i++) {
        int x = 2 + i % 4 * 59, y = 20 + i / 4 * 34; bool on = i == sel;
        float in = constrain((t - i * 0.02f) / 0.16f, 0.0f, 1.0f); y += (int)(24 * (1 - in) * (1 - in));        // they pop up one after the other
        if (in <= 0) continue;
        c.fillRoundRect(x, y, 58, 33, 6, on ? INK : WATER);
        c.fillRoundRect(x + 18, y + 1, 22, 21, 5, TILE[PART[i].color]); picture(PART[i].pic, x + 29, y + 11, TFT_WHITE, TILE[PART[i].color]);
        text(PART[i].name, x + 29, y + 27, F_SMALL, on ? SKY : INK, lgfx::middle_center);
        badge(x + 48, y + 9, checkFine >> i & 1 ? 1 : checkBad >> i & 1 ? 2 : 0);
    }
    bar("Enter: try it   esc: back");
}
static void head(const String& s, const String& right = "") {
    text(s, 7, 14, F_BIG, INK); if (right.length()) text(right, W - 7, 14, F_SMALL, SOFT, lgfx::middle_right);
}
static void colours(int page) {
    static const uint32_t FULL[5] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0x000000};
    if (page < 5) c.fillScreen(rgb(FULL[page]));
    else for (int x = 0; x < W; x++) for (int k = 0; k < 4; k++) { int v = x * 255 / (W - 1); c.drawFastVLine(x, k * H / 4, H / 4 + 1, rgb(k == 3 ? v * 0x10101 : v << (16 - k * 8))); }
    if (page == 5) c.drawRect(0, 0, W, H, TFT_WHITE);
    text(page < 5 ? "All one colour? Enter: next" : "Smooth, white frame all around? Enter", W / 2, H / 2, F_SMALL, page == 3 || page == 1 ? TFT_BLACK : TFT_WHITE, lgfx::middle_center);
}
static void keyboard() {
    static const char* NAME[4][14] = {{"esc", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "del"}, {"tab", "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "[", "]", "\\"},
                                      {"fn", "Aa", "a", "s", "d", "f", "g", "h", "j", "k", "l", ";", "'", "ok"}, {"ctl", "opt", "alt", "z", "x", "c", "v", "b", "n", "m", ",", ".", "/", "__"}};
    int n = count(keysSeen);
    head(n == 56 ? "All keys work" : "Press them all", String(n) + " of 56");
    for (int r = 0; r < 4; r++) for (int k = 0; k < 14; k++) {
        uint64_t bit = 1ull << (r * 14 + k); bool now = keysDown & bit, seen = keysSeen & bit; int x = 2 + k * 17, y = 29 + r * 23;
        c.fillRoundRect(x, y + now, 16, 21 - now, 3, now ? INK : seen ? FINE : TFT_WHITE);
        if (!now && !seen) c.drawRoundRect(x, y, 16, 21, 3, DEEP);
        text(NAME[r][k], x + 8, y + 10 + now, strlen(NAME[r][k]) > 2 ? (const lgfx::IFont*)&fonts::TomThumb : F_SMALL, now || seen ? TFT_WHITE : INK, lgfx::middle_center);
    }
    bar("Hold esc to go back");
}
static String note(float hz) { static const char* N[12] = {"A", "A#", "B", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#"}; int n = lroundf(12 * log2f(hz / 440)) + 120; return N[n % 12]; }

void paintPart() {
    const CheckView& v = check;
    if (v.part == C_SCREEN) return colours(v.pick);
    c.fillScreen(v.part == C_KEYS ? SKY : WATER);
    if (v.part == C_KEYS) return keyboard();
    auto pool = [&](int rest, float most) { for (int x = 0; x < W; x++) { int y = rest - swell(x, most) + sinf(x * 0.05f + v.t) * 1.5f; c.drawFastVLine(x, y, H - y, DEEP); } };
    switch (v.part) {
    case C_LIGHT: {
        const Light& l = LIGHT[(v.pick + 1) % LIGHTS]; pool(96, 10); head("Light");
        uint16_t col = l.rgb ? rgb(l.rgb) : INK; int r = 25 + (int)(sinf(v.t * 3) * 2);
        for (int i = 0; i < 12 && l.rgb; i++) { float a = i * 0.5236f + v.t * 0.4f; c.drawWideLine(W / 2 + cosf(a) * (r + 6), 64 + sinf(a) * (r + 6), W / 2 + cosf(a) * (r + 13), 64 + sinf(a) * (r + 13), 1.5f, col); }
        c.fillCircle(W / 2, 64, r, col); c.drawCircle(W / 2, 64, r, INK);
        text(l.name, W / 2, 110, F_BOLD, INK, lgfx::middle_center); bar("< >: colour   Same on the back?   esc"); break;
    }
    case C_SPEAKER: {
        pool(98, 8); head("Speaker", v.sent >= 0 ? "from low to high" : "");
        float len = 12000 / v.hz; for (int x = 0; x < W; x++) { float a = sinf(x / len * 6.2832f * 1.6f - v.t * 14) * 20; c.drawFastVLine(x, 62 + (int)a - 1, 3, INK); }
        text(String((int)lroundf(v.hz)) + " Hz", 8, 105, F_BIG, INK); text(note(v.hz), W - 10, 105, F_BIG, SOFT, lgfx::middle_right);
        bar("< >: note   Enter: all of them   esc"); break;
    }
    case C_MIC: {
        if (v.state == 2) break;
        head("Microphone", v.state ? "It hears you" : "Say something");
        for (int x = 0; x < W; x++) { int a = constrain(v.wave[x] / 90, -34, 34); c.drawFastVLine(x, 66 - abs(a), 2 * abs(a) + 1, x & 1 ? SOFT : INK); }
        c.fillRoundRect(8, 107, W - 16, 9, 4, SKY); c.fillRoundRect(8, 107, max(9, (int)((W - 16) * v.loud)), 9, 4, v.loud > 0.9f ? BROKEN : FINE);
        bar("esc: back"); break;
    }
    case C_IR: {
        head("Infrared"); bool on = v.t - v.sent < 0.8f;
        for (int i = 0; i < REMOTES; i++) { bool sel = i == v.pick; int y = 34 + i * 19; if (sel) c.fillRoundRect(5, y, 124, 19, 5, INK); text(REMOTE_KEYS[i].name, 13, y + 9, sel ? F_BOLD : F_ROW, sel ? SKY : INK); }
        c.fillRoundRect(140, 56, 24, 26, 5, INK); c.fillCircle(164, 69, 9, on ? rgb(0xB65CFF) : SOFT);
        for (int k = 0; k < 4 && on; k++) { int r = 14 + (int)fmodf((v.t - v.sent) * 90 + k * 14, 48); c.drawArc(164, 69, r, r - 2, 330, 390, rgb(0xB65CFF)); }
        text(v.pick ? "Point it at the TV" : "Look through your", 134, 102, F_SMALL, INK); text(v.pick ? "It goes on or off" : "phone camera", 134, 113, F_SMALL, INK);
        bar("Enter: send   esc: back"); break;
    }
    case C_MOTION: {
        if (v.state == 2) break;
        float side = atan2f(-v.x, sqrtf(v.y * v.y + v.z * v.z)) * 57.3f, front = atan2f(v.y, v.z) * 57.3f; bool flat = fabsf(side) < 1;
        c.fillScreen(SKY);
        for (int x = 0; x < W; x++) { int y = constrain(76 - (int)swell(x, 70), 0, H); c.drawFastVLine(x, y, H - y, DEEP); c.drawFastVLine(x, y, 2, SOFT); }
        for (int x = 0; x < W; x += 8) c.drawFastHLine(x, 76, 4, flat ? FINE : INK);
        head("Motion", flat ? "Level!" : v.state ? "Works" : "Tilt me");
        text(String((int)lroundf(fabsf(side))), 34, 98, F_HUGE, flat ? FINE : INK, lgfx::middle_center); text("left, right", 60, 101, F_SMALL, INK);
        text(String((int)lroundf(front)), W - 100, 98, F_HUGE, INK, lgfx::middle_center); text("front, back", W - 74, 101, F_SMALL, INK);
        bar("The water shows what is level   esc"); break;
    }
    case C_WIFI: {
        head("Wi-Fi", v.big);
        for (int ch = 1; ch < 14; ch++) {
            int x = 10 + (ch - 1) * 17, h = v.air[ch] * 72 / 100 * min(1.0f, v.t / 0.4f);
            c.fillRoundRect(x, 104 - 74, 14, 74, 3, SKY); if (h > 3) c.fillRoundRect(x, 104 - h, 14, h, 3, v.air[ch] > 70 ? BROKEN : v.air[ch] > 40 ? rgb(0xE39A12) : FINE);
            text(String(ch), x + 7, 112, F_SMALL, INK, lgfx::middle_center);
        }
        bar("High = busy   Enter: again   esc"); break;
    }
    default: break;
    }
    if (v.part >= C_CARD && v.part != C_WIFI || v.state == 2 && v.part != C_WIFI) {                    // the ones that just give an answer
        pool(88, 12); head(PART[v.part].name);
        c.fillRoundRect(8, 36, 40, 40, 9, TILE[PART[v.part].color]); picture(PART[v.part].pic, 28, 56, TFT_WHITE, TILE[PART[v.part].color]); badge(46, 38, v.state);
        text(fit(v.big, F_BIG, W - 66), 58, 56, F_BIG, INK); text(fit(v.small, F_SMALL, W - 16), 9, 102, F_SMALL, INK);
        bar(v.part == C_CARD ? "Enter: again   esc: back" : "esc: back");
    }
}
