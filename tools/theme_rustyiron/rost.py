"""RustyIron clock face: a rusty mechanical clock on tread plate. Renders the plate (one frame per
gear tick), the hands, a still composite and an animated GIF into out/. Run by make.py."""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'out')          # renders; not in git
os.makedirs(OUT, exist_ok=True)
FD = os.path.join(HERE, 'fonts')          # make.py downloads the faces here
S = 2                      # supersampling
W = 466
N = W * S
C = N / 2
# Barlow, SIL Open Font License 1.1 (google/fonts ofl/barlow), so the art can be published
FONT_NUM = os.path.join(FD, 'StardosStencil-Bold.ttf')   # OFL, google/fonts ofl/stardosstencil
FONT_COND = os.path.join(FD, 'BarlowCondensed-SemiBold.ttf')
FONT_COND_B = os.path.join(FD, 'BarlowCondensed-Bold.ttf')
DR = 208                   # dial radius (was 200)
BZ = 214                   # bezel starts here (was 206): the iron rim is 19 px, was 27
FRAMES = 8                 # gear loop: one tooth per frame, 8 teeth per loop

yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
DX, DY = xx - C, yy - C
R = np.hypot(DX, DY) / S                       # radius in 466-px units
TH = np.arctan2(DY, DX)

# ---------------------------------------------------------------- noise and materials
def noise(cell, seed, shape=(N, N)):
    rng = np.random.default_rng(seed)
    gh, gw = int(shape[0] / cell) + 3, int(shape[1] / cell) + 3
    g = rng.random((gh, gw)).astype(np.float32)
    im = Image.fromarray(g, 'F').resize((int(gw * cell), int(gh * cell)), Image.BICUBIC)
    return np.asarray(im)[cell:cell + shape[0], cell:cell + shape[1]] if cell >= 1 else np.asarray(im)[:shape[0], :shape[1]]

def fbm(cell, seed, octaves=5, shape=(N, N), gain=0.5):
    acc = np.zeros(shape, np.float32); amp = 1.0; tot = 0
    for o in range(octaves):
        c = max(1, int(cell / 2 ** o))
        acc += amp * noise(c, seed * 31 + o, shape); tot += amp; amp *= gain
    acc /= tot
    lo, hi = np.percentile(acc, 1), np.percentile(acc, 99)
    return np.clip((acc - lo) / (hi - lo), 0, 1)

def ramp(t, stops):
    t = np.clip(t, 0, 1)
    xs = [s[0] for s in stops]
    out = np.zeros(t.shape + (3,), np.float32)
    for ch in range(3):
        out[..., ch] = np.interp(t, xs, [s[1][ch] for s in stops])
    return out

RUST = [(0.00, (22, 12, 8)), (0.25, (58, 27, 14)), (0.45, (104, 44, 19)), (0.62, (146, 64, 26)),
        (0.78, (178, 92, 40)), (0.90, (196, 128, 66)), (1.00, (212, 162, 100))]
IRON = [(0.0, (22, 17, 14)), (0.5, (58, 47, 39)), (1.0, (98, 84, 70))]   # warm, no blue cast
PATINA = [(0.0, (40, 70, 62)), (0.5, (78, 138, 118)), (1.0, (128, 184, 160))]
COPPER = [(0.0, (60, 30, 18)), (0.5, (128, 70, 40)), (1.0, (182, 116, 74))]

def _box(a, k, axis):
    if k < 1: return a
    pad = [(0, 0), (0, 0)]; pad[axis] = (k + 1, k)
    p = np.pad(a, pad, mode='edge')
    c = np.cumsum(p, axis=axis, dtype=np.float64)
    hi = np.take(c, np.arange(2 * k + 1, c.shape[axis]), axis=axis)
    lo = np.take(c, np.arange(0, c.shape[axis] - 2 * k - 1), axis=axis)
    return ((hi - lo) / (2 * k + 1)).astype(np.float32)

def blur(a, r):
    """About a Gaussian of sigma r: three box blurs each way."""
    k = max(0, int(round((math.sqrt(4 * r * r + 1) - 1) / 2)))
    a = a.astype(np.float32)
    for _ in range(3):
        a = _box(_box(a, k, 0), k, 1)
    return a

def light(h, k=1.0):
    """Lambert from the top left on a height map; 1.0 = flat."""
    gy, gx = np.gradient(h)
    gx *= k; gy *= k
    dot = (0.6 * gx + 0.6 * gy + 0.53) / np.sqrt(gx * gx + gy * gy + 1)
    return dot / 0.53

def mix(a, b, m):
    m = m[..., None] if np.ndim(m) == 2 else m
    return a * (1 - m) + b * m

def disc(cx, cy, r):
    return (np.hypot(xx - cx * S, yy - cy * S) <= r * S).astype(np.float32)

