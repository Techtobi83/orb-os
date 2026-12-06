"""Rheintal: every screen besides the clock. The same trachyte ring and gold sill round each;
the map screens lie on a dark map of the valley (the Rhine running north, the Sieg coming in
from the east, the contours of the Siebengebirge to the south-east). The menu's field is a
Rhine kilometre board, white with black letters, like the clock's date."""
import math, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import scene as P

HERE = P.HERE
S, N, CC, W, C, R = P.S, P.N, P.CC, P.W, P.C, P.R_DIAL
yy, xx = P.yy, P.xx
CREAM, GOLD, INK, BASALT, RHINE = P.CREAM, P.GOLD, P.INK, P.BASALT, P.RHINE
ACCENT = GOLD                    # sweeps and links in Rhine gold: reads on the dark valley
MUTED = (196, 188, 172)
CARD = (26, 48, 58)              # the river's deep green-blue, for cards and the settings bar
BOARD = (250, 250, 246); BOARD_N = (200, 200, 196)


def framed(inner, night=False):
    base = P.trachyte_ring(night, studs=False)
    m = Image.fromarray((np.clip((R * S - P.RR) / (1.2 * S), 0, 1) * 255).astype(np.uint8))
    base.paste(inner, (0, 0), m)
    ImageDraw.Draw(base).ellipse([CC - R * S, CC - R * S, CC + R * S, CC + R * S], outline=GOLD if not night else (150, 124, 74), width=int(2.5 * S))
    return base


def down(im):
    im = im.resize((W, W), Image.LANCZOS)
    m = Image.new('L', (W, W), 0); ImageDraw.Draw(m).ellipse([0, 0, W - 1, W - 1], fill=255)
    o = Image.new('RGBA', (W, W), (0, 0, 0, 255)); o.paste(im, (0, 0), m)
    return o


def darker(im, k):
    a = np.asarray(im).astype(np.float32); a[..., :3] *= k
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


st = P.shadow_text


def scene_low(night, drop=95):
    """The clock's scene moved down, so the words above it sit on quiet sky. The sky's top
    colour is flat across, so the gap above is filled with it and there is no seam; by night
    it gets stars of its own."""
    sc = P.scene(night, buoy_lit=False)
    top = sc.getpixel((CC, 0))
    out = Image.new('RGBA', (N, N), top)
    out.paste(sc.crop((0, 0, N, N - drop * S)), (0, drop * S))
    if night:
        d = ImageDraw.Draw(out); rnd = random.Random(21)
        for _ in range(int(drop * 0.5)):
            x = rnd.uniform(0.05, 0.95) * N; y = rnd.uniform(0, drop) * S
            b = rnd.uniform(0.35, 1.0); r = (0.5 + 0.7 * b ** 3) * S
            d.ellipse([x - r, y - r, x + r, y + r], fill=(220, 225, 240, int(140 * b)))
    return out


# ---------------------------------------------------------------------- the valley map
def rheinkarte(seed=4, quiet=False):
    """Dark valley: forest-black ground, faint contours that crowd together in the
    Siebengebirge (south-east), the broad Rhine running north-north-west a little west of home,
    the Sieg winding in from the east to meet it."""
    rnd = np.random.default_rng(seed)
    h = np.zeros((N, N), np.float32)
    for k in range(5):
        f = 1.6 * (1.7 ** k); amp = 1 / (1.6 ** k)
        for _ in range(3):
            a, b, p = rnd.uniform(-1, 1, 2).tolist() + [rnd.uniform(0, 6.28)]
            h += amp * np.sin((xx * a + yy * b) / N * 6.28 * f + p) / 3
    # the Siebengebirge: a cluster of steep hills south-east of home
    for cx, cy, r, a in ((0.66, 0.70, 0.07, 1.4), (0.74, 0.62, 0.05, 1.0), (0.60, 0.80, 0.05, 0.9), (0.78, 0.74, 0.06, 1.1)):
        h += a * np.exp(-((xx - cx * N) ** 2 + (yy - cy * N) ** 2) / (2 * (r * N) ** 2))
    h = (h - h.min()) / (h.max() - h.min())
    img = np.array((16, 22, 22), np.float32) * (1 - h[..., None]) + np.array((32, 40, 36), np.float32) * h[..., None]
    band = (h * 22) % 1.0
    line = np.exp(-((np.minimum(band, 1 - band)) / 0.045) ** 2)
    img = img + (np.array((150, 140, 120), np.float32) - img) * (line * (0.14 if quiet else 0.22))[..., None]
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGBA')
    d = ImageDraw.Draw(im); r_ = random.Random(seed)
    for _ in range(1400 if not quiet else 0):          # woodland, dark crowns
        x, y = r_.uniform(0, N), r_.uniform(0, N); r = r_.uniform(1.0, 2.4) * S
        d.ellipse([x - r, y - r, x + r, y + r], fill=(30, 56, 36, r_.randint(60, 140)))
    rhine = [((0.40 + 0.07 * math.sin(t * 4.2 + 0.6) + 0.02 * math.sin(t * 13) + 0.10 * (1 - t)) * N, (1.06 - 1.12 * t) * N) for t in np.linspace(0, 1, 160)]
    d.line(rhine, fill=(52, 92, 112, 235), width=int(9 * S), joint='curve')
    d.line(rhine, fill=(70, 116, 136, 120), width=int(3 * S), joint='curve')          # the fairway, a lighter thread
    tj = 0.62; jx = (0.40 + 0.07 * math.sin(tj * 4.2 + 0.6) + 0.02 * math.sin(tj * 13) + 0.10 * (1 - tj)) * N; jy = (1.06 - 1.12 * tj) * N
    sieg = [(jx + (1.1 * t) * N * 0.62, jy + (0.06 * math.sin(t * 9) + 0.08 * t) * N) for t in np.linspace(0, 1, 120)]
    d.line(sieg, fill=(52, 92, 112, 210), width=int(3.4 * S), joint='curve')          # the Sieg, from the east
    return im


