#!/usr/bin/env python3
"""The Tagesring family's night dial (firmware 2.42.0 night pictures): the Himmelsuhr.

    python tools/theme_tagesring_night.py

From sunset to sunrise the Orb wears <name>_n.png where a theme ships one. For the Tagesring
that is the watch as it looks in the dark: steel, brass and sunburst sink almost into black,
and the lume on the indices, the bars at 12 and the hands glows a soft green-white with a halo.
Inside the railway track the dial opens onto the northern sky as seen from Germany, real stars
in their real places, with the Pole Star at the centre: the hands turn about the one star that
stands still. By day the watch carries the day ring, by night the sky.
The balance wheel keeps swinging, dimmed. The second hand is a thin line with a lit pip.

One night plate serves both languages (the firmware asks for clock_plate_n.png whatever the
language), so it carries no title, only CHRONOMETER, faintly lit: the word is the same in both.

Writes into the theme folders and adds the files to each theme.json (assets, assetsHash):
    themes/techtobi     drawn here from tools/theme_techtobi.py's own layers
    themes/advent       the same from tools/theme_advent.py; its star at 12 glows warm gold
    themes/techtobi-blau, -petrol, -weinrot
                        the Tagesring's night pictures through tools/theme_recolor.py's bands,
                        so the dimmed metal keeps each variant's colour and the lume stays green
The day ring and the date are the firmware's and keep the theme's colour.
"""
import json, math, os, random, sys
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import theme_techtobi as T          # noqa: E402
import theme_advent as A            # noqa: E402
import theme_recolor as R           # noqa: E402

W, C, SS, P, poly = T.W, T.C, T.SS, T.P, T.poly
CORE = (0xE4, 0xFF, 0xEA)           # the lume itself
GLOW = (0x4C, 0xE0, 0x86)           # and its halo
STAR_CORE = (0xFF, 0xF2, 0xC8)      # Adventsring: the star at 12 lit warm
STAR_GLOW = (0xF5, 0xB3, 0x42)
HOURS = (1, 2, 4, 5, 6, 7, 8, 10, 11)   # 3 is the date, 9 the window, 12 the bars or the star


def darken(im, f):
    r, g, b, a = im.split()
    r, g, b = (ch.point(lambda v: int(v * f)) for ch in (r, g, b))
    return Image.merge('RGBA', (r, g, b, a))


def lume(mask_big, core=CORE, glow=GLOW, glow_r=5, glow_a=0.75):
    """A 4x mask -> the lume and a soft halo round it, at 1x."""
    m = mask_big.resize((W, W), Image.LANCZOS)
    halo = m.filter(ImageFilter.GaussianBlur(glow_r)).point(lambda v: min(255, int(v * glow_a * 2.2)))
    out = Image.new('RGBA', (W, W), (0, 0, 0, 0))
    g = Image.new('RGBA', (W, W), glow + (255,)); g.putalpha(halo); out.alpha_composite(g)
    c = Image.new('RGBA', (W, W), core + (255,)); c.putalpha(m); out.alpha_composite(c)
    return out


def mask():
    return Image.new('L', (W * SS, W * SS), 0)


def index_lume(d):
    for h in HOURS:
        d.polygon(poly([(C - 2.2, 45), (C + 2.2, 45), (C + 2.2, 71), (C - 2.2, 71)], h * math.pi / 6), fill=255)


def chronometer_word(im):
    t = Image.new('RGBA', (W * SS, W * SS), (0, 0, 0, 0))
    T.text_spaced(t, 'CHRONOMETER', C, 129, 12, 500, GLOW, 3, 95)
    im.alpha_composite(t.resize((W, W), Image.LANCZOS))


