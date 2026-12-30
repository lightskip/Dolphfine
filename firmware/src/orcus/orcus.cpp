#include "orcus.h"
#include "../loader.h"
#include "../water.h"

bool orcus = false;
static const uint16_t SEA = rgb(0x0A3A45), RUN = rgb(0x175866), ICE = rgb(0xF2F8F6), EDGE = rgb(0x86AEB8), OLD = rgb(0x1D6170), DARK = rgb(0x052028),
                      BLACK = rgb(0x03080A), HOT = rgb(0xFF5A1F), DUSK = rgb(0x274650), MIST = rgb(0x9CC7CE);

static uint32_t mixUp(uint32_t v) { v ^= v >> 15; v *= 0x2C1B3C6D; v ^= v >> 12; v *= 0x297A2D39; return v ^ v >> 15; }
static uint32_t seedOf(const String& s) { uint32_t h = 7; for (char ch : s) h = h * 31 + ch; return mixUp(h); }
static uint16_t mix(uint16_t a, uint16_t b, float k) {
    int m = constrain((int)(k * 32), 0, 32); auto part = [&](int at, int bits) { int x = a >> at & bits, y = b >> at & bits; return (x + (y - x) * m / 32) << at; };
    return part(11, 31) | part(5, 63) | part(0, 31);
}
// A broken edge: every 9 dots another height from 0 to 7, straight lines between them
static int jag(uint32_t seed, int x) {
    int k = x / 9, f = x % 9, a = mixUp(seed + k * 977) & 7, b = mixUp(seed + (k + 1) * 977) & 7;
    return (a * (9 - f) + b * f) / 9;
}
int orcusEdge(int y) { return jag(5, y); }
// Where column i of a floe starts and ends. No two look the same, but each one always looks like itself.
static bool floeColumn(int i, int y, int w, int h, uint32_t seed, int& a, int& b) {
    int lt = 3 + seed % 8, lb = 2 + (seed >> 4) % 9, rt = 3 + (seed >> 8) % 9, rb = 3 + (seed >> 12) % 7, r = w - 1 - i;
    a = y + max(jag(seed, i) * 2 / 5, max(lt - i, (rt - r) * 5 / 4)); b = y + h - max(jag(seed ^ 0x55AA, i) * 2 / 5, max((lb - i) * 5 / 4, rb - r));
    return b > a;
}
static void floe(int x, int y, int w, int h, uint32_t seed, uint16_t col, uint16_t edge, int thick) {
    for (int i = max(0, -x); i < w && x + i < W; i++) {
        int a, b; if (!floeColumn(i, y, w, h, seed, a, b)) continue;
        c.drawFastVLine(x + i, a, b - a, col); c.drawFastVLine(x + i, b, thick, edge);
    }
}
// Letters of the bold font, pulled to any height: narrow and tall like on a poster. Below the crack they slip aside.
static Canvas* press = nullptr; static int pressW = 0;
static void ink(const String& s) {
    if (!press) { press = new Canvas(); press->setColorDepth(1); press->createSprite(256, 25); }
    press->fillScreen(0); press->setFont(F_BIG); press->setTextDatum(lgfx::top_left); press->setTextColor(1);
    String t = plainText(s); pressW = min<int>(256, press->textWidth(t)); press->drawString(t, 0, 0);
}
constexpr int CAP = 17;                                  // so many of its rows are capital letters
static inline bool inked(int u, int v) { return u >= 0 && u < pressW && v >= 0 && v < 25 && ((const uint8_t*)press->getBuffer())[v * 32 + (u >> 3)] >> (7 - (u & 7)) & 1; }
static int tall(const String& s, int x, int y, int room, int h, uint16_t col, int slip = 0) {       // h = height of a capital letter. Says how wide it got
    ink(s); float squeeze = constrain(pressW / (float)max(1, room), 1.0f, 1.5f); int over = pressW - (int)(room * squeeze), from = over > 0 ? slideBy(s, over) : 0, w = min(room, (int)(pressW / squeeze));
    uint16_t* pic = screenPixels(); uint16_t v = stored(col); const int rows = 25 * h / CAP;
    for (int i = 0; i < w; i++) {
        int sx = x + i; if (sx < 0 || sx >= W) continue;
        int cut = slip ? h * 11 / 20 + jag(3, i) / 2 - i * h / 5 / max(1, w) : 999;
        for (int r = 0; r < rows; r++) {
            int yy = y + r; if (yy < 0 || yy >= H || r == cut) continue;
            int back = r > cut ? slip : 0;
            if (inked(from + (int)((i - back) * squeeze), (r - (back ? 1 : 0)) * CAP / h)) pic[sx * H + H - 1 - yy] = v;
        }
    }
    return w;
}
static void sea(float run) {
    c.fillScreen(SEA);
    for (int i = 0; i < 22; i++) {                       // it runs along with the list and leans with the Cardputer
        int x = (i * 67 + 13) % 250 - 6, len = 8 + i * 11 % 21, y = ((i * 41 + 7 - (int)(run * (5 + i % 4 * 3))) % 126 + 126) % 126 - 2;
        c.drawFastHLine(x, y - (int)swell(constrain(x, 0, W - 1), 6), len, RUN);
        if (i % 3 == 0) c.drawFastHLine(x + 5, y + 2 - (int)swell(constrain(x, 0, W - 1), 6), len / 2, RUN);
    }
}
static const OrcaInk& skin(bool deep = false) {
    static const OrcaInk UP = {stored(BLACK), stored(ICE), stored(rgb(0x6E8C94))}, DOWN = {stored(DARK), stored(rgb(0x7FA9B2)), stored(rgb(0x2E5560))};
    return deep ? DOWN : UP;
}
static void orca(float x, float y, int dir, float size, float beat, bool deep = false) { orcaMake(); orcaPaint(screenPixels(), x, y, dir, size, beat, skin(deep), H, nullptr, nullptr); }
static void passing() { if (finX > -99) orca(finX * 1.35f - 70, 98, 1, 0.8f, finX * 0.12f, true); }     // somebody swims past below everything

