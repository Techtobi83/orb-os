"""RustyIron: everything that is not the clock.

    python rest.py <out_dir>

Radar and weather sit on an aged aeronautical chart (paper, folds, foxing, printed rings)
inside the clock's iron bezel; menu, settings and splash on the clock's tread plate. The
radar blip is a vintage propeller aircraft seen from above. All art reuses rost.py's materials.
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
import rost
from rost import (N, S, W, C, R, xx, yy, fbm, noise, ramp, blur, light, mix, rivet, streaks,
                  RUST, IRON, COPPER, DR, BZ)

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(rost.OUT, 'rest')
os.makedirs(OUT, exist_ok=True)
FD = rost.FD
STENCIL = os.path.join(FD, 'StardosStencil-Bold.ttf')
TYPE = os.path.join(FD, 'SpecialElite-Regular.ttf')
INK = (52, 34, 24)            # chart ink, sepia


def finish(img, h, k=0.9):
    img = img * np.clip(light(h, k), 0.45, 1.5)[..., None]
    out = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), 'RGB').resize((W, W), Image.LANCZOS)
    m = Image.new('L', (W, W), 0); ImageDraw.Draw(m).ellipse([0, 0, W - 1, W - 1], fill=255)
    return Image.composite(out, Image.new('RGB', (W, W)), m).convert('RGBA')


def bolts(img, h):
    srcs = []
    for k in range(12):
        a = math.radians(k * 30 - 75)
        x, y = 233 + (BZ + 233) / 2 * math.cos(a), 233 + (BZ + 233) / 2 * math.sin(a)
        rivet(img, h, x, y, 5.5, 100 + k)
        if y < 380: srcs.append((x, y + 6, 26 + 30 * (y < 200), 3.2))
    rng = np.random.default_rng(5)
    for k in range(6):
        a = math.radians(-160 + k * 26 + rng.normal(0, 5))
        x, y = 233 + (DR - 1) * math.cos(a), 233 + (DR - 1) * math.sin(a)
        if y < 190: srcs.append((x, y, rng.uniform(25, 80), rng.uniform(1.5, 3.2)))
    streaks(img, srcs, 7)


def metal_plate():
    """The clock's dial: tread plate, copper ring, iron bezel, bolts. No furniture."""
    img, h, chip = rost.build_dial()
    bolts(img, h)
    return img, h


def chart_paper(seed=500, quiet=False):
    """Aged chart paper for R < DR: stains, two folds, foxing, a faint graticule."""
    u, v = xx / S, yy / S
    paper = np.empty((N, N, 3), np.float32)
    paper[..., 0], paper[..., 1], paper[..., 2] = 222, 208, 172
    paper *= (0.90 + 0.10 * fbm(80, seed, 4))[..., None]
    stain = fbm(110, seed + 1, 4)
    paper = mix(paper, np.ones_like(paper) * np.array([170, 128, 78], np.float32), np.clip((stain - 0.55) * 1.2, 0, 0.12 if quiet else 0.35))
    edge = np.clip((R - (DR - 40)) / 40, 0, 1) ** 1.6                      # browned towards the rim
    paper = mix(paper, np.ones_like(paper) * np.array([140, 98, 56], np.float32), edge * 0.45)
    # foxing: small soft brown dots
    rng = np.random.default_rng(seed + 2)
    fm = Image.new('L', (N, N), 0); fd = ImageDraw.Draw(fm)
    for _ in range(25 if quiet else 140):
        x, y = rng.uniform(20, 446), rng.uniform(20, 446); r = rng.uniform(0.6, 2.6) * S
        fd.ellipse([x * S - r, y * S - r, x * S + r, y * S + r], fill=int(rng.uniform(60, 180)))
    fox = np.asarray(fm.filter(ImageFilter.GaussianBlur(1.0 * S))).astype(np.float32) / 255
    paper = mix(paper, np.ones_like(paper) * np.array([128, 80, 40], np.float32), fox * 0.6)
    # folds: a soft crease (light ridge plus darker groove) at x=171 and y=286
    h = fbm(14, seed + 3, 3) * 0.25                       # paper, not crumpled
    for dist in (u - 171, v - 286):
        ridge = np.exp(-(dist / 2.5) ** 2)
        h = h + ridge * (0.8 if quiet else 2.2)
        paper *= (1 - 0.10 * np.exp(-(dist / 9) ** 2))[..., None]          # grime along the crease
    # faint printed graticule, sepia
    gm = Image.new('L', (N, N), 0); gd = ImageDraw.Draw(gm)
    for k in range(-6, 7):
        p = (233 + k * 58) * S
        gd.line([(p, 0), (p + 30 * S, N)], fill=255, width=S)
        gd.line([(0, p), (N, p - 22 * S)], fill=255, width=S)
    g = np.asarray(gm).astype(np.float32) / 255 * (0.6 + 0.4 * fbm(30, seed + 4, 3))
    if not quiet: paper = mix(paper, np.ones_like(paper) * np.array(INK, np.float32), g * 0.16)
    return paper, h


