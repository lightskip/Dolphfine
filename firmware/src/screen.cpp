#include "paint.h"
#include "dolphin_art.h"
#include "water.h"
#include "loader.h"
#include "digits.h"
#include "orcus/orcus.h"

#ifdef ARDUINO

class Display : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 panel; lgfx::Bus_SPI bus; lgfx::Light_PWM light;
public:
    Display() {
        auto b = bus.config();
        b.spi_host = SPI3_HOST; b.spi_mode = 0; b.freq_write = 40000000; b.spi_3wire = true;
        b.dma_channel = SPI_DMA_CH_AUTO; b.pin_sclk = 36; b.pin_mosi = 35; b.pin_miso = -1; b.pin_dc = 34;
        bus.config(b); panel.setBus(&bus);
        auto p = panel.config();
        p.pin_cs = 37; p.pin_rst = 33; p.pin_busy = -1; p.panel_width = 135; p.panel_height = 240;
        p.offset_x = 52; p.offset_y = 40; p.invert = true; p.readable = false; p.bus_shared = false;
        panel.config(p);
        auto l = light.config();
        l.pin_bl = 38; l.freq = 500; l.pwm_channel = 7;      // seen by eye on 2027-01-02: 256 and 1000 are calm, 2000 flickers, much faster is black
        light.config(l); panel.setLight(&light);
        setPanel(&panel);
    }
    int scan() { uint32_t v = panel.readCommand(0x45, 0, 2); return (v & 255) << 8 | (v >> 8 & 255); }   // line the glass draws right now, 0..343
};
static Display lcd;
Canvas c(&lcd);
#else
Canvas c;
#endif

// ---------- the looks ----------
// Text on its background always has a contrast of at least 4.5, in the last look at least 7 (tools/contrast.py checks it).
struct Look { uint32_t sky, water, deep, ink, soft, paper, abyss, fine, broken, low, body[4], ghost[4], under[4]; };
static const Look LOOK[LOOKS] = {
    {0xE9F8FF, 0xB4E5FB, 0x93D5F6, 0x06264D, 0x1C5883, 0xFFFFFF, 0x6CB7E4, 0x0B8A6B, 0xC2183A, 0xFFB9C4,      // light blue, like shallow water
     {0x4EA0DE, 0x2874BA, 0x144A8C, 0x082454}, {0x92D2F2, 0x7FC5EC, 0x6CB7E4, 0x5BA9DA}, {0x5AA8DC, 0x3F8FCB, 0x2F7ABA, 0x2468A6}},
    {0x0A1A2E, 0x0F2A47, 0x163C62, 0xD9F1FF, 0x8CC4EA, 0x0D2036, 0x0C2B4A, 0x138A6C, 0xFF8095, 0x5A1A2A,      // night, the same sea in the dark
     {0xD9F1FF, 0x9BD0F2, 0x64A9DC, 0x3F82BE}, {0x1B4872, 0x1A456E, 0x18416A, 0x173E66}, {0x86BCE2, 0x6CA6D2, 0x5490C0, 0x3F7AAC}},
    {0x000000, 0x000000, 0x0A3350, 0xFFFFFF, 0xFFE45C, 0x000000, 0x06263C, 0x138A6C, 0xFF9AA8, 0x5A1020,      // high contrast: black, white, yellow
     {0xFFFFFF, 0xC8E8FA, 0x8CC8F0, 0x5AA0D8}, {0x0C3A5A, 0x0B3755, 0x0A3350, 0x0A3350}, {0xA8D4F0, 0x84BCE2, 0x64A4D0, 0x4C8CBC}},
    {0x062A33, 0x0A3A45, 0x114B59, 0xF2F8F6, 0x9CC7CE, 0x041E25, 0x02090C, 0x138A6C, 0xFF9068, 0x6A2A14,      // ORCUS, see orcus/orcus.cpp
     {0xF2F8F6, 0xB8C8CC, 0x3B5058, 0x03080A}, {0x0F4450, 0x0F4450, 0x0D3D48, 0x0D3D48}, {0x9CC7CE, 0x7FA9B2, 0x2E5560, 0x052028}}};
uint16_t SKY, WATER, DEEP, INK, SOFT, PAPER, ABYSS, FINE, BROKEN;
static uint16_t ALARM, BODY[4], GHOST[4], UNDER[4];                // almost empty battery; dolphin (belly to back), behind text, under water
bool bigText = false;
void screenLook(int look, bool big) {
    const Look& l = LOOK[look]; bigText = big; orcus = look == ORCUS;
    SKY = rgb(l.sky); WATER = rgb(l.water); DEEP = rgb(l.deep); INK = rgb(l.ink); SOFT = rgb(l.soft); PAPER = rgb(l.paper); ABYSS = rgb(l.abyss);
    FINE = rgb(l.fine); BROKEN = rgb(l.broken); ALARM = rgb(l.low);
    for (int i = 0; i < 4; i++) { BODY[i] = rgb(l.body[i]); GHOST[i] = rgb(l.ghost[i]); UNDER[i] = rgb(l.under[i]); }
}

#ifdef ARDUINO
void screenBegin() {
    // The picture is stored the way the glass draws it (turned by 90 degrees), see screenPush.
    lcd.init(); lcd.setRotation(0); lcd.setBrightness(0); lcd.initDMA();
    c.setColorDepth(16); c.createSprite(H, W); c.setRotation(1);
    lcd.startWrite();
}
void screenLight(uint8_t v) { lcd.setBrightness(v); }
// No torn pictures: the glass draws one line every 49 us, we send one every 54 us. If we start right
// behind it, it never overtakes us. Only when it is just about to reach our first line we wait a moment.
void screenPush() {
    int line = lcd.scan();
    if (line < 56) delayMicroseconds((56 - line) * 49);
    lcd.pushImageDMA(0, 0, H, W, (lgfx::swap565_t*)c.getBuffer());
    delay(5);                                           // the second half needs no help: the core rests and stays cool
    lcd.waitDMA();
}
#else
void screenBegin() { c.setColorDepth(16); c.createSprite(H, W); c.setRotation(1); }
#endif
uint16_t* screenPixels() { return (uint16_t*)c.getBuffer(); }

// The fonts only know plain letters, so umlauts get spelled out. Says how many bytes of p it stands for.
static const struct { const char *from, *to; } PLAIN[] = {{"\xC3\xA4", "ae"}, {"\xC3\xB6", "oe"}, {"\xC3\xBC", "ue"}, {"\xC3\x84", "Ae"}, {"\xC3\x96", "Oe"}, {"\xC3\x9C", "Ue"}, {"\xC3\x9F", "ss"},
        {"\xE2\x80\x93", "-"}, {"\xE2\x80\x94", "-"}, {"\xE2\x80\x98", "'"}, {"\xE2\x80\x99", "'"}, {"\xE2\x80\x9C", "\""}, {"\xE2\x80\x9D", "\""}, {"\xE2\x80\xA6", "..."}, {"\xEF\xBB\xBF", ""}};