def soft_disc(cx, cy, r, f=1.0):
    d = np.hypot(xx - cx * S, yy - cy * S) / S
    return np.clip((r - d) / f + 0.5, 0, 1)

def mask_from(draw_fn):
    im = Image.new('L', (N, N), 0)
    draw_fn(ImageDraw.Draw(im))
    return np.asarray(im).astype(np.float32) / 255

def rust_tex(seed, cell=60, bias=0.0, contrast=1.0):
    t = fbm(cell, seed) * 0.65 + fbm(cell / 6, seed + 9, 3) * 0.35
    t = np.clip((t - 0.5) * contrast + 0.5 + bias, 0, 1)
    pits = fbm(5, seed + 3, 2) > 0.82
    col = ramp(t, RUST)
    col[pits] *= 0.45
    return col, t

# ---------------------------------------------------------------- the static dial
def build_dial():
    # bezel: corroded cast iron, heavy pitting
    rc, rt = rust_tex(11, cell=70, bias=-0.08, contrast=1.3)
    iron = ramp(fbm(40, 12), IRON)
    scale = fbm(25, 13)                                    # how far the rust has eaten in
    bez = mix(iron * 1.15, rc * 0.85, np.clip((scale - 0.55) * 2.6, 0, 1))
    h_bez = blur((R < 233).astype(np.float32), 3 * S) * 6 + rt * 3 + fbm(4, 14, 2) * 1.2
    # dome the ring
    ring_t = np.clip((R - BZ) / (233 - BZ), 0, 1)
    h_bez += np.sin(ring_t * math.pi) * 14

    # copper inner ring with verdigris
    # copper inner ring, darkened and rusty (no verdigris: it read as blue spots)
    pat_n = fbm(14, 21)
    cop = mix(ramp(fbm(30, 22), COPPER) * 0.85, ramp(pat_n, RUST), np.clip((pat_n - 0.45) * 2.0, 0, 0.6))

    # dial: worn steel tread plate (Riffelblech). Kept quiet on purpose, it is a background:
    # mid-light warm steel, low lozenges, soft rust haze, no chips and no hard edges.
    u, v = xx / S, yy / S
    P = 19.0                                                # lozenge pitch
    gi, gj = np.floor(u / P), np.floor(v / P)
    lu, lv = u - (gi + 0.5) * P, v - (gj + 0.5) * P
    sgn = np.where((gi + gj) % 2 == 0, 1.0, -1.0)
    ca = math.cos(math.radians(45))
    a = (lu + sgn * lv) * ca; b = (-sgn * lu + lv) * ca
    q = (a / 7.2) ** 2 + (b / 2.1) ** 2
    bump = np.clip(1 - q, 0, 1) ** 0.7
    worn = fbm(40, 31, 3)                                   # lozenges worn flat in places
    bump *= 0.55 + 0.45 * worn
    brush = blur(noise(2, 32, (N, N)), 0.6 * S)           # fine grain, smeared sideways
    brush = _box(_box(brush, 6 * S, 1), 1, 0)
    brush = (brush - brush.mean()) / (brush.std() + 1e-6)
    steel = np.empty((N, N, 3), np.float32)
    steel[..., 0], steel[..., 1], steel[..., 2] = 128, 120, 108
    steel *= (0.90 + 0.10 * fbm(60, 33, 4) + 0.025 * brush)[..., None]
    steel *= (1 + 0.10 * bump)[..., None]                   # worn tops catch a little more light
    # used look: uneven tone, all of it broad and soft so the plate stays a background
    tone = fbm(120, 40, 4)                                  # large light and dark clouds
    steel *= (0.86 + 0.24 * tone)[..., None]
    grime = fbm(50, 41, 4) * 0.75 + fbm(160, 44, 3) * 0.25  # dark oily grime, more low down
    grime = np.clip((grime + np.clip((v - 260) / 400, 0, 0.12) - 0.55) * 1.5, 0, 0.42)
    steel = mix(steel, np.ones_like(steel) * np.array([58, 50, 42], np.float32), blur(grime, 3 * S))
    polish = np.clip((fbm(90, 42, 3) - 0.62) * 2.2, 0, 0.35)  # rubbed bright where hands and tools went
    steel = mix(steel, steel * 1.18 + 8, blur(polish, 3 * S))
    steel *= (1 - 0.20 * blur(np.clip(1 - bump * 3, 0, 1), 0.6 * S) * grime)[..., None]  # dirt in the valleys
    # scuffs and scratches, faint
    rng = np.random.default_rng(43)
    scm = Image.new('L', (N, N), 0); sd = ImageDraw.Draw(scm)
    for k in range(70):
        x0, y0 = rng.uniform(30, 436), rng.uniform(30, 436)
        ang = rng.normal(-0.35, 0.5); ln = rng.uniform(15, 70)
        pts = [((x0 + t * ln * math.cos(ang)) * S, (y0 + t * ln * math.sin(ang) + math.sin(t * 3 + k) * 2) * S) for t in np.linspace(0, 1, 8)]
        sd.line(pts, fill=int(rng.uniform(60, 160)), width=S)
    sc = np.asarray(scm.filter(ImageFilter.GaussianBlur(0.4 * S))).astype(np.float32) / 255
    steel = mix(steel, steel * 1.35 + 10, sc * 0.35)
    # rust haze: broad and soft, more at the rim and round the window, never a hard patch
    stain = fbm(70, 36, 4) * 0.7 + fbm(14, 38, 3) * 0.3
    rimbias = np.clip((R - (DR - 30)) / 30, 0, 1) ** 1.5 * 0.30
    win_d = np.hypot(u - WIN[0], v - WIN[1])
    winbias = np.clip(1 - np.abs(win_d - WIN[2] - 10) / 22, 0, 1) * 0.12
    haze = np.clip((stain + rimbias + winbias - 0.62) * 2.2, 0, 0.55)
    haze = blur(haze, 2 * S)
    steel = mix(steel, ramp(0.55 + 0.3 * fbm(9, 37, 3), RUST), haze)
    steel = mix(steel, np.ones_like(steel) * np.array([96, 78, 62], np.float32), np.clip(1 - bump, 0, 1) * haze * 0.25)
    dial = steel
    chip = np.zeros((N, N), np.float32)
    h_dial = blur(bump * 1.7, 0.5 * S)

    img = np.where((R >= BZ)[..., None], bez, np.where((R >= DR)[..., None], cop, dial))
    h = np.where(R >= BZ, h_bez, np.where(R >= DR, 8 + pat_n * 2, h_dial))
    # step shadow where the bezel overhangs the dial
    img *= np.where(R < DR, 1 - 0.55 * np.clip(1 - (DR - R) / 9, 0, 1), 1)[..., None]
    return img, h, chip