def chart_plate(quiet=False):
    img, h = metal_plate()
    paper, ph = chart_paper(quiet=quiet)
    inside = R < DR
    img = np.where(inside[..., None], paper, img)
    h = np.where(inside, ph, h)
    img *= np.where(R < DR, 1 - 0.55 * np.clip(1 - (DR - R) / 9, 0, 1), 1)[..., None]   # bezel step shadow
    return finish(img, h, 0.7)


def rings_overlay(plate):
    """Opaque bezel, printed range rings and a compass rose in between, clear paper."""
    m = Image.new('L', (N, N), 0); d = ImageDraw.Draw(m)
    for r in (67, 135):
        d.ellipse([(C / S - r) * S, (C / S - r) * S, (C / S + r) * S, (C / S + r) * S], outline=200, width=int(1.4 * S))
    r = 203
    d.ellipse([(233 - r) * S, (233 - r) * S, (233 + r) * S, (233 + r) * S], outline=230, width=int(1.6 * S))
    d.ellipse([(233 - r + 9) * S, (233 - r + 9) * S, (233 + r - 9) * S, (233 + r - 9) * S], outline=150, width=S)
    for i in range(72):
        a = math.radians(i * 5 - 90)
        r0 = 203 - (9 if i % 2 == 0 else 5)
        d.line([((233 + r0 * math.cos(a)) * S, (233 + r0 * math.sin(a)) * S),
                ((233 + 203 * math.cos(a)) * S, (233 + 203 * math.sin(a)) * S)], fill=220, width=int((1.6 if i % 6 == 0 else 1) * S))
    fnt = ImageFont.truetype(TYPE, 13 * S)
    for deg in range(30, 360, 30):
        a = math.radians(deg - 90)
        rr = 184
        t = Image.new('L', (60 * S, 30 * S), 0)
        ImageDraw.Draw(t).text((30 * S, 15 * S), '%03d' % deg, font=fnt, fill=230, anchor='mm')
        t = t.rotate(-deg, resample=Image.BICUBIC)
        m.paste(t, (int((233 + rr * math.cos(a)) * S - 30 * S), int((233 + rr * math.sin(a)) * S - 15 * S)), t)
    # north: a small filled triangle with N
    d.polygon([(233 * S, 36 * S), (226 * S, 52 * S), (240 * S, 52 * S)], fill=230)
    d.text((233 * S, 63 * S), 'N', font=ImageFont.truetype(STENCIL, 16 * S), fill=240, anchor='mm')
    # crosshair, dashed
    for k in range(-190, 191, 10):
        if abs(k) < 12: continue
        d.line([((233 + k) * S, 233 * S), ((233 + k + 5) * S, 233 * S)], fill=120, width=S)
        d.line([(233 * S, (233 + k) * S), (233 * S, (233 + k + 5) * S)], fill=120, width=S)
    a = np.asarray(m.resize((W, W), Image.LANCZOS)).astype(np.float32) / 255
    wear = np.asarray(Image.fromarray((fbm(40, 520, 3) * 255).astype(np.uint8)).resize((W, W))).astype(np.float32) / 255
    a *= 0.55 + 0.45 * wear
    out = np.zeros((W, W, 4), np.uint8)
    out[..., 0], out[..., 1], out[..., 2] = INK
    out[..., 3] = np.clip(a * 235, 0, 255)
    ring = Image.fromarray(out, 'RGBA')
    # the bezel itself, opaque, from the plate (everything outside the paper)
    yv, xv = np.mgrid[0:W, 0:W]
    outside = (np.hypot(xv - 233 + 0.5, yv - 233 + 0.5) >= DR - 0.5)
    pl = np.asarray(plate).copy()
    pl[..., 3] = np.where(outside, pl[..., 3], 0)
    bez = Image.fromarray(pl, 'RGBA')
    ring.alpha_composite(bez)
    return ring


