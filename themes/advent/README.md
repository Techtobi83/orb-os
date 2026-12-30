# Adventsring theme (folder: advent)

By TechTobi. The Tagesring chronometer (`themes/techtobi/`) dressed for Christmas: a fir-green
dial with a fine snowfall and a few snowflakes, a gold star at 12 between two baubles, a snowflake
swinging in the window at 9, a holly sprig above 6, a Christmas-red second hand, baubles along the
top of the menus, and the IRON ORBIT splash over "FROHE WEIHNACHTEN". On the Flight Tracker the
aircraft fly as reindeer, wide-bodies as Santa's sleigh and helicopters as Rudolph. On the Forecast
page a reindeer leaps past the sun and Santa's sleigh crosses the moon.

**At night** (firmware 2.44.0) it is Christmas Eve: the dial opens onto the starry northern sky,
Santa's sleigh with Rudolph and four reindeer climbs across it trailing gold stardust, and below
lies a snowed-in village with a church, firs, smoke from the chimneys and lit windows. The gold
star at 12 glows, the indices and hands carry lume, the snowflake still swings. The day ring's
amber is dimmed at night (`clock_style.json` `"dayRingNightOpa": 90`), so it does not outshine
the scene. Drawn by [`tools/theme_tagesring_night.py`](../../tools/theme_tagesring_night.py).

Needs firmware 2.35.0 or later for the reindeer (`blipClassImages`, `blipMirrorWest` in
`radar_style.json`); older firmware shows the size-class shapes instead. The Forecast page's
pictures need 2.35.1; older firmware shows the plain page.

## Where the files come from

| Files | Source |
|---|---|
| `clock_*.png`, `splash.png`, `*_plate.png`, `radar_rings.png`, `forecast_sun.png`, `forecast_moon.png` | drawn by `tools/theme_advent.py`, which uses the Tagesring's own drawing code in `tools/theme_techtobi.py` |
| `radar_blip_light/small/large.png` (reindeer), `radar_blip_heavy.png` (sleigh), `radar_blip_heli.png` (Rudolph) | drawn by `tools/theme_advent.py`, side view facing east; the firmware mirrors them for a westward track |
| everything else (style JSONs, fonts, `chime.pcm`, `radar_blip.png`) | as in the Tagesring theme, see its README |

`radar_style.json` differs from the Tagesring's in four keys: `blipClassImages` and
`blipMirrorWest` on, `blipImageTint` off (the pictures carry their own colours) and `selStyle` 0
(a ring round the selected aircraft rather than recolouring it). `clock_style.json` differs in the
snowflake's pivot (36, 36).

## Installing

Copy every file to `/themes/advent/` on the card, `theme.json` and `_installed` last, then choose
"Adventsring" under Settings > Theme, or send `?orb theme advent` over USB. After changing a
picture, recompute `assetsHash` in `theme.json` (FNV-1a over the bytes of every file in `assets`, in
that order). The IronOrb re-prepares the art when the number changes.
