#!/usr/bin/env python3
"""Draw the Adventsring theme: the TechTobi "Tagesring" chronometer dressed for Christmas.

    python tools/theme_advent.py <out_dir>

Same dial, hands, windows and layout as tools/theme_techtobi.py, whose drawing helpers it uses,
so the two themes stay siblings: a fir-green sunburst with a fine snowfall instead of the warm
black, a gold star at 12 instead of the twin bars, a snowflake swinging in the window at 9
instead of the balance wheel, a holly sprig above 6, a Christmas-red second hand, and the
splash's IRON ORBIT badge over "FROHE WEIHNACHTEN". Gold, steel and the amber lume are kept.
"""
import json
import math
import os
import random
import sys
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(__file__))
import theme_techtobi as T                     # noqa: E402  the Tagesring's own helpers
from theme_techtobi import (SS, W, C, AMBER, COPPER, STEEL_L, STEEL_D, LUME, WHITE,  # noqa: E402
                            lerp_stops, gradient, fill, P, poly, circle, ring, lines, text_spaced)

RED = (0xC4, 0x1E, 0x2A)
RED_D = (0x6E, 0x0D, 0x14)
SNOW = (0xF4, 0xF7, 0xFA)
HOLLY = [(0.0, (0x4F, 0x8F, 0x55)), (1.0, (0x14, 0x3D, 0x22))]
FROST = [(0.0, (0xFF, 0xFF, 0xFF)), (0.6, (0xDC, 0xE6, 0xEE)), (1.0, (0xA8, 0xB8, 0xC6))]


# ---- the dial ---------------------------------------------------------------------------------
def dial_base(R=202):
    """The Tagesring's dial in fir green, with a fine snowfall. Same rim, rails and sunburst."""
    big = Image.new("RGBA", (W * SS, W * SS), (0, 0, 0, 255))
    g = Image.new("RGB", (128, 128))
    gp = g.load()
    for y in range(128):
        for x in range(128):
            dx, dy = (x - 64) / 64, (y - 58) / 64
            t = min(1.0, math.hypot(dx, dy) / 1.05)
            gp[x, y] = lerp_stops([(0, (0x17, 0x3A, 0x2A)), (0.65, (0x0B, 0x1F, 0x16)), (1, (0x03, 0x09, 0x06))], t)
    dial = g.resize(big.size, Image.BILINEAR).convert("RGBA")
    m = Image.new("L", big.size, 0)
    circle(ImageDraw.Draw(m), C, C, R, fill=255)
    dial.putalpha(m)
    big.alpha_composite(dial)

    segs = []
    for i in range(180):
        a = i * math.pi / 90
        segs.append(((C + 14 * math.sin(a), C - 14 * math.cos(a)), (C + (R - 4) * math.sin(a), C - (R - 4) * math.cos(a))))
    lines(big, segs, (0xFF, 0xF0, 0xC8), 0.8, 10)

    # Snow: fixed, so every plate shows the same flakes. Small, soft, more of them low down.
    rnd = random.Random(1225)
    snow = Image.new("RGBA", big.size, (0, 0, 0, 0))
    sd = ImageDraw.Draw(snow)
    for _ in range(340):
        rr = (R - 20) * math.sqrt(rnd.random())
        a = rnd.random() * 2 * math.pi
        x, y = C + rr * math.sin(a), C - rr * math.cos(a)
        size = rnd.choice((0.6, 0.7, 0.8, 1.0, 1.2, 1.6))
        alpha = int(rnd.uniform(35, 120) * (0.7 + 0.3 * (y / W)))
        sd.ellipse([(x - size) * SS, (y - size) * SS, (x + size) * SS, (y + size) * SS], fill=SNOW + (alpha,))
    big.alpha_composite(snow.filter(ImageFilter.GaussianBlur(0.35 * SS)))

    # And a few real flakes among the snow, six-armed, faint, the same on every plate.
    fl = Image.new("L", big.size, 0)
    fd = ImageDraw.Draw(fl)
    for fx, fy, fr in ((160, 300, 7), (318, 330, 5.5), (292, 158, 4.5), (110, 150, 6), (205, 395, 5),
                       (368, 260, 4), (95, 330, 4.5), (250, 175, 3.5), (372, 140, 3.5)):
        if math.hypot(fx - C, fy - C) > R - 22:
            continue
        flake_lines(fd, fx, fy, fr)
    fl = Image.eval(fl, lambda v: int(v * 0.55))
    flk = Image.new("RGBA", big.size, SNOW + (255,)); flk.putalpha(fl.filter(ImageFilter.GaussianBlur(0.25 * SS)))
    big.alpha_composite(flk)

    ring(big, C, C, R, 2, (0x8A, 0x67, 0x24))
    ring(big, C, C, R - 4, 1, (0x1E, 0x2E, 0x22))
    ring(big, C, C, R - 16, 0.8, WHITE, 90)
    ring(big, C, C, R - 8, 0.8, WHITE, 90)
    rail = []
    for i in range(60):
        a = i * math.pi / 30
        rail.append(((C + (R - 16) * math.sin(a), C - (R - 16) * math.cos(a)), (C + (R - 8) * math.sin(a), C - (R - 8) * math.cos(a))))
    lines(big, rail, WHITE, 1, 140)
    return big


