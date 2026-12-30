#include "aktien_view.h"
#include "config.h"
#include "lang.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <new>
#include <time.h>
#include "diag_log.h"
#include "display.h"      // orb_screen_covered()
#include "net_fetch.h"
#include "page_slide.h"   // help(): the other core
#include "theme_style.h"

LV_FONT_DECLARE(font_aktie_58b);   // Montserrat 700: the price
LV_FONT_DECLARE(font_preis_46b);   // ...and a long one
LV_FONT_DECLARE(font_aktie_32);    // Montserrat 600: the currency
LV_FONT_DECLARE(font_aktie_28b);   // Montserrat 700: today in percent
LV_FONT_DECLARE(font_aktie_21);    // Montserrat 600: the name, today in money, the year

// How it is put together.
//
// Prices come from Yahoo Finance's chart address, which needs no key. It is not an official
// interface: it may change, and the figures may be late, so the page always says from when they
// are. The owner's rules for asking (2026-12-30): only while the page is open, at most every
// 15 minutes a share, not at all while its exchange is closed. The exceptions: the last closing
// price, once, when the Orb does not have it; and one look when a share is entered on the web
// page, so that the page can say what was found. The year, week by week, is asked for once a day.
//
// The LVGL side draws one canvas. The ring is shaded per pixel from a table that holds every
// pixel's angle and radius, so the curve can take any shape in any frame: it grows on opening and
// flows into the next share's on a turn. In between only a little light moves (light()), put back
// from an undo list. Words are labels. All of it is PSRAM and given back on exit.
//
// Angles run clockwise from 12 o'clock in 1/2048 turns; k counts them from the opening.