static int plain(const char* p, char out[4]) {
    if ((uint8_t)*p < 128) { out[0] = *p; out[1] = 0; return 1; }
    for (auto& k : PLAIN) { int n = strlen(k.from); if (!strncmp(p, k.from, n)) { strcpy(out, k.to); return n; } }
    int n = 1; while (n < 4 && ((uint8_t)p[n] & 0xC0) == 0x80) n++;
    strcpy(out, "?"); return n;
}
String plainText(const String& s);
static String plain(const String& s) {
    const char* p = s.c_str(); while (*p && (uint8_t)*p < 128) p++;
    if (!*p) return s;                                               // nearly always
    String o; char one[4]; for (p = s.c_str(); *p;) { p += plain(p, one); o += one; }
    return o;
}
String plainText(const String& s) { return plain(s); }
void text(const String& s, int x, int y, const lgfx::IFont* f, uint16_t col, lgfx::textdatum_t d) {
    c.setFont(f); c.setTextDatum(d); c.setTextColor(col); c.drawString(plain(s), x, y);
}
String fit(String s, const lgfx::IFont* f, int w) {
    c.setFont(f); s = plain(s);
    if (c.textWidth(s) <= w) return s;
    while (s.length() && c.textWidth(s + "..") > w) s.remove(s.length() - 1);
    return s + "..";
}
// Text that is too long for its place waits a moment, then slides to its end and starts again.
static bool moving = false;
bool screenMoving() { return moving; }
int slideBy(const String& s, int over, int which) {                // which: 0 the name, 1 the line below it
    static String lasts[2]; static uint32_t sinces[2]; String& last = lasts[which]; uint32_t& since = sinces[which];
    if (s != last) { last = s; since = millis(); }
    moving = true;
    constexpr int WAIT = 1200, SPEED = 45;                         // ms, pixels per second
    int run = over * 1000 / SPEED, t = (millis() - since) % (2 * WAIT + run);
    return constrain((t - WAIT) * SPEED / 1000, 0, over);
}
static void slide(const String& name, int x, int y, int w, const lgfx::IFont* f, uint16_t col, int which = 0) {
    const String s = plain(name); c.setFont(f); int over = c.textWidth(s) + 2 - w;
    if (over <= 0) return text(s, x, y, f, col);
    const int by = slideBy(s, over, which);
    c.setClipRect(x, y - 20, w, 40); text(s, x - by, y, f, col); c.clearClipRect();
}
void sliding(const String& s, int x, int y, int w, const lgfx::IFont* f, uint16_t col) { slide(s, x, y, w, f, col, 1); }
static void star(int x, int y, uint16_t col) {
    for (int i = 0; i < 5; i++) {
        float a = -1.5708f + i * 1.2566f;
        c.fillTriangle(x + lroundf(cosf(a) * 6), y + lroundf(sinf(a) * 6), x + lroundf(cosf(a + 1.2f) * 3), y + lroundf(sinf(a + 1.2f) * 3),
                       x + lroundf(cosf(a - 1.2f) * 3), y + lroundf(sinf(a - 1.2f) * 3), col);
    }
    c.fillCircle(x, y, 2, col);
}
// How far the water stands above its resting place at x, but never more than `most` pixels.
// Close enough to tanh for the eye, and many times faster: this runs for every column of every picture.
float swell(float x, float most) {
    float v = water.at(x) / most; if (v > 3) return most; if (v < -3) return -most;
    return most * v * (27 + v * v) / (27 + 9 * v * v);
}
// surface: only draw the letters below this line, for the part under water
static void dolphin(const char* const* art, const char* const* tone, int rows, int x, int y, const uint16_t* pal, float tilt = 0, const int16_t* surface = nullptr) {
    c.setFont(&fonts::TomThumb); c.setTextDatum(lgfx::baseline_left);
    char one[2] = {0, 0};
    for (int r = 0; r < rows; r++) {
        int py = y + r * 6 + 5;
        if (py < 0 || py > H + 5) continue;
        for (int i = 0; art[r][i]; i++) {
            if (art[r][i] == ' ') continue;
            int px = x + i * 4, ly = py + (int)lroundf((i - 13) * tilt);
            if (surface && (px < 0 || px >= W || ly - 3 < surface[px])) continue;
            one[0] = art[r][i];
            c.setTextColor(pal[tone[r][i] - '0']);
            c.drawString(one, px, ly);
        }
    }
}
void hintBar(const String& hint, const String& right, bool small) {
    if (orcus) return orcusHint(hint, right, small);
    bool big = bigText && !small; int h = big ? 20 : 14; const lgfx::IFont* f = big ? infoFont() : (const lgfx::IFont*)F_SMALL;
    c.fillRect(0, H - h, W, h, INK);
    int room = W - 10;
    if (right.length()) { text(right, W - 5, H - h / 2, f, DEEP, lgfx::middle_right); room -= c.textWidth(right) + 8; }
    String s = hint; c.setFont(f);
    while (c.textWidth(s) > room) {                               // no room for all of it: the last key goes first
        int a = s.length() - 1; while (a > 0 && !(s[a] == ' ' && s[a - 1] == ' ')) a--;
        if (a < 1) break;
        while (a > 0 && s[a - 1] == ' ') a--;
        s.remove(a);
    }
    text(fit(s, f, room), 5, H - h / 2, f, SKY);
}

// Switching on: the dolphin comes up out of the water, the name swims on it. t = seconds, 0 = only water
void paintSplash(float t) {
    if (orcus) return orcusSplash(t);
    c.fillScreen(WATER);
    float u = constrain((t - 0.05f) / 0.5f, 0.0f, 1.0f), up = 1 - (1 - u) * (1 - u) * (1 - u);
    if (u > 0) dolphin(DOLPHIN_BIG, DOLPHIN_BIG_TONE, DOLPHIN_BIG_ROWS, 62, 1 + (int)((1 - up) * 125) + (int)lroundf(up * (3 * sinf(t * 2.6f) - swell(170, 6))), BODY);
    for (int x = 0; x < W; x++) {
        int y = 104 - swell(x, 20) + ripple(x * 0.07f + t * 3) * 1.5f;
        c.drawFastVLine(x, y, H - y, DEEP); c.drawFastVLine(x, y, 2, SOFT);
    }
    c.setFont(F_BIG); int x = 6; char one[2] = {0, 0};
    for (const char* p = "Dolphfine"; *p; p++) {
        one[0] = *p; c.setFont(F_BIG); int w = c.textWidth(one); float in = constrain((t - 0.3f - x * 0.004f) / 0.28f, 0.0f, 1.0f);                   // the letters come up one after the other
        if (in > 0) text(one, x, 121 + (int)(26 * (1 - in) * (1 - in) - 7 * sinf(in * 3.14f)) - (int)lroundf(swell(x + w / 2, 9)), F_BIG, INK);
        x += w;
    }
    if (t > 0.08f && t < 1.1f) for (int i = 0; i < 26; i++) {                              // spray from where it came through
        const float age = t - 0.08f - i % 3 * 0.05f; if (age < 0) continue;
        const float px = 158 + (i - 12.5f) * (3 + age * 13), py = 104 - (90 + i * 37 % 85) * age + 170 * age * age;
        if (py < 104) c.fillCircle((int)px, (int)py, 1 + i % 3 / 2, i % 4 ? SOFT : TFT_WHITE);
    }
}

const Light LIGHT[LIGHTS] = {
    {"Off", 0x000000}, {"Light blue", 0x4FC3F7}, {"Blue", 0x1F4BFF}, {"Turquoise", 0x00D8B0}, {"Green", 0x2EDB3A},
    {"Yellow", 0xFFC400}, {"Red", 0xFF2A1F}, {"Pink", 0xFF4FA0}, {"White", 0xF4F4F4}};

static const char* TABS[4] = {"Apps", "Explorer", "Get", "Setup"};
// Middle of every tab name when tab `on` is open: that one is big, the others small, with the same gap everywhere.
static void tabPlaces(int on, float x[4]) {
    int w[4], sum = 0;
    for (int i = 0; i < 4; i++) { c.setFont(i == on ? F_BOLD : F_SMALL); w[i] = c.textWidth(TABS[i]) + (i == on ? 12 : 0); sum += w[i]; }
    float gap = (194 - sum) / 4.0f, at = 4;
    for (int i = 0; i < 4; i++) { x[i] = at + w[i] / 2.0f; at += w[i] + gap; }
}

float finX = -99, leapT = -1;
bool screenCharging = false, screenNews = false;
static int tabX = 20;
int screenTabX() { return tabX; }
// Tabs, battery and the water line, which swells up under the tab you are on.
static struct { int tab = -1; float glide, bob; int battery; } headWas;                    // paintSlide puts it back on top
static void header(const String& head, int tab, float glide, float bob, int battery, bool search = false) {
    if (!head.length() && !search) headWas = {tab, glide, bob, battery}; else headWas.tab = -1;
    float cx = 0, tx[4];
    if (!head.length() && !search) {                                     // the names slide to their new places
        float p[4], q[4]; int a = constrain((int)glide, 0, 2); float f = glide - a;
        tabPlaces(a, p); tabPlaces(a + 1, q);
        for (int i = 0; i < 4; i++) tx[i] = p[i] + (q[i] - p[i]) * f;
        cx = tx[a] + (tx[a + 1] - tx[a]) * f; tabX = cx;
    }
    for (int x = 0; x < W; x++) {
        float d = (x - cx) / 26.0f;
        float y = 19 + ripple(x * 0.11f + bob * 0.25f) * 1.2f + (cx && d * d < 7 ? 4.0f * expf(-d * d) : 0) - swell(x, 3);
        c.drawFastVLine(x, 0, (int)y, SKY);
        c.drawPixel(x, (int)y, SOFT);
    }
    if (finX > -20 && finX < W + 20) {                                   // somebody swims past behind the names
        int x = finX, y = 20 - (int)swell(finX, 3);
        c.fillTriangle(x - 8, y, x + 6, y, x - 4, y - 9, BODY[1]); c.fillTriangle(x - 8, y, x - 5, y, x - 4, y - 9, BODY[2]);
        for (int i = 1; i < 4; i++) c.drawFastHLine(x - 8 - i * 7, y + i % 2, 4, SOFT);
    }
    if (search) {
        c.fillRoundRect(3, 1, 196, 18, 5, INK);
        c.drawCircle(13, 8, 4, WATER); c.drawCircle(13, 8, 3, WATER); c.drawWideLine(16, 11, 19, 14, 1, WATER);
        c.setFont(F_BOLD); String s = head; while (c.textWidth(s) > 164) s.remove(0, 1);
        text(s, 26, 9, F_BOLD, SKY);
        c.setFont(F_BOLD); c.fillRect(27 + c.textWidth(s), 3, 2, 14, WATER);
        if (!head.length()) text("Type a name", 34, 9, F_ROW, DEEP);
    }
    else if (head.length()) text(fit(head, F_BOLD, 180), 6, 9, F_BOLD, INK);
    else for (int i = 0; i < 4; i++) {
        bool on = i == tab; int x = lroundf(tx[i]);
        c.setFont(on ? F_BOLD : F_SMALL); int w = c.textWidth(TABS[i]);
        if (on) c.fillRoundRect(x - w / 2 - 6, 0, w + 12, 18, 5, INK);
        text(TABS[i], x, on ? 10 : 9, on ? F_BOLD : F_SMALL, on ? SKY : SOFT, lgfx::middle_center);
        if (i == 3 && screenNews) c.fillCircle(x + w / 2 + (on ? 4 : 3), 3, 2, BROKEN);
    }
    bool low = battery >= 0 && battery < 15; uint16_t bc = low ? BROKEN : SOFT;
    c.fillRect(203, 2, 33, 14, PAPER); c.fillRect(204, 3, battery < 0 ? 31 : max(1, battery * 31 / 100), 12, low ? ALARM : DEEP);
    c.drawRect(203, 2, 33, 14, bc); c.fillRect(236, 6, 2, 6, bc);
    if (battery < 0) {                                                   // a plug: on the cable, percentage not known
        c.fillRect(207, 8, 8, 2, INK); c.fillRoundRect(214, 4, 11, 10, 3, INK); c.fillRect(224, 6, 6, 2, INK); c.fillRect(224, 10, 6, 2, INK);
    } else {
        text(String(battery) + (screenCharging ? "" : "%"), screenCharging ? 224 : 220, 9, F_SMALL, battery < 15 ? bc : INK, lgfx::middle_center);
        if (screenCharging) { c.fillTriangle(211, 3, 206, 10, 210, 10, INK); c.fillTriangle(209, 15, 214, 8, 210, 8, INK); }
    }
}