def flake_lines(d, cx, cy, r, width=0.7):
    """A small six-armed snowflake, drawn into a mask."""
    w = max(1, int(width * SS))
    for k in range(6):
        a = k * math.pi / 3
        ex, ey = cx + r * math.sin(a), cy - r * math.cos(a)
        d.line([P(cx, cy), P(ex, ey)], fill=255, width=w)
        bx, by = cx + 0.55 * r * math.sin(a), cy - 0.55 * r * math.cos(a)
        for sgn in (-1, 1):
            b = a + sgn * math.pi / 4
            d.line([P(bx, by), P(bx + 0.35 * r * math.sin(b), by - 0.35 * r * math.cos(b))], fill=255, width=w)


def bauble(big, x, top, length, r, stops):
    """A Christmas bauble hanging on a thread from (x, top): thread, gold cap, shiny ball."""
    lines(big, [((x, top), (x, top + length))], (0xD8, 0xC8, 0x9A), 0.6, 170)
    cy = top + length + 2 + r
    fill(big, lambda d: d.rectangle([P(x - 2.2, top + length), P(x + 2.2, top + length + 3)], fill=255), gradient(big.size, AMBER))
    sh = Image.new("L", big.size, 0)
    circle(ImageDraw.Draw(sh), x + 1.5, cy + 2.5, r, fill=150)
    sl = Image.new("RGBA", big.size, (0, 0, 0, 255)); sl.putalpha(sh.filter(ImageFilter.GaussianBlur(1.6 * SS)))
    big.alpha_composite(sl)
    g = Image.new("RGB", (48, 48))
    for yy in range(48):
        for xx in range(48):
            g.putpixel((xx, yy), lerp_stops(stops, min(1.0, math.hypot(xx - 17, yy - 15) / 34)))
    sp = Image.new("RGBA", big.size, (0, 0, 0, 0))
    sp.paste(g.resize((int(2 * r * SS), int(2 * r * SS)), Image.BILINEAR), (int((x - r) * SS), int((cy - r) * SS)))
    mk = Image.new("L", big.size, 0)
    circle(ImageDraw.Draw(mk), x, cy, r, fill=255)
    sp.putalpha(mk)
    big.alpha_composite(sp)
    ring(big, x, cy, r * 0.62, 0.6, (0xF5, 0xD6, 0x8A), 120)         # a fine gold band
    hl = Image.new("L", big.size, 0)
    circle(ImageDraw.Draw(hl), x - r * 0.35, cy - r * 0.4, r * 0.22, fill=230)
    hw = Image.new("RGBA", big.size, (255, 255, 255, 255)); hw.putalpha(hl.filter(ImageFilter.GaussianBlur(0.5 * SS)))
    big.alpha_composite(hw)


BALL_RED = [(0, (0xFF, 0x9C, 0x8E)), (0.3, (0xD8, 0x26, 0x34)), (1, (0x5A, 0x08, 0x10))]
BALL_GOLD = [(0, (0xFF, 0xF1, 0xC4)), (0.3, (0xE0, 0xA8, 0x3C)), (1, (0x6A, 0x44, 0x12))]
BALL_SILVER = [(0, (0xFF, 0xFF, 0xFF)), (0.35, (0xBF, 0xCC, 0xD8)), (1, (0x4A, 0x56, 0x62))]


def star_pts(cx, cy, r_out, r_in, n=5, rot=0.0):
    pts = []
    for k in range(2 * n):
        a = rot + k * math.pi / n
        r = r_out if k % 2 == 0 else r_in
        pts.append(P(cx + r * math.sin(a), cy - r * math.cos(a)))
    return pts


