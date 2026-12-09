"""Apfelfunk: an iOS-style glass theme in red, black and white, with a night face.

    python tools/theme_funk/make.py

Writes themes/funk-hell/ (display name "Apfelfunk"; the folder keeps its old name, so an Orb
that has Funk Hell installs this over it) from nothing but this script, the repo and
the Inter typeface (downloaded from google/fonts into fonts/, SIL OFL 1.1). A special edition
in the colours of a podcast the owner likes; no wordmark or logo of anyone's is drawn, only
the colours and a radio-wave motif (a dot and three arcs).

Every screen is a wallpaper of soft red light seen through frosted glass. The clock has Inter
numerals, a minute track, Apple-style hands (a thin neck, then a rounded bar) and a red
second hand; the date sits in a glass capsule and is written by the firmware (font_date.bin
and dateDE.wdColor, firmware 2.40.0). The Forecast page keeps dark glass in both variants,
because the firmware draws its text light.

Until 2.44.0 this was two themes, Funk Hell and Funk Dunkel. Merged (owner, 2026-12-07): the
light theme by day, and from sunset night pictures (<name>_n.png, firmware 2.42.0). The text
stays dark, because the firmware swaps pictures and not colours at night, so the night glass
stays light: a cool, silvery frost in front of a night sky, deep blue with dimmed crimson and a
little violet, where by day it is soft red light on white.
"""
import json, math, os, shutil, subprocess, sys, urllib.request
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(REPO, 'themes', 'techtobi')        # style files to start from
FD = os.path.join(HERE, 'fonts')
OUT = os.path.join(HERE, 'out')
INTER = os.path.join(FD, 'Inter.ttf')
INTER_URL = 'https://github.com/google/fonts/raw/main/ofl/inter/Inter%5Bopsz,wght%5D.ttf'

W, S = 466, 3
N = W * S; C = N / 2
RED = (221, 8, 20)
TEXT = ''.join(chr(c) for c in range(32, 127)) + 'äöüÄÖÜß°—–·…×€→'

yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
RR = np.hypot(xx - C, yy - C)


def hexc(c): return (c[0] << 16) | (c[1] << 8) | c[2]


def font(px, wt):
    f = ImageFont.truetype(INTER, int(px * S))
    f.set_variation_by_axes([max(14, min(32, px)), wt]); return f


class V:
    """One variant's palette. night: the night pictures of the light theme (same ink)."""
    def __init__(self, dark, night=False):
        self.dark, self.night = dark, night
        self.ink = (245, 245, 247) if dark else (18, 18, 20)
        self.mute = (150, 148, 152) if dark else (112, 110, 114)
        self.slug = 'funk-dunkel' if dark else 'funk-hell'
        self.name = 'Funk Dunkel' if dark else 'Apfelfunk'


# ------------------------------------------------------------------------- materials
NIGHT_BLOBS = [(0.16, 0.12, 0.46, (150, 6, 24), 0.85), (0.95, 0.88, 0.52, (58, 18, 96), 0.8),
               (0.86, 0.12, 0.26, (210, 40, 52), 0.35), (0.08, 0.95, 0.32, (28, 40, 110), 0.6)]


def wallpaper(dark, seed=0, night=False):
    """Soft red light on white, or glowing red on near-black, like an iOS wallpaper; at night a
    deep blue sky with the red dimmed to crimson and a violet glow opposite."""
    u, v = xx / N, yy / N
    img = np.ones((N, N, 3), np.float32) * np.array((10, 12, 24) if night else (14, 12, 14) if dark else (246, 244, 244), np.float32)
    blobs = NIGHT_BLOBS if night else ([(0.15, 0.10, 0.45, (200, 6, 18), 0.9), (0.95, 0.90, 0.50, (110, 0, 14), 0.9),
              (0.85, 0.15, 0.28, (255, 70, 60), 0.35)] if dark else
             [(0.18, 0.12, 0.42, RED, 0.95), (0.95, 0.85, 0.48, (150, 0, 20), 0.85),
              (0.88, 0.10, 0.30, (255, 90, 70), 0.55), (0.10, 0.95, 0.30, (255, 140, 120), 0.35)])
    for x, y, r, col, a in blobs:
        d = np.exp(-(((u - x) ** 2 + (v - y) ** 2) / (r * r)) * 2.2) * a
        img = img * (1 - d[..., None]) + np.array(col, np.float32) * d[..., None]
    return img


