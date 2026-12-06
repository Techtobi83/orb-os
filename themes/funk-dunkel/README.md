# Funk Dunkel theme (folder: funk-dunkel)

By TechTobi. An iOS-style glass theme in red, black and white, the dark variant: smoked glass, white numerals and hands with a dark groove. Every screen is a wallpaper
of soft red light seen through frosted glass. The clock has Inter numerals, a minute track,
Apple-style hands (a thin neck, then a rounded bar), a red second hand, a radio-wave motif
above six and the date in a glass capsule. The Flight Tracker shows red aircraft on glass;
the Forecast page is dark glass in both variants, because the firmware draws its text light.
Its twin is **Funk Hell** ([`themes/funk-hell/`](../funk-hell/)).

A special edition in the colours of a podcast; no wordmark or logo is drawn.

Needs firmware **2.40.0** or later for the date (`font_date.bin` and `dateDE.wdColor`):
older firmware writes it in Sora with a near-white weekday, which the light variant cannot show.

## Where the files come from

Everything is drawn by [`tools/theme_funk/make.py`](../../tools/theme_funk/make.py), which
writes both variants byte for byte.

| Files | Source |
|---|---|
| `*_plate.png`, `radar_rings.png`, `splash.png`, `clock_hand_*.png`, `clock_shadow_*.png` | drawn by `make.py` |
| `font_*.bin` | **Inter** (SIL OFL 1.1, [google/fonts](https://github.com/google/fonts)), written by `tools/gen_lv_font.py` |
| `radar_blip.png`, `chime.pcm` | as in the Tagesring theme (Zion Brock, CC0 1.0); the aircraft are tinted red by `blipImageTint` |
| style JSONs | the Tagesring's, recoloured by `make.py` |

The artwork itself is CC0 1.0, like the other themes here.

## Installing

Copy every file to `/themes/funk-dunkel/` on the card, `theme.json` and `_installed` last, then
choose "Funk Dunkel" under Settings > Theme, or send `?orb theme funk-dunkel` over USB.
