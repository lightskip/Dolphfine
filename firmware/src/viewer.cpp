// Looks at a picture from the SD card.
#include <SD.h>
#include "paint.h"

bool paintPicture(const String& path, const String& hint) {
    String e = path; e.toLowerCase(); const int B = H - 14;
    c.fillScreen(TFT_BLACK); c.setClipRect(0, 0, W, B);
    // Scale 0 = as big as fits
    bool ok = e.endsWith(".png") ? c.drawPngFile(SD, path.c_str(), 0, 0, W, B, 0, 0, 0.0f, 0.0f, lgfx::middle_center)
            : e.endsWith(".bmp") ? c.drawBmpFile(SD, path.c_str(), 0, 0, W, B, 0, 0, 0.0f, 0.0f, lgfx::middle_center)
                                 : c.drawJpgFile(SD, path.c_str(), 0, 0, W, B, 0, 0, 0.0f, 0.0f, lgfx::middle_center);
    c.clearClipRect();
    hintBar(hint, "", true);
    return ok;
}
