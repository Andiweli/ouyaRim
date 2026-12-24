# Draws the OUYA controller's button pictures (O U Y A, L3, R3) in the style of the game's own and writes them as a C header.
# Use: python tools/make_buttons.py [preview.png]
import sys, os
from PIL import Image, ImageDraw, ImageFont
K = 8
def cell(txt, col, w, h):
    W, H = w * K, h * K; s = h / 24 * K; i = Image.new('RGBA', (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(i)
    box = (round(s), round(s), round(W - s), round(H - s))
    if w == h: d.ellipse(box, fill=(16, 16, 16, 255), outline=(150, 150, 150, 255), width=round(1.5 * s))
    else: d.rounded_rectangle(box, 5 * s, fill=(16, 16, 16, 255), outline=(150, 150, 150, 255), width=round(1.5 * s))
    f = ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', round(15 * s)); b = d.textbbox((0, 0), txt, font=f)
    d.text(((W - b[0] - b[2]) / 2, (H - b[1] - b[3]) / 2), txt, font=f, fill=col + (255,))
    return i.resize((w, h), Image.LANCZOS)
SPEC = [('O', (124, 205, 90)), ('A', (235, 80, 70)), ('U', (90, 160, 245)), ('Y', (245, 200, 60)), ('L3', (215, 215, 215)), ('R3', (215, 215, 215))]
NAMES = ['PS3_A', 'PS3_B', 'PS3_X', 'PS3_Y', 'PS3_Back', 'PS3_Start']
SMALL = [0, 24, 48, 72, 96, 144]; BIG = [(2, 2), (54, 2), (106, 2), (158, 2), (2, 66), (106, 66)]
out = ['/* Made by tools/make_buttons.py: the OUYA controller\'s buttons. k_btn24: 192x24 for hud.osk / racemenu.osk; k_btn48: 256x128 for the menu movies. */',
       '#pragma once', '#include <osk/types.h>', '#define OUYA_BTN_COUNT 6']
def arr(name, im):
    px = im.tobytes(); v = [int.from_bytes(px[i:i + 4], 'little') for i in range(0, len(px), 4)]
    out.append('static const u32 %s[%d] = {' % (name, len(v)))
    out.extend(','.join(hex(x) if x else '0' for x in v[i:i + 24]) + ',' for i in range(0, len(v), 24)); out.append('};')
def sheet(size, h, pos):
    im = Image.new('RGBA', size, (0, 0, 0, 0))
    for (t, c), p in zip(SPEC, pos): im.paste(cell(t, c, h * (2 if len(t) > 1 else 1), h), p)
    return im
a = sheet((192, 24), 24, [(x, 0) for x in SMALL]); b = sheet((256, 128), 48, BIG)
def names():
    out.append('static const struct { const char *name; u8 u24, w24, u48, v48; } k_btn[OUYA_BTN_COUNT] = {')
    for n, u, p in zip(NAMES, SMALL, BIG): out.append('    {"%s", %d, %d, %d, %d},' % (n, u, 48 if u >= 96 else 24, *p))
    out.append('};')
names(); out.append('#ifdef OUYA_BTN_PIXELS'); arr('k_btn24', a); arr('k_btn48', b); out.append('#endif')
root = os.path.dirname(os.path.abspath(__file__))
open(os.path.join(root, '../app/src/main/cpp/opensk/engine/swf/ouya_buttons.h'), 'w', newline='\n').write('\n'.join(out) + '\n')
if len(sys.argv) > 1:
    p = Image.new('RGBA', (768, 500), (60, 60, 60, 255)); q = Image.new('RGBA', (768, 500), (0, 0, 0, 0)); q.paste(a.resize((768, 96)), (0, 0)); q.paste(b.resize((768, 384)), (0, 110)); p.alpha_composite(q); p.save(sys.argv[1])
