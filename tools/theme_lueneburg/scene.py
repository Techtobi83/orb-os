"""Lüneburg: the scene and the clock. a ring of Gothic brick (red, every hour a glazed one with a
salt crystal), the stepped gables of the Stintmarkt over the Ilmenau with the Old Crane, the
leaning tower of St. Johannis behind, salt-white hands with a Gothic trefoil. Day and night."""
import math, os, random, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
W, C, S = 466, 233, 3
N, CC = W * S, C * S
R_DIAL = 205

BRICK = (150, 58, 40); BRICK_HI = (176, 76, 52); BRICK_LO = (104, 38, 28)
GLAZE = (34, 52, 44); GLAZE_HI = (70, 98, 84)
MORTAR = (196, 184, 168)
SALT = (246, 242, 232); IRON = (36, 30, 30); GOLD = (214, 170, 92); PATINA = (92, 150, 128)
HEATHER = (150, 96, 150)

yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
RR = np.hypot(xx - CC, yy - CC)
QUAY = 300            # the waterline, in 466 units


def gotisch(px, wt='Bold'):
    f = ImageFont.truetype(os.path.join(HERE, 'fonts', 'GrenzeGotisch[wght].ttf'), int(px * S)); f.set_variation_by_name(wt); return f


def grenze(px, wt='SemiBold'):
    f = ImageFont.truetype(os.path.join(HERE, 'fonts', 'Grenze[wght].ttf'), int(px * S)); f.set_variation_by_name(wt); return f


def P(x, y): return (x * S, y * S)


def shadow_text(im, xy, txt, f, fill, blur=2.5, a=170):
    sh = Image.new('RGBA', im.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).text((xy[0], xy[1] + 1.5 * S), txt, font=f, fill=(0, 0, 0, a), anchor='mm')
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(blur * S)))
    ImageDraw.Draw(im).text(xy, txt, font=f, fill=fill, anchor='mm')


def sky(night):
    t = np.clip(yy / (QUAY * S), 0, 1)[..., None]
    stops = ([(0.0, (4, 8, 22)), (0.6, (14, 22, 48)), (1.0, (40, 40, 70))] if night else
             [(0.0, (22, 50, 92)), (0.45, (70, 120, 170)), (0.8, (190, 180, 170)), (1.0, (244, 196, 140))])
    img = np.zeros((N, N, 3), np.float32)
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        w = np.clip((t - t0) / (t1 - t0), 0, 1); seg = (t >= t0) & (t <= t1)
        img = np.where(seg, np.array(c0, np.float32) * (1 - w) + np.array(c1, np.float32) * w, img)
    if not night:   # late-afternoon sun low on the right, warming the brick
        g = np.exp(-(((xx - 0.80 * N) ** 2 + (yy - 0.52 * N) ** 2) / (0.22 * N) ** 2))[..., None]
        img = img + np.array((90, 50, 10), np.float32) * g
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGBA')
    if night:
        d = ImageDraw.Draw(im); rnd = random.Random(3)
        for _ in range(120):     # stars, kept dim: on AMOLED a white dot on black shouts
            x = rnd.uniform(0.05, 0.95) * N; y = rnd.uniform(0.05, 0.5) ** 1.3 * N
            b = rnd.uniform(0.35, 1.0); r = (0.5 + 0.7 * b ** 3) * S
            d.ellipse([x - r, y - r, x + r, y + r], fill=(220, 225, 240, int(140 * b)))
        mx, my, mr = 0.74 * N, 0.24 * N, 14 * S
        moon = Image.new('L', (N, N), 0); md = ImageDraw.Draw(moon)
        md.ellipse([mx - mr, my - mr, mx + mr, my + mr], fill=255)
        md.ellipse([mx - mr - 8 * S, my - mr - 3 * S, mx + mr - 8 * S, my + mr - 3 * S], fill=0)
        im.paste(Image.new('RGBA', (N, N), (240, 232, 208, 255)), (0, 0), moon.filter(ImageFilter.GaussianBlur(0.6 * S)))
    return im


