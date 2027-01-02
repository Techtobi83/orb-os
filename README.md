# IronOrb

<p align="center">
  <a href="https://techtobi83.github.io/orb-os/"><img src="https://img.shields.io/badge/install-from%20your%20browser-B5713E" alt="Install from your browser"></a>
  <a href="https://makerworld.com/de/models/3301375-the-orb-live-flight-tracker-clock-and-news#profileId-3811729"><img src="https://img.shields.io/badge/MakerWorld-3D%20case-1f8b24?logo=makerworld&logoColor=white" alt="3D-printed case on MakerWorld"></a>
  <a href="https://www.waveshare.com/esp32-s3-touch-amoled-1.75.htm"><img src="https://img.shields.io/badge/board-ESP32--S3%20round%20AMOLED-E7352C?logo=espressif&logoColor=white" alt="Board: ESP32-S3 round AMOLED"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/code-MIT-2088FF" alt="License: MIT"></a>
  <a href="https://github.com/Techtobi83/orb-os/releases/latest"><img src="https://img.shields.io/github/v/release/Techtobi83/orb-os?label=release&color=B5713E" alt="Latest release"></a>
</p>

**A round AMOLED on your desk that is a clock, a flight radar, a rain radar, a globe, a satellite
tracker, an internet radio, a stock ticker, a 3D printer monitor and a live view of the power grid.** Fourteen apps on an ESP32-S3, worked
with one knob and a touch of the glass, in English or German.

<p align="center">
  <a href="https://youtu.be/KXweO63W16M"><img src="docs/img/video-demo.jpg" width="820" alt="Watch the IronOrb video on YouTube: the round display in its stand on a wooden base, showing a clock with glowing hands"></a>
</p>

### 🚀 You won't believe this is an ESP32

**Version 3.0 takes the graphics and the whole feel of the IronOrb to a new level.** Pages glide along under
your finger and spring into place, wrapped in a rim of light. Radar beams sweep the sky at up to 40 frames a second and
leave a glowing trail, and every aircraft they touch flares up. The Earth spins under your hand, satellites
draw tails of light, the radio's rays dance to the music, and power visibly flows through the grid.

And all that on a microcontroller: **two cores at 240 MHz, no GPU, and about 35 KB of fast memory left to
spare.** A custom render engine computes the light pixel by pixel and streams it straight to the 466 × 466
AMOLED. It feels less like a gadget and more like a tiny smartwatch from the future.