static void tile(int x, int y, int size, const String& name, Pic pic);
// The bar behind the selected row: its front runs ahead, its back follows, like a drop of water.
static void bar(int top, float at, float sel, int step, int h, int r) {
    const float d = constrain(sel - at, -1.0f, 1.0f), more = d * (1 - fabsf(d)) * 1.7f; float a = at + min(0.0f, more), b = at + max(0.0f, more);
    c.fillRoundRect(2, top + lroundf(a * step), W - 9, lroundf((b - a) * step) + h, r, INK);
}
static void lines(const String& s, int x, int y) {
    for (int a = 0; a <= (int)s.length(); y += 19) {
        int b = s.indexOf('\n', a); if (b < 0) b = s.length();
        text(s.substring(a, b), x, y, F_ROW, INK); a = b + 1;
    }
}
void paintList(const List& l, int tab, float glide, float bob, const String& hint, int battery) {
    moving = false;
    if (orcus) return orcusList(l, tab, glide, bob, hint, battery);
    c.fillScreen(WATER);
    for (int x = 0; x < W; x++) {
        int y = 78 - swell(x, 30) + ripple(x * 0.05f) * 1.5f;
        c.drawFastVLine(x, y, H - y, DEEP);
        for (int k = -8; k < 8; k++) if ((x + (y + k) * 3) % 5 == 0) c.drawPixel(x, y + k, k < 0 ? DEEP : WATER);   // dots, no hard edge
    }
    dolphin(DOLPHIN_SMALL, DOLPHIN_SMALL_TONE, DOLPHIN_SMALL_ROWS, W - 112, 32 + (int)(bob - swell(W - 60, 12)), GHOST);

    header(l.head, tab, glide, bob, battery, l.search);
    if (!l.count()) { lines(l.empty, 8, 50); hintBar(hint); return; }
    // Selected name huge, neighbours small. Rows glide between those places.
    int near = lroundf(l.scroll), x = l.tiles ? 42 : 7;
    for (int i = max(0, near - 2); i < min(l.count(), near + 4); i++) {
        float d = i - l.scroll;
        float y = d < -1 ? 33 + (d + 1) * 20 : d < 0 ? 60 + d * 27 : d < 1 ? 60 + d * 46 : 106 + (d - 1) * 22;
        if (y < 24 || y > barTop() - 9) continue;
        const Row r = l.get(i);
        if (i == near) {
            c.setFont(F_HUGE);
            const lgfx::IFont* f = c.textWidth(r.title) <= W - 5 - x ? (const lgfx::IFont*)F_HUGE : F_BIG;
            slide(r.title, x, y, W - 7 - x, f, INK);
            if (l.tiles) { int pop = 34 - (int)(10 * min(1.0f, fabsf(d) * 2)); tile(21 - pop / 2, y + 6 - pop / 2, pop, r.title, r.pic); }          // it grows into its place
            if (fabsf(d) < 0.2f) {
                if (r.star) star(x + 6, 81, INK);
                sliding(r.info, x + (r.star ? 17 : 1), 81, W - 5 - x - (r.star ? 17 : 0), infoFont(), INK);
            }
        } else text(fit(r.title, F_ROW, W - 18 - x), x + 1, y, F_ROW, SOFT);
    }
    hintBar(hint, String(l.sel + 1) + "/" + l.count());
}

