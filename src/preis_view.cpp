#include "preis_view.h"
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
#include "net_fetch.h"
#include "radio.h"
#include "tibber.h"

LV_FONT_DECLARE(font_preis_46b);   // Montserrat 700: the price now
LV_FONT_DECLARE(font_preis_12);    // Montserrat 600: MIN, the average sign, MAX
LV_FONT_DECLARE(font_strom_20b);   // Montserrat 700: the three figures under the chart

// How it is put together.
//
// The feed task asks, while the page is open and at most every PREIS_REFRESH_MS:
//   1. once per location, OpenStreetMap's Nominatim for the postcode (kept in NVS, never shown);
//   2. stromnetz-live for that postcode's net fees, taxes and levies and the place's name;
//   3. Energy-Charts for today's exchange price of every quarter hour, or aWATTar for every
//      hour when Energy-Charts does not answer (it was down on 2026-12-29).
// The finished day is kept in NVS: the prices were fixed the day before, so a restart shows them
// at once and an outage later in the day changes nothing.
// The household price of a quarter hour is then (exchange + fees + taxes and levies) plus VAT,
// which is exactly how stromnetz-live arrives at its own figures (checked against its minimum,
// maximum and "now" on 2026-12-27). That gives the whole day's curve, not just the price now.
//
// The LVGL side draws one canvas: the day as 24 bars around the ring, longer and redder the
// dearer the hour, the hours gone dimmed, the sun at the time now, a green arc over the cheapest
// three hours still ahead; inside, the chart of every quarter hour. It redraws once a minute and
// while it grows in; words are LVGL labels. All of it is PSRAM and given back on exit.
//
// Angles run clockwise from 12 o'clock. The ring is a 24-hour dial like the Tagesring theme's:
// midnight at the bottom, noon at the top.