def rivet(img, h, cx, cy, r, seed, base=IRON):
    d = np.hypot(xx - cx * S, yy - cy * S) / S
    m = np.clip((r - d) * 1.5 + 0.5, 0, 1)
    dome = np.sqrt(np.clip(1 - (d / r) ** 2, 0, 1)) * r * 1.8
    col = mix(ramp(fbm(6, seed, 3), base), ramp(fbm(4, seed + 1, 3), RUST), 0.55)
    img[:] = mix(img, col, m)
    h[:] = np.where(m > 0, np.maximum(h, h * (1 - m) + (dome + h) * m), h)

def streaks(img, sources, seed):
    """Rust runs down from bolts and edges."""
    rng = np.random.default_rng(seed)
    m = Image.new('L', (N, N), 0); d = ImageDraw.Draw(m)
    for (x, y, length, width) in sources:
        for k in range(3):
            ox = rng.normal(0, width * 0.5)
            ln = length * rng.uniform(0.5, 1.0)
            pts = []
            for i in range(20):
                t = i / 19
                pts.append(((x + ox + math.sin(t * 5 + k) * 1.2) * S, (y + t * ln) * S))
            for i in range(19):
                w = max(1, int(width * S * (1 - i / 19) * rng.uniform(0.5, 1.0)))
                d.line([pts[i], pts[i + 1]], fill=int(200 * (1 - i / 22)), width=w)
    a = np.asarray(m.filter(ImageFilter.GaussianBlur(1.6 * S))).astype(np.float32) / 255
    a *= 0.55 + 0.45 * fbm(3, seed + 1, 2)
    col = ramp(0.55 + 0.35 * fbm(10, seed + 2, 2), RUST)
    img[:] = mix(img, col, np.clip(a * 0.7, 0, 0.6))

def paint(img, m, chip, seed, col=(24, 20, 17), wear=0.35):
    worn = fbm(10, seed, 4)
    a = m * np.clip((worn - wear) * 4, 0, 1) * (1 - chip)
    paintc = np.ones_like(img) * np.array(col, np.float32)
    img[:] = mix(img, paintc, a * 0.92)