Pic picFor(const String& words) {
    static const struct { const char* word; Pic pic; } KNOWN[] = {
        {"chess", CHESS}, {"remote", REMOTE}, {"tv-b", REMOTE}, {"infrared rem", REMOTE}, {"evil", HORNS}, {"doom", HORNS}, {"hell", HORNS}, {"demon", HORNS},
        {"mesh", CHAT}, {"plai", CHAT}, {"chat", CHAT}, {"gemini", CHAT}, {"tiny ai", CHAT}, {"pet", PET}, {"tama", PET}, {"terrarium", PET}, {"creature", PET},
        {"game", PAD}, {"wordle", PAD}, {"trade and fight", PAD}, {"synth", NOTE}, {"music", NOTE}, {"mp3", NOTE}, {"beat", NOTE}, {"tune", NOTE}, {"radio, st", NOTE}, {"grajek", NOTE}, {"wrong notes", NOTE}, {"drone", NOTE},
        {"pixel", PENCIL}, {"math", PENCIL}, {"star", STAR}, {"tarot", STAR}, {"satellite", GLOBE}, {"iss", GLOBE}, {"map", GLOBE}, {"wikipedia", GLOBE},
        {"bus pirate", CHIP}, {"wires", CHIP}, {"python", CHIP}, {"shell", CHIP}, {" os", CHIP}, {"demo", CHIP},
        {"wi-fi", WAVES}, {"wifi", WAVES}, {"bluetooth", WAVES}, {"ble", WAVES}, {"bruce", WAVES}, {"radio", WAVES}, {"sonar", WAVES}};
    String w = words; w.toLowerCase();
    for (auto& k : KNOWN) if (w.indexOf(k.word) >= 0) return k.pic;
    return LETTER;
}
// About 19 x 19 around the middle. fg = the picture, bg = the tile behind it
void picture(Pic p, int x, int y, uint16_t fg, uint16_t bg) {
    auto box = [&](int a, int b, int w, int h, uint16_t col) { c.fillRect(x + a, y + b, w, h, col); };
    auto dot = [&](int a, int b, int r, uint16_t col) { c.fillCircle(x + a, y + b, r, col); };
    switch (p) {
    case WAVES: dot(0, 7, 2, fg); for (int r = 6; r < 15; r += 4) c.fillArc(x, y + 7, r + 1, r, 222, 318, fg); break;
    case CHAT: c.fillRoundRect(x - 9, y - 8, 19, 13, 4, fg); c.fillTriangle(x - 5, y + 3, x + 1, y + 4, x - 6, y + 9, fg); for (int i = -1; i < 2; i++) dot(i * 5, -2, 1, bg); break;
    case NOTE: box(-4, -8, 2, 14, fg); box(6, -9, 2, 13, fg); box(-4, -9, 12, 4, fg); c.fillEllipse(x - 6, y + 6, 4, 3, fg); c.fillEllipse(x + 4, y + 4, 4, 3, fg); break;
    case PAD: c.fillRoundRect(x - 10, y - 5, 21, 11, 5, fg); dot(-7, 4, 3, fg); dot(7, 4, 3, fg); box(-8, -1, 7, 2, bg); box(-6, -3, 2, 6, bg); dot(4, 1, 1, bg); dot(7, -2, 1, bg); break;
    case CHESS: dot(0, -6, 3, fg); box(-4, -3, 9, 2, fg); c.fillTriangle(x, y - 6, x - 5, y + 5, x + 5, y + 5, fg); c.fillRoundRect(x - 7, y + 5, 15, 4, 1, fg); break;
    case REMOTE: c.fillRoundRect(x - 5, y - 10, 11, 20, 3, fg); dot(0, -6, 1, bg); for (int r = 0; r < 3; r++) { box(-3, -2 + r * 4, 2, 2, bg); box(2, -2 + r * 4, 2, 2, bg); } break;
    case GLOBE: c.drawCircle(x, y, 9, fg); c.drawCircle(x, y, 8, fg); c.drawEllipse(x, y, 4, 9, fg); box(-8, -1, 17, 2, fg); break;
    case HORNS: dot(0, 2, 7, fg); c.fillTriangle(x - 7, y + 1, x - 8, y - 9, x - 1, y - 4, fg); c.fillTriangle(x + 7, y + 1, x + 8, y - 9, x + 1, y - 4, fg);
        c.fillTriangle(x - 5, y, x - 1, y + 2, x - 4, y + 3, bg); c.fillTriangle(x + 5, y, x + 1, y + 2, x + 4, y + 3, bg); box(-3, 6, 7, 1, bg); break;
    case CHIP: c.fillRoundRect(x - 6, y - 6, 13, 13, 2, fg); for (int i = -1; i < 2; i++) { box(i * 4, -9, 1, 19, fg); box(-9, i * 4, 19, 1, fg); } box(-3, -3, 7, 7, bg); break;
    case PENCIL: c.drawWideLine(x - 4, y + 4, x + 5, y - 5, 2.5f, fg); c.fillTriangle(x - 9, y + 9, x - 7, y + 2, x - 2, y + 7, fg); break;
    case PET: c.fillEllipse(x, y + 4, 5, 4, fg); dot(-7, -1, 2, fg); dot(-3, -5, 2, fg); dot(3, -5, 2, fg); dot(7, -1, 2, fg); break;
    case STAR: for (int i = 0; i < 4; i++) { int a = i & 1 ? 10 : 0, d = i & 1 ? 0 : 10; if (i > 1) a = -a, d = -d; c.fillTriangle(x + a, y + d, x + (d ? 3 : 0), y + (a ? 3 : 0), x - (d ? 3 : 0), y - (a ? 3 : 0), fg); } dot(0, 0, 3, fg); break;
    case SUN: dot(0, 0, 4, fg); for (int i = 0; i < 8; i++) { float w = i * 0.7854f; c.drawWideLine(x + cosf(w) * 7, y + sinf(w) * 7, x + cosf(w) * 9, y + sinf(w) * 9, 0.8f, fg); } break;
    case BULB: dot(0, -2, 6, fg); box(-3, 3, 7, 3, fg); box(-2, 7, 5, 2, fg); break;
    case SPEAKER: box(-8, -3, 4, 7, fg); c.fillTriangle(x - 7, y, x, y - 7, x, y + 7, fg); for (int r = 5; r < 10; r += 4) c.fillArc(x + 1, y, r + 1, r, 310, 410, fg); break;
    case PLAY: c.fillTriangle(x - 5, y - 8, x - 5, y + 8, x + 8, y, fg); break;
    case PAGE: c.drawRoundRect(x - 9, y - 7, 19, 15, 2, fg); box(-9, -7, 19, 4, fg); box(-6, 0, 13, 1, fg); box(-6, 3, 9, 1, fg); break;
    case CHECK: c.drawWideLine(x - 7, y, x - 2, y + 5, 1.6f, fg); c.drawWideLine(x - 2, y + 5, x + 7, y - 5, 1.6f, fg); break;
    case HELP: text("?", x, y + 1, F_BIG, fg, lgfx::middle_center); break;
    case KEYB: c.fillRoundRect(x - 10, y - 6, 21, 13, 3, fg); for (int r = 0; r < 2; r++) for (int i = 0; i < 5; i++) box(-8 + i * 4, -4 + r * 4, 2, 2, bg); box(-5, 4, 11, 1, bg); break;
    case MIC: c.fillRoundRect(x - 3, y - 9, 7, 12, 3, fg); c.fillArc(x, y - 1, 7, 6, 0, 180, fg); box(0, 6, 1, 3, fg); box(-4, 9, 9, 1, fg); break;
    case BEAM: dot(-6, 0, 3, fg); for (int r = 6; r < 16; r += 4) c.fillArc(x - 6, y, r + 1, r, 320, 400, fg); break;
    case LEVEL: c.fillRoundRect(x - 10, y - 4, 21, 9, 4, fg); dot(1, 0, 3, bg); box(-4, -4, 1, 9, bg); box(5, -4, 1, 9, bg); break;
    case CARD: c.fillRoundRect(x - 7, y - 9, 15, 19, 2, fg); c.fillTriangle(x + 3, y - 9, x + 8, y - 9, x + 8, y - 4, bg); for (int i = 0; i < 3; i++) box(-5 + i * 3, -7, 2, 4, bg); break;
    case BATT: c.fillRoundRect(x - 10, y - 5, 18, 11, 2, fg); box(8, -2, 2, 5, fg); c.fillTriangle(x + 1, y - 4, x - 4, y + 1, x, y + 1, bg); c.fillTriangle(x - 2, y + 5, x + 3, y, x - 1, y, bg); break;
    case TOWER: box(0, -3, 1, 13, fg); dot(0, -4, 2, fg); box(-4, 9, 9, 1, fg); for (int r = 5; r < 10; r += 3) { c.fillArc(x, y - 4, r + 1, r, 315, 405, fg); c.fillArc(x, y - 4, r + 1, r, 135, 225, fg); } break;
    case PIN: dot(0, -3, 6, fg); c.fillTriangle(x - 5, y, x + 5, y, x, y + 9, fg); dot(0, -3, 2, bg); break;
    case WIND: for (int i = 0; i < 3; i++) box(-9 + i * 3, -6 + i * 5, 13 - i, 2, fg); c.fillTriangle(x + 4, y - 6, x + 10, y, x + 4, y + 6, fg); break;
    case LENS: for (int r = 5; r < 8; r++) c.drawCircle(x - 2, y - 2, r, fg); c.drawWideLine(x + 4, y + 4, x + 8, y + 8, 1.6f, fg); break;
    case PLUS: c.fillRoundRect(x - 8, y - 1, 17, 4, 1, fg); c.fillRoundRect(x - 1, y - 8, 4, 17, 1, fg); break;
    case MOON: dot(-1, 0, 8, fg); dot(3, -3, 7, bg); break;
    case LETTERS: text("A", x - 4, y + 1, F_BIG, fg, lgfx::middle_center); text("a", x + 6, y + 2, F_BOLD, fg, lgfx::middle_center); break;
    case FRESH: c.fillArc(x, y, 8, 6, 300, 590, fg); c.fillTriangle(x + 1, y - 11, x + 1, y - 2, x + 7, y - 7, fg); break;
    case CLOCK: dot(0, 0, 8, fg); box(-1, -5, 2, 6, bg); box(-1, 0, 5, 2, bg); break;
    default: break;
    }
}
static void tile(int x, int y, int size, const String& name, Pic pic) {
    if (orcus) return orcusTile(x, y, size, name, pic);
    static const uint8_t COLOR[] = {0, 0, 1, 3, 5, 4, 6, 7, 2, 6, 5, 1, 3};       // every kind has its own colour
    uint32_t h = 0; for (char ch : name) h = h * 31 + ch;
    uint16_t bg = TILE[pic == LENS ? 0 : pic == PLUS ? 7 : pic && pic <= STAR ? COLOR[pic] : h % 8];
    c.fillRoundRect(x, y, size, size, 6, bg);
    if (pic) picture(pic, x + size / 2, y + size / 2, TFT_WHITE, bg);
    else text(String((char)toupper(name[0])), x + size / 2, y + size / 2 + 1, F_BIG, TFT_WHITE, lgfx::middle_center);
}
// Your apps: three rows (two with big text), each with its own coloured tile, so you find one without reading.
static void scrollBar(int top, int room, int rows, int n, float at) {
    if (n <= rows) return;
    int h = max(10, room * rows / n);
    c.fillRect(W - 5, top, 4, room, WATER); c.fillRect(W - 5, top + (room - h) * at / (n - rows), 4, h, SOFT);
}
void paintApps(const List& l, float glide, float bob, const String& hint, int battery) {
    const int TOP = 25, STEP = bigText ? 45 : 32, ROWS = bigText ? 2 : 3, SIZE = STEP - 5, X = SIZE + 12, Y = bigText ? 14 : 10;
    moving = false;
    if (orcus) return orcusList(l, 0, glide, bob, hint, battery);
    c.fillScreen(SKY);
    int n = l.count();
    float top = constrain(l.scroll - 1, 0.0f, (float)max(0, n - ROWS));
    if (n) bar(TOP, l.scroll - top, l.sel - top, STEP, STEP - 1, 7);
    for (int i = (int)top; i < min(n, (int)top + ROWS + 1); i++) {
        int y = TOP + lroundf((i - top) * STEP); bool on = i == lroundf(l.scroll);
        const Row r = l.get(i); int w = W - X - 13;
        tile(6, y + 2, SIZE, r.title, r.pic);
        if (r.pin) star(W - 17, y + Y, on ? SKY : SOFT);
        if (on) slide(r.title, X, y + Y, w - (r.pin ? 14 : 0), nameFont(true), SKY); else text(fit(r.title, nameFont(false), w - (r.pin ? 14 : 0)), X, y + Y, nameFont(false), INK);
        const String info = r.star ? String("Loaded, starts at once") : r.info; const int iy = y + (bigText ? 34 : 24);
        if (on) sliding(info, X, iy, w, infoFont(), WATER); else text(fit(info, infoFont(), w), X, iy, infoFont(), SOFT);
    }
    scrollBar(TOP, ROWS * STEP, ROWS, n, top);
    if (!n) lines(l.empty, 10, 50);
    c.fillRect(0, 0, W, TOP - 3, SKY);
    header("", 0, glide, bob, battery);
    hintBar(hint, n ? String(l.sel + 1) + "/" + n : String());
}

