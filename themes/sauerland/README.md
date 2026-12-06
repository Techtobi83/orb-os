# Sauerland theme (folder: sauerland)

By TechTobi. Slate, Fachwerk and the thousand hills. The clock shows the hills at dawn inside a
ring of fish-scale slate, with the Astenturm on the Kahler Asten, autumn beeches among the
firs, a Fachwerk village and heather on the high moor. The hands are whitewashed beams with a
timber core. There is no second hand: the seconds are a glint gliding round the slate ring.

From sunset to sunrise the dial turns to night. Stars and a crescent moon come out, the windows
and the tower are lit, the tower's red light blinks, three roe deer stand at the edge of the
wood, and the glint turns from sunlight to moonlight. The Forecast and the app menu turn with
it. Sunrise and sunset come from the forecast; until there is one, night is 18:00 to 06:00.

The map screens are dark hiking maps with contour lines and a stream, and the aircraft are
white with a timber outline. Names are set in Alegreya SC, everything else in Alegreya Sans.

Needs firmware **2.42.0** or later for the night pictures (`*_n.png`) and the blinking light.
Older firmware shows the day version around the clock.

## Where the files come from

Everything is drawn by [`tools/theme_sauerland/make.py`](../../tools/theme_sauerland/make.py)
and [`art.py`](../../tools/theme_sauerland/art.py).

| Files | Source |
|---|---|
| `*.png` | drawn by `art.py` |
| `font_*.bin` | **Alegreya SC** and **Alegreya Sans** (Huerta Tipográfica, SIL OFL 1.1, [google/fonts](https://github.com/google/fonts)), written by `tools/gen_lv_font.py` |
| `chime.pcm` | as in the Tagesring theme (Zion Brock, CC0 1.0) |
| style JSONs | the Tagesring's, recoloured by `make.py` |

The artwork itself is CC0 1.0, like the other themes here.

## Trying the night by day

Over USB, `?orb nightart on` holds the night pictures, `?orb nightart off` holds the day and
`?orb nightart auto` follows the sun again. Nothing is saved, so a restart also goes back to auto.

## Installing

Copy every file to `/themes/sauerland/` on the card, `theme.json` and `_installed` last, then
choose "Sauerland" under Settings > Theme, or send `?orb theme sauerland` over USB.