# ---------------------------------------------------------------- gears
def gear_layer(cx, cy, T, mod, spokes, angle, seed, cache={}):
    """RGBA (premultiplied as float arrays) of a gear at angle (radians), full canvas."""
    rp = T * mod / 2; rt_ = rp + mod; rr = rp - 1.25 * mod
    box = int(rt_ + 6)
    x0, y0 = int((cx - box) * S), int((cy - box) * S)
    sz = 2 * box * S
    gy, gx = np.mgrid[0:sz, 0:sz].astype(np.float32)
    lx, ly = (gx + x0) / S - cx, (gy + y0) / S - cy
    r = np.hypot(lx, ly); th = np.arctan2(ly, lx) - angle
    u = (th * T / (2 * math.pi)) % 1.0
    u = np.abs(((u + 0.5) % 1.0) - 0.5)                # 0 at tooth centre
    f = np.clip((0.34 - u) / 0.14, 0, 1)                # tip..root
    rad = rr + (rt_ - rr) * f
    m = np.clip((rad - r) * S * 0.7 + 0.5, 0, 1)
    rim_in = rr - 2.0 * mod
    hub = max(5.0, rp * 0.2)
    if spokes:
        sp_w = max(3.0, rp * 0.13)
        ang = (np.arctan2(ly, lx) - angle) % (2 * math.pi / spokes)
        ang = np.minimum(ang, 2 * math.pi / spokes - ang)
        off = np.sin(ang) * r
        hole = (r > hub) & (r < rim_in) & (off > sp_w / 2)
        hole_soft = np.clip(np.minimum.reduce([(r - hub) * S, (rim_in - r) * S, (off - sp_w / 2) * S]) * 0.7 + 0.5, 0, 1)
        m = m * (1 - hole_soft)
    axle = np.clip((3.2 - r) * S * 0.7 + 0.5, 0, 1)
    m = m * (1 - axle)
    # texture in polar coordinates, symmetric so the loop closes
    order = T // FRAMES
    key = (T, seed)
    if key not in cache:
        nu, nr = 512, 128
        g = fbm(16, seed, 4, shape=(nr, nu))
        g = (g + np.roll(g[:, ::-1], 0, axis=1)) / 2          # makes u=0 and u=1 meet
        cache[key] = g
    g = cache[key]
    uu = ((np.arctan2(ly, lx) - angle) / (2 * math.pi) * order) % 1.0
    ui = np.clip((uu * 511).astype(int), 0, 511)
    ri = np.clip((r / (rt_ + 1) * 127).astype(int), 0, 127)
    t = g[ri, ui]
    col = ramp(t * 0.9 + 0.1, RUST)
    worn = np.clip((r - rp + 0.5 * mod) / (1.5 * mod), 0, 1) * 0.55
    col = mix(col, ramp(t, IRON) * 1.3, worn)
    hgt = blur(m, 1.2 * S) * 6 + t * 1.5 + np.clip((hub + 3 - r) / 3, 0, 1) * 2
    col *= np.clip(light(hgt, 1.4), 0.35, 1.6)[..., None]
    # hub: a darker boss and a bright axle ring
    col *= np.where(r < hub, 0.8, 1.0)[..., None]
    ring = np.clip(1 - np.abs(r - 3.8) / 0.9, 0, 1)
    col = mix(col, np.array([150, 140, 125], np.float32) * np.ones_like(col), ring * 0.7)
    return (x0, y0, col, m)

WIN = (233, 300, 80)                               # gear window, centre and radius
MOD = 2.7
GC = dict(cx=233, cy=233, T=40, spokes=5, seed=50)      # centre wheel, carries the hands
G1 = dict(T=48, spokes=6, seed=51)
G2 = dict(T=24, spokes=3, seed=52)

def mesh(drv, drn, phi_deg):
    """Put drn against drv in direction phi, its gap facing drv's tooth."""
    phi = math.radians(phi_deg)
    d = (drv['T'] + drn['T']) * MOD / 2
    drn['cx'] = drv['cx'] + d * math.cos(phi); drn['cy'] = drv['cy'] + d * math.sin(phi)
    p = 2 * math.pi / drv['T']
    e = ((drv['a0'] - phi) % p); e = e - p if e > p / 2 else e
    drn['a0'] = phi + math.pi - e * drv['T'] / drn['T'] - math.pi / drn['T']
    drn['dir'] = -drv['dir']

GC['a0'] = 0.0; GC['dir'] = 1
mesh(GC, G1, 128)
mesh(GC, G2, 52)
TRAIN = [GC, G1, G2]

def gear_angles(frame):
    """One tooth per frame on every wheel."""
    return [g['a0'] + g['dir'] * 2 * math.pi / g['T'] * frame for g in TRAIN]

def window_scene(frame):
    img = np.zeros((N, N, 3), np.float32)
    rc, rt = rust_tex(61, cell=40, bias=-0.25, contrast=1.1)
    img[:] = rc * 0.55
    # back plate holes and screws
    for (hx, hy, hr) in [(262, 352, 14), (180, 268, 10), (300, 262, 8)]:
        img *= (1 - 0.8 * soft_disc(hx, hy, hr, 1.5))[..., None]
    for g, a in zip(TRAIN[::-1], gear_angles(frame)[::-1]):
        compose_layer2(img, gear_layer(g['cx'], g['cy'], g['T'], MOD, g['spokes'], a, g['seed']))
    return img