// The same apps as tiles. The dark line at the bottom has the whole name.
int gridCols() { return bigText ? 3 : 4; }
void paintGrid(const List& l, float top, float glide, float bob, const String& hint, int battery) {
    const int COLS = gridCols(), TOP = 25, STEP = (barTop() - TOP) / 2, WIDE = (W - 8) / COLS, SIZE = bigText ? 26 : 30, n = l.count(), rows = (n + COLS - 1) / COLS;
    moving = false;
    if (orcus) return orcusGrid(l, top, glide, hint, battery);
    c.fillScreen(SKY);
    for (int i = (int)top * COLS; i < min(n, ((int)top + 3) * COLS); i++) {
        int x = 1 + i % COLS * WIDE, y = TOP + (int)lroundf((i / COLS - top) * STEP), mid = x + WIDE / 2; bool on = i == l.sel;
        const Row r = l.get(i);
        if (on) c.fillRoundRect(x, y, WIDE - 1, STEP - 1, 7, INK);
        tile(mid - SIZE / 2, y + (bigText ? 2 : 3), SIZE, r.title, r.pic);
        if (r.star) { c.fillCircle(mid + 14, y + 6, 5, on ? INK : SKY); c.fillCircle(mid + 14, y + 6, 3, FINE); }        // loaded, starts at once
        if (r.pin) star(mid - 15, y + 7, on ? SKY : SOFT);
        const lgfx::IFont* f = infoFont();
        c.setFont(f); String t = plain(r.title), end; int cut = t.lastIndexOf(' ');
        if (cut > 0 && isdigit(t[cut + 1]) && t.length() - cut < 7) { end = t.substring(cut); t.remove(cut); }          // the version number stays: "Bruc 1.17"
        while (t.length() && c.textWidth(t + end) > WIDE - 7) t.remove(t.length() - 1);
        t += end;
        text(t, mid, y + STEP - (bigText ? 9 : 7), f, on ? SKY : INK, lgfx::middle_center);
    }
    scrollBar(TOP, 2 * STEP, 2, rows, top);
    c.fillRect(0, 0, W, TOP - 3, SKY);
    header("", 0, glide, bob, battery);
    hintBar((n ? l.get(l.sel).title : String()) + (hint.length() ? "  " + hint : String()), String(l.sel + 1) + "/" + n);
}

// The SD card, like a file explorer: path on top, then icon, name and size.
void icon(const FileItem& f, int x, int y, bool ready, bool on) {          // 13 x 12
    if (f.folder) {
        c.fillRoundRect(x, y, 7, 5, 1, rgb(0xE39A12)); c.fillRoundRect(x, y + 2, 13, 10, 1, rgb(0xE39A12));
        c.fillRoundRect(x, y + 4, 13, 8, 1, rgb(0xFFCB45));
    } else if (f.name.length() > 4 && f.name.substring(f.name.length() - 4).equalsIgnoreCase(".bin")) {   // a chip
        for (int i = 0; i < 3; i++) c.drawFastHLine(x, y + 3 + i * 3, 13, on ? SKY : SOFT);
        c.fillRoundRect(x + 2, y, 9, 12, 1, ready ? rgb(0x0FA37F) : on ? SKY : SOFT); c.fillRect(x + 4, y + 2, 2, 2, on && !ready ? INK : SKY);
    } else {
        c.fillRect(x + 2, y, 9, 12, on ? SKY : PAPER); c.drawRect(x + 2, y, 9, 12, SOFT);
        c.fillTriangle(x + 7, y, x + 10, y, x + 10, y + 3, SOFT);
        for (int i = 0; i < 3; i++) c.drawFastHLine(x + 4, y + 5 + i * 2, 5, DEEP);
    }
}
void paintExplorer(const List& l, const std::vector<FileItem>& items, const String& path, const String& ready, float glide, float bob, const String& hint, int battery) {
    moving = false;
    if (orcus) return orcusExplorer(l, items, path, ready, glide, hint, battery);
    const int TOP = 41, STEP = bigText ? 24 : 20, ROWS = bigText ? 3 : 4, MID = STEP / 2;
    c.fillScreen(PAPER);
    int n = items.size();
    float top = constrain(l.scroll - 1, 0.0f, (float)max(0, n - ROWS));
    if (n) {
        bar(TOP, l.scroll - top, l.sel - top, STEP, STEP, 5);
    }
    for (int i = max(0, (int)top); i < min(n, (int)top + ROWS + 2); i++) {
        int y = TOP + lroundf((i - top) * STEP);
        const FileItem& f = items[i]; bool r = !f.folder && f.name == ready, on = i == lroundf(l.scroll);
        icon(f, 8, y + MID - 6, r, on);
        String s = f.folder || bigText ? String() : filesSize(f.size);          // big text needs the room, Details shows it
        c.setFont(F_SMALL); int w = s.length() ? c.textWidth(s) + 6 : 0;
        if (on) slide(f.name, 28, y + MID, W - 42 - w, nameFont(true), SKY); else text(fit(f.name, nameFont(false), W - 42 - w), 28, y + MID, nameFont(false), INK);
        if (w) text(s, W - 12, y + MID, F_SMALL, on ? WATER : SOFT, lgfx::middle_right);
    }
    scrollBar(TOP, ROWS * STEP, ROWS, n, top);
    c.fillRect(0, TOP + ROWS * STEP, W, 4, PAPER);                       // whole rows only
    if (!n) lines(l.empty, 10, 58);
    c.fillRect(0, 0, W, TOP, SKY);
    c.fillRect(3, 26, W - 6, 13, PAPER); c.drawRect(3, 26, W - 6, 13, DEEP);
    String p = path == "/" ? String("SD card") : "SD card" + path; p.replace("/", " > ");
    c.setFont(F_SMALL); while (c.textWidth(p) > W - 16) p.remove(0, 1);
    text(p, 8, 33, F_SMALL, SOFT);
    header("", 1, glide, bob, battery);
    hintBar(hint, n ? String(l.sel + 1) + "/" + n : String());
}
void paintMenu(const std::vector<const char*>& names, int sel, float t) {       // t = seconds since it opened
    if (orcus) return orcusMenu(names, sel, t);
    int longest = 60; c.setFont(nameFont(true)); for (auto n : names) longest = max<int>(longest, c.textWidth(n));      // as wide as its longest line needs
    const int STEP = bigText ? 24 : 18, WIDE = min(W - 14, longest + 34), MOST = bigText ? 4 : 6, END = barTop();
    float u = min(1.0f, t / 0.14f), in = 1 - (1 - u) * (1 - u) * (1 - u);
    int n = names.size(), rows = min(n, MOST), first = constrain(sel - MOST / 2, 0, n - rows);
    int h = rows * STEP + 8, x = W - 6 - (int)(WIDE * in), y = (END - h) / 2;
    uint16_t* p = screenPixels(); const uint16_t half = WATER >> 1 & 0x7BEF; const int light = (int)(in * 2.99f);          // what is behind steps back
    for (int k = 0; k < light; k++) for (int i = 0; i < W * H; i++) p[i] = stored((stored(p[i]) >> 1 & 0x7BEF) + half);
    c.fillRoundRect(x + 1, y + 2, WIDE + 4, h + 4, 9, DEEP);
    c.fillRoundRect(x - 2, y - 2, WIDE + 4, h + 4, 9, SOFT); c.fillRoundRect(x, y, WIDE, h, 7, SKY);
    for (int i = 0; i < rows; i++) {
        int ry = y + 4 + i * STEP; bool on = first + i == sel;
        if (on) c.fillRoundRect(x + 4, ry, WIDE - 8, STEP, 5, INK);
        text(names[first + i], x + 13, ry + STEP / 2, nameFont(on), on ? SKY : INK);
    }
    if (first) c.fillTriangle(x + WIDE - 14, y + 9, x + WIDE - 8, y + 9, x + WIDE - 11, y + 5, SOFT);          // more above, below
    if (first + rows < n) c.fillTriangle(x + WIDE - 14, y + h - 9, x + WIDE - 8, y + h - 9, x + WIDE - 11, y + h - 5, SOFT);
    hintBar("Enter: do it   esc: close");
}

// The new tab washes in: its picture moves over, a foamy edge in front. The tab names on top stay where they are.
void paintSlide(float u, int dir) {
    if (u >= 1) return;
    const int TOP = orcus ? 0 : 17, END = barTop();                                        // starts behind the water line, which gets drawn again on top
    int off = 120 * (1 - u) * (1 - u);
    if (!off) return;
    uint16_t* p = (uint16_t*)c.getBuffer() + H - END;                                      // each column of the screen is one run in memory
    for (int i = 0; i < W - off; i++) { int to = dir > 0 ? W - 1 - i : i; memcpy(p + to * H, p + (to - dir * off) * H, (END - TOP) * 2); }
    for (int y = TOP; y < END; y++) {
        int edge = off + 7 + (int)(sinf(y * 0.13f + u * 5) * 5 + sinf(y * 0.31f) * 2);
        if (orcus) { edge = off + orcusEdge(y) * 2; c.drawFastHLine(dir > 0 ? 0 : W - edge, y, edge, ABYSS); c.drawFastHLine(dir > 0 ? edge - 5 : W - edge, y, 5, INK); continue; }
        c.drawFastHLine(dir > 0 ? 0 : W - edge, y, edge, DEEP); c.drawFastHLine(dir > 0 ? edge - 3 : W - edge, y, 3, TFT_WHITE);
    }
    if (headWas.tab >= 0 && !orcus) header("", headWas.tab, headWas.glide, headWas.bob, headWas.battery);
}
void paintDive(float t, const String& name, Pic pic) {
    if (orcus) return orcusDive(t, name);
    float u = min(1.0f, t / 0.55f), level = H - (H + 14) * u * u * (3 - 2 * u);
    for (int x = 0; x < W; x++) {
        int y = max(0.0f, level + ripple(x * 0.05f + t * 7) * 6 + ripple(x * 0.12f - t * 9) * 2), d = y + (H - y) * 0.55f + ripple(x * 0.04f - t * 3) * 4;
        c.drawFastVLine(x, y, max(0, d - y), DEEP); c.drawFastVLine(x, d, max(0, H - d), ABYSS); c.drawFastVLine(x, y, 2, TFT_WHITE);
    }
    for (int i = 0; i < 26; i++) {
        int x = (i * 53 + 11) % W + sinf(t * 5 + i) * 4, y = H + 20 - fmodf(t * (120 + i * 17 % 90) + i * 23, H + 40);
        if (y > level + 8) c.drawCircle(x, y, 1 + i % 4, SKY);
    }
    if (t < 0.2f) return;
    float in = min(1.0f, (t - 0.2f) / 0.3f); int y = 50 + (int)(90 * (1 - in) * (1 - in)) + (int)(sinf(t * 6) * 2);
    c.fillRoundRect(W / 2 - 20, y - 20, 40, 40, 9, SKY); tile(W / 2 - 17, y - 17, 34, name, pic);
    text(fit(name, F_BIG, W - 20), W / 2, y + 38, F_BIG, INK, lgfx::middle_center);
}

