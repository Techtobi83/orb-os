"""Sauerland: the drawing. Everything is drawn at S times the panel's 466 px and scaled down.

The motifs: fish-scale slate shingles (the Sauerland house wall) as a ring round every screen,
a whitewashed sill on its inner edge like a Fachwerk window, the thousand hills fading to the
horizon with the Astenturm on the Kahler Asten, autumn beeches among the firs, a Fachwerk
village and heather on the high moor. By night the same hills under stars and a crescent moon,
the windows and the tower lit, three roe deer at the edge of the wood.

The type is Alegreya SC (names, numerals) and Alegreya Sans (everything read at a glance).
"""
import math, os, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FD = os.path.join(HERE, 'fonts')
W, C, S = 466, 233, 3
N, CC = W * S, C * S
R_DIAL = 205                      # the picture; the slate ring (28 px) runs from here to the rim

SLATE = (52, 62, 72); SLATE_HI = (96, 110, 122); SLATE_LO = (30, 36, 43)
WHITE = (242, 238, 228); TIMBER = (48, 36, 30); COPPER = (190, 104, 52); HEATHER = (150, 96, 150)
COPPER_LT = (236, 168, 110)
MUTED = (176, 186, 180)
PLASTER = (236, 230, 214)

yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
RR = np.hypot(xx - CC, yy - CC)


def font(name, px):
    return ImageFont.truetype(os.path.join(FD, name), int(px * S))


def ridge(y0, amp, seed, rough):
    rnd = random.Random(seed)
    xs = np.arange(N) / N * 6.283
    y = np.zeros(N)
    for k in range(7):                       # rounded mountain backs of different widths
        f = rnd.uniform(0.6, 1.4) * (1.6 ** k)
        y += np.sin(xs * f + rnd.uniform(0, 6.28)) / (1.5 ** k) * (1 if k < 3 else rough * 0.25)
    y = -np.abs(y) * 0.8 + y * 0.4            # domes, not waves
    return y0 * S + amp * S * y


TOWER = {}   # where the Astenturm's red light is, in 466-px units (the blink's tile)


