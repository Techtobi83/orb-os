"""Recolour a theme folder: every warm tone (amber, copper, brown) into a chosen hue band,
saturation and brightness kept; whites, greys, reds and the already cool tones unchanged.

    python tools/theme_recolor.py themes/techtobi themes/techtobi-blau "Tagesring Blau" blue
    python tools/theme_recolor.py themes/techtobi themes/techtobi-petrol "Tagesring Petrol" petrol
    python tools/theme_recolor.py themes/techtobi themes/techtobi-weinrot "Tagesring Weinrot" weinrot

Pictures (PNG, alpha kept) and every colour in the *_style.json files are mapped the same way,
fonts and the chime are copied as they are, and theme.json gets the new name and a fresh
assetsHash (FNV-1a over the asset bytes in list order), so the Orb re-bakes its art.
The firmware-drawn amber and warm whites (clock_style dayRingColor and dateDE.color; the
pages MeshCore, Satellites and the podcast notice through settings_style pageAccent, pageInk
and pageMuted; firmware 2.37.1) are written explicitly, mapped like the rest.
"""
import json, os, shutil, sys
import numpy as np
from PIL import Image

# PIL HSV hue is 0..255. Warm = 9..50 (about 13-70 degrees), mapped into lo..hi degrees.
# sat and val scale the saturation and brightness of the warm tones (val in proportion to
# their saturation, so warm whites stay white); accent is where the red
# accents (the second hand's tip, the balance's pinion) go when red would vanish into the band,
# None to leave them red.
BANDS = {   #            lo   hi   sat   val  accent (degrees)
    'blue':    (198, 233, 1.00, 1.00, None),   # Tagesring Blau
    'petrol':  (178, 192, 0.85, 0.92, None),   # Tagesring Petrol
    'weinrot': (348, 358, 0.88, 0.70, 42),     # Tagesring Weinrot, accents gold
}

def make_map(band):
    lo_deg, hi_deg, sat, val, accent = BANDS[band]
    lo, hi = lo_deg * 255 // 360, hi_deg * 255 // 360
    def apply(hsv):
        h, s, v = hsv[..., 0], hsv[..., 1], hsv[..., 2]
        warm = (h >= 9) & (h <= 50)
        h2 = np.where(warm, (lo + (h - 9) * (hi - lo) // 41) % 256, h)
        s2 = np.where(warm, np.clip(s * sat, 0, 255), s) if sat != 1 else s
        # darkened by saturation: amber gets the full val, warm whites (text) stay bright
        v2 = np.where(warm, np.clip(v * (1 - (1 - val) * s / 255), 0, 255), v) if val != 1 else v
        if accent is not None:
            red = ((h < 9) | (h > 245)) & (s > 120) & (v > 90)
            h2 = np.where(red, accent * 255 // 360, h2)
        return np.stack([h2, s2, v2], -1)
    return apply

def recolor_rgb(rgb, hue):
    hsv = np.asarray(Image.fromarray(rgb, 'RGB').convert('HSV')).astype(np.int32)
    out = hue(hsv).astype(np.uint8)
    return np.asarray(Image.fromarray(out, 'HSV').convert('RGB'))

def recolor_png(src, dst, hue):
    im = Image.open(src)
    mode = im.mode
    a = np.asarray(im.convert('RGBA')).copy()
    a[..., :3] = recolor_rgb(np.ascontiguousarray(a[..., :3]), hue)
    out = Image.fromarray(a, 'RGBA')
    if mode in ('RGB', 'L', 'P') and (a[..., 3] == 255).all():
        out = out.convert('RGB')
    out.save(dst, optimize=True)

def recolor_int(v, hue):
    px = np.array([[[(v >> 16) & 255, (v >> 8) & 255, v & 255]]], dtype=np.uint8)
    r, g, b = recolor_rgb(px, hue)[0, 0]
    return (int(r) << 16) | (int(g) << 8) | int(b)

def walk(node, hue):
    if isinstance(node, dict):
        for k, v in node.items():
            if isinstance(v, int) and not isinstance(v, bool) and ('olor' in k or k == 'bg'):
                node[k] = recolor_int(v, hue)
            else:
                walk(v, hue)
    elif isinstance(node, list):
        for v in node: walk(v, hue)

def fnv(folder, assets):
    h = 0x811C9DC5
    for a in assets:
        for b in open(os.path.join(folder, a), 'rb').read():
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h

def main(src, dst, name, band):
    hue = make_map(band)
    os.makedirs(dst, exist_ok=True)
    for f in sorted(os.listdir(src)):
        s, d = os.path.join(src, f), os.path.join(dst, f)
        if f in ('theme.json', 'README.md', '_installed'): continue
        if f.endswith('.png'):
            recolor_png(s, d, hue)
        elif f.endswith('_style.json'):
            j = json.load(open(s, encoding='utf-8'))
            walk(j, hue)
            if f == 'clock_style.json':
                j['dayRingColor'] = recolor_int(0xF5B342, hue)
                j.setdefault('dateDE', {})['color'] = recolor_int(0xF5B342, hue)
                if 'alarmIcon' in j: j['alarmIcon']['color'] = recolor_int(0xF5B342, hue); j['alarmIcon']['nightColor'] = 0xB8E8C8   # the bell: day in the dial's colour, night in the lume
            if f == 'settings_style.json':      # MeshCore, Satellites, the podcast notice
                j['pageAccent'] = recolor_int(0xF5B342, hue)
                j['pageInk'] = recolor_int(0xF2F0EA, hue)
                j['pageMuted'] = recolor_int(0xA8A399, hue)
            json.dump(j, open(d, 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
        else:
            shutil.copyfile(s, d)
    t = json.load(open(os.path.join(src, 'theme.json'), encoding='utf-8'))
    t['name'] = name
    t['assetsHash'] = fnv(dst, t['assets'])
    json.dump(t, open(os.path.join(dst, 'theme.json'), 'w', encoding='utf-8'), indent=2, ensure_ascii=False)
    open(os.path.join(dst, '_installed'), 'w').write('1')
    print(name, '->', dst, 'assetsHash', t['assetsHash'])

if __name__ == '__main__':
    main(*sys.argv[1:5])