// Whole rows only, nothing cut off, with the real state of each thing drawn on the right.
static void toggle(bool v, int y, int right, uint16_t fg, uint16_t bg) {          // filled = on, only a line = off: you see it without the colour
    if (v) { c.fillRoundRect(right - 30, y - 7, 30, 15, 7, fg); c.fillCircle(right - 8, y, 5, bg); }
    else { c.drawRoundRect(right - 30, y - 7, 30, 15, 7, fg); c.fillCircle(right - 23, y, 4, fg); }
}
const char* const SETTING[SETTINGS] = {"PC desk", "Wi-Fi", "Brightness", "Look", "Text size", "Motion", "Sound", "Light", "Dim after", "Auto start", "Web page", "Game", "Check-up", "Auto update", "Update", "Help"};
int setupRows() { return bigText ? 3 : 4; }
void settingValue(const SetupView& s, int i, int y, int R, int room, uint16_t fg, uint16_t bg) {          // room: never over the name
    static const char *const LOOK_NAME[LOOKS] = {"light blue", "night", "high contrast", "ORCUS"}, *const HOW[4] = {"still", "fast", "normal", "slow"}, *const LOUD[3] = {"off", "quiet", "loud"}, *const DIM[3] = {"1 minute", "5 minutes", "never"};
    auto say = [&](const String& t, int x) { text(fit(t, infoFont(), room), x, y, infoFont(), fg, lgfx::middle_right); };
    switch (i) {
    case SET_DESK: say(s.desk ? "auto" : "by hand", R); break;
    case SET_WIFI: say(s.wifi, R); break;
    case SET_BRIGHT: for (int k = 0; k < 4; k++) if (k <= s.bright) c.fillRect(R - 54 + k * 14, y + 7 - (k + 1) * 4, 10, (k + 1) * 4, fg); else c.drawRect(R - 54 + k * 14, y + 7 - (k + 1) * 4, 10, (k + 1) * 4, fg); break;
    case SET_LOOK: say(LOOK_NAME[s.look], R); break;
    case SET_TEXT: say(s.big ? "big" : "normal", R); break;
    case SET_MOTION: case SET_SOUND: {                               // dots and a word
        int v = i == SET_MOTION ? s.tween : s.sound, most = i == SET_MOTION ? 3 : 2;
        const char* t = i == SET_MOTION ? HOW[v] : LOUD[v]; say(t, R); c.setFont(infoFont()); int x = R - c.textWidth(t) - 4 - most * 11;
        for (int k = 0; k < most; k++) if (k < v) c.fillRoundRect(x + k * 11, y - 3, 8, 7, 3, fg); else c.drawRoundRect(x + k * 11, y - 3, 8, 7, 3, fg);
        break;
    }
    case SET_LIGHT: for (int k = 0; k < LIGHTS; k++) {
        int x = R - 124 + k * 15;
        if (k == s.color) c.fillCircle(x, y, 7, fg);
        c.fillCircle(x, y, 5, k ? rgb(LIGHT[k].rgb) : (bg));
        if (!k) c.drawLine(x - 3, y + 3, x + 3, y - 3, fg);
        if (!k || k == LIGHTS - 1) c.drawCircle(x, y, 5, SOFT);
    } break;
    case SET_DIM: say(DIM[s.dim], R); break;
    case SET_UPDATE: say(s.update, R); break;
    case SET_AUTO: toggle(s.autoStart, y, R + 1, fg, bg); break;
    case SET_AUTOUP: toggle(s.autoUpdate, y, R + 1, fg, bg); break;
    case SET_GAME: if (s.best) say("best " + String(s.best), R - 18); [[fallthrough]];
    default: text(">", R, y, F_ROW, fg, lgfx::middle_right);
    }
}
void paintSetup(const SetupView& s, int sel, float scroll, float glide, float bob, int battery) {
    moving = false;
    static const char* const HINTS[SETTINGS] = {"Enter: open  Tab: auto or not", "Enter: pick a network", "Enter: brighter", "Enter: other colours", "Enter: big or normal", "Enter: still, fast or slow", "Enter: off, quiet, loud", "Enter: next colour",
                                                "Enter: when it gets darker", "Enter: on / off", "Enter: open for phone or PC", "Enter: play", "Enter: try every part", "Enter: on / off", "Enter: look for a new version", "Enter: open"};
    static const Pic PICS[SETTINGS] = {KEYB, WAVES, SUN, MOON, LETTERS, WIND, SPEAKER, BULB, CLOCK, PLAY, PAGE, PAD, CHECK, FRESH, FRESH, HELP};
    static const uint8_t COLOR[SETTINGS] = {5, 0, 4, 3, 5, 0, 1, 6, 7, 2, 7, 5, 1, 6, 0, 3};
    const int TOP = 25, ROWS = setupRows(), STEP = (barTop() - TOP) / ROWS, R = W - 13;
    const String side = sel == SET_LIGHT ? String(LIGHT[s.color].name) : String(sel + 1) + "/" + (int)SETTINGS;
    if (orcus) return orcusSetup(s, sel, scroll, glide, HINTS[sel], side, battery);
    c.fillScreen(SKY);
    c.fillRoundRect(2, TOP + lroundf((sel - scroll) * STEP), W - 9, STEP - 1, 6, INK);
    for (int i = max(0, (int)scroll); i < min<int>(SETTINGS, (int)scroll + ROWS + 1); i++) {
        int y = TOP + (int)lroundf((i - scroll) * STEP) + STEP / 2; bool on = i == sel;
        uint16_t fg = on ? SKY : INK;
        c.setFont(nameFont(on)); const int room = R - 43 - c.textWidth(SETTING[i]);                  // never over the name
        c.fillRoundRect(6, y - 11, 22, 22, 6, TILE[COLOR[i]]); picture(PICS[i], 17, y, TFT_WHITE, TILE[COLOR[i]]);
        text(SETTING[i], 35, y, nameFont(on), fg);
        settingValue(s, i, y, R, room, fg, on ? INK : SKY);
    }
    scrollBar(TOP, ROWS * STEP, ROWS, SETTINGS, scroll);
    c.fillRect(0, 0, W, TOP - 3, SKY);
    header("", 3, glide, bob, battery);
    hintBar(HINTS[sel], side);
}