def landscape(night, mast_light=True):
    """The hills at dawn, or at night. No mist by day (the owner's call); a faint one by night,
    lying in the valleys under the moon."""
    t = np.clip((yy / N - 0.05) / 0.55, 0, 1)[..., None]
    stops = ([(0.0, (3, 6, 16)), (0.5, (10, 20, 42)), (1.0, (30, 46, 76))] if night else
             [(0.0, (12, 30, 46)), (0.45, (40, 84, 104)), (0.75, (150, 150, 150)), (1.0, (236, 170, 128))])
    img = np.zeros((N, N, 3), np.float32)
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        w = np.clip((t - t0) / (t1 - t0), 0, 1)
        seg = (t >= t0) & (t <= t1)
        img = np.where(seg, np.array(c0, np.float32) * (1 - w) + np.array(c1, np.float32) * w, img)
    if night:   # moonlight round the moon, upper right
        mg = np.exp(-(((xx - 0.70 * N) ** 2 + (yy - 0.20 * N) ** 2) / (0.14 * N) ** 2))[..., None]
        img = img + np.array((40, 52, 70), np.float32) * mg
    else:       # the sun about to come up behind the ridges to the right
        g = np.exp(-(((xx - 0.68 * N) ** 2 + (yy - 0.57 * N) ** 2) / (0.20 * N) ** 2))[..., None]
        g2 = np.exp(-(((xx - 0.62 * N) ** 2 + (yy - 0.52 * N) ** 2) / (0.36 * N) ** 2))[..., None]
        img = img + np.array((120, 70, 20), np.float32) * g * 0.85 + np.array((70, 20, 40), np.float32) * g2 * 0.45
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGBA')
    if night:
        d = ImageDraw.Draw(im); rnd = random.Random(3)
        for _ in range(170):                                   # stars, more of them higher up
            x = rnd.uniform(0.05, 0.95) * N; y = rnd.uniform(0.06, 0.55) ** 1.4 * N
            # Dimmed after the first look on the glass: AMOLED makes a white dot on black shout.
            b = rnd.uniform(0.35, 1.0); r = (0.5 + 0.8 * b ** 3) * S
            d.ellipse([x - r, y - r, x + r, y + r], fill=(int(190 + 40 * b), int(195 + 40 * b), 240, int(150 * b)))
        mx, my, mr = 0.70 * N, 0.20 * N, 15 * S                # a waxing crescent
        moon = Image.new('L', (N, N), 0); md = ImageDraw.Draw(moon)
        md.ellipse([mx - mr, my - mr, mx + mr, my + mr], fill=255)
        md.ellipse([mx - mr - 9 * S, my - mr - 3 * S, mx + mr - 9 * S, my + mr - 3 * S], fill=0)
        im.paste(Image.new('RGBA', (N, N), (246, 238, 214, 255)), (0, 0), moon.filter(ImageFilter.GaussianBlur(0.6 * S)))
    layers = ([(250, 10, 1, (36, 50, 76)), (272, 12, 2, (28, 42, 62)), (296, 14, 3, (20, 34, 46)),
               (322, 16, 4, (15, 28, 32)), (352, 18, 5, (11, 22, 22)), (388, 14, 6, (8, 16, 14))] if night else
              [(250, 10, 1, (104, 128, 150)), (272, 12, 2, (72, 108, 120)), (296, 14, 3, (46, 96, 84)),
               (322, 16, 4, (32, 80, 54)), (352, 18, 5, (22, 60, 38)), (388, 14, 6, (16, 44, 28))])
    glow = []   # (x, y, radius, colour, strength): lit windows and the tower's lights, night only
    for k, (y0, amp, seed, col) in enumerate(layers):
        ys = ridge(y0, amp, seed, 1 + k)
        m = (yy > ys[None, :]).astype(np.float32)
        im.paste(Image.new('RGBA', (N, N), col + (255,)), (0, 0), Image.fromarray((m * 255).astype(np.uint8)))
        d = ImageDraw.Draw(im)
        if k == 4:   # a Fachwerk village on the near slope: white walls, black slate roofs
            for hx, hw in ((0.585, 18), (0.640, 14), (0.692, 17), (0.742, 13)):
                x = int(hx * N); yb = ys[x] + 10 * S; w = hw * S
                d.rectangle([x - w / 2, yb - w * 0.75, x + w / 2, yb], fill=(96, 100, 112) if night else WHITE)
                d.line([x - w / 2, yb - w * 0.4, x + w / 2, yb - w * 0.4], fill=TIMBER, width=S)
                d.line([x, yb - w * 0.75, x, yb], fill=TIMBER, width=S)
                d.polygon([(x - w * 0.62, yb - w * 0.72), (x + w * 0.62, yb - w * 0.72), (x, yb - w * 1.35)], fill=(28, 32, 38))
                if night:   # the lights are on
                    for wx in (x - w * 0.27, x + w * 0.27):
                        d.rectangle([wx - w * 0.12, yb - w * 0.62, wx + w * 0.12, yb - w * 0.47], fill=(214, 160, 84))
                        glow.append((wx, yb - w * 0.55, 5 * S, (230, 150, 60), 0.30))   # dimmed, as for the stars
        if k >= 3:   # firs along the nearer ridges, an autumn beech among them now and then
            rnd = random.Random(10 + k)
            step = (11 - k) * S
            for x in range(0, N, step):
                if rnd.random() < 0.25: continue
                h = rnd.uniform(9, 15) * (k - 1.5) / 2.5 * S
                yb = ys[min(N - 1, x)] + 2 * S
                if k >= 4 and rnd.random() < 0.10:
                    bc = rnd.choice([(150, 86, 38), (128, 66, 34), (162, 112, 44)])
                    if night: bc = tuple(int(v * 0.2) for v in bc)
                    rx, ry = h * 0.30, h * 0.38
                    cy = yb - h * 0.62
                    d.rectangle([x - S * 0.7, cy, x + S * 0.7, yb], fill=col)
                    d.ellipse([x - rx, cy - ry, x + rx, cy + ry], fill=bc)
                    if not night:
                        d.ellipse([x - rx * 0.55, cy - ry * 0.75, x + rx * 0.1, cy - ry * 0.05],
                                  fill=tuple(min(255, v + 30) for v in bc))
                else:
                    d.polygon([(x, yb - h), (x - h * 0.32, yb), (x + h * 0.32, yb)], fill=col)
        if k == 1:   # the Astenturm on a high ridge
            x = int(np.argmin(ys[int(0.18 * N):int(0.42 * N)])) + int(0.18 * N); yb = ys[x] + 1 * S
            tc = (22, 30, 44) if night else (58, 74, 84)
            d.polygon([(x - 6 * S, yb), (x - 4.5 * S, yb - 30 * S), (x + 4.5 * S, yb - 30 * S), (x + 6 * S, yb)], fill=tc)
            d.rectangle([x - 7 * S, yb - 33 * S, x + 7 * S, yb - 30 * S], fill=tc)          # the platform
            d.polygon([(x - 6 * S, yb - 33 * S), (x + 6 * S, yb - 33 * S), (x, yb - 43 * S)], fill=tc)
            d.rectangle([x - 0.8 * S, yb - 54 * S, x + 0.8 * S, yb - 42 * S], fill=tc)     # the mast
            TOWER.update(x=x / S, y=(yb - 54 * S) / S)
            if night:   # the red light on the mast (it blinks: see make.py), the warm room below
                if mast_light:
                    d.ellipse([x - 2.2 * S, yb - 56.5 * S, x + 2.2 * S, yb - 52 * S], fill=(255, 70, 50))
                    glow.append((x, yb - 54 * S, 4.5 * S, (255, 50, 30), 0.65))
                for wy in (yb - 27 * S, yb - 19 * S):
                    d.rectangle([x - 1.4 * S, wy - 2 * S, x + 1.4 * S, wy + 2 * S], fill=(255, 206, 110))
                    glow.append((x, wy, 6 * S, (255, 170, 70), 0.45))
        if k < 4 and night:    # a faint mist in the valley in front of this ridge, moonlit
            mist = np.exp(-((yy - (ys[None, :] + 16 * S)) / (13 * S)) ** 2) * 0.11
            mi = Image.fromarray((np.clip(mist, 0, 1) * 255).astype(np.uint8))
            im.paste(Image.new('RGBA', (N, N), (120, 136, 168, 255)), (0, 0), mi)
    d = ImageDraw.Draw(im); rnd = random.Random(99)   # heather on the high moor
    for _ in range(140):
        x = rnd.uniform(0.2, 0.8) * N; y = rnd.uniform(0.86, 0.95) * N
        r = rnd.uniform(1.4, 2.8) * S
        d.ellipse([x - r, y - r, x + r, y + r], fill=(70, 52, 82, 170) if night else HEATHER + (170,))
    if night:
        deer(im)
        a = np.asarray(im).astype(np.float32)
        for gx, gy, gr, gc, gs in glow:
            g = np.exp(-((xx - gx) ** 2 + (yy - gy) ** 2) / (2 * gr ** 2))[..., None] * gs
            a[..., :3] = a[..., :3] + (np.array(gc, np.float32) - a[..., :3]) * g
        im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    return im


