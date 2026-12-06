"""Rheintal: the scene and the clock. Seen from the left bank across the Rhine to the
Siebengebirge: the Drachenfels with its castle ruin and Schloss Drachenburg on the slope, the
Petersberg with its hotel, the Ölberg behind, Königswinter along the bank, a white excursion
boat and a barge on the river. The ring is Drachenfels trachyte with its white sanidine
crystals, basalt blocks at the hours; the hands are Rhine gold with a dragon's-tail tip, the
seconds a glint of Rheingold round the ring, and the date stands on a Rhine kilometre board."""
import math, os, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
W, C, S = 466, 233, 3
N, CC = W * S, C * S
R_DIAL = 205

TRACHYT = (176, 166, 148); TRACHYT_HI = (198, 188, 170); TRACHYT_LO = (146, 136, 120)
BASALT = (52, 54, 58); BASALT_HI = (88, 90, 96)
GOLD = (226, 184, 92); GOLD_HI = (252, 222, 150); GOLD_LO = (150, 108, 44)
CREAM = (248, 242, 226); INK = (24, 22, 20)
RHINE = (40, 74, 88); SANDSTONE = (222, 204, 166); SLATE = (74, 84, 104)

yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
RR = np.hypot(xx - CC, yy - CC)
BANK = 296            # the waterline, in 466 units


def playfair(px, wt='Bold'):
    f = ImageFont.truetype(os.path.join(HERE, 'fonts', 'PlayfairDisplay[wght].ttf'), int(px * S)); f.set_variation_by_name(wt); return f


def sans(px, wt='SemiBold'):
    f = ImageFont.truetype(os.path.join(HERE, 'fonts', 'SourceSans3[wght].ttf'), int(px * S)); f.set_variation_by_name(wt); return f


def shadow_text(im, xy, txt, f, fill, blur=2.5, a=170):
    sh = Image.new('RGBA', im.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).text((xy[0], xy[1] + 1.5 * S), txt, font=f, fill=(0, 0, 0, a), anchor='mm')
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(blur * S)))
    ImageDraw.Draw(im).text(xy, txt, font=f, fill=fill, anchor='mm')


def shade(c, k): return tuple(max(0, min(255, int(v * k))) for v in c)


def mix(a, b, t): return tuple(int(a[i] * (1 - t) + b[i] * t) for i in range(3))


def sky(night):
    t = np.clip(yy / (BANK * S), 0, 1)[..., None]
    stops = ([(0.0, (4, 8, 22)), (0.6, (14, 22, 48)), (1.0, (38, 40, 66))] if night else
             [(0.0, (28, 62, 116)), (0.45, (88, 138, 190)), (0.78, (196, 200, 204)), (1.0, (238, 214, 182))])
    img = np.zeros((N, N, 3), np.float32)
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        w = np.clip((t - t0) / (t1 - t0), 0, 1); seg = (t >= t0) & (t <= t1)
        img = np.where(seg, np.array(c0, np.float32) * (1 - w) + np.array(c1, np.float32) * w, img)
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGBA')
    if night:
        d = ImageDraw.Draw(im); rnd = random.Random(3)
        for _ in range(110):     # stars, kept dim: on AMOLED a white dot on black shouts
            x = rnd.uniform(0.05, 0.95) * N; y = rnd.uniform(0.05, 0.5) ** 1.3 * N
            b = rnd.uniform(0.35, 1.0); r = (0.5 + 0.7 * b ** 3) * S
            d.ellipse([x - r, y - r, x + r, y + r], fill=(220, 225, 240, int(140 * b)))
        mx, my, mr = 0.24 * N, 0.25 * N, 13 * S
        moon = Image.new('L', (N, N), 0); md = ImageDraw.Draw(moon)
        md.ellipse([mx - mr, my - mr, mx + mr, my + mr], fill=255)
        md.ellipse([mx - mr + 8 * S, my - mr - 3 * S, mx + mr + 8 * S, my + mr - 3 * S], fill=0)
        im.paste(Image.new('RGBA', (N, N), (240, 232, 208, 255)), (0, 0), moon.filter(ImageFilter.GaussianBlur(0.6 * S)))
    else:          # a few fair-weather clouds over the hills
        cl = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(cl); rnd = random.Random(8)
        for cx, cy, n in ((95, 150, 7), (385, 128, 6), (250, 64, 4)):
            for _ in range(n):
                x = (cx + rnd.uniform(-22, 22)) * S; y = (cy + rnd.uniform(-4, 4)) * S; r = rnd.uniform(6, 11) * S
                d.ellipse([x - r * 1.6, y - r, x + r * 1.6, y + r * 0.6], fill=(250, 244, 236, 120))
        im.alpha_composite(cl.filter(ImageFilter.GaussianBlur(3 * S)))
    return im


