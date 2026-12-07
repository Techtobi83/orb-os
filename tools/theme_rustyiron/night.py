"""RustyIron at night: a fire behind the gears.

    python tools/theme_rustyiron/night.py            # writes the night pictures into themes/rustyiron
    python tools/theme_rustyiron/night.py <dir>      # a preview: the night plate and hands into <dir>

From sunset (night pictures, firmware 2.42.0) the works clock stands in the dark and a fire
burns behind its gear train: embers at the bottom of the round window, flames above them, and
the three wheels black against it with their edges lit from behind. The firelight falls out of
the window onto the tread plate and the numerals round it; the rest of the dial is dark. The
seconds gauge at the top is lit from behind like an old pressure gauge, its hand a silhouette
against it, and the corroded iron bezel glows a dull red like iron that has been in the fire.

The flames rise with the gear animation: 31 night tiles of the window (clock_plate_NN_n.png,
same place and size as the day ones, firmware 2.39.0 tiles) over the night plate, and the loop
closes because the flame field is rolled by exactly one canvas height over the 32 frames.
Everything outside the window is the same in every frame, so the tiles meet the plate without
a seam: the light spilling out of the window does not flicker, only the fire inside it.
"""
import importlib.util, json, math, os, sys
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
spec = importlib.util.spec_from_file_location('rost', os.path.join(HERE, 'rost.py'))
r = importlib.util.module_from_spec(spec); spec.loader.exec_module(r)
sys.path.insert(0, os.path.dirname(HERE))
import theme_recolor as RC                      # noqa: E402  fnv() for assetsHash

N, S, W = r.N, r.S, r.W
N_FR, TX, TY, T = 32, 153, 220, 162             # tiles.py: frame 0 the plate, 1..31 window tiles
CX, CY, WR = r.WIN
D = np.hypot(r.xx / S - CX, r.yy / S - CY)      # distance from the window's centre, 466-px units
SUB = (233, 128, 46)                            # the seconds gauge (rost.subdial)

FIRE = [(0.00, (14, 3, 2)), (0.25, (90, 14, 4)), (0.45, (190, 52, 8)), (0.65, (250, 120, 24)),
        (0.82, (255, 190, 70)), (1.00, (255, 240, 170))]
AMBIENT = np.array([0.16, 0.15, 0.17], np.float32)       # moonless workshop
FIRELIGHT = np.array([1.15, 0.55, 0.22], np.float32)     # the colour the fire casts
BACKLIT = np.array([1.08, 0.90, 0.62], np.float32)       # the gauge lit from behind