def glass(dark, R, wall=None, tint_a=None, night=False):
    """The wallpaper with a frosted glass disc of radius R (466-px units) laid on it. At night
    (light theme only) the frost is a cool silver, light enough for the same dark text."""
    wall = wallpaper(dark, night=night) if wall is None else wall
    R = R * S
    wim = Image.fromarray(np.clip(wall, 0, 255).astype(np.uint8))
    frost = np.asarray(wim.filter(ImageFilter.GaussianBlur(26 * S))).astype(np.float32)
    tint, ta = ((28, 26, 30), 0.55) if dark else ((222, 224, 234), 0.80) if night else ((255, 255, 255), 0.58)
    if tint_a is not None: ta = tint_a + (0.14 if night else 0)
    frost = frost * (1 - ta) + np.array(tint, np.float32) * ta
    inside = np.clip((R - RR) / (1.2 * S), 0, 1)
    sheen = np.clip(1 - np.hypot(xx - C * 0.62, yy - C * 0.45) / (R * 1.25), 0, 1) ** 2
    frost = frost + (24 if dark else 18) * sheen[..., None]
    shade = np.clip((yy - C) / R, 0, 1) ** 2
    frost = frost * (1 - (0.10 if dark else 0.05) * shade[..., None])
    sh = np.asarray(Image.fromarray((inside * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(10 * S))).astype(np.float32) / 255
    sh = np.roll(sh, 6 * S, 0)
    out = wall * (1 - 0.28 * sh[..., None] * (1 - inside[..., None]))
    out = out * (1 - inside[..., None]) + frost * inside[..., None]
    rim = np.exp(-((RR - R) / (1.1 * S)) ** 2) * (0.8 + 0.25 * np.clip((C - yy) / R, -1, 1))
    out = out + (255 - out) * (rim * (0.45 if dark else 0.5 if night else 0.85))[..., None]
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).convert('RGBA')


def waves(d, cx, cy, s, col, width):
    """The radio motif: a dot and three arcs opening to the upper right."""
    r0 = 3.2 * s
    d.ellipse([cx - r0, cy - r0, cx + r0, cy + r0], fill=col)
    for k in (1, 2, 3):
        r = (4 + 5.2 * k) * s
        d.arc([cx - r, cy - r, cx + r, cy + r], -95, 5, fill=col, width=int(width))


def pill(im, box, dark):
    pl = Image.new('RGBA', im.size, (0, 0, 0, 0))
    ImageDraw.Draw(pl).rounded_rectangle(box, (box[3] - box[1]) / 2, fill=(255, 255, 255, 34) if dark else (255, 255, 255, 170),
                                         outline=(255, 255, 255, 70) if dark else (255, 255, 255, 255), width=int(S))
    im.alpha_composite(pl)


def final(im, mask=True):
    """Down to 466 px; outside the round display black (the panel is round)."""
    im = im.resize((W, W), Image.LANCZOS).convert('RGB')
    if not mask: return im.convert('RGBA')
    m = Image.new('L', (W, W), 0); ImageDraw.Draw(m).ellipse([0, 0, W - 1, W - 1], fill=255)
    return Image.composite(im, Image.new('RGB', (W, W)), m).convert('RGBA')


# ------------------------------------------------------------------------- screens
# The clock's glass. 196 left a 37 px red rim, which read heavy; 205 is 25 % less rim, and
# everything on the dial grows with the glass by K so the proportions stay as designed.
R_DIAL = 205
K = R_DIAL / 196
DATE_X, DATE_Y = round(233 + 69 * K), 233


def clock_plate(v):
    im = glass(v.dark, R_DIAL, night=v.night); d = ImageDraw.Draw(im)
    for m in range(60):
        a = math.radians(m * 6 - 90); hr = m % 5 == 0
        r1, r2 = (186 if hr else 188) * K * S, (170 if hr else 176) * K * S
        d.line([C + r1 * math.cos(a), C + r1 * math.sin(a), C + r2 * math.cos(a), C + r2 * math.sin(a)],
               fill=v.ink if hr else v.mute, width=int((2.6 if hr else 1.2) * S))
    f = font(round(36 * K), 560)
    for h in range(1, 13):
        a = math.radians(h * 30 - 90); r = 146 * K * S
        d.text((C + r * math.cos(a), C + r * math.sin(a)), str(h), font=f, fill=v.ink, anchor='mm')
    waves(d, C - 8 * K * S, C + 82 * K * S, 1.25 * K * S, RED, 2.0 * K * S)
    px, py = DATE_X * S, DATE_Y * S
    pill(im, [px - 46 * K * S, py - 21 * K * S, px + 46 * K * S, py + 21 * K * S], v.dark)   # the firmware writes the date in it
    return final(im)


