"""Lüneburg: a theme of Gothic brick, salt and the Heide, with a night version.

    python tools/theme_lueneburg/make.py

Writes themes/lueneburg/ from nothing but this folder, the repo and the Grenze and Grenze
Gotisch typefaces (Omnibus-Type, SIL OFL 1.1, from google/fonts into fonts/).

The clock is the Stintmarkt: stepped brick gables over the Ilmenau with the Old Crane on the
quay and the leaning tower of St. Johannis behind, inside a ring of Gothic brick where every
hour is a glazed brick with a salt crystal. From sunset to sunrise it is the same town at night
(firmware 2.42.0, the _n pictures): windows and lamps lit, their light in the river, stars and
a moon. There is no second hand: the seconds are a salt crystal's sparkle running round the
ring. The Forecast and the menu turn with the night as well; the map screens lie on a dark map
of the Lüneburger Heide, which suits both.
"""
import json, os, shutil, subprocess, sys, urllib.request
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import scene as P
import art as A

SRC = os.path.join(REPO, 'themes', 'techtobi')        # style files to start from
DST = os.path.join(REPO, 'themes', 'lueneburg')
OUT = os.path.join(HERE, 'out')
FD = os.path.join(HERE, 'fonts')
FONT_URL = 'https://github.com/google/fonts/raw/main/ofl/%s/%s'
FONTS_NEEDED = [('grenzegotisch', 'GrenzeGotisch%5Bwght%5D.ttf', 'GrenzeGotisch[wght].ttf'),
                ('grenze', 'Grenze%5Bwght%5D.ttf', 'Grenze[wght].ttf')]
TEXT = ''.join(chr(c) for c in range(32, 127)) + 'äöüÄÖÜß°—–·…×€→'
GOT, GRE = 'GrenzeGotisch[wght].ttf', 'Grenze[wght].ttf'


def hexc(c): return (c[0] << 16) | (c[1] << 8) | c[2]


FONTS = [   # file, face, px, weight, chars. Names in Grenze Gotisch, everything read at a glance in Grenze.
    ('font_menu_current', GOT, 36, 700, TEXT), ('font_menu_prev', GRE, 20, 600, TEXT), ('font_menu_next', GRE, 20, 600, TEXT),
    ('font_settings', GRE, 22, 500, TEXT), ('font_settings_sel', GOT, 26, 700, TEXT),
    ('font_radar1', GRE, 19, 700, TEXT), ('font_radar2', GRE, 16, 400, TEXT), ('font_radar3', GRE, 16, 500, TEXT),
    ('font_radar_loc', GOT, 22, 700, TEXT), ('font_weather1', GOT, 22, 700, TEXT),
    ('font_fc_loc', GOT, 30, 700, TEXT), ('font_fc_temp', GRE, 112, 300, '0123456789-–° '), ('font_fc_cond', GRE, 22, 400, TEXT),
    ('font_fc_day', GRE, 18, 600, TEXT), ('font_fc_cap', GRE, 20, 400, TEXT),
    ('font_pg_24b', GRE, 24, 700, TEXT), ('font_pg_18', GRE, 18, 400, TEXT), ('font_pg_16b', GRE, 16, 700, TEXT),
    ('font_pg_14', GRE, 14, 400, TEXT), ('font_pg_12', GRE, 12, 500, TEXT),
    ('font_date', GRE, 22, 700, TEXT),
]