# The flame field, tall noise stretched upward, computed once; each frame rolls it upward.
_FLAME = None
def flame_field():
    global _FLAME
    if _FLAME is None:
        b = r.fbm(34, 901, 4, shape=(2 * N // 3, N))                    # tongues: three times taller than wide
        b = np.asarray(Image.fromarray(b, 'F').resize((N, 2 * N), Image.BICUBIC))
        w = (np.arange(N, dtype=np.float32) / N)[:, None]
        a = b[N:] * (1 - w) + b[:N] * w                                  # periodic in y: row N meets row 0
        a = (a - a.mean()) / (a.std() * 4) + 0.5
        _FLAME = np.clip(a, 0, 1).astype(np.float32)
    return _FLAME


def fire(t):
    """The fire behind the gears at loop phase t (0..1), RGB float."""
    n = np.roll(flame_field(), -int(round(t * N)), axis=0)          # rises; t=1 is t=0 again
    up = np.clip((CY + WR - r.yy / S) / (2 * WR), 0, 1)             # 0 at the window's bottom, 1 at its top
    heat = (1.0 - up) ** 1.3 * 1.05 + (n - 0.5) * 0.95 - 0.08
    coals = np.clip((up < 0.22) * (r.fbm(3, 903, 2) - 0.45) * 3, 0, 1) * (1 - up / 0.22)
    heat = np.clip(np.maximum(heat * (0.75 + 0.25 * np.clip(up * 5, 0, 1)), coals * 0.8), 0, 1)
    return r.ramp(heat, FIRE)


def window_night(frame, t):
    img = fire(t)
    warm = np.array([0.62, 0.40, 0.28], np.float32)        # the day wheels, lit only by the fire
    for g, a in zip(r.TRAIN[::-1], r.gear_angles(frame)[::-1]):
        x0, y0, col, m = r.gear_layer(g['cx'], g['cy'], g['T'], r.MOD, g['spokes'], a, g['seed'])
        r.compose_layer2(img, (x0, y0, col * warm, m), shadow=(4, 7, 0.55))
    return img


def lighting():
    """Light per pixel outside the window: ambient, the fire's spill and the backlit gauge."""
    spill = np.clip(1 - (D - WR) / 95, 0, 1) ** 1.7 * (D > WR - 2)
    lit = AMBIENT[None, None, :] + FIRELIGHT[None, None, :] * (spill * 1.05)[..., None]
    sd = np.hypot(r.xx / S - SUB[0], r.yy / S - SUB[1])
    face = np.clip((SUB[2] - 4 - sd) * S * 0.7 + 0.5, 0, 1)
    lit = lit * (1 - face[..., None]) + BACKLIT[None, None, :] * face[..., None]
    halo = np.clip(1 - np.abs(sd - SUB[2] - 2) / 9, 0, 1) * (sd > SUB[2] - 4)          # light leaking at the rim
    return lit, halo


def ember_bezel():
    """The corroded bezel glowing like iron out of the fire: hot where the rust is deep."""
    hot = 0.65 * r.fbm(60, 904, 5) + 0.35 * r.fbm(14, 905, 3)
    t = np.clip((r.R - r.BZ + 3) / (233 - r.BZ + 3), 0, 1) * (r.R < 233)
    band = np.sin(t * math.pi) ** 0.8
    k = (0.22 + np.clip((hot - 0.3) * 1.15, 0, 1) ** 1.6 * 0.95) * band       # a dull red everywhere, hotter in places
    return r.ramp(k, [(0, (0, 0, 0)), (0.35, (120, 20, 6)), (0.7, (200, 55, 12)), (1.0, (245, 120, 35))]) * 0.75


def plate_night(static, frame, t, lit_halo, ember):
    """rost.plate_frame with the window on fire and the dial in the dark."""
    img, h, chip = static
    img = img.copy(); h = h.copy()
    wm = r.soft_disc(CX, CY, WR, 0.8)
    scene = window_night(frame, t)
    scene *= np.clip(0.55 + (WR - D) / 22, 0.55, 1.0)[..., None]       # the frame's shadow, lighter: it is lit
    fr = np.clip(r.soft_disc(CX, CY, WR + 10, 0.8) - wm, 0, 1)
    frc = r.mix(r.ramp(r.fbm(12, 95), r.IRON), r.ramp(r.fbm(9, 96), r.RUST), np.clip(r.fbm(18, 97) * 1.3 - 0.2, 0, 1))
    sh = np.clip(r.soft_disc(CX + 2, CY + 4, WR + 13, 3) - r.soft_disc(CX, CY, WR + 10, 0.8), 0, 1)
    img *= (1 - 0.45 * sh)[..., None]
    img = r.mix(img, frc, fr)
    h = np.where(wm > 0.5, -6, h)
    h = h + fr * (6 + np.sin(np.clip((D - WR) / 10, 0, 1) * math.pi) * 5)
    for k in range(10):
        a = math.radians(k * 36 + 18)
        r.rivet(img, h, CX + (WR + 5) * math.cos(a), CY + (WR + 5) * math.sin(a), 2.8, 200 + k)
    img = img * np.clip(r.light(h, 0.9), 0.45, 1.5)[..., None]
    lit, halo = lit_halo
    img = img * lit + ember
    img = img * (1 - wm[..., None]) + scene * wm[..., None]               # the fire is its own light
    out = np.clip(img, 0, 255).astype(np.uint8)
    im = Image.fromarray(out, 'RGB').resize((W, W), Image.LANCZOS)
    vign = Image.new('L', (W, W), 0)
    from PIL import ImageDraw
    ImageDraw.Draw(vign).ellipse([0, 0, W - 1, W - 1], fill=255)
    return Image.composite(im, Image.new('RGB', (W, W)), vign).convert('RGBA')


def dim(im, f, tint=(1, 1, 1)):
    a = np.asarray(im.convert('RGBA')).astype(np.float32)
    a[..., :3] *= np.array(tint, np.float32) * f
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), 'RGBA')


def night_hands(theme):
    """Hour and minute hands in the dark with a little warm light; the seconds hand a silhouette
    against its lit gauge."""
    return {'clock_hand_hour_n.png': dim(Image.open(os.path.join(theme, 'clock_hand_hour.png')), 0.36, (1.2, 0.85, 0.65)),
            'clock_hand_minute_n.png': dim(Image.open(os.path.join(theme, 'clock_hand_minute.png')), 0.36, (1.2, 0.85, 0.65)),
            'clock_hand_second_n.png': dim(Image.open(os.path.join(theme, 'clock_hand_second.png')), 0.32)}


def main(preview=None):
    theme = os.path.join(REPO, 'themes', 'rustyiron')
    static = r.build_static()
    lit_halo, ember = lighting(), ember_bezel()
    pics = night_hands(theme)
    frames = [0] if preview else range(N_FR)
    for i in frames:
        p = plate_night(static, i * r.FRAMES / N_FR, i / N_FR, lit_halo, ember)
        if i == 0: pics['clock_plate_n.png'] = p
        else: pics['clock_plate_%02d_n.png' % i] = p.crop((TX, TY, TX + T, TY + T))
        print(i, end=' ', flush=True)
    print()
    dst = preview or theme
    os.makedirs(dst, exist_ok=True)
    for n, im in pics.items(): im.save(os.path.join(dst, n), optimize=True)
    if preview: return
    tj = os.path.join(theme, 'theme.json')
    t = json.load(open(tj, encoding='utf-8'))
    t['assets'] = sorted(set(t['assets']) | set(pics))
    t['assetsHash'] = RC.fnv(theme, t['assets'])
    json.dump(t, open(tj, 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    print('rustyiron: %d night pictures, assetsHash %d' % (len(pics), t['assetsHash']))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else None)
