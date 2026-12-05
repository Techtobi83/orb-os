"""Recolour a theme folder: every warm tone (amber, copper, brown) into a chosen hue band,
saturation and brightness kept; whites, greys, reds and the already cool tones unchanged.

    python tools/theme_recolor.py themes/techtobi themes/techtobi-blau "Tagesring Blau" blue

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

# PIL HSV hue is 0..255. Warm = 9..50 (about 13-70 degrees).
BANDS = {
    'blue': (140, 25),   # 198-233 degrees
}

def make_map(band):
    lo, width = BANDS[band]
    def hue(h):
        warm = (h >= 9) & (h <= 50)
        return np.where(warm, lo + (h - 9) * width // 41, h)
    return hue

def recolor_rgb(rgb, hue):
    hsv = np.asarray(Image.fromarray(rgb, 'RGB').convert('HSV')).copy()
    hsv[..., 0] = hue(hsv[..., 0].astype(np.int32)).astype(np.uint8)
    return np.asarray(Image.fromarray(hsv, 'HSV').convert('RGB'))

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