def holly(big, cx, cy, scale=1.0):
    """Two holly leaves and three berries, the sprig's centre at (cx, cy)."""
    leaf_g = gradient(big.size, HOLLY)
    for side in (-1, 1):
        pts = []
        L, Wd, n = 26 * scale, 9 * scale, 5
        tilt = side * 0.42
        for k in range(n * 2 + 1):                     # spiky edge along one side, then back
            t = k / (n * 2)
            r = Wd * math.sin(math.pi * t) * (1.0 if k % 2 == 0 else 0.62)
            pts.append((t * L, -r))
        for k in range(n * 2, -1, -1):
            t = k / (n * 2)
            r = Wd * math.sin(math.pi * t) * (1.0 if k % 2 == 0 else 0.62)
            pts.append((t * L, r))
        ca, sa = math.cos(tilt * side), math.sin(tilt * side)
        poly_pts = []
        for x, y in pts:
            ux, uy = side * x, y                       # leaf along +x or -x
            rx, ry = ux * ca - uy * sa, ux * sa + uy * ca
            poly_pts.append(P(cx + rx, cy + ry))
        fill(big, lambda d, pp=poly_pts: d.polygon(pp, fill=255), leaf_g)
        vein = [(cx, cy), (cx + side * 22 * scale * ca, cy + side * 22 * scale * sa)]
        lines(big, [(vein[0], vein[1])], (0x9F, 0xC8, 0x8E), 0.7, 150)
    for bx, by in ((-4.5, -3), (4.5, -3), (0, 4)):
        x, y, r = cx + bx * scale, cy + by * scale, 4.6 * scale
        bg = Image.new("RGB", (32, 32))
        for yy in range(32):
            for xx in range(32):
                t = min(1.0, math.hypot(xx - 11, yy - 10) / 22)
                bg.putpixel((xx, yy), lerp_stops([(0, (0xFF, 0x8A, 0x7E)), (0.35, RED), (1, RED_D)], t))
        sp = Image.new("RGBA", big.size, (0, 0, 0, 0))
        sp.paste(bg.resize((int(2 * r * SS), int(2 * r * SS)), Image.BILINEAR), (int((x - r) * SS), int((y - r) * SS)))
        mk = Image.new("L", big.size, 0)
        circle(ImageDraw.Draw(mk), x, y, r, fill=255)
        sp.putalpha(mk)
        big.alpha_composite(sp)


