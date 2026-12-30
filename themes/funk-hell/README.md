# Apfelfunk theme (folder: funk-hell)

By TechTobi. An iOS-style glass theme in red, black and white: white frosted glass, black numerals and hands. Every screen is a wallpaper
of soft red light seen through frosted glass. The clock has Inter numerals, a minute track,
Apple-style hands (a thin neck, then a rounded bar), a red second hand, a radio-wave motif
above six and the date in a glass capsule. The Flight Tracker shows red aircraft on glass;
the Forecast page is dark glass, because the firmware draws its text light.

**At night** (from sunset, firmware 2.42.0; Settings and the Flight Tracker need 2.44.0) the
wallpaper becomes a night sky, deep blue with the red dimmed to crimson and a violet glow, and
the glass a cool silver, still light enough for the same black text: the firmware swaps
pictures at night, not colours. Until December 2026 this was two themes, Funk Hell and Funk
Dunkel; the dark one is gone and this is the light one, renamed. The folder keeps its old
name, so an IronOrb with Funk Hell installs Apfelfunk over it.

A special edition in the colours of a podcast; no wordmark or logo is drawn.

Needs firmware **2.40.0** or later for the date (`font_date.bin` and `dateDE.wdColor`):
older firmware writes it in Sora with a near-white weekday, which the light variant cannot show.

## Where the files come from

Everything is drawn by [`tools/theme_funk/make.py`](../../tools/theme_funk/make.py), which
writes the theme byte for byte.

| Files | Source |
|---|---|
| `*_plate.png`, `*_plate_n.png` (night), `radar_rings.png`, `splash.png`, `clock_hand_*.png`, `clock_shadow_*.png` | drawn by `make.py` |
| `font_*.bin` | **Inter** (SIL OFL 1.1, [google/fonts](https://github.com/google/fonts)), written by `tools/gen_lv_font.py` |
| `radar_blip.png`, `chime.pcm` | as in the Tagesring theme (Zion Brock, CC0 1.0); the aircraft are tinted red by `blipImageTint` |
| style JSONs | the Tagesring's, recoloured by `make.py` |

The artwork itself is CC0 1.0, like the other themes here.

## Installing

Copy every file to `/themes/funk-hell/` on the card, `theme.json` and `_installed` last, then
choose "Apfelfunk" under Settings > Theme, or send `?orb theme funk-hell` over USB.
