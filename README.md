# The Orb OS

<p align="center">
  <a href="https://zionbrock.com/orb"><img src="https://img.shields.io/badge/The%20Orb-zionbrock.com%2Forb-B5713E" alt="The Orb"></a>
  <img src="https://img.shields.io/badge/board-ESP32--S3%20round%20AMOLED-E7352C?logo=espressif&logoColor=white" alt="Board: ESP32-S3 round AMOLED">
  <a href="LICENSE"><img src="https://img.shields.io/badge/code-MIT-2088FF" alt="License: MIT"></a>
</p>

Firmware for **The Orb**, a round-AMOLED desk instrument: a clock, a live flight tracker
and a news screen, all dressed by SD-card themes designed in Orb Studio.

The name stands for Occasionally Relevant Ball: open firmware, open themes, occasionally
relevant.


<!-- The photographs, the GIF and the four skin screenshots that used to sit here are
     Quique Tortosa's, of HIS device, showing HIS product: an ADS-B radar with four fixed
     skins. They are still in docs/img because this is a fork and deleting a photograph
     proves nothing, but they are no longer displayed, because they are not this. When
     there are photographs of an Orb wearing a theme somebody designed, they go here. -->

## This fork

This is TechTobi's fork of Zion Brock's Orb firmware
([Ziplock78/orb-firmware](https://github.com/Ziplock78/orb-firmware)), branched from
**2.16.36**. Everything below "What it does" describes the Orb as Zion built it; this list
is what the fork adds or changes on top. Each item is its own commit, so any of them can be
taken or left on its own.

<p align="center">
  <img src="docs/img/fork-clock.jpg" width="270" alt="The Orb on its Iron Orbit stand, showing the Tagesring clock: a chronometer dial with an amber 24-hour day ring, sunrise and sunset times, a balance wheel window and a weekday date window">
  <img src="docs/img/fork-satellites.jpg" width="270" alt="The Satellites app in German: James Webb over the night side of the globe with an amber graticule and the reticle at the centre, a thin blue atmosphere, the home town Balve marked, and below it 1.40 million km, light 4.7 s, above the horizon at 12 degrees west">
  <img src="docs/img/fork-meshcore.jpg" width="270" alt="The MeshCore page in German: the repeater DE-NW-MK-Balve1 at the centre of a road map with 10 and 20 km rings, amber links with light running along them to its neighbour repeaters, and below it 2,424 relayed in 24 hours and 236 in the last hour">
</p>

<p align="center">
  <img src="docs/img/fork-flight.jpg" width="203" alt="The flight tracker in the Tagesring theme: amber aircraft, sweep and range rings over the road map inside the frame, with a card for a Boeing 737 at 1225 ft">
  <img src="docs/img/fork-forecast.jpg" width="203" alt="The forecast dial: 20 degrees and overcast, a day ring with sunrise and sunset, and tomorrow's high, low and rain chance, in German">
  <img src="docs/img/fork-weather.jpg" width="203" alt="An early version of the returning weather radar: precipitation around the home town under the sweep">
  <img src="docs/img/fork-earth.jpg" width="203" alt="The Earth app: the globe from space over Europe and Africa in daylight, with a thin blue atmosphere at the edge of the round display">
</p>

### 🎨 The themes

Eight themes made for this fork, each a folder under [`themes/`](themes/) and each drawn by a
script in [`tools/`](tools/), so any of them can be rebuilt or changed.

<p align="center"><img src="docs/img/themes-overview.jpg" width="820" alt="Overview of the eight themes, three screens each (clock, flight radar, splash): Tagesring in orange, Tagesring Blau, Tagesring Petrol and Tagesring Weinrot, the green Adventsring with reindeer on the radar, RustyIron with a rusty clock on tread plate, vintage aircraft on an old chart and a riveted RUSTY IRON sign, and Funk Hell and Funk Dunkel, a frosted-glass clock over soft red light with red aircraft and a radio-wave splash"></p>
<p align="center"><sub>Rendered from each theme's own art and style files by <code>tools/theme_overview.py</code>; the bezel, the time and the aircraft positions are staged.</sub></p>

### 📻 New: Funk Hell and Funk Dunkel

A special edition in the style of iOS: frosted glass over soft red light, Inter numerals,
Apple-style hands, a red second hand, a radio-wave motif and the date in a glass capsule. Light
and dark, as two themes: [`themes/funk-hell/`](themes/funk-hell/) and
[`themes/funk-dunkel/`](themes/funk-dunkel/), both drawn by
[`tools/theme_funk/make.py`](tools/theme_funk/make.py). They need firmware 2.40.0 for the date.
Copy a folder to `/themes/` on the card and choose it under Settings → Theme.

### ⚙️ New: RustyIron

An old works clock: a rusty iron and copper bezel round a worn tread-plate dial, stencil
numerals, a gear train turning in a window below the centre, and a small seconds dial. The
Flight Tracker shows vintage propeller aircraft per size class on an aged aeronautical chart;
the Forecast page is blackened iron; Satellites and the Earth page turn an antique paper globe.
The theme is in [`themes/rustyiron/`](themes/rustyiron/) and drawn by
[`tools/theme_rustyiron/`](tools/theme_rustyiron/). It needs firmware 2.39.0: the gear window,
the page fonts and the globe are new there. Copy the folder to `/themes/` on the card and
choose it under Settings → Theme.

### 🔵 New: Tagesring Blau

<p align="center"><img src="docs/img/tagesring-blau.jpg" width="720" alt="Tagesring Blau: clock, flight tracker, menu and start screen in blue"></p>

The Tagesring chronometer in blue, red accents kept. Install `Tagesring-Blau.orb` from the [latest release](https://github.com/Techtobi83/orb-os/releases/latest) on the Orb's own page, or unzip `theme-tagesring-blau.zip` onto the card (`/themes/techtobi-blau/`). The day ring, the date, MeshCore, Satellites and the podcast notice follow it from 2.37.1. It is generated from the orange theme by `tools/theme_recolor.py`.

The same script makes two more: **Tagesring Petrol** ([`themes/techtobi-petrol/`](themes/techtobi-petrol/)) and **Tagesring Weinrot** ([`themes/techtobi-weinrot/`](themes/techtobi-weinrot/)), wine red with gold accents. Copy the folder to `/themes/` on the card and choose it under Settings → Theme.

### 🎄 New: Adventsring, a Christmas theme

The Tagesring dressed for Christmas: a fir-green dial with snowfall, reindeer and Santa's sleigh
as aircraft on the Flight Tracker, and a reindeer leaping past the sun on the Forecast page.
The theme is in [`themes/advent/`](themes/advent/) and as `theme-adventsring.zip` in the
[releases](https://github.com/Techtobi83/orb-os/releases); the Forecast art needs 2.35.1.

<p align="center">
  <img src="docs/img/advent-clock.jpg" width="203" alt="Adventsring clock: a fir-green chronometer dial with snowfall, a gold star at 12, a snowflake swinging in the window and a red second hand">
  <img src="docs/img/advent-flight.jpg" width="203" alt="Adventsring flight tracker: aircraft drawn as reindeer, Santa's sleigh and Rudolph over the map">
  <img src="docs/img/advent-classes.jpg" width="203" alt="Who is flying: reindeer for light to narrow-body aircraft, Santa's sleigh for wide-bodies, Rudolph for helicopters">
  <img src="docs/img/advent-forecast.jpg" width="203" alt="Adventsring forecast: 2 degrees and sunny in Berlin, a reindeer leaping past the temperature in a golden glow, holly at the bottom">
</p>
<p align="center"><sub>Rendered from the theme's artwork; the bezel and the values on screen are staged.</sub></p>

**New and returning apps**
- **Livestream**: a network camera full screen (MJPEG stream or JPEG snapshot URL), the URL set on the Orb itself; Settings → Livestream → Show app takes it out of the menu without forgetting the URL.
- **Forecast** ("Vorhersage"): the weather forecast as a 24-hour dial.
- **Earth** ("Erde"): the globe from space over your home, NASA day and night imagery, the real sun with a soft twilight band and city lights. Turn the knob to spin it; it glides home after 5 s. The current time sits small in the lower fifth, and your home is marked with a dot and its name. The pictures are built into the firmware since 2.40.1; a `day.jpg` and `night.jpg` in `/earth/` on the SD card take their place.
- **Satellites** ("Satelliten"): the ISS, Tiangong, Hubble and the James Webb telescope over the same NASA globe, which follows the satellite with it in a reticle at the centre. Its next 90 minutes are drawn ahead in amber, the last 40 dashed behind, with the circle of ground that can see it now and your home by name. Below: height and speed, and the next pass over home with the time, how high it climbs, from where to where, and whether you can see it (lit by the sun while your sky is dark). Turn the knob to step through the four. Orbits come from [CelesTrak](https://celestrak.org) once a day and are computed on the Orb (SGP4); Webb circles the L2 point 1.5 million km out, so it comes from a JPL Horizons table built into the firmware instead and shows its distance, light time and when it rises. Settings → Satellites → Show app hides it and stops the download. Uses the Earth app's pictures. The idea came from the Orb Discord, found by **@DigiDigs**.
- **MeshCore**: your MeshCore repeater at the centre and its neighbour repeaters around it by bearing and distance, over the weather map's roads (40 km to the rim). Two-way links are solid and one-way links dashed, thicker with more traffic, and light runs along each link as often as each side hears the other. Below: packets relayed in the last 24 hours and the last hour, and when it was last heard. Turn the knob to step from neighbour to neighbour and see that link's distance, direction and how often each side hears the other; after 6 s the overview returns. The figures come from [CoreScope Mesh Rheinland](https://corescope.meshrheinland.de), whose observer stations hear repeaters on their own, so yours needs no registration. Choose the node at `http://theorb.local/meshcore` (pasting the CoreScope link to it works too). Settings → MeshCore → Show app hides it and stops the requests, which run every 12 hours, at most 5 a day, and only while the page is open.
- **Podcast notice** ("Podcast-Hinweis", 2.36): when a chosen podcast publishes a new episode, the Orb puts up the podcast's picture, the episode's title, date and length and an OK button, over whatever app is showing, with a sound when sound is on and night mode is not. It stays until you press the knob or tap it, and does not come back for that episode, a restart included. Set the feed (RSS) at `http://theorb.local/podcast`, which also shows the newest episode and can put it up again as a test; Settings → Podcast notice switches it on and off. The Orb reads only the newest episode, every 4 hours, and stops at the first `</item>`, so a 2 MB feed costs about 7 KB; the picture is fetched once, scaled to 200 px and kept on the SD card.

  <p align="center"><img src="docs/img/podcast-preview.jpg" width="640" alt="The podcast notice on the Orb: the Apfelfunk picture, NEUE FOLGE, the episode title, podcast, date and length, and a gold OK button; beside it the settings page at theorb.local/podcast with the feed address, the newest episode and a button to show it again"></p>

- **Weather radar** is back in the build: rain only (no weak echoes), the full round display, 40 km, one frame every five minutes, with the town's name.
- **News** is compiled out of this build (`NEWS_ENABLED 0`).

**Getting around**
- Swipe sideways on the glass to change app (Settings stays knob-only).
- **Pull down** from the upper half of the glass to open the app menu, as rocking the knob does; it then waits 5 s for the knob.
- **Auto page**: moves to the next app after a chosen quiet time.
- **Settings → Language**: English or German for Settings, app names, status lines, weather, the date and the dial; umlauts render everywhere (`src/lang.h`, `src/font_de_*.c`).
- Place names read as the town only; the start screen holds for 5 s.

**Flight tracker**
- **Aircraft by size class** (2.34): every aircraft gets a symbol for what it is, from the emitter category its own transponder broadcasts. A Cessna is small with straight wings and a propeller, an A320 is a mid-size jet, a 777 a large wide-body, a helicopter shows its rotor. The symbols take the theme's blip colour (fixed or by altitude) and turn with the track. Aircraft that send no category keep the theme's own symbol. Switch it off with *Aircraft symbols by size* on `http://theorb.local/legacy`.

<p align="center">
  <img src="docs/img/fork-aircraft-classes.png" width="820" alt="The flight tracker with aircraft drawn by size class: an A320 and a 737 as mid-size jets, a 777 and an A350 as larger wide-bodies, a Cessna as a small propeller aircraft, a business jet and a rescue helicopter with its rotor, and beside it a legend of the five symbols">
</p>

| Symbol | Class | Size on the Orb | Examples |
|---|---|---|---|
| Light aircraft | A1 (also gliders, ultralights, drones) | 20 px | Cessna 172, Piper |
| Small aircraft | A2, A6 | 24 px | Learjet, Citation, ATR, Dash 8 |
| Airliner | A3 | 32 px | A319, A320, A321, Boeing 737 |
| Wide-body | A4, A5 | 40 px | Boeing 777, 787, A350, A380 |
| Helicopter | A7 | 30 px | rescue, police, ADAC |

- **Special aircraft alert**: emergency squawks, rare types (A380, An-124, Beluga, 747, B-52...), rescue helicopters, military and low passes get a sonar ping (or a siren for an emergency) and a banner. Settings → Sound → Special alert.
- **Tap an aircraft** on the glass to open its card, as turning the knob does; tap empty sky to close it.
- No feed polling while the tracker is off screen.
- A failed route lookup is retried instead of being remembered as "no route".
- Sweep trails fade in their own colour, not through green (RGB565 quantisation).

**Clock**
- A 24-hour day ring and a weekday/date window, for themes that ask for them.
- A static clock layer can swing, for a balance wheel.
- Fixed: the sweeping second hand could crash the Orb when leaving the clock.

**WiFi**
- Remembers the last **three** networks it joined and moves to the strongest one in range on its own.
- Settings → WiFi can scan and join when the saved network is out of range, and a failed join says why (wrong password, network not found, no IP address...).

**Comfort**
- **Night mode** (Settings → Display): off, 22–07, or on; half brightness and no sound while active.

**Weather map fixes**
- No more noisy tiles and stray lines on entry; keep-out zones line up with the 466 px map.

**For theme designers**
- `livecam_plate.png` + `livecam_style.json` (`frameR`): the Livestream sits inside the theme's frame.
- `<asset>_de.png`: a German version of any picture, chosen by Settings → Language.
- Stock app names follow the language unless the theme names its apps.
- `radar_blip_light/small/large/heavy/heli.png` with `"blipClassImages": true` in `radar_style.json`: a picture per aircraft size class instead of the firmware's shapes (2.35). `"blipMirrorWest": true` keeps side-view pictures upright and mirrors them for a westward track.
- `forecast_plate.png`, `forecast_sun.png`, `forecast_moon.png`: the Forecast page's background, and pictures that take the place of the large sun and moon behind the temperature, drawn in their own colours and centred where the firmware's symbol sits (2.35.1). Keep them faint: the temperature is drawn over them.
- `bgAnim` with `x` and `y` in `clock_style.json`: animation frames smaller than the dial are tiles laid over frame nought at that spot, so a theme that moves only part of its dial ships only that part (2.39.0).
- `font_fc_loc/temp/cond/day/cap.bin` for the Forecast page and `font_pg_24b/18/16b/14/12.bin` for Satellites and MeshCore, in place of the built-in Sora (2.39.0).
- `font_date.bin` and `"wdColor"` in `clock_style.json`'s `dateDE`: the date window's own typeface and weekday colour, so a light dial can show it (2.40.0).
- `globe.jpg` (768×384, like `/earth/day.jpg`) in the theme folder: Satellites draws it evenly lit and the Earth page with a warm night side, instead of the NASA pictures (2.39.0).

**The Tagesring theme** ([`themes/techtobi/`](themes/techtobi/), drawn by [`tools/theme_techtobi.py`](tools/theme_techtobi.py)): a chronometer dial with the day ring and a swinging balance wheel, an Iron Orbit start screen, amber menus and an amber flight tracker, and the same full-size frame on the weather map and the Livestream.

**The Adventsring theme** ([`themes/advent/`](themes/advent/), drawn by [`tools/theme_advent.py`](tools/theme_advent.py) with the Tagesring's own code): the same chronometer for Christmas, a fir-green dial with snow and snowflakes, a gold star between two baubles, a snowflake swinging in the window, holly, a red second hand, and on the Flight Tracker reindeer, Santa's sleigh for wide-bodies and Rudolph for helicopters. On the Forecast page a reindeer leaps past the sun and the sleigh crosses the moon. Install it like the Tagesring, into `/themes/advent/`.

**The RustyIron theme** ([`themes/rustyiron/`](themes/rustyiron/), drawn by [`tools/theme_rustyiron/`](tools/theme_rustyiron/)): a rusty works clock on tread plate with a turning gear train, vintage aircraft on an old chart, stencil and typewriter faces on every page, and an antique globe for Satellites and Earth. Install it into `/themes/rustyiron/`; needs 2.39.0.

**Fixes found on the way**
- **Settings no longer get lost.** The flight tracker's route cache could fill the settings store completely, after which every setting changed was silently gone at the next restart, the WiFi calibration included. It now keeps at most 80 routes and never fills the store.
- **HTTPS where it is needed.** Every `https://` request used to fail on this board for lack of internal memory. TLS can now use PSRAM, and the network task has the extra stack a handshake needs, but only a page that asks for it gets it (today MeshCore): in 2.33.0 every request did, and the flight photos' sessions then took the memory the WiFi receives into, so the weather radar stopped loading. Fixed in 2.33.1.
- With nine apps, Settings dropped out of the app menu; the app table now grows with the apps.
- **The clock's English date window.** On Tuesdays and Thursdays it read past the end of its font and drew garbage, and the other days lost letters, because the font had only the German weekdays and LVGL 8.4.0 accepts the first character past a font's range. Found by **jbat66**. The font now has both languages, and `tools/patch_lvgl.py` corrects that check for every font at build time.
- **A frozen screen leaves a trace.** If the screen's loop stops for 8 seconds while the network keeps running, the Orb now prints where both processor cores are stuck to the serial console (115200 baud), instead of freezing without a word. It does not restart the Orb.

**Taken from Zion's repo** (each with its author kept and a note of the original commit):
- Older and smaller SD cards (2 GB and under) are run slower instead of being reported as no card.
- The flight feed over HTTPS (2.33.7), from adsb.lol with adsb.fi as a fallback: adsb.lol stopped answering plain HTTP in October 2026 and the radar went empty. This replaced the earlier fix that dropped an address which kept refusing.
- Themes with a long name (20 characters or more) find their baked art again. The first start after updating re-bakes it once.
- The Orb's web page loads when memory is short, `/legacy` no longer hangs, and the front page no longer links to an update page this build does not have.

**Over the cable** (`?orb ...`): `special-test`, `night`, `lang`, and `wifi` now lists the remembered networks.

### Install or update in the browser (easiest)

Open **<https://techtobi83.github.io/orb-os/>** in Chrome or Edge on a computer, connect the Orb with a USB-C data cable, click **Orb aktualisieren**, pick the Orb (`USB JTAG/serial debug unit`), **Connect**, and wait for **Fertig** (done); the Orb restarts by itself. It always carries the latest release and **keeps WiFi, settings and themes**: it writes only the bootloader, the partition table and the app, erases nothing else, and checks every piece against the MD5 the Orb computes. It is a small page of its own on [esptool-js](https://github.com/espressif/esptool-js) (`tools/pages/`, published by `tools/publish-pages.py`), not ESP Web Tools, which wipes the whole chip on every install of a device like the Orb.

The same page **installs themes over the cable**, right after flashing or on its own: below the update button it shows every theme of the overview above with a preview; pick one or more, click **Aufspielen**, and choose which to wear afterwards. The files go onto the SD card through the USB cable, so the card never has to come out. It also lists what is on the Orb, to switch to a theme or delete one. A 2 MB theme takes about 40 s on 2.41.0 and later (4 KB per acknowledged line), roughly twice that on older firmware. The Orb lists at most 16 themes; the page says so before installing a 17th rather than putting one on the card that never appears.

Since 2.38.0 the Orb asks GitHub once a day whether there is a newer release, and says so under **Settings → Check for update** and on its web page (`http://theorb.local`, or `/updatecheck` to ask at once), with the address of that page. It cannot install by itself: this build has one app slot, the second one holds theme art.

### Install this fork by hand

For an Orb built on the Waveshare ESP32-S3-Touch-AMOLED-1.75. You need a USB-C cable and Chrome or Edge on a computer; nothing to install.

1. **Download** from the [latest release](https://github.com/Techtobi83/orb-os/releases/latest), under *Assets*: `orb-os-<version>-full.bin`, and if you want a theme, its `.orb` file (`Tagesring.orb`, `RustyIron.orb`, …).
2. **Flash in the browser:** open Espressif's web flasher at <https://espressif.github.io/esptool-js/>, plug the Orb in, click **Connect** and pick its port. Set *Flash Address* to **`0x0`**, choose `orb-os-<version>-full.bin`, click **Program**, and wait a minute or two. The Orb restarts and asks for WiFi.
3. **Theme (optional):** once the Orb is on WiFi, open **`http://theorb.local/install`** on a computer or phone in the same network, click **Choose a .orb file** and pick the theme's `.orb`; the files go onto the SD card over WiFi, without taking it out. Then press **Wear**, or choose it under Settings → Theme. The first start after that takes about 15 s while the artwork is prepared. Every theme in the overview above is in every release as an `.orb` (packed by `tools/make-orb-bundles.py` from `themes/`).
4. **Earth and Satellites apps:** nothing to do since 2.40.1, their pictures are built into the firmware.

Good to know:
- The full image **erases WiFi and settings**; set them up once afterwards.
- **Updating later** without losing them: use the install page above, or flash `orb-os-<version>-app.bin` at address **`0x10000`**.
- From the command line instead of the browser: `esptool.py --chip esp32s3 write_flash 0x0 orb-os-<version>-full.bin`.
- **Screen stays black after flashing?** If the serial log (115200 baud, e.g. the web flasher's *Console*) repeats `ets_loader.c 78` and `TG0WDT_SYS_RST`, your board's flash chip does not take the faster QIO mode. Click **Erase Flash**, then flash `orb-os-<version>-full-dio.bin` at **`0x0`** instead. It is the same firmware set to DIO mode, and you will not notice a difference in use. Later `app.bin` updates work the same as for everyone else.
- The Orb itself cannot update over WiFi in this build (that space holds theme art), so updates always go over USB.
- **Do not update from Orb Studio**: its flasher would replace this fork with Zion's firmware. Flashing Zion's firmware the same way takes you back at any time.

## What it does

Five screens, reached by rocking the knob to open the app menu and turning to choose:

- **Clock**: analogue hands over the theme's own dial, with optional date and second banners, hand shadows, a plate that can turn with a hand, and a chime on the hour if you turn that on.
- **Flight tracker**: live traffic from [adsb.lol](https://api.adsb.lol) (fallback [adsb.fi](https://adsb.fi)), a sweep, trails, coastlines, roads and airports, with a card for the selected aircraft and up to three readout lines the theme composes itself.
- **News**: headlines from BBC, the Guardian or NASA. Turn to move the highlight, press to read the story's own summary in the same band the list was in.
- **Livestream**: one network camera full screen, from any plain-HTTP MJPEG stream or JPEG snapshot URL (for example go2rtc's `/api/stream.mjpeg?src=NAME`), zoomed to fill the round display. See [Livestream](#livestream) below.
- **Settings**: display, location, sound, units, range, livestream URL, WiFi, theme, and About, on a knob-driven wheel.

A weather radar, a stock ticker and the older Spy Cam flip-book are in the tree but compiled out of launch one (`APPS_LAUNCH_ONE` in [`src/config.h`](src/config.h)), so they are absent from the menu rather than present and switched off.

Every one of them is dressed by a **theme**: a folder of baked artwork and JSON on the SD card, designed in [Orb Studio](https://zionbrock.com/orb) in a browser and sent over USB. Backgrounds, glass and CRT overlays, typefaces, colours, opacity, glow, layer order and layout are the theme's to choose. Themes are switched on the device itself under **Settings → Theme**, with no computer needed.

The firmware refuses a design its own build cannot render, rather than installing it and quietly drawing something else. `THEME_CAPS` in [`src/theme_style.h`](src/theme_style.h) is the ledger of what each level added, and Orb Studio holds the matching table.

## Hardware

Waveshare **ESP32-S3-Touch-AMOLED-1.75**: ESP32-S3R8 (8 MB PSRAM, 16 MB flash), **CO5300** AMOLED over QSPI, **CST9217** touch, **QMI8658** IMU, **PCF85063** RTC, **AXP2101** PMIC, **ES8311** audio + speaker, microSD. All pins are in [`src/config.h`](src/config.h), taken from the board definition rather than guessed.

The knob is the interface. Touch exists on this panel and the firmware barely uses it.

## Build and flash

```bash
pio run -e esp32-s3-amoled-175 -t upload     # build + flash over USB-C
pio device monitor -b 115200                  # serial log
```

On a first flash you may need to hold **BOOT** then tap **RESET**. On first boot the Orb asks for your WiFi on its own screen, and you pick the network and type the password with the knob. If you would rather use a phone, it also opens a network called **The Orb Setup** with a setup page.

Most flashing happens from Orb Studio's **My Orb** tab instead, which writes the same images from the browser over Web Serial and checks each region back against the chip afterwards.

Over the air, once it is on your WiFi:

```bash
pio run -e esp32-s3-amoled-175-ota -t upload   # sends to theorb.local
```

## Desktop simulator

The whole UI is portable LVGL and runs on a computer over SDL2, with a virtual knob, so a screen can be built and photographed without touching hardware:

```bash
pio run -e native -t exec     # 466x466 window (needs SDL2: brew install sdl2)
```

It reads the same theme folders from `sim/sdcard/themes/`, makes the same network requests, and has headless capture modes used to check a screen without a photograph:

```bash
.pio/build/native/program --themeshot out     # what the device renders, active theme
.pio/build/native/program --newsshot out      # the news list and a briefing
.pio/build/native/program --settingsshot out  # the settings wheel and theme picker
.pio/build/native/program --bakeshot out      # the artwork-preparing screen
.pio/build/native/program --readyshot out     # the post-update notice
```

## Configuration

`http://theorb.local/` on the same WiFi, or the device's IP, for centre point, range, brightness, sound, WiFi reset and an over-the-air firmware upload. Settings live in NVS under the `capsuleradar` namespace, which keeps its old name deliberately: renaming it would make every existing Orb look factory reset.

**Changing WiFi from the browser** (2.41.2): `http://theorb.local/network` (*WiFi network* on the front page) shows the current network, searches for others, and moves the Orb to the one you pick. It is the same join as Settings → WiFi and Orb Studio: the Orb tries the new network for up to 20 s and saves it only once it actually connected, then restarts there (the page is then only reachable from that network; the location you set is kept). If it fails, it goes back to the previous network by itself, saves nothing, and the page says why (password, network not found).

## Livestream

The Livestream app shows a camera whose URL you set on the Orb itself. Nothing about a camera is compiled into the firmware, so a fork can be public without publishing anybody's camera address.

Set the URL either way:

- **In a browser**: open `http://theorb.local/livestream` (or the Orb's IP followed by `/livestream`), paste the URL, press Save. This is the easy way.
- **On the device**: **Settings → Livestream**, then turn to a character and push to add it. `DEL` removes the last character, `OK` saves, `Back` leaves without saving. It opens on the saved URL, so changing a stream name or port is an edit at the end.

The new URL is used at once; no restart. An empty URL clears it, and the app then says where to set one.

What works:

- `http://` only. There is no TLS on this path.
- An MJPEG stream (`multipart/x-mixed-replace`) whose parts carry `Content-Length`, or a URL that returns a single JPEG.
- Baseline JPEG, which is what ffmpeg produces.
- **Small frames.** On a real Orb, 640x360 frames of about 6 KB stalled every few seconds, while 466x262 frames of about 3.7 KB at 3 fps ran cleanly. With [go2rtc](https://github.com/AlexxIT/go2rtc) a dedicated source does this, for example:

  ```yaml
  streams:
    garden_orb: "exec:ffmpeg -rtsp_transport tcp -i rtsp://CAMERA/STREAM -an -vf scale=466:262,fps=3 -q:v 28 -f mpjpeg pipe:1"
  ```

  and the Orb's URL is then `http://GO2RTC_HOST:1984/api/stream.mjpeg?src=garden_orb`. Use the `/api/stream.mjpeg` address, not `stream.html`, which is a player page for browsers.

The Orb's WiFi signal matters more than the camera: at around -80 dBm the stream stalls and reconnects. The serial log prints the RSSI with every reconnect.

For development only, `src/secrets.h` (gitignored; copy [`src/secrets.example.h`](src/secrets.example.h)) can hold a `LIVECAM_URL` that a freshly flashed Orb uses until one is saved on the device.

## Repo layout

```
src/
  config.h            pins, hostname, user agent, tunables
  main.cpp            boot, tasks, WiFi/NTP, web config page
  app_shell.*         the app menu and which screen owns the knob
  knob.*              quadrature decoding, detents, the rock gesture
  input_router.*      one place that decides what a turn or press means
  clock_view.*        the clock
  radar_view.*        the flight tracker scope (and the weather radar, out of launch one)
  intel_view.*        the news screen  (named intel for historical reasons)
  livecam_view.*      the Livestream app (network camera)
  sat_view.*          the Satellites app (SGP4 worker, NASA globe); jwst_ephem.h is its Webb table
  mesh_view.*         the MeshCore app (repeater, neighbours, CoreScope JSON)
  settings_view.*     the settings wheel
  spycam_view.*       surveillance (out of launch one)
  theme_style.*       the theme model and THEME_CAPS
  theme_art*.*        decoding theme art and baking it into flash
  theme_font.*        per-theme converted typefaces
  orb_link.*          the USB protocol Orb Studio speaks
  update_ui.*         what the screen says while it is being worked on
  display.*           CO5300 over QSPI + LVGL bring-up
  sim_main.cpp        the SDL simulator and its capture modes
include/lv_conf.h     LVGL v8 config
web/flash/            browser web flasher (ESP Web Tools)
docs/                 architecture and the checklist for adding a screen
```

Adding or changing a screen? Read [`docs/adding-a-screen.md`](docs/adding-a-screen.md) first. A screen is a firmware feature plus a design surface in Orb Studio, and it is not finished until both agree.

## Community ports and forks

- **[Capsule Radar for the Waveshare ESP32-S3-Touch-LCD-2.1](https://github.com/alexzogh/capsule-radar/tree/port/esp32-s3-lcd-21)** by **@alexzogh (STLWarehouse)**: a port of the upstream project to the 2.1" round LCD (ST7701), with double-tap aircraft tracking, an idle clock face, and a busy-airspace query-radius fix that was merged back upstream.

## Data and licence

**Code: [MIT](LICENSE).** Fork it and build on it, keeping the notice.

The Orb OS began as a fork of [Quique Tortosa's Capsule Radar](https://github.com/socquique/capsule-radar) and carries his copyright alongside Zion Brock's. See [`LICENSE`](LICENSE) for what came from where.

Aircraft data from **adsb.lol** and **adsb.fi**, free and non-commercial. First location from **ip-api.com** and city search from **Open-Meteo**'s geocoding. Map data **© OpenStreetMap contributors**, ODbL, credited on the Orb's own About screen where it cannot be switched off. Headlines from **BBC**, **The Guardian** and **NASA** RSS.