def plate(title="ADVENT RING"):
    big = dial_base()
    ring(big, C, C, 118, 0.8, LUME, 90)

    shadow = Image.new("L", big.size, 0)
    sd = ImageDraw.Draw(shadow)
    for h in (1, 2, 4, 5, 6, 7, 8, 10, 11):
        a = h * math.pi / 6
        sd.polygon(poly([(C - 6 + 2, 42 + 3), (C + 2, 36 + 3), (C + 6 + 2, 42 + 3), (C + 6 + 2, 76 + 3), (C + 2, 80 + 3), (C - 6 + 2, 76 + 3)], a), fill=180)
    sd.polygon(star_pts(C + 2, 58 + 3, 23, 9.5), fill=180)
    shadow = shadow.filter(ImageFilter.GaussianBlur(2.4 * SS))
    sl = Image.new("RGBA", big.size, (0, 0, 0, 255))
    sl.putalpha(shadow)
    big.alpha_composite(sl)
    steelL = gradient(big.size, STEEL_L, diagonal=False)
    steelD = gradient(big.size, STEEL_D, diagonal=False)
    for h in (1, 2, 4, 5, 6, 7, 8, 10, 11):
        a = h * math.pi / 6
        fill(big, lambda d, a=a: d.polygon(poly([(C, 36), (C - 6, 42), (C - 6, 76), (C, 80)], a), fill=255), steelL)
        fill(big, lambda d, a=a: d.polygon(poly([(C, 36), (C + 6, 42), (C + 6, 76), (C, 80)], a), fill=255), steelD)
        fill(big, lambda d, a=a: d.polygon(poly([(C - 1.6, 46), (C + 1.6, 46), (C + 1.6, 70), (C - 1.6, 70)], a), fill=255), LUME)
    # The star at 12, in the Tagesring's amber gold, with a lighter facet on its left half.
    amber = gradient(big.size, AMBER)
    fill(big, lambda d: d.polygon(star_pts(C, 58, 24, 10), fill=255), (0x3A, 0x2A, 0x10))
    fill(big, lambda d: d.polygon(star_pts(C, 58, 22.5, 9.2), fill=255), amber)
    facet = Image.new("L", big.size, 0)
    ImageDraw.Draw(facet).polygon(star_pts(C, 58, 22.5, 9.2), fill=255)
    half = Image.new("L", big.size, 0)
    ImageDraw.Draw(half).rectangle([0, 0, C * SS, W * SS], fill=110)
    from PIL import ImageChops
    hl = Image.new("RGBA", big.size, (0xFF, 0xF4, 0xD0, 255))
    hl.putalpha(ImageChops.multiply(facet, half))
    big.alpha_composite(hl)
    fill(big, lambda d: circle(d, C, 58, 2.2, fill=255), (0xFF, 0xFA, 0xE8))

    # The window at 9: the same bezel; the snowflake that swings in it is clock_static1.png.
    hx, hy = 128, 233
    win = Image.new("RGBA", big.size, (0, 0, 0, 0))
    wg = Image.new("RGB", (64, 64))
    for y in range(64):
        for x in range(64):
            wg.putpixel((x, y), lerp_stops([(0, (0x10, 0x1C, 0x2C)), (1, (0x04, 0x07, 0x0C))], min(1.0, math.hypot(x - 32, y - 26) / 40)))
    wimg = Image.new("RGBA", big.size, (0, 0, 0, 0))
    wimg.paste(wg.resize((92 * SS, 92 * SS), Image.BILINEAR), ((hx - 46) * SS, (hy - 46) * SS))
    clip = Image.new("L", big.size, 0)
    circle(ImageDraw.Draw(clip), hx, hy, 46, fill=255)
    wimg.putalpha(clip)
    big.alpha_composite(wimg)
    bez = Image.new("L", big.size, 0)
    ImageDraw.Draw(bez).ellipse([(hx - 47) * SS, (hy - 47) * SS, (hx + 47) * SS, (hy + 47) * SS], outline=255, width=4 * SS)
    bl = amber.convert("RGBA"); bl.putalpha(bez); big.alpha_composite(bl)
    ring(big, hx, hy, 51, 1, (0x3A, 0x2A, 0x10))
    for sx, sy in ((128, 185), (169.6, 257), (86.4, 257)):
        fill(big, lambda d, sx=sx, sy=sy: circle(d, sx, sy, 3, fill=255), (0xE4, 0x2A, 0x36))
        ring(big, sx, sy, 3, 0.6, RED_D)

    # The date window, as on the Tagesring.
    fill(big, lambda d: d.rounded_rectangle([P(284, 205), P(394, 261)], radius=12 * SS, fill=255), (0x3A, 0x2A, 0x10))
    fill(big, lambda d: d.rounded_rectangle([P(287, 208), P(391, 258)], radius=10 * SS, fill=255), amber)
    dg = Image.new("RGB", (4, 64))
    for y in range(64):
        for x in range(4):
            dg.putpixel((x, y), lerp_stops([(0, (0x05, 0x07, 0x0A)), (1, (0x14, 0x1B, 0x24))], y / 63))
    dimg = Image.new("RGBA", big.size, (0, 0, 0, 0))
    dimg.paste(dg.resize((96 * SS, 42 * SS), Image.BILINEAR), (291 * SS, 212 * SS))
    fill(big, lambda d: d.rounded_rectangle([P(291, 212), P(387, 254)], radius=8 * SS, fill=255), dimg)

    holly(big, C, 334, 1.45)
    # Two baubles on threads from the railway track, either side of the star: at 11:30 and
    # 12:30, between the star and the indices at 11 and 1.
    bauble(big, C - 50, 54, 12, 10, BALL_RED)
    bauble(big, C + 50, 54, 19, 9, BALL_GOLD)

    text_spaced(big, title, C, 110, 14, 600, LUME, 4.5)
    text_spaced(big, "CHRONOMETER", C, 129, 12, 500, (0xB6, 0xC4, 0xB4), 3)
    return big.resize((W, W), Image.LANCZOS).convert("RGBA")