def hand_sprite(v, kind):
    """One hand pointing to 12 on a full dial, plus its shadow; cropped by build()."""
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)

    def bar(r0, r1, w, col):
        y0, y1 = C - r0, C - r1
        d.line([C, y0, C, y1], fill=col, width=int(w))
        for y in (y0, y1): d.ellipse([C - w / 2, y - w / 2, C + w / 2, y + w / 2], fill=col)

    if kind == 'second':
        d.line([C, C + 30 * K * S, C, C - 184 * K * S], fill=RED + (255,), width=int(2.2 * S))
        d.ellipse([C - 7 * S, C - 7 * S, C + 7 * S, C + 7 * S], fill=RED + (255,))
        pin = (20, 20, 22, 255) if v.dark else (255, 255, 255, 255)
        d.ellipse([C - 3 * S, C - 3 * S, C + 3 * S, C + 3 * S], fill=pin)
    else:
        L = (104 if kind == 'hour' else 170) * K * S
        col = v.ink + (255,)
        bar(0, 26 * S, 4.5 * S, col)
        bar(26 * S, L, 12 * S, col)
        if v.dark: bar(30 * S, L - 4 * S, 5 * S, (40, 40, 44, 255))   # a groove, so white reads as solid
    im = im.resize((W, W), Image.LANCZOS)
    return im


def menu_plate(v):
    return final(glass(v.dark, 214, night=v.night))


def radar_plate(v):
    return final(glass(v.dark, 214, tint_a=0.66 if not v.dark else 0.62, night=v.night))


def radar_rings(v):
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    col = v.ink + (70,)
    for r in (67, 135, 203):
        d.ellipse([C - r * S, C - r * S, C + r * S, C + r * S], outline=col, width=int(1.2 * S))
    for k in range(72):                                   # a compass track on the outer ring
        a = math.radians(k * 5 - 90); big = k % 6 == 0
        r1, r2 = 203 * S, (194 if big else 198) * S
        d.line([C + r1 * math.cos(a), C + r1 * math.sin(a), C + r2 * math.cos(a), C + r2 * math.sin(a)],
               fill=v.ink + (150 if big else 80,), width=int((1.6 if big else 1) * S))
    d.line([C, C - 203 * S, C, C + 203 * S], fill=v.ink + (34,), width=int(S))
    d.line([C - 203 * S, C, C + 203 * S, C], fill=v.ink + (34,), width=int(S))
    f = font(13, 600)
    d.text((C, C - 184 * S), 'N', font=f, fill=RED + (255,), anchor='mm')
    return im.resize((W, W), Image.LANCZOS)


def splash(v):
    im = glass(v.dark, 214); d = ImageDraw.Draw(im)
    waves(d, C - 22 * S, C - 22 * S, 5.2 * S, RED, 7 * S)
    d.text((C, C + 72 * S), 'The Orb', font=font(46, 650), fill=v.ink, anchor='mm')
    return final(im)


def forecast_plate(v):
    """Dark glass in both variants: the Forecast page's text is light in the firmware. The
    day ring runs at r 209..219, in a soft groove."""
    im = glass(True, 222, wall=wallpaper(True, night=v.night), tint_a=0.72)
    a = np.asarray(im).astype(np.float32)
    groove = np.exp(-((RR - 214 * S) / (7 * S)) ** 2) * (RR < 222 * S)
    a[..., :3] *= (1 - 0.35 * groove)[..., None]
    return final(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), 'RGBA'))


def livecam_plate(v):
    a = np.asarray(menu_plate(v)).copy()
    yv, xv = np.mgrid[0:W, 0:W]
    a[np.hypot(xv - 233, yv - 233) < 211] = (0, 0, 0, 255)
    return Image.fromarray(a, 'RGBA')