# ---- the sky: the northern sky over Germany, the Pole Star at the centre ---------------------
# Real positions (RA hours, Dec degrees, magnitude), in an azimuthal projection about the pole
# as seen looking north: the Plough, the Little Bear, Cassiopeia, Cepheus, Draco, with Capella,
# Mirfak and Deneb at the edge. The hands turn about Polaris, the one star that stands still.
STARS = [
    (2.53, 89.26, 2.0, 'Polaris'),
    (11.06, 61.75, 1.8, 'Dubhe'), (11.03, 56.38, 2.3, 'Merak'), (11.90, 53.69, 2.4, 'Phecda'),
    (12.26, 57.03, 3.3, 'Megrez'), (12.90, 55.96, 1.8, 'Alioth'), (13.40, 54.93, 2.2, 'Mizar'),
    (13.79, 49.31, 1.9, 'Alkaid'),
    (14.85, 74.16, 2.1, 'Kochab'), (15.35, 71.83, 3.0, 'Pherkad'), (17.54, 86.59, 4.4, 'Yildun'),
    (16.77, 82.04, 4.2, 'epsUMi'), (15.73, 77.79, 4.3, 'zetUMi'), (16.29, 75.76, 5.0, 'etaUMi'),
    (0.15, 59.15, 2.3, 'Caph'), (0.68, 56.54, 2.2, 'Schedar'), (0.95, 60.72, 2.5, 'gamCas'),
    (1.43, 60.24, 2.7, 'Ruchbah'), (1.91, 63.67, 3.4, 'Segin'),
    (21.31, 62.59, 2.5, 'Alderamin'), (21.48, 70.56, 3.2, 'Alfirk'), (23.66, 77.63, 3.2, 'Errai'),
    (22.83, 66.20, 3.5, 'iotCep'), (22.18, 58.20, 3.4, 'zetCep'),
    (17.94, 51.49, 2.2, 'Eltanin'), (17.51, 52.30, 2.8, 'Rastaban'), (14.07, 64.38, 3.7, 'Thuban'),
    (15.42, 58.97, 3.3, 'Edasich'), (17.15, 65.71, 3.2, 'Aldhibah'), (19.21, 67.66, 3.1, 'delDra'),
    (11.52, 69.33, 3.8, 'Giausar'), (12.56, 69.79, 3.9, 'kapDra'), (17.89, 56.87, 3.7, 'xiDra'),
    (5.28, 46.00, 0.1, 'Capella'), (3.41, 49.86, 1.8, 'Mirfak'), (20.69, 45.28, 1.3, 'Deneb'),
]
FIGURES = [('Dubhe', 'Merak'), ('Merak', 'Phecda'), ('Phecda', 'Megrez'), ('Megrez', 'Dubhe'),
           ('Megrez', 'Alioth'), ('Alioth', 'Mizar'), ('Mizar', 'Alkaid'),
           ('Polaris', 'Yildun'), ('Yildun', 'epsUMi'), ('epsUMi', 'zetUMi'), ('zetUMi', 'Kochab'),
           ('Kochab', 'Pherkad'), ('Pherkad', 'etaUMi'), ('etaUMi', 'zetUMi'),
           ('Caph', 'Schedar'), ('Schedar', 'gamCas'), ('gamCas', 'Ruchbah'), ('Ruchbah', 'Segin'),
           ('Alderamin', 'Alfirk'), ('Alfirk', 'Errai'), ('Errai', 'iotCep'), ('iotCep', 'Alderamin'),
           ('iotCep', 'zetCep'), ('zetCep', 'Alderamin'),
           ('Eltanin', 'Rastaban'), ('Rastaban', 'xiDra'), ('xiDra', 'Eltanin'), ('xiDra', 'delDra'),
           ('delDra', 'Aldhibah'), ('Aldhibah', 'Edasich'), ('Edasich', 'Thuban'), ('Thuban', 'kapDra'),
           ('kapDra', 'Giausar')]
SKY_ROT = 230                 # turns the chart so the Plough stands up and right of 12
SKY_SCALE = 178 / 52          # Dec 38 at the chapter ring
SKY_R = 184                   # the sky's radius: inside the railway track


def sky_xy(ra, dec):
    r = (90 - dec) * SKY_SCALE
    phi = math.radians(SKY_ROT - ra * 15)
    return C + r * math.sin(phi), C - r * math.cos(phi)


