#include "loader.h"
#include "water.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

constexpr int W = 240, H = 135;
float SINE[256];
Loader* loader = nullptr;
OrcaSlice orcaSlice[ORCA];

#define FAST inline __attribute__((always_inline))
static FAST int limit(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
// The picture is stored in columns, from the bottom up. p points at the top dot of a column.
static FAST uint16_t* column(uint16_t* picture, int x) { return picture + x * H + H - 1; }
#define SLOT __attribute__((noinline)) IRAM_ATTR            // small ones that are used a lot: once in RAM is enough, RAM is precious
static void SLOT fill(uint16_t* p, int a, int b, uint16_t col) { for (uint16_t *q = p - a, *e = p - b; q > e; q--) *q = col; }
static void SLOT block(uint16_t* picture, int x, int y, int size, int bottom, uint16_t col) {
    for (int i = limit(x, 0, W); i < limit(x + size, 0, W); i++) fill(column(picture, i), limit(y, 0, bottom), limit(y + size, 0, bottom), col);
}
static FAST float soften(float v, float most) {          // never more than `most`, without a corner
    if (v > 3 * most) return most; if (v < -3 * most) return -most;
    float q = v * v, m = most * most; return v * (27 * m + q) / (27 * m + 9 * q);
}

// ---------- light blue: the sea rises with the progress, the dolphin jumps in it ----------

static void IRAM_ATTR paintSea(Loader& l, uint16_t* picture) {
    const int B = l.bottom; const float t = l.t, sea = B - 13 - l.shown * (B - 43);
    constexpr float ROUND = 4.6f, AIR = 1.2f; constexpr int MID = 184;
    auto surface = [&](int x) __attribute__((always_inline)) { return sea + ripple(x * 0.05f + t * 2.3f) * 3.6f + ripple(x * 0.12f - t * 3.6f) * 1.4f - soften(water.at(x), 16); };
    for (int x = 0; x < W; x++) {
        int y = limit((int)surface(x), 0, B), far = limit((int)(sea - 5 + ripple(x * 0.036f - t * 1.5f) * 4), 0, y);
        int low = limit((int)(y + (B - y) * 0.5f + ripple(x * 0.04f - t * 1.2f) * 4), y, B);
        uint16_t* p = column(picture, x); l.top[x] = y;
        fill(p, 0, far, l.sky); fill(p, far, y, l.back); fill(p, y, low, l.deep); fill(p, low, B, l.abyss);
        fill(p, y, limit(y + 2, 0, B), x > 134 || (x > 118 && x & 1) ? l.foam : l.back);     // no dark line through the words
    }
    for (int i = 0; i < 14; i++) {                       // bubbles
        int way = B - (int)sea + 6, x = (i * 53 + 17) % W + (int)(ripple(t * 2 + i) * 3), y = B + 4 - ((int)(t * (15 + i * 7 % 17)) + i * 29) % way;
        if (x >= 0 && x < W && y > l.top[x] + 4) block(picture, x, y, 1 + i % 3, B, l.back);
    }
    int k = (int)(t * (1 / ROUND)); float u = t - k * ROUND, p = u * (1 / AIR);
    float rest = surface(MID) - 47, room = (rest - 4) * (1 / 26.0f); if (room > 1) room = 1; if (room < 0) room = 0;     // high water: it stays under it and swims
    float y = rest < 4 ? 4 : rest, tilt = 0.10f * ripple(t * 2.3f + 1) + (1 - room) * 0.25f * ripple(t * 1.7f), dx = 0;
    y += 3 * ripple(t * 2.1f) + (1 - room) * 6 * ripple(t * 1.3f);
    const float high = rest + 6 < 46 ? rest + 6 : 46;
    if (p < 1) { y -= room * high * 4 * p * (1 - p); tilt += room * 0.95f * (1 - 2 * p); dx = -room * 14 * p; }
    else { float d = u - AIR; if (d < 1.1f) { y += room * 15 * ripple(d * 2.856f); tilt -= room * 0.5f * (1 - d * 0.909f); } dx = d < 2.5f ? -room * 14 * (1 - d * 0.4f) : 0; }
    if (room > 0.3f && l.round != k * 2 + (p >= 1)) { l.round = k * 2 + (p >= 1); water.push(MID + dx, p >= 1 ? 13 : 6); }  // it makes real waves
    for (int i = 0; i < 108; i++) {
        int x = 131 + (int)dx + i; if (x < 0 || x >= W) continue;
        int up = (int)(y + (i / 4 - 13) * tilt); uint16_t* q = column(picture, x);
        for (int r = 0; r < 78; r++) if (l.art[i][r >> 5] >> (r & 31) & 1) {
            int yy = up + r; if (yy < 0 || yy >= B) continue;
            q[-yy] = (yy >= l.top[x] ? l.under : l.body)[l.tone[i >> 2][r / 6]];
        }
    }
    if (room > 0.3f) for (int s = 0; s < 2; s++) {       // drops where it leaves the water and where it comes back
        float age = u - (s ? AIR : 0.05f); if (age < 0 || age > 0.8f) continue;
        for (int i = 0; i < 14; i++) block(picture, MID - (s ? 14 : 0) + (int)((i - 6.5f) * (4 + age * 15)), (int)(sea - (52 + i * 29 % 38) * age + 105 * age * age), 2 + i % 2, B, l.foam);
    }
    if (l.words) for (int x = 0; x < W; x++) {
        const uint8_t* b = l.words + x * 17; uint16_t* q = column(picture, x);
        for (int i = 0; i < 16; i++) if (int v = b[i]) for (int k = 0; k < 8; k++) if (v >> k & 1 && i * 8 + k < B) q[-(i * 8 + k)] = l.ink;
    }
}

// ---------- ORCUS: from above ----------

void orcaMake() {
    if (orcaSlice[60].half) return;
    auto line = [](float x, float x0, float y0, float x1, float y1) { return y0 + (y1 - y0) * (x - x0) / (x1 - x0); };
    for (int i = 0; i < ORCA; i++) {
        OrcaSlice& s = orcaSlice[i]; s = {};
        float half = i < 14 ? 2 : i < 62 ? 2 + 11.5f * powf(sinf((i - 14) / 48.0f * 1.5708f), 1.25f) : 13.5f * sqrtf(fmaxf(0, 1 - powf((i - 62) / 34.0f, 2.6f)));
        s.half = (uint8_t)(half + 0.5f);
        if (i < 12) { s.finFrom = 0; s.finTo = i < 4 ? line(i, 0, 17, 4, 15) : line(i, 4, 15, 12, 2); if (i < 5) s.finFrom = line(i, 0, 13, 5, 1); if (i < 5) s.half = 0; }      // the tail
        if (i >= 50 && i <= 74) { s.finTo = line(i, 50, 27, 74, half - 1); s.finFrom = i < 60 ? line(i, 50, 25, 60, half - 1) : half - 1; }                                    // the side fins, swept back
        if (i >= 73 && i <= 87) { float e = 2.6f * sqrtf(fmaxf(0, 1 - powf((i - 80) / 7.5f, 2))); s.eyeFrom = 7.4f - e; s.eyeTo = 7.4f + e + 0.5f; if (s.eyeTo > s.half) s.eyeTo = s.half; }
        if (i >= 30 && i <= 43) s.saddle = i < 36 ? line(i, 30, 5, 36, 6) : line(i, 36, 6, 43, 1);
    }
}
struct Span { uint16_t* p; int mid, bottom, from, to; };           // from..to = covered by ice
static void SLOT span(const Span& s, int a, int b, uint16_t col) {   // both sides of the spine
    for (int side = 0; side < 2; side++) {
        int from = limit(side ? s.mid - b : s.mid + a, 0, s.bottom), to = limit(side ? s.mid - a + 1 : s.mid + b + 1, 0, s.bottom);
        for (int v = from; v < to; v++) if (v < s.from || v >= s.to) s.p[-v] = col;
    }
}
void IRAM_ATTR orcaPaint(uint16_t* picture, float x, float y, int dir, float size, float beat, const OrcaInk& ink, int bottom, const uint8_t* skipFrom, const uint8_t* skipTo) {
    const int n = (int)(ORCA * size); const float step = 1 / size, flap = 0.82f + 0.18f * ripple(beat);
    for (int k = 0; k < n; k++) {
        int sx = (int)x + (dir > 0 ? k : -k); if (sx < 0 || sx >= W) continue;
        int i = (int)(k * step); if (i >= ORCA) break;
        const OrcaSlice& s = orcaSlice[i]; uint16_t* p = column(picture, sx);
        float bend = (1 - i * (1.0f / ORCA)); int mid = (int)(y + 3.5f * size * bend * bend * ripple(beat - 1.2f + i * 0.02f));
        const Span o = {p, mid, bottom, skipFrom ? skipFrom[sx] : bottom, skipFrom ? skipTo[sx] : bottom};
        float f = i < 12 ? size * flap : size;
        if (s.finTo) span(o, (int)(s.finFrom * f), (int)(s.finTo * f), ink.body);
        if (s.half) span(o, 0, (int)(s.half * size), ink.body);
        if (s.saddle) span(o, (int)(1.5f * size), (int)(s.saddle * size), ink.grey);
        if (s.eyeTo) span(o, (int)(s.eyeFrom * size), (int)(s.eyeTo * size), ink.white);
        if (i > 42 && i < 58) span(o, 0, 0, ink.grey);                                          // the big fin on its back
    }
}
static void SLOT floating(Loader& l, uint16_t* picture, int x, int y, int len, uint16_t col) {
    if (y >= 0 && y < l.bottom) for (int q = limit(x, 0, W), e = limit(x + len, 0, W); q < e; q++) if (y < l.from[q] || y >= l.to[q]) column(picture, q)[-y] = col;
}
static void IRAM_ATTR paintIce(Loader& l, uint16_t* picture) {
    const int B = l.bottom; const float t = l.t;
    for (int x = 0; x < W; x++) { uint16_t* p = column(picture, x); fill(p, 0, limit(l.from[x], 0, B), l.sky); fill(p, limit(l.to[x], 0, B), B, l.sky); }
    auto dash = [&](int x, int y, int len, uint16_t col) __attribute__((always_inline)) { floating(l, picture, x, y, len, col); };
    for (int i = 0; i < 18; i++) dash(((i * 67 + (int)(t * (9 + i * 5 % 13))) % 280) - 30, (i * 43 + 5) % B + (int)(ripple(t + i) * 2), 9 + i * 7 % 17, l.back);          // the sea runs along
    const OrcaInk ink = {l.body[3], l.body[0], l.body[1]};
    constexpr float ROUND = 5.2f; int k = (int)(t * (1 / ROUND)); float u = (t - k * ROUND) * (1 / ROUND);
    // Round and round: to the right below the floe, back to the left above it. The young one follows.
    for (int who = 0; who < 2; who++) {
        float v = u - who * 0.17f; if (v < 0) { if (!k) continue; v += 1; }
        bool right = v < 0.5f; float size = who ? 0.55f : 1, way = (right ? v : v - 0.5f) * 2;
        float x = right ? -100 + way * 440 : 340 - way * 440, y = right ? B - 13 : 13;
        if (who) y += right ? 4 : -4;
        for (int w = 0; w < 5; w++) dash((int)x - (right ? 8 + w * 11 : -8 - w * 11) - 4, (int)y + (w & 1 ? 5 + w : -5 - w), 7, l.foam);                                   // its wake
        orcaPaint(picture, x, y, right ? 1 : -1, size, t * 7 + who * 2, ink, B, l.from, l.to);
    }
}
void IRAM_ATTR loaderPaint(Loader& l, uint16_t* picture, uint32_t now) {
    float dt = l.at ? (now - l.at) * 1e-6f : 0; l.at = now; if (dt > 0.6f) dt = 0.6f;
    l.t += dt; float f = dt * 5; l.shown += (l.want - l.shown) * (f > 1 ? 1 : f);
    water.step(dt);
    if (l.ice) paintIce(l, picture); else paintSea(l, picture);
}

#ifdef ARDUINO
#include "screen.h"
#include <esp_flash.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <freertos/semphr.h>
#include <soc/gpio_struct.h>
#include <soc/spi_struct.h>

static SemaphoreHandle_t gate = nullptr;
Hold::Hold() { if (gate) xSemaphoreTake(gate, portMAX_DELAY); }
Hold::~Hold() { if (gate) xSemaphoreGive(gate); }
void loaderEnd() { if (loader) { Hold h; free(loader->words); delete loader; loader = nullptr; } }

// Sends the picture by hand, 64 bytes at a time. The display still knows its window from the last screenPush().
static void IRAM_ATTR sendByHand(const uint16_t* picture) {
    spi_dev_t& s = GPSPI3; constexpr uint32_t DC = 1 << (34 - 32);
    while (s.cmd.usr) {}
    s.dma_conf.val = 0;
    s.ms_dlen.ms_data_bitlen = 7; s.data_buf[0] = 0x2C; GPIO.out1_w1tc.val = DC;            // "here comes a picture"
    s.cmd.update = 1; while (s.cmd.update) {}
    s.cmd.usr = 1; while (s.cmd.usr) {}
    GPIO.out1_w1ts.val = DC;
    const uint32_t* p = (const uint32_t*)picture;
    for (int left = W * H / 2; left > 0; left -= 16) {
        int n = left < 16 ? left : 16;
        for (int i = 0; i < n; i++) s.data_buf[i] = *p++;
        s.ms_dlen.ms_data_bitlen = n * 32 - 1;
        s.cmd.update = 1; while (s.cmd.update) {}
        s.cmd.usr = 1; while (s.cmd.usr) {}
    }
}
static esp_flash_os_functions_t busyWork;                // like the normal ones, but waiting means painting
static esp_err_t (*justWait)(void*, uint32_t);
static uint16_t* canvas = nullptr;
static uint32_t byHand = 0, longest = 0, seen = 0;
void IRAM_ATTR loaderSeen(uint32_t now) { if (seen && now - seen > longest) longest = now - seen; seen = now; }
static esp_err_t IRAM_ATTR paintInstead(void* arg, uint32_t us) {
    // The first number with a point makes the chip hand over its float unit, and that needs a table from flash: it would
    // crash right here. So loaderErase() asks for the unit first, and if somebody got in between there is no picture this time.
    uint32_t mine; asm volatile("rsr.cpenable %0" : "=a"(mine)); if (!(mine & 1)) return justWait(arg, us);
    uint32_t now = (uint32_t)esp_timer_get_time();
    if (!loader || !loader->at || now - loader->at < 33000) return justWait(arg, us);
    UBaseType_t before = portSET_INTERRUPT_MASK_FROM_ISR();                  // and nobody gets in between now
    loaderPaint(*loader, canvas, now); sendByHand(canvas); byHand++; loaderSeen(now);
    portCLEAR_INTERRUPT_MASK_FROM_ISR(before);
    return ESP_OK;
}
void loaderStats(uint32_t& pictures, uint32_t& gap) { pictures = byHand; gap = longest / 1000; byHand = longest = seen = 0; }
bool loaderErase(uint32_t at, uint32_t size) {
    Hold h; esp_flash_t* chip = esp_flash_default_chip; const esp_flash_os_functions_t* normal = chip->os_func;
    if (loader) { busyWork = *normal; justWait = normal->delay_us; busyWork.delay_us = paintInstead; canvas = screenPixels(); chip->os_func = &busyWork; }
    static volatile float touch = 1; touch = touch * 1.01f + 0.1f; if (touch > 9) touch = 1;       // now the float unit is ours
    esp_err_t e = esp_flash_erase_region(chip, at, size);
    chip->os_func = normal;
    return e == ESP_OK;
}
void loaderBegin() { gate = xSemaphoreCreateMutex(); for (int i = 0; i < 256; i++) SINE[i] = sinf(i * 6.2831853f / 256); }
#else
Hold::Hold() {} Hold::~Hold() {}
void loaderEnd() { if (loader) { free(loader->words); delete loader; loader = nullptr; } }
void loaderBegin() { for (int i = 0; i < 256; i++) SINE[i] = sinf(i * 6.2831853f / 256); }
#endif
