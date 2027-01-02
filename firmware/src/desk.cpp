#include "desk.h"
#include "paint.h"

// Our own clock, for when the PC sleeps or the cable is out.
void paintDeskClock(uint32_t now, bool twelve) {
    c.fillScreen(SKY);
    for (int x = 0; x < W; x++) {
        const int y = 108 + lroundf(3 * sinf(x * 0.045f) + 2 * sinf(x * 0.021f + 1));
        c.drawFastVLine(x, y, H - y, WATER); c.drawFastVLine(x, y + 12, H - y - 12, DEEP);
    }
    if (!now) {
        text("Waiting for the PC", W / 2, 42, F_BOLD, INK, lgfx::middle_center);
        text("Start Dolphfine Desk there", W / 2, 66, F_SMALL, SOFT, lgfx::middle_center);
        return text("Any key: back", W / 2, 84, F_SMALL, SOFT, lgfx::middle_center);
    }
    // Day and month by hand: the C library would bring 5 KB along. Years start in March, so the leap day comes last
    static const char* const DAY[7] = {"Thursday", "Friday", "Saturday", "Sunday", "Monday", "Tuesday", "Wednesday"};
    const uint32_t days = now / 86400, left = (days + 719468) % 146097, year = (left - left / 1460 + left / 36524 - left / 146096) / 365;
    const uint32_t inYear = left - (365 * year + year / 4 - year / 100), five = (5 * inYear + 2) / 153;
    char h[4], m[4], day[24]; const unsigned hour = now / 3600 % 24; snprintf(h, 4, twelve ? "%u" : "%02u", twelve ? (hour + 11) % 12 + 1 : hour); snprintf(m, 4, "%02u", (unsigned)(now / 60 % 60));
    snprintf(day, sizeof day, "%s, %u.%u.", DAY[days % 7], (unsigned)(inYear - (153 * five + 2) / 5 + 1), (unsigned)(five < 10 ? five + 3 : five - 9));
    c.setFont(F_DIGITS); const int mid = W / 2 + (c.textWidth(h) - c.textWidth(m)) / 2;                        // 9:46 sits in the middle too
    text(h, mid - 10, 42, F_DIGITS, INK, lgfx::middle_right); text(m, mid + 10, 42, F_DIGITS, INK, lgfx::middle_left);
    c.fillCircle(mid, 32, 4, INK); c.fillCircle(mid, 52, 4, INK);
    text(day, W / 2, 88, F_ROW, SOFT, lgfx::middle_center);
}

#ifdef ARDUINO
#include "keys.h"
#include "sound.h"
#include <hal/usb_serial_jtag_ll.h>
#include <miniz.h>

Desk desk;
constexpr uint32_t PICTURE = W * H * 2, MOST = 80000;     // bytes of a picture, and of the biggest packet we believe in
constexpr uint32_t LOST_MS = 5000;

// ---------- bytes from the PC ----------
// The Arduino driver throws bytes away when its buffer is full. So we switch off its interrupt and empty the 64 bytes
// in the USB chip ourselves. While they are full the chip tells the PC to wait.
static uint8_t in[64]; static uint32_t inAt = 0, inEnd = 0;
static uint32_t owed = 0, owedAt = 0;                     // the rest of a packet that stopped in the middle, it must never count as keys
static uint32_t deafAt = 0;                               // nonsense came in: hear nothing until the line is quiet

void usbBegin() {
    portDISABLE_INTERRUPTS(); usb_serial_jtag_ll_disable_intr_mask(USB_SERIAL_JTAG_INTR_SERIAL_OUT_RECV_PKT); portENABLE_INTERRUPTS();
    Serial.setRxBufferSize(1);                            // not used any more
}
static bool fill() {
    if (inAt < inEnd) return true;
    inAt = 0; inEnd = usb_serial_jtag_ll_read_rxfifo(in, sizeof in);
    return inEnd;
}
bool usbHas() {
    if (owed && millis() - owedAt > 5000) owed = 0;
    while (owed && fill()) { uint32_t n = min(owed, inEnd - inAt); inAt += n; owed -= n; owedAt = millis(); }
    if (deafAt) {
        while (fill()) { inAt = inEnd; deafAt = millis() | 1; }
        if ((int32_t)(millis() - deafAt) < 300) return false;
        deafAt = 0;
    }
    return !owed && fill();
}
int usbRead() { return usbHas() ? in[inAt++] : -1; }

