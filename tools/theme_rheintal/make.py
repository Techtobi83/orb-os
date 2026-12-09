"""Rheintal: a theme of the Rhine, the Drachenfels and the Siebengebirge, with a night version.

    python tools/theme_rheintal/make.py

Writes themes/rheintal/ from nothing but this folder, the repo and the Playfair Display and
Source Sans 3 typefaces (SIL OFL 1.1, from google/fonts into fonts/).

The clock looks from the left bank across the Rhine: the Drachenfels with its ruin and Schloss
Drachenburg, the Petersberg, the Ölberg behind, Königswinter on the bank, an excursion boat and
a barge on the river, inside a ring of Drachenfels trachyte with basalt blocks and gold studs at
the hours. The date stands on a Rhine kilometre board. From sunset to sunrise it is the same
valley at night (firmware 2.42.0, the _n pictures): the Drachenburg floodlit, windows, lamps
and boats lit, their light in long streaks on the river, and a green fairway buoy blinking.
There is no second hand: the seconds are a gleam of Rheingold running round the ring. The
Forecast and the menu turn with the night as well; the map screens lie on a dark valley map.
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
DST = os.path.join(REPO, 'themes', 'rheintal')
OUT = os.path.join(HERE, 'out')
FD = os.path.join(HERE, 'fonts')
FONT_URL = 'https://github.com/google/fonts/raw/main/ofl/%s/%s'
FONTS_NEEDED = [('playfairdisplay', 'PlayfairDisplay%5Bwght%5D.ttf', 'PlayfairDisplay[wght].ttf'),
                ('sourcesans3', 'SourceSans3%5Bwght%5D.ttf', 'SourceSans3[wght].ttf')]
TEXT = ''.join(chr(c) for c in range(32, 127)) + 'äöüÄÖÜß°—–·…×€→'
PF, SS = 'PlayfairDisplay[wght].ttf', 'SourceSans3[wght].ttf'


def hexc(c): return (c[0] << 16) | (c[1] << 8) | c[2]


FONTS = [   # file, face, px, weight, chars. Names and the big figures in Playfair, everything read at a glance in Source Sans.
    ('font_menu_current', PF, 36, 700, TEXT), ('font_menu_prev', SS, 20, 600, TEXT), ('font_menu_next', SS, 20, 600, TEXT),
    ('font_settings', SS, 22, 500, TEXT), ('font_settings_sel', PF, 26, 700, TEXT),
    ('font_radar1', SS, 18, 700, TEXT), ('font_radar2', SS, 15, 400, TEXT), ('font_radar3', SS, 15, 600, TEXT),
    ('font_radar_loc', PF, 22, 700, TEXT), ('font_weather1', PF, 22, 700, TEXT),
    ('font_fc_loc', PF, 30, 700, TEXT), ('font_fc_temp', PF, 112, 400, '0123456789-–° '), ('font_fc_cond', SS, 22, 400, TEXT),
    ('font_fc_day', SS, 18, 600, TEXT), ('font_fc_cap', SS, 20, 400, TEXT),
    ('font_pg_24b', SS, 24, 700, TEXT), ('font_pg_18', SS, 18, 400, TEXT), ('font_pg_16b', SS, 16, 700, TEXT),
    ('font_pg_14', SS, 14, 400, TEXT), ('font_pg_12', SS, 12, 600, TEXT),
    ('font_date', SS, 22, 700, TEXT),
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
    CREAM, GOLD, INK_, BASALT = P.CREAM, P.GOLD, P.INK, P.BASALT

    # ---- the clock, day and night
    save_png('clock_plate.png', A.clock_plate(False)); save_png('clock_plate_n.png', A.clock_plate(True))
    # The buoy's green light blinks at night: one extra frame, a small tile of the night plate
    # with the light off, laid over it once a second (bgAnim). There is no day frame, so by
    # day nothing plays (firmware 2.42.0).
    off = A.clock_plate(True, buoy_lit=False)
    tx, ty = P.BUOY_LIGHT[0] - 16, P.BUOY_LIGHT[1] - 16
    tile = (tx, ty, tx + 32, ty + 32)
    save_png('clock_plate_01_n.png', off.crop(tile))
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
    cs['bgAnim'] = {'frames': 1, 'fps': 1, 'loop': True, 'x': tile[0], 'y': tile[1]}
    cs['text1']['show'] = False; cs['text2']['show'] = False
    cs['dateDE'] = {'show': True, 'x': P.DATE_BOARD[0], 'y': P.DATE_BOARD[1], 'color': hexc(INK_), 'wdColor': hexc(INK_)}   # on the km board
    cs['alarmIcon'] = {'x': 390, 'y': 272, 'size': 17, 'color': 0x181814, 'badge': 1, 'badgeSize': 30, 'badgeFill': 0xFAFAF6, 'nightBadgeFill': 0xC8C8C4, 'badgeRim': 0x181814, 'badgeRimW': 2}   # the alarm bell, firmware 2.46.0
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
    INK, MUTE, ACC, GLD = hexc(CREAM), hexc(A.MUTED), hexc(A.ACCENT), hexc(GOLD)
    DARK, ROAD = 0x101616, 0xA09682
    rs = js('radar_style.json')
    rs.update(sweepEnabled=True, sweepColor=ACC, sweepLeadColor=ACC, sweepOpacity=30, sweepHubOn=False,
              blipTypeImage=True, blipRotate=True, blipImageTint=False, blipFixedColorMode=True, blipFixedColor=GLD,
              blipGlow=0, blipPivotX=18, blipPivotY=21, selEnabled=True, selStyle=0, selColor=GLD, selWidth=2,
              selDiameter=58, selGlow=0, offRangeColor=MUTE, centerEnabled=True, centerRadius=6, centerColor=hexc(BASALT),
              centerInnerRadius=2, centerInnerColor=GLD, mapRoadColor=ROAD, mapRoadWidth=2, mapRoadOpacity=140,
              mapAirportColor=INK, ringsPlate=True)
    rs['card'].update(color=hexc(A.CARD), opacity=240, borderColor=INK, borderWidth=1, corner=4)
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
    ms['current'].update(show=True, x=233, y=233, color=hexc(INK_), glow=0, glowColor=hexc(INK_), wrapWidth=2 * (A.MENU_PANEL[0] - 14), lineStep=34)
    for k, dy in (('prev', -92), ('next', 92)):
        ms[k].update(show=True, x=233, y=233 + dy, color=MUTE, glow=4, glowColor=DARK)
    save('menu_style.json', ms)
    ss = js('settings_style.json')
    ss.update(itemColor=MUTE, itemOpa=235, selColor=INK, hlShow=True, hlColor=hexc(A.CARD), hlOpacity=255,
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
    t['name'] = 'Rheintal'; t['author'] = 'TechTobi'; t['license'] = 'CC0 1.0'
    t['assets'] = sorted(f for f in os.listdir(DST) if f.endswith(('.png', '.bin', '.pcm')))
    t['assetsHash'] = fnv(DST, t['assets'])
    json.dump(t, open(os.path.join(DST, 'theme.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    open(os.path.join(DST, '_installed'), 'w').write('1')
    long_ = [a for a in t['assets'] if len(a) > 23]
    print('rheintal assets', len(t['assets']), 'names over 23 chars (not cached in flash):', long_, flush=True)


if __name__ == '__main__':
    os.makedirs(FD, exist_ok=True); os.makedirs(OUT, exist_ok=True)
    for fam, url_name, f in FONTS_NEEDED:
        p = os.path.join(FD, f)
        if not os.path.exists(p):
            print('download', f); urllib.request.urlretrieve(FONT_URL % (fam, url_name), p)
    build(make_fonts())
