# Tagesring Blau (folder: techtobi-blau)

By TechTobi. The Tagesring theme (`themes/techtobi`) with blue where the original is amber
and copper: the same dial, hands, fonts and chime, recoloured. Whites, greys and the red
accents (the second hand's tip, the balance's pinion) are left as they are, as on a
blue-dialled watch.

Needs firmware 2.37.0 or later for the clock's day ring, its sunrise and sunset times, the
sun marker and the date digit to be blue (`clock_style.json`: `"dayRingColor"`,
`"dateDE": { "color" }`). Older firmware ignores both keys and draws those parts in amber.

## Where the files come from

Everything is generated from `themes/techtobi` by

    python tools/theme_recolor.py themes/techtobi themes/techtobi-blau "Tagesring Blau" blue

which maps every warm tone (about 13-70 degrees of hue) into a band of blue (about
198-233 degrees), keeping saturation and brightness, in the pictures and in every colour of
the `*_style.json` files, and writes a fresh `assetsHash`. Change the orange theme first and
run the script again rather than editing these files by hand. Sources and licences are the
orange theme's, see `themes/techtobi/README.md`.

## Installing

Copy every file to `/themes/techtobi-blau/` on the card, `theme.json` and `_installed` last:
the firmware lists a theme only once `_installed` exists. Then choose it under
Settings > Theme, or send `?orb theme techtobi-blau` over USB.