def plane_blip():
    """A vintage single-engine propeller aircraft from above, nose up. 44x44 sprite."""
    K = 8; Z = 44 * K
    m = Image.new('L', (Z, Z), 0); d = ImageDraw.Draw(m)
    c = Z / 2
    P = lambda x, y: (c + x * K, c + y * K)
    # elliptical wing and tailplane, long nose: a 1940s fighter, no particular type
    wm = Image.new('L', (Z, Z), 0)
    ImageDraw.Draw(wm).ellipse([P(-20.5, 0)[0], P(0, -8.5)[1], P(20.5, 0)[0], P(0, 4.5)[1]], fill=255)
    ImageDraw.Draw(wm).rectangle([0, P(0, 1.2)[1], Z, Z], fill=0)            # straight trailing edge
    m.paste(255, (0, 0), wm)
    d.ellipse([P(-7.5, 0)[0], P(0, 9.5)[1], P(7.5, 0)[0], P(0, 15.5)[1]], fill=255)
    d.rectangle([0, P(0, 13.2)[1], Z, Z], fill=0)
    d.polygon([P(-1.9, -16), P(1.9, -16), P(2.4, -10), P(2.2, 3), P(1.0, 15.5), P(-1.0, 15.5), P(-2.2, 3), P(-2.4, -10)], fill=255)   # fuselage
    d.polygon([P(-0.5, 11), P(0.5, 11), P(0.6, 16.5), P(-0.6, 16.5)], fill=255)                          # fin seen from above
    d.ellipse([P(-2.4, -18.0)[0], P(0, -18.0)[1], P(2.4, 0)[0], P(0, -13)[1]], fill=255)               # nose
    body = np.asarray(m.filter(ImageFilter.GaussianBlur(0.4 * K))).astype(np.float32) / 255
    # paint: dark olive with a lighter spine and darker trailing edges
    yy2, xx2 = np.mgrid[0:Z, 0:Z].astype(np.float32)
    col = np.empty((Z, Z, 3), np.float32); col[...] = (54, 56, 36)
    spine = np.exp(-((xx2 - c) / (1.2 * K)) ** 2) * (yy2 < c + 12 * K)
    col = mix(col, np.ones_like(col) * np.array([92, 92, 62], np.float32), spine * 0.6)
    wing_te = np.clip(1 - np.abs(yy2 - (c + 1.2 * K)) / (1.6 * K), 0, 1) * (np.abs(xx2 - c) > 2.5 * K)
    col *= (1 - 0.25 * wing_te)[..., None]
    # cockpit canopy
    cm = Image.new('L', (Z, Z), 0)
    ImageDraw.Draw(cm).ellipse([P(-1.2, -2)[0], P(0, -2)[1], P(1.2, 0)[0], P(0, 4)[1]], fill=255)
    can = np.asarray(cm.filter(ImageFilter.GaussianBlur(0.3 * K))).astype(np.float32) / 255
    col = mix(col, np.ones_like(col) * np.array([170, 160, 130], np.float32), can * 0.8)
    # roundel-free; a red spinner
    sm = Image.new('L', (Z, Z), 0)
    ImageDraw.Draw(sm).ellipse([P(-1.0, -19.2)[0], P(0, -19.2)[1], P(1.0, 0)[0], P(0, -17.2)[1]], fill=255)
    sp = np.asarray(sm).astype(np.float32) / 255
    col = mix(col, np.ones_like(col) * np.array([170, 44, 30], np.float32), sp)
    body = np.maximum(body, sp)
    # propeller disc: a faint blur
    pm = Image.new('L', (Z, Z), 0)
    ImageDraw.Draw(pm).ellipse([P(-7.5, -19.0)[0], P(0, -19.0)[1], P(7.5, 0)[0], P(0, -17.2)[1]], fill=255)
    prop = np.asarray(pm.filter(ImageFilter.GaussianBlur(0.5 * K))).astype(np.float32) / 255 * 0.45 * (1 - body)
    a = np.clip(body + prop, 0, 1)
    col = np.where((prop > body)[..., None], np.array([40, 36, 30], np.float32), col)
    # a cream outline so it reads on dark map spots too
    ol = np.clip(np.asarray(Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(2 * K + 1))
                            .filter(ImageFilter.GaussianBlur(0.5 * K))).astype(np.float32) / 255, 0, 1)
    oa = np.maximum(a, ol * 0.55)
    col = mix(np.ones_like(col) * np.array([236, 226, 196], np.float32), col, np.where(oa > 0, a / np.maximum(oa, 1e-6), 0))
    rgba = np.dstack([np.clip(col, 0, 255), oa * 255]).astype(np.uint8)
    return Image.fromarray(rgba, 'RGBA').resize((44, 44), Image.LANCZOS)


