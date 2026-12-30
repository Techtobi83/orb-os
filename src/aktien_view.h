#pragma once
#include <lvgl.h>
#include <stddef.h>

// "Aktien" / "Stocks" (3.1.0): up to four shares, funds or indices, one a detent of the knob.
// The trading day is a ring round the glass, from the opening at the lower left to the close at
// the lower right: above yesterday's close the curve grows outwards and is green, below it falls
// inwards and is red. In the middle the price, today's change and the last year.
//
// Which ones is set at http://theorb.local/aktien with a link, an ISIN or a name; the network
// task looks that up once. Prices: aktien_view.cpp says from where and how often.
namespace aktienview {
constexpr int MAX = 4;
void init();
lv_obj_t *screen();
void onEnter();
void onExit();
void onTurn(int delta);
void setShown(bool shown);

// The web page's half.
enum Say { SAY_OK, SAY_SEARCHING, SAY_LOADING, SAY_NOT_FOUND, SAY_WKN, SAY_NO_ISIN, SAY_NO_ANSWER, SAY_EMPTY };
const char *label(int i);                                    // the owner's own name for it, or ""
const char *symbol(int i);
void set(int i, const char *label, const char *what);        // what: link, ISIN, name or symbol; "" removes it
Say  say(int i, char *found, size_t n);                      // found: "SAP SE, XETRA, 193,16 EUR"

// The network task's half: one request a call.
bool fetchWanted();
void fetch();
}
