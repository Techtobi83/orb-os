"""Sauerland: a theme of slate, Fachwerk and the thousand hills, with a night version.

    python tools/theme_sauerland/make.py

Writes themes/sauerland/ from nothing but this folder, the repo and the Alegreya typefaces
(Juan Pablo del Peral / Huerta Tipografica, SIL OFL 1.1, from google/fonts into fonts/).

The clock is the hills at dawn inside a ring of fish-scale slate. From sunset to sunrise it is
the same hills at night (firmware 2.42.0, the _n pictures): stars, a crescent moon, lit
windows, the Astenturm lit with its red light blinking, three roe deer. There is no second
hand: the seconds are a glint gliding round the slate ring, sunlight by day and moonlight by
night. The Forecast and the menu change with the night as well; the map screens are dark
hiking maps, which suit both.
"""
import json, os, shutil, subprocess, sys, urllib.request
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import art as A

SRC = os.path.join(REPO, 'themes', 'techtobi')        # style files to start from
DST = os.path.join(REPO, 'themes', 'sauerland')
OUT = os.path.join(HERE, 'out')
FONT_URL = 'https://github.com/google/fonts/raw/main/ofl/%s/%s'
FONTS_NEEDED = [('alegreyasc', 'AlegreyaSC-Bold.ttf'), ('alegreyasc', 'AlegreyaSC-Medium.ttf'),
                ('alegreyasans', 'AlegreyaSans-Bold.ttf'), ('alegreyasans', 'AlegreyaSans-Medium.ttf'),
                ('alegreyasans', 'AlegreyaSans-Regular.ttf'), ('alegreyasans', 'AlegreyaSans-Light.ttf')]
TEXT = ''.join(chr(c) for c in range(32, 127)) + 'äöüÄÖÜß°—–·…×€→'


def hexc(c): return (c[0] << 16) | (c[1] << 8) | c[2]


SC_B, SC_M = 'AlegreyaSC-Bold.ttf', 'AlegreyaSC-Medium.ttf'
SA_B, SA_M, SA_R, SA_L = 'AlegreyaSans-Bold.ttf', 'AlegreyaSans-Medium.ttf', 'AlegreyaSans-Regular.ttf', 'AlegreyaSans-Light.ttf'
FONTS = [   # file, face, px, chars. Names in small capitals, everything read at a glance in Sans.
    ('font_menu_current', SC_B, 32, TEXT), ('font_menu_prev', SC_M, 19, TEXT), ('font_menu_next', SC_M, 19, TEXT),
    ('font_settings', SA_M, 22, TEXT), ('font_settings_sel', SC_B, 24, TEXT),
    ('font_radar1', SA_B, 19, TEXT), ('font_radar2', SA_R, 16, TEXT), ('font_radar3', SA_M, 16, TEXT),
    ('font_radar_loc', SC_B, 20, TEXT), ('font_weather1', SC_B, 20, TEXT),
    ('font_fc_loc', SC_B, 22, TEXT), ('font_fc_temp', SA_L, 120, '0123456789-–° '), ('font_fc_cond', SA_R, 22, TEXT),
    ('font_fc_day', SC_M, 17, TEXT), ('font_fc_cap', SA_R, 20, TEXT),
    ('font_pg_24b', SA_B, 24, TEXT), ('font_pg_18', SA_R, 18, TEXT), ('font_pg_16b', SA_B, 16, TEXT),
    ('font_pg_14', SA_R, 14, TEXT), ('font_pg_12', SA_M, 12, TEXT),
    ('font_date', SA_B, 22, TEXT),
]