def compose_layer2(img, layer, shadow=(4, 7, 0.75)):
    x0, y0, col, m = layer
    sz = m.shape[0]
    def clip(ox, oy):
        a0, b0 = max(0, x0 + ox), max(0, y0 + oy)
        a1, b1 = min(N, x0 + ox + sz), min(N, y0 + oy + sz)
        return a0, b0, a1, b1, a0 - x0 - ox, b0 - y0 - oy
    sm = blur(m, 3 * S)
    a0, b0, a1, b1, ia, ib = clip(int(shadow[0] * S), int(shadow[1] * S))
    img[b0:b1, a0:a1] *= (1 - shadow[2] * sm[ib:ib + b1 - b0, ia:ia + a1 - a0])[..., None]
    a0, b0, a1, b1, ia, ib = clip(0, 0)
    mm = m[ib:ib + b1 - b0, ia:ia + a1 - a0][..., None]
    img[b0:b1, a0:a1] = img[b0:b1, a0:a1] * (1 - mm) + col[ib:ib + b1 - b0, ia:ia + a1 - a0] * mm

# ---------------------------------------------------------------- markings
def f(path, size):
    return ImageFont.truetype(path, int(size * S))

def markings():
    m = Image.new('L', (N, N), 0); d = ImageDraw.Draw(m)
    for i in range(60):
        a = math.radians(i * 6 - 90)
        hour = i % 5 == 0
        r0, r1 = (182, 202) if hour else (194, 202)
        w = 5 if hour else 2
        if hour and i % 15 == 0: r0, w = 176, 8
        d.line([((233 + r0 * math.cos(a)) * S, (233 + r0 * math.sin(a)) * S),
                ((233 + r1 * math.cos(a)) * S, (233 + r1 * math.sin(a)) * S)], fill=255, width=w * S)
    fnt = f(FONT_NUM, 55)
    for h in range(1, 13):
        a = math.radians(h * 30 - 90)
        x, y = 233 + 143 * math.cos(a), 233 + 143 * math.sin(a)
        if math.hypot(x - WIN[0], y - WIN[1]) < WIN[2] + 30: continue
        if h == 12: continue                                # the seconds gauge sits there
        d.text((x * S, y * S), str(h), font=fnt, fill=255, anchor='mm')
    return np.asarray(m).astype(np.float32) / 255

def subdial(img, h, chip):
    cx, cy, r = 233, 128, 46
    dsk = soft_disc(cx, cy, r, 0.8)
    inner = soft_disc(cx, cy, r - 4, 0.8)
    # sunken gauge face, a shade darker, its own crazing
    face = np.ones_like(img) * np.array([206, 192, 160], np.float32)
    face *= (0.94 + 0.06 * fbm(20, 71, 3))[..., None]
    face = mix(face, ramp(fbm(12, 72), RUST), np.clip((fbm(9, 73) - 0.93) * 4, 0, 0.5))
    d = np.hypot(xx / S - cx, yy / S - cy)
    face *= (1 - 0.45 * np.clip(1 - (r - 4 - d) / 8, 0, 1))[..., None]          # inner shadow
    ringc = mix(ramp(fbm(10, 74), IRON), ramp(fbm(7, 75), RUST), 0.5)
    img[:] = mix(img, ringc, dsk)
    img[:] = mix(img, face, inner)
    h[:] = np.where(dsk > 0, (h + dsk * 3) * (1 - inner) + inner * 1.0, h)       # smooth face: grain made it hard to read
    chip *= (1 - dsk)
    # scale
    m = Image.new('L', (N, N), 0); dd = ImageDraw.Draw(m)
    for i in range(60):
        a = math.radians(i * 6 - 90)
        big = i % 5 == 0
        if not big and i % 2: continue                      # every 2 s and every 5 s: less clutter
        r0 = 31 if big else 35
        dd.line([((cx + r0 * math.cos(a)) * S, (cy + r0 * math.sin(a)) * S),
                 ((cx + 39 * math.cos(a)) * S, (cy + 39 * math.sin(a)) * S)], fill=255, width=int((2.6 if big else 1.3) * S))
    fs = f(FONT_COND_B, 16)
    for v in (15, 30, 45, 60):
        a = math.radians(v * 6 - 90)
        dd.text(((cx + 21 * math.cos(a)) * S, (cy + 21 * math.sin(a)) * S + 0.5 * S), str(v), font=fs, fill=255, anchor='mm')
    # red zone like on a pressure gauge
    dd2 = Image.new('L', (N, N), 0); e = ImageDraw.Draw(dd2)
    e.arc([(cx - 38) * S, (cy - 38) * S, (cx + 38) * S, (cy + 38) * S], 270 - 36, 270 + 0, fill=255, width=4 * S)
    mk = np.asarray(m).astype(np.float32) / 255
    paint(img, mk, np.zeros_like(chip), 77, col=(14, 12, 10), wear=-1)
    paint(img, np.asarray(dd2).astype(np.float32) / 255, np.zeros_like(chip), 78, col=(150, 38, 28), wear=0.3)
    for k in range(4):
        a = math.radians(45 + k * 90)
        rivet(img, h, cx + (r - 2) * math.cos(a), cy + (r - 2) * math.sin(a), 2.6, 80 + k)

