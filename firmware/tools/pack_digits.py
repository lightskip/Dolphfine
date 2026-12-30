"""python tools/pack_digits.py   Writes src/digits.h: only % and 0 to 9 of the huge font (LovyanGFX, FreeSansBold24pt7b), 1.7 instead of 9 KB."""
import re
from pathlib import Path
FW = Path(__file__).resolve().parents[1]
src = (FW / ".pio/libdeps/dolphfine/LovyanGFX/src/lgfx/Fonts/GFXFF/FreeSansBold24pt7b.h").read_text()
data = [int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", src[:src.index("Glyphs[]")])]
glyphs = [list(map(int, m.split(","))) for m in re.findall(r"\{\s*(-?\d+(?:,\s*-?\d+){5})\s*\}", src)]
FIRST, LAST = ord("%"), ord("9"); bits, out = [], []
for code in range(FIRST, LAST + 1):
    at, w, h, adv, x, y = glyphs[code - 32]
    if chr(code) not in "%0123456789": out.append((0, 0, 0, adv, 0, 0)); continue
    out.append((len(bits), w, h, adv, x, y)); bits += data[at:at + (w * h + 7) // 8]
(FW / "src/digits.h").write_text("// Made by tools/pack_digits.py from FreeSansBold24pt7b (GNU FreeFont)\n#pragma once\n#include \"paint.h\"\nstatic const uint8_t DIGIT_BITS[] = {\n" +
    "\n".join(",".join(map(str, bits[i:i + 32])) + "," for i in range(0, len(bits), 32)) + "\n};\nstatic const lgfx::GFXglyph DIGIT_SHAPE[] = {" +
    ", ".join("{%d, %d, %d, %d, %d, %d}" % g for g in out) + f"}};\nconst lgfx::GFXfont DIGITS((uint8_t*)DIGIT_BITS, (lgfx::GFXglyph*)DIGIT_SHAPE, {FIRST}, {LAST}, 56);\n", newline="\n")
print(len(bits), "bytes")