# ---- the snowflake (clock_static1.png), swung by the firmware like the balance wheel -----------
def snowflake():
    hx, hy = 128, 233
    big = Image.new("RGBA", (W * SS, W * SS), (0, 0, 0, 0))
    m = Image.new("L", big.size, 0)
    d = ImageDraw.Draw(m)
    for k in range(6):
        a = k * math.pi / 3
        ex, ey = hx + 31 * math.sin(a), hy - 31 * math.cos(a)
        d.line([P(hx, hy), P(ex, ey)], fill=255, width=int(3 * SS))
        for t, bl in ((0.45, 10), (0.72, 7)):
            bx, by = hx + 31 * t * math.sin(a), hy - 31 * t * math.cos(a)
            for s in (-1, 1):
                b = a + s * math.pi / 4
                d.line([P(bx, by), P(bx + bl * math.sin(b), by - bl * math.cos(b))], fill=255, width=int(2.2 * SS))
        d.ellipse([(ex - 2.6) * SS, (ey - 2.6) * SS, (ex + 2.6) * SS, (ey + 2.6) * SS], fill=255)
    d.polygon(star_pts(hx, hy, 9, 4.5, 6), fill=255)
    frost = gradient(big.size, FROST)
    glow = m.filter(ImageFilter.GaussianBlur(2.2 * SS))
    gl = Image.new("RGBA", big.size, (0xB8, 0xD8, 0xF0, 255)); gl.putalpha(Image.eval(glow, lambda v: int(v * 0.45)))
    big.alpha_composite(gl)
    fl = frost.convert("RGBA"); fl.putalpha(m); big.alpha_composite(fl)
    dd = ImageDraw.Draw(big)
    circle(dd, hx, hy, 3.2, fill=(0x2A, 0x1C, 0x0C, 255))
    circle(dd, hx, hy, 1.8, fill=RED + (255,))
    im = big.resize((W, W), Image.LANCZOS)
    r = 36
    return im.crop((hx - r, hy - r, hx + r + 1, hy + r + 1)), r, r


# ---- hands: the Tagesring's, with a Christmas-red second hand ------------------------------------
def hand_layers(kind):
    if kind != "second":
        return T.hand_layers(kind)
    big = Image.new("RGBA", (W * SS, W * SS), (0, 0, 0, 0))
    amber = gradient(big.size, AMBER)
    lines(big, [((C, 286), (C, 40))], RED, 1.8, 255)
    fill(big, lambda d: d.polygon(star_pts(C, 270, 10, 4.2), fill=255), amber)       # star counterweight
    fill(big, lambda d: circle(d, C, 66, 4.5, fill=255), (0, 0, 0))
    ring(big, C, 66, 4.5, 2, RED)
    fill(big, lambda d: circle(d, C, C, 12, fill=255), amber)
    ring(big, C, C, 12, 1, (0x2A, 0x1C, 0x0C))
    fill(big, lambda d: circle(d, C, C, 6, fill=255), (0x1A, 0x12, 0x08))
    fill(big, lambda d: circle(d, C, C, 2.6, fill=255), RED)
    return big.resize((W, W), Image.LANCZOS)


def splash():
    T.dial_base = dial_base                   # the badge, on the green dial
    T.text_spaced_orig = getattr(T, "text_spaced_orig", T.text_spaced)
    def no_name(base, text, *a, **k):
        if text == "TECHTOBI":
            return T.text_spaced_orig(base, "FROHE WEIHNACHTEN", *a[:2], 13, *a[3:4], LUME, 3.2)
        return T.text_spaced_orig(base, text, *a, **k)
    T.text_spaced = no_name
    try:
        return T.splash()
    finally:
        T.text_spaced = T.text_spaced_orig


# ---- the radar's reindeer and Santa's sleigh ------------------------------------------------------
BROWN = [(0, (0xC8, 0x8A, 0x4E)), (1, (0x6A, 0x3E, 0x1A))]


def _outline(im, k=3):
    """A dark rim round a sprite, so it reads on the green dial and over rain."""
    a = im.getchannel("A")
    rim = a.filter(ImageFilter.MaxFilter(k * 2 + 1))
    out = Image.new("RGBA", im.size, (0x08, 0x10, 0x0C, 255)); out.putalpha(Image.eval(rim, lambda v: int(v * 0.85)))
    out.alpha_composite(im)
    return out