def deer(im):
    """Three roe deer at the edge of the wood, moonlit: a buck looking up, a doe grazing, a fawn."""
    d = ImageDraw.Draw(im)
    body, rim, rump = (86, 74, 66), (150, 150, 168), (204, 204, 212)

    def one(x, y, s, grazing, face=1, antlers=False):
        S_ = S * s
        bw, bh = 26 * S_, 11 * S_
        d.ellipse([x - bw / 2, y - bh / 2, x + bw / 2, y + bh / 2], fill=body)
        d.arc([x - bw / 2, y - bh / 2, x + bw / 2, y + bh / 2], 200, 340, fill=rim, width=max(1, int(1.2 * S_)))
        for lx in (-9, -6, 7, 10):
            d.line([x + face * lx * S_, y + 3 * S_, x + face * (lx + 0.5) * S_, y + 15 * S_], fill=body, width=max(1, int(1.6 * S_)))
        d.ellipse([x - face * 14 * S_ - 3 * S_, y - 4 * S_, x - face * 14 * S_ + 3 * S_, y + 2 * S_], fill=rump)
        if grazing:
            neck = [(x + face * 9 * S_, y - 3 * S_), (x + face * 13 * S_, y - 2 * S_), (x + face * 19 * S_, y + 11 * S_), (x + face * 15 * S_, y + 12 * S_)]
            hx, hy = x + face * 18.5 * S_, y + 12.5 * S_
        else:
            neck = [(x + face * 8 * S_, y - 2 * S_), (x + face * 13 * S_, y - 3 * S_), (x + face * 16 * S_, y - 15 * S_), (x + face * 12 * S_, y - 16 * S_)]
            hx, hy = x + face * 15.5 * S_, y - 17 * S_
        d.polygon(neck, fill=body)
        d.polygon([(hx - face * 3 * S_, hy - 3 * S_), (hx + face * 6 * S_, hy + 0.5 * S_), (hx + face * 6 * S_, hy + 2.5 * S_),
                   (hx - face * 3 * S_, hy + 3 * S_)], fill=body)
        for ex in (-2.5, -0.5):
            d.polygon([(hx + face * ex * S_, hy - 2 * S_), (hx + face * (ex - 2.5) * S_, hy - 7 * S_), (hx + face * (ex + 1) * S_, hy - 2.5 * S_)], fill=body)
        if antlers:
            d.line([hx - face * 0.5 * S_, hy - 3 * S_, hx - face * 0.2 * S_, hy - 11 * S_], fill=(150, 138, 120), width=max(1, int(1.2 * S_)))
            d.line([hx - face * 0.4 * S_, hy - 7 * S_, hx + face * 2 * S_, hy - 8.5 * S_], fill=(150, 138, 120), width=max(1, int(1.0 * S_)))
    one(0.245 * N, 0.805 * N, 1.35, False, 1, antlers=True)
    one(0.415 * N, 0.825 * N, 1.25, True, -1)
    one(0.33 * N, 0.868 * N, 0.85, False, 1)


