# Tagesring Weinrot (folder: techtobi-weinrot)

By TechTobi. The Tagesring theme (`themes/techtobi`) with wine red, where the original is
amber and copper: the same dial, hands, fonts and chime, recoloured. Whites and greys are left as they
are; the red accents (the second hand's tip, the balance's pinion) turn gold, because red
would vanish into the dial.

At night it wears the Tagesring's Himmelsuhr (see [`themes/techtobi`](../techtobi/README.md)),
through the same recolouring: the lume stays green-white, the dimmed metal keeps this colour.

Needs firmware 2.37.1 or later for the parts the firmware draws by itself to follow it: the
clock's day ring, its sunrise and sunset times, the sun marker and the date digit
(`clock_style.json`: `"dayRingColor"`, `"dateDE": { "color" }`), and the MeshCore and
Satellites pages and the podcast notice (`settings_style.json`: `"pageAccent"`, `"pageInk"`,
`"pageMuted"`). Older firmware ignores these keys and draws those parts in amber.

## Where the files come from

Everything is generated from `themes/techtobi` by

    python tools/theme_recolor.py themes/techtobi themes/techtobi-weinrot "Tagesring Weinrot" weinrot

which maps every warm tone (about 13-70 degrees of hue) into a band of wine red (about 348-358 degrees, saturation times 0.88 and
brightness times 0.70 in proportion to each tone's saturation, so warm whites stay white,
and the red accents to gold, 42 degrees), in the pictures and in every colour of
the `*_style.json` files, and writes a fresh `assetsHash`. Change the orange theme first and
run the script again rather than editing these files by hand. Sources and licences are the
orange theme's, see `themes/techtobi/README.md`.

## Installing

Copy every file to `/themes/techtobi-weinrot/` on the card, `theme.json` and `_installed` last:
the firmware lists a theme only once `_installed` exists. Then choose it under
Settings > Theme, or send `?orb theme techtobi-weinrot` over USB.