namespace {

using aktienview::MAX;
constexpr int   SCR = SCREEN_W;
constexpr float C0 = 233.0f, RAD = 0.017453293f;
constexpr int   TURN = 2048, KA = 215 * TURN / 360, NK = 290 * TURN / 360;   // opens at 215 deg, closes at 145
constexpr float R_IN = 150, R_OUT = 221, R_BASE = 183, R_AMP = 25;
constexpr int   NDAY = 150, NYEAR = 60;
constexpr int   YX = 153, YW = 160, YY = 293, YH = 44;                       // the year's chart
constexpr uint32_t FRAME_MS = 30, GROW_MS = 900, FLOW_MS = 650;
constexpr uint32_t LATE_S = 20 * 60;                                         // figures may come this much late

const lv_color_t C_INK = LV_COLOR_MAKE(0xFF, 0xFF, 0xFF), C_SOFT = LV_COLOR_MAKE(0xDC, 0xDC, 0xDC);
const lv_color_t C_MUTED = LV_COLOR_MAKE(0x98, 0x98, 0x98), C_DIM = LV_COLOR_MAKE(0x5C, 0x5C, 0x5C);
const lv_color_t C_UP = LV_COLOR_MAKE(0x34, 0xD3, 0x78), C_DOWN = LV_COLOR_MAKE(0xF0, 0x4E, 0x48);

// ---- the data -------------------------------------------------------------------------------
struct Quote {
    bool     ok = false, index = false, always = false;      // always: traded round the clock
    char     name[48] = "", exch[20] = "", cur[6] = "";
    double   price = 0, prev = 0;
    uint32_t at = 0;                                          // when the price was made
    uint32_t t0 = 0, t1 = 0;                                  // the trading day shown
    int32_t  off = 0;                                         // the exchange's clock against UTC
    int      n = 0;
    uint32_t t[NDAY] = {}; float c[NDAY] = {};
    int      ny = 0; float y[NYEAR] = {};
};
struct Slot {
    char     sym[24] = "", label[32] = "";
    char     ask[64] = "", askLabel[32] = "";                // to be looked up, and its name then
    bool     asking = false, check = false;                   // check: fetch once though nobody is looking
    aktienview::Say said = aktienview::SAY_OK;
    uint32_t gotAt = 0;                                       // time() of the last good answer
    uint32_t tryMs = 0, yearTryMs = 0;                        // millis() of the last tries, 0 = never
    int      yearDay = 0, idleDay = 0;                        // idleDay: a holiday, nothing to ask for
};
struct Shared { Quote pub[MAX], work, view; Slot slot[MAX]; };
Shared *S = nullptr;
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t s_seq = 0;
volatile bool s_shown = true, s_active = false;
volatile int s_cur = 0;

struct PsramJson : ArduinoJson::Allocator {
    void *allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
    void deallocate(void *p) override { heap_caps_free(p); }
    void *reallocate(void *p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
};
PsramJson s_json;

struct Def { const char *sym, *label; };
// MSCI World is the largest fund on it, in euros on Xetra; the index itself is quoted in points
// nearly round the clock.
const Def DEFS[MAX] = { { "^GDAXI", "DAX" }, { "^GSPC", "S&P 500" }, { "EUNL.DE", "MSCI World" }, { "AAPL", "Apple" } };

void load_slots() {
    Preferences p;
    const bool open = p.begin("capsuleradar", true);
    for (int i = 0; i < MAX; ++i) {
        Slot &s = S->slot[i];
        char k[10]; snprintf(k, sizeof(k), "akSym%d", i);
        if (open && p.isKey(k)) {
            p.getString(k, s.sym, sizeof(s.sym));
            snprintf(k, sizeof(k), "akNam%d", i);
            if (p.isKey(k)) p.getString(k, s.label, sizeof(s.label));
        } else { snprintf(s.sym, sizeof(s.sym), "%s", DEFS[i].sym); snprintf(s.label, sizeof(s.label), "%s", DEFS[i].label); }
    }
    if (open) p.end();
}
void save_slot(int i) {
    Preferences p;
    if (!p.begin("capsuleradar", false)) return;
    char k[10];
    snprintf(k, sizeof(k), "akSym%d", i); p.putString(k, S->slot[i].sym);
    snprintf(k, sizeof(k), "akNam%d", i); p.putString(k, S->slot[i].label);
    p.end();
}

uint32_t now_s() { const time_t t = time(nullptr); return t < 1700000000 ? 0 : (uint32_t)t; }
int day_of(uint32_t t) { return (int)(t / 86400); }

// Is this exchange trading at t, by its hours? Holidays show only in the answer (idleDay).
bool trading(const Quote &q, uint32_t t) {
    if (q.always) return true;
    const uint32_t loc = t + q.off, sod = loc % 86400, a = (q.t0 + q.off) % 86400, len = q.t1 - q.t0;
    const int wd = (day_of(loc) + 4) % 7;                     // 0 = Sunday
    return wd >= 1 && wd <= 5 && sod >= a && sod <= a + len + LATE_S;
}
// The end of the last trading day before t, late figures included.
uint32_t last_close(const Quote &q, uint32_t t) {
    const uint32_t loc = t + q.off, a = (q.t0 + q.off) % 86400, len = q.t1 - q.t0;
    for (int back = 0; back < 7; ++back) {
        const int d = day_of(loc) - back, wd = (d + 4) % 7;
        const uint32_t e = (uint32_t)d * 86400 + a + len + LATE_S;
        if (wd >= 1 && wd <= 5 && e <= loc) return e - q.off;
    }
    return 0;
}

enum Job { JOB_NONE, JOB_FIND, JOB_DAY, JOB_YEAR };
Job next_job(int &which) {
    const uint32_t now = now_s(), ms = millis();
    if (!S || !now) return JOB_NONE;                          // not before the clock is set
    auto rested = [&](uint32_t t, uint32_t gap) { return !t || ms - t >= gap; };
    for (int i = 0; i < MAX; ++i) if (S->slot[i].asking) { which = i; return JOB_FIND; }
    for (int i = 0; i < MAX; ++i) if (S->slot[i].check && S->slot[i].sym[0]) { which = i; return JOB_DAY; }
    if (!s_shown || !s_active) return JOB_NONE;
    for (int k = 0; k < MAX; ++k) {                           // the one on the glass first
        const int i = (s_cur + k) % MAX;
        const Slot &s = S->slot[i]; const Quote &q = S->pub[i];
        if (!s.sym[0]) continue;
        which = i;
        if (!q.ok) { if (rested(s.tryMs, AKTIEN_RETRY_MS)) return JOB_DAY; continue; }
        if (rested(s.tryMs, AKTIEN_REFRESH_MS) && s.idleDay != day_of(now + q.off) &&
            (trading(q, now) || s.gotAt < last_close(q, now))) return JOB_DAY;
        if (s.yearDay != day_of(now) && rested(s.yearTryMs, AKTIEN_REFRESH_MS)) return JOB_YEAR;
    }
    return JOB_NONE;
}

void url_text(const char *in, char *out, size_t n) {          // percent-encoded
    size_t o = 0;
    for (; *in && o + 4 < n; ++in) {
        const uint8_t c = (uint8_t)*in;
        if (isalnum(c) || c == '.' || c == '-' || c == '_') out[o++] = (char)c;
        else o += snprintf(out + o, n - o, "%%%02X", c);
    }
    out[o] = 0;
}

// The first thing Yahoo's search finds, a German listing first when there is one.
void do_find(int i) {
    char q[200], url[280], ask[64], sym[24] = "";
    portENTER_CRITICAL(&s_mux); memcpy(ask, S->slot[i].ask, sizeof(ask)); portEXIT_CRITICAL(&s_mux);
    url_text(ask, q, sizeof(q));
    snprintf(url, sizeof(url), "%s?quotesCount=6&newsCount=0&q=%s", AKTIEN_FIND_URL, q);
    uint8_t *body = nullptr; size_t len = 0;
    bool answered = false;
    if (net_fetch_psram(url, ADSB_USER_AGENT, &body, &len, 65536, 6000, 12000)) {
        JsonDocument filter; filter["quotes"][0]["symbol"] = true;
        JsonDocument doc(&s_json);
        answered = !deserializeJson(doc, (const char *)body, len, DeserializationOption::Filter(filter));
        heap_caps_free(body);
        for (JsonObjectConst r : doc["quotes"].as<JsonArrayConst>()) {
            const char *y = r["symbol"] | "";
            const size_t l = strlen(y);
            if (!l || l >= sizeof(sym)) continue;
            if (!sym[0]) snprintf(sym, sizeof(sym), "%s", y);
            if (l > 3 && !strcmp(y + l - 3, ".DE")) { snprintf(sym, sizeof(sym), "%s", y); break; }
        }
    }
    portENTER_CRITICAL(&s_mux);
    Slot &s = S->slot[i];
    const bool still = !strcmp(s.ask, ask);                   // not entered anew meanwhile
    if (still) {
        s.asking = false;
        s.said = sym[0] ? aktienview::SAY_OK : answered ? aktienview::SAY_NOT_FOUND : aktienview::SAY_NO_ANSWER;
        if (sym[0]) {
            memcpy(s.sym, sym, sizeof(sym)); memcpy(s.label, s.askLabel, sizeof(s.label)); s.check = true;
            s.gotAt = s.tryMs = s.yearTryMs = 0; s.yearDay = s.idleDay = 0;
            S->pub[i].ok = false; S->pub[i].ny = 0; s_seq = s_seq + 1;
        }
    }
    portEXIT_CRITICAL(&s_mux);
    if (still && sym[0]) save_slot(i);
    Serial.printf("[aktien] \"%s\" is %s\n", ask, sym[0] ? sym : answered ? "not known" : "unanswered");
}

bool get_chart(const char *sym, const char *what, JsonDocument &doc) {
    char q[80], url[220];
    url_text(sym, q, sizeof(q));
    snprintf(url, sizeof(url), "%s%s?%s", AKTIEN_URL, q, what);
    uint8_t *body = nullptr; size_t len = 0;
    if (!net_fetch_psram(url, ADSB_USER_AGENT, &body, &len, 65536, 6000, 12000)) return false;
    JsonDocument filter(&s_json);
    JsonObject r = filter["chart"]["result"][0].to<JsonObject>();
    for (const char *k : { "currency", "fullExchangeName", "instrumentType", "regularMarketTime", "regularMarketPrice", "chartPreviousClose",
                           "longName", "shortName", "gmtoffset", "tradingPeriods", "currentTradingPeriod" }) r["meta"][k] = true;
    r["timestamp"] = true;
    r["indicators"]["quote"][0]["close"] = true;
    const DeserializationError e = deserializeJson(doc, (const char *)body, len, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(14));
    heap_caps_free(body);
    return !e && !doc["chart"]["result"][0]["meta"]["regularMarketPrice"].isNull();
}

void do_day(int i) {
    char sym[24];
    portENTER_CRITICAL(&s_mux); memcpy(sym, S->slot[i].sym, sizeof(sym)); portEXIT_CRITICAL(&s_mux);
    S->slot[i].tryMs = millis() | 1;
    Quote &w = S->work;
    portENTER_CRITICAL(&s_mux); w = S->pub[i]; portEXIT_CRITICAL(&s_mux);
    JsonDocument doc(&s_json);
    const bool got = get_chart(sym, "range=1d&interval=5m", doc);
    const uint32_t now = now_s();
    if (got) {
        JsonObjectConst r = doc["chart"]["result"][0], m = r["meta"];
        JsonObjectConst day = m["tradingPeriods"][0][0], cur = m["currentTradingPeriod"]["regular"];
        if (day.isNull()) day = cur;
        w.ok = true;
        w.price = m["regularMarketPrice"] | 0.0; w.prev = m["chartPreviousClose"] | w.price;
        w.at = m["regularMarketTime"] | 0u; w.off = m["gmtoffset"] | 0;
        w.t0 = day["start"] | 0u; w.t1 = day["end"] | 0u;
        const char *type = m["instrumentType"] | "";
        w.index = !strcmp(type, "INDEX"); w.always = !strcmp(type, "CRYPTOCURRENCY");
        const char *nm = m["longName"] | (const char *)nullptr;
        snprintf(w.name, sizeof(w.name), "%s", nm ? nm : (const char *)(m["shortName"] | sym));
        snprintf(w.exch, sizeof(w.exch), "%s", (const char *)(m["fullExchangeName"] | ""));
        if (!strncmp(w.exch, "Nasdaq", 6)) snprintf(w.exch, sizeof(w.exch), "NASDAQ");       // NasdaqGS, NasdaqCM...
        if (!strcmp(w.exch, "SNP")) snprintf(w.exch, sizeof(w.exch), "New York");
        snprintf(w.cur, sizeof(w.cur), "%s", (const char *)(m["currency"] | ""));
        if (w.t1 <= w.t0) { w.t0 = w.at ? w.at - w.at % 86400 : 0; w.t1 = w.t0 + 86400; }
        JsonArrayConst ts = r["timestamp"], cl = r["indicators"]["quote"][0]["close"];
        const int all = (int)min(ts.size(), cl.size()), skip = all / (NDAY - 2) + 1;
        w.n = 0;
        int k = 0;
        JsonArrayConst::iterator c = cl.begin();
        for (JsonVariantConst t : ts) {
            if (k >= all) break;
            const uint32_t u = t | 0u;
            if (k++ % skip == 0 && !(*c).isNull() && u >= w.t0 && u <= w.t1 && w.n < NDAY - 2) { w.t[w.n] = u; w.c[w.n++] = (*c).as<float>(); }
            ++c;
        }
        // The price itself is newer than the last five minutes.
        const uint32_t end = constrain(w.at, w.t0, w.t1);
        if (!w.n) { w.t[0] = w.t0; w.c[0] = (float)w.prev; w.n = 1; }
        if (end > w.t[w.n - 1]) { w.t[w.n] = end; w.c[w.n++] = (float)w.price; } else w.c[w.n - 1] = (float)w.price;
    }
    portENTER_CRITICAL(&s_mux);
    Slot &s = S->slot[i];
    if (!strcmp(s.sym, sym)) {
        if (got) {
            // Within its hours, and yet nothing for an hour and a half: a holiday.
            if (!w.always && trading(w, now) && now > w.at + 90 * 60 && now - (w.t0 + (now - w.t0) / 86400 * 86400) > 3600) s.idleDay = day_of(now + w.off);
            w.ny = S->pub[i].ny; memcpy(w.y, S->pub[i].y, sizeof(w.y));
            S->pub[i] = w; s.gotAt = now; s.said = aktienview::SAY_OK;
        } else s.said = aktienview::SAY_NO_ANSWER;
        s.check = false; s_seq = s_seq + 1;
    }
    portEXIT_CRITICAL(&s_mux);
    Serial.printf("[aktien] %s: %s %.2f %s, %d points\n", sym, got ? "day" : "no answer", w.price, w.cur, got ? w.n : 0);
}

void do_year(int i) {
    char sym[24];
    portENTER_CRITICAL(&s_mux); memcpy(sym, S->slot[i].sym, sizeof(sym)); portEXIT_CRITICAL(&s_mux);
    S->slot[i].yearTryMs = millis() | 1;
    JsonDocument doc(&s_json);
    if (!get_chart(sym, "range=1y&interval=1wk", doc)) { Serial.printf("[aktien] %s: no year\n", sym); return; }
    Quote &w = S->work;
    w.ny = 0;
    for (JsonVariantConst c : doc["chart"]["result"][0]["indicators"]["quote"][0]["close"].as<JsonArrayConst>())
        if (!c.isNull() && w.ny < NYEAR) w.y[w.ny++] = c.as<float>();
    portENTER_CRITICAL(&s_mux);
    if (!strcmp(S->slot[i].sym, sym)) {
        S->pub[i].ny = w.ny; memcpy(S->pub[i].y, w.y, sizeof(w.y));
        S->slot[i].yearDay = day_of(now_s()); s_seq = s_seq + 1;
    }
    portEXIT_CRITICAL(&s_mux);
    Serial.printf("[aktien] %s: year, %d weeks\n", sym, w.ny);
}

// ---- the LVGL side --------------------------------------------------------------------------
struct Shape { float r[NK]; float head; float year[YW]; float yearBase; bool yearUp, hasYear; };   // head: k of the last price
constexpr int UNDO = 6000, ITEMS = 2;
struct Draw {
    Shape    from, to, now;
    uint32_t curve[NK];                                       // for the shader: radius in 1/8 px | cosine << 12 | brightness << 20
    uint32_t row[SCR + 1]; int16_t x0[SCR], x1[SCR], x2[SCR], x3[SCR];   // the ring's two pieces of each row
    lv_color_t ramp[2][384];
    uint8_t  glow[256];                                       // by distance from the curve, 1/8 px: 0..255, then towards white
    uint16_t bright[256];
    uint32_t pos[UNDO]; lv_color_t was[UNDO];
    lv_area_t box[ITEMS], old[ITEMS];
};
Draw       *D = nullptr;
uint32_t   *s_ring = nullptr;                                 // k | radius << 13, or NOWHERE
constexpr uint32_t NOWHERE = 0xFFFFFFFF;
lv_color_t *s_pix = nullptr;
lv_obj_t   *s_scr = nullptr, *s_canvas = nullptr;
lv_timer_t *s_timer = nullptr;
lv_obj_t   *l_name, *l_exch, *l_price, *l_cur, *l_pct, *l_abs, *l_year, *l_yearPct, *l_at, *l_msg;
uint32_t    s_viewSeq = 0, s_animAt = 0, s_animMs = 0, s_flowN = 0, s_lastMin = 0;
bool        s_anim = false, s_have = false, s_live = false;
uint32_t    s_us[5] = {}, s_frameEnd = 0;
bool        s_first = false;
int         s_undo = 0;
float       s_amp = 0;

inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline void pt(float r, float k, float &x, float &y) { const float a = (KA + k) * (2 * (float)M_PI / TURN); x = C0 + r * sinf(a); y = C0 - r * cosf(a); }
inline void blend(int x, int y, lv_color_t c, float a) {
    if ((unsigned)x >= (unsigned)SCR || (unsigned)y >= (unsigned)SCR || a <= 0.004f) return;
    lv_color_t &d = s_pix[y * SCR + x];
    d = a >= 0.996f ? c : lv_color_mix(c, d, (uint8_t)(a * 255));
}

void ring_table() {
    uint32_t n = 0;
    for (int y = 0; y < SCR; ++y) {
        const float dy = y + 0.5f - C0, o = R_OUT * R_OUT - dy * dy, i = R_IN * R_IN - dy * dy;
        D->row[y] = n;
        const int ho = o > 0 ? (int)sqrtf(o) : 0, hi = i > 0 ? (int)sqrtf(i) : 0;
        D->x0[y] = 233 - ho; D->x1[y] = 233 - hi; D->x2[y] = 233 + hi; D->x3[y] = 233 + ho;
        n += 2 * (ho - hi);
    }
    D->row[SCR] = n;
    s_ring = (uint32_t *)heap_caps_malloc(n * sizeof(uint32_t), MALLOC_CAP_SPIRAM);
    if (!s_ring) return;
    for (int y = 0; y < SCR; ++y) {
        const int w = D->x1[y] - D->x0[y];
        uint32_t *l = s_ring + D->row[y], *r = l + 2 * w - 1;                 // left and right are mirrored
        const float dy = y + 0.5f - C0;
        for (int x = D->x0[y]; x < D->x1[y]; ++x, ++l, --r) {
            const float dx = x + 0.5f - C0, rr = sqrtf(dx * dx + dy * dy);
            const uint32_t rad = (uint32_t)(rr * 8) << 13;
            int a = (int)(atan2f(dx, -dy) * (TURN / (2 * (float)M_PI))); if (a < 0) a += TURN;
            const int kl = (a - KA + TURN) & (TURN - 1), kr = (TURN - 1 - a - KA + 2 * TURN) & (TURN - 1);
            *l = kl < NK ? (uint32_t)kl | rad : NOWHERE;
            *r = kr < NK ? (uint32_t)kr | rad : NOWHERE;
        }
    }
}

void look_tables() {
    const lv_color32_t up = { .full = lv_color_to32(C_UP) }, dn = { .full = lv_color_to32(C_DOWN) };
    for (int h = 0; h < 2; ++h) {
        const lv_color32_t c = h ? dn : up;
        for (int v = 0; v < 384; ++v) {
            const int a = min(v, 255), w = max(0, v - 255);
            auto f = [&](int q) { q = q * a / 255; return (uint8_t)(q + (255 - q) * w / 255); };
            D->ramp[h][v] = lv_color_make(f(c.ch.red), f(c.ch.green), f(c.ch.blue));
        }
    }
    for (int i = 0; i < 256; ++i) {
        const float d = i / 8.0f;
        const int line = (int)(255 * clamp01(1.9f - d));
        D->glow[i] = (uint8_t)(105 * expf(-(d / 6.5f) * (d / 6.5f)));
        D->bright[i] = (uint16_t)(line + (line > 200 ? 40 : 0));
    }
}

// The curve of D->now as the shader wants it.
void aim() {
    const Shape &s = D->now;
    const int head = (int)s.head;
    for (int k = 0; k < NK; ++k) {
        const int a = max(0, k - 3), b = min(NK - 1, k + 3);
        const float slope = (s.r[b] - s.r[a]) / ((b - a) * (R_BASE * 2 * (float)M_PI / TURN));
        const uint32_t cs = (uint32_t)(255 / sqrtf(1 + slope * slope));
        const float u = head > 0 ? min(1.0f, (float)k / head) : 0;
        D->curve[k] = (uint32_t)(s.r[k] * 8) | cs << 12 | (uint32_t)(255 * (0.14f + 0.30f * u * u)) << 20;
    }
}

struct Part { int y0, y1; };
__attribute__((optimize("O3")))
void shade(void *arg) {
    const Part &p = *(Part *)arg;
    static const uint8_t BAYER[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };
    const int head = (int)D->now.head, base = (int)(R_BASE * 8);
    const uint32_t *const curve = D->curve; const uint8_t *const glow = D->glow; const uint16_t *const bright = D->bright;
    const lv_color_t *const ramp = D->ramp[0];
    const lv_color_t dash = LV_COLOR_MAKE(0x70, 0x6A, 0x60), black = lv_color_black();
    for (int y = p.y0; y < p.y1; ++y) {
        const uint32_t *q = s_ring + D->row[y];
        const uint8_t *di = BAYER[y & 3];
        for (int seg = 0; seg < 2; ++seg) {
            const int xa = seg ? D->x2[y] : D->x0[y], xb = seg ? D->x3[y] : D->x1[y];
            lv_color_t *out = s_pix + y * SCR + xa;
            for (int x = xa; x < xb; ++x, ++q, ++out) {
                if (*q == NOWHERE) { *out = black; continue; }
                const int k = *q & 8191, r = *q >> 13;
                lv_color_t c = black;
                if (k <= head) {
                    const uint32_t cv = curve[k];
                    const int rc = cv & 4095, diff = r - rc, d = ((diff < 0 ? -diff : diff) * (int)((cv >> 12) & 255)) >> 8;
                    const bool down = rc < base;
                    int v = d < 160 ? glow[d] : 0;
                    if (down ? (r <= base && diff > 0) : (r >= base && diff < 0)) v += cv >> 20;
                    if (d < 16 && bright[d] > v) v = bright[d];
                    if (v > 4) {
                        c = ramp[down * 384 + v + di[x & 3]];
                        if (v > 90) { *out = c; continue; }
                    }
                }
                const int db = r - base;
                if (db > -6 && db < 6 && (k % 23) < 10) c = dash;
                *out = c;
            }
        }
    }
}

void seg(float x0, float y0, float x1, float y1, float w, lv_color_t c, float alpha) {
    const float hw = w / 2, dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    for (int py = (int)(fminf(y0, y1) - hw - 1); py <= (int)(fmaxf(y0, y1) + hw + 1); ++py)
        for (int px = (int)(fminf(x0, x1) - hw - 1); px <= (int)(fmaxf(x0, x1) + hw + 1); ++px) {
            const float qx = px + 0.5f - x0, qy = py + 0.5f - y0, t = l2 > 0 ? clamp01((qx * dx + qy * dy) / l2) : 0;
            const float ex = qx - t * dx, ey = qy - t * dy;
            blend(px, py, c, clamp01(hw + 0.5f - sqrtf(ex * ex + ey * ey)) * alpha);
        }
}

// Everything that stands still: the outer line and a tick at every full hour of the exchange.
void still() {
    memset(s_pix, 0, (size_t)SCR * SCR * sizeof(lv_color_t));
    const lv_color_t rim = LV_COLOR_MAKE(0x3E, 0x36, 0x2C), tick = LV_COLOR_MAKE(0x80, 0x78, 0x6C);
    for (int k = 0; k < NK; ++k) { float x, y; pt(228, k, x, y); blend((int)x, (int)y, rim, 1); }
    const Quote &v = S->view;
    if (v.ok) {
        const uint32_t span = v.t1 - v.t0, step = span > 14 * 3600 ? 10800 : 3600;
        for (uint32_t t = v.t0 + (step - (v.t0 + v.off) % step) % step; t <= v.t1; t += step) {
            float xa, ya, xb, yb; const float k = (float)(t - v.t0) / span * (NK - 1);
            pt(222.5f, k, xa, ya); pt(227.5f, k, xb, yb);
            seg(xa, ya, xb, yb, 2, tick, 1);
        }
    }
    const lv_color_t acc = lv_color_hex(theme_style::settings().pageAccent), off = C_DIM;
    int n = 0, at = 0;
    for (int i = 0; i < MAX; ++i) if (S->slot[i].sym[0]) { if (i == s_cur) at = n; ++n; }
    for (int i = 0; n > 1 && i < n; ++i) {
        const float x = C0 + (i - (n - 1) / 2.0f) * 16, r = i == at ? 4.6f : 3.0f;
        seg(x, 388, x, 388, 2 * r, i == at ? acc : off, 1);
    }
}

void year_chart() {
    for (int y = YY - 3; y <= YY + YH + 4; ++y) memset(s_pix + y * SCR + YX - 6, 0, (YW + 12) * sizeof(lv_color_t));
    const Shape &s = D->now;
    if (!s.hasYear) return;
    const lv_color_t c = s.yearUp ? C_UP : C_DOWN;
    const int yb = (int)s.yearBase;
    for (int x = 0; x < YW; x += 7) for (int i = 0; i < 3 && x + i < YW; ++i) blend(YX + x + i, yb, LV_COLOR_MAKE(0x70, 0x6A, 0x60), 1);
    for (int x = 0; x < YW; ++x) {
        const float h = s.year[x], sl = s.year[min(YW - 1, x + 1)] - s.year[max(0, x - 1)], cs = 1 / sqrtf(1 + sl * sl / 4);
        const float fade = 0.34f / (YY + YH + 4 - h), reach = 1.6f / cs;
        for (int y = max(YY - 3, (int)(h - reach)); y <= YY + YH + 3; ++y) {
            const float d = y + 0.5f - h;
            if (d > 0) blend(YX + x, y, c, 0.34f - d * fade);
            if (fabsf(d) < reach) blend(YX + x, y, c, clamp01(1.6f - fabsf(d) * cs));
        }
    }
    const float ye = s.year[YW - 1];
    seg(YX + YW, ye, YX + YW, ye, 8, C_INK, 1);
}

// One pixel lit, remembered in the undo list and in its piece's box.
inline void fx_px(int x, int y, lv_color_t c, float a, lv_area_t &b) {
    if ((unsigned)x >= (unsigned)SCR || (unsigned)y >= (unsigned)SCR || a <= 0.01f || s_undo >= UNDO) return;
    const uint32_t p = y * SCR + x;
    D->pos[s_undo] = p; D->was[s_undo++] = s_pix[p];
    s_pix[p] = lv_color_mix(c, s_pix[p], (uint8_t)(fminf(1, a) * 255));
    if (b.x1 > b.x2) { b = { (lv_coord_t)x, (lv_coord_t)y, (lv_coord_t)x, (lv_coord_t)y }; return; }
    if (x < b.x1) b.x1 = x; if (x > b.x2) b.x2 = x;
    if (y < b.y1) b.y1 = y; if (y > b.y2) b.y2 = y;
}
void undo() { while (s_undo > 0) { --s_undo; s_pix[D->pos[s_undo]] = D->was[s_undo]; } }

// The marker at the last price with rings of light opening from it while the exchange trades,
// and a gleam that runs along the curve towards it.
void light(uint32_t ms) {
    undo();
    for (auto &b : D->box) b = { 1, 1, 0, 0 };
    if (s_have) {
        const float head = D->now.head, r = D->now.r[constrain((int)head, 0, NK - 1)];
        const bool up = r >= R_BASE;
        const lv_color_t c = up ? C_UP : C_DOWN;
        float cx, cy; pt(r, head, cx, cy);
        const float sec = (ms % 3600000) / 1000.0f, breath = 0.5f + 0.5f * sinf(sec * 2.2f);
        const float t = fmodf(sec, 2.4f) / 2.4f, ring = 9 + 15 * t, ringA = s_live ? 0.75f * (1 - t) * (1 - t) : 0;
        for (int y = (int)cy - 26; y <= (int)cy + 26; ++y)
            for (int x = (int)cx - 26; x <= (int)cx + 26; ++x) {
                const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy);
                if (d > 26) continue;
                const float g = d < 22 ? (1 - d / 22) * (1 - d / 22) * (0.55f + 0.35f * breath) : 0, w = 1 - fabsf(d - ring) / 1.6f;
                if (d > 7) fx_px(x, y, c, fmaxf(g, w > 0 ? w * ringA : 0), D->box[0]);
                fx_px(x, y, lv_color_black(), clamp01(8.8f - d), D->box[0]);
                fx_px(x, y, C_INK, clamp01(6.5f - d), D->box[0]);
            }
        if (!s_anim && head > 30) {
            const float at = fmodf(sec, 4.0f) / 2.6f * (head + 130);
            for (int i = 0; i < 130; i += 3) {
                const float k = at - i;
                if (k < 0 || k > head - 15) continue;
                const float q = 1 - i / 130.0f, a = s_amp * 0.5f * q * q;
                float x, y; pt(D->now.r[(int)k], k, x, y);
                for (int yy = (int)y - 2; yy <= (int)y + 2; ++yy)
                    for (int xx = (int)x - 2; xx <= (int)x + 2; ++xx) {
                        const float ex = xx + 0.5f - x, ey = yy + 0.5f - y;
                        fx_px(xx, yy, C_INK, a * (1 - sqrtf(ex * ex + ey * ey) / 2.6f), D->box[1]);
                    }
            }
        }
    }
    for (int i = 0; i < ITEMS; ++i) {
        lv_area_t &n = D->box[i], &o = D->old[i];
        if (o.x1 <= o.x2) lv_obj_invalidate_area(s_canvas, &o);
        if (n.x1 <= n.x2) lv_obj_invalidate_area(s_canvas, &n);
        o = n;
    }
}

// A notice over the page: LVGL has to put the two together.
bool top_layer_busy() {
    for (lv_obj_t *l : { lv_layer_top(), lv_layer_sys() })
        for (uint32_t i = 0; i < lv_obj_get_child_cnt(l); ++i)
            if (!lv_obj_has_flag(lv_obj_get_child(l, i), LV_OBJ_FLAG_HIDDEN)) return true;
    return false;
}

void frame(uint32_t ms, bool rim = false) {
    undo();
    float e = 1;
    if (s_anim) {
        const float t = clamp01((float)(ms - s_animAt) / s_animMs), u = 1 - t;
        e = 1 - u * u * u;
        if (t >= 1) s_anim = false;
    }
    Shape &n = D->now; const Shape &a = D->from, &b = D->to;
    for (int k = 0; k < NK; ++k) n.r[k] = a.r[k] + (b.r[k] - a.r[k]) * e;
    n.head = a.head + (b.head - a.head) * e;
    for (int x = 0; x < YW; ++x) n.year[x] = a.year[x] + (b.year[x] - a.year[x]) * e;
    n.yearBase = a.yearBase + (b.yearBase - a.yearBase) * e;
    n.yearUp = b.yearUp; n.hasYear = b.hasYear;
    const uint32_t q0 = micros();
    aim();
    const uint32_t q1 = micros();
    Part lower = { 165, SCR }, upper = { 0, 165 };
    const bool helped = page_slide::help(shade, &lower);
    shade(&upper);
    const uint32_t q2 = micros();
    year_chart();                                             // nowhere near the ring, so it need not wait for it
    const uint32_t q3 = micros();
    if (helped) page_slide::helpDone(); else shade(&lower);
    s_us[3] += micros() - q3;
    s_us[0] += q1 - q0; s_us[1] += q2 - q1; s_us[2] += q3 - q2;
    // Straight to the glass where that is possible: LVGL took 55 ms to carry the same pixels.
    // The boxes keep clear of every word (they would wipe it off).
    const bool direct = s_shown && lv_scr_act() == s_scr && !lv_disp_get_scr_prev(NULL) && !orb_screen_covered() && !top_layer_busy();
    auto put = [&](int x1, int y1, int x2, int y2) {
        if (direct && display::pushBox((const uint16_t *)s_pix, x1, y1, x2, y2)) return;
        const lv_area_t r = { (lv_coord_t)x1, (lv_coord_t)y1, (lv_coord_t)x2, (lv_coord_t)y2 };
        lv_obj_invalidate_area(s_canvas, &r);
    };
    for (int y = 0; y < SCR; y += 16) {
        const int y2 = min(SCR, y + 16) - 1;
        int o = 0, i = 233;
        for (int q = y; q <= y2; ++q) { o = max(o, 233 - D->x0[q]); i = min(i, 233 - D->x1[q]); }
        if (y >= 370) i = max(i, 84);                         // the ring is open there, and the time stands in it
        if (rim) o = 232;                                     // the line and the ticks outside it too
        if (o <= i) continue;
        o = (o + 1) & ~1; i &= ~1;
        const int l = max(0, 232 - o), r = min(SCR - 1, 233 + o);
        if (i < 12) { put(l, y, r, y2); continue; }
        put(l, y, 233 - i, y2);
        put(232 + i, y, r, y2);
    }
    put(YX - 7, YY - 3, YX + YW + 6, YY + YH + 4);
    light(ms);
}

// ---- words ---------------------------------------------------------------------------------
// 26.493,64 in German, 26,493.64 in English.
void money(char *out, size_t n, double v, int dec) {
    char t[32]; snprintf(t, sizeof(t), "%.*f", dec, fabs(v));
    const char *dot = strchr(t, '.');
    const int whole = dot ? (int)(dot - t) : (int)strlen(t);
    const char th = lang::de() ? '.' : ',', dp = lang::de() ? ',' : '.';
    size_t o = 0;
    for (int i = 0; t[i] && o + 2 < n; ++i) {
        if (i < whole && i && (whole - i) % 3 == 0) out[o++] = th;
        out[o++] = t[i] == '.' ? dp : t[i];
    }
    out[o] = 0;
}
const char *sign_of(const Quote &q) {
    if (q.index) return "";
    return !strcmp(q.cur, "EUR") ? "\u20AC" : !strcmp(q.cur, "USD") ? "$" : !strcmp(q.cur, "GBP") ? "\u00A3" : !strcmp(q.cur, "GBp") ? "p" : q.cur;
}
int decimals(const Quote &q) { return q.price < 1 ? 4 : 2; }

lv_obj_t *mk(const lv_font_t *f, lv_color_t c) {
    lv_obj_t *l = lv_label_create(s_scr);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, "");
    return l;
}
void at_center(lv_obj_t *l, float cx, float cy) { lv_obj_align(l, LV_ALIGN_CENTER, (int)lroundf(cx - C0), (int)lroundf(cy - C0)); }
// Two words as one centred line.
void pair(lv_obj_t *a, lv_obj_t *b, int gap, int cy, int dyB = 0) {
    lv_obj_update_layout(a);
    const int wa = lv_obj_get_width(a), wb = lv_obj_get_width(b), x = 233 - (wa + gap + wb) / 2;
    lv_obj_set_pos(a, x, cy - lv_obj_get_height(a) / 2);
    lv_obj_set_pos(b, x + wa + gap, cy + dyB - lv_obj_get_height(b) / 2);
}

