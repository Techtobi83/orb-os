"""RustyIron globe.jpg: an antique paper globe, 768x384 equirectangular, for the Satellites page.

    python globe.py <assets/earth/day.jpg> <out.jpg>

Land and sea come from the Earth app's day picture (NASA, public domain): the sea there is
blue, so blue-dominant pixels are sea. Painted like an old globe: parchment sea with ripple
lines along the coasts, cream land with a faint relief, sepia coastline, a 15-degree
graticule, foxing and age. No blue anywhere. Saved as baseline JPEG, which the firmware decodes.
"""
import math, sys
import numpy as np
from PIL import Image, ImageFilter

W, H, S = 768, 384, 3
src = Image.open(sys.argv[1]).convert('RGB').resize((W * S, H * S), Image.LANCZOS)
a = np.asarray(src).astype(np.float32)
r, g, b = a[..., 0], a[..., 1], a[..., 2]
sea = (b > r + 8) & (b > g - 25) & ~((r > 170) & (g > 170) & (b > 170))
sea_im = Image.fromarray((sea * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(5))
land = 1 - np.asarray(sea_im.filter(ImageFilter.GaussianBlur(1.0))).astype(np.float32) / 255
lum = (0.3 * r + 0.59 * g + 0.11 * b) / 255

rng = np.random.default_rng(7)
def noise(cell, seed):
    rr = np.random.default_rng(seed).random((H * S // cell + 3, W * S // cell + 3)).astype(np.float32)
    im = Image.fromarray(rr, 'F').resize(((W * S // cell + 3) * cell, (H * S // cell + 3) * cell), Image.BICUBIC)
    return np.asarray(im)[:H * S, :W * S]
def fbm(cell, seed, o=4):
    acc = sum(noise(max(1, cell >> i), seed + i) * 0.5 ** i for i in range(o))
    lo, hi = np.percentile(acc, 1), np.percentile(acc, 99)
    return np.clip((acc - lo) / (hi - lo), 0, 1)

SEA = np.array([196, 176, 132], np.float32)
LAND = np.array([232, 218, 178], np.float32)
INK = np.array([70, 46, 28], np.float32)
col = SEA * (1 - land[..., None]) + LAND * land[..., None]
col *= (0.92 + 0.08 * fbm(60, 1))[..., None]
# land relief: darker where the day picture is dark (forest, mountains), very gentle
col *= (1 - 0.16 * land * np.clip(0.55 - lum, 0, 0.55) / 0.55)[..., None]
# ripple lines in the sea along the coast, as engravers drew them
coast = Image.fromarray((land * 255).astype(np.uint8))
d = np.zeros((H * S, W * S), np.float32); cur = coast
for k in range(1, 6):
    grown = cur.filter(ImageFilter.MaxFilter(5))
    ring = (np.asarray(grown).astype(np.float32) - np.asarray(cur).astype(np.float32)) / 255
    if k in (2, 4): d = np.maximum(d, ring * (1.0 - k * 0.12))
    cur = grown
col = col * (1 - 0.22 * d[..., None]) + INK * 0.22 * d[..., None]
# coastline
edge = np.abs(np.asarray(coast.filter(ImageFilter.FIND_EDGES)).astype(np.float32)) / 255
edge = np.asarray(Image.fromarray((np.clip(edge * 3, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.6))).astype(np.float32) / 255
col = col * (1 - 0.75 * edge[..., None]) + INK * 0.75 * edge[..., None]
# graticule every 15 degrees, equator and tropics a touch stronger
gm = np.zeros((H * S, W * S), np.float32)
for lon in range(-180, 181, 15):
    x = int((lon + 180) / 360 * (W * S - 1)); gm[:, max(0, x - 1):x + 1] = 1
for lat in range(-75, 76, 15):
    y = int((90 - lat) / 180 * (H * S - 1)); gm[max(0, y - 1):y + 1, :] = 1.4 if lat == 0 else 1
for lat in (23.44, -23.44):
    y = int((90 - lat) / 180 * (H * S - 1))
    for x in range(0, W * S, 12): gm[y, x:x + 6] = 1
col = col * (1 - 0.22 * np.clip(gm, 0, 1.4)[..., None]) + INK * 0.22 * np.clip(gm, 0, 1.4)[..., None]
# age: stains and foxing
stain = fbm(140, 3)
col = col * (1 - 0.14 * np.clip(stain - 0.5, 0, 1)[..., None] * 2)
col *= (1 - 0.18 * (np.abs(np.linspace(-1, 1, H * S))[:, None] ** 3))[..., None]   # darker towards the poles
out = Image.fromarray(np.clip(col, 0, 255).astype(np.uint8), 'RGB').resize((W, H), Image.LANCZOS)
out.save(sys.argv[2], 'JPEG', quality=90, optimize=True, progressive=False)
print('ok', out.size)
