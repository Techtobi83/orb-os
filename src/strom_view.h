#pragma once
// "Stromnetz" (2.48.0): Germany's power grid on the round glass. The upper ring is the grid
// frequency (49.8 to 50.2 Hz, the measured value written where 50.0 would be), the lower ring
// the grid load (0 to 80 GW, with a green mark where renewable generation stands against it).
// Page 1, in the middle: the public net generation as renewable against fossil, the largest
// source and the trade across the borders. Turning the knob one detent changes to page 2, the
// generation by source as bars, and back.
//
// Data: stromnetz-live.de (frequency, load, trade, CO2) and Energy-Charts (generation by
// source), fetched by the feed task at most every STROM_REFRESH_MS, only while the page is
// open. The app is switched on and off with the others (Settings > Apps, theorb.local).
#include <lvgl.h>

namespace stromview {
void      init();
lv_obj_t *screen();
void      onEnter();
void      onExit();
void      onTurn(int delta);
void      setShown(bool shown);

// The network side, called from the feed task (core 0), which owns the sockets.
bool      fetchWanted();               // shown, open, and the last try is STROM_REFRESH_MS old
void      fetch();                     // blocking: two small HTTPS GETs
}