static uint32_t left = 0;                                 // what this packet still has
static uint32_t take(uint8_t* to, uint32_t most) {        // 0 = the end, or the PC stopped talking
    most = min(most, left); uint32_t n = 0, from = micros();
    while (n < most) {
        if (fill()) { uint32_t k = min(most - n, inEnd - inAt); memcpy(to + n, in + inAt, k); inAt += k; n += k; from = micros(); continue; }
        uint32_t quiet = micros() - from;
        if (quiet > 600000) { left -= n; owed = left; owedAt = millis(); left = 0; return 0; }
        if (quiet > 300) delay(1);
    }
    left -= n; return n;
}
static void skipRest() { uint8_t b[64]; while (left && take(b, sizeof b)) {} }

// ---------- words to the PC ----------

static bool heard = false;                                // does a program on the PC read us?
static void listening() {
    static uint32_t at = 0, yes = 0;
    if (millis() - at < 50) return;
    at = millis(); if (Serial) yes = millis();
    heard = yes && millis() - yes < 1500;                 // the driver says no for a moment now and then, that must not cost a word
}
// Never waits for a PC that does not read: then the word is gone. `wait` = a moment of patience for the important ones
static void tell(const char* s, int wait = 0) {
    if (!heard) return;
    const int n = strlen(s);
    while (Serial.availableForWrite() < n) { if (wait-- <= 0) return; delay(1); }
    Serial.write((const uint8_t*)s, n);
}
void deskHello(const char* version) {
    static uint32_t at = 0; listening();
    if (millis() - at < 1000) return;
    at = millis(); char b[24]; snprintf(b, sizeof b, "DESK? 1 %s\n", version); tell(b);
}

// ---------- packets ----------

static tinfl_decompressor* unpacker = nullptr;            // 11 KB, only while Desk is open. The code for it is in the chip's ROM
static uint32_t brokenAt = 0;                             // when we said so
static bool broken = false;                               // the picture in memory is not what the PC thinks
static uint32_t seen = 0, clockAt = 0, clockMs = 0; static bool clock12 = false;
static uint32_t word(const uint8_t* b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }

static bool unpack(bool& whole) {
    uint8_t b[512]; if (take(b, 8) != 8) return false;
    const uint32_t off = word(b), size = word(b + 4);
    if (!size || off >= PICTURE || size > PICTURE - off) return false;
    whole = size == PICTURE;
    uint8_t *const start = (uint8_t*)screenPixels() + off, *out = start, *const end = start + size;
    tinfl_init(unpacker); tinfl_status s = TINFL_STATUS_NEEDS_MORE_INPUT;
    while (s == TINFL_STATUS_NEEDS_MORE_INPUT) {
        const uint32_t n = take(b, sizeof b); if (!n) return false;
        size_t got = n, room = end - out;
        s = tinfl_decompress(unpacker, b, &got, start, out, &room, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF | (left ? TINFL_FLAG_HAS_MORE_INPUT : 0));
        out += room; if (s == TINFL_STATUS_DONE && got < n) return false;
    }
    return s == TINFL_STATUS_DONE && out == end && !left;
}
// A jpg gets painted while it comes in, so it needs no memory.
struct FromUsb : lgfx::DataWrapper {
    int32_t at = 0;
    int read(uint8_t* b, uint32_t n) override { n = take(b, n); at += n; return n; }
    void skip(int32_t n) override { uint8_t b[64]; while (n > 0) { int k = read(b, min<int32_t>(n, sizeof b)); if (!k) return; n -= k; } }
    bool seek(uint32_t to) override { if ((int32_t)to < at) return false; skip(to - at); return at == (int32_t)to; }
    void close() override {}
    int32_t tell() override { return at; }
};
static void openSay() { tell("DESK+\n", 100); }

