"""Put a release's firmware on the install page (GitHub Pages, branch gh-pages).

    python tools/publish-pages.py 2.38.0 <dir with orb-os-2.38.0-full-dio.bin> [<pages worktree>]

The page is tools/pages/index.html: an own small flasher on esptool-js (vendored in
tools/pages/vendor), so Chrome or Edge writes the Orb over USB. The Orb's Settings > Check for
update and its web page point here (config.h ORB_UPDATE_PAGE).

Two things it must never do, both learned on the owner's Orb on 2026-12-05 with ESP Web Tools:

ERASE. ESP Web Tools wipes the whole chip on every install of a device that does not speak
Improv, which the Orb does not, and the Orb lost WiFi, every setting and its theme art. This
page writes only the four pieces below with eraseAll false; esptool erases just the sectors
each piece occupies. The merged image is not written whole either: merge_bin fills the gap
between the partition table and boot_app0 with 0xFF, which is NVS (0x9000-0xE000).

    0x0000  bootloader
    0x8000  partition table
    0xE000  boot_app0
    0x10000 the app

BOOT A QIO HEADER. The release's full.bin has its bootloader header set to QIO by the release
recipe, and the owner's own board boot-loops on that (ets_loader.c 78, as guinness71's did).
PlatformIO's own bootloader carries DIO and the bootloader switches the flash to QIO itself,
so the pieces are always cut from the -full-dio.bin.

THEMES. The page's second card installs designs over the same cable (tools/pages/orb-link.js):
themes/ holds every public theme as an .orb with a preview and themes.json, made by
tools/make-orb-bundles.py from what git tracks in themes/, the same files the release carries.

ROADS. roads/ holds the world's main roads (tools/gen_world_roads.py). Every Orb fetches the packets
around its location from there (src/road_maps.cpp), so v1/ has to stay as long as such firmware runs.

Every piece is listed in firmware.json with its size and MD5. The page checks both after
downloading and esptool-js checks the MD5 the chip computes after writing.

Run it after the release is built (src/secrets.h moved aside, see the release recipe) and the
binaries checked. It commits to the worktree's gh-pages branch and pushes it.
"""
import hashlib, importlib.util, json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
PARTS = [(0x0, 0x8000, 'bootloader.bin'), (0x8000, 0x9000, 'partitions.bin'),
         (0xE000, 0x10000, 'boot_app0.bin'), (0x10000, None, 'app.bin')]


def split(full, out_dir):
    data = open(full, 'rb').read()
    assert data[:1] == b'\xe9' and data[0x10000:0x10001] == b'\xe9', 'not a merged Orb image: ' + full
    assert data[2] == 0x02, 'bootloader header is not DIO (byte 2 = %#x): use the -full-dio.bin' % data[2]
    os.makedirs(out_dir, exist_ok=True)
    out = []
    for start, end, name in PARTS:
        piece = data[start:end] if end else data[start:]
        open(os.path.join(out_dir, name), 'wb').write(piece)
        out.append((start, name, piece))
    return out


def git(wt, *args):
    return subprocess.run(['git', '-C', wt] + list(args), check=True, capture_output=True, text=True).stdout


def main(version, rel_dir, wt=None):
    wt = wt or os.path.join(os.path.dirname(os.path.dirname(HERE)), 'orb-os-pages')
    for name in os.listdir(wt):                       # the site is rebuilt whole, only this version kept
        if name == '.git': continue
        p = os.path.join(wt, name)
        shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)
    folder = 'firmware/' + version
    pieces = split(os.path.join(rel_dir, 'orb-os-%s-full-dio.bin' % version), os.path.join(wt, folder))
    man = {'version': version, 'parts': [{'path': '%s/%s' % (folder, name), 'offset': start, 'size': len(piece),
                                          'md5': hashlib.md5(piece).hexdigest()} for start, name, piece in pieces]}
    json.dump(man, open(os.path.join(wt, 'firmware.json'), 'w'), indent=2)
    page = open(os.path.join(HERE, 'pages', 'index.html'), encoding='utf-8').read().replace('{{VERSION}}', version)
    open(os.path.join(wt, 'index.html'), 'w', encoding='utf-8', newline='\n').write(page)
    for js in ('md5.js', 'orb-link.js'):
        shutil.copyfile(os.path.join(HERE, 'pages', js), os.path.join(wt, js))
    spec = importlib.util.spec_from_file_location('bundles', os.path.join(HERE, 'make-orb-bundles.py'))
    bundles = importlib.util.module_from_spec(spec); spec.loader.exec_module(bundles)
    bundles.main(os.path.join(wt, 'themes'))
    shutil.copytree(os.path.join(HERE, 'pages', 'vendor'), os.path.join(wt, 'vendor'))
    shutil.copytree(os.path.join(HERE, 'pages', 'roads'), os.path.join(wt, 'roads'))     # the world's roads: the Orbs fetch these
    open(os.path.join(wt, '.nojekyll'), 'w').close()
    if '--no-push' in sys.argv:
        print('built', version, 'in', wt, '(not committed)'); return
    git(wt, 'add', '-A')
    git(wt, 'commit', '-m', 'Install page: IronOrb %s' % version)
    git(wt, 'push', 'origin', 'gh-pages')
    print('published', version, 'to', wt)


if __name__ == '__main__':
    main(*[a for a in sys.argv[1:] if not a.startswith('--')][:3])