int wrapped(const String& s, int x, int y, int w, int lineH, const lgfx::IFont* f, bool draw, int col) {      // says how many lines it needs
    c.setFont(f);
    String line; int a = 0, n = 0;
    auto flush = [&] { if (draw) text(line, x, y, f, col < 0 ? INK : col); y += lineH; line = ""; n++; };
    while (a < (int)s.length()) {
        int b = a; while (b < (int)s.length() && s[b] != ' ' && s[b] != '\n') b++;
        String word = s.substring(a, b);
        if (line.length() && c.textWidth(line + " " + word) > w) flush();
        line += (line.length() ? " " : "") + word;
        if (b < (int)s.length() && s[b] == '\n') flush();
        a = b + 1;
    }
    if (line.length()) flush();
    return n;
}
// The loading picture: the words here, everything that moves in loader.cpp.
uint16_t stored(uint16_t v) { return v >> 8 | v << 8; }                              // the picture keeps the two halves of a colour the other way round
static void loaderOpen() {
    if (!loader) {
        Loader* l = new Loader(); c.fillScreen(TFT_BLACK);                                  // the letters of the dolphin once as dots
        static const uint16_t WHITE4[4] = {TFT_WHITE, TFT_WHITE, TFT_WHITE, TFT_WHITE}; dolphin(DOLPHIN_SMALL, DOLPHIN_SMALL_TONE, DOLPHIN_SMALL_ROWS, 0, 0, WHITE4);
        const uint16_t* p = screenPixels();
        for (int x = 0; x < 108; x++) for (int y = 0; y < 78; y++) if (p[x * H + H - 1 - y]) l->art[x][y >> 5] |= 1u << (y & 31);
        for (int r = 0; r < DOLPHIN_SMALL_ROWS; r++) for (int i = 0; DOLPHIN_SMALL_TONE[r][i]; i++) l->tone[i][r] = max(0, DOLPHIN_SMALL_TONE[r][i] - '0');
        loader = l;
    }
    Loader& l = *loader; l.bottom = barTop(); l.ice = false;
    l.sky = stored(SKY); l.back = stored(WATER); l.deep = stored(DEEP); l.abyss = stored(ABYSS); l.foam = stored(SOFT); l.ink = stored(INK);
    for (int i = 0; i < 4; i++) { l.body[i] = stored(BODY[i]); l.under[i] = stored(UNDER[i]); }
}
static void loaderWords(const String& title, const String& step, const String& detail, int percent, uint16_t col) {
    c.setFont(F_BOLD); bool fits = c.textWidth(plain(title)) <= 226;
    text(fits ? title : fit(title, F_BOLD, 226), 7, 13, F_BOLD, col);
    if (percent >= 0) text(String(percent) + "%", 6, 44, F_DIGITS, col);
    int y = percent < 0 ? 38 : 74, rows = wrapped(step, 7, 0, 130, 17, F_ROW, false, col); wrapped(step, 7, y, 130, 17, F_ROW, true, col);
    if (detail.length() && !(bigText && rows > 1)) text(detail, 8, y + rows * 17 + (bigText ? 1 : 0), infoFont(), col);
}
void paintProgress(const String& title, const String& step, float part, const String& detail, const String& hint, bool solid) {
    static String before; String now = title + "|" + step + "|" + detail + "|" + (int)(part * 100) + (bigText ? "b" : "");
    bool fresh = !loader; loaderOpen(); Loader& l = *loader; int percent = part < 0 ? -1 : (int)(part * 100);
    l.want = part < 0 ? 0.12f : part; moving = false;
    if (orcus) { orcusProgress(title, step, part, detail); before = now; loaderPaint(l, screenPixels(), micros()); return hintBar(hint); }
    if (solid && !l.words) { l.words = (uint8_t*)calloc(W, 17); fresh = true; }              // the chip will stand still: it has to know the words by heart
    if (l.words && (fresh || now != before)) {
        c.fillScreen(TFT_BLACK); loaderWords(title, step, detail, percent, TFT_WHITE);
        const uint16_t* p = screenPixels(); memset(l.words, 0, W * 17);
        for (int x = 0; x < W; x++) for (int y = 0; y < l.bottom; y++) if (p[x * H + H - 1 - y]) l.words[x * 17 + (y >> 3)] |= 1 << (y & 7);
    }
    before = now;
    loaderPaint(l, screenPixels(), micros());
    if (!l.words) loaderWords(title, step, detail, percent, INK);
    hintBar(hint);
}

// The game. The dolphin is the small ASCII one again, every letter as a tiny block, looking to the right.
static void tinyDolphin(int cx, int cy, float tilt, bool edge = false) {      // edge = a light rim, so you see it on dark rows
    if (edge) for (int r = 0; r < DOLPHIN_SMALL_ROWS; r++) for (int i = 0; DOLPHIN_SMALL[r][i]; i++) {
        if (DOLPHIN_SMALL[r][i] == ' ') continue;
        int x = (DOLPHIN_SMALL_COLS / 2 - i) * 3 / 2;
        c.fillRect(cx + x - 2, cy + (r - 7) * 2 - (int)lroundf(x * tilt) - 2, 6, 6, SKY);
    }
    for (int r = 0; r < DOLPHIN_SMALL_ROWS; r++) for (int i = 0; DOLPHIN_SMALL[r][i]; i++) {
        if (DOLPHIN_SMALL[r][i] == ' ') continue;
        int col = DOLPHIN_SMALL_COLS / 2 - i, x = col * 3 / 2;
        c.fillRect(cx + x, cy + (r - 7) * 2 - (int)lroundf(x * tilt), 2, 2, BODY[DOLPHIN_SMALL_TONE[r][i] - '0']);
    }
}
void paintGame(const Game& g, const String& name, int percent, bool ready) {
    static const uint16_t RED = rgb(0xE5484D), FISH = rgb(0xFF9F43);
    const int SEA = 96, B = barTop();
    moving = false;
    float t = g.time;
    c.fillRect(0, 14, W, SEA - 14, SKY);
    for (int i = 0; i < 3; i++) {                                                          // clouds, far away
        int x = 270 - (int)fmodf(t * 14 + i * 105, 310);
        c.fillRoundRect(x, 34 + i * 13 % 22, 34, 7, 3, WATER); c.fillRoundRect(x + 8, 30 + i * 13 % 22, 16, 9, 4, WATER);
    }
    c.fillRect(0, SEA, W, B - SEA, DEEP);
    float tilt = g.up > 0 ? constrain(g.rise / 330, -0.55f, 0.55f) : sinf(t * 5) * 0.06f;
    int dy = SEA - 1 - (int)g.up + (g.up > 0 ? 0 : (int)(sinf(t * 5) * 1.5f));
    tinyDolphin(Game::DOLPHIN_X, dy, tilt);
    for (auto& o : g.things) {
        int x = o.x, y = SEA - (int)o.up;
        if (o.kind == 1) {                                                                 // buoy
            y += (int)(sinf(t * 3 + o.x * 0.02f) * 1.5f);
            c.fillTriangle(x - 7, y + 3, x + 7, y + 3, x, y - 17, RED); c.fillRect(x - 4, y - 7, 9, 3, TFT_WHITE);
            c.fillCircle(x, y - 17, 2, INK); c.fillRoundRect(x - 9, y + 1, 19, 6, 2, INK);
        } else if (o.kind == 2) {
            c.fillEllipse(x, y, 6, 3, FISH); c.fillTriangle(x + 5, y, x + 10, y - 4, x + 10, y + 4, FISH); c.fillRect(x - 4, y - 1, 2, 2, INK);
        }
    }
    for (int x = 0; x < W; x++) {                                                          // waves in front
        int y = SEA + 5 + ripple((x + t * g.speed()) * 0.07f) * 2;
        c.drawFastVLine(x, y, B - y, DEEP); c.drawFastVLine(x, y, 2, SOFT);
    }
    c.fillRect(0, 0, W, 14, INK);                                                          // the download
    if (!ready && percent > 0) c.fillRect(0, 12, W * percent / 100, 2, DEEP);
    text(ready ? String("Finished!  esc: go on") : percent < 0 ? "Best: " + String(g.best) : fit(name, F_SMALL, 130) + "  " + percent + "%", 5, 6, F_SMALL, SKY);
    text(String(g.score), W - 5, 6, F_SMALL, SKY, lgfx::middle_right);
    if (g.over) {
        c.fillRoundRect(44, 30, 152, 46, 6, INK);
        text(g.score && g.score >= g.best ? "New record: " + String(g.score) : String(g.score) + " points", W / 2, 45, F_BOLD, SKY, lgfx::middle_center);
        text("Best: " + String(g.best), W / 2, 64, F_SMALL, DEEP, lgfx::middle_center);
    } else if (t < 3) text("Jump over the buoys, catch the fish", W / 2, 24, F_SMALL, SOFT, lgfx::middle_center);
    hintBar(g.over ? "Enter: again   esc: back" : "Enter: jump   esc: back");
}

// Setup > Charging test: the voltage of the last minutes. Light blue = we think it charges, lines = Enter was pressed.
void paintPower(const uint16_t* log, uint32_t count, int mv, int battery, bool charging, bool pc, const String& hint) {
    constexpr int TOP = 54, B = H - 18, N = W - 8;
    moving = false;
    c.fillScreen(SKY);
    text(String(mv) + " mV", 7, 14, F_BOLD, INK);
    text(battery < 0 ? String("full / off") : String(battery) + "%", W - 7, 14, F_ROW, INK, lgfx::middle_right);
    text(battery < 0 ? "Full, or the switch is off" : !charging ? "Not charging" : pc ? "Charging, PC cable" : "Charging, wall charger", 7, 37, F_ROW, charging ? SOFT : INK);
    int n = min<uint32_t>(count, N), low = 9999, high = 0;
    for (int i = 0; i < n; i++) { int v = log[(count - n + i) % MV_LOG] & MV_VALUE; low = min(low, v); high = max(high, v); }
    if (high - low < 60) { low = (low + high) / 2 - 30; high = low + 60; }
    for (int i = 0; n && i < n; i++) {
        uint16_t v = log[(count - n + i) % MV_LOG];
        int y = B - ((v & MV_VALUE) - low) * (B - TOP) / (high - low);
        if (v & MV_CHARGING) c.drawFastVLine(4 + i, y, B + 3 - y, WATER);
        if (v & MV_MARK) c.drawFastVLine(4 + i, TOP, B + 3 - TOP, SOFT);
        c.fillRect(4 + i, y, 1, 2, INK);
    }
    hintBar(hint);
}

