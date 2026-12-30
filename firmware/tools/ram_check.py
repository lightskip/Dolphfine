"""python tools/ram_check.py   After a build: does the loading animation really live in RAM?
Follows every call and every constant from paintInstead() on. Anything in flash (0x42...... code, 0x3C...... data) would crash
the chip while it erases. Indirect calls are allowed only where they are listed."""
import re, subprocess, sys
from pathlib import Path
FW = Path(__file__).resolve().parents[1]
ELF = FW / ".pio/build/dolphfine/firmware.elf"
DUMP = Path.home() / ".platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump.exe"
text = subprocess.run([DUMP, "-d", "-C", "-j", ".iram0.text", ELF], capture_output=True, text=True).stdout
funcs, name = {}, None
for line in text.splitlines():
    if m := re.match(r"([0-9a-f]{8}) <(.+)>:$", line): name = m[2]; funcs[name] = (int(m[1], 16), [])
    elif name: funcs[name][1].append(line)
data = {}
for line in subprocess.run([DUMP, "-s", "-j", ".iram0.text", ELF], capture_output=True, text=True).stdout.splitlines():
    if m := re.match(r" ([0-9a-f]{8}) ((?:[0-9a-f]{2,8} ){1,4})", line):
        raw = bytes.fromhex(m[2].replace(" ", "")); at = int(m[1], 16)
        for i, b in enumerate(raw): data[at + i] = b
parts = [(int(m[2], 16), int(m[1], 16)) for m in re.finditer(r"\.flash\.\w+\s+([0-9a-f]{8})\s+([0-9a-f]{8})", subprocess.run([DUMP, "-h", ELF], capture_output=True, text=True).stdout)]
flash = lambda v: any(a <= v < a + n for a, n in parts)          # the real ranges, or numbers like 42.0 look like addresses
assert parts
start = [f for f in funcs if f.startswith("paintInstead(")]
if not start: sys.exit("paintInstead() is not in RAM (or not in the program)")
todo, seen, bad = start[:], set(), 0
while todo:
    f = todo.pop()
    if f in seen: continue
    seen.add(f)
    for line in funcs[f][1]:
        if m := re.search(r"\bl32r\s+\w+, ([0-9a-f]{8})", line):
            at = int(m[1], 16); v = int.from_bytes(bytes(data.get(at + i, 0) for i in range(4)), "little")
            if flash(v): bad += 1; print(f"FLASH  {f}: {line.strip()} -> {v:08x}")
        if m := re.search(r"\b(?:call\d+|j)\s+([0-9a-f]{8}) <(.+?)(?:\+0x[0-9a-f]+)?>", line):
            v = int(m[1], 16)
            if flash(v): bad += 1; print(f"FLASH  {f}: {line.strip()}")
            elif m[2] in funcs: todo.append(m[2])
        if re.search(r"\bcallx\d+", line): print(f"look   {f}: {line.strip()}")
print(f"{len(seen)} functions: {', '.join(sorted(s.split('(')[0] for s in seen))}")
sys.exit(f"{bad} would crash" if bad else 0)
