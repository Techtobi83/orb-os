"""RustyIron radar icons: one vintage aircraft per ADS-B size class, seen from above, nose up.

    python planes.py <out_dir>

radar_blip_light.png   a high-wing cabin monoplane (the Cub-and-Storch era)
radar_blip_small.png   a 1940s fighter, elliptical wing
radar_blip_large.png   a twin-engine propeller airliner
radar_blip_heavy.png   a four-engine propeller airliner
radar_blip_heli.png    an early bubble helicopter with a lattice boom
radar_blip.png         the fighter again, for aircraft that send no class

No particular type is drawn. Dark iron grey with a lighter spine, a thin paper-coloured edge so
they stay visible over roads, faint propeller discs. The firmware rotates them about the centre.
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

K = 8                                   # supersampling
BODY = (38, 36, 32)
SPINE = (92, 88, 78)
EDGE = (232, 222, 192)
PROP = (30, 28, 24)


class Pic:
    def __init__(self, size):
        self.n = size; self.Z = size * K; self.c = self.Z / 2
        self.body = Image.new('L', (self.Z, self.Z), 0)
        self.prop = Image.new('L', (self.Z, self.Z), 0)
        self.spine = Image.new('L', (self.Z, self.Z), 0)
        self.glass = Image.new('L', (self.Z, self.Z), 0)

    def P(self, x, y):
        return (self.c + x * K, self.c + y * K)

    def poly(self, pts, layer='body', fill=255):
        ImageDraw.Draw(getattr(self, layer)).polygon([self.P(x, y) for x, y in pts], fill=fill)

    def ell(self, x0, y0, x1, y1, layer='body', fill=255):
        a, b = self.P(x0, y0), self.P(x1, y1)
        ImageDraw.Draw(getattr(self, layer)).ellipse([a[0], a[1], b[0], b[1]], fill=fill)

    def line(self, pts, w, layer='body', fill=255):
        ImageDraw.Draw(getattr(self, layer)).line([self.P(x, y) for x, y in pts], fill=fill, width=int(w * K))

    def mirror_poly(self, half, layer='body'):
        """Points for x >= 0; drawn with their mirror image."""
        self.poly(half + [(-x, y) for x, y in reversed(half)], layer)

    def propdisc(self, x, y, span, layer='prop'):
        self.ell(x - span / 2, y - 0.8, x + span / 2, y + 0.8, layer)

    def render(self):
        f = lambda im, r: np.asarray(im.filter(ImageFilter.GaussianBlur(r * K))).astype(np.float32) / 255
        body, spine, glass = f(self.body, 0.35), f(self.spine, 0.6), f(self.glass, 0.25)
        prop = f(self.prop, 0.5) * 0.38 * (1 - body)
        col = np.empty((self.Z, self.Z, 3), np.float32); col[...] = BODY
        col += (np.array(SPINE, np.float32) - BODY) * (spine * 0.7)[..., None]
        col += (np.array((120, 116, 104), np.float32) - col) * (glass * 0.6)[..., None]
        a = np.clip(body + prop, 0, 1)
        col = np.where((prop > body)[..., None], np.array(PROP, np.float32), col)
        # the paper-coloured edge round the airframe only: propeller discs stay a dark haze
        grown = Image.fromarray((body * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(2 * K + 1))
        ol = f(grown, 0.5) * (1 - np.clip(prop / 0.38, 0, 1))
        oa = np.maximum(a, ol * 0.5)
        k = np.where(oa > 0, a / np.maximum(oa, 1e-6), 0)[..., None]
        col = np.array(EDGE, np.float32) * (1 - k) + col * k
        rgba = np.dstack([np.clip(col, 0, 255), np.clip(oa * 255, 0, 255)]).astype(np.uint8)
        return Image.fromarray(rgba, 'RGBA').resize((self.n, self.n), Image.LANCZOS)


def light():
    p = Pic(30)
    p.mirror_poly([(1.3, -11), (1.7, -8), (1.5, 4), (0.6, 11)])                          # fuselage
    p.mirror_poly([(1.5, -5.2), (13.2, -5.2), (14, -4.4), (14, 0.2), (13.2, 0.8), (1.5, 0.8)])  # high wing
    p.mirror_poly([(0.5, 8.4), (5, 8.6), (5.4, 9.4), (5, 11.2), (0.5, 11.4)])              # tailplane
    p.mirror_poly([(0.3, 5), (0.3, 11.6)], 'spine')
    p.ell(-1, -4.5, 1, -1.5, 'glass')                                                     # cabin roof window
    p.line([(0, -9), (0, 9)], 0.9, 'spine')
    p.propdisc(0, -12, 9)
    return p.render()


def fighter(size=34):
    p = Pic(size); s = size / 44
    wm = Image.new('L', (p.Z, p.Z), 0)
    a, b = p.P(-20.5 * s, -8.5 * s), p.P(20.5 * s, 4.5 * s)
    ImageDraw.Draw(wm).ellipse([a[0], a[1], b[0], b[1]], fill=255)
    ImageDraw.Draw(wm).rectangle([0, p.P(0, 1.2 * s)[1], p.Z, p.Z], fill=0)
    p.body.paste(255, (0, 0), wm)
    tm = Image.new('L', (p.Z, p.Z), 0)
    a, b = p.P(-7.5 * s, 9.5 * s), p.P(7.5 * s, 15.5 * s)
    ImageDraw.Draw(tm).ellipse([a[0], a[1], b[0], b[1]], fill=255)
    ImageDraw.Draw(tm).rectangle([0, p.P(0, 13.2 * s)[1], p.Z, p.Z], fill=0)
    p.body.paste(255, (0, 0), tm)
    p.mirror_poly([(1.9 * s, -16 * s), (2.4 * s, -10 * s), (2.2 * s, 3 * s), (1.0 * s, 15.5 * s)])
    p.mirror_poly([(0.6 * s, 11 * s), (0.6 * s, 16.5 * s)])
    p.ell(-2.4 * s, -18 * s, 2.4 * s, -13 * s)
    p.ell(-1.2 * s, -3 * s, 1.2 * s, 3 * s, 'glass')
    p.line([(0, -15 * s), (0, 13 * s)], 1.0 * s, 'spine')
    p.propdisc(0, -18.6 * s, 15 * s)
    return p.render()


def wing(p, span, root, tip, y_le, sweep=0.0):
    h = span / 2
    p.mirror_poly([(0, y_le), (h, y_le + sweep), (h + 0.4, y_le + sweep + tip * 0.5),
                   (h, y_le + sweep + tip), (0, y_le + root)])


def nacelle(p, x, y_front, length, width, prop):
    p.ell(x - width / 2, y_front, x + width / 2, y_front + length)
    p.ell(-x - width / 2, y_front, -x + width / 2, y_front + length)
    p.propdisc(x, y_front - 0.6, prop); p.propdisc(-x, y_front - 0.6, prop)


def large():
    p = Pic(46)
    p.mirror_poly([(1.6, -20.5), (2.3, -18), (2.4, 6), (1.2, 18), (0.5, 20)])          # fuselage
    p.ell(-2.3, -21.5, 2.3, -16)                                                       # round nose
    wing(p, 44, 8.5, 3.6, -6.5, 1.4)
    p.mirror_poly([(0.5, 13.5), (7.5, 15), (8.2, 16.2), (7.5, 18.2), (0.5, 18.6)])     # tailplane
    nacelle(p, 9.5, -12, 11, 3.6, 10)
    p.line([(0, -18), (0, 17)], 1.1, 'spine')
    p.ell(-1.4, -18.5, 1.4, -15.5, 'glass')
    return p.render()


def heavy():
    p = Pic(56)
    p.mirror_poly([(1.9, -25), (2.8, -21), (2.9, 8), (1.5, 22), (0.6, 24.5)])
    p.ell(-2.8, -26.5, 2.8, -20)
    wing(p, 54, 10.5, 4.0, -7.5, 2.4)
    p.mirror_poly([(0.5, 17.5), (9.5, 19.4), (10.2, 20.6), (9.5, 22.6), (0.5, 23)])
    for x in (9.5,):                                                                    # end-plate fins
        p.ell(x - 0.8, 18.4, x + 0.8, 23.4); p.ell(-x - 0.8, 18.4, -x + 0.8, 23.4)
    nacelle(p, 8.5, -13, 12, 3.6, 10)
    nacelle(p, 17.5, -10, 10, 3.2, 9)
    p.line([(0, -22), (0, 21)], 1.3, 'spine')
    p.ell(-1.7, -22.5, 1.7, -19, 'glass')
    return p.render()


def heli():
    p = Pic(36)
    p.ell(-4.6, -11, 4.6, -1.5)                                                         # bubble
    p.ell(-3.6, -10, 3.6, -3, 'glass')
    p.mirror_poly([(1.6, -2.5), (1.6, 1.5), (0.7, 15)])                                 # boom
    for y in range(0, 15, 3):                                                           # lattice
        p.line([(-1.2 + y * 0.03, y), (1.2 - y * 0.03, y + 1.5)], 0.35, 'spine')
    p.line([(-2.8, 14.5), (2.8, 14.5)], 0.9)                                            # tail rotor
    p.line([(4.6, -9), (4.6, 1.5)], 0.8); p.line([(-4.6, -9), (-4.6, 1.5)], 0.8)        # skids
    p.ell(-16.5, -21.5, 16.5, 11.5, 'prop', fill=95)                                    # rotor disc, faint
    p.line([(-16, -6), (16, -4)], 1.3)                                                  # two blades
    p.ell(-1.4, -6.4, 1.4, -3.6)
    return p.render()


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'rest'
    os.makedirs(out, exist_ok=True)
    pics = {'light': light(), 'small': fighter(34), 'large': large(), 'heavy': heavy(), 'heli': heli()}
    for k, im in pics.items():
        im.save(os.path.join(out, 'radar_blip_%s.png' % k))
    fighter(34).save(os.path.join(out, 'radar_blip.png'))
    sheet = Image.new('RGBA', (5 * 64, 64), (214, 200, 166, 255))
    for i, im in enumerate(pics.values()):
        sheet.alpha_composite(im, (i * 64 + (64 - im.width) // 2, (64 - im.height) // 2))
    sheet.resize((5 * 64 * 3, 64 * 3), Image.LANCZOS).save(os.path.join(out, 'planes_sheet.png'))
    print('ok')