def sky():
    big = Image.new('RGBA', (W * SS, W * SS), (0, 0, 0, 255))
    g = Image.new('RGB', (128, 128)); gp = g.load()
    for y in range(128):
        for x in range(128):
            t = min(1, math.hypot((x - 64) / 64, (y - 64) / 64))
            gp[x, y] = T.lerp_stops([(0, (0x0A, 0x12, 0x24)), (0.75, (0x06, 0x0B, 0x18)), (1, (0x03, 0x05, 0x0A))], t)
    big.paste(g.resize(big.size, Image.BILINEAR), (0, 0))
    # the Milky Way, a soft band through Auriga, Perseus, Cassiopeia, Cepheus and Cygnus
    mw = Image.new('L', (W, W), 0); md = ImageDraw.Draw(mw)
    pts = [sky_xy(ra, dec) for ra, dec in ((5.5, 30), (3.0, 55), (1.0, 62), (23.0, 60), (21.0, 48), (20.0, 35))]
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        for k in range(40):
            x, y = x0 + (x1 - x0) * k / 40, y0 + (y1 - y0) * k / 40
            md.ellipse([x - 26, y - 26, x + 26, y + 26], fill=10)
    mw = mw.filter(ImageFilter.GaussianBlur(18)).resize(big.size)
    band = Image.new('RGBA', big.size, (0x8C, 0xA8, 0xD8, 255)); band.putalpha(mw.point(lambda v: min(255, v * 4)))
    big.alpha_composite(band)
    d = ImageDraw.Draw(big)
    rnd = random.Random(7)                     # the faint field, the same every build
    for _ in range(420):
        a = rnd.random() * 2 * math.pi; r = 182 * math.sqrt(rnd.random())
        s = rnd.choice((0.35, 0.45, 0.6)); v = rnd.randint(70, 160)
        T.circle(d, C + r * math.sin(a), C - r * math.cos(a), s, fill=(v, v, min(255, v + 25), 255))
    pos = {nm: sky_xy(ra, dec) for ra, dec, mg, nm in STARS}
    ll = Image.new('RGBA', big.size, (0, 0, 0, 0))
    T.lines(ll, [(pos[a], pos[b]) for a, b in FIGURES], (0x7F, 0xA6, 0xE0), 0.9, 70)
    big.alpha_composite(ll)
    big = big.resize((W, W), Image.LANCZOS)
    glow = Image.new('RGBA', (W, W), (0, 0, 0, 0)); gd = ImageDraw.Draw(glow)
    core = Image.new('RGBA', (W, W), (0, 0, 0, 0)); cd = ImageDraw.Draw(core)
    for ra, dec, mg, nm in STARS:
        x, y = pos[nm]
        r = max(0.7, 2.6 - mg * 0.45)
        col = (0xFF, 0xF1, 0xD6) if nm in ('Capella', 'Kochab', 'Schedar') else (0xE8, 0xF0, 0xFF)
        gd.ellipse([x - r * 3, y - r * 3, x + r * 3, y + r * 3], fill=col + (60,))
        cd.ellipse([x - r, y - r, x + r, y + r], fill=col + (255,))
    big.alpha_composite(glow.filter(ImageFilter.GaussianBlur(3)))
    big.alpha_composite(core)
    return big


def open_to_sky(im, at12, scene=None):
    """Lay the sky into the dark plate inside the railway track, keeping the two windows, the
    indices and the mark at 12 (at12 draws its shape into the 4x keep mask). scene, if given,
    paints over the sky before it is laid in (the Adventsring's Christmas Eve)."""
    keep = Image.new('L', (W * SS, W * SS), 255); d = ImageDraw.Draw(keep)
    T.circle(d, C, C, SKY_R, fill=0)
    T.circle(d, 128, 233, 53, fill=255)                               # the window at 9
    d.rounded_rectangle([P(282, 203), P(396, 263)], radius=13 * SS, fill=255)   # the date
    for h in HOURS:
        d.polygon(poly([(C, 33), (C - 8, 40), (C - 8, 78), (C, 83), (C + 8, 78), (C + 8, 40)], h * math.pi / 6), fill=255)
    at12(d)
    keep = keep.resize((W, W), Image.LANCZOS).filter(ImageFilter.GaussianBlur(0.6))
    s = sky()
    if scene: scene(s)
    s.putalpha(Image.eval(keep, lambda v: 255 - v))
    im.alpha_composite(s)
    return im


def plate_tagesring():
    im = open_to_sky(darken(T.plate(title=''), 0.14), lambda d: d.rectangle([P(218, 31), P(248, 77)], fill=255))
    m = mask(); d = ImageDraw.Draw(m)
    index_lume(d)
    for x0 in (221, 235):                     # the double bar at 12, filled with lume
        d.rectangle([P(x0 + 1.5, 35.5), P(x0 + 8.5, 72.5)], fill=255)
    im.alpha_composite(lume(m))
    chronometer_word(im)
    return im


# ---- the Adventsring's Christmas Eve: a sleigh across the stars over a snowed-in village -------
SNOW_HI, SNOW_LO = (0x6C, 0x7E, 0x9C), (0x2A, 0x34, 0x48)   # snow by starlight
NIGHT_INK = (0x0E, 0x12, 0x1C)                              # walls, roofs, trees
WINDOW = (0xFF, 0xC8, 0x6A)
DUST = (0xFF, 0xD8, 0x80)