def reindeer_into(big, ox, oy, s, red_nose=False):
    """A reindeer in flight, facing right, its body's centre at (ox, oy) in 4x px, size s."""
    def Q(x, y): return (ox + x * s, oy + y * s)
    d = ImageDraw.Draw(big)
    brown = gradient((big.width, big.height), BROWN, diagonal=False).convert("RGBA")
    m = Image.new("L", big.size, 0); md = ImageDraw.Draw(m)
    md.ellipse([*Q(-11, -6), *Q(11, 6)], fill=255)                                  # body
    md.polygon([Q(6, -3), Q(11, -12), Q(15, -11), Q(12, 2)], fill=255)              # neck
    md.ellipse([*Q(10, -16), *Q(19, -9.5)], fill=255)                                # head
    md.polygon([Q(16, -15), Q(22, -12.5), Q(21, -10), Q(16, -10)], fill=255)        # muzzle
    for (x0, y0, x1, y1) in ((7, 3, 16, 9), (6, 4, 14, 11), (-7, 3, -16, 8), (-8, 4, -17, 10)):   # legs, stretched
        md.line([Q(x0, y0), Q(x1, y1)], fill=255, width=int(2.2 * s))
    md.polygon([Q(12, -16), Q(13.5, -20), Q(15, -15.5)], fill=255)                  # ear
    brown.putalpha(m); big.alpha_composite(brown)
    belly = Image.new("L", big.size, 0)
    ImageDraw.Draw(belly).ellipse([*Q(-8, 0), *Q(8, 6)], fill=120)
    bl = Image.new("RGBA", big.size, (0xF2, 0xE2, 0xC8, 255)); bl.putalpha(Image.composite(belly, Image.new("L", big.size, 0), m)); big.alpha_composite(bl)
    d.ellipse([*Q(-13.5, -5), *Q(-9.5, -1)], fill=(0xF4, 0xEE, 0xE2, 255))         # tail
    ant = (0xE8, 0xD2, 0xA8, 255)
    w = int(1.4 * s)
    for pts in ([(13, -16), (10, -22), (5, -25)], [(11.2, -20), (13, -25)], [(8, -23.5), (8.5, -28)],
                [(15, -16), (14, -21), (10, -26)], [(14.3, -20), (17, -24)]):
        d.line([Q(*q) for q in pts], fill=ant, width=w, joint="curve")
    d.ellipse([*Q(14.3, -14.5), *Q(16, -12.8)], fill=(0x10, 0x0A, 0x06, 255))     # eye
    if red_nose:
        glow = Image.new("L", big.size, 0)
        ImageDraw.Draw(glow).ellipse([*Q(18.5, -15), *Q(25.5, -8)], fill=200)
        gl = Image.new("RGBA", big.size, (0xFF, 0x30, 0x30, 255)); gl.putalpha(glow.filter(ImageFilter.GaussianBlur(2.2 * s))); big.alpha_composite(gl)
        d.ellipse([*Q(20, -13.6), *Q(23.4, -10.2)], fill=(0xFF, 0x2A, 0x2A, 255))
    else:
        d.ellipse([*Q(20.6, -13), *Q(22.8, -10.8)], fill=(0x1A, 0x10, 0x0A, 255))
    for (x1, y1) in ((16, 9), (14, 11), (-16, 8), (-17, 10)):                       # hooves
        d.ellipse([*Q(x1 - 1.2, y1 - 1.2), *Q(x1 + 1.2, y1 + 1.2)], fill=(0x2A, 0x1C, 0x10, 255))


def reindeer_sprite(red_nose=False):
    big = Image.new("RGBA", (64 * SS, 48 * SS), (0, 0, 0, 0))
    reindeer_into(big, 28 * SS, 30 * SS, SS, red_nose)
    im = _outline(big.resize((64, 48), Image.LANCZOS), 1)
    return im.crop(im.getchannel("A").getbbox())


def sleigh_sprite(k=1):
    """Santa in his sleigh, pulled by two reindeer, Rudolph leading. Facing right."""
    S2 = SS * k
    big = Image.new("RGBA", (int(120 * S2), int(56 * S2)), (0, 0, 0, 0))
    def Q(x, y): return (x * S2, y * S2)
    d = ImageDraw.Draw(big)
    reindeer_into(big, 66 * S2, 34 * S2, S2 * 0.8, False)                         # the second one
    reindeer_into(big, 96 * S2, 30 * S2, S2 * 0.8, True)                          # Rudolph, ahead
    gold = (0xF0, 0xC0, 0x5A, 255)
    d.line([Q(36, 32), Q(60, 33), Q(88, 29)], fill=gold, width=int(1.0 * S2))   # reins
    # sack, Santa, sleigh
    d.ellipse([*Q(4, 14), *Q(17, 30)], fill=(0x7A, 0x4E, 0x2A, 255))
    d.polygon([Q(8, 15), Q(10.5, 9), Q(13, 15)], fill=(0x7A, 0x4E, 0x2A, 255))
    d.ellipse([*Q(14, 16), *Q(30, 32)], fill=(0xD0, 0x1E, 0x2C, 255))          # Santa's coat
    d.ellipse([*Q(18.5, 8), *Q(26.5, 16)], fill=(0xF2, 0xC8, 0xA8, 255))        # face
    d.chord([*Q(17.5, 9), *Q(27.5, 22)], 0, 180, fill=(0xFA, 0xFA, 0xF6, 255))  # beard
    d.polygon([Q(18, 10), Q(27, 10), Q(31, 2)], fill=(0xD0, 0x1E, 0x2C, 255))    # hat
    d.ellipse([*Q(29.5, 0.5), *Q(33, 4)], fill=(0xFA, 0xFA, 0xF6, 255))         # pompom
    d.rectangle([*Q(17.5, 9), *Q(27.5, 11.5)], fill=(0xFA, 0xFA, 0xF6, 255))    # fur trim
    d.polygon([Q(2, 24), Q(32, 24), Q(38, 16), Q(41, 17), Q(36, 34), Q(6, 34)], fill=(0xB8, 0x16, 0x22, 255))
    d.line([Q(4, 30), Q(34, 30)], fill=gold, width=int(1.2 * S2))
    d.line([Q(0, 38), Q(38, 38), Q(43, 34), Q(42, 31)], fill=gold, width=int(1.6 * S2), joint="curve")   # runner
    for x in (8, 30):
        d.line([Q(x, 34), Q(x, 38)], fill=gold, width=int(1.2 * S2))
    im = _outline(big.resize((int(120 * k), int(56 * k)), Image.LANCZOS), max(1, round(k)))
    return im.crop(im.getchannel("A").getbbox())