// While it charges: the whole screen is the battery. The water stands as high as the charge, the dolphin jumps through it.
void paintCharging(int battery, float t) {
    moving = false;
    if (orcus) return orcusCharging(battery, t);
    float in = min(1.0f, t / 1.4f); in = 1 - (1 - in) * (1 - in) * (1 - in);              // the water flows in at the start
    float level = H - 4 - in * battery / 100.0f * (H - 26);
    auto wave = [&](int x) { return level + ripple(x * 0.05f + t * 2.1f) * 2.5f + ripple(x * 0.11f - t * 3.3f) * 1.3f - swell(x, 60); };
    // One round takes 8 seconds: swim from right to left, two jumps
    constexpr float ROUND = 8, TURN = 12.566f;
    float u = fmodf(t, ROUND) / ROUND;
    int dx = W + 8 - (int)(u * (W + 124)), dy = (int)(level - 25 - 38 * sinf(u * TURN) - swell(dx + 54, 60));
    float tilt = 1.1f * cosf(u * TURN);
    static int16_t top[W];

    c.fillScreen(SKY);
    dolphin(DOLPHIN_SMALL, DOLPHIN_SMALL_TONE, DOLPHIN_SMALL_ROWS, dx, dy, BODY, tilt);
    for (int x = 0; x < W; x++) {
        int y = constrain(wave(x), 0.0f, (float)H), d = y + (H - y) * 0.45f + ripple(x * 0.04f - t) * 3;
        top[x] = y;
        c.drawFastVLine(x, y, max(0, d - y), DEEP); c.drawFastVLine(x, d, max(0, H - d), ABYSS);
        c.drawFastVLine(x, y, 2, SOFT);
    }
    dolphin(DOLPHIN_SMALL, DOLPHIN_SMALL_TONE, DOLPHIN_SMALL_ROWS, dx, dy, UNDER, tilt, top);      // the part under water
    for (int i = 0; i < 16; i++) {                                                        // bubbles
        float speed = 16 + i * 7 % 13, way = H + 10 - level;
        float y = H + 5 - fmodf(t * speed + i * 37, way);
        int x = (i * 61 + 17) % W + sinf(t * 2 + i) * 3;
        if (y > wave(constrain(x, 0, W - 1)) + 4) c.drawCircle(x, (int)y, 1 + i % 3, SKY);
    }
    for (int k = 1; k < 4; k++) {                                                         // splash where it goes in or out
        float age = (u - k * 0.25f) * ROUND; if (age < 0 || age > 0.8f) continue;
        float x0 = W + 8 - k * 0.25f * (W + 124) + 50;
        static int last = 0; if (last != k) { last = k; water.push(x0, 9); }              // and it makes real waves
        for (int i = 0; i < 12; i++) {
            float x = x0 + (i - 5.5f) * (4 + age * 13), y = level - (48 + i * 29 % 34) * age + 95 * age * age;
            if (y < level + 2) { c.fillCircle((int)x, (int)y, 1 + i % 2, DEEP); c.drawCircle((int)x, (int)y, 1 + i % 2, SOFT); }
        }
    }
    String n = String((int)lroundf(battery * in)) + "%";
    c.setFont(F_DIGITS); int w = c.textWidth(n);
    for (int ox = -2; ox <= 2; ox++) for (int oy = -2; oy <= 2; oy++) if (abs(ox) == 2 || abs(oy) == 2) text(n, W / 2 + ox, 58 + oy, F_DIGITS, SKY, lgfx::middle_center);
    text(n, W / 2, 58, F_DIGITS, INK, lgfx::middle_center);
    int bx = W / 2 + w / 2 + 8;                                                           // lightning
    c.fillTriangle(bx + 9, 40, bx, 60, bx + 8, 60, INK); c.fillTriangle(bx + 5, 76, bx + 14, 55, bx + 6, 55, INK);
    text("Any key: back", W / 2, H - 9, F_SMALL, INK, lgfx::middle_center);
}

static void pool(int rest, float most) {                                                   // quiet water at the bottom
    c.fillScreen(WATER);
    for (int x = 0; x < W; x++) { int y = rest - swell(x, most) + ripple(x * 0.05f) * 1.5f; c.drawFastVLine(x, y, H - y, DEEP); }
}
// Shake it, or finish a download: the dolphin jumps across whatever is on the screen. leapT = seconds, below 0 = no jump
void paintLeap() {
    if (leapT < 0) return;
    if (orcus) return orcusLeap(leapT);
    constexpr float LONG = 1.0f; const int SEA = barTop();
    float u = leapT / LONG;
    c.setClipRect(0, 0, W, SEA);
    if (u < 1) tinyDolphin(40 + (int)(u * 160), SEA + 14 - (int)(96 * 4 * u * (1 - u)), 0.95f * (1 - 2 * u), true);
    for (int k = 0; k < 2; k++) {
        float age = leapT - (k ? 0.93f : 0.04f); if (age < 0 || age > 0.75f) continue;
        for (int i = 0; i < 14; i++) {
            float x = (k ? 194 : 46) + (i - 6.5f) * (3 + age * 14), y = SEA - (50 + i * 29 % 46) * age + 110 * age * age;
            c.fillCircle((int)x, (int)y, 1 + i % 3, DEEP); c.drawCircle((int)x, (int)y, 1 + i % 3, SOFT);
        }
    }
    c.clearClipRect();
}
void paintMessage(const String& title, const String& msg, const String& hint) {
    const uint16_t dark = rgb(0x03080A);
    if (orcus) orcusPaper(title); else { pool(98, 12); dolphin(DOLPHIN_SMALL, DOLPHIN_SMALL_TONE, DOLPHIN_SMALL_ROWS, W - 112, 48 - (int)swell(W - 60, 12), GHOST); text(fit(title, F_BIG, 226), 7, 17, F_BIG, INK); }
    if (orcus) { bool big = bigText && wrapped(msg, 0, 0, 208, 22, F_BIG, false) <= 2; wrapped(msg, 15, 47, 208, big ? 22 : bigText ? 16 : 18, big ? (const lgfx::IFont*)F_BIG : F_ROW, true, dark); }
    else if (bigText && wrapped(msg, 8, 46, 226, 24, F_BIG, false) <= 3) wrapped(msg, 8, 46, 226, 24, F_BIG); else wrapped(msg, 8, 42, 226, 19, F_ROW);
    hintBar(hint);
}
void paintInput(const String& label, const String& value, const String& hint, bool capital) {
    if (orcus) orcusPaper(label, capital ? 178 : 206); else { pool(98, 12); text(fit(label, F_BOLD, capital ? 190 : 226), 7, 16, F_BOLD, INK); }
    if (capital) { c.fillRoundRect(W - 37, 6, 31, 20, 5, INK); text("Aa", W - 21, 17, F_BOLD, SKY, lgfx::middle_center); }
    const int box = orcus ? 48 : 40, in = orcus ? 13 : 6; c.fillRect(in, box, W - 2 * in, 34, SKY); c.drawFastHLine(in, box + 34, W - 2 * in, INK);
    c.setFont(F_BIG);
    String s = value; while (c.textWidth(s) > 216 - 2 * in) s.remove(0, 1);      // long text: show the end you are typing
    text(s, in + 5, box + 17, F_BIG, INK);
    c.setFont(F_BIG); int x = in + 7 + c.textWidth(s);
    c.fillRect(x, box + 5, 2, 24, SOFT);
    hintBar(hint);
}

// One page of a text file. The fonts only know plain letters, so umlauts get spelled out.
int paintReader(const String& name, const String& s, uint32_t start, uint32_t size) {
    const lgfx::IFont* f = bigText ? (const lgfx::IFont*)F_BIG : F_ROW;
    const int LINE = bigText ? 23 : 17, ROWS = (barTop() - 17) / LINE, WIDE = W - 14;
    c.fillScreen(PAPER); c.fillRect(0, 0, W, 14, SKY); c.drawFastHLine(0, 14, W, DEEP);
    text(fit(name, F_SMALL, W - 12), 6, 7, F_SMALL, SOFT);
    const char* p = s.c_str(); int n = s.length(), at = 0;
    c.setFont(f);
    for (int row = 0; row < ROWS && at < n; row++) {
        String line; int w = 0, cut = -1, next = 0;                      // cut, next: the last space, here and in the text
        for (;;) {
            if (at >= n) break;
            if (p[at] == '\n') { at++; break; }
            char one[4] = {0, 0, 0, 0}; int used = 1;
            if ((uint8_t)p[at] >= 128) used = min(n - at, plain(p + at, one));
            else if (p[at] == '\t') strcpy(one, "  ");
            else if (p[at] >= ' ') one[0] = p[at];
            int more = one[0] ? c.textWidth(one) : 0;
            if (w + more > WIDE && line.length()) {
                if (p[at] == ' ') at++;
                else if (cut > 0) { line.remove(cut); at = next; }
                break;
            }
            if (one[0] == ' ') { cut = line.length(); next = at + used; }
            line += one; w += more; at += used;
        }
        text(line, 7, 17 + row * LINE + LINE / 2, f, INK);
    }
    bool end = start + at >= size;
    hintBar(!end ? "Down: next page  Up: back  esc" : start ? "The end   Up: back   esc" : "The end   esc: close", String(end ? 100 : (int)((uint64_t)(start + at) * 100 / size)) + "%");
    return at;
}

// The QR code opens the page with the code already filled in.
void paintWeb(const String& address, const String& code, const String& status, const String& hint) {
    constexpr int SIDE = 25 * 4;                                    // 25 x 25 squares, 4 pixels each
    c.fillScreen(WATER);
    c.fillRect(W - SIDE - 20, 0, SIDE + 20, barTop(), TFT_WHITE);
    c.qrcode("http://" + address + "/#" + code, W - SIDE - 10, (barTop() - SIDE) / 2, SIDE, 2);
    text("Scan or type", 7, 13, F_ROW, INK);
    text(address, 7, 34, F_SMALL, INK);
    text("Code", 7, 57, F_ROW, INK);
    text(code, 6, 82, F_HUGE, INK);
    text(status, 7, bigText ? 105 : 110, F_SMALL, SOFT);
    hintBar(hint);
}
