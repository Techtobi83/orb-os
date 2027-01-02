#include "tibber.h"
#include "config.h"
#include "net_fetch.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>

namespace tibber {
namespace {
constexpr size_t KEY_MAX = 1025;
char *s_key = nullptr;                                   // PSRAM, as are the copies: the network task's stack is small
char *room() { return (char *)heap_caps_calloc(1, KEY_MAX, MALLOC_CAP_SPIRAM); }
void drop(char *k) { if (k) { memset(k, 0, KEY_MAX); heap_caps_free(k); } }
bool s_use = false, s_loaded = false;
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;       // the web server writes it, the network task reads it

void load() {
    if (s_loaded) return;
    char *k = room(); bool use = false;
    if (!k) return;
    Preferences p;
    if (p.begin("capsuleradar", true)) {
        if (p.isKey("tbKey")) p.getString("tbKey", k, KEY_MAX);
        use = p.getBool("tbOn", false);
        p.end();
    }
    portENTER_CRITICAL(&s_mux);
    if (!s_loaded) { s_key = k; k = nullptr; s_use = use; s_loaded = true; }
    portEXIT_CRITICAL(&s_mux);
    drop(k);
}

void store(bool use, const char *key) {
    Preferences p;
    if (p.begin("capsuleradar", false)) {
        if (*key) p.putString("tbKey", key); else if (p.isKey("tbKey")) p.remove("tbKey");
        p.putBool("tbOn", use);
        p.end();
    }
    portENTER_CRITICAL(&s_mux);
    if (key != s_key) { memset(s_key, 0, KEY_MAX); strncpy(s_key, key, KEY_MAX - 1); }
    s_use = use;
    portEXIT_CRITICAL(&s_mux);
}
}   // namespace

bool hasKey() { load(); return s_key && s_key[0]; }
int  keyLength() { load(); return s_key ? (int)strlen(s_key) : 0; }
bool on()     { load(); return s_use && s_key && s_key[0]; }

Entry configure(bool use, const char *raw, int &seen) {
    load();
    seen = 0;
    char *k = s_key ? room() : nullptr;
    if (!k) return MISSING;
    size_t n = 0; bool over = false;
    for (const char *c = raw ? raw : ""; *c; ++c) {
        if (*c <= ' ' || *c > '~' || *c == '"' || *c == '\'') continue;   // it goes into a header line: plain characters only
        if (n == 6 && !strncasecmp(k, "Bearer", 6)) n = 0;
        if (n + 1 >= KEY_MAX) { over = true; break; }
        k[n++] = *c;
    }
    k[n] = 0;
    seen = (int)n;
    Entry e = SAVED;
    if (over) e = TOO_LONG;
    else if (n && n < 20) e = TOO_SHORT;
    else if (n) store(use, k);
    else if (use && !s_key[0]) e = MISSING;
    else store(use, s_key);
    drop(k);
    return e;
}

void forget() { load(); if (s_key) store(false, ""); }

Result prices(int today, float *q, bool *qv, char *city, size_t cityLen, bool &quarters) {
    load();
    char *key = s_key ? room() : nullptr;
    if (!key) return NO_ANSWER;
    portENTER_CRITICAL(&s_mux);
    memcpy(key, s_key, KEY_MAX);
    portEXIT_CRITICAL(&s_mux);
    static const char ASK[] = "{\"query\":\"{viewer{homes{address{city} currentSubscription{priceInfo(resolution:QUARTER_HOURLY)"
                              "{today{total currency startsAt}}}}}}\"}";
    uint8_t *body = nullptr; size_t len = 0; int http = 0;
    const bool got = net_post_psram(TIBBER_URL, ORB_USER_AGENT, key, ASK, &body, &len, 131072, 6000, 12000, &http);
    drop(key);
    Result r = http == 401 || http == 403 ? BAD_KEY : NO_ANSWER;
    if (got) {
        r = parse((const char *)body, len, http, today, q, qv, city, cityLen, quarters);
        if (r == NO_ANSWER) {                            // Tibber's own words for it; nothing else of the reply is logged
            JsonDocument doc;
            const DeserializationError e = deserializeJson(doc, (const char *)body, len);
            Serial.printf("[tibber] json %s, data %d, viewer %d, error '%.200s' (%s)\n", e.c_str(), !doc["data"].isNull(), !doc["data"]["viewer"].isNull(),
                          doc["errors"][0]["message"] | "", doc["errors"][0]["extensions"]["code"] | "");
        }
        heap_caps_free(body);
    }
    Serial.printf("[tibber] HTTP %d, %u bytes, result %d\n", http, (unsigned)len, (int)r);
    return r;
}
}   // namespace tibber
