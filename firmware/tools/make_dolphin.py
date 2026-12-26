"""Turns the dolphin photo into ASCII art made for the 4x6 pixel font on the Cardputer.
Usage: python make_dolphin.py TomThumb.h preview.png
Writes ../src/dolphin_art.h"""
import re, sys
from pathlib import Path
import cv2, numpy as np
HERE = Path(__file__).parent
CW, CH = 4, 6

def load_font(path):
    t = re.sub(r'/\*.*?\*/|//[^\n]*', '', Path(path).read_text(), flags=re.S)
    bits, glyphs = t[t.index('Bitmaps[]'):].split('Glyphs[]', 1)
    bm = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]{2}', bits)]
    gl = re.findall(r'\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+)\s*\}', glyphs)
    out = {}
    for i, g in enumerate(gl[:95]):
        o, w, h, xa, xo, yo = map(int, g)
        cell = np.zeros((CH, CW), np.float32)
        for b in range(w * h):
            if bm[o + b // 8] >> (7 - b % 8) & 1:
                x, y = xo + b % w, 5 + yo + b // w
                if 0 <= x < CW and 0 <= y < CH: cell[y, x] = 1
        out[chr(32 + i)] = cell
    return out

def cutout():
    img = cv2.imread(str(HERE / 'dolphin_photo_nasa_public_domain.jpg'))
    poly = np.array([(368,153),(385,158),(405,180),(428,205),(480,218),(530,245),(570,280),(600,325),(612,365),(631,395),(628,406),
        (605,400),(560,376),(525,362),(492,350),(465,382),(428,378),(446,342),(410,322),(360,300),(300,292),(286,284),(320,250),(350,222),(374,204),(378,182)])
    m = np.full(img.shape[:2], cv2.GC_BGD, np.uint8)
    fat = np.zeros_like(m); cv2.fillPoly(fat, [poly], 1)
    core = cv2.erode(fat, np.ones((13, 13), np.uint8)); fat = cv2.dilate(fat, np.ones((7, 7), np.uint8))
    m[fat > 0] = cv2.GC_PR_FGD; m[core > 0] = cv2.GC_FGD
    cv2.grabCut(img, m, None, np.zeros((1, 65)), np.zeros((1, 65)), 5, cv2.GC_INIT_WITH_MASK)
    mask = ((m == 1) | (m == 3)).astype(np.uint8)
    n, lab, st, _ = cv2.connectedComponentsWithStats(mask)
    mask = (lab == 1 + np.argmax(st[1:, 4])).astype(np.uint8)
    return cv2.cvtColor(img, cv2.COLOR_BGR2GRAY).astype(np.float32) / 255, mask

def ascii_art(font, cols, box):
    g, mask = cutout()
    x0, y0, x1, y1 = box
    g, mask = g[y0:y1, x0:x1], mask[y0:y1, x0:x1].astype(np.float32)
    inside = g[mask > 0]; lo, hi = np.percentile(inside, [2, 97])
    tone = np.clip((g - lo) / (hi - lo), 0, 1)
    detail = g - cv2.GaussianBlur(g, (0, 0), 7)                 # eye, mouth line, flipper edge
    ink = np.clip(1.0 - 0.72 * tone - 3.0 * detail, 0.12, 1) * mask
    # Eye and mouth are smaller than one letter, so they get a light edge to stay visible.
    pt = lambda x, y: (int(x - x0), int(y - y0))
    cv2.circle(ink, pt(573, 302), 13, .13, -1); cv2.circle(ink, pt(574, 302), 6, 1, -1)
    mouth = np.array([pt(536, 346), pt(560, 358), pt(590, 372), pt(622, 392)])
    cv2.polylines(ink, [mouth + [2, 9]], False, .15, 9); cv2.polylines(ink, [mouth], False, 1, 5)
    W = cols * CW; H = round((y1 - y0) / (x1 - x0) * W / CH) * CH
    ink = cv2.resize(ink, (W, H), interpolation=cv2.INTER_AREA)
    k = lambda a: cv2.GaussianBlur(a, (3, 3), 0.8, borderType=cv2.BORDER_CONSTANT)
    chars = [c for c in font if c not in '\\"_`']
    G = np.stack([k(font[c]) for c in chars]); peak = G.mean((1, 2)).max()
    rows, tones = [], []
    for r in range(H // CH):
        s = z = ''
        for c in range(cols):
            t = ink[r*CH:(r+1)*CH, c*CW:(c+1)*CW]
            if t.mean() < .05: s += ' '; z += ' '; continue
            z += str(min(3, int(t.mean() / max((t > .05).mean(), .2) * 4.6)))
            t = t * peak * 1.25
            e = ((G - t) ** 2).mean((1, 2)) + 2.0 * (G.mean((1, 2)) - t.mean()) ** 2
            s += chars[int(np.argmin(e))]
        rows.append(s.rstrip()); tones.append(z[:len(rows[-1])])
    return rows, tones

def render(font, rows, tones, cols, scale=4):
    pal = np.array([[222, 160, 78], [186, 116, 40], [140, 74, 20], [84, 36, 8]])
    im = np.full((len(rows) * CH, cols * CW, 3), (250, 226, 176), np.uint8)
    for r, s in enumerate(rows):
        for c, ch in enumerate(s):
            if ch != ' ': im[r*CH:(r+1)*CH, c*CW:(c+1)*CW][font[ch] > 0] = pal[int(tones[r][c])]
    return cv2.resize(im, None, fx=scale, fy=scale, interpolation=cv2.INTER_NEAREST)

if __name__ == '__main__':
    font = load_font(sys.argv[1]); out = []
    arts = {'BIG': 45, 'SMALL': 27}
    h = '// Made by tools/make_dolphin.py from a real dolphin photo (NASA, public domain).\n#pragma once\n'
    for name, cols in arts.items():
        rows, tones = ascii_art(font, cols, (280, 145, 640, 412)); print('\n'.join(rows), '\n')
        out.append(render(font, rows, tones, cols))
        h += f'static const char* const DOLPHIN_{name}[] = {{\n' + ''.join('  "%s",\n' % s for s in rows) + f'}};\n// 0 = light belly ... 3 = dark back\nstatic const char* const DOLPHIN_{name}_TONE[] = {{\n' + ''.join('  "%s",\n' % s for s in tones) + f'}};\nconstexpr int DOLPHIN_{name}_ROWS = {len(rows)}, DOLPHIN_{name}_COLS = {cols};\n'
    (HERE.parent / 'src' / 'dolphin_art.h').write_text(h)
    w = max(o.shape[1] for o in out)
    cv2.imwrite(sys.argv[2], np.vstack([np.pad(o, ((0, 12), (0, w - o.shape[1]), (0, 0)), constant_values=200) for o in out]))