def make_fonts():
    d = os.path.join(OUT, 'fonts'); os.makedirs(d, exist_ok=True)
    gen = os.path.join(REPO, 'tools', 'gen_lv_font.py')
    for name, face, px, wt, chars in FONTS:
        subprocess.run([sys.executable, gen, os.path.join(FD, face), str(px), str(wt), 'x', chars, os.path.join(d, name + '.bin')],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return d


def fnv(folder, assets):
    h = 0x811C9DC5
    for a in assets:
        for b in open(os.path.join(folder, a), 'rb').read():
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def bbox(im, pad=8):
    ys, xs = np.nonzero(np.asarray(im)[..., 3] > 2)
    return xs.min() - pad, ys.min() - pad, xs.max() + 1 + pad, ys.max() + 1 + pad


def shadow_of(spr):
    sh = spr.getchannel('A').filter(ImageFilter.GaussianBlur(3)).point(lambda q: q * 120 // 255)
    out = Image.new('RGBA', spr.size, (0, 0, 0, 0)); out.putalpha(sh)
    return out


def build(fontdir):
    os.makedirs(DST, exist_ok=True)
    for f in os.listdir(DST):
        if f != 'README.md': os.remove(os.path.join(DST, f))
    keep = {'chime.pcm', 'intel_style.json', 'ticker_style.json', 'livecam_style.json', 'menu_style.json',
            'settings_style.json', 'splash_style.json', 'radar_style.json', 'weather_style.json', 'clock_style.json'}
    for f in keep: shutil.copyfile(os.path.join(SRC, f), os.path.join(DST, f))
    save_png = lambda name, im: im.save(os.path.join(DST, name), optimize=True)
    SALT, GOLD, GLAZE, BRICK = P.SALT, P.GOLD, P.GLAZE, P.BRICK

    # ---- the clock, day and night
    save_png('clock_plate.png', A.clock_plate(False)); save_png('clock_plate_n.png', A.clock_plate(True))
    cs = json.load(open(os.path.join(DST, 'clock_style.json'), encoding='utf-8'))
    for kind in ('hour', 'minute'):
        im = P.hand(kind); box = bbox(im)
        spr = im.crop(box)
        save_png('clock_hand_%s.png' % kind, spr)
        save_png('clock_shadow_%s.png' % kind, shadow_of(spr))
        cs['hands'][kind].update(show=True, pivotX=int(233 - box[0]), pivotY=int(233 - box[1]), centerX=233, centerY=233, blend=0)
    gd, gn = P.glint(False), P.glint(True)
    box = bbox(gd, pad=2)                      # one box for both, so one pivot serves both
    save_png('clock_hand_second.png', gd.crop(box)); save_png('clock_hand_second_n.png', gn.crop(box))
    cs['hands']['second'].update(show=True, pivotX=int(233 - box[0]), pivotY=int(233 - box[1]), centerX=233, centerY=233, blend=0)
    cs['hands']['static1'] = {'show': False}
    cs['hands']['static2'] = {'show': False}
    cs['hands']['shadow'] = {'on': True, 'dx': 2, 'dy': 6}
    cs['hands']['order'] = [3, 4, 0, 1, 2]
    cs['secondSweep'] = True
    cs['dayRing'] = False
    cs['swing1'] = {'amp': 0, 'hz': 0}
    cs['bgAnim'] = {'frames': 0}
    cs['text1']['show'] = False; cs['text2']['show'] = False
    cs['dateDE'] = {'show': True, 'x': 233 + 157, 'y': 233, 'color': hexc(GOLD), 'wdColor': hexc(SALT)}
    cs['alarmIcon'] = {'x': 390, 'y': 272, 'size': 17, 'color': 0xD6AA5C, 'badge': 1, 'badgeSize': 30, 'badgeFill': 0x1F3A2C, 'badgeRim': 0xF6F2E8, 'badgeRimW': 2}   # the alarm bell, firmware 2.46.0
    cs['dayRingColor'] = hexc(GOLD)                       # the Forecast page's ring
    json.dump(cs, open(os.path.join(DST, 'clock_style.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)

    # ---- the other screens
    art = {'radar_plate': A.radar_plate(), 'weather_plate': A.weather_plate(), 'radar_rings': A.radar_rings(),
           'radar_blip': A.blip(), 'forecast_plate': A.forecast_plate(False), 'forecast_plate_n': A.forecast_plate(True),
           'menu_plate': A.menu_plate(False), 'menu_plate_n': A.menu_plate(True), 'settings_plate': A.settings_plate(),
           'livecam_plate': A.livecam_plate(), 'splash': A.splash()}
    for k, im in art.items(): save_png(k + '.png', im)
    # The Satellites and Earth pages' globe. Read from the card by name (not baked), baseline
    # JPEG because that is what the firmware decodes.
    A.globe_tex(os.path.join(REPO, 'assets', 'earth', 'day.jpg')).save(os.path.join(DST, 'globe.jpg'), 'JPEG', quality=90, optimize=True, progressive=False)

    js = lambda n: json.load(open(os.path.join(DST, n), encoding='utf-8'))
    def save(n, o): json.dump(o, open(os.path.join(DST, n), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    INK, MUTE, ACC, GLD = hexc(SALT), hexc(A.MUTED), hexc(A.ACCENT), hexc(GOLD)
    DARK, ROAD = 0x181016, 0xAA9682
    rs = js('radar_style.json')
    rs.update(sweepEnabled=True, sweepColor=ACC, sweepLeadColor=ACC, sweepOpacity=30, sweepHubOn=False,
              blipTypeImage=True, blipRotate=True, blipImageTint=False, blipFixedColorMode=True, blipFixedColor=INK,
              blipGlow=0, blipPivotX=18, blipPivotY=21, selEnabled=True, selStyle=0, selColor=GLD, selWidth=2,
              selDiameter=58, selGlow=0, offRangeColor=MUTE, centerEnabled=True, centerRadius=6, centerColor=hexc(BRICK),
              centerInnerRadius=2, centerInnerColor=INK, mapRoadColor=ROAD, mapRoadWidth=2, mapRoadOpacity=140,
              mapAirportColor=GLD, ringsPlate=True)
    rs['card'].update(color=hexc(GLAZE), opacity=240, borderColor=INK, borderWidth=1, corner=4)
    for i, c in enumerate((INK, GLD, MUTE)):
        rs['rtext'][i].update(color=c, glowColor=c, glow=0)
    rs['locText'].update(color=INK, glow=6, glowColor=DARK)
    save('radar_style.json', rs)
    ws = js('weather_style.json')
    ws.update(sweepColor=ACC, sweepLeadColor=ACC, sweepOpacity=26, ringColor=INK, ringOpacity=90, roadColor=ROAD, coastColor=MUTE)
    for w in ws['wtext']: w.update(color=INK, glowColor=DARK)
    ws['credit'].update(color=MUTE)
    ws['zones'] = [{'x': 233, 'y': 233, 'r': P.R_DIAL, 'invert': True}]
    save('weather_style.json', ws)
    ms = js('menu_style.json')
    ms['current'].update(show=True, x=233, y=233, color=INK, glow=0, glowColor=INK, wrapWidth=2 * (A.MENU_PANEL[0] - 14), lineStep=34)
    for k, dy in (('prev', -92), ('next', 92)):
        ms[k].update(show=True, x=233, y=233 + dy, color=MUTE, glow=4, glowColor=DARK)
    save('menu_style.json', ms)
    ss = js('settings_style.json')
    ss.update(itemColor=MUTE, itemOpa=235, selColor=INK, hlShow=True, hlColor=hexc(GLAZE), hlOpacity=255,
              hlW=340, hlH=44, hlRadius=4, glow=0, selGlow=0, itemGlow=0, pageAccent=GLD, pageInk=INK, pageMuted=MUTE)
    save('settings_style.json', ss)
    sp = js('splash_style.json')
    for k in sp:
        if isinstance(sp[k], dict) and 'color' in sp[k]:
            sp[k].update(color=INK if k == 'version' else MUTE, glowColor=DARK, glow=4)
    save('splash_style.json', sp)
    lc = js('livecam_style.json'); lc['frameR'] = P.R_DIAL; save('livecam_style.json', lc)
    for n in ('ticker_style.json', 'intel_style.json'):
        o = js(n)
        for k, val in list(o.items()):
            if k == 'bg': o[k] = DARK
            elif k.endswith('Color') and isinstance(val, int):
                o[k] = GLD if k in ('titleColor', 'selBarColor', 'downColor') else (MUTE if 'age' in k or 'source' in k or 'flat' in k else INK)
        save(n, o)
    for f in os.listdir(fontdir): shutil.copyfile(os.path.join(fontdir, f), os.path.join(DST, f))

    t = json.load(open(os.path.join(SRC, 'theme.json'), encoding='utf-8'))
    t['name'] = 'Lüneburg'; t['author'] = 'TechTobi'; t['license'] = 'CC0 1.0'
    t['assets'] = sorted(f for f in os.listdir(DST) if f.endswith(('.png', '.bin', '.pcm')))
    t['assetsHash'] = fnv(DST, t['assets'])
    json.dump(t, open(os.path.join(DST, 'theme.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    open(os.path.join(DST, '_installed'), 'w').write('1')
    long_ = [a for a in t['assets'] if len(a) > 23]
    print('lueneburg assets', len(t['assets']), 'names over 23 chars (not cached in flash):', long_, flush=True)


if __name__ == '__main__':
    os.makedirs(FD, exist_ok=True); os.makedirs(OUT, exist_ok=True)
    for fam, url_name, f in FONTS_NEEDED:
        p = os.path.join(FD, f)
        if not os.path.exists(p):
            print('download', f); urllib.request.urlretrieve(FONT_URL % (fam, url_name), p)
    build(make_fonts())
