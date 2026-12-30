// What the painting files share: the picture, colours, fonts and the small helpers from screen.cpp.
#pragma once
#include "screen.h"
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#ifdef ARDUINO
typedef lgfx::LGFX_Sprite Canvas;
#else
#include "canvas.h"                      // tools/preview: the same pictures on the PC
#endif
extern Canvas c;                         // we paint here first, then send it in one go: no flicker
constexpr int W = 240, H = 135;
inline uint16_t rgb(uint32_t v) { return lgfx::color565(v >> 16, v >> 8, v); }
// The colours of the look you picked, see LOOKS in screen.cpp. SKY = background, WATER and DEEP = the water,
// INK = text and the bar behind the selected row (its text is SKY), SOFT = small text, PAPER = lists and boxes.
extern uint16_t SKY, WATER, DEEP, INK, SOFT, PAPER, ABYSS, FINE, BROKEN;
static const uint16_t TILE[8] = {rgb(0x2874BA), rgb(0x0B8A6B), rgb(0xD2602A), rgb(0x7A4FC4), rgb(0xB07A0E), rgb(0xC93C72), rgb(0x0E8FA8), rgb(0x3D4F9F)};

extern const lgfx::GFXfont DIGITS;
#define F_DIGITS (&DIGITS)                // the biggest, only 0 to 9 and %
#define F_HUGE  &fonts::FreeSansBold18pt7b
#define F_BIG   &fonts::FreeSansBold12pt7b
#define F_ROW   &fonts::FreeSans9pt7b
#define F_BOLD  &fonts::FreeSansBold9pt7b
#define F_SMALL &fonts::DejaVu9

inline const lgfx::IFont* infoFont() { return bigText ? (const lgfx::IFont*)F_ROW : (const lgfx::IFont*)F_SMALL; }
inline const lgfx::IFont* nameFont(bool on) { return bigText ? (const lgfx::IFont*)F_BIG : on ? (const lgfx::IFont*)F_BOLD : (const lgfx::IFont*)F_ROW; }
inline int barTop() { return H - (bigText ? 20 : 14); }              // where the dark line with the keys starts

void text(const String& s, int x, int y, const lgfx::IFont* f, uint16_t col, lgfx::textdatum_t d = lgfx::middle_left);
String fit(String s, const lgfx::IFont* f, int w);
void hintBar(const String& hint, const String& right = "", bool small = false);   // small: always the thin one
void picture(Pic p, int x, int y, uint16_t fg, uint16_t bg);         // about 19 x 19 around the middle
float swell(float x, float most);                                    // how far the water stands above its resting place