def slate_ring(night=False):
    """Fish-scale slate shingles, lit from the top left."""
    im = Image.new('RGBA', (N, N), SLATE_LO + (255,)); d = ImageDraw.Draw(im)
    rnd = random.Random(7)
    w = 15 * S; h = 11 * S
    for row in range(-1, N // h + 2):
        off = (row % 2) * w / 2
        for col in range(-1, N // w + 2):
            x = col * w + off; y = row * h
            tone = rnd.uniform(-10, 10)
            c = tuple(int(v + tone) for v in SLATE)
            d.rounded_rectangle([x + S, y, x + w - S, y + h * 1.9], radius=w / 2, fill=c, outline=SLATE_HI, width=S)
    a = np.asarray(im).astype(np.float32)
    sh = np.clip(((CC - xx) + (CC - yy)) / (2 * CC), -1, 1)[..., None]
    a[..., :3] = a[..., :3] * (1 + 0.18 * sh)
    if night: a *= np.array([0.62, 0.64, 0.72, 1.0], np.float32)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def framed(inner, night=False):
    """The slate ring and the whitewashed sill round an inner picture (N x N)."""
    base = slate_ring(night)
    m = Image.fromarray((np.clip((R_DIAL * S - RR) / (1.2 * S), 0, 1) * 255).astype(np.uint8))
    base.paste(inner, (0, 0), m)
    d = ImageDraw.Draw(base)
    d.ellipse([CC - R_DIAL * S, CC - R_DIAL * S, CC + R_DIAL * S, CC + R_DIAL * S], outline=WHITE, width=int(3 * S))
    r = R_DIAL + 3
    d.ellipse([CC - r * S, CC - r * S, CC + r * S, CC + r * S], outline=TIMBER, width=int(1.5 * S))
    return base


def shadow_text(im, xy, txt, f, fill, blur=2.5, a=170, anchor='mm'):
    sh = Image.new('RGBA', im.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).text((xy[0], xy[1] + 1.5 * S), txt, font=f, fill=(0, 0, 0, a), anchor=anchor)
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(blur * S)))
    ImageDraw.Draw(im).text(xy, txt, font=f, fill=fill, anchor=anchor)