def rings(im):
    d = ImageDraw.Draw(im)
    for r in (68, 136):
        d.ellipse([CC - r * S, CC - r * S, CC + r * S, CC + r * S], outline=CREAM + (110,), width=int(1.4 * S))
    for k in range(72):
        a = math.radians(k * 5 - 90); big = k % 6 == 0
        r1, r2 = 202 * S, (194 if big else 198) * S
        d.line([CC + r1 * math.cos(a), CC + r1 * math.sin(a), CC + r2 * math.cos(a), CC + r2 * math.sin(a)],
               fill=CREAM + (200 if big else 110,), width=int((1.6 if big else 1) * S))
    for deg in range(0, 360, 30):
        a = math.radians(deg - 90); r = 180
        lab = {0: 'N', 90: 'O', 180: 'S', 270: 'W'}.get(deg, '%d' % (deg // 10))
        main = deg % 90 == 0
        st(im, (CC + r * S * math.cos(a), CC + r * S * math.sin(a)), lab, P.playfair(22, 'Bold') if main else P.sans(16, 'Medium'),
           (GOLD if deg == 0 else CREAM) + (255 if main else 200,), blur=2, a=200)


def radar_plate():
    return down(framed(rheinkarte()))


def weather_plate():
    return down(framed(rheinkarte(seed=9, quiet=True)))


def radar_rings():
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    rings(im)
    return im.resize((W, W), Image.LANCZOS)


def blip():
    """An airliner from above in Rhine gold with a dark outline, nose up, 37 x 43."""
    s = 4; w, h = 37 * s, 43 * s
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0)); d = ImageDraw.Draw(im); cx, cy = w / 2, h / 2
    k = s * 1.25
    body = [(cx, cy - 15 * k), (cx + 2.4 * k, cy - 11 * k), (cx + 2.4 * k, cy + 9 * k), (cx, cy + 14 * k), (cx - 2.4 * k, cy + 9 * k), (cx - 2.4 * k, cy - 11 * k)]
    wing = [(cx - 14 * k, cy + 2 * k), (cx - 2 * k, cy - 4.5 * k), (cx + 2 * k, cy - 4.5 * k), (cx + 14 * k, cy + 2 * k), (cx + 14 * k, cy + 4.5 * k), (cx, cy + 1 * k), (cx - 14 * k, cy + 4.5 * k)]
    tail = [(cx - 6 * k, cy + 12 * k), (cx, cy + 9 * k), (cx + 6 * k, cy + 12 * k), (cx + 6 * k, cy + 14 * k), (cx - 6 * k, cy + 14 * k)]
    for poly in (wing, tail, body):
        d.polygon(poly, fill=GOLD, outline=INK, width=int(1.4 * s))
    d.line([cx, cy - 12 * k, cx, cy + 8 * k], fill=P.GOLD_HI, width=int(1.2 * s))
    return im.resize((37, 43), Image.LANCZOS)


def forecast_plate(night):
    """The valley lowered so the firmware's words sit on quiet sky. The day ring runs on the
    inner edge of the trachyte (r 209..219), gold on its dark track."""
    return down(framed(darker(scene_low(night, 110), 0.72), night))