**Got the hardware? [Install it from your browser](https://techtobi83.github.io/orb-os/)** and see for yourself.

Ten themes with their own dials, most of them with a second one for the night, an alarm clock, a web interface for
everything that is awkward with a knob, and an [install page](https://techtobi83.github.io/orb-os/) that puts
firmware and themes on the IronOrb straight from the browser.

## This fork

IronOrb is TechTobi's own firmware, on its own path since version **2.16.36**. Up to 3.1.0 it was called
The Orb OS; the address of this repository, `theorb.local` and the file names stay as they were. It began as a fork
of [Zion Brock's Orb firmware](https://github.com/Ziplock78/orb-firmware), which grew out of Quique Tortosa's
Capsule Radar; [data and licence](#data-and-licence) says what came from where.

> **🌐 Once the IronOrb is on your WiFi, open [`http://theorb.local`](http://theorb.local)** in any
> browser on the same network (or the IronOrb's IP address, if that name does not open). It switches
> every app on or off, installs and changes themes, sets the language, night mode, WiFi, camera,
> MeshCore node and podcast, and explains how to work the IronOrb with the knob and the glass.
> See [The web interface](#-the-web-interface).

<p align="center">
  <img src="docs/img/three-ironorbs.jpg" width="820" alt="Three IronOrbs side by side on oak bases with an Iron Orbit badge: grey spheres on a curved arm with the knob on top, their round displays showing the Rheintal, Lüneburg and Sauerland clocks">
</p>

<p align="center">
  <img src="docs/img/fork-clock.jpg" width="270" alt="The IronOrb on its Iron Orbit stand, showing the Tagesring clock: a chronometer dial with an amber 24-hour day ring, sunrise and sunset times, a balance wheel window and a weekday date window">
  <img src="docs/img/fork-satellites.jpg" width="270" alt="The Satellites app in German: James Webb over the night side of the globe with an amber graticule and the reticle at the centre, a thin blue atmosphere, the home town Balve marked, and below it 1.40 million km, light 4.7 s, above the horizon at 12 degrees west">
  <img src="docs/img/fork-meshcore.jpg" width="270" alt="The MeshCore page in German: the repeater DE-NW-MK-Balve1 at the centre of a road map with 10 and 20 km rings, amber links with light running along them to its neighbour repeaters, and below it 2,424 relayed in 24 hours and 236 in the last hour">
</p>

<p align="center">
  <img src="docs/img/fork-flight.jpg" width="203" alt="The flight tracker in the Tagesring theme: amber aircraft, sweep and range rings over the road map inside the frame, with a card for a Boeing 737 at 1225 ft">
  <img src="docs/img/fork-forecast.jpg" width="203" alt="The forecast dial: 20 degrees and overcast, a day ring with sunrise and sunset, and tomorrow's high, low and rain chance, in German">
  <img src="docs/img/fork-weather.jpg" width="203" alt="An early version of the returning weather radar: precipitation around the home town under the sweep">
  <img src="docs/img/fork-earth.jpg" width="203" alt="The Earth app: the globe from space over Europe and Africa in daylight, with a thin blue atmosphere at the edge of the round display">
</p>

<p align="center">
  <b><a href="#-what-you-need-to-buy">Parts</a></b> ·
  <b><a href="#-install-on-a-new-ironorb">Install</a></b> ·
  <b><a href="#-the-apps">Apps</a></b> ·
  <b><a href="#-themes">Themes</a></b> ·
  <b><a href="#-the-web-interface">Web interface</a></b> ·
  <b><a href="#-settings-on-the-ironorb">Settings</a></b> ·
  <b><a href="https://github.com/Techtobi83/orb-os/releases/latest">Latest release</a></b>
</p>

## Contents

- [Bedienungsanleitung (PDF, Deutsch)](docs/Bedienungsanleitung.pdf): how to use the IronOrb, for whoever gets one
- [New in 3.5](#-new-in-35-help-on-the-ironorb-itself): help on the IronOrb itself, and the alarm in the quick menu
- [New in 3.4](#-new-in-34-more-for-your-finger-and-roads-for-everyone): touch gestures, 160 km of rain, and roads worldwide
- [New in 3.3](#-new-in-33-the-land-under-the-rain): contour lines on the weather radar
- [New in 3.2](#%EF%B8%8F-new-in-32-your-3d-printer): your 3D printer, and the name IronOrb
- [New in 3.1](#-new-in-31-stocks-and-fast-swiping): Stocks and fast swiping
- [New in 3.0](#-new-in-30-major-graphics-improvements): major graphics improvements
- [At a glance](#at-a-glance)
- [The apps](#-the-apps): Clock, Flight Tracker, Weather radar, Forecast, Earth, Satellites, MeshCore, Livestream, Radio, Stromnetz, Strompreis, Stocks, 3D printer, Podcast notice, Alarm, Info
- [Themes](#-themes): ten to choose from, nine with a night dial
- [What you need to buy](#-what-you-need-to-buy): the parts, with links, and how to connect the knob
- [Install on a new IronOrb](#-install-on-a-new-ironorb), [updating](#updating-later), [by hand](#install-this-fork-by-hand)
- [The web interface](#-the-web-interface)
- [Settings on the IronOrb](#-settings-on-the-ironorb) and [getting around](#getting-around)
- [For theme designers](#for-theme-designers)
- [Hardware](#hardware), [building from source](#build-from-source), [repo layout](#repo-layout), [licence](#data-and-licence)

## 💶 New in 3.6: your own Tibber prices on Strompreis

- **Customers of [Tibber](https://tibber.com) can show the prices of their own contract** on [Strompreis](#-stromnetz-and--strompreis),
  instead of the price worked out from the exchange. Choose it at `http://theorb.local/strompreis` and enter your Tibber key there.
- **Strompreis says how old its prices are**, and the highest price of the day no longer runs into the ring on dear days.
- **Fixed:** Stromnetz could show far too much renewable power, 99 % instead of 65 %, while the newest figures were still
  incomplete.

## 💡 New in 3.5: help on the IronOrb itself

<p align="center"><img src="docs/img/help-3.5.jpg" width="900" alt="The quick menu in German, with the alarm at the top, sliders for brightness and volume, night mode and a Help button, and three pages of the help: a finger swiping from one app to the next, tapping the weather radar, and following the ring of Strompreis"></p>

- **Help, with moving pictures.** Rest a finger on the glass and tap **Help**: a short guide in which a small finger shows
  every gesture. Leaf through it with the knob or by swiping. One page has a QR code that opens the settings on your phone.
- **The alarm in the quick menu:** its time at a glance, and a tap opens its page.
- **A push of the knob on the Weather radar** changes between 40 and 160 km, as a tap does. It used to lay an old forecast over
  the map.

## 👆 New in 3.4: more for your finger, and roads for everyone

<p align="center"><img src="docs/img/touch-3.4.jpg" width="900" alt="Three pictures taken from the IronOrb, in German: the weather radar at 160 km with rain over a net of main roads around Balve; the quick menu with sliders for brightness and volume and three buttons for night mode; and the Strompreis page with its ring of hours"></p>

- **The road map loads by itself**, anywhere in the world: the main roads around your home, on the Weather radar, the Flight
  Tracker and MeshCore. It needs an SD card.
- **Rest a finger on the glass** for a quick menu: brightness, volume and night mode.
- **Tap the [Weather radar](#-weather-radar)** to change between 40 and 160 km around your home.
- **Run a finger along the ring of [Strompreis](#-stromnetz-and--strompreis)** to read the price of any hour.
- **Tap the clock:** the sun times lead to the Forecast, the bell to the alarm.
- **Fixed: rain was drawn too close.** It appeared at about three quarters of its true distance.

## ⛰ New in 3.3: the land under the rain

- **[Weather radar](#-weather-radar)** with contour lines: hills and valleys around your home shimmer behind the rain and
  light up under the beam. The main roads are brighter and stay visible where it rains.
- **Fixed: "RainViewer is not answering"** although it was. The IronOrb had run short of memory; the page now needs far less.

## 🖨️ New in 3.2: your 3D printer

- **[3D printer](#%EF%B8%8F-3d-printer)**, a new app: the running print of a Bambu Lab printer, straight from the printer in your
  own network. Progress, time left, the four spools of the AMS in their real colours, temperatures, fans and layer on one page.
- **It shows up when it matters.** Swiping and Auto page show it only while something is being printed.
- **The firmware is called IronOrb now**, no longer The Orb OS. This address, `theorb.local` and the file names stay.

## 📈 New in 3.1: Stocks and fast swiping

- **[Stocks](#-stocks)**, a new app: up to four shares, funds or indices, one per detent of the knob, with
  the trading day as a glowing ring around the edge. It starts with the DAX, the S&P 500, an MSCI World fund and Apple.
- **Leaf through the apps as fast as you like.** The next swipe counts at once, even while a page is still sliding in. Pages
  you leaf past are not loaded, only the one you stop at, and a swipe made while a page loads is carried out
  afterwards. Before, the glass did not react until each page had loaded, up to two seconds.

## ✨ New in 3.0: major graphics improvements

<p align="center"><img src="docs/img/graphics-3.0.jpg" width="900" alt="Four pictures taken from the IronOrb: the Flight Tracker sliding out to the left and the Weather radar coming in, with a blue and orange light around the edge of the glass; the Flight Tracker with its glowing beam and the card of a Boeing 777; the Satellites page with a glowing tail behind the ISS and a line of light to a home point (a demonstration); and Stromnetz with pulses of light running through the power mix and along the load"></p>

Version 3.0 brings major improvements to the graphics: movement that used to step now flows, and
the pages have light that means something.

- **Pages follow the finger.** Swiping sideways pulls the next page in under your finger, about 30
  pictures a second, with a light around the edge of the glass that goes with it. A new page shows its name
  while it loads.
- **Radar beams with an afterglow** on the Flight Tracker and the Weather radar, computed for every
  pixel: aircraft flash up as the beam passes them, rain lights up under it. Tapping an aircraft no longer
  stops the beam.
- **Earth and Satellites:** your home sends out radio waves, the globe turns smoothly with the
  knob, a satellite draws a glowing tail, and a line of light joins it to your home while it is above your horizon.
- **Radio:** a ring of rays moves with the music.
- **Stromnetz:** light flows through the power mix, along the load and along Germany's border.
- **Clock:** the balance wheel of the Tagesring dials swings smoothly.

## At a glance

| | |
|---|---|
| **14 apps** | Clock, Flight Tracker, Weather radar, Forecast, Earth, Satellites, MeshCore, Livestream, Radio, Stromnetz, Strompreis, Stocks, 3D printer, Settings, plus a podcast notice and an alarm over any of them |
| **Alarm clock** | Daily, to the quarter hour, set with the knob. A small bell on every dial while it is set; at the time a soft marimba that grows louder and wakes you even in night mode, answered with OK |
| **Radio** | Up to three internet radio stations (MP3 streams) through the IronOrb's speaker, volume on the knob |
| **Stromnetz, Strompreis** | Germany's power grid live (frequency, load, the power mix) and today's household power price where the IronOrb stands, hour by hour on the knob |
| **Stocks** | Up to four shares, funds or indices with the trading day, today's change and the last year; entered with a link, an ISIN or a name |
| **3D printer** | The running print of a Bambu Lab printer: progress, time left, layer, temperatures, spools; swiped to only while it prints |
| **Info** | Firmware version, IP address, WiFi and signal at a glance, from the app menu |
| **10 themes** | Tagesring in four colours, Adventsring, RustyIron, Apfelfunk, Sauerland, Lüneburg, Rheintal. Installed from the browser, no SD card juggling |
| **Night** | Themes with a night dial from sunset to sunrise; a night mode (half brightness, no sound) at hours you choose |
| **Two languages** | English or German for everything on screen, umlauts included |
| **Web interface** | **`http://theorb.local`**: every app on or off, Theme manager, language, alarm, radio stations, night mode, WiFi, flight tracker and location, camera, MeshCore node, podcast feed, and a short how-to |
| **Install page** | [techtobi83.github.io/orb-os](https://techtobi83.github.io/orb-os/): firmware and themes over USB from Chrome or Edge, settings kept |
| **Updates** | The IronOrb checks GitHub once a day and says when there is a newer release |

## 🧭 The apps

Rock the knob (a quick turn one way and back, as far as you like) or pull down on the glass to open the app menu,
turn to choose, push to open. Swiping sideways on the glass moves to the next app.

### 🕰 Clock

Analogue hands over the theme's own dial: a 24-hour day ring with sunrise and sunset, a weekday
and date window, hand shadows, a balance wheel or gear train that moves, and a chime on the hour
if you want one. **Themes with a night dial** change to their night picture at sunset and back
at sunrise (2.42), taken from the forecast for your location: lit windows, stars, a blinking
light, the northern sky behind the Tagesring's hands, Santa's sleigh over a snowed-in village, a fire
behind RustyIron's gears. The seconds can be a hand or a glint running round the ring. An IronOrb without a
theme shows a plain face with two hands and the time in figures; the built-in Aviator and Imperial Signal
dials went in 2.48 to make room for new apps (install a theme from the [install page](https://techtobi83.github.io/orb-os/)).

<p align="center"><img src="docs/img/night-dials.jpg" width="900" alt="Day and night dials of six themes: Tagesring (by night the northern sky with the Pole Star at the centre and green lume on indices and hands), Adventsring (by night Santa's sleigh with Rudolph across the stars over a snowed-in village), Apfelfunk (by night silver glass in front of a deep blue night sky), Sauerland (hills and the Astenturm at dawn, then stars, lit windows and the tower light), Lüneburg (brick gables and the Old Crane mirrored in the Ilmenau, then lamps and windows on the water) and Rheintal (the Drachenfels and the Siebengebirge across the Rhine, then the floodlit Drachenburg and lights on the river)"></p>

### ✈️ Flight Tracker

Live air traffic around your location from [adsb.lol](https://api.adsb.lol) (fallback
[adsb.fi](https://adsb.fi)), with a sweep, fading trails, coastlines, roads and airports. Turn the
knob, or **tap an aircraft** on the glass, to open its card: callsign, type, route, altitude,
speed and a photo; tap empty sky to close it. The feed is only polled while the tracker is on
screen.

**Aircraft by size class.** Every aircraft gets a symbol for what it is, from the emitter
category its own transponder broadcasts. A Cessna is small with straight wings and a propeller,
an A320 is a mid-size jet, a 777 a large wide-body, a helicopter shows its rotor. The symbols take
the theme's colour (fixed or by altitude) and turn with the track. Aircraft that send no
category keep the theme's own symbol, and themes can draw their own picture per class (the
Adventsring flies reindeer and sleighs, RustyIron vintage propeller aircraft).

<p align="center">
  <img src="docs/img/fork-aircraft-classes.png" width="820" alt="The flight tracker with aircraft drawn by size class: an A320 and a 737 as mid-size jets, a 777 and an A350 as larger wide-bodies, a Cessna as a small propeller aircraft, a business jet and a rescue helicopter with its rotor, and beside it a legend of the five symbols">
</p>

| Symbol | Class | Size on the IronOrb | Examples |
|---|---|---|---|
| Light aircraft | A1 (also gliders, ultralights, drones) | 20 px | Cessna 172, Piper |
| Small aircraft | A2, A6 | 24 px | Learjet, Citation, ATR, Dash 8 |
| Airliner | A3 | 32 px | A319, A320, A321, Boeing 737 |
| Wide-body | A4, A5 | 40 px | Boeing 777, 787, A350, A380 |
| Helicopter | A7 | 30 px | rescue, police, ADAC |

**Special aircraft alert.** Emergency squawks, rare types (A380, An-124, Beluga, 747, B-52 …),
rescue helicopters, military and low passes get a sonar ping (a siren for an emergency) and a
banner. On the IronOrb: Settings → Sound → Special alert.

**Your choice of what to see**, on the [web interface](#-the-web-interface): range, sweep on or
off, airports, aircraft on the ground, a minimum altitude, military only, trail length, how many
aircraft at most, size-class symbols, large text, units (aviation, metric, imperial) and which
new aircraft or proximity raise an alert.

### 🌧 Weather radar

Rain around your home on the full round display from [RainViewer](https://www.rainviewer.com):
rain only (no weak echoes), a new frame every five minutes, with the town's name. **A tap or a push of the
knob changes between 40 and 160 km** (3.4, the knob since 3.5); the first time, the wide map takes a few seconds to draw.

Behind the rain lies the land: contour lines, with a stronger one now and then, and the main roads. The lines
light up as the beam passes. The IronOrb fetches the heights once per location, which takes about half a
minute, and keeps them on the SD card. The step between two lines follows the country: 50 m in the
hills of the Sauerland, for example.

The roads come by themselves too (3.4): motorways and trunk roads worldwide, and primary roads where there are few of those.
The IronOrb fetches the pieces around its location once, some 50 KB each, from this project's page and keeps them on the
SD card; the Flight Tracker and MeshCore draw the same roads. Tiles you made yourself with `tools/gen_road_tiles.py` stay.

<p align="center"><img src="docs/img/weather-relief.png" width="330" alt="The weather radar on the IronOrb: blue rain over most of the dial, fine contour lines and the main roads showing through it, the beam with a bronze glow behind it, and the town Balve at the centre"></p>

### 🌤 Forecast

The weather from [Open-Meteo](https://open-meteo.com) as a 24-hour dial: the temperature, the
sky, the day ring with sunrise and sunset, and tomorrow's high, low and chance of rain. Themes can
dress it, and those with a night dial turn it to night as well.

### 🌍 Earth

The globe from space over your home with NASA's day and night imagery, the real sun with a soft
twilight band and city lights. Turn the knob to spin it; it glides home after 5 s. Your home is
marked with a dot and its name, the time sits small below. The pictures are built into the
firmware; a theme can bring its own globe (an antique paper globe, a Hanseatic sea chart …).

### 🛰 Satellites

The ISS, Tiangong, Hubble and the James Webb telescope over the same globe, which follows the
satellite with it in a reticle at the centre. Its next 90 minutes are drawn ahead, the last 40
dashed behind, with the circle of ground that can see it now. Below: height and speed, and the
next pass over home with the time, how high it climbs, from where to where, and whether you can
see it (lit by the sun while your sky is dark). Turn the knob to step through the four. Orbits
come from [CelesTrak](https://celestrak.org) once a day and are computed on the IronOrb (SGP4); Webb
circles the L2 point 1.5 million km out, so it comes from a JPL Horizons table built into the
firmware and shows its distance, light time and when it rises. The idea came from the Orb
Discord, found by **@DigiDigs**.

### 📡 MeshCore

Your MeshCore repeater at the centre and its neighbour repeaters around it by bearing and
distance, over the weather map's roads. Two-way links are solid, one-way links dashed, thicker
with more traffic, and light runs along each link as often as each side hears the other. Below:
packets relayed in the last 24 hours and the last hour, and when it was last heard. Turn the knob
to step from neighbour to neighbour. The figures come from
[CoreScope Mesh Rheinland](https://corescope.meshrheinland.de), whose observer stations hear
repeaters on their own, so yours needs no registration. Requests run every 12 hours, at most
5 a day, and only while the page is open.

**Off on a new IronOrb.** Switch it on under Settings → Apps (or on its page at
`http://theorb.local/meshcore`) and choose your node there (pasting the CoreScope link to it works too).

### 📹 Livestream

A network camera full screen, from a plain-HTTP MJPEG stream or JPEG snapshot URL (for example
go2rtc's `/api/stream.mjpeg?src=NAME`), inside the theme's frame. **Off on a new IronOrb:** switch it
on under Settings → Apps and set the address at `http://theorb.local/livestream`, which has the switch too.
See [Livestream in detail](#livestream-in-detail) for what streams work.

### 📻 Radio

Internet radio through the IronOrb's own speaker (2.47). A new IronOrb comes with WDR 2 as its first station (2.47.1). Enter up to three stations, each a name and an
MP3 stream address, at `http://theorb.local/radio`, which has the app's switch too. On the IronOrb, turn
the knob to pick a station, then push the knob or tap the round button to play; while it plays the
knob sets the volume and a push or tap stops it. The station's current title (ICY metadata) scrolls
under the button. Leaving the page stops the radio.

While the radio plays, the IronOrb does nothing else on the network: flights, weather, satellites and the
rest pause until it stops, and the Auto page change holds still. The alarm still rings and stops the
radio to do it. Plain `http://` streams work best; for an `https://` address the IronOrb has too little
internal memory for the encryption and tries the same address over `http://` instead, which most
broadcasters (WDR, for one) answer. MP3 only, decoded with [minimp3](https://github.com/lieff/minimp3)
(public domain, CC0).

### ⚡ Stromnetz and 💶 Strompreis

Two apps about Germany's power grid (2.48), modelled on [stromnetz-live.de](https://stromnetz-live.de).

<p align="center"><img src="docs/img/strom-apps.jpg" width="900" alt="Four screenshots taken from the IronOrb: Stromnetz with 50.018 Hz on the upper ring, 43.4 GW load on the lower ring, 81 percent renewable in the middle, led by wind at 70 percent, with 44.7 GW renewable, 10.5 GW fossil and 9.2 GW export; its second page with every source as a bar, wind 38.6 GW; Strompreis in Balve at 23.8 ct/kWh gross with the day's curve and minimum 19.8, average 23.8 and maximum 30.1, the 24 hours as coloured bars around the edge; and the same page with the knob turned to 18 to 19 o'clock at 29.2 ct/kWh"></p>

**Stromnetz** shows the grid frequency on the upper ring (the sun; green within 0.05 Hz of 50, then
orange and red), the grid load on the lower ring with a green mark where renewable generation
stands, and in the middle the renewable share of generation, the largest source, renewable and fossil
gigawatts and export or import. Germany's outline glows brighter the greener the power. Turning the knob
changes to the page with every source and back. Generation is reported by the Bundesnetzagentur two
to three hours late; frequency and load are live.

**Strompreis** shows today's gross household price per kWh where the IronOrb stands, as it is on a dynamic
tariff: the exchange price of every quarter hour plus that postcode's network fees, taxes, levies and VAT.
The place and the price now sit above the day's curve with its minimum, average and maximum; around
the edge the day is a 24-hour dial (midnight at the bottom, noon at the top), one bar per hour, longer
and redder the dearer, the hours gone dimmed, the sun on the time now and a green arc over the cheapest
three hours still to come. Small below the figures (with Tibber, below the price) stands when the prices were fetched (3.6). **Each detent of the knob moves one hour** through the day and shows that
hour's price, and so does **a finger on the ring** (3.4); left alone for five seconds it returns to now. The postcode is never typed and never
shown: the IronOrb looks it up once from its location (rounded to about 100 m) at OpenStreetMap's
Nominatim and asks again only when the location moves. Germany only.

When Energy-Charts does not answer, Strompreis takes the hourly prices from [aWATTar](https://www.awattar.de),
and it keeps the day's prices over a restart (3.0).

**With a Tibber contract** (3.6) the page can show what you really pay, for contracts billed in euro. Create an access token with your
Tibber account at [developer.tibber.com](https://developer.tibber.com) and enter it at `http://theorb.local/strompreis`. The token can read your whole Tibber account,
address and consumption included, so give it to nobody. The IronOrb asks only for today's prices and the town, checks
Tibber's certificate before it sends the token, and never shows it again. The green arc over the cheapest hours is left out with Tibber. The settings page itself is plain HTTP in your home network, and
the token is stored unencrypted on the IronOrb: delete it there before you give the device away.

Both fetch only while they are open: Stromnetz at most every 5 minutes, Strompreis at most every
15 minutes (the page moves "now" on by itself). Each has its switch under Settings → Apps and at
`http://theorb.local`.

### 📈 Stocks

Up to four shares, funds or indices (3.1; **Aktien** in German), one per detent of the knob.

<p align="center"><img src="docs/img/aktien-app.jpg" width="820" alt="Three pictures taken from the IronOrb: the DAX at 26,493.64 points, up 0.15 percent, its trading day a green line around the edge; the S&amp;P 500 at 7,393.40 points, down 0.34 percent, its day red and inside the dashed line; and Apple at 343.40 dollars; each with a small chart of the last year"></p>

**The ring is the trading day**, from the opening at the lower left to the close at the lower right, with a
tick at every full hour. The dashed line is yesterday's close: above it the curve grows outwards and is
green, below it falls inwards and is red. The white point is the last price; while the exchange is open, rings of
light spread from it. In the middle stand the price, today's change in per cent and in money (in points for an
index) and a small chart of the last year. Turning the knob lets one curve flow into the next.

**Choose them at `http://theorb.local/aktien`.** Paste the link of the share's page on
[Yahoo Finance](https://finance.yahoo.com). The ISIN works too, as does a link that contains it, or the name.
The page then says what it found, for example *SAP SE, XETRA, 193.16 EUR*. An ISIN can lead to another exchange than the one you
want; Yahoo Finance's link settles that. A German WKN is not accepted.

A new IronOrb starts with the DAX, the S&P 500, MSCI World (the iShares fund EUNL on Xetra, in euros) and Apple.

The IronOrb asks only while the app is open, at most every 15 minutes per share, and not while the exchange is closed
(the last close is fetched once if it is missing). Prices come from Yahoo Finance's chart address, which is not
an official interface: they can be late or stop coming, are for private use and come without guarantee.
The page always shows from when they are.

### 🖨️ 3D printer

What a Bambu Lab printer in your network is printing (3.2; **3D-Drucker** in German). **The swipe and Auto page show it
only while something is being printed**, a pause included. Opened from the app menu at any other time, it says how things
stand: no print running (with the spools), the printer is not reachable, or none is set up yet.

<p align="center"><img src="docs/img/drucker-app.jpg" width="820" alt="Three pictures taken from the IronOrb, in German: a print at 62 percent (sample data) with 1 hour 24 minutes left, a green ring around the edge, four spools of which the orange one is in use, the temperatures, the fans, the file name and layer 149 of 240; the page with no print running, the printer ready; and the page with the printer not reachable"></p>

The green strand around the glass is the progress, its end still molten. Inside it: the
percentage, the time left and when it will be done, the four spools of the AMS in their real colours, with the one in use
turning, the temperatures of nozzle and bed, the fans, the file and the layer. If a print ends while you are looking,
the page says so until you leave it.

**Set it up at `http://theorb.local/drucker`** with the printer's IP address and its access code; the printer shows both in
its settings under WLAN or Network. The IronOrb usually finds the serial number by itself. It talks to the printer directly
(MQTT over TLS, port 8883), without the Bambu cloud and without an account, and it only reads: nothing in the app
can start, stop or change a print. While the radio plays, the printer is not asked.

The protocol was worked out by the community; [BambuHelper](https://github.com/Keralots/BambuHelper) by Rafał Stolarek
was the reference. The code here is the IronOrb's own.

### 🎙 Podcast notice

When a chosen podcast publishes a new episode, the IronOrb puts up the podcast's picture, the
episode's title, date and length and an OK button over whatever app is showing, with a sound when
sound is on and night mode is not. It stays until you press the knob or tap it. Set the feed (RSS)
at `http://theorb.local/podcast` (a new IronOrb starts with Apfelfunk, 2.47.1), which also shows the newest episode and can put it up again as a
test. The IronOrb reads only the newest episode, every 4 hours, and stops at the first `</item>`, so a
2 MB feed costs about 7 KB.

<p align="center"><img src="docs/img/podcast-preview.jpg" width="640" alt="The podcast notice on the IronOrb: the Apfelfunk picture, NEUE FOLGE, the episode title, podcast, date and length, and a gold OK button; beside it the settings page at theorb.local/podcast with the feed address, the newest episode and a button to show it again"></p>

### ⏰ Alarm

A daily alarm, set to the quarter hour (2.46). At the set time the IronOrb puts up the time and an OK
button over whatever app is showing, wakes the screen and sounds an alarm signal for a minute,
**in night mode and with sound off too**: it is the one sound that ignores both. OK (press the knob
or tap the glass) ends it; after a minute the signal stops and the notice stays until it is answered.
Set it under **Alarm** in the app menu, beside Settings (push *Time*, turn a quarter hour per step, push), or at
`http://theorb.local/alarm`, which has a button to try it.

The signal is a rising four-note marimba figure that starts softly and reaches full volume after
half a minute, never below 60 %. While the alarm is set, **a small bell sits on the dial**, drawn in
each theme's own style: under the date window on the Tagesring, Adventsring and Apfelfunk, on a
little plate like the date window on Sauerland, Lüneburg and Rheintal, and on an enamel disc at
six on RustyIron. It glows with the hands' lume on the night dials and goes away when the alarm is
switched off.

### ℹ️ Info

**Info** in the app menu, between Alarm and Settings, shows the firmware version and the IronOrb's IP
address in large type, and below them `theorb.local`, the WiFi with its signal strength and the
theme being worn. It updates while it is open, so a reconnect shows the new address at once.

## 🎨 Themes

A theme dresses every app: the clock's dial and hands, the flight tracker's map and aircraft, the
menus, the Forecast, the globe, the fonts and colours. Ten are made for this fork, each a
folder under [`themes/`](themes/) and each drawn by a script in [`tools/`](tools/), so any of
them can be rebuilt or changed.

<p align="center"><img src="docs/img/themes-overview.jpg" width="900" alt="Overview of the ten themes, three screens each (clock, flight radar, splash) and a fourth, the clock at night, for the nine themes with a night dial: Tagesring in orange, blue, petrol and wine red, at night the northern sky with green lume; the green Adventsring with reindeer on the radar, at night Santa's sleigh over a snowed-in village; RustyIron with a rusty clock on tread plate, at night a fire burning behind the gears and the bezel glowing; Apfelfunk with frosted glass over red light, at night silver glass before a night sky; Sauerland with slate and hills, Lüneburg with brick gables over the Ilmenau and Rheintal with the Drachenfels across the Rhine, each at night under stars with lit windows"></p>
<p align="center"><sub>Rendered from each theme's own art and style files by <code>tools/theme_overview.py</code>; the bezel, the time and the aircraft positions are staged.</sub></p>

| Theme | What it looks like | Night dial |
|---|---|:-:|
| **Tagesring** ([`techtobi`](themes/techtobi/)) | The chronometer: brass and orange, a 24-hour day ring, a swinging balance wheel at 9, an Iron Orbit start screen | 🌙 the northern sky, the Pole Star at the centre, lume |
| **Tagesring Blau / Petrol / Weinrot** | The same watch in midnight blue, deep petrol and wine red with gold | 🌙 the same sky |
| **Adventsring** ([`advent`](themes/advent/)) | Fir green and snow, a gold star, holly; aircraft fly as reindeer, Santa's sleigh and Rudolph | 🌙 Christmas Eve: the sleigh over a snowed-in village |
| **RustyIron** ([`rustyiron`](themes/rustyiron/)) | A rusty works clock on tread plate with a turning gear train, vintage aircraft on an old chart, an antique globe | 🌙 a fire behind the gears, a glowing bezel, the seconds dial lit from behind (2.44.1) |
| **Apfelfunk** ([`funk-hell`](themes/funk-hell/)) | Frosted glass over soft red light in the style of iOS (until 2.44 Funk Hell and Funk Dunkel) | 🌙 silver glass before a night sky, on every screen |
| **Sauerland** ([`sauerland`](themes/sauerland/)) | The hills at dawn in a ring of fish-scale slate, the Astenturm, Fachwerk and heather; dark hiking maps | 🌙 tower light blinks |
| **Lüneburg** ([`lueneburg`](themes/lueneburg/)) | The Stintmarkt's brick gables and the Old Crane mirrored in the Ilmenau, a ring of Gothic brick with salt crystals | 🌙 |
| **Rheintal** ([`rheintal`](themes/rheintal/)) | Across the Rhine to the Drachenfels, Schloss Drachenburg and the Siebengebirge, a ring of Drachenfels trachyte, the date on a Rhine kilometre board | 🌙 fairway buoy blinks |

<details>
<summary><b>More pictures: Tagesring Blau and the Adventsring</b></summary>

<p align="center"><img src="docs/img/tagesring-blau.jpg" width="720" alt="Tagesring Blau: clock, flight tracker, menu and start screen in blue"></p>

<p align="center">
  <img src="docs/img/advent-clock.jpg" width="203" alt="Adventsring clock: a fir-green chronometer dial with snowfall, a gold star at 12, a snowflake swinging in the window and a red second hand">
  <img src="docs/img/advent-flight.jpg" width="203" alt="Adventsring flight tracker: aircraft drawn as reindeer, Santa's sleigh and Rudolph over the map">
  <img src="docs/img/advent-classes.jpg" width="203" alt="Who is flying: reindeer for light to narrow-body aircraft, Santa's sleigh for wide-bodies, Rudolph for helicopters">
  <img src="docs/img/advent-forecast.jpg" width="203" alt="Adventsring forecast: 2 degrees and sunny in Berlin, a reindeer leaping past the temperature in a golden glow, holly at the bottom">
</p>
</details>

**Installing themes.** All of them sit on the card side by side (at most 16); choose one under
Settings → Theme. Three ways to get them there:

1. **The install page** <https://techtobi83.github.io/orb-os/>, part **Designs aufspielen**: tick
   the themes, click **Aufspielen**, and they go onto the SD card over the USB cable. It also lists
   what is on the IronOrb, to switch to a theme or delete one.
2. **Over WiFi:** every release carries each theme as an `.orb` file. Open
   `http://theorb.local/install`, choose the file, press **Wear**.
3. **By hand:** copy a folder from [`themes/`](themes/) to `/themes/` on the card.

The first start after a theme change takes about 20 seconds while the artwork is prepared in
flash; after that switching is instant for as long as it stays there.

## 🛒 What you need to buy

The first step: seven parts, some of which you may already have, and a printed shell. Only the board cannot
be replaced by something similar.

| | Part | What to look for | Where |
|:-:|---|---|---|
| 1 | **Display board**<br>Waveshare ESP32-S3-Touch-AMOLED-1.75 | The round 1.75 inch touch display with the processor, WiFi and microSD slot on its back; a small speaker comes with it. Take the plain version **without case and GPS**. Waveshare sells several similar round boards that do not work, so compare the name | [Amazon.de](https://www.amazon.de/dp/B0F7XTJ1ZL) |
| 2 | **Rotary encoder with push button**<br>KY-040 | The knob: turning chooses, pushing selects. One is enough, the link is a pack of four | [Amazon.de](https://www.amazon.de/dp/B0GGNSTQK2) |
| 3 | **Jumper wires** | Five wires, **male to female**, join the encoder to the board. The set has 20 cm wires of all three kinds; leave five joined as a flat ribbon, which is easier to fit into the shell | [Amazon.de](https://www.amazon.de/dp/B01EV70C78) |
| 4 | **microSD card** | For the themes. **32 GB or smaller**, formatted as FAT32; larger cards usually come as exFAT, which the IronOrb does not read. 4 GB is plenty | any shop |
| 5 | **USB-C cable** | It has to be a **data cable**. With a charging cable the IronOrb runs, but the computer does not find it | any shop |
| 6 | **USB power supply** | Any ordinary phone charger, 1 A is enough | any shop |
| 7 | **3D-printed shell and knob** | Print them yourself or have them printed; the files are free to download | [MakerWorld](https://makerworld.com/de/models/3301375-the-orb-live-flight-tracker-clock-and-news#profileId-3811729) |

The Amazon links are plain links to the German shop, without commission.

**Connecting the encoder** to the board's 8-pin header, before the first start:

<p align="center"><img src="docs/img/wiring-knob.png" width="700" alt="Wiring diagram: the encoder's CLK goes to IO18, DT to IO17, SW to IO16, plus to 3V3 and GND to GND on the board's 8-pin header, seen from behind; VBUS at the end of the header is crossed out"></p>

| Encoder | Board |
|---|---|
| `CLK` | GPIO 18 |
| `DT` | GPIO 17 |
| `SW` | GPIO 16 |
| `+` | **3V3** (not VBUS: that is 5 V and can damage the board) |
| `GND` | GND |

**Putting it together:** Zion Brock shows every step in his video
[Build the Orb: assembling the Orb](https://youtu.be/SqwWRvzg2K4) on YouTube.

Then go on with this fork's firmware, as described next:

## 🚀 Install on a new IronOrb

**You need:** the IronOrb ([the parts](#-what-you-need-to-buy)) with a microSD card in it, a USB-C
**data** cable, and a computer with **Chrome or Edge**. Nothing to install.

1. **Flash the firmware.** Open <https://techtobi83.github.io/orb-os/>, connect the IronOrb, click
   **IronOrb aktualisieren**, pick the port (`USB JTAG/serial debug unit`), **Connect**, and wait for
   **Fertig**. The IronOrb restarts by itself. If the port does not appear, hold the **BOOT** button,
   tap **RESET**, release BOOT and try again.
2. **WiFi.** On its first start the IronOrb says *IronOrb needs WiFi* and offers two ways:
   - **Choose a network here:** turn to your network, push, then type the password with the knob
     (turn to a key, push to enter it, **OK** connects).
   - **Use my phone instead:** join the network **IronOrb Setup** with your phone; a page opens by
     itself where you pick your network and type the password.

   Once connected the IronOrb finds its location from your internet address and restarts.
3. **Open the web interface.** On a phone or computer on the same WiFi, open
   **`http://theorb.local`** (or the IronOrb's IP address from your router). Keep it as a bookmark:
   it shows the IronOrb's apps with their switches, the Theme manager and a short how-to.
4. **Check the location.** The town it found is shown on the clock and the weather apps. To set
   it exactly: Settings → Location → **Search city** on the IronOrb, or tap the map at
   `http://theorb.local/legacy`.
5. **Language.** Settings → Language (or **Sprache** on `theorb.local`) → English or Deutsch.
6. **Themes.** Back on the install page, **Designs aufspielen**: tick the themes you like and click
   **Aufspielen**, then choose one to wear. (Or later over WiFi, see [Themes](#-themes).)
7. **Optional apps.** Livestream and MeshCore start switched off, because they need your camera
   address or repeater first. Set those on the [web interface](#-the-web-interface), where each
   app's page has its on/off switch (or Settings → Apps on the IronOrb).

That is it. Everything else, from night mode to the flight tracker's range, can be changed later
on the IronOrb or in the browser.

### Updating later

The IronOrb asks GitHub once a day whether there is a newer release and says so under
**Settings → Check for update** and on its web page. To install it, open the
[install page](https://techtobi83.github.io/orb-os/) again and click **IronOrb aktualisieren**.
**WiFi, settings and themes are kept**: the page writes only the bootloader, the partition table
and the app, erases nothing else, and checks every piece against the MD5 the IronOrb computes. It is a
small page of its own on [esptool-js](https://github.com/espressif/esptool-js) (`tools/pages/`,
published by `tools/publish-pages.py`), not ESP Web Tools, which wipes the whole chip on every
install of a device like the IronOrb.

The IronOrb cannot update itself over WiFi: this build has one app slot, the second holds theme art.

### Install this fork by hand

1. **Download** from the [latest release](https://github.com/Techtobi83/orb-os/releases/latest),
   under *Assets*: `orb-os-<version>-full.bin`, and the `.orb` files of the themes you want.
2. **Flash in the browser:** open Espressif's web flasher at
   <https://espressif.github.io/esptool-js/>, plug the IronOrb in, click **Connect** and pick its port.
   Set *Flash Address* to **`0x0`**, choose `orb-os-<version>-full.bin`, click **Program**, and wait
   a minute or two. The IronOrb restarts and asks for WiFi.
3. **Themes:** once the IronOrb is on WiFi, open **`http://theorb.local/install`**, click **Choose a
   .orb file** and pick the theme's `.orb`; then press **Wear**.

Good to know:
- The full image **erases WiFi and settings**; set them up once afterwards. To update later
  without losing them, use the install page, or flash `orb-os-<version>-app.bin` at **`0x10000`**.
- From the command line: `esptool.py --chip esp32s3 write_flash 0x0 orb-os-<version>-full.bin`.
- **Screen stays black after flashing?** If the serial log (115200 baud, e.g. the web flasher's
  *Console*) repeats `ets_loader.c 78` and `TG0WDT_SYS_RST`, your board's flash chip does not take
  the faster QIO mode. Click **Erase Flash**, then flash `orb-os-<version>-full-dio.bin` at
  **`0x0`**: the same firmware in DIO mode, no difference in use. The install page always writes
  the DIO bootloader.
- **Do not update from Orb Studio**: its flasher would replace this fork with Zion's firmware.
  Flashing Zion's firmware the same way takes you back at any time.

## 🌐 The web interface

Open **`http://theorb.local`** in any browser on the same WiFi (if that name does not open, for
example on some Android phones, use the IronOrb's IP address from your router's device list). Most of
what is fiddly with a knob is a form here, and changes apply at once. The pages follow the IronOrb's
language (2.45), share the start page's light look, and the start page is ordered in two groups:
**Apps** and **Device** (Theme manager, language, night mode, WiFi, firmware update).

<p align="center"><img src="docs/img/web-ui.jpg" width="760" alt="Three pages of the IronOrb's web interface: the start page with firmware, theme and address, the Apps group with every app and whether it is on or off, the Device group with Theme manager, language, alarm, night mode, WiFi and firmware update, and the how-to; the Radio page with its on/off switch and three stations; and the night mode page with mode, night from and night until"></p>
<p align="center"><sub>Example values; the address is made up.</sub></p>

| Page | What you set there |
|---|---|
| **`/`** start page | Firmware, theme being worn, address, whether an update is out; every app with on/off, then the Theme manager and the IronOrb's own pages |
| **`/app?s=…`** | An app's page: its on/off switch and what it does (Clock, Flight radar with a link to its settings, Weather radar, Forecast, Earth, Satellite manager) |
| **`/legacy`** flight tracker and device | **Your location** (tap the map or drag the pin), range, time zone, brightness, when the screen dims, sweep, airports, ground traffic, minimum altitude, military only, aircraft symbols by size, trail length, most aircraft on screen, large text, screen rotation, units, volume, alerts (new aircraft, emergencies, proximity) with a test ping, and WiFi reset |
| **`/install`** Theme manager | Install a theme from an `.orb` file, wear or delete themes on the card |
| **`/language`** | English or Deutsch, for the IronOrb and these pages (restarts the IronOrb) |
| **`/aktien`** | The Stocks app: on/off and its up to four shares, funds or indices, by link, ISIN or name (3.1) |
| **`/drucker`** | The 3D printer app: on/off, the printer's IP address and access code (3.2) |
| **`/alarm`** | The alarm: on/off, the time to the quarter hour, and a button to ring it now (2.46) |
| **`/night`** | Night mode: off, by the clock, or always, and the hours (2.43) |
| **`/network`** | See the current WiFi, search for networks and move the IronOrb to another one. It tries the new one for up to 20 s and saves it only if it connected, otherwise it goes back by itself and says why |
| **`/livestream`** | The Livestream app: on/off and the camera address |
| **`/radio`** | The Radio app: on/off and up to three stations, each a name and a stream address (2.47) |
| **`/meshcore`** | The MeshCore app: on/off and which repeater it shows |
| **`/podcast`** Podcast info | The new-episode notice: on/off, the podcast feed, and a test button |
| **`/updatecheck`** | Ask GitHub now whether there is a newer firmware, with the way to install it |
| **`/health`** | A readout of memory, WiFi and uptime, for when something seems wrong (not linked from the start page) |

## ⚙️ Settings on the IronOrb

Open Settings from the app menu; turn to choose, push to enter, *Back* to leave.

| Entry | What is in it |
|---|---|
| **Apps** | Every app on or off (2.45). An app that is off is not in the menu and rests: no downloads in the background, and with the Flight Tracker off no special alert. The IronOrb starts on the first app that is on, so with the Clock off it starts on the next one. One app always stays on |
| **Display** | Screen timeout, Auto page (move to the next app after a quiet time), **Night mode** (off, by the clock, on) with **Night from / Night until** (push, turn to the hour, push), Brightness |
| **Location** | Current location (from your internet address), Search city (type with the knob), Recent cities |
| **Sound** | Radar sounds, Special alert, hourly chime and which one, Volume |
| **Units** | Auto, metric or imperial for the weather apps |
| **Range** | The flight tracker's range |
| **Livestream** | The camera URL (typed with the knob) |
| **MeshCore** | Where the node is set |
| **Podcast notice** | On or off; the feed is set in the browser |
| **WiFi** | Scan and join a network; remembers the last three and moves to the strongest in range |
| **Theme** | The themes on the card |
| **Language** | English or Deutsch |
| **Check for update** | Ask GitHub now |
| **Reset** | Wipes WiFi and every setting and starts the WiFi setup again, for handing the IronOrb on |

**Night mode** (Display): while active the screen runs at half brightness and the IronOrb is silent, except for the alarm.
*By the clock* runs from the first hour to the second, across midnight too; 22 to 07 is the
default. Also at `http://theorb.local/night`.

### Getting around

Every gesture on the glass:

| Gesture | What it does |
|---|---|
| **Swipe sideways** | The next or previous app. The page follows your finger; let go early and it springs back. Alarm, Info and Settings are at the end of the app menu instead |
| **Pull down** on the upper half | The app menu, like rocking the knob |
| **Rest a finger** | The quick menu: alarm, brightness, volume, night mode and a short help with moving pictures. A tap beside it closes it (3.4, alarm and help since 3.5). Not on Alarm, Info and Settings |
| **Tap an aircraft** (Flight Tracker) | Its card; a tap on empty sky closes it |
| **Tap the Weather radar** | 40 or 160 km around your home (3.4) |
| **Tap the clock** | The sun times open the Forecast, the bell the alarm (3.4) |
| **Follow the ring** (Strompreis) | The price of the hour under your finger (3.4) |
| **Tap the round button** (Radio) | Play and stop |
| **Tap or swipe a notice** | Confirms a new podcast episode or ends the alarm |

And the rest:

- **Rock the knob** (a quick turn back and forth, as far as you like) to open the app menu.
- **Info** in the app menu shows the firmware version, the IronOrb's IP address, its WiFi with signal
  strength and the theme it is wearing (2.46).
- **Auto page** moves to the next app after a chosen quiet time.
- Place names read as the town only; the start screen holds for 5 s.

**Over the USB cable** (115200 baud, lines starting with `?orb`): `night <mode> [from to]`,
`nightart on|off|auto` (try a theme's night pictures by day), `lang`, `wifi`, `special-test` and
the file transfer the install page uses.

## For theme designers

A theme is a folder of artwork and JSON, made in [Orb Studio](https://zionbrock.com/orb) or by a
script like the ones in [`tools/`](tools/). What this fork adds to Zion's theme format:

- **Night pictures** (2.42): `<name>_n.png` beside any picture (the clock plate, the second hand,
  the menu, the Forecast and the other plates) is shown from sunset to sunrise. Background animation
  frames may exist for the night only (`clock_plate_01_n.png`), so a light can blink at night
  alone. Keep names within 23 characters to stay in the flash cache. From 2.44 the Flight
  Tracker and Settings take night pictures too, and `"dayRingNightOpa"` (0-255) in
  `clock_style.json` dims the day ring at night so it does not outshine a night dial.
  `theme.json` may list up to 128 files from 2.44.1 (64 before); over the limit the list is
  dropped and no night picture is ever shown.
- `"alarmIcon"` in `clock_style.json` (2.46): where the alarm bell sits on the dial while the alarm
  is on: `x`, `y`, `size`, `color`, `nightColor`, `shadow`, and optionally a plate behind it
  (`badge` 1 rounded square or 2 disc, `badgeSize`, `badgeFill`, `badgeRim`, `badgeRimW`, with
  `nightBadgeFill` and `nightBadgeRim`). `false` hides it. Without the key the bell sits under the
  date window in its colour, and a dial with no date window shows none.
- `livecam_plate.png` + `livecam_style.json` (`frameR`): the Livestream inside the theme's frame.
- `<asset>_de.png`: a German version of any picture, chosen by Settings → Language.
- `radar_blip_light/small/large/heavy/heli.png` with `"blipClassImages": true`: a picture per
  aircraft size class; `"blipMirrorWest": true` mirrors side-view pictures for a westward track.
- `forecast_plate.png`, `forecast_sun.png`, `forecast_moon.png`: the Forecast's background and its
  sun and moon.
- `bgAnim` with `x` and `y` in `clock_style.json`: animation frames smaller than the dial are tiles
  laid over frame nought at that spot.
- `font_fc_*.bin` for the Forecast, `font_pg_*.bin` for Satellites, MeshCore and Earth,
  `font_date.bin` and `"wdColor"` for the date window.
- `globe.jpg` (768×384, equirectangular, baseline JPEG): the theme's own globe for Earth and
  Satellites; `pageInk`/`pageAccent`/`pageMuted` in `settings_style.json` colour their text.
- Stock app names follow the language unless the theme names its apps.

`tools/theme_overview.py` renders the overview above from the theme files, and
`tools/make-orb-bundles.py` packs every public theme as an `.orb` for the release and the install
page.

<details>
<summary><b>Fixes and changes along the way</b></summary>

**Fixes found on the way**
- **Settings no longer get lost.** The flight tracker's route cache could fill the settings store
  completely, after which every setting changed was silently gone at the next restart. It now
  keeps at most 80 routes and never fills the store.
- **HTTPS where it is needed.** TLS can use PSRAM, and the network task has the stack a handshake
  needs, but only for pages that ask for it (today MeshCore), so the WiFi keeps the memory it
  receives into.
- With nine apps, Settings dropped out of the app menu; the app table now grows with the apps.
- **The clock's English date window** read past the end of its font on Tuesdays and Thursdays.
  Found by **jbat66**. The font now has both languages, and `tools/patch_lvgl.py` corrects that
  check for every font at build time.
- **A frozen screen leaves a trace**: if the screen's loop stops for 8 seconds, the IronOrb prints
  where both cores are stuck to the serial console, without restarting.
- Sweep trails fade in their own colour, not through green; a failed route lookup is retried; the
  weather map has no noisy tiles or stray lines on entry; the sweeping second hand no longer
  crashes the IronOrb when leaving the clock.

**Taken from Zion's repo** (each with its author kept and a note of the original commit):
- Older and smaller SD cards (2 GB and under) are run slower instead of being reported as no card.
- The flight feed over HTTPS from adsb.lol with adsb.fi as a fallback.
- Themes with a long name find their baked art again.
- The IronOrb's web page loads when memory is short, and `/legacy` no longer hangs.
- Rocking the knob opens the app menu however far it is turned, by **Lerxtwood** (2.47.2).

**Compiled out of this build:** News (`NEWS_ENABLED 0`), the stock ticker and the Spy Cam.
</details>

## Hardware

Waveshare **ESP32-S3-Touch-AMOLED-1.75**: ESP32-S3R8 (8 MB PSRAM, 16 MB flash), **CO5300** AMOLED
over QSPI, **CST9217** touch, **QMI8658** IMU, **PCF85063** RTC, **AXP2101** PMIC, **ES8311** audio
+ speaker, microSD. All pins are in [`src/config.h`](src/config.h), taken from the board definition
rather than guessed. The knob is the main interface; the glass takes taps, swipes and a pull-down.

## Build from source

```bash
pio run -e esp32-s3-amoled-175 -t upload     # build + flash over USB-C
pio device monitor -b 115200                  # serial log
```

On a first flash you may need to hold **BOOT** then tap **RESET**. Release images are built with
`src/secrets.h` moved aside and merged as described in the release notes; the install page is
published by `tools/publish-pages.py`.

The whole UI is portable LVGL and also runs on a computer over SDL2 with a virtual knob
(`pio run -e native -t exec`, needs SDL2), reading themes from `sim/sdcard/themes/`, with headless
capture modes (`--themeshot`, `--settingsshot`, …) to check a screen without a photograph.

Settings live in NVS under the `capsuleradar` namespace, which keeps its old name deliberately:
renaming it would make every existing IronOrb look factory reset.

## Livestream in detail

Nothing about a camera is compiled into the firmware, so a fork can be public without publishing
anybody's camera address. Set the URL at `http://theorb.local/livestream`, or on the IronOrb under
Settings → Livestream (turn to a character, push to add it; `DEL`, `OK`, `Back`). It is used at
once; an empty URL clears it.

- `http://` only; there is no TLS on this path.
- An MJPEG stream (`multipart/x-mixed-replace`) whose parts carry `Content-Length`, or a URL that
  returns a single baseline JPEG.
- **Small frames.** 640×360 frames of about 6 KB stalled every few seconds, while 466×262 frames of
  about 3.7 KB at 3 fps ran cleanly. With [go2rtc](https://github.com/AlexxIT/go2rtc):

  ```yaml
  streams:
    garden_orb: "exec:ffmpeg -rtsp_transport tcp -i rtsp://CAMERA/STREAM -an -vf scale=466:262,fps=3 -q:v 28 -f mpjpeg pipe:1"
  ```

  and the IronOrb's URL is `http://GO2RTC_HOST:1984/api/stream.mjpeg?src=garden_orb` (not
  `stream.html`, which is a player page for browsers).

The IronOrb's WiFi signal matters more than the camera: at around -80 dBm the stream stalls and
reconnects. For development, `src/secrets.h` (gitignored; copy
[`src/secrets.example.h`](src/secrets.example.h)) can hold a `LIVECAM_URL` a freshly flashed IronOrb
uses until one is saved.

## Repo layout

```
src/
  config.h            pins, hostname, user agent, tunables, FW_VERSION
  main.cpp            boot, tasks, WiFi/NTP, the web interface
  app_shell.*         the app menu and which screen owns the knob
  input_router.*      one place that decides what a turn, press or swipe means
  clock_view.*        the clock
  radar_view.*        the flight tracker and the weather radar
  forecast_view.*     the Forecast dial
  globe_view.*        the Earth app
  sat_view.*          the Satellites app (SGP4 worker); jwst_ephem.h is its Webb table
  mesh_view.*         the MeshCore app
  livecam_view.*      the Livestream app
  radio.*             the radio stream, MP3 decoding and stations; radio_view.* its screen
  podcast.*           the new-episode notice
  settings_view.*     the settings wheel
  theme_style.*       the theme model, night pictures and THEME_CAPS
  theme_art*.*        decoding theme art and baking it into flash
  orb_link.*          the USB protocol (?orb ...)
  update_check.*      the daily look for a newer release
themes/               the ten public themes
tools/
  theme_*             the scripts that draw each theme
  pages/              the install page (esptool-js), published by publish-pages.py
  make-orb-bundles.py every theme as an .orb, for the release and the install page
  theme_overview.py   the overview picture in this README
docs/                 architecture and the checklist for adding a screen
```

Adding or changing a screen? Read [`docs/adding-a-screen.md`](docs/adding-a-screen.md) first.

## Community ports and forks

- **[Capsule Radar for the Waveshare ESP32-S3-Touch-LCD-2.1](https://github.com/alexzogh/capsule-radar/tree/port/esp32-s3-lcd-21)** by **@alexzogh (STLWarehouse)**: a port of the upstream project to the 2.1" round LCD (ST7701), with double-tap aircraft tracking, an idle clock face, and a busy-airspace query-radius fix that was merged back upstream.

## Data and licence

**Code: [MIT](LICENSE).** Fork it and build on it, keeping the notice.

IronOrb began as a fork of [Quique Tortosa's Capsule Radar](https://github.com/socquique/capsule-radar) and carries his copyright alongside Zion Brock's. See [`LICENSE`](LICENSE) for what came from where.

Aircraft data from **adsb.lol** and **adsb.fi**, free and non-commercial; aircraft photos from
**planespotters.net**. Weather from **Open-Meteo**, rain radar from **RainViewer**, heights from
**Mapzen Terrain Tiles** on AWS (the sources behind them are in [`NOTICE`](NOTICE)), orbits from
**CelesTrak**, the Webb ephemeris from **JPL Horizons**, Earth imagery from **NASA**. First location
from **ip-api.com** and city search from **Open-Meteo**'s geocoding. MeshCore figures from
**CoreScope Mesh Rheinland**. Grid figures and fees by postcode from **stromnetz-live.de**, generation
and exchange prices from Fraunhofer ISE's **Energy-Charts** (Bundesnetzagentur / SMARD.de, CC BY 4.0), hourly exchange prices from **aWATTar** while Energy-Charts is down, a customer's own prices from **Tibber** if they enter their key, share prices from **Yahoo Finance** (unofficial),
Germany's outline from **Natural Earth**, the postcode from **Nominatim**. Map data **© OpenStreetMap contributors**, ODbL, the road map by way of **Protomaps**, credited on the IronOrb's
Info page (app menu) where it cannot be switched off. Theme fonts are SIL OFL, named in each theme's
README.
