# Rheintal theme (folder: rheintal)

By TechTobi. The Rhine, the Drachenfels and the Siebengebirge. The clock looks from the left
bank across the river: the Drachenfels with its castle ruin, the quarried cliff and the vines on
its slope, Schloss Drachenburg below it, the Petersberg with its hotel, the Ölberg blue behind,
Königswinter along the bank, a white excursion boat and a barge on the Rhine. Round it runs a
ring of Drachenfels trachyte, the pale stone Cologne cathedral was built from, flecked with its
white sanidine crystals; at every hour a block of Siebengebirge basalt carries a gold stud.

The hands are Rhine gold with a dragon's-tail tip. There is no second hand: the seconds are a
gleam of Rheingold gliding round the ring. The date stands on a Rhine kilometre board, white
with black figures, as they stand along the bank.

From sunset to sunrise the dial turns to night. Stars and a crescent moon come out, the
Drachenburg and the ruin are floodlit, the windows, lamps and boats are lit, and their light
lies in long broken streaks on the river. The green fairway buoy blinks. The glint turns from
gold to moonlight. The Forecast and the app menu turn with it. Sunrise and sunset come from
the forecast; until there is one, night is 18:00 to 06:00.

The map screens are dark valley maps: the Rhine running north, the Sieg coming in from the
east, the contours of the Siebengebirge crowded together to the south-east. The aircraft are
Rhine gold. The app menu writes the app's name on a kilometre board. Names and the big figures
are set in Playfair Display, everything else in Source Sans 3. The Earth and Satellites pages
turn the globe into an old river pilot's chart.

Needs firmware **2.42.0** or later for the night pictures (`*_n.png`) and the blinking buoy.
Older firmware shows the day version around the clock.

## Where the files come from

Everything is drawn by [`tools/theme_rheintal/make.py`](../../tools/theme_rheintal/make.py),
[`art.py`](../../tools/theme_rheintal/art.py) and [`scene.py`](../../tools/theme_rheintal/scene.py).

| Files | Source |
|---|---|
| `*.png`, `globe.jpg` | drawn by `art.py` and `scene.py` |
| `font_*.bin` | **Playfair Display** (Claus Eggers Sørensen) and **Source Sans 3** (Adobe), SIL OFL 1.1, [google/fonts](https://github.com/google/fonts), written by `tools/gen_lv_font.py` |
| `chime.pcm` | as in the Tagesring theme (Zion Brock, CC0 1.0) |
| style JSONs | the Tagesring's, recoloured by `make.py` |

The artwork itself is CC0 1.0, like the other themes here.

## Trying the night by day

Over USB, `?orb nightart on` holds the night pictures, `?orb nightart off` holds the day and
`?orb nightart auto` follows the sun again. Nothing is saved, so a restart also goes back to auto.

## Installing

Copy every file to `/themes/rheintal/` on the card, `theme.json` and `_installed` last, then
choose "Rheintal" under Settings > Theme, or send `?orb theme rheintal` over USB.