def make_fonts():
    d = os.path.join(OUT, 'fonts'); os.makedirs(d, exist_ok=True)
    gen = os.path.join(REPO, 'tools', 'gen_lv_font.py')
    for name, face, px, chars in FONTS:
        subprocess.run([sys.executable, gen, os.path.join(A.FD, face), str(px), '-', 'x', chars, os.path.join(d, name + '.bin')],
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

    # ---- the clock, day and night
    day, night = A.clock_plate(False), A.clock_plate(True)
    save_png('clock_plate.png', day); save_png('clock_plate_n.png', night)
    # The tower's red light blinks at night: one extra frame, a small tile of the night plate
    # with the light off, laid over it once a second (bgAnim). There is no day frame, so by
    # day nothing plays (firmware 2.42.0).
    off = A.clock_plate(True, mast_light=False)
    tx, ty = int(round(A.TOWER['x'])) - 16, int(round(A.TOWER['y'])) - 16
    tile = (tx, ty, tx + 32, ty + 32)
    save_png('clock_plate_01_n.png', off.crop(tile))
    cs = json.load(open(os.path.join(DST, 'clock_style.json'), encoding='utf-8'))
    for kind in ('hour', 'minute'):
        im = A.hand(kind); box = bbox(im)
        spr = im.crop(box)
        save_png('clock_hand_%s.png' % kind, spr)
        save_png('clock_shadow_%s.png' % kind, shadow_of(spr))
        cs['hands'][kind].update(show=True, pivotX=int(233 - box[0]), pivotY=int(233 - box[1]), centerX=233, centerY=233, blend=0)
    gd, gn = A.glint(False), A.glint(True)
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
    cs['bgAnim'] = {'frames': 1, 'fps': 1, 'loop': True, 'x': tile[0], 'y': tile[1]}
    cs['text1']['show'] = False; cs['text2']['show'] = False
    cs['dateDE'] = {'show': True, 'x': A.DATE_X, 'y': A.DATE_Y, 'color': hexc(A.COPPER_LT), 'wdColor': hexc(A.WHITE)}
    cs['alarmIcon'] = {'x': 390, 'y': 272, 'size': 17, 'color': 0xF2EDE4, 'badge': 1, 'badgeSize': 30, 'badgeFill': 0x1E2430, 'badgeRim': 0xF2EDE4, 'badgeRimW': 2}   # the alarm bell, firmware 2.46.0
    cs['dayRingColor'] = hexc(A.COPPER)                  # the Forecast page's ring
    json.dump(cs, open(os.path.join(DST, 'clock_style.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)

    # ---- the other screens
    art = {'radar_plate': A.radar_plate(), 'weather_plate': A.weather_plate(), 'radar_rings': A.radar_rings(),
           'radar_blip': A.blip(), 'forecast_plate': A.forecast_plate(False), 'forecast_plate_n': A.forecast_plate(True),
           'menu_plate': A.menu_plate(False), 'menu_plate_n': A.menu_plate(True), 'settings_plate': A.settings_plate(),
           'livecam_plate': A.livecam_plate(), 'splash': A.splash()}
    for k, im in art.items(): save_png(k + '.png', im)
    # The Satellites and Earth pages' globe. Read from the card by name (not baked), baseline
    # JPEG because that is what the firmware decodes.
    A.globe(os.path.join(REPO, 'assets', 'earth', 'day.jpg')).save(os.path.join(DST, 'globe.jpg'), 'JPEG', quality=90, optimize=True, progressive=False)

    js = lambda n: json.load(open(os.path.join(DST, n), encoding='utf-8'))
    def save(n, o): json.dump(o, open(os.path.join(DST, n), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    INK, MUTE, CU, CUL = hexc(A.WHITE), hexc(A.MUTED), hexc(A.COPPER), hexc(A.COPPER_LT)
    DARK, ROAD = 0x101A14, 0x968C78
    rs = js('radar_style.json')
    rs.update(sweepEnabled=True, sweepColor=CU, sweepLeadColor=CUL, sweepOpacity=30, sweepHubOn=False,
              blipTypeImage=True, blipRotate=True, blipImageTint=False, blipFixedColorMode=True, blipFixedColor=INK,
              blipGlow=0, blipPivotX=18, blipPivotY=21, selEnabled=True, selStyle=0, selColor=CUL, selWidth=2,
              selDiameter=58, selGlow=0, offRangeColor=MUTE, centerEnabled=True, centerRadius=6, centerColor=CU,
              centerInnerRadius=2, centerInnerColor=INK, mapRoadColor=ROAD, mapRoadWidth=2, mapRoadOpacity=150,
              mapAirportColor=CUL, ringsPlate=True)
    rs['card'].update(color=hexc(A.SLATE_LO), opacity=235, borderColor=INK, borderWidth=1, corner=8)
    for i, c in enumerate((INK, CUL, MUTE)):
        rs['rtext'][i].update(color=c, glowColor=c, glow=0)
    rs['locText'].update(color=INK, glow=6, glowColor=DARK)
    save('radar_style.json', rs)
    ws = js('weather_style.json')
    ws.update(sweepColor=CU, sweepLeadColor=CUL, sweepOpacity=26, ringColor=INK, ringOpacity=90, roadColor=ROAD, coastColor=MUTE)
    for w in ws['wtext']: w.update(color=INK, glowColor=DARK)
    ws['credit'].update(color=MUTE)
    ws['zones'] = [{'x': 233, 'y': 233, 'r': A.R_DIAL, 'invert': True}]
    save('weather_style.json', ws)
    ms = js('menu_style.json')
    ms['current'].update(show=True, x=233, y=233, color=hexc(A.TIMBER), glow=0, glowColor=hexc(A.TIMBER),
                         wrapWidth=250, lineStep=36)
    for k, dy in (('prev', -92), ('next', 92)):
        ms[k].update(show=True, x=233, y=233 + dy, color=MUTE, glow=4, glowColor=DARK)
    save('menu_style.json', ms)
    ss = js('settings_style.json')
    ss.update(itemColor=MUTE, itemOpa=235, selColor=INK, hlShow=True, hlColor=0x483428, hlOpacity=255,
              hlW=340, hlH=44, hlRadius=6, glow=0, selGlow=0, itemGlow=0, pageAccent=CUL, pageInk=INK, pageMuted=MUTE)
    save('settings_style.json', ss)
    sp = js('splash_style.json')
    for k in sp:
        if isinstance(sp[k], dict) and 'color' in sp[k]:
            sp[k].update(color=INK if k == 'version' else MUTE, glowColor=DARK, glow=4)
    save('splash_style.json', sp)
    lc = js('livecam_style.json'); lc['frameR'] = A.R_DIAL; save('livecam_style.json', lc)
    for n in ('ticker_style.json', 'intel_style.json'):
        o = js(n)
        for k, val in list(o.items()):
            if k == 'bg': o[k] = DARK
            elif k.endswith('Color') and isinstance(val, int):
                o[k] = CUL if k in ('titleColor', 'selBarColor', 'downColor') else (MUTE if 'age' in k or 'source' in k or 'flat' in k else INK)
        save(n, o)
    for f in os.listdir(fontdir): shutil.copyfile(os.path.join(fontdir, f), os.path.join(DST, f))

    t = json.load(open(os.path.join(SRC, 'theme.json'), encoding='utf-8'))
    t['name'] = 'Sauerland'; t['author'] = 'TechTobi'; t['license'] = 'CC0 1.0'
    t['assets'] = sorted(f for f in os.listdir(DST) if f.endswith(('.png', '.bin', '.pcm')))
    t['assetsHash'] = fnv(DST, t['assets'])
    json.dump(t, open(os.path.join(DST, 'theme.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    open(os.path.join(DST, '_installed'), 'w').write('1')
    long_ = [a for a in t['assets'] if len(a) > 23]
    print('sauerland assets', len(t['assets']), 'names over 23 chars (not cached in flash):', long_, flush=True)


if __name__ == '__main__':
    os.makedirs(A.FD, exist_ok=True); os.makedirs(OUT, exist_ok=True)
    for fam, f in FONTS_NEEDED:
        p = os.path.join(A.FD, f)
        if not os.path.exists(p):
            print('download', f); urllib.request.urlretrieve(FONT_URL % (fam, f), p)
    build(make_fonts())