void deskPacket() {
    uint8_t h[5]; left = 5; if (take(h, 5) != 5) { owed = 0; return; }
    const char type = h[0]; left = word(h + 1);
    if (left > MOST) { left = 0; deafAt = millis() | 1; broken = true; return; }
    const bool was = desk.alone; seen = millis(); uint8_t b[5] = {};
    if (desk.on && was) { desk.alone = false; desk.fresh = true; if (type != 'O') openSay(); }       // the PC is back and has to paint again
    if (type == 'R' || type == 'J') {
        if (!desk.on) return skipRest();                  // it was on its way while we closed
        bool ok, whole = true;
        if (type == 'R') ok = unpack(whole);
        else { FromUsb f; ok = left && c.drawJpg(&f, 0, 0, W, H); }
        skipRest();
        if (!ok) broken = true; else if (whole) broken = false;       // only a whole picture makes it good again
        return;
    }
    if (type == 'A') {                                    // a sound of its own, at most a second
        uint8_t* s = desk.on && left && left <= 8192 ? (uint8_t*)malloc(left + 4) : nullptr;
        if (s) { *(uint32_t*)s = left; const uint32_t n = left; if (take(s + 4, n) == n) soundOwn(s); else free(s); }
        return skipRest();
    }
    // Small ones. R and J put the whole picture right again, S tells how it went
    const uint32_t want = type == 'L' ? 3 : type == 'T' ? left == 5 ? 5 : 4 : type == 'B' || type == 'N' ? 1 : 0;
    if (left != want || (want && take(b, want) != want)) { broken = true; return skipRest(); }
    switch (type) {
        case 'O': if (desk.on) openSay(); else desk.asked = true; break;
        case 'S': if (!desk.on) break;
                  if (broken) { tell("E\n", 100); brokenAt = millis(); } else { screenPush(); tell("K\n", 100); }
                  break;
        case 'L': desk.light = b[0] << 16 | b[1] << 8 | b[2]; desk.fresh = true; break;
        case 'B': desk.bright = min<uint8_t>(b[0], 3); desk.fresh = true; break;
        case 'T': clockAt = word(b); clockMs = millis(); clock12 = b[4] & 1; break;        // local time already, no zone to add
        case 'N': soundPlay(b[0] ? S_START : S_DONE); break;
        case 'X': desk.leave = desk.on; break;
    }
}

// ---------- keys ----------
// 8 zones: 4 blocks of columns, 2 of rows. Any key in the block counts.

static uint64_t down = 0; static uint8_t zones = 0;       // what we told the PC
static uint32_t topAt = 0;                                // since when the button on top is held
static int zoneOf(int key) { return min(key % 14 / 4, 3) + (key >= 28 ? 4 : 0); }
void deskKey(int key, bool press) {
    if (key == 56) {
        if (press) topAt = millis() | 1;
        else if (topAt) { topAt = 0; if (desk.alone) desk.leave = true; else tell("G\n", 100); }
        return;
    }
    if (desk.alone) { desk.leave |= press; return; }
    const uint64_t bit = 1ull << key; const int z = zoneOf(key); const bool again = down & bit;
    if (press) down |= bit; else down &= ~bit;
    bool any = false; for (int k = 0; k < 56; k++) any |= (down >> k & 1) && zoneOf(k) == z;
    char s[4] = {press ? 'Z' : 'z', (char)('0' + z), '\n', 0};
    if (press && (again || !(zones >> z & 1))) { zones |= 1 << z; tell(s, 100); }      // again = we missed it going up
    if (!press && !any && zones >> z & 1) { zones &= ~(1 << z); tell(s, 100); }
}

// ---------- open, close, and every round ----------

static uint32_t batteryAt = 0, minute = 0;
bool deskOpen() {
    if (!unpacker) unpacker = (tinfl_decompressor*)malloc(sizeof *unpacker);
    if (!unpacker) return false;
    bool talking = seen && millis() - seen < LOST_MS;
    desk = Desk(); desk.on = desk.fresh = true; desk.alone = !talking;
    broken = true; down = 0; zones = 0; topAt = 0; batteryAt = 0; minute = UINT32_MAX;
    keysRaw = deskKey; openSay();
    return true;
}
void deskClose() {
    keysRaw = nullptr; bool byHand = desk.byHand; desk = Desk(); desk.byHand = byHand;
    free(unpacker); unpacker = nullptr;
    tell("DESK-\n", 100);
}
void deskStep(int battery, int mv, bool charging) {
    static uint32_t cableAt = 0;
    if (HWCDC::isPlugged()) cableAt = millis();
    if (topAt && (int32_t)(millis() - topAt) >= 700) { topAt = 0; desk.leave = desk.byHand = true; }
    if (!desk.alone && (millis() - seen > LOST_MS || millis() - cableAt > 1000)) { desk.alone = desk.fresh = true; minute = UINT32_MAX; down = 0; zones = 0; }
    if (desk.alone) {
        const uint32_t now = clockAt ? clockAt + (millis() - clockMs) / 1000 : 0;
        if (now / 60 != minute) { minute = now / 60; broken = true; paintDeskClock(now, clock12); screenPush(); }
    } else if (broken && millis() - brokenAt > 1000) { brokenAt = millis(); tell("E\n"); }      // in case a word got lost
    else if (!batteryAt || (int32_t)(millis() - batteryAt) > 10000) {
        batteryAt = millis() | 1; char b[32]; snprintf(b, sizeof b, "B %d %d %d\n", battery, mv, charging); tell(b);
    }
}
#endif