# ---- the forecast page ------------------------------------------------------------------------
# The firmware draws its own day ring at r 214 and the text, so the plate is the clock's dial
# (r 202) with a holly sprig below tomorrow's capsule. The sun and moon are faint like the
# firmware's own symbols (alpha at most about a third), because the temperature sits on them.
SKY_ALPHA = 0.36


def forecast_plate():
    big = dial_base(202)
    holly(big, C, 404, 0.8)
    return big.resize((W, W), Image.LANCZOS).convert("RGBA")


def _faint(im, k=SKY_ALPHA):
    a = im.getchannel("A").point(lambda v: int(v * k))
    im = im.copy(); im.putalpha(a)
    return im.crop(a.getbbox())


def forecast_sun():
    """In place of the sun: a low golden glow behind the temperature, and a reindeer leaping
    past it at the upper right, where the digits leave room. The firmware centres the picture
    on the sun's place, so the canvas is symmetric about that point."""
    NW, NH = 360, 300
    big = Image.new("RGBA", (NW * SS, NH * SS), (0, 0, 0, 0))
    glow = Image.new("L", big.size, 0)
    circle(ImageDraw.Draw(glow), NW / 2, NH / 2, 86, fill=255)
    gl = Image.new("RGBA", big.size, (0xF5, 0xB3, 0x42, 255))
    gl.putalpha(Image.eval(glow.filter(ImageFilter.GaussianBlur(24 * SS)), lambda v: int(v * 0.30)))
    big.alpha_composite(gl)
    deer = Image.new("RGBA", big.size, (0, 0, 0, 0))
    reindeer_into(deer, (NW / 2 + 104) * SS, (NH / 2 + 6) * SS, 2.5 * SS)
    deer.putalpha(deer.getchannel("A").point(lambda v: int(v * 0.78)))
    big.alpha_composite(deer)
    return big.resize((NW, NH), Image.LANCZOS)