def darker(im, k):
    a = np.asarray(im).astype(np.float32); a[..., :3] *= k
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def down(im, mask=True):
    """Down to 466 px; outside the round display black."""
    im = im.resize((W, W), Image.LANCZOS)
    if not mask: return im
    m = Image.new('L', (W, W), 0); ImageDraw.Draw(m).ellipse([0, 0, W - 1, W - 1], fill=255)
    o = Image.new('RGBA', (W, W), (0, 0, 0, 255)); o.paste(im, (0, 0), m)
    return o


# ----------------------------------------------------------------------------- the clock
DATE_X, DATE_Y = C + 157, C


def clock_plate(night, mast_light=True):
    base = framed(landscape(night, mast_light), night)
    d = ImageDraw.Draw(base)
    for m_ in range(60):     # hour beams on the slate, minutes as white dots
        a = math.radians(m_ * 6 - 90)
        if m_ % 5 == 0:
            p = lambda r, da=0: (CC + r * math.cos(a + da), CC + r * math.sin(a + da))
            dw = math.radians(1.25)
            d.polygon([p(210 * S, -dw), p(228 * S, -dw * 0.8), p(228 * S, dw * 0.8), p(210 * S, dw)], fill=WHITE, outline=TIMBER)
        else:
            r = 219.5 * S; x, y = CC + r * math.cos(a), CC + r * math.sin(a)
            d.ellipse([x - 1.6 * S, y - 1.6 * S, x + 1.6 * S, y + 1.6 * S], fill=WHITE)
    f = font('AlegreyaSC-Bold.ttf', 40)
    for h, txt in ((0, '12'), (6, '6'), (9, '9')):       # the date sits at 3
        a = math.radians(h * 30 - 90); r = 175 * S
        shadow_text(base, (CC + r * math.cos(a), CC + r * math.sin(a)), txt, f, WHITE, blur=3, a=150)
    shadow_text(base, (CC, CC - 100 * S), 'S A U E R L A N D', font('AlegreyaSC-Bold.ttf', 25), WHITE)
    shadow_text(base, (CC, CC - 70 * S), '841 m · Kahler Asten', font('AlegreyaSC-Medium.ttf', 18), (214, 222, 218))
    d = ImageDraw.Draw(base)     # the date window: a slate tablet in a white frame, written by the firmware
    px, py = DATE_X * S, DATE_Y * S
    d.rounded_rectangle([px - 34 * S, py - 17 * S, px + 34 * S, py + 17 * S], radius=4 * S, fill=SLATE_LO, outline=WHITE, width=int(2 * S))
    return down(base)


def hand(kind):
    """Hour and minute: whitewashed beams with a timber core and a brace, the Fachwerk look.
    The minute hand carries the hub cap, so the cap is over both."""
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    L, w = ((114, 13) if kind == 'hour' else (180, 10))
    poly = [(CC - w / 2 * S, CC + 18 * S), (CC - w / 2 * S, CC - (L - 14) * S), (CC, CC - L * S),
            (CC + w / 2 * S, CC - (L - 14) * S), (CC + w / 2 * S, CC + 18 * S)]
    d.polygon(poly, fill=WHITE, outline=TIMBER)
    d.line([CC, CC + 10 * S, CC, CC - (L - 22) * S], fill=TIMBER, width=int(w * 0.32 * S))
    yb = CC - (L - 40) * S
    d.line([CC - w / 2 * S + S, yb + w * S, CC + w / 2 * S - S, yb], fill=TIMBER, width=int(1.6 * S))
    if kind == 'minute':
        d.ellipse([CC - 7 * S, CC - 7 * S, CC + 7 * S, CC + 7 * S], fill=WHITE, outline=TIMBER, width=int(1.5 * S))
        d.ellipse([CC - 2.5 * S, CC - 2.5 * S, CC + 2.5 * S, CC + 2.5 * S], fill=TIMBER)
    return im.resize((W, W), Image.LANCZOS)


