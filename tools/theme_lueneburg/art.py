"""Lüneburg: every screen besides the clock. The same brick ring and salt-white sill
round each; the map screens lie on a dark Heide map (Lüneburger Heide: heather, juniper, the
Ilmenau). What the firmware draws on top is mocked up so the page can be judged as seen."""
import math, os, random, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import scene as P

HERE = P.HERE
S, N, CC, W, C, R = P.S, P.N, P.CC, P.W, P.C, P.R_DIAL
yy, xx = P.yy, P.xx
SALT, BRICK, GLAZE, GOLD, IRON = P.SALT, P.BRICK, P.GLAZE, P.GOLD, P.IRON
ACCENT = (222, 120, 84)          # a bright brick for sweeps and links: reads on the dark heath
MUTED = (190, 178, 168)


def ring_plain(night=False):
    """The clock's brick ring without the salt crystals (they mark hours, only the clock has those)."""
    im = P.brick_ring(night)
    # cover the crystals with the glazed brick they sit on
    d = ImageDraw.Draw(im)
    for h in range(12):
        am = math.radians(h * 30 - 90); r = 226.5 * S
        x, y = CC + r * math.cos(am), CC + r * math.sin(am); s = 4.6 * S
        d.polygon([(x, y - s), (x + s * 0.75, y), (x, y + s), (x - s * 0.75, y)], fill=P.GLAZE if not night else (18, 28, 24))
    return im


def framed(inner, night=False):
    base = ring_plain(night)
    m = Image.fromarray((np.clip((R * S - P.RR) / (1.2 * S), 0, 1) * 255).astype(np.uint8))
    base.paste(inner, (0, 0), m)
    ImageDraw.Draw(base).ellipse([CC - R * S, CC - R * S, CC + R * S, CC + R * S], outline=SALT, width=int(2.5 * S))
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
    """The clock's scene with the waterline lower, so the words above it sit on quiet sky."""
    q = P.QUAY
    P.QUAY = q + drop
    try: return P.scene(night)
    finally: P.QUAY = q


# ---------------------------------------------------------------------- the Heide map
def heide(seed=4, quiet=False):
    """Dark heath: aubergine-brown ground, heather speckled over it, dark juniper dots, faint
    contour lines of the gentle Heide, and the Ilmenau winding north."""
    rnd = np.random.default_rng(seed)
    h = np.zeros((N, N), np.float32)
    for k in range(5):
        f = 1.6 * (1.7 ** k); amp = 1 / (1.6 ** k)
        for _ in range(3):
            a, b, p = rnd.uniform(-1, 1, 2).tolist() + [rnd.uniform(0, 6.28)]
            h += amp * np.sin((xx * a + yy * b) / N * 6.28 * f + p) / 3
    h = (h - h.min()) / (h.max() - h.min())
    img = np.array((30, 20, 30), np.float32) * (1 - h[..., None]) + np.array((48, 32, 44), np.float32) * h[..., None]
    band = (h * 16) % 1.0
    line = np.exp(-((np.minimum(band, 1 - band)) / 0.04) ** 2)
    img = img + (np.array((120, 92, 112), np.float32) - img) * (line * (0.18 if quiet else 0.26))[..., None]
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGBA')
    d = ImageDraw.Draw(im); r_ = random.Random(seed)
    for _ in range(2600 if not quiet else 500):        # heather in bloom (sparse under the rain)
        x, y = r_.uniform(0, N), r_.uniform(0, N); r = r_.uniform(0.5, 1.4) * S
        d.ellipse([x - r, y - r, x + r, y + r], fill=(150, 84, 140, r_.randint(40, 110)))
    for _ in range(140 if not quiet else 0):          # juniper, dark and upright (not under the rain)
        x, y = r_.uniform(0, N), r_.uniform(0, N); hh = r_.uniform(3, 6) * S
        d.ellipse([x - hh * 0.35, y - hh, x + hh * 0.35, y], fill=(16, 34, 26, 200))
    pts = [((0.62 + 0.10 * math.sin(t * 7 + 1) + 0.03 * math.sin(t * 19)) * N, (1.05 - 1.1 * t) * N) for t in np.linspace(0, 1, 140)]
    d.line(pts, fill=(70, 118, 148, 180), width=int(2.6 * S), joint='curve')   # the Ilmenau, running north
    return im


