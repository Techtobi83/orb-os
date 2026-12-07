"""Pack every public theme as an .orb file, with a preview and an index.

    python tools/make-orb-bundles.py <out dir>

Writes, for each theme in theme_overview.THEMES (the public list, the same ten the README
shows):

    <Name>.orb       the theme packed (e.g. Tagesring-Blau.orb): goes into every release, and
                     installs from the Orb's own page, http://theorb.local, over WiFi
    <slug>.jpg       a preview, the clock in its bezel
    themes.json      the list the update page (tools/pages/index.html) offers, with sizes

The update page installs the same .orb files over USB, so a release and the page can never
offer two different versions of a theme.

What goes in is what git tracks in themes/<slug>/, and nothing else. That is the guard: a
theme that is not in git (the owner's private Transformers theme) cannot be packed by
accident, and neither can a stray file in a published one. README.md stays out. theme.json
goes second to last and _installed last, the order every install path uses, so a transfer
that dies leaves a folder the Orb does not list rather than half a theme.

.orb layout (tools/read-orb-bundle.py reads it, src/main.cpp's theorb.local page installs it):
    "ORBTHM01", u16 slug length, slug, u16 file count,
    then per file: u16 name length, name, u32 size, bytes          (all little-endian)
"""
import json, os, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import theme_overview as ov                       # noqa: E402  (the public list and the clock renderer)

# German lines for the update page; theme_overview's own lines are the README's English.
DE = {
    'techtobi': 'Der Chronometer: Messing und Orange, Tagesring, Unruh bei der 9; nachts der Sternenhimmel',
    'techtobi-blau': 'Dieselbe Uhr in Mitternachtsblau',
    'techtobi-petrol': 'Dieselbe Uhr in tiefem Petrol',
    'techtobi-weinrot': 'Dieselbe Uhr in Weinrot',
    'advent': 'Tannengrün und Schnee, Flugzeuge fliegen als Rentiere und Schlitten; nachts Heiligabend mit dem Schlitten über dem Dorf',
    'rustyiron': 'Rostige Werksuhr auf Riffelblech, alte Flugzeuge auf alter Karte; nachts brennt ein Feuer hinter den Zahnrädern',
    'funk-hell': 'Mattglas über weichem rotem Licht, im Stil von iOS; ab Sonnenuntergang Silberglas vor dem Nachthimmel',
    'sauerland': 'Schiefer, Fachwerk und die tausend Berge; ab Sonnenuntergang ein Nachtzifferblatt',
    'lueneburg': 'Backsteingotik, Salz und der Stintmarkt an der Ilmenau; ab Sonnenuntergang ein Nachtzifferblatt',
    'rheintal': 'Der Rhein, der Drachenfels und das Siebengebirge; ab Sonnenuntergang ein Nachtzifferblatt',
}
NAME_MAX = 47          # orb_link.cpp fname_ok: s_putName[48]


def tracked(slug):
    out = subprocess.run(['git', '-C', REPO, 'ls-files', '-z', 'themes/%s/' % slug],
                         check=True, capture_output=True).stdout.decode()
    names = [p.split('/', 2)[2] for p in out.split('\0') if p]
    if any('/' in n for n in names):
        raise SystemExit('%s: a theme is one flat folder, found %s' % (slug, [n for n in names if '/' in n]))
    return names


def pack(slug):
    names = [n for n in tracked(slug) if n != 'README.md']
    for must in ('theme.json', '_installed'):
        if must not in names:
            raise SystemExit('%s: %s is not in git, so the theme cannot be packed' % (slug, must))
    for n in names:
        if len(n) > NAME_MAX or n.startswith('.') or not all(c.isalnum() or c in '._-' for c in n):
            raise SystemExit('%s: the Orb would refuse the file name %r' % (slug, n))
    order = sorted(n for n in names if n not in ('theme.json', '_installed')) + ['theme.json', '_installed']
    s = slug.encode()
    out = [b'ORBTHM01', struct.pack('<H', len(s)), s, struct.pack('<H', len(order))]
    for n in order:
        data = open(os.path.join(REPO, 'themes', slug, n), 'rb').read()
        out += [struct.pack('<H', len(n)), n.encode(), struct.pack('<I', len(data)), data]
    return b''.join(out), len(order)


def main(dst):
    os.makedirs(dst, exist_ok=True)
    index = []
    for slug, title, line in ov.THEMES:
        name = json.load(open(os.path.join(REPO, 'themes', slug, 'theme.json'), encoding='utf-8'))['name']
        blob, count = pack(slug)
        # ASCII only: GitHub renames release assets with other characters (Lüneburg.orb would
        # not be found under the name themes.json gives the update page).
        fname = name.replace(' ', '-').translate(str.maketrans({'ä': 'ae', 'ö': 'oe', 'ü': 'ue', 'Ä': 'Ae', 'Ö': 'Oe', 'Ü': 'Ue', 'ß': 'ss'})) + '.orb'
        assert fname.isascii(), fname
        open(os.path.join(dst, fname), 'wb').write(blob)
        prev = ov.device(ov.clock(slug), 300)
        bg = ov.Image.new('RGBA', prev.size, (16, 20, 26, 255))     # the page's tile colour, #10141a
        bg.alpha_composite(prev)
        bg.convert('RGB').resize((prev.width // 3 * 2, prev.height // 3 * 2), ov.Image.LANCZOS) \
          .save(os.path.join(dst, slug + '.jpg'), quality=85, optimize=True)
        index.append({'slug': slug, 'name': name, 'line': DE.get(slug, line), 'file': fname,
                      'size': len(blob), 'files': count, 'preview': slug + '.jpg'})
        print('%-18s %-24s %3d files %6d KB' % (slug, fname, count, len(blob) // 1024))
    json.dump({'themes': index}, open(os.path.join(dst, 'themes.json'), 'w', encoding='utf-8'),
              ensure_ascii=False, indent=1)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main(sys.argv[1])