def glint(night):
    """The seconds: light catching the wet slate, a spark at 12 on the ring with an afterglow
    trailing 75 degrees behind it. Gold sunlight by day, silver moonlight by night."""
    warm, hot = ((150, 180, 255), (235, 242, 255)) if night else ((255, 190, 110), (255, 246, 220))
    r = np.hypot(xx - CC, yy - CC) / S
    ang = (np.degrees(np.arctan2(xx - CC, -(yy - CC))) + 360) % 360      # 0 at 12, clockwise
    behind = (360 - ang) % 360
    ring = np.clip(1 - np.abs(r - 219.5) / 13.5, 0, 1) ** 0.35
    trail = np.clip(1 - behind / 75, 0, 1) ** 1.3 * ring
    d2 = ((xx - CC) ** 2 + (yy - (CC - 219.5 * S)) ** 2) / (S * S)
    spark = np.exp(-d2 / (2 * 7 ** 2)) * 0.9 + np.exp(-d2 / (2 * 2.2 ** 2))
    a = np.clip(trail + spark, 0, 1)
    col = np.zeros((N, N, 4), np.float32)
    mix = np.clip(spark, 0, 1)[..., None]
    col[..., :3] = np.array(warm, np.float32) * (1 - mix) + np.array(hot, np.float32) * mix
    col[..., 3] = a * 255
    return Image.fromarray(col.astype(np.uint8)).resize((W, W), Image.LANCZOS)


# ----------------------------------------------------------------- the hiking-map ground
def topo(seed=4, quiet=False):
    """A dark Wanderkarte: fir-green ground, contour lines of invented hills, a meandering
    stream. The firmware lays its roads over it."""
    rnd = np.random.default_rng(seed)
    h = np.zeros((N, N), np.float32)
    for k in range(6):
        f = 2.2 * (1.7 ** k); amp = 1 / (1.6 ** k)
        for _ in range(3):
            a, b, p = rnd.uniform(-1, 1, 2).tolist() + [rnd.uniform(0, 6.28)]
            h += amp * np.sin((xx * a + yy * b) / N * 6.28 * f + p) / 3
    h = (h - h.min()) / (h.max() - h.min())
    img = np.array((16, 34, 26), np.float32) * (1 - h[..., None]) + np.array((30, 52, 38), np.float32) * h[..., None]
    band = (h * 26) % 1.0
    line = np.exp(-((np.minimum(band, 1 - band)) / 0.045) ** 2)
    idx = np.exp(-(((h * 26 / 5) % 1.0) / 0.02) ** 2)              # every fifth line stronger
    k = 0.30 if quiet else 0.45
    img = img + (np.array((96, 132, 104), np.float32) - img) * (line * k + idx * k * 0.6)[..., None]
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGBA')
    sm = []
    for i in range(121):
        t = i / 120
        sm.append(((-0.05 + 1.1 * t) * N, (0.30 + 0.45 * t + 0.06 * math.sin(t * 9.0 + 0.8) + 0.025 * math.sin(t * 23 + 2)) * N))
    ImageDraw.Draw(im).line(sm, fill=(70, 120, 150, 170), width=int(2.5 * S), joint='curve')
    return im