// Left edge: the name of the tab, as tall as the screen. Below it one piece of ice for each tab.
constexpr int SIDE = 29;
static const char* const NAMES[4] = {"APPS", "EXPLORER", "GET", "SETUP"};
static void side(float glide) {
    const int END = barTop(), LONG = END - 16; uint16_t* pic = screenPixels();
    c.fillRect(0, 0, SIDE - 3, END, DARK); for (int y = 0; y < END; y++) c.drawFastHLine(SIDE - 3, y, jag(11, y) * 2 / 5, DARK);
    for (int t = 0; t < 4; t++) {
        int off = lroundf((t - glide) * END); if (abs(off) >= END) continue;
        ink(NAMES[t]); uint16_t v = stored(MIST);
        for (int x = 0; x < 20; x++) for (int y = max(0, 4 + off); y < min(LONG, 4 + off + LONG - 4); y++) {
            int along = LONG - 5 - (y - off - 4), cut = 11 - along * 5 / LONG + jag(3, along) / 3;                        // read from below to the top
            if (x != cut && inked((along - (x > cut ? 3 : 0)) * pressW / (LONG - 4), x * CAP / 20 + 1)) pic[(x + 3) * H + H - 1 - y] = v;
        }
    }
    c.fillRect(0, LONG, SIDE - 4, 16, DARK);
    for (int t = 0; t < 4; t++) { bool on = t == lroundf(glide); c.fillRect(3 + t * 6, on ? LONG + 4 : LONG + 6, 4, on ? 8 : 5, on ? HOT : OLD); }
    if (screenNews) c.fillRect(24, LONG + 2, 2, 2, HOT);
}
static void bottom(const String& hint, const String& right, int battery) {
    String b = battery < 0 ? String("plug") : String(battery) + "%"; bool low = battery >= 0 && battery < 15;
    c.setFont(F_SMALL); int w = c.textWidth(b) + (screenCharging ? 15 : 7);
    orcusHint(hint, right, false);                                       // the key line, then the battery on its own piece of ice above it
    int x = W - w, y = 0;
    for (int i = 0; i < w; i++) c.drawFastVLine(x + i, y, 13 - max(0, 6 - i) - jag(23, i) / 4, low ? HOT : BLACK);
    text(b, W - 3, 5, F_SMALL, low ? BLACK : ICE, lgfx::middle_right);
    if (screenCharging) { int q = x + 7; c.fillTriangle(q + 3, 0, q - 1, 6, q + 2, 6, HOT); c.fillTriangle(q + 1, 10, q + 5, 4, q + 2, 4, HOT); }
}
void orcusHint(const String& hint, const String& right, bool small) {
    bool big = bigText && !small; int h = big ? 20 : 14; const lgfx::IFont* f = big ? infoFont() : (const lgfx::IFont*)F_SMALL;
    c.fillRect(0, H - h, W, h, BLACK); int room = W - 9;
    if (right.length()) { text(right, W - 4, H - h / 2, f, HOT, lgfx::middle_right); room -= c.textWidth(right) + 8; }
    String s = hint; c.setFont(f);
    while (c.textWidth(s) > room) { int a = s.lastIndexOf(' '); if (a < 1) break; while (a > 0 && !(s[a] == ' ' && s[a - 1] == ' ')) a--; if (a < 1) break; while (a > 0 && s[a - 1] == ' ') a--; s.remove(a); }
    text(fit(s, f, room), 5, H - h / 2, f, ICE);
}
void orcusTile(int x, int y, int size, const String& name, Pic pic, bool hot) {
    uint16_t bg = hot ? HOT : BLACK, fg = hot ? BLACK : ICE;
    for (int i = 0; i < size; i++) { int k = max(max(4 - i, 0), i - size + 7); c.drawFastVLine(x + i, y + k, size - k - max(0, max(6 - i, i - size + 4)), bg); }
    if (pic) picture(pic, x + size / 2, y + size / 2, fg, bg); else text(String((char)toupper(name[0])), x + size / 2, y + size / 2 + 1, F_BIG, fg, lgfx::middle_center);
}

