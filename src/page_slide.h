#pragma once
// Changing page with the finger (2.49.0): the page follows the finger, the rim of the glass
// lights up where it is touched and bends the picture a little, and the page is loaded only
// after it has arrived. Device only, loop task only.
//
// Nothing here goes through LVGL while it moves. Two finished pictures are shifted straight
// onto the panel: the page as it stands (display::frame()) and the neighbour as it was last
// seen, kept compressed in PSRAM. A page not seen since the start shows its name instead.
#include "touch_swipe.h"
#include <stddef.h>

namespace page_slide {
void begin();                              // once, after display::begin()
// A finger just landed: own the stroke until it lifts. Returns what is left for the caller to
// do (TAP, MENU) or NONE when the stroke was a page change, was nothing, or was not taken.
touch_swipe::Result stroke();
bool step(int dir);                        // the same change without a finger; false = not possible now
void makeRoom(size_t need);                // give the kept pictures back unless this much PSRAM is free
bool snap(uint16_t *dst, int pos, int focus);   // ?orb shot slide P F: the page moved P px, lit at F degrees
void beforeRadar();                        // the weather radar is about to open
// The second core for a moment: fn(arg) starts there now, helpDone() waits for it. false = it is
// busy, do the work yourself. Loop task only.
bool help(void (*fn)(void *), void *arg);
void helpDone();
void setLens(bool on);                     // ?orb slide lens 0|1
}
