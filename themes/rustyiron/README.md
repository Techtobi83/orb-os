# RustyIron theme (folder: rustyiron)

By TechTobi. An old works clock: a rusty iron and copper bezel round a worn tread-plate dial,
military stencil numerals, a gear train turning in a window below the centre, lume-inlaid hands and a
small seconds dial at 12. The Flight Tracker sits on an aged aeronautical chart with vintage
propeller aircraft per size class; the Forecast page is blackened tread plate; Satellites and
MeshCore use a quiet chart paper with dark ink; Satellites and Earth turn an antique paper globe.

Needs firmware **2.39.0** or later:

- the gear window plays as 31 tiles over the plate (`bgAnim` `x`/`y`); older firmware shows the
  still plate;
- the Forecast, Satellites and MeshCore fonts (`font_fc_*.bin`, `font_pg_*.bin`) and the globe
  (`globe.jpg`, read from the card, not baked) are new in 2.39.0; older firmware shows Sora and
  the NASA globe instead.

At night (firmware **2.44.1**) a fire burns behind the gear train: embers at the bottom of the
window, flames rising with the gears, the three wheels dark against it, and its light falling
out onto the tread plate. The seconds dial is lit from behind and the bezel glows like iron out
of the fire. That is `clock_plate_n.png`, a night copy of every gear tile
(`clock_plate_01_n.png` to `_31_n.png`) and darker hands. 2.44.1 is needed because the theme
declares 106 files and older firmware reads at most 64 names: it drops the list, shows the day
dial at night and otherwise works as before.

## Where the files come from

Everything is drawn by [`tools/theme_rustyiron/`](../../tools/theme_rustyiron/): run
`python tools/theme_rustyiron/make.py` and it downloads the typefaces, renders the art and writes
this folder, byte for byte.

| Files | Source |
|---|---|
| `clock_plate.png`, `clock_plate_01..31.png`, `clock_hand_*.png`, `clock_shadow_*.png` | `rost.py` and `tiles.py`: the dial, the gear window's 31 tiles, the hands |
| `clock_plate_n.png`, `clock_plate_01..31_n.png`, `clock_hand_*_n.png` | `night.py`: the night dial, its 31 tiles, the night hands |
| `radar_plate.png`, `radar_rings.png`, `weather_plate.png`, `settings_plate.png`, `menu_plate.png`, `livecam_plate.png`, `forecast_plate.png`, `splash.png` | `rest.py` |
| `radar_blip_light/small/large/heavy/heli.png`, `radar_blip.png` | `planes.py`: a cabin monoplane, a 1940s fighter, a twin and a four-engine propeller airliner, an early bubble helicopter. No particular type is drawn |
| `globe.jpg` | `globe.py`, painted over the land and sea of `assets/earth/day.jpg` (NASA Blue Marble, public domain) |
| `font_*.bin` | `tools/gen_lv_font.py` from **Stardos Stencil** (SIL OFL 1.1) and **Special Elite** (Apache 2.0), both from [google/fonts](https://github.com/google/fonts) |
| clock numerals in the art | Stardos Stencil; the seconds dial in **Barlow Condensed** (SIL OFL 1.1) |
| `chime.pcm` | the Cold War 1983 theme, Zion Brock, CC0 1.0, as in the Tagesring |
| style JSONs | the Tagesring's, recoloured by `build_theme.py` |

The artwork itself is CC0 1.0, like the other themes here.

## Installing

Copy every file to `/themes/rustyiron/` on the card, `theme.json` and `_installed` last, then
choose "RustyIron" under Settings > Theme, or send `?orb theme rustyiron` over USB. The first
start after that takes a little longer while the 106 pictures and fonts are prepared. After
changing a picture, recompute `assetsHash` in `theme.json` (FNV-1a over the bytes of every file
in `assets`, in that order); `build_theme.py` does that.