def radar_rings():
    """Dashed rings like a marked hiking path, a compass track and Alegreya bearings; the
    firmware lays this over its roads and under the aircraft (ringsPlate)."""
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for r in (68, 136):
        n = int(2 * math.pi * r / 9)
        for i in range(0, n, 2):
            d.arc([CC - r * S, CC - r * S, CC + r * S, CC + r * S], 360 * i / n, 360 * (i + 1) / n, fill=WHITE + (150,), width=int(1.6 * S))
    for k in range(72):
        a = math.radians(k * 5 - 90); big = k % 6 == 0
        r1, r2 = 202 * S, (194 if big else 198) * S
        d.line([CC + r1 * math.cos(a), CC + r1 * math.sin(a), CC + r2 * math.cos(a), CC + r2 * math.sin(a)],
               fill=WHITE + (200 if big else 110,), width=int((1.6 if big else 1) * S))
    for deg in range(0, 360, 30):
        a = math.radians(deg - 90); r = 180
        lab = {0: 'N', 90: 'O', 180: 'S', 270: 'W'}.get(deg, '%d' % (deg // 10))
        main = deg % 90 == 0
        f = font('AlegreyaSC-Bold.ttf', 21) if main else font('AlegreyaSC-Medium.ttf', 16)
        shadow_text(im, (CC + r * S * math.cos(a), CC + r * S * math.sin(a)), lab, f,
                    (COPPER_LT if deg == 0 else WHITE) + (255 if main else 200,), blur=2, a=200)
    return down(im, mask=False)


def blip():
    """An airliner from above in Fachwerk white with a timber outline, nose up, 37 x 43."""
    s = 4; w, h = 37 * s, 43 * s
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0)); d = ImageDraw.Draw(im); cx, cy = w / 2, h / 2
    k = s * 1.25
    body = [(cx, cy - 15 * k), (cx + 2.4 * k, cy - 11 * k), (cx + 2.4 * k, cy + 9 * k), (cx, cy + 14 * k), (cx - 2.4 * k, cy + 9 * k), (cx - 2.4 * k, cy - 11 * k)]
    wing = [(cx - 14 * k, cy + 2 * k), (cx - 2 * k, cy - 4.5 * k), (cx + 2 * k, cy - 4.5 * k), (cx + 14 * k, cy + 2 * k), (cx + 14 * k, cy + 4.5 * k), (cx, cy + 1 * k), (cx - 14 * k, cy + 4.5 * k)]
    tail = [(cx - 6 * k, cy + 12 * k), (cx, cy + 9 * k), (cx + 6 * k, cy + 12 * k), (cx + 6 * k, cy + 14 * k), (cx - 6 * k, cy + 14 * k)]
    for poly in (wing, tail, body):
        d.polygon(poly, fill=WHITE, outline=TIMBER, width=int(1.4 * s))
    return im.resize((37, 43), Image.LANCZOS)


# ----------------------------------------------------------------------------- the pages
def radar_plate():
    return down(framed(topo(seed=4)))


def weather_plate():
    return down(framed(topo(seed=9, quiet=True)))


def forecast_plate(night):
    """The hills, a touch darker so the firmware's white type reads; the day ring runs on the
    slate (r 209..219), a copper gutter on a slate roof."""
    return down(framed(darker(landscape(night), 0.80), night))


MENU_PANEL = (180, 40)      # half width, half height of the Fachwerk panel the name sits in


def menu_plate(night):
    """The hills, dimmed, and a Fachwerk panel: plaster between timber, Andreas crosses at the
    ends. The firmware writes the app's name on the plaster in timber colour."""
    im = darker(landscape(night), 0.55)
    d = ImageDraw.Draw(im)
    hw, hh = MENU_PANEL
    x0, x1, y0, y1 = CC - hw * S, CC + hw * S, CC - hh * S, CC + hh * S
    bw = 7 * S; side = 44 * S
    d.rectangle([x0, y0, x1, y1], fill=PLASTER if not night else (206, 198, 178))
    for x in (x0, x0 + side, x1 - side, x1):
        d.rectangle([x - bw / 2, y0 - bw, x + bw / 2, y1 + bw], fill=TIMBER)
    d.rectangle([x0 - bw, y0 - bw, x1 + bw, y0], fill=TIMBER)
    d.rectangle([x0 - bw, y1, x1 + bw, y1 + bw], fill=TIMBER)
    for xa, xb in ((x0, x0 + side), (x1 - side, x1)):
        d.line([xa, y0, xb, y1], fill=TIMBER, width=int(bw * 0.8)); d.line([xa, y1, xb, y0], fill=TIMBER, width=int(bw * 0.8))
    return down(framed(im, night))


def settings_plate():
    """Also the ground of MeshCore and Satellites, so nothing sits in its middle."""
    return down(framed(darker(landscape(False), 0.42)))


def livecam_plate():
    im = framed(Image.new('RGBA', (N, N), (0, 0, 0, 255)))
    return down(im)


def splash():
    im = landscape(False)
    shadow_text(im, (CC, CC - 66 * S), 'SAUERLAND', font('AlegreyaSC-Bold.ttf', 50), WHITE, blur=4, a=200)
    shadow_text(im, (CC, CC - 22 * S), 'Land der tausend Berge', font('AlegreyaSC-Medium.ttf', 21), (226, 230, 226), a=200)
    return down(framed(im))