def nameplate(img, h, chip, x0, y0, x1, y1, text, seed, size=12):
    pm = mask_from(lambda d: d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=4 * S, fill=255))
    pm = blur(pm, 0.5 * S)
    pat = fbm(8, seed)
    col = mix(ramp(fbm(20, seed + 1), COPPER), ramp(pat, PATINA), np.clip((pat - 0.4) * 2.4, 0, 1))
    sh = blur(pm, 2.5 * S)
    sh = np.roll(np.roll(sh, 3 * S, 0), 2 * S, 1)
    img *= (1 - 0.5 * sh * (1 - pm))[..., None]
    img[:] = mix(img, col, pm)
    h[:] = h + pm * 4 + blur(pm, 1.5 * S) * 3
    chip *= (1 - pm)
    tm = Image.new('L', (N, N), 0)
    fnt = f(FONT_COND_B, size)
    ImageDraw.Draw(tm).text(((x0 + x1) / 2 * S, (y0 + y1) / 2 * S), text, font=fnt, fill=255, anchor='mm')
    tm = np.asarray(tm).astype(np.float32) / 255
    h[:] = h - tm * 2                                       # stamped in
    img *= (1 - 0.72 * tm)[..., None]
    img[:] = mix(img, np.ones_like(img) * np.array([210, 190, 150], np.float32), np.clip(np.roll(np.roll(tm, S, 0), S, 1) - tm, 0, 1) * 0.35)
    for rx in (x0 + 6, x1 - 6):
        rivet(img, h, rx, (y0 + y1) / 2, 2.4, seed + rx)

# ---------------------------------------------------------------- plate
def build_static():
    img, h, chip = build_dial()
    mk = markings()
    paint(img, mk, chip, 41, wear=0.04)
    h -= mk * 0.4
    subdial(img, h, chip)
    # bezel bolts and their rust runs
    srcs = []
    for k in range(12):
        a = math.radians(k * 30 - 75)
        x, y = 233 + (BZ + 233) / 2 * math.cos(a), 233 + (BZ + 233) / 2 * math.sin(a)
        rivet(img, h, x, y, 5.5, 100 + k)
        if y < 380: srcs.append((x, y + 6, 26 + 30 * (y < 200), 3.2))
    # runs off the top of the dial edge
    rng = np.random.default_rng(5)
    for k in range(6):
        a = math.radians(-160 + k * 26 + rng.normal(0, 5))
        x, y = 233 + (DR - 1) * math.cos(a), 233 + (DR - 1) * math.sin(a)
        if y < 190: srcs.append((x, y, rng.uniform(25, 80), rng.uniform(1.5, 3.2)))
    streaks(img, srcs, 7)
    return img, h, chip

def plate_frame(static, frame):
    img, h, chip = static
    img = img.copy(); h = h.copy()
    cx, cy, r = WIN
    wm = soft_disc(cx, cy, r, 0.8)
    scene = window_scene(frame)
    d = np.hypot(xx / S - cx, yy / S - cy)
    scene *= np.clip(0.35 + (r - d) / 22, 0.35, 1.0)[..., None]                   # deep inside
    img = mix(img, scene, wm)
    h = np.where(wm > 0.5, -6, h)
    # riveted iron frame round the window
    fr = np.clip(soft_disc(cx, cy, r + 10, 0.8) - wm, 0, 1)
    frc = mix(ramp(fbm(12, 95), IRON), ramp(fbm(9, 96), RUST), np.clip(fbm(18, 97) * 1.3 - 0.2, 0, 1))
    sh = np.clip(soft_disc(cx + 2, cy + 4, r + 13, 3) - soft_disc(cx, cy, r + 10, 0.8), 0, 1)
    img *= (1 - 0.45 * sh)[..., None]
    img = mix(img, frc, fr)
    h = h + fr * (6 + np.sin(np.clip((d - r) / 10, 0, 1) * math.pi) * 5)
    for k in range(10):
        a = math.radians(k * 36 + 18)
        rivet(img, h, cx + (r + 5) * math.cos(a), cy + (r + 5) * math.sin(a), 2.8, 200 + k)
    # frame shadow falling onto the gears
    ish = np.clip(1 - (r - d) / 10, 0, 1) * wm
    img *= (1 - 0.7 * ish)[..., None]
    shade = light(h, 0.9)
    img = img * np.clip(shade, 0.45, 1.5)[..., None]
    out = np.clip(img, 0, 255).astype(np.uint8)
    im = Image.fromarray(out, 'RGB').resize((W, W), Image.LANCZOS)
    vign = Image.new('L', (W, W), 0)
    ImageDraw.Draw(vign).ellipse([0, 0, W - 1, W - 1], fill=255)
    black = Image.new('RGB', (W, W), (0, 0, 0))
    return Image.composite(im, black, vign)