def ridge(ctrl, seed, rough=2.0, floor=BANK + 2):
    """A hill silhouette through control points, roughened, closed down to the bank."""
    rnd = random.Random(seed); ph = [rnd.uniform(0, 6.28) for _ in range(3)]
    pts = []
    for (x0, y0), (x1, y1) in zip(ctrl, ctrl[1:]):
        for i in range(int(x1 - x0)):
            t = i / (x1 - x0); t = t * t * (3 - 2 * t)
            x = x0 + i; y = y0 + (y1 - y0) * t
            y += rough * (0.6 * math.sin(x / 7 + ph[0]) + 0.3 * math.sin(x / 2.3 + ph[1]) + 0.25 * math.sin(x / 1.1 + ph[2]))
            pts.append((x * S, y * S))
    pts.append((ctrl[-1][0] * S, ctrl[-1][1] * S))
    pts += [(ctrl[-1][0] * S, floor * S), (ctrl[0][0] * S, floor * S)]
    return pts


def hill(im, ctrl, seed, col, night, trees=True, rough=2.0, haze=0.0):
    m = Image.new('L', (N, N), 0); ImageDraw.Draw(m).polygon(ridge(ctrl, seed, rough), fill=255)
    lay = Image.new('RGBA', (N, N), col + (255,))
    if trees:      # a wooded hillside: crowns in a few shades, lit from the west (the viewer's back)
        d = ImageDraw.Draw(lay); rnd = random.Random(seed + 1); ma = np.asarray(m)
        ys, xs = np.nonzero(ma[::6, ::6]); idx = list(range(len(xs))); rnd.shuffle(idx)
        for k in idx[: len(idx) // 2]:
            x, y = xs[k] * 6, ys[k] * 6; r = rnd.uniform(2.2, 4.2) * S
            c = shade(col, rnd.uniform(0.88, 1.12))
            if not night and rnd.random() < 0.12: c = mix(c, (170, 130, 60), 0.45)     # a touch of autumn
            d.ellipse([x - r, y - r * 0.85, x + r, y + r * 0.85], fill=c)
            d.arc([x - r, y - r * 0.85, x + r, y + r * 0.85], 200, 300, fill=shade(c, 1.15), width=max(1, S // 2))
    if haze:
        hz = Image.new('RGBA', (N, N), ((150, 170, 196) if not night else (24, 30, 48)) + (int(255 * haze),))
        lay.alpha_composite(hz)
    im.paste(lay, (0, 0), m)
    return m


def ruin(d, night, glow, S=S * 1.45):      # drawn a size larger than life, so it reads on a watch face
    """Burg Drachenfels: the stump of the keep with a broken top, a wall and an arch."""
    x, b = 331 * N // W, 172 * N // W          # the summit, in the scene's own scale
    st = TRACHYT if not night else (70, 64, 58)
    lo = shade(st, 0.78)
    d.polygon([(x - 8 * S, b), (x - 8 * S, b - 22 * S), (x - 5 * S, b - 26 * S), (x - 2 * S, b - 23 * S), (x + 1 * S, b - 29 * S),
               (x + 5 * S, b - 25 * S), (x + 8 * S, b - 27 * S), (x + 8 * S, b)], fill=st)
    d.rectangle([x + 3 * S, b - 26 * S, x + 8 * S, b], fill=lo)
    d.rounded_rectangle([x - 3 * S, b - 18 * S, x, b - 10 * S], radius=int(1.5 * S), fill=(30, 28, 30))
    d.polygon([(x - 22 * S, b + 4 * S), (x - 22 * S, b - 7 * S), (x - 17 * S, b - 9 * S), (x - 12 * S, b - 6 * S), (x - 8 * S, b - 4 * S), (x - 8 * S, b + 4 * S)], fill=st)
    d.rounded_rectangle([x - 19 * S, b - 4 * S, x - 15 * S, b + 2 * S], radius=int(2 * S), fill=(30, 28, 30))
    if night: glow.append((x, b - 12 * S, 32 * S, (255, 206, 140), 0.16, BANK))


def drachenburg(d, night, glow):
    """Schloss Drachenburg half way up: pale sandstone, slate roofs, the tall tower with its spire."""
    x, b = 318 * S, 262 * S
    wall = SANDSTONE if not night else (150, 128, 98)
    roof = SLATE if not night else (36, 40, 52)
    win = (52, 56, 70) if not night else (250, 196, 120)
    d.rectangle([x - 22 * S, b - 18 * S, x + 14 * S, b], fill=wall)                      # the main house
    d.polygon([(x - 24 * S, b - 18 * S), (x + 16 * S, b - 18 * S), (x + 10 * S, b - 27 * S), (x - 18 * S, b - 27 * S)], fill=roof)
    for gx in (-14, 2):                                                                   # stepped gothic gables
        d.polygon([(x + (gx - 5) * S, b - 18 * S), (x + (gx + 5) * S, b - 18 * S), (x + gx * S, b - 31 * S)], fill=wall)
        d.line([x + gx * S, b - 31 * S, x + gx * S, b - 34 * S], fill=roof, width=S)
    d.rectangle([x + 14 * S, b - 12 * S, x + 26 * S, b], fill=shade(wall, 0.9))           # the hall wing
    d.polygon([(x + 13 * S, b - 12 * S), (x + 27 * S, b - 12 * S), (x + 20 * S, b - 19 * S)], fill=roof)
    tx = x - 30 * S                                                                       # the main tower
    d.rectangle([tx - 5 * S, b - 40 * S, tx + 5 * S, b], fill=wall)
    d.rectangle([tx - 6 * S, b - 42 * S, tx + 6 * S, b - 39 * S], fill=shade(wall, 0.85))
    d.polygon([(tx - 6 * S, b - 42 * S), (tx + 6 * S, b - 42 * S), (tx, b - 60 * S)], fill=roof)
    d.line([tx, b - 60 * S, tx, b - 64 * S], fill=GOLD if not night else (150, 120, 70), width=S)
    rnd = random.Random(4)
    for wx, wy in [(-17, -10), (-10, -10), (-3, -10), (4, -10), (10, -10), (-17, -4), (-10, -4), (-3, -4), (4, -4), (18, -6), (22, -6),
                   (-30, -33), (-30, -24), (-30, -15)]:
        lit = (not night) or rnd.random() < 0.6
        c = win if lit else (40, 34, 30)
        d.rectangle([x + (wx - 1.2) * S, b + (wy - 2.2) * S, x + (wx + 1.2) * S, b + (wy + 1.4) * S], fill=c)
    if night:
        glow.append((x - 6 * S, b - 18 * S, 30 * S, (255, 200, 130), 0.20, BANK))         # floodlit, as it is
        glow.append((tx, b - 40 * S, 14 * S, (255, 214, 150), 0.18, BANK))


def petersberg_hotel(d, night, glow):
    x0, x1, y = 98 * S, 152 * S, 205 * S
    wall = (238, 234, 222) if not night else (74, 72, 70)
    d.rectangle([x0, y - 7 * S, x1, y + 1 * S], fill=wall)
    d.rectangle([x0 + 20 * S, y - 11 * S, x0 + 34 * S, y - 7 * S], fill=wall)
    d.polygon([(x0 - 1 * S, y - 7 * S), (x1 + 1 * S, y - 7 * S), (x1 - 2 * S, y - 9 * S), (x0 + 2 * S, y - 9 * S)], fill=SLATE if not night else (30, 32, 40))
    rnd = random.Random(6)
    for i in range(18):
        wx = x0 + (2 + i * 2.9) * S
        lit = night and rnd.random() < 0.55
        d.rectangle([wx, y - 5 * S, wx + 1.2 * S, y - 3 * S], fill=(250, 200, 120) if lit else ((90, 100, 120) if not night else (30, 30, 36)))
        if lit and i % 3 == 0: glow.append((wx, y - 4 * S, 6 * S, (240, 180, 100), 0.16, BANK))


def town(d, night, glow, rnd):
    """Königswinter along the bank: small houses, trees, the church of St. Remigius, lamps."""
    cols = [(232, 222, 204), (214, 196, 170), (190, 120, 90), (226, 214, 190), (168, 150, 128), (236, 230, 214)]
    x = 30
    while x < 440:
        w = rnd.uniform(8, 14); h = rnd.uniform(9, 16)
        if 170 < x < 186:                                                                 # the church
            cx = 178 * S; c = (220, 212, 196) if not night else (64, 60, 58)
            d.rectangle([cx - 4 * S, (BANK - 36) * S, cx + 4 * S, BANK * S], fill=c)
            d.polygon([(cx - 5 * S, (BANK - 36) * S), (cx + 5 * S, (BANK - 36) * S), (cx, (BANK - 52) * S)], fill=SLATE if not night else (28, 30, 38))
            d.rectangle([cx + 4 * S, (BANK - 20) * S, cx + 18 * S, BANK * S], fill=c)
            d.polygon([(cx + 3 * S, (BANK - 20) * S), (cx + 19 * S, (BANK - 20) * S), (cx + 11 * S, (BANK - 27) * S)], fill=SLATE if not night else (28, 30, 38))
            x = 198; continue
        if rnd.random() < 0.25:                                                           # a tree between houses
            r = rnd.uniform(5, 8); c = (52, 84, 46) if not night else (10, 16, 14)
            d.ellipse([x * S, (BANK - 2 * r) * S, (x + 2 * r) * S, BANK * S], fill=c); x += 2 * r - 2; continue
        c = rnd.choice(cols)
        if night: c = shade(c, 0.28)
        X0, X1, Y0 = x * S, (x + w) * S, (BANK - h) * S
        d.rectangle([X0, Y0, X1, BANK * S], fill=c)
        d.polygon([(X0 - 1 * S, Y0), (X1 + 1 * S, Y0), ((x + w / 2) * S, Y0 - 6 * S)], fill=(84, 88, 104) if not night else (22, 24, 32))
        for fy in (0.35, 0.7):
            for fx in (0.3, 0.7):
                lit = night and rnd.random() < 0.35
                wx, wy = X0 + fx * w * S, Y0 + fy * h * S
                d.rectangle([wx - 1 * S, wy - 1.3 * S, wx + 1 * S, wy + 1.3 * S],
                            fill=(250, 196, 110) if lit else ((70, 74, 88) if not night else (24, 24, 30)))
                if lit: glow.append((wx, wy, 5 * S, (240, 170, 80), 0.20, BANK))
        x += w + rnd.uniform(0, 2)
    for lx in range(48, 440, 34):                                                          # the promenade lamps
        X = lx * S; b = (BANK + 1) * S
        d.line([X, b, X, b - 9 * S], fill=(40, 40, 44), width=S)
        d.ellipse([X - 1.4 * S, b - 11 * S, X + 1.4 * S, b - 8.2 * S], fill=(255, 214, 150) if night else (60, 60, 64))
        if night: glow.append((X, b - 9.6 * S, 7 * S, (255, 190, 100), 0.30, BANK))


def boat(night, glow):
    """A white excursion boat heading downstream, and a barge further out. Returns the layer
    and the waterline of each, for their reflections."""
    lay = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
    # the excursion boat
    wl = 322; x0, x1 = 92, 196
    hull = (246, 246, 242) if not night else (92, 94, 100)
    d.polygon([(x0 * S, (wl - 8) * S), (x1 * S, (wl - 8) * S), ((x1 - 8) * S, wl * S), ((x0 + 4) * S, wl * S)], fill=hull)
    d.rectangle([x0 * S, (wl - 9) * S, x1 * S, (wl - 7.5) * S], fill=(30, 64, 110) if not night else (40, 44, 60))
    d.rectangle([(x0 + 10) * S, (wl - 16) * S, (x1 - 14) * S, (wl - 9) * S], fill=hull)
    d.rectangle([(x0 + 22) * S, (wl - 22) * S, (x1 - 30) * S, (wl - 16) * S], fill=hull)
    d.rectangle([(x0 + 20) * S, (wl - 23.5) * S, (x1 - 28) * S, (wl - 22) * S], fill=(30, 64, 110) if not night else (40, 44, 60))
    d.rectangle([(x0 + 44) * S, (wl - 30) * S, (x0 + 50) * S, (wl - 23.5) * S], fill=(34, 36, 40))     # the funnel
    d.line([(x0 + 58) * S, (wl - 23.5) * S, (x0 + 58) * S, (wl - 36) * S], fill=(60, 60, 64), width=S)   # the flag mast
    for row, (ya, xa, xb) in enumerate(((wl - 13, x0 + 13, x1 - 17), (wl - 20, x0 + 25, x1 - 33))):
        n = int((xb - xa) / 4.5)
        for i in range(n):
            wx = (xa + i * 4.5) * S
            d.rectangle([wx, ya * S, wx + 3 * S, (ya + 2.5) * S], fill=(255, 214, 140) if night else (54, 64, 80))
            if night and i % 4 == 1: glow.append((wx, (ya + 1) * S, 5 * S, (255, 200, 120), 0.18, wl))
    if night:
        glow.append(((x0 + 58) * S, (wl - 36) * S, 4 * S, (255, 255, 240), 0.55, wl))        # the masthead light
        glow.append(((x0 + 6) * S, (wl - 12) * S, 4 * S, (255, 60, 50), 0.5, wl))           # port, seen from the left bank
    # the barge, low and long, wheelhouse aft
    wl2 = 314; b0, b1 = 300, 420
    bh = (40, 42, 46) if not night else (16, 16, 20)
    d.polygon([(b0 * S, (wl2 - 5) * S), (b1 * S, (wl2 - 5) * S), ((b1 - 3) * S, wl2 * S), ((b0 + 5) * S, wl2 * S)], fill=bh)
    d.rectangle([(b0 + 10) * S, (wl2 - 8) * S, (b1 - 22) * S, (wl2 - 5) * S], fill=(120, 60, 40) if not night else (34, 22, 20))   # covered hold
    d.rectangle([(b1 - 18) * S, (wl2 - 15) * S, (b1 - 6) * S, (wl2 - 5) * S], fill=(232, 232, 226) if not night else (70, 70, 74))
    d.rectangle([(b1 - 17) * S, (wl2 - 14) * S, (b1 - 7) * S, (wl2 - 11) * S], fill=(54, 64, 80) if not night else (250, 210, 140))
    if night:
        glow.append(((b1 - 12) * S, (wl2 - 12.5) * S, 6 * S, (255, 200, 120), 0.25, wl2))
        glow.append(((b1 - 12) * S, (wl2 - 18) * S, 3.5 * S, (90, 255, 140), 0.55, wl2))   # starboard seen from ahead
    return lay, ((x0, x1, wl), (b0, b1, wl2))


def buoy(d, night):
    """A green channel buoy on the right of the fairway; its light is the one that blinks."""
    x, wl = BUOY[0] * S, BUOY[1] * S
    c = (40, 130, 70) if not night else (14, 40, 24)
    d.polygon([(x - 3.5 * S, wl), (x + 3.5 * S, wl), (x + 1.2 * S, wl - 9 * S), (x - 1.2 * S, wl - 9 * S)], fill=c)
    d.rectangle([x - 0.5 * S, wl - 12 * S, x + 0.5 * S, wl - 9 * S], fill=(40, 40, 40))


BUOY = (306, 352)       # where the buoy floats (466 units); BUOY_LIGHT is its lamp
BUOY_LIGHT = (306, 340)


def light_glow(a, gx, gy, gr, gc, gs, wl):
    """A light and its reflection: on the Rhine a lamp is a long, broken streak, not a ball."""
    g = np.exp(-((xx - gx) ** 2 + (yy - gy) ** 2) / (2 * gr ** 2))[..., None] * gs
    a[..., :3] += (np.array(gc, np.float32) - a[..., :3]) * g
    if wl is None: return          # no streak (the buoy: its blink tile must hold all of its light)
    my = 2 * wl * S - gy
    if my < N:
        below = np.clip((yy - wl * S) / (2 * S), 0, 1)
        streak = np.exp(-((xx - gx) / (gr * 0.45)) ** 2 - ((yy - my) / (gr * 3.2)) ** 2)
        broken = 0.55 + 0.45 * np.sin(yy / (1.3 * S) + gx * 0.01)
        g = (streak * broken * below)[..., None] * gs * 0.9
        a[..., :3] += (np.array(gc, np.float32) - a[..., :3]) * g


def scene(night, buoy_lit=True):
    im = sky(night); glow = []
    far = (112, 136, 172) if not night else (28, 34, 54)
    mid = (84, 112, 104) if not night else (16, 22, 30)
    front = (60, 92, 54) if not night else (10, 16, 16)
    # the Ölberg and Lohrberg, blue with distance
    hill(im, [(70, 250), (130, 220), (180, 186), (210, 172), (236, 177), (268, 198), (300, 208), (340, 200), (384, 214), (432, 228), (470, 240)],
         1, far, night, trees=False, rough=1.2)
    # the Petersberg (flat top, the hotel) and the Wolkenburg
    hill(im, [(160, 296), (182, 252), (206, 226), (228, 216), (252, 230), (280, 256)], 2, mid, night, haze=0.18)
    hill(im, [(14, 296), (40, 264), (72, 230), (94, 209), (158, 206), (182, 218), (202, 244), (222, 296)], 3, mid, night, haze=0.12)
    d = ImageDraw.Draw(im); petersberg_hotel(d, night, glow)
    # the Drachenfels: wooded, the quarried cliff to the river, vines on the lower slope
    ctrl = [(224, 296), (250, 272), (276, 246), (300, 210), (318, 180), (331, 168), (343, 171), (353, 184), (370, 214), (390, 238),
            (412, 258), (436, 278), (470, 292)]
    m = hill(im, ctrl, 4, front, night)
    cliff = Image.new('L', (N, N), 0)
    ImageDraw.Draw(cliff).polygon([(338 * S, 172 * S), (352 * S, 184 * S), (366 * S, 212 * S), (356 * S, 222 * S), (346 * S, 200 * S), (334 * S, 186 * S)], fill=255)
    cliff = Image.fromarray((np.asarray(cliff).astype(np.float32) * np.asarray(m) / 255).astype(np.uint8))
    rock = Image.new('RGBA', (N, N), ((176, 160, 130) if not night else (36, 34, 32)) + (255,))
    rd = ImageDraw.Draw(rock)
    for k in range(40):
        y = (170 + k * 1.4) * S; rd.line([330 * S, y, 370 * S, y + 6 * S], fill=shade((176, 160, 130) if not night else (36, 34, 32), 0.82), width=max(1, S // 2))
    im.paste(rock, (0, 0), cliff.filter(ImageFilter.GaussianBlur(0.8 * S)))
    vine = Image.new('RGBA', (N, N), (0, 0, 0, 0)); vd = ImageDraw.Draw(vine)
    vc = (128, 146, 70) if not night else (18, 26, 18)
    for k in range(-30, 30):
        x0 = (372 + k * 3.2) * S
        vd.line([x0, 228 * S, x0 - 28 * S, 290 * S], fill=vc + (255,), width=max(1, int(1.2 * S)))
    vm = Image.new('L', (N, N), 0)
    ImageDraw.Draw(vm).polygon([(356 * S, 226 * S), (396 * S, 242 * S), (440 * S, 280 * S), (440 * S, 292 * S), (330 * S, 292 * S), (342 * S, 250 * S)], fill=255)
    vm = Image.fromarray((np.asarray(vm).astype(np.float32) * np.asarray(m) / 255 * 0.85).astype(np.uint8))
    im.paste(vine, (0, 0), Image.fromarray(np.minimum(np.asarray(vm), np.asarray(vine)[..., 3])))
    d = ImageDraw.Draw(im)
    drachenburg(d, night, glow)
    ruin(d, night, glow)
    town(d, night, glow, random.Random(5))
    d.rectangle([0, BANK * S, N, (BANK + 3) * S], fill=(120, 112, 100) if not night else (34, 32, 32))   # the quay wall
    # the Rhine: the far bank mirrored, rippled, darkened; broad and green-grey
    a = np.asarray(im).astype(np.float32)
    y0w = (BANK + 3) * S; hgt = N - y0w
    refl = np.zeros((hgt, N, 4), np.float32)
    for y in range(hgt):
        src_y = max(0, BANK * S - 1 - y)
        shift = int(round(2.0 * S * math.sin(y / (1.8 * S)) * (0.3 + y / hgt)))
        refl[y] = np.roll(a[src_y], shift, axis=0)
    refl = np.asarray(Image.fromarray(np.clip(refl, 0, 255).astype(np.uint8)).filter(ImageFilter.BoxBlur(1.6 * S))).astype(np.float32)
    water = np.array(RHINE if not night else (6, 12, 20), np.float32)
    depth = (np.arange(hgt, dtype=np.float32) / hgt)[:, None, None]
    mx_ = (0.55 if not night else 0.62) + 0.3 * depth
    refl[..., :3] = refl[..., :3] * (1 - mx_) + water * mx_
    rnd = random.Random(12)
    for _ in range(260):          # the current: short bright dashes drifting downstream
        x = rnd.uniform(0, N); y = rnd.uniform(0, hgt); L = rnd.uniform(4, 14) * S * (0.4 + y / hgt)
        yi = int(y); c = np.array((190, 210, 214) if not night else (60, 72, 96), np.float32)
        xa, xb = int(max(0, x - L)), int(min(N, x + L))
        refl[yi:yi + max(1, S // 2), xa:xb, :3] = refl[yi:yi + max(1, S // 2), xa:xb, :3] * 0.8 + c * 0.2
    a[y0w:] = refl
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    # the boats, each with its own soft reflection
    lay, lines = boat(night, glow)
    la = np.asarray(lay)
    for x0, x1, wl in lines:
        part = la[(wl - 40) * S: wl * S].copy()
        flip = np.flipud(part).astype(np.float32); flip[..., 3] *= 0.38
        fl = Image.fromarray(flip.astype(np.uint8)).filter(ImageFilter.BoxBlur(1.2 * S))
        tgt = Image.new('RGBA', (N, N), (0, 0, 0, 0)); tgt.paste(fl, (0, wl * S))
        im.alpha_composite(tgt)
    im.alpha_composite(lay)
    d = ImageDraw.Draw(im); buoy(d, night)
    if night:
        a = np.asarray(im).astype(np.float32)
        lights = glow + ([(BUOY_LIGHT[0] * S, BUOY_LIGHT[1] * S, 5 * S, (90, 255, 140), 0.75, None)] if buoy_lit else [])
        for gx, gy, gr, gc, gs, wl in lights:
            light_glow(a, gx, gy, gr, gc, gs, wl)
        im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    return im


def trachyte_ring(night, studs=True):
    """One course of Drachenfels trachyte, 48 blocks, the pale stone the Cologne cathedral was
    built from, flecked with its white sanidine crystals. At every hour a block of Siebengebirge
    basalt carries a stud of Rhine gold."""
    im = Image.new('RGBA', (N, N), (120, 112, 100, 255)); d = ImageDraw.Draw(im)
    rnd = random.Random(11)
    r0, r1 = 206.0, 233.5
    n = 60
    for k in range(n):
        a0 = math.radians(k * 6 - 90 - 2.8); a1 = math.radians(k * 6 - 90 + 2.8)
        hour = k % 5 == 0
        base = BASALT if hour else rnd.choice([TRACHYT, TRACHYT, TRACHYT_HI, TRACHYT_LO, (186, 172, 150)])
        pts = [(CC + r1 * S * math.cos(a0 + (a1 - a0) * t), CC + r1 * S * math.sin(a0 + (a1 - a0) * t)) for t in np.linspace(0, 1, 6)]
        pts += [(CC + r0 * S * math.cos(a0 + (a1 - a0) * t), CC + r0 * S * math.sin(a0 + (a1 - a0) * t)) for t in np.linspace(1, 0, 6)]
        d.polygon(pts, fill=base)
        if not hour:         # sanidine: little white tablets scattered in the grey
            for _ in range(7):
                am = rnd.uniform(a0 + 0.01, a1 - 0.01); rr = rnd.uniform(r0 + 2, r1 - 2) * S
                cx, cy = CC + rr * math.cos(am), CC + rr * math.sin(am)
                L = rnd.uniform(0.8, 2.0) * S; th = rnd.uniform(0, math.pi)
                d.line([cx - L * math.cos(th), cy - L * math.sin(th), cx + L * math.cos(th), cy + L * math.sin(th)], fill=(240, 236, 226), width=max(1, int(0.9 * S)))
        else:                # the basalt's columns, a few fine vertical lines
            am = (a0 + a1) / 2
            for o in (-0.012, 0.0, 0.012):
                d.line([CC + (r0 + 2) * S * math.cos(am + o), CC + (r0 + 2) * S * math.sin(am + o),
                        CC + (r1 - 2) * S * math.cos(am + o), CC + (r1 - 2) * S * math.sin(am + o)], fill=BASALT_HI, width=max(1, S // 2))
    a = np.asarray(im).astype(np.float32)
    sh = np.clip(((CC - xx) + (CC - yy)) / (2 * CC), -1, 1)[..., None]
    a[..., :3] = a[..., :3] * (1 + 0.14 * sh)
    rim = np.clip(1 - np.abs(RR / S - 219.75) / 13.75, 0, 1)[..., None]     # a little roundness to the course
    a[..., :3] = a[..., :3] * (0.82 + 0.18 * rim ** 0.6)
    if night: a *= np.array([0.5, 0.5, 0.58, 1.0], np.float32)
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    for h in range(12 if studs else 0):
        am = math.radians(h * 30 - 90); r = 219.75 * S
        x, y = CC + r * math.cos(am), CC + r * math.sin(am); s = 3.6 * S
        g = GOLD if not night else (170, 140, 80)
        d.ellipse([x - s, y - s, x + s, y + s], fill=shade(g, 0.7))
        d.ellipse([x - s * 0.8, y - s * 0.8, x + s * 0.6, y + s * 0.6], fill=g)
        d.ellipse([x - s * 0.5, y - s * 0.5, x - s * 0.1, y - s * 0.1], fill=GOLD_HI if not night else (210, 190, 140))
    return im


DATE_BOARD = (390, 233)    # the Rhine kilometre board: white, a black edge, black figures


def plate(night, buoy_lit=True):
    base = trachyte_ring(night)
    m = Image.fromarray((np.clip((R_DIAL * S - RR) / (1.2 * S), 0, 1) * 255).astype(np.uint8))
    base.paste(scene(night, buoy_lit), (0, 0), m)
    d = ImageDraw.Draw(base)
    d.ellipse([CC - R_DIAL * S, CC - R_DIAL * S, CC + R_DIAL * S, CC + R_DIAL * S], outline=GOLD if not night else (150, 124, 74), width=int(2.5 * S))
    for h, txt in ((0, '12'), (6, '6')):
        a = math.radians(h * 30 - 90); r = 176 * S
        shadow_text(base, (CC + r * math.cos(a), CC + r * math.sin(a)), txt, playfair(38, 'Black'), CREAM, blur=3, a=170)
    shadow_text(base, (CC, CC - 128 * S), 'Rheintal', playfair(44, 'Bold'), CREAM, blur=3, a=190)
    shadow_text(base, (CC, CC - 98 * S), 'SIEBENGEBIRGE · DRACHENFELS', sans(13, 'SemiBold'), CREAM, a=200)
    d = ImageDraw.Draw(base)
    px, py = DATE_BOARD[0] * S, DATE_BOARD[1] * S
    board = (250, 250, 246) if not night else (200, 200, 196)
    d.rectangle([px - 2 * S, py + 16 * S, px + 2 * S, py + 34 * S], fill=INK)                    # its post
    d.rectangle([px - 33 * S, py - 16 * S, px + 33 * S, py + 16 * S], fill=INK)
    d.rectangle([px - 31 * S, py - 14 * S, px + 31 * S, py + 14 * S], fill=board)
    # the firmware writes the date on this board (clock_style dateDE, in black)
    return base


def hand(kind):
    """Rhine-gold hands, outlined dark, ending in a dragon's-tail spade."""
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    L, w = ((112, 10) if kind == 'hour' else (178, 7))
    tip = CC - L * S
    sw = w * 1.25 * S; sb = tip + 26 * S
    body = [(CC - w / 2 * S, CC + 22 * S), (CC - w / 2 * S, sb), (CC - sw, sb + 6 * S), (CC - sw * 0.85, sb - 6 * S), (CC, tip),
            (CC + sw * 0.85, sb - 6 * S), (CC + sw, sb + 6 * S), (CC + w / 2 * S, sb), (CC + w / 2 * S, CC + 22 * S)]
    d.polygon(body, fill=GOLD, outline=INK, width=int(1.3 * S))
    d.line([CC, CC + 16 * S, CC, sb - 4 * S], fill=GOLD_HI, width=max(1, int(w * 0.22 * S)))    # the light catching the edge
    d.polygon([(CC, tip + 6 * S), (CC - sw * 0.45, sb - 3 * S), (CC, sb + 1 * S)], fill=GOLD_HI)
    if kind == 'minute':
        d.ellipse([CC - 8 * S, CC - 8 * S, CC + 8 * S, CC + 8 * S], fill=BASALT, outline=GOLD, width=int(2 * S))
        d.ellipse([CC - 2.5 * S, CC - 2.5 * S, CC + 2.5 * S, CC + 2.5 * S], fill=GOLD_HI)
    return im.resize((W, W), Image.LANCZOS)


def glint(night):
    """The seconds: a gleam of Rheingold running round the trachyte (moonlight by night)."""
    warm, hot = ((170, 190, 255), (240, 245, 255)) if night else ((255, 196, 90), (255, 244, 200))
    r = RR / S
    ang = (np.degrees(np.arctan2(xx - CC, -(yy - CC))) + 360) % 360
    behind = (360 - ang) % 360
    ring = np.clip(1 - np.abs(r - 219.75) / 13.75, 0, 1) ** 0.35
    trail = np.clip(1 - behind / 60, 0, 1) ** 1.5 * ring * 0.85
    d2 = ((xx - CC) ** 2 + (yy - (CC - 219.75 * S)) ** 2) / (S * S)
    spark = np.exp(-d2 / (2 * 6 ** 2)) * 0.9 + np.exp(-d2 / (2 * 2 ** 2))
    sx = np.exp(-((yy - (CC - 219.75 * S)) / (0.8 * S)) ** 2) * np.exp(-np.abs(xx - CC) / (9 * S))
    sy = np.exp(-((xx - CC) / (0.8 * S)) ** 2) * np.exp(-np.abs(yy - (CC - 219.75 * S)) / (9 * S))
    spark = spark + sx + sy
    a = np.clip(trail + spark, 0, 1)
    col = np.zeros((N, N, 4), np.float32); mx_ = np.clip(spark, 0, 1)[..., None]
    col[..., :3] = np.array(warm, np.float32) * (1 - mx_) + np.array(hot, np.float32) * mx_
    col[..., 3] = a * 255
    return Image.fromarray(col.astype(np.uint8)).resize((W, W), Image.LANCZOS)
