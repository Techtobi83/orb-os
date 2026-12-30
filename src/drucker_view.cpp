// The picture is arithmetic for every frame: this file is built for speed.
#pragma GCC optimize("O3", "fast-math")
#include "drucker_view.h"
#include "diag_log.h"
#include "display.h"
#include "drucker.h"
#include "drucker_draw.h"
#include "lang.h"
#include "radio.h"
#include "theme_style.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <new>
#include <time.h>

LV_FONT_DECLARE(font_de_14); LV_FONT_DECLARE(font_de_16); LV_FONT_DECLARE(font_de_18);
LV_FONT_DECLARE(font_de_22); LV_FONT_DECLARE(font_de_26); LV_FONT_DECLARE(font_aktie_28b); LV_FONT_DECLARE(font_aktie_58b); LV_FONT_DECLARE(font_druck_30b);
bool orb_screen_covered();

namespace {
using namespace druck3d;
using drucker::Job;
const char *tr(const char *en, const char *de) { return lang::de() ? de : en; }

constexpr int FRAME_MS = 33, BUCKETS = 64, SPOOL_Y = 232;
const lv_color_t C_INK = LV_COLOR_MAKE(0xF4, 0xF1, 0xEA), C_SOFT = LV_COLOR_MAKE(0xC4, 0xC0, 0xB8), C_MUTED = LV_COLOR_MAKE(0x8E, 0x8C, 0x88),
                 C_HOT = LV_COLOR_MAKE(0xFF, 0x9C, 0x40), C_GOOD = LV_COLOR_MAKE(0x00, 0xAE, 0x42), C_BAD = LV_COLOR_MAKE(0xFF, 0x6A, 0x5A), C_DIM = LV_COLOR_MAKE(0x3C, 0x3C, 0x40);

constexpr Rgb GREEN = { 0x00, 0xAE, 0x42 };                  // the progress: the green of Bambu Lab, at the owner's wish

struct Room {                                                // PSRAM, only while the page is open
    drucker::State st;
    RingPx   ring[RING_MAX];
    int      start[BUCKETS + 1];
    uint16_t laid[RING_MAX], open[RING_MAX];                 // the strand without its lights
    RingLight light;
};
Room       *R = nullptr;
lv_color_t *s_pix = nullptr;
lv_obj_t   *s_scr = nullptr, *s_canvas = nullptr;
lv_obj_t   *l_name, *l_pct, *l_sign, *l_big, *l_line, *l_layer, *l_note, *l_hint, *l_type[4], *l_val[4], *l_cap[4];
lv_obj_t  **const ALL[] = { &l_name, &l_pct, &l_sign, &l_big, &l_line, &l_layer, &l_note, &l_hint, &l_type[0], &l_type[1], &l_type[2], &l_type[3],
                            &l_val[0], &l_val[1], &l_val[2], &l_val[3], &l_cap[0], &l_cap[1], &l_cap[2], &l_cap[3] };
int         s_mode = 0;                                    // 0: a print to show, else 1 + drucker::Say
bool        s_active = false, s_linger = false, s_direct = false;
int         s_spools = 0, s_lit = -1, s_spoolX[4];
uint32_t    s_seq = 0, s_enterMs = 0, s_lastMs = 0, s_lastText = 0;
float       s_ringP = 0, s_ringDrawn = 0, s_rot = 0;
uint32_t    s_us = 0, s_n = 0, s_since = 0;
time_t      s_finish = 0;
Rgb         s_col = { 255, 130, 40 };

// A print, or one that ended while somebody watched. Anything else is a page with a notice.
bool live() { return drucker::printing() || (s_linger && (R->st.job == drucker::FINISH || R->st.job == drucker::FAILED)); }
bool quiet() { return s_mode == 1 + drucker::SAY_OK && R->st.known; }      // connected, and nothing to do: spools and figures are true
float target_ring() { const drucker::State &s = R->st; return s_mode ? 0 : s.job == drucker::FINISH ? 1 : s.job == drucker::PREPARE || !s.known ? 0 : clamp01(s.percent / 100.0f); }

bool top_layer_busy() {
    for (lv_obj_t *l : { lv_layer_top(), lv_layer_sys() })
        for (uint32_t i = 0; i < lv_obj_get_child_cnt(l); ++i)
            if (!lv_obj_has_flag(lv_obj_get_child(l, i), LV_OBJ_FLAG_HIDDEN)) return true;
    return false;
}
// Straight to the glass where nothing lies over the page; x1, y1 even and x2, y2 odd.
void put(int x1, int y1, int x2, int y2) {
    if (s_direct && display::pushBox((const uint16_t *)s_pix, x1, y1, x2, y2)) return;
    const lv_area_t r = { (lv_coord_t)x1, (lv_coord_t)y1, (lv_coord_t)x2, (lv_coord_t)y2 };
    lv_obj_invalidate_area(s_canvas, &r);
}

// ---- the ring, in 64 pieces ----
void ring_table() {
    RingPx *tmp = (RingPx *)heap_caps_malloc(sizeof(R->ring), MALLOC_CAP_SPIRAM);
    const int n = ring_build(tmp ? tmp : R->ring);
    memset(R->start, 0, sizeof(R->start));
    if (!tmp) { for (int i = 0; i <= BUCKETS; ++i) R->start[i] = i * n / BUCKETS; return; }
    for (int i = 0; i < n; ++i) ++R->start[(tmp[i].ang >> 10) + 1];
    for (int b = 0; b < BUCKETS; ++b) R->start[b + 1] += R->start[b];
    int at[BUCKETS]; memcpy(at, R->start, sizeof(at));
    for (int i = 0; i < n; ++i) R->ring[at[tmp[i].ang >> 10]++] = tmp[i];
    heap_caps_free(tmp);
}
void ring_colour() { for (int i = 0; i < R->start[BUCKETS]; ++i) { R->laid[i] = ring_base(R->ring[i], GREEN, true); R->open[i] = ring_base(R->ring[i], GREEN, false); } }
void ring_piece(int b) {
    int x0 = SCR, x1 = -1, y0 = SCR, y1 = -1;
    uint16_t *pix = (uint16_t *)s_pix;
    for (int i = R->start[b]; i < R->start[b + 1]; ++i) {
        const RingPx &q = R->ring[i];
        pix[q.pos] = ring_px(q, R->light, R->laid[i], R->open[i]);
        const int y = q.pos / SCR, x = q.pos - y * SCR;
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if (x1 >= x0) put(x0 & ~1, y0 & ~1, min(SCR - 1, x1 | 1), min(SCR - 1, y1 | 1));
}
void ring(uint32_t ms, bool all) {
    const drucker::State &s = R->st;
    const bool run = !s_mode && s.job == drucker::RUNNING, wait = !s_mode && s.job == drucker::PAUSE;
    const float sec = (ms % 3600000) / 1000.0f;
    const float hot = run ? 0.86f + 0.14f * sinf(sec * 5) : wait ? 0.30f + 0.30f * sinf(sec * 2.6f) : 0;
    const float g = (!s_mode && s.job == drucker::FINISH) || run ? fmodf(sec, 6) / 2.4f * 1.1f - 0.05f : -1, gleam = g > s_ringP + 0.05f ? -1 : g;
    static float gleamWas = -1;
    uint64_t want = all ? ~0ULL : 0;
    auto mark = [&](float a, float b) { for (int i = (int)floorf(a * BUCKETS); i <= (int)floorf(b * BUCKETS); ++i) want |= 1ULL << (((i % BUCKETS) + BUCKETS) % BUCKETS); };
    if (fabsf(s_ringP - s_ringDrawn) > 0.0004f) mark(fmaxf(0, fminf(s_ringP, s_ringDrawn) - 0.15f), fmaxf(s_ringP, s_ringDrawn) + 0.03f);
    else if (hot > 0) mark(fmaxf(0, s_ringP - 0.09f), s_ringP + 0.03f);
    if (gleam > -1) mark(fmaxf(0, gleam - 0.07f), fmaxf(0, gleam + 0.07f));
    if (gleamWas > -1) mark(fmaxf(0, gleamWas - 0.07f), fmaxf(0, gleamWas + 0.07f));
    gleamWas = gleam;
    s_ringDrawn = s_ringP;
    ring_light(R->light, s_ringP, hot, gleam);
    for (int b = 0; b < BUCKETS; ++b) if (want >> b & 1) ring_piece(b);
}

// ---- words ----
lv_obj_t *mk(const lv_font_t *f, lv_color_t c) {
    lv_obj_t *l = lv_label_create(s_scr);
    lv_obj_set_style_text_font(l, f, 0); lv_obj_set_style_text_color(l, c, 0); lv_label_set_text(l, "");
    return l;
}
void mid(lv_obj_t *l, int cx, int cy) { lv_obj_align(l, LV_ALIGN_CENTER, cx - 233, cy - 233); }
void say(lv_obj_t *l, const char *t, int cx, int cy) { if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t); mid(l, cx, cy); }

void build_labels() {
    l_name = mk(&font_de_16, lv_color_hex(theme_style::settings().pageAccent));
    lv_label_set_long_mode(l_name, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(l_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_size(l_name, 250, lv_font_get_line_height(&font_de_16));
    l_pct = mk(&font_aktie_58b, C_INK); l_sign = mk(&font_aktie_28b, C_SOFT);
    l_big = mk(&font_druck_30b, C_INK); l_line = mk(&font_de_18, C_SOFT);
    l_layer = mk(&font_de_18, C_SOFT);
    l_note = mk(&font_de_26, C_INK); l_hint = mk(&font_de_18, C_SOFT);
    lv_obj_set_style_text_align(l_hint, LV_TEXT_ALIGN_CENTER, 0);
    for (auto &l : l_type) { l = mk(&font_de_16, C_SOFT); lv_label_set_long_mode(l, LV_LABEL_LONG_DOT); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_size(l, 78, lv_font_get_line_height(&font_de_16)); }
    for (auto &l : l_val) l = mk(&font_de_22, C_INK);
    for (auto &l : l_cap) { l = mk(&font_de_14, C_MUTED); lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0); }
}

// "PLA" of "PLA-CF" and the like stays as the printer says it. German umlauts and what else the
// fonts have not: a file name can hold anything, a missing sign would show as a box.
void clean(char *out, size_t n, const char *in) {
    size_t o = 0;
    for (const uint8_t *p = (const uint8_t *)in; *p && o + 3 < n; ) {
        if (*p < 0x80) { out[o++] = *p < 32 ? ' ' : *p == '_' ? ' ' : (char)*p; ++p; continue; }
        const int len = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : 2;
        if (*p == 0xC3 && strchr("\x84\x96\x9C\x9F\xA4\xB6\xBC", p[1]) && p[1]) { out[o++] = (char)p[0]; out[o++] = (char)p[1]; }
        for (int i = 0; i < len && *p; ++i) ++p;
    }
    out[o] = 0;
    char *dot = strstr(out, ".gcode"); if (dot) *dot = 0;
    dot = strstr(out, ".3mf"); if (dot) *dot = 0;
}

// No print: how things stand, and what to do about it.
void notice() {
    const char *what = "", *hint = "";
    switch (s_mode - 1) {
        case drucker::SAY_OK:
            what = R->st.known ? tr("No print running", "Gerade kein Druck") : tr("Waiting for data ...", "Warte auf Daten ...");
            hint = R->st.known ? tr("The printer is ready", "Der Drucker ist bereit") : ""; break;
        case drucker::SAY_UNREACHABLE: what = tr("Printer not reachable", "Drucker nicht erreichbar"); hint = tr("Switched off, or not\nin the network", "Ausgeschaltet oder\nnicht im Netz"); break;
        case drucker::SAY_NOT_SET:     what = tr("No printer set up", "Kein Drucker eingerichtet"); hint = tr("Set it up in a browser:\ntheorb.local/drucker", "Einrichten im Browser:\ntheorb.local/drucker"); break;
        case drucker::SAY_CODE:        what = tr("Access code refused", "Zugangscode abgelehnt"); hint = tr("Enter it anew:\ntheorb.local/drucker", "Neu eintragen:\ntheorb.local/drucker"); break;
        case drucker::SAY_NO_SERIAL:
        case drucker::SAY_SILENT:      what = tr("No data from the printer", "Keine Daten vom Drucker"); hint = tr("Check the serial number:\ntheorb.local/drucker", "Seriennummer pr\u00FCfen:\ntheorb.local/drucker"); break;
        case drucker::SAY_RADIO:       what = tr("The radio is playing", "Das Radio l\u00E4uft"); hint = tr("The printer is asked again\nwhen it stops", "Danach wird der Drucker\nwieder abgefragt"); break;
        default:                       what = tr("Connecting ...", "Verbinde ..."); break;
    }
    say(l_note, what, 233, quiet() ? 118 : 212);
    say(l_hint, hint, 233, quiet() ? 154 : 262);
}

void texts(uint32_t ms) {
    const drucker::State &s = R->st;
    const bool de = lang::de();
    char t[96], a[40];
    const bool any = !s_mode;
    if (any) clean(t, sizeof(t), s.name); else t[0] = 0;
    say(l_name, t, 233, 383);
    if (s_mode) notice(); else { lv_label_set_text(l_note, ""); lv_label_set_text(l_hint, ""); }
    if (s_mode) { lv_label_set_text(l_pct, ""); lv_label_set_text(l_sign, ""); }
    else snprintf(t, sizeof(t), "%d", constrain((int)lroundf(s_ringP * 100), 0, 100));
    if (!s_mode) if (strcmp(lv_label_get_text(l_pct), t) || !lv_label_get_text(l_sign)[0]) {
        lv_label_set_text(l_pct, t); lv_label_set_text(l_sign, "%");
        lv_obj_update_layout(l_pct); lv_obj_update_layout(l_sign);
        const int wa = lv_obj_get_width(l_pct), wb = lv_obj_get_width(l_sign), x = 233 - (wa + 5 + wb) / 2;
        lv_obj_set_pos(l_pct, x, 76 - lv_obj_get_height(l_pct) / 2);
        lv_obj_set_pos(l_sign, x + wa + 5, 86 - lv_obj_get_height(l_sign) / 2);
    }
    // Four figures under the four spools. While it heats, the way there; at temperature, just the figure.
    int n = 0;
    auto figure = [&](const char *v, const char *cap, bool hot) {
        const int x = 110 + n * 82;
        lv_obj_set_style_text_color(l_val[n], hot ? C_HOT : C_INK, 0);
        say(l_val[n], v, x, 321);
        say(l_cap[n], cap, x, strchr(cap, '\n') ? 350 : 342);
        ++n;
    };
    auto temp = [&](float is, float to, const char *what) {
        const bool heating = to > 0 && is < to - 4;
        snprintf(t, sizeof(t), " %d\u00B0", (int)lroundf(is));   // the sign counts as width: this centres the figure
        if (heating) snprintf(a, sizeof(a), "%s\n%s %d\u00B0", what, tr("to", "auf"), (int)lroundf(to)); else snprintf(a, sizeof(a), "%s", what);
        figure(t, a, heating);
    };
    auto fan = [&](int v, const char *what) { if (v > 0) snprintf(t, sizeof(t), "%d %%", v); else snprintf(t, sizeof(t), "%s", v ? "-" : tr("off", "aus")); figure(t, what, false); };
    if (any || quiet()) {
        temp(s.nozzle, s.nozzleTo, tr("Nozzle", "D\u00FCse")); temp(s.bed, s.bedTo, tr("Bed", "Bett"));
        fan(s.fanPart, tr("Fan", "L\u00FCfter")); fan(s.fanAux, tr("Aux fan", "Zusatzl\u00FCfter"));
    } else for (int i = 0; i < 4; ++i) { lv_label_set_text(l_val[i], ""); lv_label_set_text(l_cap[i], ""); }

    const time_t now = time(nullptr);
    const bool clock = now > 1600000000;
    lv_color_t big = C_INK, line = C_SOFT;
    const char *stage = drucker::stageText(s, de);
    char l2[96] = "";
    t[0] = 0;
    if (any) switch (s.job) {
        case drucker::RUNNING:
            if (s.remain < 0) t[0] = 0;
            else if (s.remain == 0) snprintf(t, sizeof(t), "< 1 min");
            else if (s.remain < 60) snprintf(t, sizeof(t), "%d min", s.remain);
            else snprintf(t, sizeof(t), "%d h %02d min", s.remain / 60, s.remain % 60);
            if (stage[0]) { snprintf(l2, sizeof(l2), "%s", stage); line = C_HOT; }
            else if (clock && s.remain >= 0) {
                // The printer counts whole minutes, so the hour would jump by one now and then.
                const time_t f = now + s.remain * 60;
                if (llabs((long long)f - s_finish) > 90) s_finish = f;
                struct tm x, y; localtime_r(&s_finish, &x); localtime_r(&now, &y);
                static const char *DE[7] = { "So", "Mo", "Di", "Mi", "Do", "Fr", "Sa" }, *EN[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
                const char *day = x.tm_yday == y.tm_yday ? "" : de ? DE[x.tm_wday] : EN[x.tm_wday];
                snprintf(l2, sizeof(l2), de ? "fertig %s%sum %02d:%02d" : "done %s%sat %02d:%02d", day, day[0] ? " " : "", x.tm_hour, x.tm_min);
            }
            break;
        case drucker::PREPARE:
            snprintf(t, sizeof(t), "%s", tr("Preparing", "Bereitet vor"));
            snprintf(l2, sizeof(l2), "%s", stage[0] ? stage : s.bedTo > 0 && s.bed < s.bedTo - 4 ? tr("Heating the bed", "Bett heizt auf") : s.nozzleTo > 0 && s.nozzle < s.nozzleTo - 4 ? tr("Heating the nozzle", "D\u00FCse heizt auf") : "");
            line = C_HOT; break;
        case drucker::PAUSE:
            snprintf(t, sizeof(t), "%s", tr("Paused", "Pause")); big = C_HOT;
            snprintf(l2, sizeof(l2), "%s", drucker::stagePaused(s.stage) ? stage : tr("waiting for you", "wartet auf dich")); break;
        case drucker::FINISH:
            snprintf(t, sizeof(t), "%s", tr("Done!", "Fertig!")); big = C_GOOD;
            snprintf(l2, sizeof(l2), "%s", tr("The print can come off", "Kann vom Druckbett")); break;
        case drucker::FAILED:
            snprintf(t, sizeof(t), "%s", tr("Stopped", "Abgebrochen")); big = C_BAD;
            if (s.layer > 0) snprintf(l2, sizeof(l2), tr("at layer %d", "bei Schicht %d"), s.layer); break;
        default: break;
    }
    lv_obj_set_style_text_color(l_big, big, 0); lv_obj_set_style_text_color(l_line, line, 0);
    say(l_big, t, 233, 138);
    say(l_line, l2, 233, 170);
    t[0] = 0;
    if (any && radio::busy()) snprintf(t, sizeof(t), "%s", tr("on hold: radio", "Radio l\u00E4uft: h\u00E4lt an"));
    else if (any && s.job < drucker::FINISH && drucker::silent()) snprintf(t, sizeof(t), "%s", tr("no connection", "keine Verbindung"));
    else if (any && s.job != drucker::FAILED && s.layers > 0 && s.job != drucker::PREPARE) snprintf(t, sizeof(t), tr("Layer %d of %d", "Schicht %d von %d"), s.layer, s.layers);
    say(l_layer, t, 233, 408);

    s_lastText = ms;
}

// The unit with the spool in use, or the external spool alone.
void spools() {
    const drucker::State &s = R->st;
    if (s_mode && !quiet()) { s_lit = -1; for (lv_obj_t *l : l_type) lv_label_set_text(l, ""); return; }
    int u = -1;
    for (int k = 0; k < s.units; ++k) if (s.unitId[k] == s.nowUnit) u = k;
    if (u < 0 && s.units && s.nowUnit != 254) u = 0;
    const drucker::Tray *now = drucker::inUse(s);
    s_spools = u < 0 ? 1 : s.unitId[u] >= 128 ? 1 : 4; s_lit = -1;
    for (int i = 0; i < 4; ++i) {
        if (i >= s_spools) { lv_label_set_text(l_type[i], ""); continue; }
        const drucker::Tray &t = u < 0 ? s.ext : s.tray[u][i];
        s_spoolX[i] = 233 + (int)((i - (s_spools - 1) / 2.0f) * 82);
        if (&t == now) s_lit = i;
        const Rgb c = t.colored ? Rgb{ (float)(t.rgb >> 16 & 255), (float)(t.rgb >> 8 & 255), (float)(t.rgb & 255) } : Rgb{ 150, 150, 150 };
        spool((uint16_t *)s_pix, s_spoolX[i], SPOOL_Y, c, &t == now ? s_rot : 0.3f + i, t.there, &t == now);
        say(l_type[i], t.there ? t.type : tr("empty", "leer"), s_spoolX[i], 283); lv_obj_set_style_text_color(l_type[i], &t == now ? C_INK : C_MUTED, 0);
    }
}

// The first picture.
void whole(uint32_t ms) {
    memset(s_pix, 0, (size_t)SCR * SCR * sizeof(lv_color_t));
    const bool was = s_direct; s_direct = false;
    s_ringDrawn = s_ringP; ring(ms, true);
    spools(); texts(ms);
    s_direct = was;
    lv_obj_invalidate(s_canvas);
}

void take() {
    s_seq = drucker::seq();
    const Job was = R->st.job;
    drucker::get(R->st);
    const drucker::State &s = R->st;
    if (s.job == drucker::PREPARE || s.job == drucker::RUNNING || s.job == drucker::PAUSE) s_linger = true;
    const drucker::Tray *t = drucker::inUse(s);
    const Rgb c = t && t->colored ? Rgb{ (float)(t->rgb >> 16 & 255), (float)(t->rgb >> 8 & 255), (float)(t->rgb & 255) } : Rgb{ 255, 130, 40 };
    const bool colour = fabsf(c.r - s_col.r) + fabsf(c.g - s_col.g) + fabsf(c.b - s_col.b) > 6;
    s_col = c;
    if (colour || !s_active) ring_colour();
    if (s_active && (colour || was != s.job)) s_ringDrawn = s_ringP > 0.5f ? 0 : 1;   // the whole strand once more
}

void ease(float &v, float to, float k) { v += (to - v) * k; if (fabsf(to - v) < 0.0003f) v = to; }

void tick_cb(lv_timer_t *) {
    if (!s_active || !s_pix) return;
    const uint32_t ms = millis();
    s_direct = lv_scr_act() == s_scr && !lv_disp_get_scr_prev(NULL) && !orb_screen_covered() && !top_layer_busy();
    const bool news = drucker::seq() != s_seq;
    if (news) take();
    const int mode = live() ? 0 : 1 + (int)drucker::say();
    if (mode != s_mode) {                                    // from a print to a notice or back: everything anew
        s_mode = mode;
        if (mode) s_ringP = 0;
        whole(ms);
    } else if (news) { spools(); const lv_area_t b = { 70, SPOOL_Y - 38, 395, SPOOL_Y + 39 }; lv_obj_invalidate_area(s_canvas, &b); }
    if (news || ms - s_lastText > 5000) texts(ms);
    if (lv_scr_act() != s_scr || lv_disp_get_scr_prev(NULL) || orb_screen_covered()) { s_lastMs = ms; return; }

    const drucker::State &s = R->st;
    const float dt = fminf(0.12f, (ms - s_lastMs) / 1000.0f); s_lastMs = ms;
    const float k = 1 - expf(-dt * 3.2f);
    const int was = (int)lroundf(s_ringP * 100);
    ease(s_ringP, target_ring(), k);
    if (!s_mode && (int)lroundf(s_ringP * 100) != was) texts(ms);
    const bool run = !s_mode && s.job == drucker::RUNNING && !drucker::stageText(s, false)[0];
    const uint32_t t0 = micros();
    if (s_lit >= 0 && run) if (const drucker::Tray *q = drucker::inUse(s)) {   // the spool in use turns while it is printing
        s_rot = fmodf(s_rot + dt * 0.8f, TAU);
        spool((uint16_t *)s_pix, s_spoolX[s_lit], SPOOL_Y, s_col, s_rot, q->there, true);
        put((s_spoolX[s_lit] - 38) & ~1, SPOOL_Y - 38, (s_spoolX[s_lit] + 38) | 1, SPOOL_Y + 39);
    }
    ring(ms, false);
    s_us += micros() - t0;
    ++s_n;
    if (ms - s_since >= 15000) {
        if (s_since && ms - s_since < 17000) Serial.printf("[drucker] %lu fps, %lu us each\n", (unsigned long)(s_n * 1000 / (ms - s_since)), (unsigned long)(s_us / s_n));
        s_since = ms; s_n = s_us = 0;
    }
}

void release_all() {
    if (s_canvas) { lv_obj_del(s_canvas); s_canvas = nullptr; }
    heap_caps_free(s_pix); s_pix = nullptr;
    heap_caps_free(R); R = nullptr;
}
}  // namespace

namespace druckerview {

void init() {
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_timer_create(tick_cb, FRAME_MS, nullptr);
}

lv_obj_t *screen() { return s_scr; }

void onEnter() {
    const uint32_t t0 = millis();
    s_pix = (lv_color_t *)heap_caps_malloc((size_t)SCR * SCR * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    R = (Room *)heap_caps_calloc(1, sizeof(Room), MALLOC_CAP_SPIRAM);
    if (!s_pix || !R) { release_all(); diag::log("drucker: no PSRAM"); return; }
    ring_table();
    s_canvas = lv_canvas_create(s_scr);
    lv_canvas_set_buffer(s_canvas, s_pix, SCR, SCR, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(s_canvas); lv_obj_move_background(s_canvas);
    build_labels();
    s_linger = false; s_finish = 0;
    take();
    drucker::poke();
    s_mode = live() ? 0 : 1 + (int)drucker::say();
    s_ringP = 0;                                             // the strand runs round each time the page opens
    s_direct = false;
    whole(t0);
    s_enterMs = s_lastMs = millis(); s_since = 0; s_active = true;
    Serial.printf("[drucker] page built in %lu ms\n", (unsigned long)(millis() - t0));
}

void onExit() {
    s_active = false; s_linger = false;
    for (lv_obj_t **l : ALL) if (*l) { lv_obj_del(*l); *l = nullptr; }
    release_all();
}

// A print that ends while somebody looks at it says so until they leave the page.
bool present() { return drucker::printing() || (s_active && R && live()); }

}  // namespace druckerview
