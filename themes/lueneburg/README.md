# Lüneburg theme (folder: lueneburg)

By TechTobi. Brick Gothic, salt and the old harbour. The clock shows the Stintmarkt at dusk:
stepped brick gables along the Ilmenau quay, St. Johannis with its green copper spire, and the
Old Crane of 1797 with its jib over the water, all mirrored in the river. Round it runs a ring
of red brick with glazed dark-green bricks at the hours and grains of salt between them. The
hands are salt-white with a Gothic trefoil. There is no second hand: the seconds are a glint
gliding round the brick ring. The date sits on a small glazed tablet.

From sunset to sunrise the dial turns to night. Stars and a crescent moon come out, the windows
and the quay lamps are lit, their light is mirrored in the Ilmenau, and the glint turns from
sunlight to moonlight. The Forecast and the app menu turn with it. Sunrise and sunset come from
the forecast; until there is one, night is 18:00 to 06:00.

The map screens are dark maps of the Lüneburg Heath with contour lines, the Ilmenau and a haze
of flowering heather, and the aircraft are salt-white. Names are set in Grenze Gotisch,
everything else in Grenze. The Earth and Satellites pages turn the globe into an old Hanseatic
sea chart.

Needs firmware **2.42.0** or later for the night pictures (`*_n.png`). Older firmware shows the
day version around the clock.

## Where the files come from

Everything is drawn by [`tools/theme_lueneburg/make.py`](../../tools/theme_lueneburg/make.py),
[`art.py`](../../tools/theme_lueneburg/art.py) and [`scene.py`](../../tools/theme_lueneburg/scene.py).

| Files | Source |
|---|---|
| `*.png`, `globe.jpg` | drawn by `art.py` and `scene.py` |
| `font_*.bin` | **Grenze Gotisch** and **Grenze** (Omnibus-Type, SIL OFL 1.1, [google/fonts](https://github.com/google/fonts)), written by `tools/gen_lv_font.py` |
| `chime.pcm` | as in the Tagesring theme (Zion Brock, CC0 1.0) |
| style JSONs | the Tagesring's, recoloured by `make.py` |

The artwork itself is CC0 1.0, like the other themes here.

## Trying the night by day

Over USB, `?orb nightart on` holds the night pictures, `?orb nightart off` holds the day and
`?orb nightart auto` follows the sun again. Nothing is saved, so a restart also goes back to auto.

## Installing

Copy every file to `/themes/lueneburg/` on the card, `theme.json` and `_installed` last, then
choose "Lüneburg" under Settings > Theme, or send `?orb theme lueneburg` over USB.
