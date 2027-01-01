"""python tools/preview/preview.py OUTDIR   Pictures of the real screens without a Cardputer. Needs ziglang and Pillow."""
import subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image
HERE = Path(__file__).resolve().parent; FW = HERE.parents[1]
OUT = Path(sys.argv[1]).resolve(); OUT.mkdir(parents=True, exist_ok=True)
L = FW / ".pio/libdeps/dolphfine/LovyanGFX/src"
SRC = [HERE / "preview.cpp", FW / "src/screen.cpp", FW / "src/desk.cpp", FW / "src/paint_check.cpp", FW / "src/water.cpp", FW / "src/loader.cpp", FW / "src/orcus/orcus.cpp", FW / "src/game.cpp", L / "lgfx/v1/lgfx_v1.cpp", L / "lgfx/v1/LGFXBase.cpp", L / "lgfx/v1/lgfx_fonts.cpp"] + sorted((L / "lgfx").rglob("*.c"))
newest = max(p.stat().st_mtime for p in [*FW.glob("src/*.h"), *HERE.rglob("*.h")])
def build(f):
    o = OUT / (f.stem + ".o")
    if o.exists() and o.stat().st_mtime > max(newest, f.stat().st_mtime): return o
    lang = ["cc"] if f.suffix == ".c" else ["c++", "-std=c++17"]
    r = subprocess.run([sys.executable, "-m", "ziglang", *lang, "-O1", "-w", "-DLGFX_SDL", "-I", HERE / "stub", "-I", FW / "src", "-I", L, "-c", f, "-o", o], capture_output=True, text=True)
    if r.returncode: print(f.name, r.stderr[:3000]); return None
    return o
with ThreadPoolExecutor(4) as pool: objects = list(pool.map(build, SRC))
if None in objects: sys.exit(1)
exe = OUT / "preview.exe"
subprocess.run([sys.executable, "-m", "ziglang", "c++", *objects, "-o", exe], check=True)
for old in OUT.glob("*.raw"): old.unlink()
subprocess.run([exe], cwd=OUT, check=True, timeout=60)
raws = sorted(OUT.glob("*.raw"), key=lambda p: p.stat().st_mtime_ns)
sheet = Image.new("RGB", (490 * 3 + 10, 280 * ((len(raws) + 2) // 3) + 10), "#444")
for i, r in enumerate(raws):
    p = np.frombuffer(r.read_bytes(), ">u2").reshape(240, 135)[:, ::-1].T.astype(np.uint32)
    im = Image.fromarray(np.dstack([(p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31]).astype(np.uint8))
    im.save(OUT / (r.stem + ".png")); sheet.paste(im.resize((480, 270), Image.NEAREST), (10 + i % 3 * 490, 10 + i // 3 * 280))
sheet.save(OUT / "sheet.png"); print(", ".join(r.stem for r in raws))
