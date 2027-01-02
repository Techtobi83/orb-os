#pragma once
// Strompreis from a Tibber contract (3.6.0), instead of the price worked out from the exchange.
//
// The customer's own key (developer.tibber.com) is typed on the Orb's web page and kept in NVS. It
// opens the whole account, address and consumption included, so it is never sent back to the
// browser, never logged, and goes out only over a connection whose certificate has been checked.
// The Orb asks for today's prices, their currency and the town, and for nothing else.
#include "tibber_parse.h"

namespace tibber {
bool on();                                   // chosen, and there is a key
bool hasKey();
int  keyLength();                            // all the web page tells about it
enum Entry : uint8_t { SAVED, MISSING, TOO_SHORT, TOO_LONG };
// An empty key keeps the old one. What a copy brings along (blanks, line ends, quotes, "Bearer") is dropped;
// `seen` is how many characters were left.
Entry configure(bool use, const char *key, int &seen);
void forget();
Result prices(int today, float *q, bool *qv, char *city, size_t cityLen, bool &quarters);   // network task
}
