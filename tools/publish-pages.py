"""Put a release's firmware on the install page (GitHub Pages, branch gh-pages).

    python tools/publish-pages.py 2.38.0 <dir with orb-os-2.38.0-full.bin and -full-dio.bin> [<pages worktree>]

The page is tools/pages/index.html, an ESP Web Tools install button: Chrome or Edge flashes
the Orb over USB from the browser. The Orb's Settings > Check for update and its web page
point here (config.h ORB_UPDATE_PAGE).

THE MERGED IMAGE IS NOT FLASHED WHOLE. orb-os-x-full.bin runs from 0x0 to the end of the app,
and merge_bin fills the gap between the partition table and boot_app0 with 0xFF, which is
where NVS lives (0x9000-0xE000): flashing it whole wipes the WiFi credentials and every
setting. So it is cut into the four pieces it was merged from, and only those are written:

    0x0000  bootloader (as merged, so its QIO or DIO header is the release's)
    0x8000  partition table
    0xE000  boot_app0
    0x10000 the app

The theme art partition (0x650000) and NVS are never touched, and ESP Web Tools erases only
what it writes when new_install_prompt_erase is false.

Run it after the release is built (src/secrets.h moved aside, see the release recipe) and
the binaries checked. It commits to the worktree's gh-pages branch and pushes it.
"""
import json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
PARTS = [(0x0, 0x8000, 'bootloader.bin'), (0x8000, 0x9000, 'partitions.bin'),
         (0xE000, 0x10000, 'boot_app0.bin'), (0x10000, None, 'app.bin')]


def split(full, out_dir):
    data = open(full, 'rb').read()
    assert data[:1] == b'\xe9' and data[0x10000:0x10001] == b'\xe9', 'not a merged Orb image: ' + full
    os.makedirs(out_dir, exist_ok=True)
    for start, end, name in PARTS:
        piece = data[start:end] if end else data[start:]
        open(os.path.join(out_dir, name), 'wb').write(piece)
    return [(start, name) for start, _, name in PARTS]


def manifest(version, folder, parts):
    return {
        'name': 'The Orb OS',
        'version': version,
        'new_install_prompt_erase': False,      # never offer to wipe: NVS holds WiFi and settings
        'new_install_improv_wait_time': 0,      # the Orb does not speak Improv
        'builds': [{'chipFamily': 'ESP32-S3',
                    'parts': [{'path': folder + '/' + name, 'offset': start} for start, name in parts]}],
    }


def git(wt, *args):
    return subprocess.run(['git', '-C', wt] + list(args), check=True, capture_output=True, text=True).stdout


def main(version, rel_dir, wt=None):
    wt = wt or os.path.join(os.path.dirname(os.path.dirname(HERE)), 'orb-os-pages')
    for name in os.listdir(wt):                       # the site is rebuilt whole, only this version kept
        if name in ('.git',): continue
        p = os.path.join(wt, name)
        shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)
    for flavour, suffix, mname in (('qio', '', 'manifest.json'), ('dio', '-dio', 'manifest-dio.json')):
        folder = 'firmware/%s%s' % (version, suffix)
        parts = split(os.path.join(rel_dir, 'orb-os-%s-full%s.bin' % (version, suffix)), os.path.join(wt, folder))
        json.dump(manifest(version, folder, parts), open(os.path.join(wt, mname), 'w'), indent=2)
    page = open(os.path.join(HERE, 'pages', 'index.html'), encoding='utf-8').read().replace('{{VERSION}}', version)
    open(os.path.join(wt, 'index.html'), 'w', encoding='utf-8', newline='\n').write(page)
    open(os.path.join(wt, '.nojekyll'), 'w').close()
    git(wt, 'add', '-A')
    git(wt, 'commit', '-m', 'Install page: The Orb OS %s' % version)
    git(wt, 'push', 'origin', 'gh-pages')
    print('published', version, 'to', wt)


if __name__ == '__main__':
    main(*sys.argv[1:4])
