#!/usr/bin/env python3
"""Draws docs/img/wiring-knob.png: how the KY-040 encoder joins the board's 8-pin header.

The pins are the ones in src/knob.h. Run from the repo root: python tools/draw_wiring.py
"""
from PIL import Image, ImageDraw, ImageFont

W, H, K = 1400, 1120, 3                       # K: drawn this much larger, then scaled down
F = "assets/fonts/Montserrat-Variable.ttf"
im = Image.new("RGB", (W * K, H * K), (24, 21, 18))
d = ImageDraw.Draw(im)
INK, SOFT, COPPER, RED = (240, 234, 224), (160, 150, 138), (214, 150, 92), (244, 92, 76)


def font(px, wt):
    f = ImageFont.truetype(F, px * K); f.set_variation_by_axes([wt]); return f
def s(*v): return [x * K for x in v]
def box(x0, y0, x1, y1, r, fill, line=None, w=2): d.rounded_rectangle(s(x0, y0, x1, y1), r * K, fill, line, w * K)
def disc(x, y, r, fill, line=None, w=2): d.ellipse(s(x - r, y - r, x + r, y + r), fill, line, w * K)
def text(x, y, t, px, wt=600, c=INK, a="mm"): d.text((x * K, y * K), t, c, font(px, wt), a)
def wire(p, c, w=9):
    for col, ww in (((24, 21, 18), w + 8), (c, w)):
        d.line([(x * K, y * K) for x, y in p], col, ww * K, "curve")
        for x, y in p: disc(x, y, ww / 2, col)


CX = 560
# The board from behind: only its lower part matters, so it runs out of the picture.
disc(CX, 150, 452, (15, 13, 11), (70, 60, 50), 5)
disc(CX, 150, 430, (28, 62, 74), (52, 98, 112), 3)
box(CX - 95, 120, CX + 95, 290, 12, (17, 26, 30), (60, 84, 92))
text(CX, 190, "ESP32-S3", 30, 700); text(CX, 226, "seen from behind", 19, 500, SOFT)
for x, y in ((-300, 210), (300, 210)): disc(CX + x, y, 17, COPPER); disc(CX + x, y, 8, (15, 13, 11))
text(CX, 60, "Waveshare ESP32-S3-Touch-AMOLED-1.75", 25, 600)

PINS = [("IO18", (72, 199, 142)), ("IO17", (242, 210, 72)), ("IO16", (240, 140, 50)), None, None,
        ("3V3", RED), ("GND", (170, 176, 184)), "VBUS"]
P0, STEP, HY = CX - 3.5 * 72, 72, 440
box(P0 - 48, HY - 34, P0 + 7 * STEP + 48, HY + 34, 10, (14, 13, 12), (90, 78, 66), 3)
ENC = ["CLK", "DT", "SW", "+", "GND"]
EX = P0 + 4 * STEP                            # so that + and GND run straight down
E0, ESTEP, EY = EX - 2 * STEP, STEP, 760
box(EX - 215, EY - 34, EX + 215, 1080, 16, (34, 30, 27), (90, 78, 66), 3)       # the encoder's board
n = 0
for i, p in enumerate(PINS):
    x = P0 + i * STEP
    if p is None or p == "VBUS":
        disc(x, HY, 13, (52, 46, 41))
        text(x, HY - 62, "VBUS" if p else "–", 21, 600, RED if p else SOFT)
        if p:
            d.line(s(x - 11, HY - 11, x + 11, HY + 11), RED, 5 * K); d.line(s(x - 11, HY + 11, x + 11, HY - 11), RED, 5 * K)
        continue
    c = p[1]; ex = E0 + n * ESTEP; lane = 670 - n * 32
    wire([(x, HY), (x, lane), (ex, lane), (ex, EY)] if n < 3 else [(x, HY), (ex, EY)], c)
    disc(x, HY, 14, c); disc(x, HY, 6, (14, 13, 12))
    disc(ex, EY, 14, c); disc(ex, EY, 6, (14, 13, 12))
    text(x, HY - 62, p[0], 24, 700)
    text(ex, EY + 42, ENC[n], 25, 700)
    n += 1
disc(EX, 945, 98, (62, 56, 51), (120, 108, 96), 3); disc(EX, 945, 62, (196, 190, 182), (120, 108, 96), 3)
d.line(s(EX, 945, EX + 36, 903), (60, 54, 48), 8 * K)
text(EX, 1062, "KY-040 encoder", 20, 600, SOFT)

# The same as a list, for whoever cannot tell the colours apart.
X = 1050
box(X - 30, 520, W - 40, 1080, 18, (33, 29, 25), (70, 60, 50), 2)
text(X, 562, "Encoder", 22, 600, SOFT, "lm"); text(X + 175, 562, "Board", 22, 600, SOFT, "lm")
j = 0
for p in PINS:
    if not isinstance(p, tuple): continue
    y = 622 + j * 62
    text(X, y, ENC[j], 28, 700, INK, "lm")
    d.line(s(X + 92, y, X + 150, y), p[1], 9 * K); disc(X + 92, y, 8, p[1]); disc(X + 150, y, 8, p[1])
    text(X + 175, y, p[0], 28, 700, INK, "lm"); j += 1
d.line(s(X, 925, W - 70, 925), (70, 60, 50), 2 * K)
text(X, 962, "+ goes to 3V3.", 24, 700, INK, "lm")
text(X, 1000, "Never to VBUS: that is 5 V", 19, 600, RED, "lm")
text(X, 1030, "and can damage the board.", 19, 600, RED, "lm")

im.resize((W, H), Image.LANCZOS).save("docs/img/wiring-knob.png", optimize=True)