def stencil_text(img, h, text, cx, cy, size, font=STENCIL, col=(20, 16, 12), wear=0.15, seed=700):
    tm = Image.new('L', (N, N), 0)
    ImageDraw.Draw(tm).text((cx * S, cy * S), text, font=ImageFont.truetype(font, int(size * S)), fill=255, anchor='mm')
    t = np.asarray(tm).astype(np.float32) / 255
    rost.paint(img, t, np.zeros((N, N), np.float32), seed, col=col, wear=wear)
    h -= t * 0.3


def splash():
    img, h = metal_plate()
    # a riveted iron sign, the works' name stencilled on it
    x0, y0, x1, y1 = 58, 176, 408, 290
    pm = rost.mask_from(lambda d: d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=10 * S, fill=255))
    pm = blur(pm, 0.6 * S)
    sh = np.roll(np.roll(blur(pm, 4 * S), 5 * S, 0), 3 * S, 1)
    img *= (1 - 0.55 * sh * (1 - pm))[..., None]
    iron = mix(ramp(fbm(30, 610), IRON) * 1.05, ramp(fbm(12, 611), RUST), np.clip((fbm(40, 612) - 0.5) * 1.6, 0, 0.7))
    img[:] = mix(img, iron, pm)
    h += pm * 5 + blur(pm, 2 * S) * 4 + fbm(4, 613, 2) * pm
    for rx in (x0 + 14, x1 - 14):
        for ry in (y0 + 14, y1 - 14):
            rivet(img, h, rx, ry, 4.2, 620 + rx + ry)
    tm = Image.new('L', (N, N), 0); td = ImageDraw.Draw(tm)
    td.text((233 * S, 238 * S), 'RUSTY IRON', font=ImageFont.truetype(STENCIL, 50 * S), fill=255, anchor='mm')
    t = np.asarray(tm).astype(np.float32) / 255
    rost.paint(img, t, np.zeros((N, N), np.float32), 630, col=(226, 210, 172), wear=0.1)
    stencil_text(img, h, 'THE ORB', 233, 140, 26, wear=0.1, seed=640)
    streaks(img, [(x0 + 14, y1 - 10, 40, 2.5), (x1 - 14, y1 - 10, 55, 2.5), (233, y1, 30, 3)], 650)
    return finish(img, h)


def forecast_plate():
    """Dark, blackened tread plate for the forecast page (its text is light, fixed in firmware).
    The firmware's day ring runs at r 209..219, so the dark dial reaches 222 and the iron rim
    is narrower here: the ring sits in a groove instead of on top of the bolts."""
    od, ob = rost.DR, rost.BZ
    rost.DR, rost.BZ = 223, 226
    try:
        img, h, chip = rost.build_dial()
    finally:
        rost.DR, rost.BZ = od, ob
    inside = R < 223
    grey = img.mean(axis=2, keepdims=True)
    dark = mix(img, np.repeat(grey, 3, axis=2), 0.45) * 0.30
    img = np.where(inside[..., None], dark, img)
    groove = np.exp(-((R - 214) / 7) ** 2)                  # the ring's channel, a touch darker
    img *= (1 - 0.35 * groove * inside)[..., None]
    return finish(img, h, 0.6)


if __name__ == '__main__':
    mp = finish(*metal_plate())
    mp.save(os.path.join(OUT, 'menu_plate.png'))
    # Settings, Satelliten and MeshCore share this one: quiet chart paper, so their small
    # firmware type and thin lines read in dark ink (the tread plate swallowed them)
    chart_plate(quiet=True).save(os.path.join(OUT, 'settings_plate.png'))
    print('metal', flush=True)
    cp = chart_plate()
    cp.save(os.path.join(OUT, 'radar_plate.png'))
    cp.save(os.path.join(OUT, 'weather_plate.png'))
    rings_overlay(cp).save(os.path.join(OUT, 'radar_rings.png'))
    print('chart', flush=True)
    # camera: the bezel round a black hole (the camera draws inside frameR 211)
    lc = np.asarray(mp).copy()
    yv, xv = np.mgrid[0:W, 0:W]
    lc[np.hypot(xv - 233, yv - 233) < 211] = (0, 0, 0, 255)
    Image.fromarray(lc, 'RGBA').save(os.path.join(OUT, 'livecam_plate.png'))
    splash().save(os.path.join(OUT, 'splash.png'))
    plane_blip().save(os.path.join(OUT, 'radar_blip.png'))
    forecast_plate().save(os.path.join(OUT, 'forecast_plate.png'))
    print('ok')
