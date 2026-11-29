# Adventsring theme (folder: advent)

By TechTobi. The Tagesring chronometer (`themes/techtobi/`) dressed for Christmas: a fir-green
dial with a fine snowfall and a few snowflakes, a gold star at 12 between two baubles, a snowflake
swinging in the window at 9, a holly sprig above 6, a Christmas-red second hand, baubles along the
top of the menus, and the IRON ORBIT splash over "FROHE WEIHNACHTEN". On the Flight Tracker the
aircraft fly as reindeer, wide-bodies as Santa's sleigh and helicopters as Rudolph.

Needs firmware 2.35.0 or later for the reindeer (`blipClassImages`, `blipMirrorWest` in
`radar_style.json`); older firmware shows the size-class shapes instead.

## Where the files come from

| Files | Source |
|---|---|
| `clock_*.png`, `splash.png`, `*_plate.png`, `radar_rings.png` | drawn by `tools/theme_advent.py`, which uses the Tagesring's own drawing code in `tools/theme_techtobi.py` |
| `radar_blip_light/small/large.png` (reindeer), `radar_blip_heavy.png` (sleigh), `radar_blip_heli.png` (Rudolph) | drawn by `tools/theme_advent.py`, side view facing east; the firmware mirrors them for a westward track |
| everything else (style JSONs, fonts, `chime.pcm`, `radar_blip.png`) | as in the Tagesring theme, see its README |

`radar_style.json` differs from the Tagesring's in four keys: `blipClassImages` and
`blipMirrorWest` on, `blipImageTint` off (the pictures carry their own colours) and `selStyle` 0
(a ring round the selected aircraft rather than recolouring it). `clock_style.json` differs in the
snowflake's pivot (36, 36).

## Installing

Copy every file to `/themes/advent/` on the card, `theme.json` and `_installed` last, then choose
"Adventsring" under Settings > Theme, or send `?orb theme advent` over USB. After changing a
picture, recompute `assetsHash` in `theme.json` (FNV-1a over each asset's bytes and name).