def brick_fill(d, box, col, night, rows=True):
    x0, y0, x1, y1 = box
    d.rectangle(box, fill=col)
    if rows:     # mortar courses, faint
        mc = tuple(int(v * 0.82) for v in col)
        y = y1
        while y > y0:
            d.line([x0, y, x1, y], fill=mc, width=1); y -= 2.2 * S


def gable_house(d, x, w, h, col, night, glow, rnd, steps=4):
    """A Hanseatic house: brick front, stepped gable, white-framed windows, glazed bands."""
    y1 = QUAY * S; y0 = (QUAY - h) * S; X0, X1 = x * S, (x + w) * S
    body_h = h * 0.58
    yb = (QUAY - body_h) * S            # where the gable starts
    brick_fill(d, [X0, yb, X1, y1], col, night)
    # the stepped gable
    sw = (w / 2) / (steps + 0.5)
    sh = (h - body_h) / (steps + 1)
    for k in range(steps + 1):
        gx0 = X0 + k * sw * S; gx1 = X1 - k * sw * S
        gy1 = yb - k * sh * S; gy0 = yb - (k + 1) * sh * S
        if gx1 - gx0 < sw * S * 0.8: break
        d.rectangle([gx0, gy0, gx1, gy1], fill=col)
        d.line([gx0, gy0, gx1, gy0], fill=MORTAR if not night else (90, 84, 80), width=max(1, int(0.8 * S)))   # whitewashed coping
    # glazed bands at each floor
    floors = 3
    for f_ in range(floors + 1):
        fy = y1 - f_ * (body_h / floors) * S
        d.rectangle([X0, fy - 1.2 * S, X1, fy], fill=GLAZE if not night else (18, 26, 22))
    # windows: white frames; by night some are lit
    ncol = max(2, int(w // 11))
    for f_ in range(floors):
        for c in range(ncol):
            wx = X0 + (c + 0.5) * (w / ncol) * S; wy = y1 - (f_ + 0.55) * (body_h / floors) * S
            ww, wh = 3.2 * S, 6.5 * S
            lit = night and rnd.random() < 0.30
            pane = (196, 142, 74) if lit else ((36, 40, 52) if not night else (20, 22, 32))
            d.rectangle([wx - ww, wy - wh, wx + ww, wy + wh], fill=SALT if not night else (120, 112, 100))
            d.rectangle([wx - ww + 0.8 * S, wy - wh + 0.8 * S, wx + ww - 0.8 * S, wy + wh - 0.8 * S], fill=pane)
            d.line([wx, wy - wh, wx, wy + wh], fill=SALT if not night else (120, 112, 100), width=max(1, int(0.6 * S)))
            if lit: glow.append((wx, wy, 5 * S, (220, 140, 60), 0.20))
    # a gable window or two
    gy = yb - sh * 1.5 * S
    d.ellipse([X0 + w / 2 * S - 2.4 * S, gy - 2.4 * S, X0 + w / 2 * S + 2.4 * S, gy + 2.4 * S], fill=SALT if not night else (120, 112, 100))
    d.ellipse([X0 + w / 2 * S - 1.4 * S, gy - 1.4 * S, X0 + w / 2 * S + 1.4 * S, gy + 1.4 * S], fill=(36, 40, 52) if not night else (20, 22, 32))


def johannis(im, night, glow):
    """St. Johannis: a brick tower with a tall spire of green copper, leaning a little."""
    lay = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(lay)
    x = 118 * S; top_body = (QUAY - 132) * S; base = QUAY * S; top = QUAY - 238
    body = BRICK_LO if not night else (54, 26, 22)
    d.rectangle([x - 13 * S, top_body, x + 13 * S, base], fill=body)
    for k in range(4):   # tall Gothic lancet openings
        yy0 = top_body + (8 + k * 30) * S
        d.rounded_rectangle([x - 4 * S, yy0, x + 4 * S, yy0 + 20 * S], radius=4 * S, fill=(30, 22, 22) if not night else (16, 12, 14))
    sp = PATINA if not night else (40, 70, 62)
    d.polygon([(x - 13 * S, top_body), (x + 13 * S, top_body), (x + 1 * S, top * S), (x - 1 * S, top * S)], fill=sp)
    d.line([x, top * S, x, (top - 10) * S], fill=GOLD if not night else (150, 120, 70), width=int(1.2 * S))   # the finial
    for k in range(3):   # dormer bands on the spire
        yk = top_body - (18 + k * 26) * S; half = 13 * (1 - (top_body / S - yk / S) / (top_body / S - top)) * S
        d.line([x - half, yk, x + half, yk], fill=tuple(min(255, v + 30) for v in sp), width=int(1.2 * S))
    # the lean: about two degrees to the right (it is 2.2 m out at the top)
    lay = lay.rotate(-2.0, resample=Image.BICUBIC, center=(x, base))
    im.alpha_composite(lay)
    if night:
        glow.append((x, (QUAY - 150) * S, 30 * S, (255, 200, 130), 0.10))    # floodlit


def crane(im, night, glow):
    """The Old Crane on the quay, big enough to know: a round timber house on a stone base,
    a tall conical roof clad in copper, and the jib reaching out with rope and hook."""
    d = ImageDraw.Draw(im)
    x = 88 * S; base = QUAY * S
    stone = (128, 118, 108) if not night else (50, 46, 46)
    wood = (112, 76, 48) if not night else (46, 34, 28)
    wood_d = tuple(int(v * 0.72) for v in wood)
    cu = (96, 150, 128) if not night else (38, 62, 56)
    # the stone base at the water
    d.rectangle([x - 24 * S, base - 12 * S, x + 24 * S, base], fill=stone)
    for k in range(-2, 3):
        d.line([x + k * 9.6 * S, base - 12 * S, x + k * 9.6 * S, base], fill=tuple(int(v * 0.8) for v in stone), width=max(1, int(0.6 * S)))
    # the round timber body, shaded like a drum
    body = Image.new('RGBA', im.size, (0, 0, 0, 0)); bd = ImageDraw.Draw(body)
    x0, x1, y0, y1 = x - 21 * S, x + 21 * S, base - 62 * S, base - 12 * S
    for i in range(int(x1 - x0)):
        t = i / (x1 - x0); sh = 0.62 + 0.5 * math.sin(math.pi * t) - 0.15 * t
        c = tuple(int(min(255, v * sh)) for v in wood)
        bd.line([x0 + i, y0, x0 + i, y1], fill=c)
    for k in range(-3, 4):   # planks
        bd.line([x + k * 6 * S, y0, x + k * 6 * S, y1], fill=wood_d + (160,), width=max(1, int(0.5 * S)))
    bd.rectangle([x - 4 * S, y1 - 18 * S, x + 4 * S, y1], fill=wood_d)            # the door
    bd.rectangle([x - 3 * S, y0 + 10 * S, x + 3 * S, y0 + 18 * S], fill=(30, 26, 26) if not night else (150, 104, 54))   # a hatch
    im.alpha_composite(body)
    d = ImageDraw.Draw(im)
    # the tall copper roof, with a little lantern finial
    d.polygon([(x - 26 * S, y0 + 1 * S), (x + 26 * S, y0 + 1 * S), (x + 3 * S, base - 104 * S), (x - 3 * S, base - 104 * S)], fill=cu)
    d.line([x - 26 * S, y0 + 1 * S, x + 26 * S, y0 + 1 * S], fill=tuple(int(v * 0.7) for v in cu), width=int(1.4 * S))
    d.polygon([(x - 3 * S, base - 104 * S), (x - 26 * S, y0 + 1 * S), (x - 12 * S, y0 + 1 * S)],
              fill=tuple(int(v * 0.82) for v in cu))                                    # the shaded side
    d.line([x, base - 104 * S, x, base - 112 * S], fill=GOLD if not night else (140, 112, 66), width=int(1.4 * S))
    # the jib: a heavy beam out over the water, braced, with rope and hook
    jx0, jy0, jx1, jy1 = x - 14 * S, base - 70 * S, x - 50 * S, base - 80 * S       # out to the left, against the sky
    d.line([jx0, jy0, jx1, jy1], fill=wood_d, width=int(3.6 * S))
    d.line([x - 16 * S, base - 54 * S, x - 36 * S, base - 75 * S], fill=wood_d, width=int(2 * S))   # the brace
    d.line([jx1, jy1, jx1, base - 34 * S], fill=(60, 56, 54) if not night else (110, 100, 90), width=max(1, int(0.8 * S)))
    d.arc([jx1 - 3 * S, base - 36 * S, jx1 + 3 * S, base - 30 * S], 0, 200, fill=IRON if not night else (120, 110, 100), width=int(1.2 * S))
    if night: glow.append((x, y0 + 14 * S, 6 * S, (230, 150, 60), 0.22))


def quay_lamps(d, night, glow):
    for lx in (132, 262, 354):
        X = lx * S; b = QUAY * S
        d.line([X, b, X, b - 22 * S], fill=IRON, width=int(1.2 * S))
        d.rectangle([X - 2 * S, b - 27 * S, X + 2 * S, b - 22 * S], fill=(255, 210, 140) if night else (60, 56, 54))
        if night: glow.append((X, b - 24.5 * S, 8 * S, (255, 180, 90), 0.30))


def scene(night):
    im = sky(night); glow = []
    johannis(im, night, glow)
    d = ImageDraw.Draw(im); rnd = random.Random(5)
    cols = [BRICK, BRICK_HI, (132, 50, 36), (164, 70, 46), (120, 46, 34), BRICK]
    houses = [(100, 34, 118), (134, 30, 138), (164, 38, 124), (202, 32, 146), (234, 36, 128), (270, 30, 142),
              (300, 40, 122), (340, 32, 134), (372, 40, 116)]
    for i, (x, w, h) in enumerate(houses):
        col = cols[i % len(cols)]
        if night: col = tuple(int(v * 0.42) for v in col)
        elif x > 240: col = tuple(min(255, int(v * 1.08)) for v in col)     # warmer where the sun falls
        gable_house(d, x, w, h, col, night, glow, rnd, steps=5 if h > 130 else 4)
    crane(im, night, glow)
    d = ImageDraw.Draw(im)
    d.rectangle([0, QUAY * S, N, (QUAY + 4) * S], fill=(110, 100, 92) if not night else (40, 36, 36))   # the quay edge
    quay_lamps(d, night, glow)
    # the Ilmenau: the town mirrored, rippled and darkened
    a = np.asarray(im).astype(np.float32)
    y0w = QUAY * S + 4 * S
    hgt = N - y0w
    refl = np.zeros((hgt, N, 4), np.float32)
    for y in range(hgt):
        src_y = max(0, QUAY * S - 1 - y)
        shift = int(round(1.6 * S * math.sin(y / (2.2 * S)) * (0.4 + y / hgt)))
        refl[y] = np.roll(a[src_y], shift, axis=0)
    refl = np.asarray(Image.fromarray(np.clip(refl, 0, 255).astype(np.uint8)).filter(ImageFilter.BoxBlur(1.2 * S))).astype(np.float32)
    water = np.array((24, 52, 64) if not night else (6, 12, 20), np.float32)
    depth = (np.arange(hgt, dtype=np.float32) / hgt)[:, None, None]
    mix = (0.45 if not night else 0.55) + 0.35 * depth
    refl[..., :3] = refl[..., :3] * (1 - mix) + water * mix
    for y in range(0, hgt, 4 * S):   # light ripple lines across the river
        refl[y:y + S // 2, :, :3] = refl[y:y + S // 2, :, :3] * 0.85 + (np.array((150, 170, 180) if not night else (60, 70, 90), np.float32)) * 0.15
    a[y0w:] = refl
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    if night:
        a = np.asarray(im).astype(np.float32)
        for gx, gy, gr, gc, gs in glow:
            for yy_ in (gy, 2 * QUAY * S + 8 * S - gy):     # the light and its reflection
                g = np.exp(-((xx - gx) ** 2 + (yy - yy_) ** 2) / (2 * gr ** 2))[..., None] * gs * (1 if yy_ == gy else 0.5)
                a[..., :3] = a[..., :3] + (np.array(gc, np.float32) - a[..., :3]) * g
        im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    return im


def brick_ring(night):
    """Two courses of Gothic brick in an arch, like a portal: 60 a course, staggered; at every
    hour the outer brick is glazed dark green and carries a salt crystal."""
    im = Image.new('RGBA', (N, N), MORTAR + (255,)); d = ImageDraw.Draw(im)
    rnd = random.Random(11)
    for course, (r0, r1, off) in enumerate(((205.5, 218.5, 0.5), (219.5, 233.5, 0.0))):
        for k in range(60):
            a0 = math.radians((k + off) * 6 - 90 - 2.75); a1 = math.radians((k + off) * 6 - 90 + 2.75)
            glazed = course == 1 and k % 5 == 0
            base = GLAZE if glazed else (BRICK if rnd.random() > 0.3 else (rnd.choice([BRICK_HI, BRICK_LO, (138, 52, 38)])))
            pts = []
            for t in np.linspace(0, 1, 6): pts.append((CC + r1 * S * math.cos(a0 + (a1 - a0) * t), CC + r1 * S * math.sin(a0 + (a1 - a0) * t)))
            for t in np.linspace(1, 0, 6): pts.append((CC + r0 * S * math.cos(a0 + (a1 - a0) * t), CC + r0 * S * math.sin(a0 + (a1 - a0) * t)))
            d.polygon(pts, fill=base)
            if glazed:   # the glaze's sheen
                am = (a0 + a1) / 2
                d.line([CC + (r0 + 3) * S * math.cos(am - 0.02), CC + (r0 + 3) * S * math.sin(am - 0.02),
                        CC + (r1 - 3) * S * math.cos(am - 0.02), CC + (r1 - 3) * S * math.sin(am - 0.02)], fill=GLAZE_HI, width=S)
    a = np.asarray(im).astype(np.float32)
    sh = np.clip(((CC - xx) + (CC - yy)) / (2 * CC), -1, 1)[..., None]
    a[..., :3] = a[..., :3] * (1 + 0.14 * sh)
    if night: a *= np.array([0.55, 0.55, 0.62, 1.0], np.float32)
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    for h in range(12):   # salt crystals on the glazed bricks
        am = math.radians(h * 30 - 90); r = 226.5 * S
        x, y = CC + r * math.cos(am), CC + r * math.sin(am); s = 4.2 * S
        d.polygon([(x, y - s), (x + s * 0.7, y), (x, y + s), (x - s * 0.7, y)], fill=SALT if not night else (200, 200, 208))
    return im


def plate(night):
    base = brick_ring(night)
    m = Image.fromarray((np.clip((R_DIAL * S - RR) / (1.2 * S), 0, 1) * 255).astype(np.uint8))
    base.paste(scene(night), (0, 0), m)
    d = ImageDraw.Draw(base)
    d.ellipse([CC - R_DIAL * S, CC - R_DIAL * S, CC + R_DIAL * S, CC + R_DIAL * S], outline=SALT if not night else (170, 166, 160), width=int(2.5 * S))
    ink = SALT
    f = gotisch(40)
    for h, txt in ((0, '12'), (6, '6')):   # the 9 would sit on the crane; the ring's crystal marks it
        a = math.radians(h * 30 - 90); r = 176 * S
        shadow_text(base, (CC + r * math.cos(a), CC + r * math.sin(a)), txt, f, ink, blur=3, a=170)
    shadow_text(base, (CC + 18 * S, CC - 104 * S), 'Lüneburg', gotisch(46), ink, blur=3, a=190)
    shadow_text(base, (CC + 18 * S, CC - 70 * S), 'Alte Hansestadt · Salz', grenze(19), ink, a=190)
    d = ImageDraw.Draw(base)
    px, py = CC + 157 * S, CC
    d.rounded_rectangle([px - 34 * S, py - 17 * S, px + 34 * S, py + 17 * S], radius=3 * S, fill=GLAZE if not night else (16, 24, 20), outline=SALT, width=int(2 * S))
    # the firmware writes the date on this tablet (clock_style dateDE)
    return base


def hand(kind):
    """Salt-white hands, outlined in iron, ending in a Gothic trefoil."""
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    L, w = ((112, 11) if kind == 'hour' else (178, 8))
    tip = CC - L * S
    body = [(CC - w / 2 * S, CC + 20 * S), (CC - w / 2 * S, tip + 22 * S), (CC, tip + 12 * S), (CC + w / 2 * S, tip + 22 * S), (CC + w / 2 * S, CC + 20 * S)]
    d.polygon(body, fill=SALT, outline=IRON, width=int(1.2 * S))
    r = (w * 0.55) * S; cy = tip + 8 * S
    for dx, dy in ((0, -r * 0.9), (-r * 0.85, r * 0.4), (r * 0.85, r * 0.4)):   # the trefoil
        d.ellipse([CC + dx - r, cy + dy - r, CC + dx + r, cy + dy + r], fill=SALT, outline=IRON, width=int(1.2 * S))
    d.ellipse([CC - r * 0.75, cy - r * 0.75, CC + r * 0.75, cy + r * 0.75], fill=SALT)
    d.line([CC, CC + 10 * S, CC, tip + 26 * S], fill=BRICK, width=int(w * 0.3 * S))   # a brick-red core
    if kind == 'minute':
        d.ellipse([CC - 7 * S, CC - 7 * S, CC + 7 * S, CC + 7 * S], fill=BRICK, outline=SALT, width=int(1.5 * S))
        d.ellipse([CC - 2.5 * S, CC - 2.5 * S, CC + 2.5 * S, CC + 2.5 * S], fill=GOLD)
    return im.resize((W, W), Image.LANCZOS)


def glint(night):
    """The seconds: a salt crystal's sparkle running round the brick ring."""
    warm, hot = ((170, 190, 255), (240, 245, 255)) if night else ((255, 214, 150), (255, 250, 236))
    r = RR / S
    ang = (np.degrees(np.arctan2(xx - CC, -(yy - CC))) + 360) % 360
    behind = (360 - ang) % 360
    ring = np.clip(1 - np.abs(r - 219.5) / 13.5, 0, 1) ** 0.35
    trail = np.clip(1 - behind / 60, 0, 1) ** 1.5 * ring * 0.85
    d2 = ((xx - CC) ** 2 + (yy - (CC - 219.5 * S)) ** 2) / (S * S)
    spark = np.exp(-d2 / (2 * 6 ** 2)) * 0.9 + np.exp(-d2 / (2 * 2 ** 2))
    # a four-pointed star at the head, like light caught in a crystal
    sx = np.exp(-((yy - (CC - 219.5 * S)) / (0.8 * S)) ** 2) * np.exp(-np.abs(xx - CC) / (9 * S))
    sy = np.exp(-((xx - CC) / (0.8 * S)) ** 2) * np.exp(-np.abs(yy - (CC - 219.5 * S)) / (9 * S))
    spark = spark + sx + sy
    a = np.clip(trail + spark, 0, 1)
    col = np.zeros((N, N, 4), np.float32); mix = np.clip(spark, 0, 1)[..., None]
    col[..., :3] = np.array(warm, np.float32) * (1 - mix) + np.array(hot, np.float32) * mix
    col[..., 3] = a * 255
    return Image.fromarray(col.astype(np.uint8)).resize((W, W), Image.LANCZOS)