def rings(im):
    d = ImageDraw.Draw(im)
    for r in (68, 136):
        d.ellipse([CC - r * S, CC - r * S, CC + r * S, CC + r * S], outline=SALT + (120,), width=int(1.4 * S))
    for k in range(72):
        a = math.radians(k * 5 - 90); big = k % 6 == 0
        r1, r2 = 202 * S, (194 if big else 198) * S
        d.line([CC + r1 * math.cos(a), CC + r1 * math.sin(a), CC + r2 * math.cos(a), CC + r2 * math.sin(a)],
               fill=SALT + (200 if big else 110,), width=int((1.6 if big else 1) * S))
    for deg in range(0, 360, 30):
        a = math.radians(deg - 90); r = 180
        lab = {0: 'N', 90: 'O', 180: 'S', 270: 'W'}.get(deg, '%d' % (deg // 10))
        main = deg % 90 == 0
        st(im, (CC + r * S * math.cos(a), CC + r * S * math.sin(a)), lab, P.grenze(22, 'Bold') if main else P.grenze(16),
           (GOLD if deg == 0 else SALT) + (255 if main else 200,), blur=2, a=200)


def radar_plate():
    return down(framed(heide()))


def weather_plate():
    return down(framed(heide(seed=9, quiet=True)))


def radar_rings():
    """Rings, compass track and bearings on glass; the firmware lays it over its roads."""
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    rings(im)
    return im.resize((W, W), Image.LANCZOS)


def blip():
    """An airliner from above, salt white with an iron outline, nose up, 37 x 43."""
    s = 4; w, h = 37 * s, 43 * s
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0)); d = ImageDraw.Draw(im); cx, cy = w / 2, h / 2
    k = s * 1.25
    body = [(cx, cy - 15 * k), (cx + 2.4 * k, cy - 11 * k), (cx + 2.4 * k, cy + 9 * k), (cx, cy + 14 * k), (cx - 2.4 * k, cy + 9 * k), (cx - 2.4 * k, cy - 11 * k)]
    wing = [(cx - 14 * k, cy + 2 * k), (cx - 2 * k, cy - 4.5 * k), (cx + 2 * k, cy - 4.5 * k), (cx + 14 * k, cy + 2 * k), (cx + 14 * k, cy + 4.5 * k), (cx, cy + 1 * k), (cx - 14 * k, cy + 4.5 * k)]
    tail = [(cx - 6 * k, cy + 12 * k), (cx, cy + 9 * k), (cx + 6 * k, cy + 12 * k), (cx + 6 * k, cy + 14 * k), (cx - 6 * k, cy + 14 * k)]
    for poly in (wing, tail, body):
        d.polygon(poly, fill=SALT, outline=IRON, width=int(1.4 * s))
    return im.resize((37, 43), Image.LANCZOS)


def forecast_plate(night):
    """The town lowered so the firmware's words sit on quiet sky. The day ring runs on the
    inner brick course (r 209..219), gold on its dark track."""
    return down(framed(darker(scene_low(night, 110), 0.72), night))


def taustab(d, x0, x1, y, h):
    """The twisted-rope moulding of Lüneburg's brick portals, as a band."""
    d.rectangle([x0, y - h / 2, x1, y + h / 2], fill=(120, 44, 32))
    step = h * 0.9; x = x0
    while x < x1:
        d.line([x, y + h / 2, x + step, y - h / 2], fill=(176, 80, 56), width=max(1, int(h * 0.34)))
        x += step


MENU_PANEL = (175, 36)