MENU_PANEL = (172, 34)


def menu_plate(night):
    """A Rhine kilometre board: white, a black edge, on two posts. The firmware writes the
    app's name on it in black."""
    im = darker(scene_low(night, 70), 0.5)
    d = ImageDraw.Draw(im)
    hw, hh = MENU_PANEL
    x0, x1, y0, y1 = CC - hw * S, CC + hw * S, CC - hh * S, CC + hh * S
    for px in (CC - 110 * S, CC + 110 * S):
        d.rectangle([px - 3 * S, y1, px + 3 * S, y1 + 30 * S], fill=(30, 30, 30))
    d.rectangle([x0 - 3 * S, y0 - 3 * S, x1 + 3 * S, y1 + 3 * S], fill=INK)
    d.rectangle([x0, y0, x1, y1], fill=BOARD if not night else BOARD_N)
    return down(framed(im, night))


def settings_plate():
    """Also the ground of MeshCore and Satellites, so nothing sits in its middle."""
    return down(framed(darker(scene_low(False, 150), 0.42)))


def livecam_plate():
    return down(framed(Image.new('RGBA', (N, N), (0, 0, 0, 255))))


def splash():
    im = scene_low(False, 70)
    st(im, (CC, CC - 96 * S), 'Rheintal', P.playfair(56, 'Bold'), CREAM, blur=4, a=210)
    st(im, (CC, CC - 56 * S), 'SIEBENGEBIRGE · DRACHENFELS', P.sans(16, 'SemiBold'), CREAM, a=210)
    return down(framed(im))


def clock_plate(night, buoy_lit=True):
    return P.plate(night, buoy_lit).resize((W, W), Image.LANCZOS)


def globe_tex(day_jpg):
    """The world as an old river-pilot's chart: the sea in the Rhine's deep green-blue, land in
    forest and vineyard tones going to trachyte where it is dry, cream coasts, a gold graticule."""
    GW, GH, K = 768, 384, 3
    src = Image.open(day_jpg).convert('RGB').resize((GW * K, GH * K), Image.LANCZOS)
    a = np.asarray(src).astype(np.float32); r, g, b = a[..., 0], a[..., 1], a[..., 2]
    ice = (r > 170) & (g > 170) & (b > 170); sea = (b > r + 8) & (b > g - 25) & ~ice
    land = 1 - np.asarray(Image.fromarray((sea * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(5)).filter(ImageFilter.GaussianBlur(1.0))).astype(np.float32) / 255
    lum = (0.3 * r + 0.59 * g + 0.11 * b) / 255
    dry = np.clip((r - g + 6) / 40, 0, 1) * np.clip((lum - 0.25) / 0.3, 0, 1)
    FOREST, STONE, SEA, DEEP = (np.array(c, np.float32) for c in ((58, 84, 54), (168, 150, 118), (40, 74, 88), (16, 32, 42)))
    landc = FOREST * (0.75 + 0.6 * np.clip(lum, 0, 0.6))[..., None]
    landc = landc * (1 - dry[..., None]) + STONE * dry[..., None]
    icew = np.asarray(Image.fromarray((ice * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))).astype(np.float32)[..., None] / 255
    landc = landc * (1 - icew) + np.array(CREAM, np.float32) * 0.9 * icew
    coast = Image.fromarray((land * 255).astype(np.uint8))
    near = np.asarray(coast.filter(ImageFilter.GaussianBlur(18 * K))).astype(np.float32)[..., None] / 255
    seac = DEEP * (1 - np.clip(near * 2.5, 0, 1)) + SEA * np.clip(near * 2.5, 0, 1)
    col = seac * (1 - land[..., None]) + landc * land[..., None]
    edge = np.abs(np.asarray(coast.filter(ImageFilter.FIND_EDGES)).astype(np.float32)) / 255
    edge = np.asarray(Image.fromarray((np.clip(edge * 3, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7))).astype(np.float32) / 255
    col = col + (np.array(CREAM, np.float32) - col) * (0.65 * edge)[..., None]
    gm = np.zeros(land.shape, np.float32)
    for lon in range(-180, 181, 15): x = int((lon + 180) / 360 * (GW * K - 1)); gm[:, max(0, x - 1):x + 1] = 1
    for lat in range(-75, 76, 15): y = int((90 - lat) / 180 * (GH * K - 1)); gm[max(0, y - 1):y + 1, :] = 1.5 if lat == 0 else 1
    col = col + (np.array(GOLD, np.float32) - col) * (0.16 * gm)[..., None]
    return Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), 'RGB').resize((GW, GH), Image.LANCZOS)