void build_labels() {
    l_name = mk(&font_aktie_21, lv_color_hex(theme_style::settings().pageAccent));
    lv_label_set_long_mode(l_name, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(l_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_size(l_name, 174, lv_font_get_line_height(&font_aktie_21));
    l_exch = mk(&font_de_14, C_MUTED);
    l_price = mk(&font_aktie_58b, C_INK);
    l_cur = mk(&font_aktie_32, C_SOFT);
    l_pct = mk(&font_aktie_28b, C_UP);
    l_abs = mk(&font_aktie_21, C_SOFT);
    l_year = mk(&font_de_18, C_MUTED); l_yearPct = mk(&font_de_18, C_UP);
    l_at = mk(&font_de_16, C_MUTED);
    l_msg = mk(&font_aktie_21, C_MUTED);
    lv_obj_set_style_text_align(l_msg, LV_TEXT_ALIGN_CENTER, 0);
}
void delete_labels() {
    for (lv_obj_t **o : { &l_name, &l_exch, &l_price, &l_cur, &l_pct, &l_abs, &l_year, &l_yearPct, &l_at, &l_msg })
        if (*o) { lv_obj_del(*o); *o = nullptr; }
}

void set_when() {
    const Quote &q = S->view;
    char t[48] = "";
    const uint32_t now = now_s();
    s_live = q.ok && now && now >= q.t0 && now <= q.t1 + LATE_S;
    if (q.ok) {
        const time_t w = s_live ? q.at : (q.always ? q.at : q.t1);
        struct tm a, b; const time_t n = now; localtime_r(&w, &a); localtime_r(&n, &b);
        static const char *DE[7] = { "SO", "MO", "DI", "MI", "DO", "FR", "SA" }, *EN[7] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
        const bool today = a.tm_yday == b.tm_yday && a.tm_year == b.tm_year;
        snprintf(t, sizeof(t), "%s %s%s%02d:%02d", s_live ? tr("AS OF", "STAND") : tr("CLOSE", "SCHLUSS"),
                 today ? "" : lang::de() ? DE[a.tm_wday] : EN[a.tm_wday], today ? "" : " ", a.tm_hour, a.tm_min);
    }
    lv_label_set_text(l_at, t);
    at_center(l_at, C0, 411);
}

void set_texts() {
    const Quote &q = S->view; const Slot &s = S->slot[s_cur];
    char t[80], v[40];
    snprintf(t, sizeof(t), "%s", s.label[0] ? s.label : q.ok ? q.name : s.sym);
    lv_label_set_text(l_name, t);
    at_center(l_name, C0, 126);
    for (char *p = strcpy(v, q.ok ? q.exch : ""); *p; ++p) *p = (char)toupper((uint8_t)*p);
    lv_label_set_text(l_exch, v);
    at_center(l_exch, C0, 147);
    for (lv_obj_t *o : { l_price, l_cur, l_pct, l_abs, l_year, l_yearPct }) if (!q.ok) lv_label_set_text(o, "");
    lv_label_set_text(l_msg, q.ok ? "" : !s.sym[0] ? tr("Choose shares at\ntheorb.local", "Aktien w\u00E4hlen unter\ntheorb.local")
                                  : s.said == aktienview::SAY_NO_ANSWER ? tr("Source not\nanswering", "Quelle antwortet\nnicht") : tr("Loading ...", "Lade Daten ..."));
    at_center(l_msg, C0, 233);
    set_when();
    if (!q.ok) return;
    const double dv = q.price - q.prev, pc = q.prev > 0 ? dv / q.prev * 100 : 0;
    const bool up = dv >= 0;
    const int dec = decimals(q);
    money(v, sizeof(v), q.price, dec);
    lv_label_set_text(l_price, v);
    lv_label_set_text(l_cur, sign_of(q));
    lv_obj_set_style_text_font(l_price, &font_aktie_58b, 0);
    lv_obj_update_layout(l_price);
    const bool big = lv_obj_get_width(l_price) + lv_obj_get_width(l_cur) < 262;
    if (!big) lv_obj_set_style_text_font(l_price, &font_preis_46b, 0);
    pair(l_price, l_cur, q.index ? 0 : 7, 192, big ? 9 : 6);
    money(v, sizeof(v), pc, 2);
    snprintf(t, sizeof(t), "%c%s %%", up ? '+' : '-', v);
    lv_label_set_text(l_pct, t);
    lv_obj_set_style_text_color(l_pct, up ? C_UP : C_DOWN, 0);
    at_center(l_pct, C0, 239);
    money(v, sizeof(v), dv, dec);
    // Before the opening, and on a weekend, these are still the last trading day's figures.
    const char *when = tr("today", "heute");
    if (const uint32_t now = now_s()) {
        const time_t a = q.t0, b = now;
        struct tm x, y; localtime_r(&a, &x); localtime_r(&b, &y);
        x.tm_hour = y.tm_hour = 12; x.tm_min = y.tm_min = x.tm_sec = y.tm_sec = 0; x.tm_isdst = y.tm_isdst = -1;
        const long days = lround(difftime(mktime(&y), mktime(&x)) / 86400.0);
        static const char *DE[7] = { "am So", "am Mo", "am Di", "am Mi", "am Do", "am Fr", "am Sa" };
        static const char *EN[7] = { "on Sun", "on Mon", "on Tue", "on Wed", "on Thu", "on Fri", "on Sat" };
        if (!q.always && days > 0) when = days == 1 ? tr("yesterday", "gestern") : lang::de() ? DE[x.tm_wday] : EN[x.tm_wday];
    }
    snprintf(t, sizeof(t), "%c%s %s %s", up ? '+' : '-', v, q.index ? tr("points", "Punkte") : sign_of(q), when);
    lv_label_set_text(l_abs, t);
    at_center(l_abs, C0, 269);
    if (q.ny > 1) {
        const double yp = (q.price / q.y[0] - 1) * 100;
        lv_label_set_text(l_year, tr("1 YEAR", "1 JAHR"));
        money(v, sizeof(v), yp, fabs(yp) >= 10 ? 0 : 1);
        snprintf(t, sizeof(t), "%c%s %%", yp >= 0 ? '+' : '-', v);
        lv_label_set_text(l_yearPct, t);
        lv_obj_set_style_text_color(l_yearPct, yp >= 0 ? C_UP : C_DOWN, 0);
        pair(l_year, l_yearPct, 9, 361);
    } else { lv_label_set_text(l_year, ""); lv_label_set_text(l_yearPct, ""); }
}

// The view's figures as a shape.
void shape_of(const Quote &q, Shape &s) {
    s.head = 0; s.hasYear = false; s.yearBase = YY + YH / 2;
    for (float &r : s.r) r = R_BASE;
    for (float &y : s.year) y = YY + YH / 2;
    if (!q.ok || q.n < 1) return;
    float far = (float)q.prev * 0.004f;                       // a quiet day stays a quiet line
    for (int i = 0; i < q.n; ++i) far = fmaxf(far, fabsf(q.c[i] - (float)q.prev));
    if (far <= 0) far = 1;
    const float span = (float)(q.t1 - q.t0);
    s.head = clamp01((q.t[q.n - 1] - q.t0) / span) * (NK - 1);
    int i = 0;
    for (int k = 0; k < NK; ++k) {
        const float t = (float)k / (NK - 1) * span;
        while (i < q.n - 2 && t > (float)(q.t[i + 1] - q.t0)) ++i;
        const int j = min(i + 1, q.n - 1);
        const float a = (float)(q.t[i] - q.t0), b = (float)(q.t[j] - q.t0), u = b > a ? clamp01((t - a) / (b - a)) : 1;
        s.r[k] = R_BASE + R_AMP * constrain((q.c[i] + (q.c[j] - q.c[i]) * u - (float)q.prev) / far, -1.0f, 1.0f);
    }
    if (q.ny > 1) {
        s.hasYear = true; s.yearUp = q.price >= q.y[0];
        float lo = (float)q.price, hi = lo;
        for (int m = 0; m < q.ny; ++m) { lo = fminf(lo, q.y[m]); hi = fmaxf(hi, q.y[m]); }
        if (hi <= lo) hi = lo + 1;
        auto h = [&](float c) { return YY + YH - YH * (c - lo) / (hi - lo); };
        for (int x = 0; x < YW; ++x) {
            const float u = (float)x / (YW - 1) * (q.ny - 1); const int a = min((int)u, q.ny - 2);
            const float ca = q.y[a], cb = a + 1 == q.ny - 1 ? (float)q.price : q.y[a + 1];
            s.year[x] = h(ca + (cb - ca) * (u - a));
        }
        s.yearBase = h(q.y[0]);
    }
}

void take_view() {
    portENTER_CRITICAL(&s_mux);
    S->view = S->pub[s_cur]; s_viewSeq = s_seq;
    portEXIT_CRITICAL(&s_mux);
}
// The figures now in the view, flowing over from what is on the glass.
void show_view(uint32_t ms) {
    const bool had = s_have;
    undo();
    D->from = D->now;
    shape_of(S->view, D->to);
    s_have = S->view.ok;
    if (!D->from.hasYear) { memcpy(D->from.year, D->to.year, sizeof(D->from.year)); D->from.yearBase = D->to.yearBase; }
    still();
    set_texts();
    const lv_area_t dots = { 190, 382, 276, 394 };
    lv_obj_invalidate_area(s_canvas, &dots);
    s_animAt = ms; s_animMs = had ? FLOW_MS : GROW_MS; s_anim = true; s_amp = 0;
    frame(ms, true);
    s_first = true;
}

void tick_cb(lv_timer_t *) {
    if (!s_active || !s_pix) return;
    const uint32_t ms = millis();
    if (s_seq != s_viewSeq) {
        // News of another share leaves this one alone.
        const Quote &p = S->pub[s_cur], &v = S->view;
        const bool same = p.ok == v.ok && p.price == v.price && p.at == v.at && p.ny == v.ny && p.ok && !strcmp(p.name, v.name);
        take_view();
        if (!same) show_view(ms); else set_when();
    }
    if (ms / 20000 != s_lastMin) { s_lastMin = ms / 20000; set_texts(); }
    if (!s_shown || lv_scr_act() != s_scr || lv_disp_get_scr_prev(NULL) || orb_screen_covered()) { if (s_anim) frame(ms); return; }
    static uint32_t n = 0, us = 0, since = 0;
    const uint32_t t0 = micros();
    s_amp = fminf(1, s_amp + 0.04f);
    if (s_anim) {
        if (s_first) { s_first = false; s_animAt = ms - 25; }   // the new words took a moment; do not skip that much of the way
        else s_us[4] += t0 - s_frameEnd;
        frame(ms);
        s_frameEnd = micros();
        ++s_flowN; if (!s_anim) { Serial.printf("[aktien] flow: %lu frames in %lu ms; aim %lu, ring %lu, year %lu, between %lu, waited %lu us\n", (unsigned long)s_flowN, (unsigned long)(ms - s_animAt),
            (unsigned long)(s_us[0] / s_flowN), (unsigned long)(s_us[1] / s_flowN), (unsigned long)(s_us[2] / s_flowN), (unsigned long)(s_us[4] / s_flowN), (unsigned long)(s_us[3] / s_flowN)); s_flowN = 0; memset(s_us, 0, sizeof(s_us)); }
    } else light(ms);
    ++n; us += micros() - t0;
    if (ms - since >= 15000) {
        if (since && ms - since < 17000) Serial.printf("[aktien] light %lu fps, %lu us each\n", (unsigned long)(n * 1000 / (ms - since)), (unsigned long)(us / n));
        since = ms; n = us = 0;
    }
}

void release_all() {
    if (s_canvas) { lv_obj_del(s_canvas); s_canvas = nullptr; }
    heap_caps_free(s_pix); s_pix = nullptr;
    heap_caps_free(s_ring); s_ring = nullptr;
    heap_caps_free(D); D = nullptr;
    s_undo = 0;
}

// A 12-place ISIN anywhere in the text, by its check digit.
bool isin_in(const char *s, char *out) {
    const size_t n = strlen(s);
    for (size_t i = 0; i + 12 <= n; ++i) {
        if ((i && isalnum((uint8_t)s[i - 1])) || isalnum((uint8_t)s[i + 12])) continue;
        int d[24], m = 0; bool ok = isalpha((uint8_t)s[i]) && isalpha((uint8_t)s[i + 1]) && isdigit((uint8_t)s[i + 11]);
        for (int k = 0; ok && k < 12; ++k) {
            const char c = (char)toupper((uint8_t)s[i + k]);
            if (isdigit((uint8_t)c)) d[m++] = c - '0';
            else if (isalpha((uint8_t)c)) { d[m++] = (c - 'A' + 10) / 10; d[m++] = (c - 'A' + 10) % 10; }
            else ok = false;
            out[k] = c;
        }
        if (!ok) continue;
        int sum = 0;
        for (int k = m - 1, dbl = 0; k >= 0; --k, dbl ^= 1) { const int v = d[k] * (dbl ? 2 : 1); sum += v / 10 + v % 10; }
        if (sum % 10 == 0) { out[12] = 0; return true; }
    }
    return false;
}

}  // namespace

namespace aktienview {

void init() {
    void *mem = heap_caps_calloc(1, sizeof(Shared), MALLOC_CAP_SPIRAM);
    if (mem) { S = new (mem) Shared(); load_slots(); }
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    s_timer = lv_timer_create(tick_cb, FRAME_MS, nullptr);
}

lv_obj_t *screen() { return s_scr; }

void onEnter() {
    if (!S) return;
    const uint32_t t0 = millis();
    s_pix = (lv_color_t *)heap_caps_malloc((size_t)SCR * SCR * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    D = (Draw *)heap_caps_calloc(1, sizeof(Draw), MALLOC_CAP_SPIRAM);
    if (D) ring_table();
    if (!s_pix || !D || !s_ring) { release_all(); diag::log("aktien: no PSRAM"); return; }
    look_tables();
    s_canvas = lv_canvas_create(s_scr);
    lv_canvas_set_buffer(s_canvas, s_pix, SCR, SCR, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(s_canvas);
    lv_obj_move_background(s_canvas);
    build_labels();
    if (!S->slot[s_cur].sym[0]) for (int i = 0; i < MAX; ++i) if (S->slot[i].sym[0]) { s_cur = i; break; }
    for (auto &o : D->old) o = { 1, 1, 0, 0 };
    s_have = false;
    shape_of(Quote(), D->now);
    take_view();
    s_active = true;
    show_view(millis());
    Serial.printf("[aktien] page built in %lu ms\n", (unsigned long)(millis() - t0));
}

void onExit() {
    s_active = false; s_anim = false;
    delete_labels();
    release_all();
}

void onTurn(int delta) {
    if (!S || !s_active || !delta) return;
    int to = s_cur;
    for (int k = 0; k < MAX; ++k) { to = (to + (delta > 0 ? 1 : MAX - 1)) % MAX; if (S->slot[to].sym[0]) break; }
    if (to == s_cur) return;
    s_cur = to;
    take_view();
    show_view(millis());
}

void setShown(bool shown) { s_shown = shown; }

const char *label(int i) { return S && i >= 0 && i < MAX ? S->slot[i].label : ""; }
const char *symbol(int i) { return S && i >= 0 && i < MAX ? S->slot[i].sym : ""; }

void set(int i, const char *label, const char *what) {
    if (!S || i < 0 || i >= MAX) return;
    // Undo a link's percent signs, trim.
    char w[256]; size_t o = 0;
    for (; *what && o + 1 < sizeof(w); ++what) {
        if (*what == '%' && isxdigit((uint8_t)what[1]) && isxdigit((uint8_t)what[2])) {
            const char h[3] = { what[1], what[2], 0 }; w[o++] = (char)strtol(h, nullptr, 16); what += 2;
        } else if (o || *what != ' ') w[o++] = *what;
    }
    while (o && w[o - 1] == ' ') --o;
    w[o] = 0;
    Slot &s = S->slot[i];
    const bool same = !strcmp(w, s.sym);
    // The name in the box belonged to the old share when only the link was changed.
    const bool oldName = !same && !strcmp(label, s.label);
    char sym[24] = "", ask[64] = "", isin[13];
    Say bad = SAY_OK;
    const char *y = strstr(w, "/quote/");
    if (same || !w[0]) {}
    else if (y) { y += 7; size_t n = strcspn(y, "/?#& "); if (n && n < sizeof(sym)) { memcpy(sym, y, n); sym[n] = 0; } else bad = SAY_NO_ISIN; }
    else if (isin_in(w, isin)) snprintf(ask, sizeof(ask), "%s", isin);
    else if (strstr(w, "://") || !strncmp(w, "www.", 4)) bad = SAY_NO_ISIN;
    else {
        bool plain = true, digit = false;
        for (const char *p = w; *p; ++p) { plain &= isalnum((uint8_t)*p) != 0; digit |= isdigit((uint8_t)*p) != 0; }
        if (o == 6 && plain && digit) bad = SAY_WKN;           // the search takes 716460 for a share in Taipei
        else if ((w[0] == '^' || strpbrk(w, ".=")) && !strchr(w, ' ') && o < sizeof(sym)) snprintf(sym, sizeof(sym), "%s", w);
        else snprintf(ask, sizeof(ask), "%.63s", w);
    }
    portENTER_CRITICAL(&s_mux);
    if (bad == SAY_OK) snprintf(ask[0] ? s.askLabel : s.label, sizeof(s.label), "%s", oldName || !w[0] ? "" : label);
    s.said = bad;
    if (!w[0] || sym[0]) {
        snprintf(s.sym, sizeof(s.sym), "%s", sym);
        s.gotAt = s.tryMs = s.yearTryMs = 0; s.yearDay = s.idleDay = 0;
        s.asking = false; s.check = sym[0] != 0;
        S->pub[i].ok = false; S->pub[i].ny = 0;
    } else if (ask[0]) { memcpy(s.ask, ask, sizeof(ask)); s.asking = true; }
    s_seq = s_seq + 1;
    portEXIT_CRITICAL(&s_mux);
    save_slot(i);
}

Say say(int i, char *found, size_t n) {
    if (n) found[0] = 0;
    if (!S || i < 0 || i >= MAX) return SAY_EMPTY;
    const Slot &s = S->slot[i]; const Quote &q = S->pub[i];
    if (s.asking) return SAY_SEARCHING;
    if (s.said != SAY_OK) return s.said;
    if (!s.sym[0]) return SAY_EMPTY;
    if (s.check) return SAY_LOADING;
    if (q.ok) { char v[40]; money(v, sizeof(v), q.price, decimals(q)); snprintf(found, n, "%s, %s, %s %s", q.name, q.exch, v, q.index ? tr("points", "Punkte") : q.cur); }
    return SAY_OK;
}

bool fetchWanted() { int i; return next_job(i) != JOB_NONE; }

void fetch() {
    int i = 0;
    const Job j = next_job(i);
    if (j == JOB_NONE) return;
    NetTlsPermit tls;
    if (j == JOB_FIND) do_find(i); else if (j == JOB_DAY) do_day(i); else do_year(i);
}

}  // namespace aktienview
