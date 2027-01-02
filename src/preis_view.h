#pragma once
#include <lvgl.h>

// "Strompreis" (2.48.0): today's household electricity price where the Orb stands, as it would
// be on a dynamic tariff. One page: the place and the price now above a chart of the day, the
// 24 hours as a ring of bars around it, the cheapest three hours marked.
//
// The postcode is never typed: the network task looks it up once from the Orb's own location
// (OpenStreetMap's Nominatim) and keeps it in NVS until the location moves. Prices come from
// stromnetz-live.de (fees and taxes for that postcode) and Energy-Charts (the exchange price of
// every quarter hour), at most every 15 minutes and only while the page is open.
namespace preisview {
void init();
lv_obj_t *screen();
void onEnter();
void onExit();
// The knob: one detent, one hour, through today; left alone for PREIS_SCRUB_MS it returns to now.
void onTurn(int delta);
// The finger: the ring is a 24-hour dial, so where it is touched is the hour. Same way back to now.
bool onRing(int x, int y);
void touchAt(int x, int y);
void setShown(bool shown);
// Another source has been chosen on the web page (tibber.h): forget the day and ask once at once,
// whether the page is open or not, so the web page can say what came of it.
void sourceChanged();
enum Say { SAY_ASKING, SAY_OK, SAY_KEY, SAY_NO_HOME, SAY_NOT_EURO, SAY_FAIL, SAY_RADIO };
Say say();
bool fetchWanted();
// The network task's half. lat/lon/located: the Orb's location as Settings holds it.
void fetch(double lat, double lon, bool located);
}
