// See update_check.h.
#include "update_check.h"
#include "config.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

namespace update_check {
int compare(const char *a, const char *b) {
    if (*a == 'v' || *a == 'V') ++a;
    if (*b == 'v' || *b == 'V') ++b;
    for (int part = 0; part < 3; ++part) {
        const long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x < y ? -1 : 1;
        if (*a == '.') ++a;
        if (*b == '.') ++b;
    }
    return 0;
}
}

#ifdef ARDUINO
#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include "net_fetch.h"
#include "diag_log.h"

namespace update_check {
namespace {
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
char     s_latest[16] = "";
bool     s_lastOk = false;
volatile bool s_wanted = true;          // once soon after boot
uint32_t s_checkedAt = 0;               // millis() of the last attempt, 0 = none
uint32_t s_nextAt = 60000;              // the first check a minute after boot, when the feeds have settled
}

void status(Status &s) {
    portENTER_CRITICAL(&s_mux);
    memcpy(s.latest, s_latest, sizeof(s.latest));
    s.lastOk = s_lastOk;
    const uint32_t at = s_checkedAt;
    portEXIT_CRITICAL(&s_mux);
    s.newer = s.latest[0] && compare(s.latest, FW_VERSION) > 0;
    s.checking = s_wanted;
    s.lastCheckS = at ? (millis() - at) / 1000 : UINT32_MAX;
}

void checkNow() { s_nextAt = millis(); s_wanted = true; }

bool fetchWanted() {
    if ((int32_t)(millis() - s_nextAt) < 0) return false;
    s_wanted = true;
    return true;
}

void fetch() {
    uint8_t *body = nullptr; size_t len = 0;
    bool ok = false;
    char tag[16] = "";
    {
        NetTlsPermit tls;
        ok = net_fetch_psram("https://api.github.com/repos/" ORB_UPDATE_REPO "/releases/latest",
                             ORB_USER_AGENT, &body, &len, 128 * 1024, 8000, 20000);
    }
    if (ok) {
        JsonDocument filter; filter["tag_name"] = true;
        JsonDocument doc;
        const DeserializationError e = deserializeJson(doc, (const char *)body, len, DeserializationOption::Filter(filter));
        ok = !e && doc["tag_name"].is<const char *>();
        if (ok) {
            const char *t = doc["tag_name"].as<const char *>();
            if (*t == 'v' || *t == 'V') ++t;
            snprintf(tag, sizeof(tag), "%s", t);
        }
    }
    if (body) heap_caps_free(body);
    const uint32_t now = millis();
    portENTER_CRITICAL(&s_mux);
    if (ok) memcpy(s_latest, tag, sizeof(s_latest));
    s_lastOk = ok;
    s_checkedAt = now;
    portEXIT_CRITICAL(&s_mux);
    s_nextAt = now + (ok ? UPDATE_CHECK_EVERY_MS : UPDATE_CHECK_RETRY_MS);
    s_wanted = false;
    Serial.printf("[update] %s: latest %s, running %s\n", ok ? "checked" : "check failed", tag[0] ? tag : "?", FW_VERSION);
    if (ok && compare(tag, FW_VERSION) > 0) diag::log("update: %s available (running %s)", tag, FW_VERSION);
}
}   // namespace update_check

#else   // the simulator: never anything newer
namespace update_check {
void status(Status &s) { memset(&s, 0, sizeof(s)); s.lastCheckS = UINT32_MAX; }
void checkNow() {}
bool fetchWanted() { return false; }
void fetch() {}
}
#endif