void orcusList(const List& l, int tab, float glide, float bob, const String& hint, int battery) {
    const bool named = !l.head.length() && !l.search, box = !named; const int LEFT = named ? SIDE + 1 : 3, TOP = box ? 17 : 0;
    const int TALL = bigText ? 48 : 45, SLIM = bigText ? 25 : 20, NEXT = (TALL + SLIM) / 2 + 4, MID = TOP + (box ? 6 : SLIM + 7) + TALL / 2;
    sea(l.scroll); passing();
    const int n = l.count(), near = lroundf(l.scroll); const float away = l.sel - l.scroll;
    if (n) {                                             // the orca holds the floe you picked. While the ice moves it dives under
        float out = 1 - min(1.0f, fabsf(away) * 1.5f), nose = W - 3 - 34 * (1 - out) * (1 - out) + bob * 0.4f;
        orca(nose - ORCA * 1.12f, MID + 1 + away * 6, 1, 1.12f, 1.2f + bob * 0.1f);
    }
    for (int turn = 0; turn < 2; turn++) for (int i = max(0, near - 3); i < min(n, near + 6); i++) {                 // the big one last, it lies on top
        if ((i == near) != turn) continue;
        const float d = i - l.scroll, far = fabsf(d), k = max(0.0f, 1 - far);
        const int h = SLIM + (int)((TALL - SLIM) * k), mid = MID + (int)lroundf((d < 0 ? -1 : 1) * (far < 1 ? far * NEXT : NEXT + (far - 1) * (SLIM + 5)));
        if (mid + h / 2 < TOP - 4 || mid - h / 2 > barTop()) continue;
        const Row r = l.get(i); const uint32_t seed = seedOf(r.title);
        int x = LEFT + (int)((1 - k) * (3 + seed % 9) - away * (4 + seed % 5) * (1 - k)), w = W - x - 4 - (int)(k * 24 + (1 - k) * ((seed >> 5) % 22)), y = mid - h / 2 - (int)swell(x + w / 2, 4);
        floe(x, y, w, h - 3, seed, mix(OLD, ICE, k * 1.6f), mix(DARK, EDGE, k), 3);
        if (k > 0.55f) {
            const bool pic = l.tiles || named; int tx = x + 7;
            if (pic) { orcusTile(tx - 1, y + (h - 34) / 2, 31, r.title, r.pic, r.star && tab == 0 && named); tx += 36; }
            const int room = x + w - 6 - tx, mark = r.pin || (r.star && !(tab == 0 && named)) ? 15 : 0;
            tall(r.title, tx, y + (bigText ? 3 : 5), room - mark, bigText ? 19 : 20, BLACK);
            if (mark) { int q = x + w - 13, z = y + 13; c.fillTriangle(q - 5, z, q + 5, z, q, z - 6, HOT); c.fillTriangle(q - 5, z, q + 5, z, q, z + 6, HOT); }
            sliding(tab == 0 && named && r.star ? String("Loaded, starts at once") : r.info, tx, y + h - (bigText ? 13 : 11), room, infoFont(), DUSK);
        } else text(fit(r.title, nameFont(false), w - 16), x + 9, y + h / 2 - 1, nameFont(false), k > 0.3f ? BLACK : ICE);
    }
    if (!n) { floe(LEFT + 4, 24, W - LEFT - 12, 78, 4, ICE, EDGE, 4); int y = 42; for (int a = 0; a <= (int)l.empty.length(); y += 20) { int b = l.empty.indexOf('\n', a); if (b < 0) b = l.empty.length(); text(l.empty.substring(a, b), LEFT + 14, y, F_ROW, BLACK); a = b + 1; } }
    if (box) {
        for (int x = 0; x < W; x++) c.drawFastVLine(x, 0, 14 + jag(9, x) / 2, BLACK);
        if (l.search) {
            c.drawCircle(9, 7, 4, HOT); c.drawCircle(9, 7, 3, HOT); c.drawWideLine(12, 10, 15, 13, 1, HOT);
            String s = l.head; c.setFont(F_BOLD); while (c.textWidth(s) > 164) s.remove(0, 1);
            text(s, 22, 7, F_BOLD, ICE); c.setFont(F_BOLD); c.fillRect(23 + c.textWidth(s), 1, 2, 13, HOT);
            if (!l.head.length()) text("Type a name", 30, 7, F_ROW, MIST);
        } else text(fit(l.head, F_BOLD, 185), 5, 7, F_BOLD, ICE);
    } else side(glide);
    bottom(hint, n ? String(l.sel + 1) + "/" + n : String(), battery);
}
void orcusGrid(const List& l, float top, float glide, const String& hint, int battery) {
    const int COLS = gridCols(), WIDE = (W - SIDE - 3) / COLS, STEP = (barTop() - 1) / 2, n = l.count(); const lgfx::IFont* f = infoFont();
    sea(top * 3); passing();
    for (int i = (int)top * COLS; i < min(n, ((int)top + 3) * COLS); i++) {
        const int x = SIDE + 1 + i % COLS * WIDE, y = 1 + (int)lroundf((i / COLS - top) * STEP); const bool on = i == l.sel; const Row r = l.get(i); const uint32_t seed = seedOf(r.title);
        floe(x, y + (on ? 0 : 1 + seed % 3), WIDE - 2, STEP - 5, seed, on ? ICE : OLD, on ? EDGE : DARK, on ? 4 : 2);
        orcusTile(x + (WIDE - 32) / 2, y + (bigText ? 2 : 6), 30, r.title, r.pic, r.star);
        if (r.pin) c.fillTriangle(x + 4, y + 11, x + 12, y + 11, x + 8, y + 5, HOT);
        c.setFont(f); String t = plainText(r.title), end; int cut = t.lastIndexOf(' ');
        if (cut > 0 && isdigit(t[cut + 1]) && t.length() - cut < 7) { end = t.substring(cut); t.remove(cut); }
        while (t.length() && c.textWidth(t + end) > WIDE - 9) t.remove(t.length() - 1);
        text(t + end, x + WIDE / 2 - 1, y + STEP - (bigText ? 13 : 13), f, on ? BLACK : ICE, lgfx::middle_center);
    }
    side(glide);
    bottom((n ? l.get(l.sel).title : String()) + (hint.length() ? "  " + hint : String()), String(l.sel + 1) + "/" + n, battery);
}
// Rows of the same height: files and settings. The bright floe slides over the dark ones.
static void rows(int left, int top, int step, int fits, int n, float at, float first) {
    for (int i = (int)first; i < min(n, (int)first + fits + 1); i++) floe(left + (i * 7 & 3), top + (int)lroundf((i - first) * step), W - left - 8 - (i * 5 & 7), step - 3, mixUp(i + 40), OLD, DARK, 2);
    if (n) floe(left, top + (int)lroundf((at - first) * step) - 1, W - left - 3, step - 2, 0x3141, ICE, EDGE, 3);
    if (n > fits) { int all = fits * step - 6, h = max(10, all * fits / n); c.fillRect(W - 2, top + (int)((all - h) * first / (n - fits)), 2, h, HOT); }
}
void orcusExplorer(const List& l, const std::vector<FileItem>& items, const String& path, const String& ready, float glide, const String& hint, int battery) {
    const int TOP = 16, STEP = bigText ? 25 : 21, FIT = bigText ? 3 : 4 + (barTop() - TOP) / STEP - 4, LEFT = SIDE + 1, n = items.size();
    const float first = constrain(l.scroll - 1, 0.0f, (float)max(0, n - FIT));
    sea(l.scroll); passing(); rows(LEFT, TOP, STEP, FIT, n, l.scroll, first);
    for (int i = (int)first; i < min(n, (int)first + FIT + 1); i++) {
        const FileItem& f = items[i]; const int y = TOP + (int)lroundf((i - first) * STEP) + STEP / 2 - 2; const bool on = i == lroundf(l.scroll);
        icon(f, LEFT + 9, y - 6, !f.folder && f.name == ready, on);
        String s = f.folder || bigText ? String() : filesSize(f.size); c.setFont(F_SMALL); const int w = s.length() ? c.textWidth(s) + 6 : 0, x = LEFT + 28, room = W - 14 - x - w;
        c.setFont(nameFont(on)); const int over = on ? c.textWidth(plainText(f.name)) + 2 - room : 0, by = over > 0 ? slideBy(f.name, over) : 0;
        c.setClipRect(x, 0, room, H); text(on ? f.name : fit(f.name, nameFont(false), room), x - by, y, nameFont(on), on ? BLACK : ICE); c.clearClipRect();
        if (w) text(s, W - 15, y, F_SMALL, on ? DUSK : MIST, lgfx::middle_right);
    }
    if (!n) wrapped(l.empty, LEFT + 8, 48, W - LEFT - 16, 20, F_ROW, true, ICE);
    c.fillRect(LEFT, 0, W - LEFT, 14, SEA);
    String p = path == "/" ? String("SD card") : path.substring(1); p.replace("/", " > "); c.setFont(F_SMALL); while (c.textWidth(p) > W - LEFT - 44) p.remove(0, 1);
    text(p, LEFT + 4, 7, F_SMALL, MIST);
    side(glide); bottom(hint, n ? String(l.sel + 1) + "/" + n : String(), battery);
}
void orcusSetup(const SetupView& s, int sel, float scroll, float glide, const String& hint, const String& right, int battery) {
    const int FIT = setupRows(), STEP = (barTop() - 13) / FIT, TOP = 14, LEFT = SIDE + 1, R = W - 15;
    static float at = 0; at = fabsf(sel - at) < 0.05f || fabsf(sel - at) > 2 ? sel : at + (sel - at) * 0.4f;
    sea(scroll); passing(); rows(LEFT, TOP, STEP, FIT, SETTINGS, sel, scroll);
    for (int i = max(0, (int)scroll); i < min<int>(SETTINGS, (int)scroll + FIT + 1); i++) {
        const int y = TOP + (int)lroundf((i - scroll) * STEP) + STEP / 2 - 2; const bool on = i == sel; const uint16_t fg = on ? BLACK : ICE;
        c.setFont(nameFont(on)); const int room = R - LEFT - 16 - c.textWidth(SETTING[i]);
        text(SETTING[i], LEFT + 10, y, nameFont(on), fg); settingValue(s, i, y, R, room, fg, on ? ICE : OLD);
    }
    c.fillRect(LEFT, 0, W - LEFT, TOP - 2, SEA); text("by @lightskip", LEFT + 4, 6, F_SMALL, MIST);
    side(glide); bottom(hint, right, battery);
}
void orcusMenu(const std::vector<const char*>& names, int sel, float t) {
    int longest = 60; c.setFont(nameFont(true)); for (auto n : names) longest = max<int>(longest, c.textWidth(n));
    const int STEP = bigText ? 24 : 18, WIDE = min(W - 14, longest + 34), MOST = bigText ? 4 : 6, END = barTop(), n = names.size(), fits = min(n, MOST), first = constrain(sel - MOST / 2, 0, n - fits), h = fits * STEP + 12;
    const float u = min(1.0f, t / 0.16f), in = 1 - (1 - u) * (1 - u) * (1 - u); const int x = W - 4 - (int)(WIDE * in), y = max(0, (END - h) / 2 - 1);
    uint16_t* p = screenPixels(); for (int i = 0; i < W * H; i++) p[i] = stored(stored(p[i]) >> 1 & 0x7BEF);                 // everything behind it goes dark
    floe(x, y, WIDE, h, 0x7A31, ICE, EDGE, 4);
    for (int i = 0; i < fits; i++) {
        const int ry = y + 6 + i * STEP; const bool on = first + i == sel;
        if (on) { for (int k = 0; k < WIDE - 8; k++) c.drawFastVLine(x + 4 + k, ry + jag(31, k) / 5, STEP - 1 - jag(77, k) / 5, BLACK); c.fillRect(x + 4, ry + 1, 3, STEP - 3, HOT); }
        text(names[first + i], x + 14, ry + STEP / 2, nameFont(on), on ? ICE : BLACK);
    }
    if (first) c.fillTriangle(x + WIDE - 16, y + 9, x + WIDE - 8, y + 9, x + WIDE - 12, y + 4, HOT);
    if (first + fits < n) c.fillTriangle(x + WIDE - 16, y + h - 9, x + WIDE - 8, y + h - 9, x + WIDE - 12, y + h - 4, HOT);
    orcusHint("Enter: do it   esc: close", "", false);
}
void orcusPaper(const String& title, int room) {
    sea(0); floe(4, 3, W - 9, barTop() - 9, 0x1D27, ICE, EDGE, 4);
    tall(title, 14, 11, room, 19, BLACK);
}