# ---------------------------------------------------------------- hands
def hand(kind):
    """RGBA 466x466 pointing at 12, pivot at the centre."""
    m = Image.new('L', (N, N), 0); d = ImageDraw.Draw(m)
    c = C
    if kind == 'hour':
        L, w = 112, 10
        d.polygon([(c - w * S, c), (c - 6 * S, c - (L - 28) * S), (c - 16 * S, c - (L - 20) * S), (c, c - L * S),
                   (c + 16 * S, c - (L - 20) * S), (c + 6 * S, c - (L - 28) * S), (c + w * S, c)], fill=255)
        d.ellipse([c - 13 * S, c + 14 * S, c + 13 * S, c + 40 * S], fill=255)            # counterweight
        d.rectangle([c - 5 * S, c, c + 5 * S, c + 20 * S], fill=255)
        hole = [(c - 6 * S, c - (L - 10) * S, c + 6 * S, c - (L - 24) * S)]
    else:
        L, w = 170, 8
        d.polygon([(c - w * S, c), (c - 4 * S, c - (L - 24) * S), (c - 11 * S, c - (L - 22) * S), (c, c - L * S),
                   (c + 11 * S, c - (L - 22) * S), (c + 4 * S, c - (L - 24) * S), (c + w * S, c)], fill=255)
        d.rectangle([c - 3.5 * S, c, c + 3.5 * S, c + 34 * S], fill=255)
        d.ellipse([c - 10 * S, c + 28 * S, c + 10 * S, c + 48 * S], fill=255)
        hole = []
        d.ellipse([c - 17 * S, c - 17 * S, c + 17 * S, c + 17 * S], fill=255)            # hub
    for hb in hole:
        d.ellipse(hb, fill=0)
    # aged lume inlay down the shaft: pale cream between dark steel edges reads on any plate
    lm = Image.new('L', (N, N), 0); e = ImageDraw.Draw(lm)
    if kind == 'hour':
        e.polygon([(c - 4 * S, c - 16 * S), (c - 2.6 * S, c - (L - 30) * S), (c + 2.6 * S, c - (L - 30) * S), (c + 4 * S, c - 16 * S)], fill=255)
        e.polygon([(c - 10 * S, c - (L - 21) * S), (c, c - (L - 5) * S), (c + 10 * S, c - (L - 21) * S), (c, c - (L - 27) * S)], fill=255)
        e.ellipse([c - 8 * S, c - (L - 9) * S, c + 8 * S, c - (L - 25) * S], fill=0)
    else:
        e.polygon([(c - 3.2 * S, c - 20 * S), (c - 1.8 * S, c - (L - 26) * S), (c + 1.8 * S, c - (L - 26) * S), (c + 3.2 * S, c - 20 * S)], fill=255)
        e.polygon([(c - 6 * S, c - (L - 23) * S), (c, c - (L - 6) * S), (c + 6 * S, c - (L - 23) * S), (c, c - (L - 26) * S)], fill=255)
    if kind == 'hour':
        d.ellipse([c - 13 * S, c - 13 * S, c + 13 * S, c + 13 * S], fill=255)
    a = np.asarray(m.filter(ImageFilter.GaussianBlur(0.5 * S))).astype(np.float32) / 255
    seed = 300 if kind == 'hour' else 310
    # worn steel, light, so the hands read against the cream; a dark rim keeps the outline
    steel = ramp(fbm(14, seed), [(0.0, (16, 17, 21)), (0.5, (30, 32, 39)), (1.0, (48, 52, 62))])
    rc, rt = rust_tex(seed + 1, cell=12)
    inner = np.clip(blur(a, 1.6 * S) * 2 - 1, 0, 1)
    rim = np.clip(a - inner, 0, 1)
    rustm = np.clip((fbm(10, seed + 2) - 0.80) * 2.0, 0, 0.35)
    col = mix(steel, rc, rustm)
    col = mix(col, np.ones_like(col) * np.array([150, 148, 142], np.float32), np.clip(rim * 1.2, 0, 0.8))
    hgt = blur(a, 2 * S) * 8 + rt * 1.2
    if kind == 'minute':                                 # a hex nut on the hub
        ang = np.arctan2(DY, DX); rr = np.hypot(DX, DY) / S
        hexr = 9 / np.cos(((ang + math.pi / 6) % (math.pi / 3)) - math.pi / 6)
        hm = np.clip((hexr - rr) * S * 0.7 + 0.5, 0, 1)
        col = mix(col, ramp(fbm(5, 320), IRON) * 1.1, hm)
        hgt = hgt + blur(hm, 0.8 * S) * 6
        bore = np.clip((3 - rr) * S * 0.7 + 0.5, 0, 1)
        col *= (1 - 0.8 * bore)[..., None]
    lume = np.asarray(lm.filter(ImageFilter.GaussianBlur(0.5 * S))).astype(np.float32) / 255 * a
    lumec = ramp(fbm(6, seed + 5, 3), [(0.0, (196, 176, 128)), (1.0, (232, 214, 166))])
    lumec = mix(lumec, ramp(fbm(5, seed + 6, 3), RUST), np.clip((fbm(8, seed + 7) - 0.82) * 2.5, 0, 0.45))
    col = mix(col, lumec * 0.9, lume)
    hgt = hgt - lume * 1.5                                  # set into the steel
    col *= np.clip(light(hgt, 1.2), 0.35, 1.7)[..., None]
    # a near-black outline round the whole hand separates it from the plate
    ol = np.clip(blur(a, 1.1 * S) * 3, 0, 1)
    oa = np.maximum(a, ol * 0.9)
    col = mix(np.ones_like(col) * np.array([10, 8, 7], np.float32), col, np.where(oa > 0, a / np.maximum(oa, 1e-6), 0))
    rgba = np.dstack([np.clip(col, 0, 255), oa * 255]).astype(np.uint8)
    return Image.fromarray(rgba, 'RGBA').resize((W, W), Image.LANCZOS)