def forecast_moon():
    """In place of the moon: a full moon with Santa's sleigh crossing it in silhouette."""
    N = 260
    big = Image.new("RGBA", (N * SS, N * SS), (0, 0, 0, 0))
    halo = Image.new("L", big.size, 0)
    circle(ImageDraw.Draw(halo), N / 2, N / 2, 96, fill=200)
    hl = Image.new("RGBA", big.size, (0x9F, 0xB8, 0xE0, 255)); hl.putalpha(halo.filter(ImageFilter.GaussianBlur(14 * SS)))
    big.alpha_composite(hl)
    g = Image.new("RGB", (64, 64))
    for yy in range(64):
        for xx in range(64):
            g.putpixel((xx, yy), lerp_stops([(0, (0xF4, 0xF1, 0xE4)), (0.7, (0xC8, 0xCF, 0xDC)), (1, (0x8E, 0x9C, 0xB8))],
                                            min(1.0, math.hypot(xx - 26, yy - 24) / 44)))
    disc = g.resize((int(170 * SS), int(170 * SS)), Image.BILINEAR).convert("RGBA")
    dm = Image.new("L", disc.size, 0); circle(ImageDraw.Draw(dm), 85, 85, 85, fill=255)
    disc.putalpha(dm)
    big.alpha_composite(disc, (int((N / 2 - 85) * SS), int((N / 2 - 85) * SS)))
    for cx, cy, r in ((112, 104, 13), (150, 150, 9), (100, 160, 7), (158, 98, 6)):   # maria, faint
        cm = Image.new("L", big.size, 0); circle(ImageDraw.Draw(cm), cx, cy, r, fill=40)
        cl = Image.new("RGBA", big.size, (0x6A, 0x78, 0x92, 255)); cl.putalpha(cm.filter(ImageFilter.GaussianBlur(3 * SS))); big.alpha_composite(cl)
    sl = sleigh_sprite(1.9)
    shadow = Image.new("RGBA", sl.size, (0x0A, 0x14, 0x10, 255)); shadow.putalpha(sl.getchannel("A"))
    sb = Image.new("RGBA", (N, N), (0, 0, 0, 0)); sb.alpha_composite(shadow, (N // 2 - sl.width // 2 + 6, N // 2 - sl.height // 2 + 4))
    im = big.resize((N, N), Image.LANCZOS)
    im.alpha_composite(sb)
    return _faint(im, 0.42)


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    plate().save(os.path.join(out, "clock_plate.png"), optimize=True)
    plate("ADVENTSRING").save(os.path.join(out, "clock_plate_de.png"), optimize=True)
    splash().save(os.path.join(out, "splash.png"), optimize=True)
    forecast_plate().save(os.path.join(out, "forecast_plate.png"), optimize=True)
    forecast_sun().save(os.path.join(out, "forecast_sun.png"), optimize=True)
    forecast_moon().save(os.path.join(out, "forecast_moon.png"), optimize=True)
    RIM = 230
    plain = dial_base(RIM)
    menu = plain.resize((W, W), Image.LANCZOS).convert("RGBA")       # radar, weather, livecam
    for name in ("radar_plate", "weather_plate", "livecam_plate"):
        menu.save(os.path.join(out, name + ".png"), optimize=True)
    # The menus get baubles along the top, where the wheel of words leaves room.
    deco = plain.copy()
    for ang, length, r, stops in ((-38, 10, 7, BALL_SILVER), (-17, 22, 8.5, BALL_RED), (0, 12, 7, BALL_GOLD),
                                  (17, 24, 8.5, BALL_RED), (38, 9, 7, BALL_SILVER)):
        a = math.radians(ang)
        bauble(deco, C + 212 * math.sin(a), C - 212 * math.cos(a), length, r, stops)
    deco = deco.resize((W, W), Image.LANCZOS).convert("RGBA")
    for name in ("settings_plate", "menu_plate"):
        deco.save(os.path.join(out, name + ".png"), optimize=True)
    # On the glass a reindeer is about the size of an airliner's symbol and the sleigh twice that.
    def scaled(im, width):
        return im.resize((width, round(im.height * width / im.width)), Image.LANCZOS)
    scaled(reindeer_sprite(), 36).save(os.path.join(out, "radar_blip_reindeer.png"), optimize=True)
    scaled(reindeer_sprite(True), 40).save(os.path.join(out, "radar_blip_rudolph.png"), optimize=True)
    scaled(sleigh_sprite(), 80).save(os.path.join(out, "radar_blip_sleigh.png"), optimize=True)
    rings = Image.new("RGBA", (W * SS, W * SS), (0, 0, 0, 0))
    for r in (68, 136, 204):
        ring(rings, C, C, r, 1.1, LUME, 72)
    lines(rings, [((C, C - 206), (C, C + 206)), ((C - 206, C), (C + 206, C))], LUME, 1, 36)
    rings = rings.resize((W, W), Image.LANCZOS)
    frame_mask = Image.new("L", (W * SS, W * SS), 0)
    fd = ImageDraw.Draw(frame_mask)
    fd.rectangle([0, 0, W * SS, W * SS], fill=255)
    circle(fd, C, C, RIM - 19, fill=0)
    frame_mask = frame_mask.resize((W, W), Image.LANCZOS)
    frame = menu.copy(); frame.putalpha(frame_mask)
    rings.alpha_composite(frame)
    rings.save(os.path.join(out, "radar_rings.png"), optimize=True)
    pivots = {}
    for kind in ("hour", "minute", "second"):
        full = hand_layers(kind)
        shadow = T.shadow_of(full)
        box = T.crop_box(shadow, 2)
        full.crop(box).save(os.path.join(out, f"clock_hand_{kind}.png"), optimize=True)
        shadow.crop(box).save(os.path.join(out, f"clock_shadow_{kind}.png"), optimize=True)
        pivots[kind] = {"pivotX": C - box[0], "pivotY": C - box[1]}
    flake, wx, wy = snowflake()
    flake.save(os.path.join(out, "clock_static1.png"), optimize=True)
    pivots["static1"] = {"pivotX": wx, "pivotY": wy, "centerX": 128, "centerY": 233}
    print(json.dumps(pivots))


if __name__ == "__main__":
    main()
