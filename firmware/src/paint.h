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
// Light blue, like shallow water: pale on top, a bit deeper further down.
static const uint16_t SKY = rgb(0xE9F8FF), WATER = rgb(0xB4E5FB), DEEP = rgb(0x93D5F6), INK = rgb(0x06264D), SOFT = rgb(0x2C6E9F);
static const uint16_t FINE = rgb(0x0B8A6B), BROKEN = rgb(0xC2183A);
static const uint16_t TILE[8] = {rgb(0x2874BA), rgb(0x0B8A6B), rgb(0xD2602A), rgb(0x7A4FC4), rgb(0xB07A0E), rgb(0xC93C72), rgb(0x0E8FA8), rgb(0x3D4F9F)};

#define F_HUGE  &fonts::FreeSansBold18pt7b
#define F_BIG   &fonts::FreeSansBold12pt7b
#define F_ROW   &fonts::FreeSans9pt7b
#define F_BOLD  &fonts::FreeSansBold9pt7b
#define F_SMALL &fonts::DejaVu9

void text(const String& s, int x, int y, const lgfx::IFont* f, uint16_t col, lgfx::textdatum_t d = lgfx::middle_left);
String fit(String s, const lgfx::IFont* f, int w);
void hintBar(const String& hint, const String& right = "");
void picture(Pic p, int x, int y, uint16_t fg, uint16_t bg);         // about 19 x 19 around the middle
float swell(float x, float most);                                    // how far the water stands above its resting place