# ----------------------------------------------------------------------------- the globe
def globe(day_jpg):
    """globe.jpg for the Satellites and Earth pages, 768 x 384 equirectangular: the world as a
    hiking map. Slate-blue sea with depth lines along the coasts, fir-green land with the relief
    of the NASA day picture (public domain), dry land in a dim beech brown, ice whitewashed,
    white coastlines and a faint dashed graticule like the radar's rings. The firmware draws it
    evenly lit, with its own warm shadow for the night side."""
    GW, GH, K = 768, 384, 3
    src = Image.open(day_jpg).convert('RGB').resize((GW * K, GH * K), Image.LANCZOS)
    a = np.asarray(src).astype(np.float32)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    ice = (r > 170) & (g > 170) & (b > 170)
    sea = (b > r + 8) & (b > g - 25) & ~ice
    sea_im = Image.fromarray((sea * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(5))
    land = 1 - np.asarray(sea_im.filter(ImageFilter.GaussianBlur(1.0))).astype(np.float32) / 255
    lum = (0.3 * r + 0.59 * g + 0.11 * b) / 255
    dry = np.clip((r - g + 6) / 40, 0, 1) * np.clip((lum - 0.25) / 0.3, 0, 1)   # desert and steppe
    FIR, MOSS, BEECH, SEA, DEEP = (np.array(c, np.float32) for c in ((26, 58, 40), (58, 92, 58), (128, 92, 58), (44, 64, 84), (26, 38, 54)))
    landc = FIR * (1 - np.clip(lum * 1.6, 0, 1)[..., None]) + MOSS * np.clip(lum * 1.6, 0, 1)[..., None]
    landc = landc * (1 - dry[..., None]) + BEECH * dry[..., None]
    icew = np.asarray(Image.fromarray((ice * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))).astype(np.float32)[..., None] / 255
    landc = landc * (1 - icew) + np.array(WHITE, np.float32) * 0.9 * icew
    # the sea deepens away from the coast
    coast = Image.fromarray((land * 255).astype(np.uint8))
    near = np.asarray(coast.filter(ImageFilter.GaussianBlur(18 * K))).astype(np.float32)[..., None] / 255
    seac = DEEP * (1 - np.clip(near * 2.5, 0, 1)) + SEA * np.clip(near * 2.5, 0, 1)
    col = seac * (1 - land[..., None]) + landc * land[..., None]
    # depth lines in the sea along the coast, as a hiking map draws a lake
    cur = coast; dl = np.zeros(land.shape, np.float32)
    for k in range(1, 7):
        grown = cur.filter(ImageFilter.MaxFilter(5))
        ring = (np.asarray(grown).astype(np.float32) - np.asarray(cur).astype(np.float32)) / 255
        if k in (2, 4, 6): dl = np.maximum(dl, ring * (1.0 - k * 0.1))
        cur = grown
    col = col + (np.array((120, 146, 170), np.float32) - col) * (0.35 * dl)[..., None]
    # white coastline, the sill again
    edge = np.abs(np.asarray(coast.filter(ImageFilter.FIND_EDGES)).astype(np.float32)) / 255
    edge = np.asarray(Image.fromarray((np.clip(edge * 3, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7))).astype(np.float32) / 255
    col = col + (np.array(WHITE, np.float32) - col) * (0.65 * edge)[..., None]
    # a dashed graticule every 15 degrees
    gm = np.zeros(land.shape, np.float32); dash = 9 * K
    for lon in range(-180, 181, 15):
        x = int((lon + 180) / 360 * (GW * K - 1))
        for y in range(0, GH * K, 2 * dash): gm[y:y + dash, max(0, x - 1):x + 1] = 1
    for lat in range(-75, 76, 15):
        y = int((90 - lat) / 180 * (GH * K - 1))
        for x in range(0, GW * K, 2 * dash): gm[max(0, y - 1):y + 1, x:x + dash] = 1.5 if lat == 0 else 1
    col = col + (np.array(WHITE, np.float32) - col) * (0.16 * gm)[..., None]
    return Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), 'RGB').resize((GW, GH), Image.LANCZOS)
