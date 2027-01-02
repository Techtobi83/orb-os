#pragma once
// Tibber's answer, read without anything of the Orb's, so that it can be tested on a PC.
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>

namespace tibber {
enum Result : uint8_t { OK, NO_ANSWER, BAD_KEY, NO_HOME, NOT_EURO, NO_PRICES };

// Today's prices into 96 quarter hours, ct/kWh as the customer pays them. `today` is yyyymmdd.
inline Result parse(const char *body, size_t len, int http, int today, float *q, bool *qv, char *city, size_t cityLen, bool &quarters) {
    if (http == 401 || http == 403) return BAD_KEY;
    JsonDocument doc;
    if (deserializeJson(doc, body, len)) return NO_ANSWER;
    for (JsonObjectConst e : doc["errors"].as<JsonArrayConst>())
        if (!strcmp(e["extensions"]["code"] | "", "UNAUTHENTICATED") ||
            strstr(e["message"] | "", "JWS") || strstr(e["message"] | "", "JWT")) return BAD_KEY;   // a mistyped key: "Invalid Compact JWS", with HTTP 200 (2027-01-02)
    JsonArrayConst homes = doc["data"]["viewer"]["homes"].as<JsonArrayConst>();
    if (homes.isNull()) return NO_ANSWER;
    Result r = NO_HOME;
    for (JsonObjectConst h : homes) {                       // the first home with a contract and prices
        JsonArrayConst day = h["currentSubscription"]["priceInfo"]["today"].as<JsonArrayConst>();
        if (day.isNull()) continue;
        r = NO_PRICES;
        quarters = day.size() > 25;                         // 92 to 100 a day, or 23 to 25 hours
        int n = 0;
        for (JsonObjectConst p : day) {
            int y, mo, d, hh, mm;                           // startsAt carries the home's own clock: 2027-01-02T13:45:00.000+01:00
            if (p["total"].isNull() || sscanf(p["startsAt"] | "", "%d-%d-%dT%d:%d", &y, &mo, &d, &hh, &mm) != 5) continue;
            if (y * 10000 + mo * 100 + d != today || hh < 0 || hh > 23 || mm < 0 || mm > 59) continue;
            if (strcmp(p["currency"] | "", "EUR")) return NOT_EURO;
            const int qi = (hh * 60 + mm) / 15;
            for (int k = 0; k < (quarters ? 1 : 4) && qi + k < 96; ++k) { q[qi + k] = p["total"].as<float>() * 100.0f; qv[qi + k] = true; ++n; }
        }
        if (n < 4) continue;
        snprintf(city, cityLen, "%s", h["address"]["city"] | "");
        return OK;
    }
    return r;
}
}   // namespace tibber
