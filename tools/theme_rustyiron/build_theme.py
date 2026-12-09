"""Turn the rost.py renders into a theme folder: plate frames, cropped hands with pivots,
shadow sprites; everything else from the orange Tagesring."""
import json, os, shutil, sys
import numpy as np
from PIL import Image, ImageFilter
HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')     # the renders
REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(REPO, 'themes', 'techtobi')
DST = os.path.join(REPO, 'themes', 'rustyiron')
FR = 32  # tiles.py: frame 0 the plate, 1..31 tiles of the gear window at TILE_XY, a quarter tooth each (firmware 2.39.0)
TILE_XY = (153, 220)
#         # four frames, two teeth each: rost.py renders 8 one-tooth steps, every other one is used
PAD = 8

def crop_hand(name):
    im = Image.open(os.path.join(HERE, name + '.png')).convert('RGBA')
    a = np.asarray(im)[..., 3]
    ys, xs = np.nonzero(a > 2)
    x0, y0, x1, y1 = xs.min() - PAD, ys.min() - PAD, xs.max() + 1 + PAD, ys.max() + 1 + PAD
    spr = im.crop((x0, y0, x1, y1))
    sh = spr.getchannel('A').filter(ImageFilter.GaussianBlur(3)).point(lambda v: v * 150 // 255)
    shadow = Image.new('RGBA', spr.size, (0, 0, 0, 0)); shadow.putalpha(sh)
    return spr, shadow, int(233 - x0), int(233 - y0)

def fnv(folder, assets):
    h = 0x811C9DC5
    for a in assets:
        for b in open(os.path.join(folder, a), 'rb').read():
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h

os.makedirs(DST, exist_ok=True)
for f in os.listdir(DST):                    # start clean, but the folder's README is written by hand
    if f != 'README.md': os.remove(os.path.join(DST, f))
skip = {'theme.json', 'README.md', '_installed', 'clock_style.json', 'clock_plate.png', 'clock_plate_de.png',
        'clock_static1.png'} | {'clock_%s_%s.png' % (k, n) for k in ('hand', 'shadow') for n in ('hour', 'minute', 'second')}
for f in os.listdir(SRC):
    if f not in skip: shutil.copyfile(os.path.join(SRC, f), os.path.join(DST, f))
for i in range(FR):
    n = 'clock_plate.png' if i == 0 else 'clock_plate_%02d.png' % i
    shutil.copyfile(os.path.join(HERE, 'tiles', n), os.path.join(DST, n))
cs = json.load(open(os.path.join(SRC, 'clock_style.json'), encoding='utf-8'))
for kind in ('hour', 'minute', 'second'):
    spr, sh, px, py = crop_hand('hand_' + kind)
    spr.save(os.path.join(DST, 'clock_hand_%s.png' % kind), optimize=True)
    sh.save(os.path.join(DST, 'clock_shadow_%s.png' % kind), optimize=True)
    cs['hands'][kind].update(show=True, pivotX=px, pivotY=py, centerX=233, centerY=128 if kind == 'second' else 233)
    print(kind, spr.size, 'pivot', px, py)
cs['hands']['static1'] = {'show': False}
cs['hands']['shadow'] = {'on': True, 'dx': 4, 'dy': 7}
cs['hands']['order'] = [3, 4, 2, 0, 1]          # the gauge needle under the big hands
cs['secondSweep'] = False
cs['dayRing'] = False
cs['dateDE'] = {'show': False}
cs['alarmIcon'] = {'x': 233, 'y': 400, 'size': 17, 'color': 0x2A221E, 'badge': 2, 'badgeSize': 30, 'badgeFill': 0xEEE4CC, 'nightBadgeFill': 0xD9A961, 'badgeRim': 0x3A2A20, 'badgeRimW': 3}   # the alarm bell, firmware 2.46.0
cs['swing1'] = {'amp': 0, 'hz': 0}
cs['dayRingColor'] = 0xD0743A                  # the forecast page's ring and sun: rust orange
cs['bgAnim'] = {'frames': FR - 1, 'fps': 8, 'loop': True, 'x': TILE_XY[0], 'y': TILE_XY[1]}
json.dump(cs, open(os.path.join(DST, 'clock_style.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
# ---- the rest of the theme: rest.py art, stencil and typewriter fonts, colours to match
REST = os.path.join(HERE, 'rest')
for n in ('radar_plate', 'radar_rings', 'radar_blip', 'weather_plate', 'menu_plate', 'settings_plate', 'splash', 'livecam_plate', 'forecast_plate',
          'radar_blip_light', 'radar_blip_small', 'radar_blip_large', 'radar_blip_heavy', 'radar_blip_heli'):   # planes.py
    shutil.copyfile(os.path.join(REST, n + '.png'), os.path.join(DST, n + '.png'))
for f in os.listdir(os.path.join(HERE, 'fonts')):
    shutil.copyfile(os.path.join(HERE, 'fonts', f), os.path.join(DST, f))
# font_settings_sel.bin is a copy of font_settings.bin: the same face on the selected row (an old file on the card would otherwise stay)

# globe.jpg: the Satellites page's antique globe (globe.py). Read from the card, not baked,
# so it is not in assets.
shutil.copyfile(os.path.join(REST, 'globe.jpg'), os.path.join(DST, 'globe.jpg'))

def js(name):
    return json.load(open(os.path.join(DST, name), encoding='utf-8'))
def save(name, d):
    json.dump(d, open(os.path.join(DST, name), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)

CREAM, INKC, RUSTC, REDC, IRONC, PAPER = 0xEAD9B0, 0x2A1E14, 0xC8783A, 0xA8281C, 0x231E19, 0xE2D3B0
rs = js('radar_style.json')
rs.update(sweepEnabled=True, sweepColor=0x6A1E14, sweepLeadColor=0x6A1E14, sweepOpacity=24, sweepHubOn=False,
          blipTypeImage=True, blipRotate=True, blipImageTint=False, blipFixedColorMode=True, blipFixedColor=0x26231F,
          blipGlow=0, blipPivotX=17, blipPivotY=17, blipClassImages=True, blipMirrorWest=False,
          # dark ink, not red: red read poorly on the chart (owner, 2026-12-06)
          selEnabled=True, selStyle=0, selColor=0x1A1510, selWidth=2, selDiameter=62, selGlow=0,
          offRangeColor=0x3A3026, centerEnabled=True, centerRadius=7, centerColor=0xB0281C, centerInnerRadius=2,
          centerInnerColor=CREAM, mapRoadColor=0x7A5A44, mapRoadWidth=3, mapRoadOpacity=150,
          mapAirportColor=0x8E2A4E, ringsPlate=True)
rs['card'].update(color=IRONC, opacity=240, borderColor=0xA0522D, borderWidth=2)
cols = [CREAM, RUSTC, 0xB8A888]
for i, c in enumerate(cols):
    rs['rtext'][i].update(color=c, glowColor=c, glow=0)
rs['rtext'][2]['fmt'] = '{from} – {to}'                 # the stencil and typewriter faces have no arrow
rs['locText'].update(color=INKC, glow=6, glowColor=PAPER)
save('radar_style.json', rs)
ws = js('weather_style.json')
ws.update(sweepColor=0x6A1E14, sweepLeadColor=0x6A1E14, sweepOpacity=24, ringColor=0x5A4030, ringOpacity=90,
          roadColor=0x8A7058, coastColor=0x5E4A36)
ws['wtext'][0].update(color=INKC, glow=6, glowColor=PAPER)
for w in ws['wtext'][1:]: w.update(color=INKC, glowColor=PAPER)
ws['credit'].update(color=0x5A4A3A)
save('weather_style.json', ws)
ms = js('menu_style.json')
ms['current'].update(color=0x1C1712, glow=4, glowColor=0x9A9080)
save('menu_style.json', ms)
ss = js('settings_style.json')
ss.update(itemColor=0x1E1914, itemOpa=210, selColor=CREAM, hlShow=True, hlColor=IRONC, hlOpacity=235,
          glow=0, selGlow=0, itemGlow=0,
          pageAccent=0x7E2212, pageInk=0x18130E, pageMuted=0x3A3026)   # Satelliten, MeshCore: dark ink on the plate
save('settings_style.json', ss)
sp = js('splash_style.json')
sp['version'].update(color=0x1C1712, glowColor=0x1C1712)
sp['credits'].update(color=0x2E261E, glowColor=0x2E261E)
save('splash_style.json', sp)
tk = js('ticker_style.json')
tk.update(bg=0x1C1814, upColor=0x8FA858, downColor=0xC0452E, flatColor=0x9A8C78, nameColor=0xB0A088,
          priceColor=CREAM, stripColor=0xC8B898)
save('ticker_style.json', tk)
it = js('intel_style.json')
it.update(bg=0x1C1814, titleColor=RUSTC, textColor=0xE0D2B4, sourceColor=0x9A8670, staleColor=0xC0452E,
          ageColor=0x7A6A58, ageGlowColor=0x1C1814, selBarColor=CREAM, briefColor=CREAM)
save('intel_style.json', it)

t = json.load(open(os.path.join(SRC, 'theme.json'), encoding='utf-8'))
t['name'] = 'RustyIron'
assets = [a for a in t['assets'] if a not in ('clock_plate_de.png', 'clock_static1.png')]
assets += ['clock_plate_%02d.png' % i for i in range(1, FR)]
assets += ['radar_blip_%s.png' % k for k in ('light', 'small', 'large', 'heavy', 'heli')]
assets += ['font_pg_%s.bin' % k for k in ('24b', '18', '16b', '14', '12')]   # Satelliten, MeshCore
assets += ['forecast_plate.png'] + ['font_fc_%s.bin' % k for k in ('loc', 'temp', 'cond', 'day', 'cap')]
t['assets'] = sorted(assets)
t['assetsHash'] = fnv(DST, t['assets'])
json.dump(t, open(os.path.join(DST, 'theme.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
open(os.path.join(DST, '_installed'), 'w').write('1')
missing = [a for a in t['assets'] if not os.path.exists(os.path.join(DST, a))]
print('assets', len(t['assets']), 'missing', missing, 'hash', t['assetsHash'])
