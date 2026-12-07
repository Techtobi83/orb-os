"""The README's theme overview: every theme in themes/ that is ours, three screens each, and a
fourth, the clock at night, for themes that ship night pictures.

    python tools/theme_overview.py [out.jpg]        # default docs/img/themes-overview.jpg

Rendered from each theme's own art and style files: the clock plate with its hands at their
pivots and the date window and day ring where the theme shows them, the flight radar's plate and
rings with a few aircraft as the theme draws them (tinted arrow, class pictures, rotated or
mirrored), and the splash. Values the firmware writes at run time (version, labels on the
radar) are left out, so what is shown is the theme and nothing invented.
"""
import json, math, os, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TH = os.path.join(REPO, 'themes')
SORA = os.path.join(REPO, 'assets', 'fonts', 'Sora-Variable.ttf')
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, 'docs', 'img', 'themes-overview.jpg')

THEMES = [   # folder, title, line
    ('techtobi', 'Tagesring', 'The chronometer: brass and orange, day ring, balance wheel at 9; the northern sky at night'),
    ('techtobi-blau', 'Tagesring Blau', 'The same watch in midnight blue'),
    ('techtobi-petrol', 'Tagesring Petrol', 'The same watch in deep petrol'),
    ('techtobi-weinrot', 'Tagesring Weinrot', 'The same watch in wine red'),
    ('advent', 'Adventsring', 'Fir green and snow; aircraft fly as reindeer and sleighs; Christmas Eve at night'),
    ('rustyiron', 'RustyIron', 'Rusty works clock on tread plate; vintage aircraft on an old chart; a fire behind the gears at night'),
    ('funk-hell', 'Apfelfunk', 'Frosted glass over soft red light, in the style of iOS; silver glass under a night sky from sunset'),
    ('sauerland', 'Sauerland', 'Slate, Fachwerk and the thousand hills; a night dial from sunset'),
    ('lueneburg', 'Lüneburg', 'Gothic brick, salt and the Stintmarkt by the Ilmenau; a night dial from sunset'),
    ('rheintal', 'Rheintal', 'The Rhine, the Drachenfels and the Siebengebirge; a night dial from sunset'),
]
# The date window's face where a theme ships font_date.bin (2.40.0): the TTF it was made from.
# (ttf, px, variation axes or None for a static face)
DATE_TTF = {t: (os.path.join(REPO, 'tools', 'theme_funk', 'fonts', 'Inter.ttf'), 26, [26, 600]) for t in ('funk-hell',)}
DATE_TTF['sauerland'] = (os.path.join(REPO, 'tools', 'theme_sauerland', 'fonts', 'AlegreyaSans-Bold.ttf'), 22, None)
DATE_TTF['lueneburg'] = (os.path.join(REPO, 'tools', 'theme_lueneburg', 'fonts', 'Grenze[wght].ttf'), 22, [700])
DATE_TTF['rheintal'] = (os.path.join(REPO, 'tools', 'theme_rheintal', 'fonts', 'SourceSans3[wght].ttf'), 22, [700])
W = 466; C = 233
HH, MM, SS = 10, 9, 36                       # the time every clock shows


def font(px, wt=400):
    f = ImageFont.truetype(SORA, px); f.set_variation_by_axes([wt]); return f


def rgb(v):
    return ((v >> 16) & 255, (v >> 8) & 255, v & 255)