namespace {

constexpr int   SCR = SCREEN_W;
constexpr float CX = 233.0f, CY = 233.0f;
constexpr float RING_R = 212.0f;
constexpr float RAD = 0.017453293f;
constexpr int   NQ = 96;                                   // quarter hours in a day
constexpr uint32_t FRAME_MS = 33, ANIM_MS = 900;
// The chart.
constexpr float GX0 = 118, GX1 = 348, GY0 = 206, GY1 = 300;
// MIN, average, MAX: close enough together that the longest bar (to RING_R - 48) stays clear of them.
constexpr float FIG_DX = 64, FIG_Y = 335, FIG_VY = 355, FIG_GOT = 376;

const lv_color_t C_GREEN = LV_COLOR_MAKE(0x2F, 0xBF, 0x5F);
const lv_color_t C_AMBER = LV_COLOR_MAKE(0xE0, 0xA0, 0x30);
const lv_color_t C_RED   = LV_COLOR_MAKE(0xE0, 0x56, 0x3A);
const lv_color_t C_SUN   = LV_COLOR_MAKE(0xF2, 0xC2, 0x30);
const lv_color_t C_SOFT  = LV_COLOR_MAKE(0xCC, 0xCC, 0xCC);
const lv_color_t C_LIGHT = LV_COLOR_MAKE(0xDD, 0xDD, 0xDD);
const lv_color_t C_MUTED = LV_COLOR_MAKE(0x88, 0x88, 0x88);
const lv_color_t C_TRACK = LV_COLOR_MAKE(0x22, 0x22, 0x22);

// ---- the data -------------------------------------------------------------------------------
enum State : uint8_t { ST_NONE, ST_OK, ST_NOLOC, ST_ABROAD, ST_NOPLZ, ST_FAIL, ST_KEY, ST_NOHOME, ST_NOTEURO };
struct Data {
    State    state = ST_NONE;
    char     ort[40] = "";
    int      day = 0;                // yyyymmdd (local) the curve is for
    float    q[NQ] = {};             // household price, ct/kWh gross
    bool     qv[NQ] = {};
    float    fees = 0, vat = 19;     // net fees + taxes and levies (ct), VAT (%)
    bool     haveFees = false;
    bool     full = false;           // the quarter-hour curve, not the hourly stand-in
    time_t   got = 0;                // when these prices were fetched, shown under them
    bool     tibber = false;         // from the customer's Tibber contract (tibber.h)
};
struct Shared { Data pub, work, view; };
Shared *S = nullptr;
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t s_seq = 0;
volatile bool s_shown = true, s_active = false, s_ask = false;
uint32_t s_lastTry = 0;
volatile bool s_pubFull = false;
volatile bool s_refused = false;      // Tibber said no for good: a wrong key, no contract, not euro
volatile int s_pubDay = 0;           // the published curve's day, for fetchWanted()

// The postcode, as NVS keeps it, and where it was looked up.
char  s_plz[8] = "", s_cc[4] = "";
float s_plzLat = 1000, s_plzLon = 1000;
bool  s_plzLoaded = false;

int today_key() {
    const time_t t = time(nullptr);
    if (t < 1700000000) return 0;
    struct tm lt; localtime_r(&t, &lt);
    return (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;
}

// What the page shows, worked out from the data and the time.
struct Fig {
    bool  curve = false;             // a curve for today
    float mn = 0, mx = 0, avg = 0, now = 0;
    float nowQ = 0;                  // the time now in quarter hours, with the fraction
    int   cheap = -1;                // first quarter of the cheapest three hours still ahead
    float hour[24] = {}; bool hv[24] = {};
};
Fig figures(const Data &d) {
    Fig f;
    const time_t t = time(nullptr);
    struct tm lt; localtime_r(&t, &lt);
    f.nowQ = (lt.tm_hour * 60 + lt.tm_min + lt.tm_sec / 60.0f) / 15.0f;
    if (d.state != ST_OK || d.day != today_key()) return f;
    int n = 0; float sum = 0; f.mn = 1e9f; f.mx = -1e9f;
    for (int i = 0; i < NQ; ++i) if (d.qv[i]) { f.mn = fminf(f.mn, d.q[i]); f.mx = fmaxf(f.mx, d.q[i]); sum += d.q[i]; ++n; }
    if (n < 4) return f;
    f.curve = true;
    f.avg = sum / n;
    const int qi = (int)f.nowQ < NQ ? (int)f.nowQ : NQ - 1;
    f.now = d.q[qi];
    for (int i = qi; i >= 0; --i) if (d.qv[i]) { f.now = d.q[i]; break; }   // a gap: the last known
    for (int h = 0; h < 24; ++h) {
        float s = 0; int k = 0;
        for (int j = 0; j < 4; ++j) if (d.qv[h * 4 + j]) { s += d.q[h * 4 + j]; ++k; }
        if (k) { f.hour[h] = s / k; f.hv[h] = true; }
    }
    // The cheapest twelve quarters in a row from now on; after 21:00 that is simply the last three
    // hours of the day, the one window left.
    int start = qi; if (start > NQ - 12) start = NQ - 12;
    float best = 1e9f;
    for (int s0 = start; s0 <= NQ - 12; ++s0) {
        float s = 0; bool ok = true;
        for (int j = 0; j < 12; ++j) { if (!d.qv[s0 + j]) { ok = false; break; } s += d.q[s0 + j]; }
        if (ok && s < best) { best = s; f.cheap = s0; }
    }
    return f;
}

// ---- the LVGL side --------------------------------------------------------------------------
lv_obj_t   *s_scr = nullptr, *s_canvas = nullptr;
lv_timer_t *s_timer = nullptr;
lv_color_t *s_pix = nullptr;
uint32_t    s_viewSeq = 0;
Fig         s_fig;
int         s_lastMin = -1;
uint32_t    s_animAt = 0; bool s_anim = false, s_dirty = false;
// The knob's hour: -1 is now. Chosen, the price, the sun and the chart's mark show that hour.
int         s_selH = -1;
uint32_t    s_selAt = 0;

lv_obj_t *l_ort, *l_price, *l_unit, *l_msg, *l_max, *l_min, *l_hr[5], *l_sl[3], *l_sv[3], *l_dial[4], *l_title, *l_got = nullptr;

// ---- drawing (the Stromnetz page's smoothed primitives) --------------------------------------
inline void blend(lv_color_t *buf, int x, int y, lv_color_t c, float a) {
    if ((unsigned)x >= (unsigned)SCR || (unsigned)y >= (unsigned)SCR || a <= 0.004f) return;
    lv_color_t &d = buf[y * SCR + x];
    d = a >= 0.996f ? c : lv_color_mix(c, d, (uint8_t)(a * 255));
}
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline void pt(float r, float deg, float &x, float &y) { x = CX + r * sinf(deg * RAD); y = CY - r * cosf(deg * RAD); }

void arc(lv_color_t *buf, float r0, float r1, float a0, float a1, lv_color_t c, float alpha = 1) {
    const float span = a1 - a0;
    if (span <= 0) return;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f, x, y;
    auto grow = [&](float r, float a) { pt(r, a, x, y); bx0 = fminf(bx0, x); bx1 = fmaxf(bx1, x); by0 = fminf(by0, y); by1 = fmaxf(by1, y); };
    grow(r0, a0); grow(r1, a0); grow(r0, a1); grow(r1, a1);
    for (int q = -360; q <= 720; q += 90) if (q > a0 && q < a1) grow(r1, (float)q);
    for (int py = (int)floorf(by0) - 1; py <= (int)ceilf(by1) + 1; ++py)
        for (int px = (int)floorf(bx0) - 1; px <= (int)ceilf(bx1) + 1; ++px) {
            const float dx = px + 0.5f - CX, dy = py + 0.5f - CY;
            const float r = sqrtf(dx * dx + dy * dy);
            const float cr = clamp01(r1 + 0.5f - r) * clamp01(r - r0 + 0.5f);
            if (cr <= 0) continue;
            const float a = atan2f(dx, -dy) / RAD;
            float rel = fmodf(a - a0, 360.0f); if (rel < 0) rel += 360.0f;
            float ca;
            if (rel <= span) ca = clamp01(fminf(rel, span - rel) * RAD * r + 0.5f);
            else             ca = clamp01(0.5f - fminf(rel - span, 360.0f - rel) * RAD * r);
            blend(buf, px, py, c, cr * ca * alpha);
        }
}
void seg(lv_color_t *buf, float x0, float y0, float x1, float y1, float w, lv_color_t c, float alpha = 1) {
    const float hw = w / 2, dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    for (int py = (int)floorf(fminf(y0, y1) - hw - 1); py <= (int)ceilf(fmaxf(y0, y1) + hw + 1); ++py)
        for (int px = (int)floorf(fminf(x0, x1) - hw - 1); px <= (int)ceilf(fmaxf(x0, x1) + hw + 1); ++px) {
            const float qx = px + 0.5f - x0, qy = py + 0.5f - y0;
            const float t = l2 > 0 ? clamp01((qx * dx + qy * dy) / l2) : 0;
            const float ex = qx - t * dx, ey = qy - t * dy;
            blend(buf, px, py, c, clamp01(hw + 0.5f - sqrtf(ex * ex + ey * ey)) * alpha);
        }
}
void disc(lv_color_t *buf, float cx, float cy, float r, lv_color_t c, float alpha = 1) {
    for (int py = (int)(cy - r - 1); py <= (int)(cy + r + 1); ++py)
        for (int px = (int)(cx - r - 1); px <= (int)(cx + r + 1); ++px) {
            const float d = sqrtf((px + 0.5f - cx) * (px + 0.5f - cx) + (py + 0.5f - cy) * (py + 0.5f - cy));
            blend(buf, px, py, c, clamp01(r + 0.5f - d) * alpha);
        }
}
void rect(lv_color_t *buf, int x, int y, int w, int h, lv_color_t c, float alpha = 1) {
    for (int py = y; py < y + h; ++py) for (int px = x; px < x + w; ++px) blend(buf, px, py, c, alpha);
}

// Green, amber, red: where a price sits between the day's cheapest and dearest.
lv_color_t price_col(float v) {
    const float span = s_fig.mx - s_fig.mn;
    const float t = span > 0.05f ? clamp01((v - s_fig.mn) / span) : 0.5f;
    return t < 0.5f ? lv_color_mix(C_AMBER, C_GREEN, (uint8_t)(t * 2 * 255))
                    : lv_color_mix(C_RED, C_AMBER, (uint8_t)((t - 0.5f) * 2 * 255));
}
inline float h2a(float hours) { return hours * 15.0f + 180.0f; }
inline float gx(float q) { return GX0 + (GX1 - GX0) * q / (NQ - 1); }
inline float gy(float v) {
    const float span = s_fig.mx - s_fig.mn;
    return span > 0.05f ? GY1 - (GY1 - GY0) * (v - s_fig.mn) / span : (GY0 + GY1) / 2;
}

float ease(float t) { t = clamp01(t); const float u = 1 - t; return 1 - u * u * u; }

void frame(uint32_t now) {
    memset(s_pix, 0, (size_t)SCR * SCR * sizeof(lv_color_t));
    const Fig &f = s_fig;
    const Data &d = S->view;
    float e = 1;
    if (s_anim) { e = ease((float)(now - s_animAt) / ANIM_MS); if (now - s_animAt >= ANIM_MS) s_anim = false; }
    const int hourNow = (int)(f.nowQ / 4);
    // The ring: one bar per hour.
    for (int h = 0; h < 24; ++h) {
        const float a0 = h2a((float)h) + 1.2f, a1 = h2a((float)h + 1) - 1.2f;
        if (!f.curve || !f.hv[h]) { arc(s_pix, RING_R - 6, RING_R + 6, a0, a1, C_TRACK); continue; }
        const float span = f.mx - f.mn;
        const float t = span > 0.05f ? clamp01((f.hour[h] - f.mn) / span) : 0.5f;
        const float len = (14 + 34 * t) * e;
        arc(s_pix, RING_R - len, RING_R + 6, a0, a1, price_col(f.hour[h]), h < hourNow ? 0.28f : 0.95f);
    }
    float x, y;
    // The dial: a fine mark for every hour outside the bars, and at 0, 6, 12 and 18 a round plate
    // carrying its number (the numbers are labels), so the ring reads as the 24-hour clock it is.
    for (int h = 0; h < 24; ++h) {
        if (h % 6 == 0) continue;
        float x0, y0, x1, y1;
        pt(RING_R + 11, h2a((float)h), x0, y0); pt(RING_R + 15, h2a((float)h), x1, y1);
        seg(s_pix, x0, y0, x1, y1, 1.5f, lv_color_hex(0x555555));
    }
    for (int h = 0; h < 24; h += 6) {
        pt(RING_R + 1, h2a((float)h), x, y);
        disc(s_pix, x, y, 13.1f, lv_color_hex(0x666666));
        disc(s_pix, x, y, 11.9f, lv_color_black());
    }
    if (f.curve && f.cheap >= 0 && !d.tibber)           // not with Tibber: the owner's wish (3.6.0)
        arc(s_pix, RING_R + 13, RING_R + 17, h2a(f.cheap / 4.0f) + 1, h2a((f.cheap + 12) / 4.0f) - 1, C_GREEN, e);
    // The sun: the time now, or the middle of the hour the knob has chosen.
    const bool sel = s_selH >= 0 && f.curve;
    pt(RING_R, h2a(sel ? s_selH + 0.5f : f.nowQ / 4.0f), x, y);
    disc(s_pix, x, y, 17, C_SUN, 0.25f);
    disc(s_pix, x, y, 11, lv_color_black());
    disc(s_pix, x, y, 9, C_SUN);
    if (f.curve) {
        const float reveal = GX0 + (GX1 - GX0) * e;
        // The cheapest three hours, behind everything.
        if (f.cheap >= 0) {
            const int bx = (int)(gx((float)f.cheap) - 3), bw = (int)(gx((float)f.cheap + 11) + 3) - bx;
            rect(s_pix, bx, (int)GY0 - 8, bw, (int)(GY1 - GY0) + 8, C_GREEN, 0.13f * e);
        }
        // The day's average, dashed.
        for (float xx = GX0; xx < GX1; xx += 8) seg(s_pix, xx, gy(f.avg), fminf(xx + 4, GX1), gy(f.avg), 1.5f, lv_color_hex(0x444444));
        // Under the curve, faintly, in each quarter's colour.
        for (int px = (int)GX0; px <= (int)GX1 && px <= reveal; ++px) {
            const float qf = (px - GX0) / (GX1 - GX0) * (NQ - 1);
            const int i = (int)qf; const int j = i + 1 < NQ ? i + 1 : i;
            if (!d.qv[i] || !d.qv[j]) continue;
            const float v = d.q[i] + (d.q[j] - d.q[i]) * (qf - i);
            const lv_color_t c = price_col(v);
            for (int py = (int)gy(v); py < (int)GY1; ++py) blend(s_pix, px, py, c, 0.22f);
        }
        // The curve.
        for (int i = 0; i + 1 < NQ; ++i) {
            if (!d.qv[i] || !d.qv[i + 1] || gx((float)i) > reveal) continue;
            seg(s_pix, gx((float)i), gy(d.q[i]), gx((float)i + 1), gy(d.q[i + 1]), 3.5f, price_col((d.q[i] + d.q[i + 1]) / 2));
        }
        // Now: a dashed line down the chart and the sun on the curve.
        const float nx = gx(sel ? s_selH * 4 + 1.5f : fminf(f.nowQ, NQ - 1.0f));
        const float ny = gy(sel ? f.hour[s_selH] : f.now);
        for (float yy = GY0 - 8; yy < GY1; yy += 6) seg(s_pix, nx, yy, nx, fminf(yy + 3, GY1), 1.5f, lv_color_hex(0xBBBBBB));
        if (e >= 0.999f) {
            disc(s_pix, nx, ny, 8, lv_color_black());
            disc(s_pix, nx, ny, 6, C_SUN);
        }
    }
    lv_obj_invalidate(s_canvas);
}

// ---- words ---------------------------------------------------------------------------------
void num(char *out, size_t n, float v, int dec) {
    snprintf(out, n, "%.*f", dec, v);
    if (lang::de()) for (char *p = out; *p; ++p) if (*p == '.') *p = ',';
}
lv_obj_t *mk(const lv_font_t *f, lv_color_t c, int spacing = 0) {
    lv_obj_t *l = lv_label_create(s_scr);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_obj_set_style_text_letter_space(l, spacing, 0);
    lv_label_set_text(l, "");
    return l;
}
void at_center(lv_obj_t *l, float cx, float cy) { lv_obj_align(l, LV_ALIGN_CENTER, (int)lroundf(cx - CX), (int)lroundf(cy - CY)); }
void at_left(lv_obj_t *l, int x, int cy) { lv_obj_update_layout(l); lv_obj_set_pos(l, x, cy - lv_obj_get_height(l) / 2); }
void show(lv_obj_t *l, bool on) { if (on) lv_obj_clear_flag(l, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN); }

void build_labels() {
    l_ort = mk(&font_de_20, C_SOFT);
    l_price = mk(&font_preis_46b, C_GREEN);
    l_unit = mk(&font_de_18, C_SOFT);
    l_msg = mk(&font_de_18, C_MUTED);
    lv_obj_set_style_text_align(l_msg, LV_TEXT_ALIGN_CENTER, 0);
    l_max = mk(&font_de_14, C_SOFT);
    l_min = mk(&font_de_14, C_SOFT);
    static const int HR[5] = { 0, 6, 12, 18, 23 };
    for (int i = 0; i < 5; ++i) {
        l_hr[i] = mk(&font_de_12, C_MUTED);
        char t[4]; snprintf(t, sizeof(t), "%02d", HR[i]);
        lv_label_set_text(l_hr[i], t);
        at_center(l_hr[i], gx(HR[i] * 4.0f), GY1 + 17);
    }
    static const char *SL[3] = { "MIN", "\xC3\x98", "MAX" };
    for (int i = 0; i < 3; ++i) {
        l_sl[i] = mk(&font_preis_12, C_MUTED, 1);
        lv_label_set_text(l_sl[i], SL[i]);
        at_center(l_sl[i], CX + FIG_DX * (i - 1), FIG_Y);
        l_sv[i] = mk(&font_strom_20b, C_LIGHT);
    }
    lv_label_set_text(l_unit, "ct/kWh");
    l_got = mk(&font_de_12, C_MUTED);
    // What the page is, faintly, above the place.
    l_title = mk(&font_de_12, C_MUTED, 3);
    for (int i = 0; i < 4; ++i) {
        l_dial[i] = mk(&font_de_14, C_LIGHT);
        char t[4]; snprintf(t, sizeof(t), "%d", i * 6);
        lv_label_set_text(l_dial[i], t);
        float x, y; pt(RING_R + 1, h2a(i * 6.0f), x, y);
        at_center(l_dial[i], x, y);
    }
}

void delete_labels() {
    lv_obj_t **all[] = { &l_ort, &l_price, &l_unit, &l_msg, &l_max, &l_min,
                         &l_hr[0], &l_hr[1], &l_hr[2], &l_hr[3], &l_hr[4],
                         &l_sl[0], &l_sl[1], &l_sl[2], &l_sv[0], &l_sv[1], &l_sv[2],
                         &l_dial[0], &l_dial[1], &l_dial[2], &l_dial[3], &l_title, &l_got };
    for (lv_obj_t **o : all) if (*o) { lv_obj_del(*o); *o = nullptr; }
}

void set_texts() {
    const Fig &f = s_fig;
    const Data &d = S->view;
    char t[64];
    const bool c = f.curve;
    const bool sel = c && s_selH >= 0 && f.hv[s_selH];
    if (sel) snprintf(t, sizeof(t), tr("%02d:00 - %02d:00", "%d - %d Uhr"), s_selH, s_selH + 1);
    else snprintf(t, sizeof(t), "%s", d.ort[0] ? d.ort : tr("Power price", "Strompreis"));
    lv_label_set_text(l_ort, t);
    lv_obj_set_style_text_color(l_ort, sel ? C_SUN : C_SOFT, 0);
    at_center(l_ort, CX, 98);
    show(l_price, c); show(l_unit, c); show(l_max, c); show(l_min, c);
    for (auto l : l_hr) show(l, c);
    for (auto l : l_sl) show(l, c);
    for (auto l : l_sv) show(l, c);
    show(l_got, c && d.got && !d.tibber);
    show(l_msg, !c);
    if (d.tibber) {                                    // the source and how old its prices are, in one line
        struct tm g; localtime_r(&d.got, &g);
        strftime(t, sizeof(t), tr("Tibber - %d %b %Y %H:%M", "Tibber - %d.%m.%Y %H:%M"), &g);
        lv_label_set_text(l_title, t);
    } else lv_label_set_text(l_title, tr("GROSS POWER PRICE", "STROMPREIS BRUTTO"));
    lv_obj_set_style_text_font(l_title, d.tibber ? &font_de_14 : &font_de_12, 0);
    lv_obj_set_style_text_letter_space(l_title, d.tibber ? 1 : 3, 0);
    at_center(l_title, CX, 180);
    show(l_title, c);                                  // with the price it names
    if (!c) {
        const char *m;
        switch (d.state) {
            case ST_NOLOC:  m = tr("No location set", "Kein Standort gesetzt"); break;
            case ST_ABROAD: m = tr("Prices for\nGermany only", "Preise nur\nf\xC3\xBCr Deutschland"); break;
            case ST_NOPLZ:  m = tr("No postcode\nfor this location", "Keine Postleitzahl\nf\xC3\xBCr diesen Standort"); break;
            case ST_KEY:    m = tr("Tibber refuses the key.\nSee theorb.local", "Tibber lehnt den\nSchl\xC3\xBCssel ab.\nSiehe theorb.local"); break;
            case ST_NOHOME: m = tr("No Tibber contract\nwith prices", "Kein Tibber-Vertrag\nmit Preisen"); break;
            case ST_NOTEURO: m = tr("Tibber prices\nin euro only", "Tibber-Preise\nnur in Euro"); break;
            case ST_FAIL:   m = d.tibber ? tr("TIBBER IS NOT ANSWERING", "TIBBER ANTWORTET NICHT") : tr("SOURCE NOT ANSWERING", "QUELLE ANTWORTET NICHT"); break;
            default:        m = tr("LOADING ...", "LADE DATEN ..."); break;
        }
        lv_label_set_text(l_msg, m);
        at_center(l_msg, CX, 250);
        return;
    }
    // The price now and its unit, centred together, the unit on the digits' baseline.
    const float shown = sel ? f.hour[s_selH] : f.now;   // the hour's average, or the quarter now
    num(t, sizeof(t), shown, 1);
    lv_label_set_text(l_price, t);
    lv_obj_set_style_text_color(l_price, price_col(shown), 0);
    lv_obj_update_layout(l_price); lv_obj_update_layout(l_unit);
    const int wp = lv_obj_get_width(l_price), wu = lv_obj_get_width(l_unit), gap = 7;
    const int left = (int)CX - (wp + gap + wu) / 2;
    at_left(l_price, left, 140);
    at_left(l_unit, left + wp + gap, 150);
    if (d.got) {                                        // how old the prices are
        struct tm g; localtime_r(&d.got, &g);
        strftime(t, sizeof(t), tr("As of %d %b %H:%M", "Stand %d.%m. %H:%M"), &g);
        lv_label_set_text(l_got, t);
        at_center(l_got, CX, FIG_GOT);
    }
    // The chart's scale and the three figures.
    snprintf(t, sizeof(t), "%d", (int)lroundf(f.mx)); lv_label_set_text(l_max, t); at_left(l_max, (int)GX1 + 8, (int)gy(f.mx));
    snprintf(t, sizeof(t), "%d", (int)lroundf(f.mn)); lv_label_set_text(l_min, t); at_left(l_min, (int)GX1 + 8, (int)gy(f.mn));
    const float v[3] = { f.mn, f.avg, f.mx };
    const lv_color_t vc[3] = { C_GREEN, C_LIGHT, C_RED };
    for (int i = 0; i < 3; ++i) {
        num(t, sizeof(t), v[i], 1);
        lv_label_set_text(l_sv[i], t);
        lv_obj_set_style_text_color(l_sv[i], vc[i], 0);
        at_center(l_sv[i], CX + FIG_DX * (i - 1), FIG_VY);
    }
}

void refresh_fig() {
    s_fig = figures(S->view);
    set_texts();
}

void tick_cb(lv_timer_t *) {
    if (!s_active || !s_pix) return;
    const uint32_t now = millis();
    bool fresh = false;
    portENTER_CRITICAL(&s_mux);
    if (s_seq != s_viewSeq) { S->view = S->pub; s_viewSeq = s_seq; fresh = true; }
    portEXIT_CRITICAL(&s_mux);
    const time_t t = time(nullptr);
    struct tm lt; localtime_r(&t, &lt);
    const int minute = lt.tm_hour * 60 + lt.tm_min;
    if (fresh) {
        const bool had = s_fig.curve;
        refresh_fig();
        if (s_fig.curve && !had) { s_animAt = now; s_anim = true; }
        s_dirty = true;
    } else if (minute != s_lastMin) {                   // the sun moves on; a new quarter, a new price
        refresh_fig();
        s_dirty = true;
    }
    s_lastMin = minute;
    if (s_selH >= 0 && now - s_selAt >= PREIS_SCRUB_MS) { s_selH = -1; set_texts(); s_dirty = true; }
    if (s_anim || s_dirty) { s_dirty = false; frame(now); }
}

void release_all() {
    if (s_canvas) { lv_obj_del(s_canvas); s_canvas = nullptr; }
    if (s_pix) { heap_caps_free(s_pix); s_pix = nullptr; }
}

// ---- the postcode ----------------------------------------------------------------------------
void load_plz() {
    if (s_plzLoaded) return;
    Preferences p;
    if (p.begin("capsuleradar", true)) {               // the Orb's one namespace (see main.cpp)
        p.getString("spPlz", s_plz, sizeof(s_plz));
        p.getString("spCC", s_cc, sizeof(s_cc));
        s_plzLat = p.getFloat("spLat", 1000);
        s_plzLon = p.getFloat("spLon", 1000);
        p.end();
    }
    s_plzLoaded = true;
}
void save_plz() {
    Preferences p;
    if (!p.begin("capsuleradar", false)) return;
    p.putString("spPlz", s_plz);
    p.putString("spCC", s_cc);
    p.putFloat("spLat", s_plzLat);
    p.putFloat("spLon", s_plzLon);
    p.end();
}
// Asks Nominatim once for where the Orb stands; false when it did not answer.
bool lookup_plz(double lat, double lon) {
    char url[200];
    // Rounded to three places, about 100 m: enough for a postcode, no more than that leaves the Orb.
    snprintf(url, sizeof(url), "%s?lat=%.3f&lon=%.3f&format=jsonv2&zoom=16&addressdetails=1", PREIS_GEO_URL, lat, lon);
    uint8_t *body = nullptr; size_t len = 0;
    if (!net_fetch_psram(url, ADSB_USER_AGENT, &body, &len, 16384, 6000, 12000)) return false;
    JsonDocument filter;
    filter["address"]["postcode"] = true; filter["address"]["country_code"] = true; filter["error"] = true;
    JsonDocument doc;
    const DeserializationError e = deserializeJson(doc, (const char *)body, len, DeserializationOption::Filter(filter));
    heap_caps_free(body);
    if (e) { Serial.printf("[preis] nominatim: %s\n", e.c_str()); return false; }
    const char *pc = doc["address"]["postcode"] | "";
    const char *cc = doc["address"]["country_code"] | "";
    // Five digits from the front: "21335;21337" and "D-21335" both happen.
    s_plz[0] = 0;
    for (const char *p = pc; *p; ++p)
        if (isdigit((unsigned char)p[0]) && strlen(p) >= 5 && isdigit((unsigned char)p[1]) && isdigit((unsigned char)p[2])
            && isdigit((unsigned char)p[3]) && isdigit((unsigned char)p[4])) { memcpy(s_plz, p, 5); s_plz[5] = 0; break; }
    snprintf(s_cc, sizeof(s_cc), "%s", cc[0] ? cc : "-");
    s_plzLat = (float)lat; s_plzLon = (float)lon;
    save_plz();
    Serial.printf("[preis] postcode looked up (%s)\n", s_cc);   // the postcode itself stays off the log
    return true;
}

void publish(const Data &w) {
    portENTER_CRITICAL(&s_mux);
    S->pub = w; s_seq = s_seq + 1; s_pubDay = w.day; s_pubFull = w.full;
    portEXIT_CRITICAL(&s_mux);
}

// Today's finished curve in NVS, about 400 bytes, written once or twice a day.
struct Saved {
    uint32_t ver; int32_t day; float lat, lon, fees, vat; char ort[40]; uint8_t full;
    int64_t  got;
    int16_t  q[NQ];                  // 1/100 ct; INT16_MIN = no value
};
constexpr uint32_t SAVED_VER = 0x50520001;
float s_curveLat = 1000, s_curveLon = 1000;     // where the published curve is for
bool same_place(double lat, double lon) { return fabsf(s_curveLat - (float)lat) <= 0.01f && fabsf(s_curveLon - (float)lon) <= 0.01f; }

void save_day(const Data &w, double lat, double lon) {
    Saved v = {};
    v.ver = SAVED_VER + w.tibber; v.day = w.day; v.lat = s_curveLat = (float)lat; v.lon = s_curveLon = (float)lon;
    v.fees = w.fees; v.vat = w.vat; v.full = w.full; v.got = w.got;
    snprintf(v.ort, sizeof(v.ort), "%s", w.ort);
    for (int i = 0; i < NQ; ++i) v.q[i] = w.qv[i] ? (int16_t)lroundf(fmaxf(-300, fminf(300, w.q[i])) * 100) : INT16_MIN;
    Preferences p;
    if (!p.begin("capsuleradar", false)) return;
    Saved old = {};
    if (p.getBytes("spDay", &old, sizeof(old)) != sizeof(old) || memcmp(&old, &v, sizeof(v))) p.putBytes("spDay", &v, sizeof(v));
    p.end();
}

void load_day() {
    Preferences p;
    if (!p.begin("capsuleradar", true)) return;
    Saved v = {};
    const bool ok = p.isKey("spDay") && p.getBytes("spDay", &v, sizeof(v)) == sizeof(v) && v.ver == SAVED_VER + tibber::on();   // a day from the other source is no use
    p.end();
    if (!ok) return;
    Data &w = S->work;
    w.tibber = tibber::on();
    w.state = ST_OK; w.day = v.day; w.fees = v.fees; w.vat = v.vat; w.haveFees = true; w.full = v.full; w.got = (time_t)v.got;
    v.ort[sizeof(v.ort) - 1] = 0;
    snprintf(w.ort, sizeof(w.ort), "%s", v.ort);
    for (int i = 0; i < NQ; ++i) { w.qv[i] = v.q[i] != INT16_MIN; w.q[i] = w.qv[i] ? v.q[i] / 100.0f : 0; }
    s_curveLat = v.lat; s_curveLon = v.lon;
    publish(w);
}

// One price into the quarter hours it covers, if it is for `today`. ct/kWh net in, gross out.
int put_price(time_t u, int quarters, float eurMwh, int today, const Data &w, float *q, bool *qv) {
    struct tm lt; localtime_r(&u, &lt);
    if ((lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday != today) return 0;
    const float gross = (eurMwh / 10.0f + w.fees) * (1 + w.vat / 100.0f);
    const int qi = (lt.tm_hour * 60 + lt.tm_min) / 15;
    int n = 0;
    for (int k = 0; k < quarters && qi + k < NQ; ++k) { q[qi + k] = gross; qv[qi + k] = true; ++n; }
    return n;
}

}  // namespace

namespace preisview {

void init() {
    void *mem = heap_caps_calloc(1, sizeof(Shared), MALLOC_CAP_SPIRAM);
    if (mem) { S = new (mem) Shared(); load_day(); }
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    s_timer = lv_timer_create(tick_cb, FRAME_MS, nullptr);
}

lv_obj_t *screen() { return s_scr; }

void onEnter() {
    if (!S) return;
    s_pix = (lv_color_t *)heap_caps_malloc((size_t)SCR * SCR * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_pix) { diag::log("preis: no PSRAM"); return; }
    s_canvas = lv_canvas_create(s_scr);
    lv_canvas_set_buffer(s_canvas, s_pix, SCR, SCR, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(s_canvas);
    lv_obj_move_background(s_canvas);
    build_labels();
    portENTER_CRITICAL(&s_mux);
    S->view = S->pub; s_viewSeq = s_seq;
    portEXIT_CRITICAL(&s_mux);
    refresh_fig();
    s_lastMin = -1;
    s_selH = -1;
    s_animAt = millis(); s_anim = s_fig.curve;          // grow in
    s_active = true;
    frame(millis());
}

void onExit() {
    s_active = false;
    s_anim = false;
    delete_labels();
    release_all();
}

void onTurn(int delta) {
    if (!S || !s_active || !delta || !s_fig.curve) return;
    const int from = s_selH >= 0 ? s_selH : (int)(s_fig.nowQ / 4);
    int h = from + (delta > 0 ? 1 : -1);               // one detent, one hour, however fast
    if (h < 0) h = 0;
    if (h > 23) h = 23;
    s_selH = h; s_selAt = millis();
    set_texts();
    s_dirty = true;
}

bool onRing(int x, int y) {
    const float dx = x - CX, dy = y - CY;
    return S && s_active && s_fig.curve && dx * dx + dy * dy >= 168.0f * 168.0f;   // the longest bar's inner end, and out
}

void touchAt(int x, int y) {
    if (!S || !s_active || !s_fig.curve) return;
    const float dx = x - CX, dy = y - CY;
    if (dx * dx + dy * dy < 60.0f * 60.0f) return;      // across the middle an angle means nothing
    const float a = atan2f(dx, -dy) / RAD;              // clockwise from the top, as h2a() counts
    const int h = ((int)floorf((a - 180.0f) / 15.0f) % 24 + 24) % 24;
    s_selAt = millis();
    if (h == s_selH) return;
    s_selH = h;
    set_texts();
    s_dirty = true;
}

void setShown(bool shown) { s_shown = shown; }

void sourceChanged() { s_ask = true; }

Say say() {
    if (!S) return SAY_FAIL;
    if (s_ask) return radio::playing() ? SAY_RADIO : SAY_ASKING;
    portENTER_CRITICAL(&s_mux);
    const State st = S->pub.state; const bool t = S->pub.tibber;
    portEXIT_CRITICAL(&s_mux);
    if (t != tibber::on()) return SAY_ASKING;
    return st == ST_OK ? SAY_OK : st == ST_KEY ? SAY_KEY : st == ST_NOHOME ? SAY_NO_HOME : st == ST_NOTEURO ? SAY_NOT_EURO
         : st == ST_NONE ? SAY_ASKING : SAY_FAIL;
}

// The customer's own prices. They stand for the whole day, so one good answer a day is enough, and
// nothing else steps in when Tibber fails: a price worked out some other way is not the one they pay.
static void fetchTibber(Data &w, double lat, double lon) {
    const int today = today_key();
    if (w.state == ST_OK && w.day == today) return;
    float q[NQ] = {}; bool qv[NQ] = {}, quarters = false;
    char city[sizeof(w.ort)] = "";
    NetTlsPermit tls;
    switch (tibber::prices(today, q, qv, city, sizeof(city), quarters)) {
        case tibber::OK:
            memcpy(w.q, q, sizeof(q)); memcpy(w.qv, qv, sizeof(qv));
            memcpy(w.ort, city, sizeof(city));
            w.day = today; w.full = true; w.state = ST_OK; w.got = time(nullptr);
            save_day(w, lat, lon);
            break;
        case tibber::BAD_KEY:  w.state = ST_KEY; break;
        case tibber::NO_HOME:  w.state = ST_NOHOME; break;
        case tibber::NOT_EURO: w.state = ST_NOTEURO; break;
        default:               w.state = ST_FAIL; break;
    }
    s_refused = w.state == ST_KEY || w.state == ST_NOHOME || w.state == ST_NOTEURO;
    publish(w);
}

bool fetchWanted() {
    if (S && s_ask && today_key()) return true;
    if (!S || !s_shown || !s_active) return false;
    // Not before the clock is set: without a date there is no "today" to put the prices on, and
    // the Orb would say the source is not answering when it is simply just awake (seen at boot).
    if (!today_key()) return false;
    if (!s_lastTry) return true;
    const uint32_t since = millis() - s_lastTry;
    const int today = today_key();
    if (s_refused) return since >= PREIS_FULL_MS;      // it will say the same again; a new key asks at once
    if (since >= (s_pubFull && s_pubDay == today ? PREIS_FULL_MS : PREIS_REFRESH_MS)) return true;
    // A curve for yesterday, or none: sooner, but never in a loop.
    return since >= PREIS_RETRY_MS && today && s_pubDay != today;
}

void fetch(double lat, double lon, bool located) {
    if (!S) return;
    s_lastTry = millis();
    Data &w = S->work;
    portENTER_CRITICAL(&s_mux);
    w = S->pub;
    portEXIT_CRITICAL(&s_mux);
    s_refused = false;
    const bool own = tibber::on();
    if (s_ask || w.tibber != own) {                    // another source: nothing of the old one stays
        s_ask = false;
        w = Data(); w.tibber = own;
        publish(w);
    }
    if (own) { fetchTibber(w, lat, lon); return; }
    if (!located) { w.state = ST_NOLOC; publish(w); return; }
    if (w.day && !same_place(lat, lon)) { w.day = 0; w.state = ST_NONE; }                       // the Orb has moved
    if (w.state == ST_OK && w.full && w.day == today_key() && same_place(lat, lon)) return;   // the day is complete
    load_plz();
    NetTlsPermit tls;
    // 1. The postcode, once per location (moved more than about a kilometre: ask again).
    const bool moved = fabsf(s_plzLat - (float)lat) > 0.01f || fabsf(s_plzLon - (float)lon) > 0.01f || !s_cc[0];
    if (moved && !lookup_plz(lat, lon) && !s_plz[0]) { w.state = ST_FAIL; publish(w); return; }
    if (strcmp(s_cc, "de") != 0 && s_cc[0] != '-') { w.state = ST_ABROAD; publish(w); return; }
    if (!s_plz[0]) { w.state = ST_NOPLZ; publish(w); return; }
    uint8_t *body = nullptr; size_t len = 0;
    char url[200];
    // 2. stromnetz-live: the place, the fees, taxes and levies for this postcode (about 5 KB).
    snprintf(url, sizeof(url), "%s?plz=%s", PREIS_PLZ_URL, s_plz);
    if (net_fetch_psram(url, ADSB_USER_AGENT, &body, &len, 32768, 6000, 12000)) {
        JsonDocument filter;
        filter["ok"] = true; filter["ort"]["ort"] = true;
        filter["preis_und_tarif"]["netzentgelt_netto_ct"] = true;
        filter["preis_und_tarif"]["steuern_umlagen_netto_ct"] = true;
        filter["preis_und_tarif"]["mwst_pct"] = true;
        JsonDocument doc;
        const DeserializationError e = deserializeJson(doc, (const char *)body, len, DeserializationOption::Filter(filter));
        heap_caps_free(body); body = nullptr;
        JsonObjectConst pt = doc["preis_und_tarif"];
        if (!e && (doc["ok"] | false) && !pt["netzentgelt_netto_ct"].isNull()) {
            w.fees = (pt["netzentgelt_netto_ct"] | 0.0f) + (pt["steuern_umlagen_netto_ct"] | 0.0f);
            w.vat = pt["mwst_pct"] | 19.0f;
            w.haveFees = true;
            snprintf(w.ort, sizeof(w.ort), "%s", (const char *)(doc["ort"]["ort"] | ""));
        } else Serial.printf("[preis] stromnetz-live: %s\n", e ? e.c_str() : "no fees");
    }
    // 3. Energy-Charts: today's exchange price for every quarter hour (about 2 KB), EUR/MWh.
    bool curve = false;
    const int today = today_key();
    if (w.haveFees && today && net_fetch_psram(PREIS_EC_URL, ADSB_USER_AGENT, &body, &len, 32768, 5000, 9000)) {
        JsonDocument doc;
        const DeserializationError e = deserializeJson(doc, (const char *)body, len);
        heap_caps_free(body); body = nullptr;
        JsonArrayConst ts = doc["unix_seconds"].as<JsonArrayConst>();
        JsonArrayConst pr = doc["price"].as<JsonArrayConst>();
        if (!e && ts.size() && ts.size() == pr.size()) {
            float q[NQ] = {}; bool qv[NQ] = {};
            int n = 0;
            const int step = ts.size() >= 2 ? (int)((ts[1] | 0L) - (ts[0] | 0L)) : 900;
            for (size_t i = 0; i < ts.size(); ++i) {
                if (pr[i].isNull()) continue;
                n += put_price((time_t)(ts[i] | 0L), step >= 3600 ? 4 : 1, pr[i].as<float>(), today, w, q, qv);
            }
            if (n >= 4) { memcpy(w.q, q, sizeof(q)); memcpy(w.qv, qv, sizeof(qv)); w.day = today; w.full = true; curve = true; }
        } else Serial.printf("[preis] energy-charts: %s\n", e ? e.c_str() : "no prices");
    }
    // 4. No answer there: aWATTar has the same auction by the hour, for the asking.
    if (!curve && w.haveFees && today && !(w.state == ST_OK && w.day == today)) {
        const time_t t = time(nullptr);
        struct tm a; localtime_r(&t, &a);
        a.tm_hour = a.tm_min = a.tm_sec = 0; a.tm_isdst = -1;
        struct tm b = a; ++b.tm_mday;
        snprintf(url, sizeof(url), "%s?start=%lld000&end=%lld000", PREIS_AW_URL, (long long)mktime(&a), (long long)mktime(&b));
        if (net_fetch_psram(url, ADSB_USER_AGENT, &body, &len, 32768, 6000, 12000)) {
            JsonDocument doc;
            const DeserializationError e = deserializeJson(doc, (const char *)body, len);
            heap_caps_free(body); body = nullptr;
            float q[NQ] = {}; bool qv[NQ] = {};
            int n = 0;
            for (JsonObjectConst h : doc["data"].as<JsonArrayConst>())
                if (!h["marketprice"].isNull())
                    n += put_price((time_t)(h["start_timestamp"].as<int64_t>() / 1000), 4, h["marketprice"].as<float>(), today, w, q, qv);
            if (!e && n >= 4) {
                memcpy(w.q, q, sizeof(q)); memcpy(w.qv, qv, sizeof(qv)); w.day = today; w.full = false; curve = true;
                Serial.println("[preis] hourly prices from aWATTar");
            }
        }
    }
    if (curve) { w.got = time(nullptr); save_day(w, lat, lon); }
    if (curve) w.state = ST_OK;
    else if (w.state != ST_OK || w.day != today) w.state = ST_FAIL;
    publish(w);
    Serial.printf("[preis] %s\n", curve ? "updated" : w.state == ST_OK ? "no answer; keeping today's prices" : "no answer");
}

}  // namespace preisview
