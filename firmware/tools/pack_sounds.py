"""Packs ../../sounds/*.wav into ../src/sound_data.h: 4 bits for each step (IMA ADPCM), so the sounds need only half the room."""
import wave
from pathlib import Path
import numpy as np
H = Path(__file__).parent; names = ['move', 'tab', 'enter', 'back', 'toggle', 'done', 'error', 'start']
STEP = [7]
while len(STEP) < 89: STEP.append(min(32767, max(STEP[-1] + 1, round(7 * 1.1 ** len(STEP)))))
MOVE = [-1, -1, -1, -1, 2, 4, 6, 8]
def pack(a):
    v, i, codes, back = 0, 0, [], []
    for x in a:
        s = STEP[i]; d = x - v; code = 8 if d < 0 else 0; d = abs(d); up = s >> 3
        for bit, part in ((4, s), (2, s >> 1), (1, s >> 2)):
            if d >= part: code |= bit; d -= part; up += part
        v = int(np.clip(v - up if code & 8 else v + up, -32768, 32767)); i = int(np.clip(i + MOVE[code & 7], 0, 88)); codes.append(code); back.append(v)
    return codes, np.array(back)
data, start = [], [0]
for n in names:
    w = wave.open(str(H / '../../sounds' / (n + '.wav')))
    assert (w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 16000), n
    a = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(int); a = a[:len(a) & ~1]
    codes, back = pack(a); data += codes; start.append(len(data))
    print(f'{n:7} {len(a):6} steps, noise {20 * np.log10(np.sqrt(np.mean((back - a) ** 2)) / np.sqrt(np.mean(a ** 2))):.0f} dB')
b = [data[i] | data[i + 1] << 4 for i in range(0, len(data), 2)]
(H / '../src/sound_data.h').write_text(
    '// Made by tools/pack_sounds.py\n#pragma once\n#include <stdint.h>\n'
    f'// order: {", ".join(names)}. Counted in steps, two of them in every byte\nstatic const int SOUND_START[] = {{{", ".join(map(str, start))}}};\n'
    f'static const uint16_t SOUND_STEP[] = {{{", ".join(map(str, STEP))}}};\n'
    'static const uint8_t SOUND_DATA[] = {\n' + '\n'.join(','.join(map(str, b[i:i+32])) + ',' for i in range(0, len(b), 32)) + '\n};\n', newline='\n')
print(len(b), 'bytes')