// The floe in the middle of the loading picture. A crack runs through it, as far as the work has got.
void orcusProgress(const String& title, const String& step, float part, const String& detail) {
    constexpr int X = 14, Y = 26, WIDE = 212, TALL = 70; constexpr uint32_t SEED = 0x51C3; const int low = Y + 47;
    Loader& l = *loader; l.ice = true; orcaMake();
    l.sky = stored(SEA); l.back = stored(RUN); l.foam = stored(MIST); l.body[0] = stored(ICE); l.body[1] = stored(rgb(0x6E8C94)); l.body[3] = stored(BLACK);
    floe(X, Y, WIDE, TALL, SEED, ICE, EDGE, 4);
    for (int x = 0; x < W; x++) { int a = 0, b = 0; if (x < X || x >= X + WIDE || !floeColumn(x - X, Y, WIDE, TALL, SEED, a, b)) a = b = 0; else b += 4; l.from[x] = a; l.to[x] = b; }
    String big = part < 0 ? String() : String((int)(part * 100)) + "%"; int w = 0;
    if (big.length()) { c.setFont(F_DIGITS); w = c.textWidth(big); text(big, X + WIDE - 9 - w, Y + 26, F_DIGITS, BLACK); w = max<int>(w, c.textWidth("88%")) + 12; }
    const int room = WIDE - 14 - w; c.setFont(F_ROW); int y = Y + 13;
    if (c.textWidth(step) <= room) { text(step, X + 10, y, F_ROW, BLACK); y += 15; } else y += 11 * wrapped(step, X + 10, y - 3, room, 11, F_SMALL, true, BLACK) - 2;
    if (String d = detail; d.length()) { d.replace("  ", "\n"); wrapped(d, X + 11, y, room, 11, F_SMALL, true, DUSK); }
    c.setFont(F_BOLD); const int over = c.textWidth(plainText(title)) - (WIDE - 22), by = over > 0 ? slideBy(title, over) : 0;
    c.setClipRect(X + 10, 0, WIDE - 20, H); text(title, X + 10 - by, low + 14, F_BOLD, BLACK); c.clearClipRect();
    const int end = part < 0 ? 0 : (int)(part * WIDE);
    for (int i = 0; i < end; i++) {
        int y = low - 3 + jag(0x99, i), thick = min(3, 1 + (end - i) / 14); c.drawFastVLine(X + i, y, thick, SEA);
        if (i % 37 == 20 && end - i > 12) c.drawLine(X + i, y, X + i + 7, y + (i & 1 ? 9 : -7), EDGE);                      // small side cracks
    }
    if (end > 0) c.fillRect(X + end - 1, low - 5 + jag(0x99, end), 3, 7, HOT);
}