def village(im):
    """Hills, houses, a church and firs along the bottom of the dial, windows lit."""
    big = Image.new('RGBA', (W * SS, W * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    ground = lambda x: 348 + 9 * math.sin(x / 38.0) + 5 * math.sin(x / 13.0 + 1)
    hill = [P(x, ground(x)) for x in range(40, 430, 2)] + [P(430, 430), P(40, 430)]
    snow = Image.new('L', (W * SS, W * SS), 0); ImageDraw.Draw(snow).polygon(hill, fill=255)
    big.alpha_composite(Image.composite(T.gradient(big.size, [(0, SNOW_HI), (1, SNOW_LO)], diagonal=False).convert('RGBA'),
                                        Image.new('RGBA', big.size, (0, 0, 0, 0)), snow))
    windows = []
    def house(x, w, h, roof, chimney=False):
        g = ground(x + w / 2) + 3
        d.rectangle([P(x, g - h), P(x + w, g)], fill=NIGHT_INK + (255,))
        d.polygon([P(x - 3, g - h), P(x + w / 2, g - h - roof), P(x + w + 3, g - h)], fill=NIGHT_INK + (255,))
        d.polygon([P(x - 3, g - h), P(x + w / 2, g - h - roof), P(x + w + 3, g - h), P(x + w / 2, g - h - roof + 3.5)],
                  fill=(0xC8, 0xD4, 0xE6, 255))                               # snow on the roof
        if chimney:
            cx = x + w * 0.72
            d.rectangle([P(cx, g - h - roof * 0.75), P(cx + 4, g - h - roof * 0.3)], fill=NIGHT_INK + (255,))
            d.rectangle([P(cx - 0.6, g - h - roof * 0.75 - 1.6), P(cx + 4.6, g - h - roof * 0.75)], fill=(0xC8, 0xD4, 0xE6, 255))
            for k in range(7):                                                # smoke, drifting left
                t = k / 6
                windows.append(('smoke', cx + 2 - 9 * t - 3 * math.sin(t * 5), g - h - roof * 0.75 - 4 - 16 * t, 1.8 + 3 * t, int(70 * (1 - t))))
        for wx in ([x + w * 0.3] if w < 22 else [x + w * 0.25, x + w * 0.62]):
            windows.append(('win', wx, g - h * 0.62, 4.2, 5.2))
    def fir(x, h):
        g = ground(x) + 4
        for k, (yy, ww) in enumerate(((0, 1.0), (0.32, 0.78), (0.6, 0.52))):
            y0 = g - h * yy
            d.polygon([P(x - h * 0.34 * ww, y0), P(x, y0 - h * 0.48), P(x + h * 0.34 * ww, y0)], fill=(0x0A, 0x16, 0x14, 255))
            d.polygon([P(x - h * 0.12 * ww, y0 - h * 0.33), P(x, y0 - h * 0.48), P(x + h * 0.12 * ww, y0 - h * 0.33)], fill=(0xB8, 0xC8, 0xDC, 255))
    def church(x):
        g = ground(x + 14) + 3
        d.rectangle([P(x, g - 22), P(x + 30, g)], fill=NIGHT_INK + (255,))
        d.polygon([P(x - 2, g - 22), P(x + 15, g - 33), P(x + 32, g - 22)], fill=NIGHT_INK + (255,))
        d.polygon([P(x - 2, g - 22), P(x + 15, g - 33), P(x + 32, g - 22), P(x + 15, g - 30)], fill=(0xC8, 0xD4, 0xE6, 255))
        tx = x + 30
        d.rectangle([P(tx, g - 50), P(tx + 11, g)], fill=NIGHT_INK + (255,))
        d.polygon([P(tx - 1.5, g - 50), P(tx + 5.5, g - 74), P(tx + 12.5, g - 50)], fill=NIGHT_INK + (255,))
        d.line([P(tx + 5.5, g - 74), P(tx + 5.5, g - 81)], fill=NIGHT_INK + (255,), width=int(1.2 * SS))
        d.line([P(tx + 3, g - 78.5), P(tx + 8, g - 78.5)], fill=NIGHT_INK + (255,), width=int(1.2 * SS))
        windows.append(('win', tx + 5.5, g - 40, 3.2, 6.5))                  # the belfry
        for wx in (x + 7, x + 15, x + 23):
            windows.append(('arch', wx, g - 11, 3.4, 8))
    fir(92, 30); fir(108, 22)
    house(120, 26, 18, 13, True)
    church(156)
    house(208, 20, 15, 11)
    fir(240, 26)
    house(256, 30, 20, 14, True)
    house(296, 22, 15, 11, True)
    fir(330, 28); fir(346, 20); fir(362, 24)
    glow = Image.new('L', big.size, 0); gd = ImageDraw.Draw(glow)
    for kind, x, y, w, h in windows:
        if kind == 'smoke':
            sm = Image.new('L', big.size, 0); T.circle(ImageDraw.Draw(sm), x, y, w, fill=h)
            sl = Image.new('RGBA', big.size, (0x9A, 0xA6, 0xB8, 255)); sl.putalpha(sm.filter(ImageFilter.GaussianBlur(2 * SS)))
            big.alpha_composite(sl); continue
        box = [P(x - w / 2, y - h / 2), P(x + w / 2, y + h / 2)]
        if kind == 'arch':
            d.rounded_rectangle(box, radius=int(w / 2 * SS), fill=WINDOW + (255,))
        else:
            d.rectangle(box, fill=WINDOW + (255,))
        gd.ellipse([P(x - w * 2.2, y - h * 1.6), P(x + w * 2.2, y + h * 1.6)], fill=150)
    gl = Image.new('RGBA', big.size, WINDOW + (255,)); gl.putalpha(glow.filter(ImageFilter.GaussianBlur(4 * SS)).point(lambda v: int(v * 0.55)))
    im.alpha_composite(gl.resize((W, W), Image.LANCZOS))
    im.alpha_composite(big.resize((W, W), Image.LANCZOS))


def sleigh(im):
    """Santa's sleigh and team flying up to the right, a trail of gold stardust behind."""
    # the trail: a curve from over the window at 9 up to the sleigh's runner, sparkles thinning out
    rnd = random.Random(24)
    pts = [(62, 186), (96, 160), (146, 150), (194, 160)]
    def bez(t):
        a, b, c, e = pts
        return tuple((1 - t) ** 3 * a[i] + 3 * (1 - t) ** 2 * t * b[i] + 3 * (1 - t) * t ** 2 * c[i] + t ** 3 * e[i] for i in (0, 1))
    haze = Image.new('L', (W, W), 0); hd = ImageDraw.Draw(haze)
    for k in range(80):
        t = k / 79; x, y = bez(t); r = 2 + 5 * t
        hd.ellipse([x - r, y - r, x + r, y + r], fill=int(50 + 140 * t))
    hz = Image.new('RGBA', (W, W), DUST + (255,)); hz.putalpha(haze.filter(ImageFilter.GaussianBlur(4)))
    im.alpha_composite(hz)
    sp = Image.new('RGBA', (W * SS, W * SS), (0, 0, 0, 0)); sd = ImageDraw.Draw(sp)
    for k in range(140):
        t = rnd.random() ** 0.7; x, y = bez(t)
        x += rnd.gauss(0, 2 + 5 * (1 - t)); y += rnd.gauss(0, 2 + 5 * (1 - t))
        r = 0.5 + 1.4 * t * rnd.random()
        T.circle(sd, x, y, r, fill=(0xFF, 0xF0, 0xC8, int(120 + 135 * t)))
    for x, y, r in ((128, 152, 3.0), (172, 154, 4.4), (92, 166, 2.4)):        # three four-point glints
        sd.polygon([P(x, y - r * 2), P(x + r * 0.4, y), P(x, y + r * 2), P(x - r * 0.4, y)], fill=(0xFF, 0xF4, 0xD8, 230))
        sd.polygon([P(x - r * 2, y), P(x, y + r * 0.4), P(x + r * 2, y), P(x, y - r * 0.4)], fill=(0xFF, 0xF4, 0xD8, 230))
    im.alpha_composite(sp.resize((W, W), Image.LANCZOS))
    # the team: the radar's sleigh, drawn bigger, with two more reindeer ahead, tilted into the climb
    team = A.sleigh_sprite(1.55)
    lead = A.reindeer_sprite(False).resize((int(64 * 0.95), int(48 * 0.95)), Image.LANCZOS)
    w = team.width + lead.width + 4
    row = Image.new('RGBA', (w, team.height), (0, 0, 0, 0))
    row.alpha_composite(team, (0, 0))
    row.alpha_composite(lead, (team.width - 6, max(0, team.height - lead.height - 14)))
    row = row.rotate(14, resample=Image.BICUBIC, expand=True)
    halo = row.getchannel('A').filter(ImageFilter.GaussianBlur(6)).point(lambda v: int(v * 0.35))
    hl = Image.new('RGBA', row.size, (0xFF, 0xE0, 0xA0, 255)); hl.putalpha(halo)
    x0, y0 = 196 - 8, 172 - row.height + 22
    im.alpha_composite(hl, (x0, y0)); im.alpha_composite(row, (x0, y0))


def christmas_eve(im):
    village(im)
    sleigh(im)


def plate_advent():
    im = open_to_sky(darken(A.plate(title=''), 0.16), lambda d: d.polygon(A.star_pts(C, 58, 27, 12), fill=255), christmas_eve)
    m = mask(); index_lume(ImageDraw.Draw(m))
    im.alpha_composite(lume(m))
    s = mask(); ImageDraw.Draw(s).polygon(A.star_pts(C, 58, 21, 8.6), fill=255)
    im.alpha_composite(lume(s, STAR_CORE, STAR_GLOW, glow_r=7, glow_a=0.9))
    return im                                 # no CHRONOMETER: the sleigh flies there


def hand(layers, kind, counterweight):
    """The day hand dimmed, its lume lit; cropped to the day hand's box so the pivots hold."""
    full = layers(kind)
    box = T.crop_box(T.shadow_of(full), 2)
    im = darken(full, 0.22)
    m = mask(); d = ImageDraw.Draw(m)
    if kind == 'hour':
        d.polygon(poly([(C, 142), (C + 5.5, 155), (C + 3.5, 218), (C - 3.5, 218), (C - 5.5, 155)]), fill=255)
    elif kind == 'minute':
        d.polygon(poly([(C, 58), (C + 4, 72), (C + 2.5, 214), (C - 2.5, 214), (C - 4, 72)]), fill=255)
    else:
        T.circle(d, C, 66, 4.5, fill=255)     # the pip near the tip
        counterweight(d)
    im.alpha_composite(lume(m, glow_r=3, glow_a=0.6))
    return im.crop(box)


def cw_ring(d):
    T.circle(d, C, 268, 6, fill=255); T.circle(d, C, 268, 3.5, fill=0)


def cw_star(d):
    d.polygon(A.star_pts(C, 270, 9, 3.8), fill=255)


def register(folder, names):
    tj = os.path.join(folder, 'theme.json')
    t = json.load(open(tj, encoding='utf-8'))
    t['assets'] = sorted(set(t['assets']) | set(names))
    t['assetsHash'] = R.fnv(folder, t['assets'])
    json.dump(t, open(tj, 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    return t['assetsHash']


def write(folder, pics):
    for n, im in pics.items():
        im.save(os.path.join(folder, n), optimize=True)
    print('%-18s %s  assetsHash %d' % (os.path.basename(folder), ' '.join(sorted(pics)), register(folder, pics)))


def main():
    th = lambda s: os.path.join(REPO, 'themes', s)
    wheel = Image.open(os.path.join(th('techtobi'), 'clock_static1.png')).convert('RGBA')
    tag = {'clock_plate_n.png': plate_tagesring(), 'clock_static1_n.png': darken(wheel, 0.3)}
    for k in ('hour', 'minute', 'second'):
        tag['clock_hand_%s_n.png' % k] = hand(T.hand_layers, k, cw_ring)
    write(th('techtobi'), tag)

    for slug, band in (('techtobi-blau', 'blue'), ('techtobi-petrol', 'petrol'), ('techtobi-weinrot', 'weinrot')):
        hue = R.make_map(band)
        for n in tag:
            R.recolor_png(os.path.join(th('techtobi'), n), os.path.join(th(slug), n), hue)
        print('%-18s %s  assetsHash %d' % (slug, ' '.join(sorted(tag)), register(th(slug), tag)))

    flake = Image.open(os.path.join(th('advent'), 'clock_static1.png')).convert('RGBA')
    adv = {'clock_plate_n.png': plate_advent(), 'clock_static1_n.png': darken(flake, 0.5)}
    for k in ('hour', 'minute', 'second'):
        adv['clock_hand_%s_n.png' % k] = hand(A.hand_layers, k, cw_star)
    write(th('advent'), adv)
    # The firmware's day ring at night: its amber arc outshone the Christmas Eve scene at full
    # strength (owner, 2026-12-07), so the Adventsring dims it to about a third (firmware 2.44.0).
    cs_path = os.path.join(th('advent'), 'clock_style.json')
    cs = json.load(open(cs_path, encoding='utf-8'))
    cs['dayRingNightOpa'] = 90
    json.dump(cs, open(cs_path, 'w', encoding='utf-8'), indent=2, ensure_ascii=False)


if __name__ == '__main__':
    main()
