#pragma once
// The radar beam, computed per pixel and sent straight to the panel.
//
// The old beam was 25 anti-aliased lines drawn by LVGL over every layer below it, about
// 60 ms a frame. Here LVGL draws the page WITHOUT a beam into display::frame(), and only
// when something on the page changes. The beam is laid over that picture on its way to the
// glass: a table holds every pixel's bearing, and the angle between a pixel and the beam
// decides how bright it glows. Only the wedge that changed is computed and sent.
//
// Device only. All calls come from the loop task.
#include <stdint.h>

namespace radar_fx {
bool wanted();                       // the new beam draws the weather sweep, so the old one must not
bool wantedFlight();                 // the same for the flight radar's
void freeze();                       // leave the beam standing in display::frame() and stop (a page is moving)
void thaw(bool resume);              // take it out of the picture again; resume = the page stayed
bool repaint();                      // the whole glass again, beam included; false = not running
void tick();                         // once per loop(), after LVGL
void keepUp();                       // from inside slow drawing: the beam's next picture, if it is due
bool active();                       // the beam is on the glass right now
void capture(uint16_t *dst);         // the page with the beam as it stands (466x466 RGB565)
void setEnabled(bool on);            // ?orb fx on|off, for comparing with the old beam
void setPeriodMs(uint32_t ms);       // ?orb fx ms N
void demoRain(bool on);              // ?orb fx rain 0|1: painted rain, never real data
struct Stats { uint32_t frames, avgMs, maxMs, workUs, maxWorkUs, px; };
Stats stats(bool reset);
}
