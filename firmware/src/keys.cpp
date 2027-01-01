#include "keys.h"
#include <Wire.h>

constexpr uint8_t ADDR = 0x34, PIN_SDA = 8, PIN_SCL = 9, PIN_INT = 11, PIN_G0 = 0;
constexpr uint32_t REPEAT_FIRST_MS = 280, REPEAT_NEXT_MS = 70;

//                          normal            with shift
static const char MAP[4][15] = {"`1234567890-=\b", "\tqwertyuiop[]\\", "\1\2asdfghjkl;'\n", "\1\1\1zxcvbnm,./ "};
static const char SHIFTED[4][15] = {"~!@#$%^&*()_+\b", "\tQWERTYUIOP{}|", "\1\2ASDFGHJKL:\"\n", "\1\1\1ZXCVBNM<>? "};

static volatile uint32_t isrAt = 0;
static bool shift = false, tapped = false, once = false;     // once: Aa was tapped, it counts for one letter
bool keysTyping = false;
bool keysCapital() { return keysTyping && (shift || once); }
uint64_t keysDown = 0, keysSeen = 0;
void (*keysRaw)(int key, bool down) = nullptr;
static Key held;
static uint32_t nextRepeat = 0;
static Key injected[32];
static uint8_t injHead = 0, injTail = 0;

#ifdef ARDUINO
static TaskHandle_t waiting = nullptr;
static void IRAM_ATTR onKeyWire() {
    if (!isrAt) isrAt = micros() | 1;
    BaseType_t now = pdFALSE; if (waiting) vTaskNotifyGiveFromISR(waiting, &now); portYIELD_FROM_ISR(now);
}
void keysWait(uint32_t ms) { waiting = xTaskGetCurrentTaskHandle(); if (digitalRead(PIN_INT) == HIGH) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms)); }
#else
static void onKeyWire() { if (!isrAt) isrAt = micros() | 1; }
#endif

static void wr(uint8_t reg, uint8_t v) {
    Wire.beginTransmission(ADDR); Wire.write(reg); Wire.write(v); Wire.endTransmission();
}
static uint8_t rd(uint8_t reg) {
    Wire.beginTransmission(ADDR); Wire.write(reg); Wire.endTransmission(false);
    return Wire.requestFrom(ADDR, (uint8_t)1) == 1 ? Wire.read() : 0;
}

bool keysBegin() {
    pinMode(PIN_G0, INPUT_PULLUP);
    pinMode(PIN_INT, INPUT_PULLUP);
    Wire.begin(PIN_SDA, PIN_SCL, 400000);
    Wire.beginTransmission(ADDR);
    bool ok = Wire.endTransmission() == 0;
    wr(0x1D, 0x7F);                       // 7 rows
    wr(0x1E, 0xFF);                       // 8 columns
    wr(0x1F, 0x00);
    while (rd(0x03) & 0x0F) rd(0x04);     // throw away old key presses
    wr(0x02, 0x1F);
    wr(0x01, 0x01);                       // tell us on the wire when a key moves
    attachInterrupt(PIN_INT, onKeyWire, FALLING);
    return ok;
}

static Key translate(char c) {
    Key k; k.ch = c;
    switch (c) {
        case ';': k.code = K_UP; break;
        case '.': k.code = K_DOWN; break;
        case ',': k.code = K_LEFT; break;
        case '/': k.code = K_RIGHT; break;
        case '\n': k.code = K_ENTER; break;
        case '`': k.code = K_ESC; break;
        case '\b': k.code = K_DEL; break;
        case '\t': k.code = K_TAB; break;
        default: k.code = K_CHAR;
    }
    return k;
}

void keysInject(Key k) {
    if (k.code == K_NONE) k = translate(k.ch);
    k.at = micros() | 1;
    injected[injHead++ % 32] = k;
}

static bool repeating = false;
bool keysHeld() { return repeating; }

Key keysRead() {
    repeating = false;
    if (injTail != injHead) return injected[injTail++ % 32];

    static bool g0Was = false;            // the G0 button on top also works as Enter
    bool g0 = digitalRead(PIN_G0) == LOW;
    if (g0 != g0Was) { g0Was = g0; if (keysRaw) keysRaw(56, g0); else if (g0) { Key k = translate('\n'); k.at = micros(); return k; } }

    if (digitalRead(PIN_INT) == HIGH) isrAt = 0;      // nothing waiting: forget old timestamps
    while (digitalRead(PIN_INT) == LOW) {
        uint32_t at = isrAt ? isrAt : micros();
        if ((rd(0x03) & 0x0F) == 0) { wr(0x02, 0x1F); isrAt = 0; break; }
        uint8_t e = rd(0x04);
        if ((rd(0x03) & 0x0F) == 0) { wr(0x02, 0x1F); isrAt = 0; }
        bool down = e & 0x80;
        uint8_t v = e & 0x7F, u = v % 10, t = v / 10;
        if (u < 1 || u > 8 || t > 6) continue;
        uint8_t row = (u - 1) & 3, col = t * 2 + ((u - 1) >> 2);
        uint64_t bit = 1ull << (row * 14 + col); if (down) { keysDown |= bit; keysSeen |= bit; } else keysDown &= ~bit;
        if (keysRaw) { keysRaw(row * 14 + col, down); shift = tapped = once = false; held.code = K_NONE; continue; }
        if (!keysTyping) once = false;
        char c = (shift || once ? SHIFTED : MAP)[row][col];
        if (c == 2) { shift = down; if (down) tapped = true; else if (tapped) once = keysTyping && !once; continue; }
        if (c == 1) continue;             // fn, ctrl, opt, alt: not needed here
        if (!down) { held.code = K_NONE; continue; }
        Key k = translate(c); k.at = at;
        tapped = once = false;
        held = k;
        nextRepeat = millis() + REPEAT_FIRST_MS;
        return k;
    }
    bool canRepeat = held.code == K_UP || held.code == K_DOWN || held.code == K_DEL;
    if (canRepeat && (int32_t)(millis() - nextRepeat) >= 0) {
        nextRepeat = millis() + REPEAT_NEXT_MS;
        Key k = held; k.at = micros(); k.again = repeating = true; return k;
    }
    return {};
}
