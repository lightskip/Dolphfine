// The picture to paint on, with the Arduino String versions that LovyanGFX only has on the real device.
#pragma once
struct Canvas : lgfx::LGFX_Sprite {
    using LGFX_Sprite::drawString; using LGFX_Sprite::textWidth; using LGFX_Sprite::qrcode;
    void drawString(const String& s, int x, int y) { drawString(s.c_str(), x, y); }
    int textWidth(const String& s) { return textWidth(s.c_str()); }
    void qrcode(const String& s, int x, int y, int w, int v) { LGFX_Sprite::qrcode(s.c_str(), x, y, w, (uint8_t)v); }
};
