"""Packs ../../sounds/*.wav into ../src/sound_data.h (8 bit, each sound scaled to use the full range)."""
import wave
from pathlib import Path
import numpy as np
H = Path(__file__).parent; names = ['move', 'tab', 'enter', 'back', 'toggle', 'done', 'error', 'start']
data, start, gain = [], [0], []
for n in names:
    w = wave.open(str(H / '../../sounds' / (n + '.wav')))
    assert (w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 16000), n
    a = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(float)
    g = max(1, int(np.ceil(np.abs(a).max() / 127))); gain.append(g)
    data += list(np.round(a / g).astype(int)); start.append(len(data))
(H / '../src/sound_data.h').write_text(
    '// Made by tools/pack_sounds.py\n#pragma once\n#include <stdint.h>\n'
    f'// order: {", ".join(names)}\nstatic const int SOUND_START[] = {{{", ".join(map(str, start))}}};\n'
    f'static const int16_t SOUND_GAIN[] = {{{", ".join(map(str, gain))}}};\n'
    'static const int8_t SOUND_DATA[] = {\n' + '\n'.join(','.join(map(str, data[i:i+32])) + ',' for i in range(0, len(data), 32)) + '\n};\n')
print(len(data), 'bytes')