# ------------------------------------------------------------------------- the folder
def fnv(folder, assets):
    h = 0x811C9DC5
    for a in assets:
        for b in open(os.path.join(folder, a), 'rb').read():
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def crop(im, pad=8):
    a = np.asarray(im)[..., 3]
    ys, xs = np.nonzero(a > 2)
    x0, y0, x1, y1 = xs.min() - pad, ys.min() - pad, xs.max() + 1 + pad, ys.max() + 1 + pad
    spr = im.crop((x0, y0, x1, y1))
    sh = spr.getchannel('A').filter(ImageFilter.GaussianBlur(3)).point(lambda q: q * 120 // 255)
    shadow = Image.new('RGBA', spr.size, (0, 0, 0, 0)); shadow.putalpha(sh)
    return spr, shadow, int(233 - x0), int(233 - y0)


FONTS = [   # file, px, weight, chars
    ('font_menu_current', 34, 600, TEXT), ('font_settings', 22, 400, TEXT), ('font_settings_sel', 22, 600, TEXT),
    ('font_radar1', 19, 600, TEXT), ('font_radar2', 15, 400, TEXT), ('font_radar3', 16, 500, TEXT),
    ('font_radar_loc', 18, 600, TEXT), ('font_weather1', 18, 600, TEXT),
    ('font_fc_loc', 19, 600, TEXT), ('font_fc_temp', 120, 250, '0123456789-–° '), ('font_fc_cond', 21, 400, TEXT),
    ('font_fc_day', 16, 600, TEXT), ('font_fc_cap', 20, 400, TEXT),
    ('font_pg_24b', 24, 650, TEXT), ('font_pg_18', 18, 400, TEXT), ('font_pg_16b', 16, 600, TEXT),
    ('font_pg_14', 14, 400, TEXT), ('font_pg_12', 12, 450, TEXT),
    ('font_date', 26, 600, TEXT),
]


def make_fonts():
    d = os.path.join(OUT, 'fonts'); os.makedirs(d, exist_ok=True)
    gen = os.path.join(REPO, 'tools', 'gen_lv_font.py')
    for name, px, wt, chars in FONTS:
        out = os.path.join(d, name + '.bin')
        subprocess.run([sys.executable, gen, INTER, str(px), str(wt), 'x', chars, out], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return d


def build(v, fontdir):
    DST = os.path.join(REPO, 'themes', v.slug)
    os.makedirs(DST, exist_ok=True)
    for f in os.listdir(DST):
        if f != 'README.md': os.remove(os.path.join(DST, f))
    keep = {'chime.pcm', 'radar_blip.png', 'intel_style.json', 'ticker_style.json', 'livecam_style.json',
            'menu_style.json', 'settings_style.json', 'splash_style.json', 'radar_style.json', 'weather_style.json',
            'clock_style.json'}
    for f in keep: shutil.copyfile(os.path.join(SRC, f), os.path.join(DST, f))
    art = {'clock_plate': clock_plate(v), 'menu_plate': menu_plate(v), 'settings_plate': menu_plate(v),
           'radar_plate': radar_plate(v), 'weather_plate': radar_plate(v), 'radar_rings': radar_rings(v),
           'splash': splash(v), 'forecast_plate': forecast_plate(v), 'livecam_plate': livecam_plate(v)}
    if not v.dark:                                       # the night face (2.44.0)
        n = V(False, night=True)
        art.update({'clock_plate_n': clock_plate(n), 'menu_plate_n': menu_plate(n), 'settings_plate_n': menu_plate(n),
                    'radar_plate_n': radar_plate(n), 'weather_plate_n': radar_plate(n),
                    'forecast_plate_n': forecast_plate(n), 'livecam_plate_n': livecam_plate(n)})
    for k, im in art.items(): im.save(os.path.join(DST, k + '.png'), optimize=True)
    js = lambda n: json.load(open(os.path.join(DST, n), encoding='utf-8'))
    def save(n, o): json.dump(o, open(os.path.join(DST, n), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)

    cs = js('clock_style.json')
    for kind in ('hour', 'minute', 'second'):
        spr, sh, px, py = crop(hand_sprite(v, kind))
        spr.save(os.path.join(DST, 'clock_hand_%s.png' % kind), optimize=True)
        sh.save(os.path.join(DST, 'clock_shadow_%s.png' % kind), optimize=True)
        cs['hands'][kind].update(show=True, pivotX=px, pivotY=py, centerX=233, centerY=233)
    cs['hands']['static1'] = {'show': False}
    cs['hands']['shadow'] = {'on': True, 'dx': 2, 'dy': 6}
    cs['hands']['order'] = [3, 4, 0, 1, 2]
    cs['dayRing'] = False
    cs['swing1'] = {'amp': 0, 'hz': 0}
    cs['dateDE'] = {'show': True, 'x': DATE_X, 'y': DATE_Y, 'color': hexc(v.ink), 'wdColor': hexc(RED)}
    cs['alarmIcon'] = {'x': 305, 'y': 268, 'size': 18, 'color': 0xDD0814, 'shadow': 0x000000}   # the alarm bell, firmware 2.46.0
    cs['dayRingColor'] = hexc(RED)                       # the Forecast page's ring
    save('clock_style.json', cs)

    INK, MUTE = hexc(v.ink), hexc(v.mute)
    PAPER = 0x141216 if v.dark else 0xF6F4F4
    rs = js('radar_style.json')
    rs.update(sweepEnabled=True, sweepColor=hexc(RED), sweepLeadColor=hexc(RED), sweepOpacity=22, sweepHubOn=False,
              blipTypeImage=True, blipRotate=True, blipImageTint=True, blipFixedColorMode=True, blipFixedColor=hexc(RED),
              blipGlow=0, selEnabled=True, selStyle=0, selColor=INK, selWidth=2, selDiameter=58, selGlow=0,
              offRangeColor=MUTE, centerEnabled=True, centerRadius=6, centerColor=hexc(RED), centerInnerRadius=2,
              centerInnerColor=0xFFFFFF, mapRoadColor=0x6A5E62 if v.dark else 0xA89CA0, mapRoadWidth=2,
              mapRoadOpacity=140, mapAirportColor=hexc(RED), ringsPlate=True)
    rs['card'].update(color=0x242226 if v.dark else 0xFBFAFA, opacity=235, borderColor=hexc(RED), borderWidth=1, corner=18)
    for i, c in enumerate((INK, hexc(RED), MUTE)):
        rs['rtext'][i].update(color=c, glowColor=c, glow=0)
    rs['locText'].update(color=INK, glow=6, glowColor=PAPER)
    save('radar_style.json', rs)
    ws = js('weather_style.json')
    ws.update(sweepColor=hexc(RED), sweepLeadColor=hexc(RED), sweepOpacity=22, ringColor=INK, ringOpacity=60,
              roadColor=0x6A5E62 if v.dark else 0xA89CA0, coastColor=MUTE)
    for w in ws['wtext']: w.update(color=INK, glowColor=PAPER)
    ws['credit'].update(color=MUTE)
    save('weather_style.json', ws)
    ms = js('menu_style.json')
    ms['current'].update(color=INK, glow=0, glowColor=INK)
    save('menu_style.json', ms)
    ss = js('settings_style.json')
    ss.update(itemColor=MUTE, itemOpa=230, selColor=INK, hlShow=True, hlColor=0x2E2C30 if v.dark else 0xFFFFFF,
              hlOpacity=200 if v.dark else 190, glow=0, selGlow=0, itemGlow=0,
              pageAccent=hexc(RED), pageInk=INK, pageMuted=MUTE)
    save('settings_style.json', ss)
    sp = js('splash_style.json')
    for k in sp:
        if isinstance(sp[k], dict) and 'color' in sp[k]:
            sp[k].update(color=MUTE if k != 'version' else INK, glowColor=MUTE, glow=0)
    save('splash_style.json', sp)
    for n in ('ticker_style.json', 'intel_style.json'):
        o = js(n)
        for k, val in list(o.items()):
            if k == 'bg': o[k] = PAPER
            elif k.endswith('Color') and isinstance(val, int):
                o[k] = hexc(RED) if k in ('titleColor', 'selBarColor', 'downColor') else (MUTE if 'age' in k or 'source' in k or 'flat' in k else INK)
        save(n, o)
    for f in os.listdir(fontdir): shutil.copyfile(os.path.join(fontdir, f), os.path.join(DST, f))

    t = json.load(open(os.path.join(SRC, 'theme.json'), encoding='utf-8'))
    t['name'] = v.name
    assets = [a for a in t['assets'] if a not in ('clock_plate_de.png', 'clock_static1.png') and os.path.exists(os.path.join(DST, a))]
    nights = [k + '.png' for k in art if k.endswith('_n')]
    for a in ['forecast_plate.png'] + nights + [f for f in os.listdir(fontdir)]:
        if a not in assets: assets.append(a)
    t['assets'] = sorted(assets)
    t['assetsHash'] = fnv(DST, t['assets'])
    json.dump(t, open(os.path.join(DST, 'theme.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    open(os.path.join(DST, '_installed'), 'w').write('1')
    missing = [a for a in t['assets'] if not os.path.exists(os.path.join(DST, a))]
    print(v.slug, 'assets', len(t['assets']), 'missing', missing, flush=True)


if __name__ == '__main__':
    os.makedirs(FD, exist_ok=True); os.makedirs(OUT, exist_ok=True)
    if not os.path.exists(INTER):
        print('download Inter'); urllib.request.urlretrieve(INTER_URL, INTER)
    fd = make_fonts()
    build(V(False), fd)          # Funk Dunkel is gone (2026-12-07): its place is the night face
