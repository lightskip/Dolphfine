"""Press keys on the Cardputer from the PC and take screenshots over USB. For testing.
Usage: python remote.py COM11 "D D E wait:2 shot:play.png info T:a"
U/D/L/R arrows, E enter, B back, X delete, N tab, T:x types letters, G a pretend download, Z cuts the Wi-Fi"""
import sys, time
import numpy as np, serial
from PIL import Image

def shot(s, path, tries=3):
    s.reset_input_buffer(); s.write(b'S'); d = b''; t = time.time()
    while time.time() - t < 6:
        d += s.read(65536); i = d.find(b'PIC!')
        if i >= 0 and len(d) >= i + 4 + 64800: break
    if i < 0 or len(d) < i + 4 + 64800:
        if tries > 1: return shot(s, path, tries - 1)
        sys.exit('no picture came back')
    p = np.frombuffer(d[i+4:i+4+64800], '>u2').reshape(240, 135)[:, ::-1].T.astype(np.uint32)
    rgb = np.dstack([(p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31]).astype(np.uint8)
    Image.fromarray(rgb).resize((960, 540), Image.NEAREST).save(path); print('saved', path)

if __name__ == '__main__':
    s = serial.Serial(); s.port = sys.argv[1]; s.baudrate = 115200; s.timeout = .1; s.write_timeout = 5; s.dtr = True; s.rts = False; s.open()
    time.sleep(.2)
    for a in sys.argv[2].split():
        k, _, v = a.partition(':')
        if k == 'wait': time.sleep(float(v))
        elif k == 'shot': shot(s, v)
        elif k == 'info': s.reset_input_buffer(); s.write(b'I'); time.sleep(.3); print(s.read(4096).decode(errors='replace').strip())
        elif k == 'T':
            for c in v: s.write(b'T' + c.encode()); time.sleep(.03)
        else: s.write(k.encode()); time.sleep(.12)
