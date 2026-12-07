"""Build the RustyIron theme into themes/rustyiron/, from nothing but this folder and the repo.

    python tools/theme_rustyiron/make.py            # everything (the clock takes a few minutes)
    python tools/theme_rustyiron/make.py fonts build # only the fonts, then the theme folder

Steps, in order (any subset by name):
    faces   download the four typefaces from google/fonts into fonts/ (not in git)
    clock   rost.py: tread-plate dial with gears, hands, still.png, rustyiron.gif
    tiles   tiles.py: frame 0 plus 31 tiles of the gear window (firmware 2.39.0 bgAnim)
    rest    rest.py: chart plates, rings, menu/settings plates, splash, forecast plate
    planes  planes.py: the five vintage aircraft class icons
    globe   globe.py: the antique globe for the Satellites and Earth pages
    fonts   the LVGL .bin fonts (tools/gen_lv_font.py)
    build   build_theme.py: assemble themes/rustyiron/ and its theme.json
    night   night.py: the night dial (fire behind the gears, 32 pictures) and the night hands,
            added to theme.json (firmware 2.44.1)

Renders go to out/, which git ignores. Needs numpy and Pillow (the PlatformIO Python has both).
"""
import os, subprocess, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(HERE, 'out')
FD = os.path.join(HERE, 'fonts')
PY = sys.executable

FACES = {   # SIL OFL 1.1, except Special Elite (Apache 2.0)
    'StardosStencil-Bold.ttf': 'ofl/stardosstencil/StardosStencil-Bold.ttf',
    'SpecialElite-Regular.ttf': 'apache/specialelite/SpecialElite-Regular.ttf',
    'BarlowCondensed-Bold.ttf': 'ofl/barlowcondensed/BarlowCondensed-Bold.ttf',
    'BarlowCondensed-SemiBold.ttf': 'ofl/barlowcondensed/BarlowCondensed-SemiBold.ttf',
}

TEXT = ''.join(chr(c) for c in range(32, 127)) + 'äöüÄÖÜß°—–·…×€'   # no arrow: the route reads "A – B"
ST, TY = 'StardosStencil-Bold.ttf', 'SpecialElite-Regular.ttf'
FONTS = [   # file, face, px, chars
    ('font_menu_current', ST, 38, TEXT),
    ('font_settings', TY, 22, TEXT),
    ('font_settings_sel', TY, 22, TEXT),      # the same face on the selected row
    ('font_radar1', ST, 23, TEXT),
    ('font_radar2', TY, 16, TEXT),
    ('font_radar3', TY, 19, TEXT),
    ('font_radar_loc', ST, 20, TEXT),
    ('font_weather1', ST, 20, TEXT),
    ('font_fc_loc', ST, 20, TEXT),            # Forecast page (firmware 2.39.0)
    ('font_fc_temp', ST, 120, '0123456789-–° '),
    ('font_fc_cond', TY, 23, TEXT),
    ('font_fc_day', ST, 16, TEXT),
    ('font_fc_cap', TY, 21, TEXT),
    ('font_pg_24b', ST, 24, TEXT),            # Satellites and MeshCore pages (firmware 2.39.0)
    ('font_pg_18', TY, 19, TEXT),
    ('font_pg_16b', ST, 17, TEXT),
    ('font_pg_14', TY, 15, TEXT),
    ('font_pg_12', TY, 13, TEXT),
]


def run(script, *args):
    subprocess.run([PY, os.path.join(HERE, script), *args], check=True, cwd=HERE)


def faces():
    os.makedirs(FD, exist_ok=True)
    for name, path in FACES.items():
        dst = os.path.join(FD, name)
        if not os.path.exists(dst):
            print('download', name)
            urllib.request.urlretrieve('https://github.com/google/fonts/raw/main/' + path, dst)


def fonts():
    d = os.path.join(OUT, 'fonts'); os.makedirs(d, exist_ok=True)
    gen = os.path.join(REPO, 'tools', 'gen_lv_font.py')
    for name, face, px, chars in FONTS:
        subprocess.run([PY, gen, os.path.join(FD, face), str(px), '-', 'x', chars,
                        os.path.join(d, name + '.bin')], check=True)


STEPS = {
    'faces': faces,
    'clock': lambda: run('rost.py'),
    'tiles': lambda: run('tiles.py'),
    'rest': lambda: run('rest.py'),
    'planes': lambda: run('planes.py', os.path.join(OUT, 'rest')),
    'globe': lambda: run('globe.py', os.path.join(REPO, 'assets', 'earth', 'day.jpg'), os.path.join(OUT, 'rest', 'globe.jpg')),
    'fonts': fonts,
    'build': lambda: run('build_theme.py'),
    'night': lambda: run('night.py'),
}

if __name__ == '__main__':
    want = sys.argv[1:] or list(STEPS)
    for k in want:
        if k not in STEPS: sys.exit('unknown step %s (one of %s)' % (k, ' '.join(STEPS)))
    if 'faces' not in want: faces()
    for k in STEPS:
        if k in want:
            print('==', k, flush=True); STEPS[k]()