// One sheet of ice over the whole screen with a word on it. gap > 0: it is broken in two, the sea shows.
static void sheet(const String& word, float gap, int shake, float orcaX, float beat) {
    ink(word); const int tw = min(208, pressW * 3), th = 62, tx = (W - tw) / 2; const float su = pressW / (float)tw; uint16_t* pic = screenPixels();
    const uint16_t sv = stored(SEA), iv = stored(ICE), ev = stored(EDGE), bv = stored(BLACK);
    if (gap > 0) { for (int i = 0; i < W * H; i++) pic[i] = sv; for (int i = 0; i < 14; i++) c.drawFastHLine((i * 67 + 13) % 250, (i * 41 + 7) % 130, 9 + i * 7 % 19, RUN); }
    if (gap > 0 && orcaX > -150) orca(orcaX, 68 - (orcaX + 60 - 120) * 0.16f, 1, 1.25f, beat);
    for (int x = 0; x < W; x++) {
        uint16_t* p = pic + x * H + H - 1; const int crack = 68 - (x - 120) * 4 / 25 + jag(0xC4A, x) - 3 + shake, up = (int)(gap * (0.85f + x * 0.0012f)), down = (int)(gap * (1.15f - x * 0.0012f));
        const int upper = constrain(crack - up, 0, H), lower = constrain(crack + down, 0, H), u = (int)((x - tx) * su), ul = (int)((x - tx - gap * 0.35f) * su);
        for (int y = 0; y < upper; y++) { int v = (y + up - 37 - shake) * CAP / th; p[-y] = v >= 0 && inked(u, v) ? bv : iv; }
        for (int y = upper; gap > 0 && y < min(H, upper + 4); y++) if (y < lower) p[-y] = ev;                                // its thickness
        for (int y = lower; y < H; y++) { int v = y - down - 37 - shake; p[-y] = v >= 0 && inked(ul, v * CAP / th) ? bv : iv; }
        if (gap <= 0 && gap > -1) p[-constrain(crack, 0, H - 1)] = ev;                                                      // only a hair crack yet
    }
}
void orcusSplash(float t) {
    constexpr float HIT = 0.6f;
    if (t < HIT) {                                                       // a shadow comes closer under the ice
        sheet("ORCUS", t > HIT - 0.12f ? 0 : -1, 0, 0, 0);
        if (t <= 0) return;
        orcaMake(); const uint16_t e = stored(rgb(0xC3D8DC)), iv = stored(ICE); uint16_t* p = screenPixels(); const float x = -120 + t / HIT * 175;
        for (int k = 0; k < 120; k++) { int sx = (int)x + k; if (sx < 0 || sx >= W) continue; const OrcaSlice& s = orcaSlice[k * 4 / 5]; int half = max<int>(s.half, s.finTo) * 5 / 4; for (int y = max(0, 68 - half); y < min(H, 69 + half); y++) if (p[sx * H + H - 1 - y] == iv) p[sx * H + H - 1 - y] = e; }
        return;
    }
    const float s = t - HIT, open = 1 - expf(-s * 5), shake = s < 0.4f ? sinf(s * 70) * 5 * (0.4f - s) / 0.4f : 0;
    sheet("ORCUS", 22 * open + 2.5f * min(3.0f, s), (int)shake, -40 + s * s * 40 + s * 30, s * 6);
}
void orcusDive(float t, const String& name) {
    if (t < 0.22f) {                                                     // the floe grows until it is everything
        float u = t / 0.22f; u = u * u; const int x = (int)(30 * (1 - u)), y = (int)(27 * (1 - u)); floe(x, y, W - 27 - x + (int)(27 * u), 43 + (int)(92 * u), 9, ICE, EDGE, 4); return;
    }
    const float s = max(0.0f, t - 0.42f); sheet(name, s > 0 ? 260 * s * s + 6 : 0, s > 0 && s < 0.3f ? (int)(sinf(s * 70) * 4) : 0, s > 0 ? -90 + s * 560 : -200, t * 14);
}
void orcusLeap(float t) {
    if (t > 1.3f) return;
    const float x = -120 + t * 330; for (int w = 0; w < 7; w++) { int q = (int)x - 6 - w * 13; c.drawFastHLine(q, 62 - 5 - w * 2, 9, MIST); c.drawFastHLine(q, 62 + 6 + w * 2, 9, MIST); }
    orca(x, 62, 1, 1.25f, t * 16);
}
// Charging: the sea freezes over from the left, as far as the battery is full. The orca keeps to the open water.
void orcusCharging(int battery, float t) {
    float in = min(1.0f, t / 1.3f); in = 1 - (1 - in) * (1 - in) * (1 - in); const int front = (int)(in * battery * W / 100);
    sea(t * 1.5f);
    const float u = fmodf(t, 7) / 7; const bool right = u < 0.5f; const float way = (right ? u : u - 0.5f) * 2, x = right ? -110 + way * 460 : 350 - way * 460;
    orca(x, right ? 104 : 24, right ? 1 : -1, 1, t * 7);
    for (int x2 = -5; x2 < front + 8; x2++) if (x2 >= 0 && x2 < W) for (int y = 0; y < H; y += 1) {
        int e = front - 7 + jag(0xF0, y) * 2 + (int)(ripple(y * 0.05f + t) * 1.5f); if (x2 < e) c.drawPixel(x2, y, ICE); else if (x2 < e + 4) c.drawPixel(x2, y, EDGE);
    }
    String n = String((int)lroundf(battery * in)) + "%"; c.setFont(F_DIGITS); const int w = c.textWidth(n), tx = (W - w) / 2;
    for (int k = 0; k < 2; k++) {
        if (k) c.setClipRect(front, 0, W - front, H); else c.setClipRect(0, 0, front, H);                                    // black on the ice, white on the sea
        text(n, tx, 62, F_DIGITS, k ? ICE : BLACK); text("Any key: back", W / 2, H - 8, F_SMALL, k ? ICE : BLACK, lgfx::middle_center);
    }
    c.clearClipRect();
    const int q = tx + w + 9; const uint16_t col = q < front ? BLACK : HOT; c.fillTriangle(q + 9, 44, q, 64, q + 8, 64, col); c.fillTriangle(q + 5, 80, q + 14, 59, q + 6, 59, col);

}