def second_hand():
    m = Image.new('L', (N, N), 0); d = ImageDraw.Draw(m); c = C
    d.polygon([(c - 2.4 * S, c + 12 * S), (c - 1.3 * S, c - 34 * S), (c, c - 39 * S), (c + 1.3 * S, c - 34 * S), (c + 2.4 * S, c + 12 * S)], fill=255)
    d.ellipse([c - 4.5 * S, c + 8 * S, c + 4.5 * S, c + 17 * S], fill=255)        # counterweight
    d.ellipse([c - 5 * S, c - 5 * S, c + 5 * S, c + 5 * S], fill=255)
    a = np.asarray(m.filter(ImageFilter.GaussianBlur(0.4 * S))).astype(np.float32) / 255
    col = np.ones((N, N, 3), np.float32) * np.array([196, 42, 28], np.float32)
    col = mix(col, ramp(fbm(4, 330, 2), RUST), np.clip((fbm(5, 331, 3) - 0.70) * 2, 0, 0.5))
    hub = np.clip((4.5 - np.hypot(DX, DY) / S) * S, 0, 1)
    col = mix(col, ramp(fbm(3, 332, 2), IRON) * 1.4, hub)
    ol = np.clip(blur(a, 0.8 * S) * 3, 0, 1)                # dark outline, as on the big hands
    oa = np.maximum(a, ol * 0.85)
    col = mix(np.ones_like(col) * np.array([12, 8, 6], np.float32), col, np.where(oa > 0, a / np.maximum(oa, 1e-6), 0))
    rgba = np.dstack([np.clip(col, 0, 255), oa * 255]).astype(np.uint8)
    return Image.fromarray(rgba, 'RGBA').resize((W, W), Image.LANCZOS)

def with_shadow(base, sprite, angle, pivot=(233, 233), at=(233, 233), off=(3, 6), strength=150):
    rot = sprite.rotate(-angle, resample=Image.BICUBIC, center=pivot)
    if at != pivot:
        moved = Image.new('RGBA', (W, W), (0, 0, 0, 0))
        moved.paste(rot, (at[0] - pivot[0], at[1] - pivot[1]))
        rot = moved
    sh = rot.getchannel('A').filter(ImageFilter.GaussianBlur(3))
    shadow = Image.new('RGBA', (W, W), (0, 0, 0, 0))
    shadow.putalpha(sh.point(lambda v: v * strength // 255))
    base.alpha_composite(shadow, off)
    base.alpha_composite(rot)

if __name__ == '__main__':
    static = build_static()
    hh, mh, sh = hand('hour'), hand('minute'), second_hand()
    for n, im in (('hand_hour', hh), ('hand_minute', mh), ('hand_second', sh)):
        im.save(os.path.join(OUT, n + '.png'))
    frames = []
    for fr in range(FRAMES):
        p = plate_frame(static, fr)
        p.save(os.path.join(OUT, 'plate_%02d.png' % fr))
        frames.append(p)
        print('frame', fr, flush=True)
    hr, mn, sc = 10, 8, 37
    gif = []
    for t in range(24):
        s = (sc + t) % 60
        base = frames[t % FRAMES].convert('RGBA')
        with_shadow(base, sh, s * 6, at=(233, 128), off=(1, 2), strength=110)
        with_shadow(base, hh, (hr % 12) * 30 + mn * 0.5 + s / 120, off=(4, 7))
        with_shadow(base, mh, mn * 6 + s * 0.1, off=(5, 9))
        gif.append(base)
        if t == 0: base.save(os.path.join(OUT, 'still.png'))
    pal = [g.convert('RGB') for g in gif]
    pal[0].save(os.path.join(OUT, 'rustyiron.gif'), save_all=True, append_images=pal[1:], duration=1000, loop=0)
    print('ok')