def rot_at(base, im, pivot, center, deg, dx=0, dy=0):
    """Rotate im clockwise by deg about pivot and put the pivot at center (+dx, dy)."""
    w, h = im.size; n = 2 * (w + h)
    big = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    big.paste(im, (n // 2 - pivot[0], n // 2 - pivot[1]))
    big = big.rotate(-deg, resample=Image.BICUBIC, center=(n // 2, n // 2))
    base.alpha_composite(big, (center[0] + dx - n // 2, center[1] + dy - n // 2))


def has_night(t):
    return os.path.exists(os.path.join(TH, t, 'clock_plate_n.png'))


def clock(t, night=False):
    """night: each picture's <name>_n.png where the theme ships one, as the Orb does after sunset."""
    D = os.path.join(TH, t)
    def img(n):
        nn = n[:-4] + '_n.png'
        if night and os.path.exists(os.path.join(D, nn)): n = nn
        return Image.open(os.path.join(D, n)).convert('RGBA')
    cs = json.load(open(os.path.join(D, 'clock_style.json'), encoding='utf-8'))
    b = img('clock_plate.png')
    d = ImageDraw.Draw(b)
    if cs.get('dayRing'):                     # 24 h ring, midnight at the bottom, a late-autumn day
        R, Wd = 214, 9
        box = [C - R - Wd / 2, C - R - Wd / 2, C + R + Wd / 2, C + R + Wd / 2]
        ang = lambda h: h / 24 * 360 + 90
        d.ellipse(box, outline=(0x16, 0x1B, 0x24), width=Wd)
        d.arc(box, ang(8.2), ang(16.4), fill=rgb(cs.get('dayRingColor', 0xD0922E)), width=Wd)
        a = math.radians(ang(HH + MM / 60)); sx, sy = C + R * math.cos(a), C + R * math.sin(a)
        d.ellipse([sx - 6, sy - 6, sx + 6, sy + 6], fill=(0xF5, 0xB3, 0x42), outline=(0x3A, 0x2A, 0x10))
    dt = cs.get('dateDE', {})
    if dt.get('show'):
        f = font(26)
        ttf, px, axes = DATE_TTF.get(t, (None, 26, None))
        if ttf and os.path.exists(ttf):
            f = ImageFont.truetype(ttf, px)
            if axes: f.set_variation_by_axes(axes)
        wd, dy = 'DO ', '24'
        wa, da = d.textlength(wd, font=f), d.textlength(dy, font=f)
        x0 = dt.get('x', 339) - (wa + da) / 2; y = dt.get('y', 233)
        d.text((x0, y), wd, font=f, fill=rgb(dt.get('wdColor', 0xF2F0EA)), anchor='lm')
        d.text((x0 + wa, y), dy, font=f, fill=rgb(dt.get('color', 0xF5B342)), anchor='lm')
    hs = cs['hands']; sh = hs.get('shadow', {})
    deg = {'hour': (HH % 12 + MM / 60) * 30, 'minute': (MM + SS / 60) * 6, 'second': SS * 6, 'static1': -14, 'static2': 0}
    names = ['hour', 'minute', 'second', 'static1', 'static2']
    for i in hs.get('order', [3, 4, 0, 1, 2]):
        k = names[i]; h = hs.get(k, {})
        if not h.get('show'): continue
        spr = 'clock_%s.png' % k if k.startswith('static') else 'clock_hand_%s.png' % k
        if not os.path.exists(os.path.join(D, spr)): continue
        piv, cen = (h['pivotX'], h['pivotY']), (h.get('centerX', C), h.get('centerY', C))
        a = deg[k] if (k != 'static1' or cs.get('swing1', {}).get('amp', 1)) else 0
        sp = os.path.join(D, 'clock_shadow_%s.png' % k)
        if sh.get('on') and os.path.exists(sp):
            rot_at(b, img('clock_shadow_%s.png' % k), piv, cen, a, sh.get('dx', 4), sh.get('dy', 6))
        rot_at(b, img(spr), piv, cen, a)
    return b


PLANES = [   # x, y, track, class (a seen-from-above, spread over the scope)
    (150, 150, 105, 'large'), (330, 300, 300, 'small'), (262, 112, 250, 'heavy'),
    (310, 206, 70, 'heli'), (132, 318, 20, 'light'), (205, 372, 340, 'large')]


def radar(t):
    D = os.path.join(TH, t)
    img = lambda n: Image.open(os.path.join(D, n)).convert('RGBA')
    rs = json.load(open(os.path.join(D, 'radar_style.json'), encoding='utf-8'))
    b = img('radar_plate.png')
    if rs.get('ringsPlate', True) and os.path.exists(os.path.join(D, 'radar_rings.png')):
        b.alpha_composite(img('radar_rings.png'))
    if rs.get('sweepEnabled', True):          # the sweep's trailing wedge
        col = rgb(rs.get('sweepColor', 0xF5B342)); op = rs.get('sweepOpacity', 30)
        lay = Image.new('RGBA', b.size, (0, 0, 0, 0)); ld = ImageDraw.Draw(lay)
        for k in range(48):
            ld.pieslice([C - 205, C - 205, C + 205, C + 205], -50 - k - 1, -50 - k, fill=col + (int(op * 2.2 * (1 - k / 48)),))
        ld.line([C, C, C + 205 * math.cos(math.radians(-50)), C + 205 * math.sin(math.radians(-50))], fill=col + (min(255, op * 6),), width=2)
        b.alpha_composite(lay)
    classes = rs.get('blipClassImages')
    for x, y, trk, cl in PLANES:
        fn = 'radar_blip_%s.png' % cl if classes and os.path.exists(os.path.join(D, 'radar_blip_%s.png' % cl)) else 'radar_blip.png'
        im = img(fn)
        if rs.get('blipImageTint', True) and rs.get('blipFixedColorMode'):
            tint = Image.new('RGBA', im.size, rgb(rs.get('blipFixedColor', 0xF5B342)) + (255,))
            tint.putalpha(im.getchannel('A')); im = tint
        if rs.get('blipMirrorWest'):
            if 180 < trk < 360: im = im.transpose(Image.FLIP_LEFT_RIGHT)
        elif rs.get('blipRotate', True):
            im = im.rotate(-trk, resample=Image.BICUBIC, expand=True)
        b.alpha_composite(im, (x - im.width // 2, y - im.height // 2))
    if rs.get('centerEnabled', True):
        d = ImageDraw.Draw(b); r = rs.get('centerRadius', 4); r2 = rs.get('centerInnerRadius', 0)
        d.ellipse([C - r, C - r, C + r, C + r], fill=rgb(rs.get('centerColor', 0xF5B342)))
        if r2: d.ellipse([C - r2, C - r2, C + r2, C + r2], fill=rgb(rs.get('centerInnerColor', 0xFFFFFF)))
    return b


def splash(t):
    return Image.open(os.path.join(TH, t, 'splash.png')).convert('RGBA')


def device(screen, dia):
    """The round display in a dark metal bezel, with a soft shadow."""
    m = Image.new('L', (W, W), 0); ImageDraw.Draw(m).ellipse([0, 0, W - 1, W - 1], fill=255)
    s = Image.new('RGBA', (W, W), (0, 0, 0, 0)); s.paste(screen, (0, 0), m)
    bez = int(dia * 0.07); full = dia + 2 * bez; pad = 30
    out = Image.new('RGBA', (full + 2 * pad, full + 2 * pad), (0, 0, 0, 0))
    sh = Image.new('L', out.size, 0)
    ImageDraw.Draw(sh).ellipse([pad + 4, pad + 16, pad + full + 4, pad + full + 16], fill=190)
    out.paste(Image.new('RGBA', out.size, (0, 0, 0, 255)), (0, 0), sh.filter(ImageFilter.GaussianBlur(16)))
    ring = Image.new('RGBA', (full, full), (0, 0, 0, 0)); rd = ImageDraw.Draw(ring)
    for a in range(360):
        v = int(58 + 30 * math.cos(math.radians(a - 225)))
        rd.pieslice([0, 0, full - 1, full - 1], a - 0.6, a + 1.6, fill=(v, v + 1, v + 4, 255))
    rd.ellipse([bez - 5, bez - 5, full - bez + 4, full - bez + 4], fill=(4, 4, 5, 255))
    ring.alpha_composite(s.resize((dia, dia), Image.LANCZOS), (bez, bez))
    out.alpha_composite(ring, (pad, pad))
    return out


if __name__ == '__main__':
    DIA, COLW, ROWH, TOP, SIDE = 330, 440, 520, 150, 60
    WID = SIDE * 2 + COLW * 4
    canvas = Image.new('RGBA', (WID, TOP + ROWH * len(THEMES) + 40), (16, 17, 19, 255))
    g = Image.radial_gradient('L').resize(canvas.size)
    canvas = Image.composite(canvas, Image.new('RGBA', canvas.size, (30, 31, 35, 255)), g)
    d = ImageDraw.Draw(canvas)
    d.text((WID // 2, 62), 'The Orb OS themes', font=font(52, 600), fill=(0xF2, 0xF0, 0xEA), anchor='mm')
    d.text((WID // 2, 112), 'Clock  ·  Flight radar  ·  Splash  ·  Night dial, where the theme has one', font=font(26, 300), fill=(0xA8, 0xA3, 0x99), anchor='mm')
    for r, (t, title, line) in enumerate(THEMES):
        if not os.path.isdir(os.path.join(TH, t)): print('missing', t); continue
        y0 = TOP + r * ROWH
        d.line([SIDE, y0 + 4, WID - SIDE, y0 + 4], fill=(48, 50, 56), width=1)
        d.text((SIDE, y0 + 44), title, font=font(36, 600), fill=(0xF2, 0xF0, 0xEA), anchor='lm')
        tw = d.textlength(title, font=font(36, 600))
        d.text((SIDE + tw + 24, y0 + 46), line, font=font(22, 300), fill=(0xA8, 0xA3, 0x99), anchor='lm')
        for c, scr in enumerate((clock(t), radar(t), splash(t)) + ((clock(t, True),) if has_night(t) else ())):
            dv = device(scr, DIA)
            canvas.alpha_composite(dv, (SIDE + c * COLW + COLW // 2 - dv.width // 2, y0 + 80))
            d = ImageDraw.Draw(canvas)
    canvas.convert('RGB').save(OUT, quality=88, optimize=True)
    print(OUT, canvas.size, os.path.getsize(OUT) // 1024, 'KB')
