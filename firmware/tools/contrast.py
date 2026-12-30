"""python tools/contrast.py   Can you read every look? Checks the text colours in LOOK (src/screen.cpp).
4.5 is the usual rule for text, 3 for big text and signs, 7 for the high contrast look."""
import re, sys
from pathlib import Path
src = (Path(__file__).resolve().parents[1] / "src/screen.cpp").read_text(encoding="utf-8")
names = "sky water deep ink soft paper abyss fine broken low".split()
looks = [dict(zip(names, (int(x, 16) for x in m.split(",")[:10]))) for m in re.findall(r"\{((?:0x[0-9A-F]{6}, ){9}0x[0-9A-F]{6}),", src)]
def light(c):
    v = [(c >> s & 255) / 255 for s in (16, 8, 0)]
    v = [x / 12.92 if x <= .03928 else ((x + .055) / 1.055) ** 2.4 for x in v]
    return .2126 * v[0] + .7152 * v[1] + .0722 * v[2]
def ratio(a, b):
    a, b = sorted((light(a), light(b)), reverse=True)
    return (a + .05) / (b + .05)
PAIRS = [("ink", b, 4.5) for b in ("sky", "water", "deep", "paper", "abyss")] + [("soft", b, 4.5) for b in ("sky", "water", "deep", "paper")] + \
        [("sky", "ink", 4.5), ("water", "ink", 4.5), ("deep", "ink", 4.5), ("broken", "paper", 4.5), ("fine", "sky", 3)]
bad = 0
assert len(looks) == 4, f"found {len(looks)} looks"
ice = {n: int(v, 16) for n, v in re.findall(r"(\w+) = rgb\(0x([0-9A-F]{6})\)", (Path(__file__).resolve().parents[1] / "src/orcus/orcus.cpp").read_text(encoding="utf-8"))}
for a, b, need in [("BLACK", "ICE", 7), ("ICE", "OLD", 4.5), ("MIST", "SEA", 4.5), ("MIST", "OLD", 3), ("DUSK", "ICE", 4.5), ("ICE", "BLACK", 7), ("HOT", "BLACK", 4.5), ("ICE", "SEA", 4.5), ("BLACK", "HOT", 4.5)]:
    r = ratio(ice[a], ice[b]); ok = r >= need; bad += not ok
    print(f"ORCUS   {a:6} on {b:6} {r:5.1f}  {'ok' if ok else f'TOO LOW, needs {need}'}")
for i, look in enumerate(looks):
    for a, b, need in PAIRS:
        if i == 2 and need > 3: need = 7
        r = ratio(look[a], look[b]); ok = r >= need; bad += not ok
        print(f"look {i}  {a:6} on {b:6} {r:5.1f}  {'ok' if ok else f'TOO LOW, needs {need}'}")
sys.exit(f"{bad} too low" if bad else 0)
