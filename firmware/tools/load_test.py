"""python tools/load_test.py COM11 [picture.png]   Copies the selected app for real (it does not start) and says how smooth the loading screen was."""
import sys, time, serial
from remote import shot
s = serial.Serial(); s.port = sys.argv[1]; s.baudrate = 115200; s.timeout = .2; s.write_timeout = 5; s.dtr = True; s.rts = False; s.open()
time.sleep(.2); s.reset_input_buffer(); s.write(b'K')
if len(sys.argv) > 2: time.sleep(4); shot(s, sys.argv[2])
d, t = b'', time.time()
while b'above' not in d and b'failed' not in d and time.time() - t < 50 and b'ESP-ROM' not in d: d += s.read(4096)
time.sleep(.2); d += s.read(4096); print('IT CRASHED' if b'ESP-ROM' in d else '', d.decode(errors='replace').strip() or 'no answer')
