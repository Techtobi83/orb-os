#include "drucker.h"
#include "config.h"
#include "diag_log.h"
#include "net_fetch.h"
#include "radio.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <esp_heap_caps.h>
#include <mbedtls/x509_crt.h>
#include <new>

// The protocol, as the community has worked it out (Keralots/BambuHelper and OpenBambuAPI were the
// references; the code is this project's own): MQTT 3.1.1, user "bblp", the access code as the
// password, reports on device/<serial>/report. The X1 sends everything each time, the P1 and A1
// only what changed, so every report is merged into what is already known, and the full state is
// asked for once after connecting. The serial number is the name in the printer's certificate,
// which saves the owner from typing it.
//
// One connection stays open: that costs the printer less than asking again and again, and a print
// that starts is known at once. It is read by the network task between its other work, because a
// socket needs an internal stack and a task of its own would cost 8 KB of that.

namespace {
using namespace drucker;

constexpr size_t   RX_CAP = 64 * 1024;                      // a full report is 5 to 20 KB, more with several AMS
constexpr uint32_t PING_MS = 25000, DEAD_MS = 80000, KEEP_MS = 5 * 60000;

struct PsramJson : ArduinoJson::Allocator {
    void *allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
    void deallocate(void *p) override { heap_caps_free(p); }
    void *reallocate(void *p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
};
PsramJson s_json;

struct Shared { State pub, work; char ip[48], code[24], serial[24], found[24]; };
Shared *S = nullptr;                                        // PSRAM
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t s_seq = 0, s_cfg = 0;
volatile int  s_demoSay = 0;
volatile bool s_shown = true, s_demo = false, s_poke = false;
volatile Say  s_say = SAY_NOT_SET;

WiFiClientSecure *s_c = nullptr;
uint8_t *s_rx = nullptr;
size_t   s_len = 0, s_skip = 0;
uint32_t s_nextTry = 0, s_lastRx = 0, s_lastPing = 0, s_upSince = 0, s_usedCfg = 0, s_reports = 0;
int      s_fails = 0;
volatile uint32_t s_grace = 0;

void copy(char *to, size_t n, const char *from) { snprintf(to, n, "%s", from ? from : ""); }

// ---- the report ----
bool num(JsonVariantConst v, float &out) {
    if (v.is<float>()) { out = v.as<float>(); return true; }
    if (v.is<const char *>()) { const char *s = v.as<const char *>(); char *e; const float f = strtof(s, &e); if (e != s) { out = f; return true; } }
    return false;
}
bool num(JsonVariantConst v, int &out) { float f; if (!num(v, f)) return false; out = (int)f; return true; }

void tray(JsonObjectConst o, Tray &t) {
    if (!o["tray_type"].is<const char *>()) { if (o.size() <= 1) t = Tray(); return; }   // only its number left: taken out
    copy(t.type, sizeof(t.type), o["tray_type"]);
    t.there = t.type[0] != 0;
    const char *c = o["tray_color"] | "";
    if (strlen(c) < 6) c = o["cols"][0] | "";
    if (strlen(c) >= 6) {
        const uint32_t v = strtoul(c, nullptr, 16);         // RRGGBBAA; alpha 0 = never set
        const bool a = strlen(c) >= 8;
        t.rgb = a ? v >> 8 : v; t.colored = !a || (v & 255) != 0;
    }
}

void filter(JsonDocument &f) {
    JsonObject p = f["print"].to<JsonObject>();
    for (const char *k : { "gcode_state", "mc_percent", "mc_remaining_time", "layer_num", "total_layer_num", "stg_cur", "nozzle_temper",
                           "nozzle_target_temper", "bed_temper", "bed_target_temper", "subtask_name", "gcode_file", "cooling_fan_speed",
                           "big_fan1_speed", "print_error" }) p[k] = true;
    JsonObject d = p["device"].to<JsonObject>();
    d["extruder"]["state"] = true;
    for (const char *k : { "id", "temp", "snow" }) d["extruder"]["info"][0][k] = true;
    p["ams"]["tray_now"] = true;
    p["ams"]["ams"][0]["id"] = true;
    for (const char *k : { "id", "tray_type", "tray_color", "cols", "remain" }) { p["ams"]["ams"][0]["tray"][0][k] = true; p["vt_tray"][k] = true; p["vir_slot"][0][k] = true; }
}

bool merge(const char *json, size_t n) {
    static JsonDocument *s_filter = nullptr;
    if (!s_filter) { void *m = heap_caps_malloc(sizeof(JsonDocument), MALLOC_CAP_SPIRAM); if (!m) return false; s_filter = new (m) JsonDocument(&s_json); filter(*s_filter); }
    JsonDocument doc(&s_json);
    if (deserializeJson(doc, json, n, DeserializationOption::Filter(*s_filter), DeserializationOption::NestingLimit(14))) return false;
    JsonObjectConst p = doc["print"];
    if (p.isNull() || !p.size()) return false;
    State &s = S->work;
    if (const char *g = p["gcode_state"]) {
        const Job was = s.job;
        s.job = !strcmp(g, "RUNNING") ? RUNNING : !strcmp(g, "PAUSE") ? PAUSE : !strcmp(g, "PREPARE") || !strcmp(g, "SLICING") ? PREPARE
              : !strcmp(g, "FINISH") ? FINISH : !strcmp(g, "FAILED") ? FAILED : IDLE;
        if (!s.known || was != s.job) Serial.printf("[drucker] %s\n", g);
        s.known = true;
    }
    num(p["mc_percent"], s.percent); num(p["mc_remaining_time"], s.remain);
    num(p["layer_num"], s.layer); num(p["total_layer_num"], s.layers);
    num(p["stg_cur"], s.stage);
    num(p["bed_temper"], s.bed); num(p["bed_target_temper"], s.bedTo);
    int i;
    if (const char *t = p["subtask_name"]) copy(s.name, sizeof(s.name), t);
    if (!s.name[0]) if (const char *t = p["gcode_file"]) { const char *b = strrchr(t, '/'); copy(s.name, sizeof(s.name), b ? b + 1 : t); }
    if (num(p["cooling_fan_speed"], i)) s.fanPart = (int8_t)(constrain(i, 0, 15) * 100 / 15);
    if (num(p["big_fan1_speed"], i))    s.fanAux  = (int8_t)(constrain(i, 0, 15) * 100 / 15);
    if (p["print_error"].is<uint32_t>()) s.error = p["print_error"];

    // The nozzle. With two of them the plain figures belong to the one at rest.
    JsonObjectConst ex = p["device"]["extruder"];
    JsonArrayConst info = ex["info"];
    static bool two = false; static int nozzle = 0;
    if (info.size() >= 2) two = true;
    if (two && ex["state"].is<uint32_t>()) nozzle = (ex["state"].as<uint32_t>() >> 4) & 15;
    if (!two) { num(p["nozzle_temper"], s.nozzle); num(p["nozzle_target_temper"], s.nozzleTo); }
    bool snow = false;
    for (JsonObjectConst e : info) {
        if ((e["id"] | 0) != (two ? nozzle : 0)) continue;
        if (two && e["temp"].is<uint32_t>()) { const uint32_t t = e["temp"]; s.nozzle = t & 0xFFFF; s.nozzleTo = t >> 16; }
        if (e["snow"].is<uint32_t>()) {
            const uint32_t w = e["snow"];
            s.nowUnit = w == 0xFF ? 255 : (w >> 8) & 255; s.nowTray = w & 255; snow = true;
            if (s.nowUnit == 255 && s.nowTray == 254) s.nowUnit = 254;
        }
    }
    // The spools.
    JsonObjectConst a = p["ams"];
    for (JsonObjectConst u : a["ams"].as<JsonArrayConst>()) {
        if (!num(u["id"], i)) continue;
        int k = 0;
        while (k < s.units && s.unitId[k] != i) ++k;
        if (k == s.units) { if (k == UNITS) continue; s.unitId[k] = (uint8_t)i; ++s.units; }
        for (JsonObjectConst t : u["tray"].as<JsonArrayConst>()) if (num(t["id"], i) && i >= 0 && i < 4) tray(t, s.tray[k][i]);
    }
    if (!p["vt_tray"].isNull()) tray(p["vt_tray"], s.ext);
    else if (p["vir_slot"].size()) tray(p["vir_slot"][0], s.ext);
    if (!snow && !two && num(a["tray_now"], i)) {
        if (i >= 254) { s.nowUnit = i; s.nowTray = 0; }
        else if (i >= 128) { s.nowUnit = i; s.nowTray = 0; }  // an AMS HT holds one spool
        else { s.nowUnit = i >> 2; s.nowTray = i & 3; }
    }
    s.atMs = millis(); if (!s.atMs) s.atMs = 1;
    portENTER_CRITICAL(&s_mux);
    S->pub = s; s_seq = s_seq + 1;
    portEXIT_CRITICAL(&s_mux);
    ++s_reports;
    return true;
}

// ---- MQTT ----
void put16(uint8_t *&p, size_t v) { *p++ = (uint8_t)(v >> 8); *p++ = (uint8_t)v; }
void puts_(uint8_t *&p, const char *s) { const size_t n = strlen(s); put16(p, n); memcpy(p, s, n); p += n; }
bool packet(uint8_t type, const uint8_t *body, size_t n) {
    uint8_t out[300];
    if (n > 256) return false;
    uint8_t *p = out;
    *p++ = type;
    size_t r = n;
    do { uint8_t b = r & 127; r >>= 7; if (r) b |= 128; *p++ = b; } while (r);
    memcpy(p, body, n);
    return s_c->write(out, (p - out) + n) == (size_t)(p - out) + n;
}

void close_(const char *why) {
    if (s_c) {
        NetTlsPermit tls;
        s_c->stop(); delete s_c; s_c = nullptr;
        if (why) { Serial.printf("[drucker] closed: %s, %lu reports\n", why, (unsigned long)s_reports); diag::log("drucker: %s", why); }
    }
    heap_caps_free(s_rx); s_rx = nullptr; s_len = s_skip = 0;
}

// The complete packets in the buffer. Returns the type of the last one, 0 if there was none; the
// connection's answer goes to *rc.
int packets(int *rc) {
    int last = 0;
    for (;;) {
        size_t rl = 0, h = 1; int sh = 0; bool whole = false;
        while (h < s_len && h < 5) { rl |= (size_t)(s_rx[h] & 127) << sh; sh += 7; if (!(s_rx[h++] & 128)) { whole = true; break; } }
        if (!whole) { if (h >= 5) return -1; return last; }  // not MQTT
        const size_t all = h + rl;
        if (all > RX_CAP - 1) { s_skip = all - s_len; s_len = 0; Serial.printf("[drucker] a report of %u bytes left out\n", (unsigned)all); return last; }
        if (s_len < all) return last;
        last = s_rx[0] & 0xF0;
        if (last == 0x20 && rl >= 2 && rc) *rc = s_rx[h + 1];
        if (last == 0x30 && rl > 2) {
            size_t at = 2 + ((size_t)s_rx[h] << 8 | s_rx[h + 1]);
            if (s_rx[0] & 0x06) at += 2;
            if (at < rl) merge((const char *)s_rx + h + at, rl - at);
        }
        memmove(s_rx, s_rx + all, s_len - all);
        s_len -= all;
    }
}

// What has arrived, for a moment. false = the connection is gone or talks nonsense.
bool pump(uint32_t ms, int *rc, int *got) {
    const uint32_t t0 = millis();
    do {
        const int a = s_c->available();
        if (a < 0) return false;
        if (!a) { if (!s_c->connected()) return false; break; }
        const int n = s_c->read(s_rx + s_len, min((size_t)a, RX_CAP - s_len));
        if (n <= 0) return n == 0;
        s_lastRx = millis();
        if (s_skip) { const size_t k = min(s_skip, (size_t)n); s_skip -= k; memmove(s_rx, s_rx + k, n - k); s_len = n - k; }
        else s_len += n;
        const int g = packets(rc);
        if (g < 0) return false;
        if (g && got) *got = g;
    } while (millis() - t0 < ms);
    return true;
}

bool cn(char *out, size_t n) {
    out[0] = 0;
    const mbedtls_x509_crt *crt = s_c->getPeerCertificate();
    for (const mbedtls_x509_name *a = crt ? &crt->subject : nullptr; a; a = a->next)
        if (a->oid.p && a->oid.len == 3 && !memcmp(a->oid.p, "\x55\x04\x03", 3) && a->val.len < n) { memcpy(out, a->val.p, a->val.len); out[a->val.len] = 0; }
    // A serial number is capitals and digits, 15 of them so far. Anything else is not a Bambu printer.
    if (strlen(out) < 10) out[0] = 0;
    for (const char *p = out; *p; ++p) if (!isalnum((uint8_t)*p)) { out[0] = 0; break; }
    return out[0] != 0;
}

void later(uint32_t ms) { s_nextTry = millis() + ms; if (!s_nextTry) s_nextTry = 1; }

void connect_() {
    char ip[48], code[24], serial[24];
    portENTER_CRITICAL(&s_mux);
    memcpy(ip, S->ip, sizeof(ip)); memcpy(code, S->code, sizeof(code)); memcpy(serial, S->serial, sizeof(serial));
    portEXIT_CRITICAL(&s_mux);
    const uint32_t t0 = millis(), heap = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    if (s_say == SAY_NOT_SET) s_say = SAY_CONNECTING;       // else what the last try found stands until this one is through
    auto fail = [&](Say w, const char *t) {
        close_(nullptr);
        // Said once, not at every try: a printer that is switched off is no fault.
        if (s_say != w || !s_fails) { if (!s_fails) Serial.printf("[drucker] %s after %lu ms\n", t, (unsigned long)(millis() - t0)); }
        ++s_fails; s_say = w;
        later(w == SAY_CODE ? 300000 : s_fails < 3 ? 15000 : 60000);
    };
    s_rx = (uint8_t *)heap_caps_malloc(RX_CAP, MALLOC_CAP_SPIRAM);
    s_c = new (std::nothrow) WiFiClientSecure();
    if (!s_rx || !s_c) { fail(SAY_UNREACHABLE, "no memory"); return; }
    s_c->setInsecure();                                     // the printer signs its own certificate
    s_c->setHandshakeTimeout(6);
    if (!s_c->connect(ip, 8883, 2500)) { fail(SAY_UNREACHABLE, "no answer"); return; }
    char name[24];
    if (cn(name, sizeof(name))) { portENTER_CRITICAL(&s_mux); memcpy(S->found, name, sizeof(name)); portEXIT_CRITICAL(&s_mux); if (!serial[0]) memcpy(serial, name, sizeof(name)); }
    if (!serial[0]) { fail(SAY_NO_SERIAL, "no serial number in the certificate"); return; }

    uint8_t b[256], *p = b;
    puts_(p, "MQTT"); *p++ = 4; *p++ = 0xC2; put16(p, 60);  // 3.1.1; user, password, clean session; keep alive 60 s
    char id[24]; snprintf(id, sizeof(id), "ironorb-%06lx", (unsigned long)(ESP.getEfuseMac() >> 24 & 0xFFFFFF));
    puts_(p, id); puts_(p, "bblp"); puts_(p, code);
    s_lastRx = millis();
    int rc = -1;
    bool ok = packet(0x10, b, p - b);
    while (ok && rc < 0 && millis() - s_lastRx < 5000) { ok = pump(50, &rc, nullptr); if (rc < 0) delay(20); }
    if (rc == 4 || rc == 5) { fail(SAY_CODE, "the access code was refused"); return; }
    if (rc != 0) { fail(SAY_UNREACHABLE, "no MQTT answer"); return; }

    char topic[48];
    p = b; put16(p, 1); snprintf(topic, sizeof(topic), "device/%s/report", serial); puts_(p, topic); *p++ = 0;
    ok = packet(0x82, b, p - b);
    p = b; snprintf(topic, sizeof(topic), "device/%s/request", serial); puts_(p, topic);
    const char *ask = "{\"pushing\":{\"sequence_id\":\"1\",\"command\":\"pushall\",\"version\":1,\"push_target\":1}}";
    memcpy(p, ask, strlen(ask)); p += strlen(ask);
    ok = ok && packet(0x30, b, p - b);
    if (!ok) { fail(SAY_UNREACHABLE, "lost while asking"); return; }
    s_fails = 0; s_reports = 0; s_upSince = s_lastRx = s_lastPing = millis();
    Serial.printf("[drucker] connected in %lu ms, %d bytes of internal RAM\n", (unsigned long)(millis() - t0), (int)heap - (int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    diag::log("drucker: connected");
}
}  // namespace

namespace drucker {

void begin() {
    void *m = heap_caps_calloc(1, sizeof(Shared), MALLOC_CAP_SPIRAM);
    if (!m) return;
    S = new (m) Shared();
    S->work.fanPart = S->work.fanAux = -1; S->work.nowUnit = 255; S->work.stage = -1; S->work.remain = -1;
    S->pub = S->work;
    Preferences p;
    if (p.begin("capsuleradar", true)) {
        if (p.isKey("drIp"))   p.getString("drIp", S->ip, sizeof(S->ip));
        if (p.isKey("drCode")) p.getString("drCode", S->code, sizeof(S->code));
        if (p.isKey("drSn"))   p.getString("drSn", S->serial, sizeof(S->serial));
        p.end();
    }
}

void get(State &o) { if (!S) { memset(&o, 0, sizeof(o)); return; } portENTER_CRITICAL(&s_mux); o = S->pub; portEXIT_CRITICAL(&s_mux); }
uint32_t seq() { return s_seq; }

const Tray *inUse(const State &s) {
    if (s.nowUnit == 254) return s.ext.there ? &s.ext : nullptr;
    for (int k = 0; k < s.units; ++k) if (s.unitId[k] == s.nowUnit && s.nowTray >= 0 && s.nowTray < 4 && s.tray[k][s.nowTray].there) return &s.tray[k][s.nowTray];
    return !s.units && s.ext.there ? &s.ext : nullptr;
}

bool printing() {
    if (!S || !s_shown) return false;
    const uint32_t now = millis();
    if (radio::busy()) s_grace = now;                       // nothing is asked meanwhile; that is not the printer's silence
    portENTER_CRITICAL(&s_mux);
    const Job j = S->pub.job; const bool k = S->pub.known; const uint32_t at = S->pub.atMs;
    portEXIT_CRITICAL(&s_mux);
    if (!k || (j != PREPARE && j != RUNNING && j != PAUSE)) return false;
    return s_demo || now - at < KEEP_MS || (s_grace && now - s_grace < KEEP_MS);
}

bool silent() { return !s_demo && (!S || millis() - S->pub.atMs > 100000); }
void setShown(bool on) { s_shown = on; }
void poke() { s_poke = true; }

bool stagePaused(int g) { return g == 5 || g == 6 || g == 16 || g == 17 || g == 20 || g == 21 || g == 23 || (g >= 26 && g <= 28) || g == 30 || (g >= 32 && g <= 35); }

const char *stageText(const State &s, bool de) {
    static const struct { uint8_t n; const char *en, *de; } T[] = {
        { 1, "Levelling the bed", "Bett wird vermessen" }, { 2, "Heating the bed", "Bett heizt auf" }, { 3, "Checking the axes", "Achsen werden geprüft" },
        { 4, "Changing filament", "Filamentwechsel" }, { 6, "Filament has run out", "Filament ist leer" }, { 7, "Heating the nozzle", "Düse heizt auf" },
        { 8, "Calibrating the flow", "Fluss wird kalibriert" }, { 9, "Scanning the bed", "Bett wird gescannt" }, { 10, "Checking the first layer", "Erste Schicht wird geprüft" },
        { 11, "Identifying the plate", "Platte wird erkannt" }, { 12, "Calibrating the lidar", "Lidar wird kalibriert" }, { 13, "Homing", "Fährt zum Nullpunkt" },
        { 14, "Cleaning the nozzle", "Düse wird gereinigt" }, { 15, "Checking the temperature", "Temperatur wird geprüft" }, { 16, "Paused by hand", "Von Hand angehalten" },
        { 17, "Front cover came off", "Abdeckung ist ab" }, { 18, "Calibrating the lidar", "Lidar wird kalibriert" }, { 19, "Calibrating the flow", "Fluss wird kalibriert" },
        { 20, "Nozzle temperature fault", "Fehler Düsentemperatur" }, { 21, "Bed temperature fault", "Fehler Betttemperatur" }, { 22, "Unloading filament", "Filament wird entladen" },
        { 23, "Skipped steps", "Schrittverlust" }, { 24, "Loading filament", "Filament wird geladen" }, { 25, "Calibrating the motors", "Motoren werden kalibriert" },
        { 26, "AMS lost", "AMS nicht erreichbar" }, { 27, "Fan too slow", "Lüfter zu langsam" }, { 29, "Cooling the chamber", "Kammer kühlt ab" }, { 30, "Paused by the G-code", "Pause im G-Code" },
        { 32, "Nozzle wrapped in filament", "Filament klebt an der Düse" }, { 33, "Cutter fault", "Fehler am Messer" }, { 34, "First layer fault", "Fehler erste Schicht" }, { 35, "Nozzle is clogged", "Düse ist verstopft" } };
    for (const auto &t : T) if (t.n == s.stage) return de ? t.de : t.en;
    return "";
}

Say say() {
    if (s_demo) return (Say)(s_demoSay - 1);
    if (!S || !S->ip[0] || !S->code[0]) return SAY_NOT_SET;
    if (!s_shown) return SAY_OFF;
    if (radio::busy()) return SAY_RADIO;
    return s_say == SAY_NOT_SET ? SAY_CONNECTING : s_say;
}

void config(char *ip, size_t n, bool &hasCode, char *serial, size_t m) {
    if (!S) { ip[0] = serial[0] = 0; hasCode = false; return; }
    copy(ip, n, S->ip); hasCode = S->code[0] != 0; copy(serial, m, S->serial[0] ? S->serial : S->found);
}

void configure(const char *ip, const char *code, const char *serial) {
    if (!S) return;
    char i[48], c[24], s[24];
    copy(i, sizeof(i), ip); copy(c, sizeof(c), code[0] ? code : S->code); copy(s, sizeof(s), serial);
    if (!strcmp(s, S->found)) s[0] = 0;                     // the printer's own answer, not an entry
    if (!i[0]) c[0] = s[0] = 0;                             // no address: forget the rest too
    portENTER_CRITICAL(&s_mux);
    if (strcmp(i, S->ip)) S->found[0] = 0;
    memcpy(S->ip, i, sizeof(i)); memcpy(S->code, c, sizeof(c)); memcpy(S->serial, s, sizeof(s));
    s_say = SAY_CONNECTING; s_cfg = s_cfg + 1;
    portEXIT_CRITICAL(&s_mux);
    Preferences p; p.begin("capsuleradar", false);
    p.putString("drIp", i); p.putString("drCode", c); p.putString("drSn", s);
    p.end();
}

void pause(const char *forWhom) { if (s_c) { close_(forWhom); later(5000); } }

void service() {
    if (!S) return;
    if (s_cfg != s_usedCfg) {
        s_usedCfg = s_cfg; close_(s_c ? "new settings" : nullptr); s_nextTry = 0; s_fails = 0;
        if (!s_demo) {                                      // another printer: nothing of the old one stays
            State &w = S->work; memset(&w, 0, sizeof(w));
            w.fanPart = w.fanAux = -1; w.nowUnit = 255; w.stage = -1; w.remain = -1;
            portENTER_CRITICAL(&s_mux); S->pub = w; s_seq = s_seq + 1; portEXIT_CRITICAL(&s_mux);
        }
    }
    if (!s_shown || s_demo || !S->ip[0] || !S->code[0]) { if (s_c) close_("not wanted"); return; }
    if (!s_c) {
        if (s_poke && s_say == SAY_UNREACHABLE) s_nextTry = 0;
        s_poke = false;
        if (s_nextTry && (int32_t)(millis() - s_nextTry) < 0) return;
        NetTlsPermit tls;
        connect_();
        return;
    }
    NetTlsPermit tls;
    const uint32_t before = s_reports;
    if (!pump(60, nullptr, nullptr)) {
        // Hung up without a word: most likely a serial number that is not its own.
        const bool mute = !s_reports;
        close_("the printer hung up"); s_say = mute ? SAY_SILENT : SAY_CONNECTING; later(mute ? 60000 : 5000); return;
    }
    const uint32_t now = millis();
    if (s_reports != before) s_say = SAY_OK;
    else if (!s_reports && now - s_upSince > 20000) s_say = SAY_SILENT;   // connected, but this serial number says nothing
    if (now - s_lastRx > DEAD_MS) { close_("silent"); s_say = SAY_UNREACHABLE; later(5000); return; }
    if (now - s_lastPing > PING_MS) { s_lastPing = now; const uint8_t none = 0; if (!packet(0xC0, &none, 0)) { close_("could not write"); later(5000); } }
}

bool feed(const char *json, size_t n) { return S && merge(json, n); }
void demo(int as) {
    s_demoSay = as; s_demo = as != 0;
    if (!as) s_cfg = s_cfg + 1;
}
}  // namespace drucker