def menu_plate(night):
    """A glazed green field between two bands of Taustab, brick jambs at the ends; the firmware
    writes the app's name on it in salt white."""
    im = darker(scene_low(night, 70), 0.5)
    d = ImageDraw.Draw(im)
    hw, hh = MENU_PANEL
    x0, x1, y0, y1 = CC - hw * S, CC + hw * S, CC - hh * S, CC + hh * S
    d.rectangle([x0, y0, x1, y1], fill=GLAZE if not night else (24, 38, 32))
    sheen = Image.new('RGBA', im.size, (0, 0, 0, 0))
    ImageDraw.Draw(sheen).rectangle([x0, y0, x1, y0 + 14 * S], fill=(255, 255, 255, 18)); im.alpha_composite(sheen)
    d = ImageDraw.Draw(im)
    taustab(d, x0 - 6 * S, x1 + 6 * S, y0 - 4 * S, 8 * S)
    taustab(d, x0 - 6 * S, x1 + 6 * S, y1 + 4 * S, 8 * S)
    for x in (x0 - 6 * S, x1 + 6 * S):
        d.rectangle([x - 5 * S, y0 - 8 * S, x + 5 * S, y1 + 8 * S], fill=BRICK)
    return down(framed(im, night))


def settings_plate():
    """Also the ground of MeshCore and Satellites, so nothing sits in its middle."""
    return down(framed(darker(scene_low(False, 150), 0.42)))


def livecam_plate():
    return down(framed(Image.new('RGBA', (N, N), (0, 0, 0, 255))))


def splash():
    im = scene_low(False, 70)
    st(im, (CC, CC - 92 * S), 'Lüneburg', P.gotisch(58), SALT, blur=4, a=210)
    st(im, (CC, CC - 50 * S), 'Alte Hansestadt', P.grenze(22), SALT, a=210)
    return down(framed(im))


def clock_plate(night):
    return P.plate(night).resize((W, W), Image.LANCZOS)


def globe_tex(day_jpg):
    """The world as a Hanse chart: deep glazed-green sea, land in dim heath and brick tones,
    salt-white coasts, a faint graticule."""
    GW, GH, K = 768, 384, 3
    src = Image.open(day_jpg).convert('RGB').resize((GW * K, GH * K), Image.LANCZOS)
    a = np.asarray(src).astype(np.float32); r, g, b = a[..., 0], a[..., 1], a[..., 2]
    ice = (r > 170) & (g > 170) & (b > 170); sea = (b > r + 8) & (b > g - 25) & ~ice
    land = 1 - np.asarray(Image.fromarray((sea * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(5)).filter(ImageFilter.GaussianBlur(1.0))).astype(np.float32) / 255
    lum = (0.3 * r + 0.59 * g + 0.11 * b) / 255
    dry = np.clip((r - g + 6) / 40, 0, 1) * np.clip((lum - 0.25) / 0.3, 0, 1)
    HEATH, BRK, SEA, DEEP = (np.array(c, np.float32) for c in ((88, 58, 80), (150, 82, 56), (32, 66, 60), (16, 36, 34)))
    landc = HEATH * (0.75 + 0.6 * np.clip(lum, 0, 0.6))[..., None]
    landc = landc * (1 - dry[..., None]) + BRK * dry[..., None]
    icew = np.asarray(Image.fromarray((ice * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))).astype(np.float32)[..., None] / 255
    landc = landc * (1 - icew) + np.array(SALT, np.float32) * 0.9 * icew
    coast = Image.fromarray((land * 255).astype(np.uint8))
    near = np.asarray(coast.filter(ImageFilter.GaussianBlur(18 * K))).astype(np.float32)[..., None] / 255
    seac = DEEP * (1 - np.clip(near * 2.5, 0, 1)) + SEA * np.clip(near * 2.5, 0, 1)
    col = seac * (1 - land[..., None]) + landc * land[..., None]
    edge = np.abs(np.asarray(coast.filter(ImageFilter.FIND_EDGES)).astype(np.float32)) / 255
    edge = np.asarray(Image.fromarray((np.clip(edge * 3, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.7))).astype(np.float32) / 255
    col = col + (np.array(SALT, np.float32) - col) * (0.65 * edge)[..., None]
    gm = np.zeros(land.shape, np.float32)
    for lon in range(-180, 181, 15): x = int((lon + 180) / 360 * (GW * K - 1)); gm[:, max(0, x - 1):x + 1] = 1
    for lat in range(-75, 76, 15): y = int((90 - lat) / 180 * (GH * K - 1)); gm[max(0, y - 1):y + 1, :] = 1.5 if lat == 0 else 1
    col = col + (np.array(GOLD, np.float32) - col) * (0.14 * gm)[..., None]
    return Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), 'RGB').resize((GW, GH), Image.LANCZOS)
