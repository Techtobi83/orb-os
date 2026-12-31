#include "quick_help.h"
#include "app_shell.h"
#include "config.h"
#include "font_ladder.h"
#include "lang.h"
#include <math.h>
#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <src/extra/libs/qrcode/qrcodegen.h>
#include <stdio.h>
#include <string.h>

namespace quick_help {
namespace {

constexpr int   CX = SCREEN_W / 2, CY = 146, R = 86;        // the small Orb in the picture
constexpr int   TITLE_Y = 250, BODY_Y = 285, BODY_W = 336;
constexpr int   DONE_Y = 386, DONE_W = 132, DONE_H = 42;
constexpr float RIM_R = 227.0f;
constexpr float TAU = 6.2831853f;
constexpr uint32_t FRAME_MS = 33;

lv_obj_t *s_panel = nullptr, *s_art, *s_title, *s_body;
lv_color_t s_accent, s_soft;                                // the theme's accent, and it at half strength
int       s_pages[16], s_n = 0, s_at = 0;
float     s_mark = 0;                                       // where the light on the rim is, in pages
float     s_shift = 0;                                      // how far the page is off its place, px
int       s_shown = 0;                                      // the shift the labels have now
uint32_t  s_since = 0, s_frame = 0, s_drawn = 0, s_drawnAt = 0;
int       s_x0 = 0, s_y0 = 0, s_dx = 0, s_dy = 0;
bool      s_finger = false, s_still = false;
uint8_t   s_qr[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
bool      s_qrOk = false;

// ---- drawing ------------------------------------------------------------------------------
lv_draw_ctx_t *g;                                           // valid inside the draw callback only
float ox, oy;                                               // the picture's middle

lv_color_t hex(uint32_t c) { return lv_color_hex(c); }
const uint32_t WHITE = 0xEDEFF2, GREY = 0x6E7680, DIM = 0x343A42, FACE = 0x101317;

float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
float smooth(float v) { v = clamp01(v); return v * v * (3 - 2 * v); }
float span(float t, float a, float b) { return smooth((t - a) / (b - a)); }        // 0 before a, 1 after b
float bump(float t, float a, float b, float edge) { return span(t, a, a + edge) * (1 - span(t, b - edge, b)); }

void box(float x, float y, float w, float h, float r, lv_color_t c, float opa = 1) {
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
    d.bg_color = c; d.bg_opa = (lv_opa_t)(255 * clamp01(opa)); d.radius = (lv_coord_t)r;
    lv_area_t a = { (lv_coord_t)lroundf(ox + x - w / 2), (lv_coord_t)lroundf(oy + y - h / 2), 0, 0 };
    a.x2 = a.x1 + (lv_coord_t)lroundf(w) - 1; a.y2 = a.y1 + (lv_coord_t)lroundf(h) - 1;
    if (a.x2 >= a.x1 && a.y2 >= a.y1) lv_draw_rect(g, &d, &a);
}
void disc(float x, float y, float r, lv_color_t c, float opa = 1) { box(x, y, 2 * r, 2 * r, LV_RADIUS_CIRCLE, c, opa); }
void ring(float x, float y, float r, float w, lv_color_t c, float opa = 1) {
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
    d.bg_opa = 0; d.border_color = c; d.border_opa = (lv_opa_t)(255 * clamp01(opa)); d.border_width = (lv_coord_t)w; d.radius = LV_RADIUS_CIRCLE;
    lv_area_t a = { (lv_coord_t)lroundf(ox + x - r), (lv_coord_t)lroundf(oy + y - r), (lv_coord_t)lroundf(ox + x + r), (lv_coord_t)lroundf(oy + y + r) };
    lv_draw_rect(g, &d, &a);
}
// Degrees, 0 at the top, clockwise.
void arc(float x, float y, float r, float w, float from, float to, lv_color_t c, float opa = 1) {
    if (to - from < 1) return;
    if (to - from >= 359.5f) { ring(x, y, r, w, c, opa); return; }
    lv_draw_arc_dsc_t d; lv_draw_arc_dsc_init(&d);
    d.color = c; d.opa = (lv_opa_t)(255 * clamp01(opa)); d.width = (lv_coord_t)w; d.rounded = 1;
    lv_point_t p = { (lv_coord_t)lroundf(ox + x), (lv_coord_t)lroundf(oy + y) };
    lv_draw_arc(g, &d, &p, (uint16_t)r, (uint16_t)fmodf(from + 270 + 720, 360), (uint16_t)fmodf(to + 270 + 720, 360));
}
void line(float x0, float y0, float x1, float y1, float w, lv_color_t c, float opa = 1, bool round = true) {
    lv_draw_line_dsc_t d; lv_draw_line_dsc_init(&d);
    d.color = c; d.width = (lv_coord_t)w; d.opa = (lv_opa_t)(255 * clamp01(opa)); d.round_start = d.round_end = round;
    lv_point_t a = { (lv_coord_t)lroundf(ox + x0), (lv_coord_t)lroundf(oy + y0) }, b = { (lv_coord_t)lroundf(ox + x1), (lv_coord_t)lroundf(oy + y1) };
    lv_draw_line(g, &d, &a, &b);
}
void word(float x, float y, const char *t, const lv_font_t *f, lv_color_t c, float opa = 1) {
    lv_draw_label_dsc_t d; lv_draw_label_dsc_init(&d);
    d.color = c; d.font = f; d.opa = (lv_opa_t)(255 * clamp01(opa)); d.align = LV_TEXT_ALIGN_CENTER;
    const lv_coord_t h = lv_font_get_line_height(f);
    lv_area_t a = { (lv_coord_t)lroundf(ox + x - 80), (lv_coord_t)lroundf(oy + y - h / 2.0f), 0, 0 };
    a.x2 = a.x1 + 160; a.y2 = a.y1 + h;
    lv_draw_label(g, &d, &a, t, nullptr);
}
void shape(const float (*p)[2], int n, float x, float y, float k, lv_color_t c, float opa = 1) {
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d);
    d.bg_color = c; d.bg_opa = (lv_opa_t)(255 * clamp01(opa));
    lv_point_t q[8];
    for (int i = 0; i < n; ++i) q[i] = { (lv_coord_t)lroundf(ox + x + p[i][0] * k), (lv_coord_t)lroundf(oy + y + p[i][1] * k) };
    lv_draw_polygon(g, &d, q, n);
}

// The hand: a fingertip that lights up where it presses.
void finger(float x, float y, float press, float opa = 1) {
    if (press > 0.02f) { disc(x, y, 14 + 12 * press, s_accent, 0.30f * press * opa); ring(x, y, 14 + 12 * press, 2, s_accent, 0.9f * press * opa); }
    disc(x, y, 13 - 1.5f * press, hex(WHITE), (0.45f + 0.5f * press) * opa);
}
// A tap at time a: the finger comes, presses, goes. `hit` is its press.
float tapAt(float t, float a) { return bump(t, a - 0.10f, a + 0.22f, 0.09f); }

void orb() { disc(0, 0, R, hex(DIM)); disc(0, 0, R - 3, hex(FACE)); }

// While one of these lives, nothing is drawn beyond the small Orb's glass.
struct Glass {
    lv_draw_mask_radius_param_t p; int16_t id;
    Glass() {
        const lv_coord_t x = (lv_coord_t)lroundf(ox), y = (lv_coord_t)lroundf(oy), r = R - 3;
        const lv_area_t a = { (lv_coord_t)(x - r), (lv_coord_t)(y - r), (lv_coord_t)(x + r - 1), (lv_coord_t)(y + r - 1) };
        lv_draw_mask_radius_init(&p, &a, LV_RADIUS_CIRCLE, false);
        id = lv_draw_mask_add(&p, nullptr);
    }
    ~Glass() { lv_draw_mask_remove_id(id); lv_draw_mask_free_param(&p); }
};

// The knob, seen from the side of the glass: ticks that turn with it, and it sinks when pushed.
void knob(float angle, float push, float r) {
    disc(0, 0, r, hex(0x2A2F36));
    disc(0, 0, r - 4, push > 0 ? lv_color_mix(s_accent, hex(0x4A515A), (uint8_t)(200 * clamp01(push))) : hex(0x4A515A));
    for (int i = 0; i < 20; ++i) {
        const float a = angle + i * TAU / 20;
        line(sinf(a) * (r - 13), -cosf(a) * (r - 13), sinf(a) * (r - 8), -cosf(a) * (r - 8), 3, hex(0x1C2025));
    }
    disc(0, 0, r - 19 - 3 * push, hex(0x5C646E));
    disc(sinf(angle) * (r - 28), -cosf(angle) * (r - 28), 4, s_accent);
}

// ---- the pictures, each on its own clock ----------------------------------------------------
void artHello(float t) {
    const float p = fmodf(t, 2.4f) / 2.4f;
    ring(0, 0, 46 + 38 * p, 2, s_accent, (1 - p) * 0.8f);
    disc(0, 0, 46, s_soft);
    word(0, 0, "?", &font_de_48, hex(0xFFFFFF));
}

void artSwipe(float t) {
    t = fmodf(t, 2.8f);
    const float go = span(t, 0.7f, 1.35f), out = 1 - span(t, 2.4f, 2.8f), in = span(t, 0, 0.3f);
    orb();
    for (int i = 0; i < 2; ++i) {
        const Glass glass;
        const float x = (i - go) * 126, o = i ? out : in;
        if (fabsf(x) > 122) continue;
        box(x, -4, 74, 70, 16, i ? s_soft : hex(0x2C323A), o);
        box(x, -18, 42, 6, 3, hex(WHITE), o * 0.9f);
        box(x, -3, 50, 5, 2, hex(GREY), o);
        box(x, 10, 34, 5, 2, hex(GREY), o);
    }
    finger(40 - 84 * go, 34, bump(t, 0.45f, 1.5f, 0.15f), bump(t, 0.1f, 1.9f, 0.3f));
}

void artMenu(float t) {
    t = fmodf(t, 3.2f);
    const float go = span(t, 0.6f, 1.2f), o = go * (1 - span(t, 2.8f, 3.2f));
    orb();
    for (int i = 0; i < 3; ++i) {
        const float mine = clamp01(o * 1.6f - i * 0.3f);
        box(0, -30 + i * 30 - 14 * (1 - mine), i == 1 ? 112 : 88, 22, 11, i == 1 ? s_soft : hex(0x2C323A), mine);
        box(0, -30 + i * 30 - 14 * (1 - mine), i == 1 ? 60 : 44, 5, 2, hex(i == 1 ? WHITE : GREY), mine);
    }
    finger(0, -52 + 92 * go, bump(t, 0.35f, 1.35f, 0.15f), bump(t, 0.05f, 1.75f, 0.3f));
}

void artHold(float t) {
    t = fmodf(t, 3.6f);
    const float fill = clamp01((t - 0.5f) / 0.8f), open = span(t, 1.3f, 1.6f) * (1 - span(t, 3.2f, 3.6f));
    orb();
    if (open > 0) for (int i = 0; i < 2; ++i) {
        const float w = i ? 46 : 78;
        box(0, -28 + i * 32, 116, 24, 12, hex(0x2C323A), open);
        box(-58 + w / 2, -28 + i * 32, w, 24, 12, s_soft, open);
    }
    if (open > 0) for (int i = 0; i < 3; ++i) box((i - 1) * 40, 36, 34, 20, 10, i == 1 ? s_soft : hex(0x2C323A), open);
    const float o = bump(t, 0.1f, 1.9f, 0.3f);
    finger(0, 6, bump(t, 0.4f, 1.6f, 0.15f), o);
    if (t < 1.6f) arc(0, 6, 36, 4, 0, 360 * fill, s_accent, o);
}

void artKnob(float t) {
    t = fmodf(t, 4.0f);
    const float turned = span(t, 0.3f, 0.7f) + span(t, 0.9f, 1.3f) + span(t, 1.5f, 1.9f);
    const float push = bump(t, 2.5f, 3.1f, 0.12f), back = 3 * span(t, 3.4f, 4.0f);
    if (t < 2.1f) {
        const float o = bump(t, 0.1f, 2.1f, 0.3f);
        arc(0, 0, 82, 4, -50, 50, hex(GREY), o);
        const float a = 50 * TAU / 360;
        line(sinf(a) * 80, -cosf(a) * 80, sinf(a) * 80 - 13, -cosf(a) * 80 - 5, 4, hex(GREY), o);
        line(sinf(a) * 80, -cosf(a) * 80, sinf(a) * 80 + 1, -cosf(a) * 80 - 15, 4, hex(GREY), o);
    }
    if (push > 0) ring(0, 0, 66 + 16 * span(t, 2.5f, 3.1f), 3, s_accent, push);
    knob((turned - back) * TAU / 20 * 2, push, 62);
}

void plane(float x, float y, float deg, lv_color_t c) {
    const float a = deg * TAU / 360, s = sinf(a), k = cosf(a);
    auto L = [&](float x0, float y0, float x1, float y1, float w) { line(x + x0 * k - y0 * s, y + x0 * s + y0 * k, x + x1 * k - y1 * s, y + x1 * s + y1 * k, w, c); };
    L(0, -14, 0, 13, 5); L(0, -3, -14, 5, 4); L(0, -3, 14, 5, 4); L(0, 11, -6, 15, 3); L(0, 11, 6, 15, 3);
}
void artFlight(float t) {
    t = fmodf(t, 4.2f);
    const float card = span(t, 1.0f, 1.3f) * (1 - span(t, 3.1f, 3.35f));
    orb();
    ring(0, 0, 54, 1, hex(DIM)); ring(0, 0, 27, 1, hex(DIM));
    plane(-34, 26, 60, hex(GREY));
    plane(26, -26, 300, card > 0.3f ? s_accent : hex(WHITE));
    if (card > 0) {
        box(0, 34 + 10 * (1 - card), 104, 40, 10, hex(0x2C323A), card);
        box(-14, 26 + 10 * (1 - card), 58, 6, 3, s_accent, card);
        box(-6, 40 + 10 * (1 - card), 76, 5, 2, hex(GREY), card);
    }
    finger(26, -26, tapAt(t, 0.9f), bump(t, 0.3f, 1.6f, 0.3f));
    finger(-44, -24, tapAt(t, 3.0f), bump(t, 2.4f, 3.7f, 0.3f));
}

void artWeather(float t) {
    t = fmodf(t, 4.4f);
    const float wide = span(t, 0.95f, 1.3f) * (1 - span(t, 3.15f, 3.5f)), k = 1 - 0.62f * wide;
    static const float B[7][3] = { { -26, -20, 20 }, { -6, -28, 15 }, { 26, 22, 17 }, { 84, -58, 34 }, { -92, 62, 38 }, { 70, 96, 30 }, { -74, -100, 26 } };
    orb();
    for (auto &b : B) {
        const Glass glass;
        const float x = b[0] * k, y = b[1] * k, r = b[2] * k;
        disc(x, y, r, hex(0x1D7FC4)); disc(x + r * 0.2f, y + r * 0.1f, r * 0.55f, hex(0x4FB4EE));
    }
    disc(0, 0, 3, hex(WHITE));
    box(0, 58, 74, 24, 12, hex(FACE), 0.75f);
    word(0, 58, wide > 0.5f ? "160 km" : "40 km", &font_de_16, hex(WHITE));
    const float o = bump(t, 0.3f, 1.6f, 0.3f) + bump(t, 2.5f, 3.8f, 0.3f);
    finger(12, 8, tapAt(t, 0.9f) + tapAt(t, 3.1f), o);
}

void artPrice(float t) {
    t = fmodf(t, 5.0f);
    static const uint8_t P[24] = { 2, 2, 1, 1, 1, 2, 4, 6, 7, 6, 4, 3, 2, 2, 3, 4, 6, 8, 9, 9, 7, 5, 4, 3 };   // an ordinary day
    disc(0, 0, R, hex(FACE));
    const float go = 6 + 13 * span(t, 0.7f, 3.9f);          // midnight at the bottom, as on the page
    const int hour = (int)(go + 0.5f) % 24;
    for (int i = 0; i < 24; ++i) {
        const float a = (i + 12) * TAU / 24, r0 = R - 10 - P[i] * 2.2f;
        const lv_color_t c = lv_color_mix(hex(0xE5532D), hex(0x2FBF5B), (uint8_t)(P[i] * 28));
        line(sinf(a) * r0, -cosf(a) * r0, sinf(a) * (R - 4), -cosf(a) * (R - 4), i == hour ? 17 : 14, i == hour ? c : lv_color_mix(c, hex(FACE), 140), 1, false);
    }
    char b[16]; snprintf(b, sizeof b, tr("%d h", "%d Uhr"), hour);
    word(0, 0, b, &font_de_24, hex(WHITE));
    const float a = (go + 12) * TAU / 24;
    finger(sinf(a) * 76, -cosf(a) * 76, bump(t, 0.4f, 4.2f, 0.15f), bump(t, 0.1f, 4.7f, 0.3f));
}

void sun(float x, float y, float k, lv_color_t c) {
    disc(x, y, 7 * k, c);
    for (int i = 0; i < 8; ++i) { const float a = i * TAU / 8; line(x + sinf(a) * 11 * k, y - cosf(a) * 11 * k, x + sinf(a) * 14 * k, y - cosf(a) * 14 * k, 2, c); }
}
bool forecastOn() {
#if FORECAST_ENABLED
    return !app_shell::hiddenAt(app_shell::APP_FORECAST);
#else
    return false;
#endif
}
void artClock(float t) {
    t = fmodf(t, 4.4f);
    const bool f = forecastOn();
    const float a = f ? tapAt(t, 0.9f) : 0, b = tapAt(t, f ? 3.0f : 1.6f);
    orb();
    for (int i = 0; i < 12; ++i) { const float q = i * TAU / 12; line(sinf(q) * 70, -cosf(q) * 70, sinf(q) * 77, -cosf(q) * 77, i % 3 ? 2 : 4, hex(GREY)); }
    line(0, 0, -26, -22, 5, hex(WHITE)); line(0, 0, 30, -44, 4, hex(WHITE)); disc(0, 0, 5, s_accent);
    if (f) sun(-32, 34, 1 + 0.25f * a, a > 0.1f ? s_accent : hex(0xE9C46A));
    word(f ? 32 : 0, f ? 34 : 38, LV_SYMBOL_BELL, b > 0.1f ? &lv_font_montserrat_28 : &lv_font_montserrat_24, b > 0.1f ? s_accent : hex(WHITE));
    if (f) finger(-32, 40, a, bump(t, 0.3f, 1.6f, 0.3f) * 0.8f);
    finger(f ? 32 : 0, f ? 40 : 44, b, (f ? bump(t, 2.4f, 3.7f, 0.3f) : bump(t, 0.9f, 2.4f, 0.3f)) * 0.8f);
}

void artRadio(float t) {
    t = fmodf(t, 4.6f);
    const float on = span(t, 0.95f, 1.2f) * (1 - span(t, 3.55f, 3.8f));
    orb();
    for (int i = 0; i < 28; ++i) {
        const float a = i * TAU / 28, h = 3 + on * 15 * fabsf(sinf(t * 5 + i * 1.9f) * cosf(t * 3.1f + i * 0.7f));
        line(sinf(a) * 52, -cosf(a) * 52, sinf(a) * (52 + h), -cosf(a) * (52 + h), 4, s_accent, 0.35f + 0.65f * on);
    }
    disc(0, 0, 36, s_soft);
    if (on > 0.5f) box(0, 0, 24, 24, 4, hex(0xFFFFFF));
    else { static const float T[3][2] = { { -10, -15 }, { 16, 0 }, { -10, 15 } }; shape(T, 3, 0, 0, 1, hex(0xFFFFFF)); }
    finger(14, 16, tapAt(t, 0.9f) + tapAt(t, 3.5f), (bump(t, 0.3f, 1.6f, 0.3f) + bump(t, 2.9f, 4.2f, 0.3f)) * 0.8f);
}

void artAlarm(float t) {
    t = fmodf(t, 3.4f);
    const float ringing = 1 - span(t, 1.7f, 1.9f), back = span(t, 3.1f, 3.4f), o = fmaxf(ringing, back);
    const float swing = ringing * 5 * sinf(t * 26);
    orb();
    if (ringing > 0) { const float p = fmodf(t, 0.8f) / 0.8f; ring(0, -18, 26 + 26 * p, 2, s_accent, (1 - p) * 0.7f * ringing); }
    word(swing, -18, LV_SYMBOL_BELL, &lv_font_montserrat_48, o > 0.5f ? hex(WHITE) : hex(GREY));
    box(0, 44, 62, 28, 14, s_soft, o);
    word(0, 44, "OK", &font_de_16, hex(0xFFFFFF), o);
    finger(12, 50, tapAt(t, 1.6f), bump(t, 0.9f, 2.3f, 0.3f) * 0.85f);
}

void artWeb(float) {
    const int n = s_qrOk ? qrcodegen_getSize(s_qr) : 0;
    if (!n) {                                               // no WiFi, no address: a phone, then
        box(0, 0, 84, 148, 16, hex(0x4A515A)); box(0, 0, 76, 136, 12, hex(FACE));
        for (int i = 0; i < 4; ++i) { box(-10, -42 + i * 28, 42, 8, 4, hex(GREY)); box(24, -42 + i * 28, 16, 10, 5, i % 2 ? hex(DIM) : s_accent); }
        return;
    }
    const int m = 152 / (n + 6), w = m * n;                 // whole pixels, or a phone cannot read it
    box(0, 0, w + 6 * m, w + 6 * m, 12, hex(0xFFFFFF));
    lv_draw_rect_dsc_t d; lv_draw_rect_dsc_init(&d); d.bg_color = lv_color_black();
    const int x0 = (int)lroundf(ox) - w / 2, y0 = (int)lroundf(oy) - w / 2;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            if (!qrcodegen_getModule(s_qr, x, y)) continue;
            int e = x; while (e + 1 < n && qrcodegen_getModule(s_qr, e + 1, y)) ++e;
            lv_area_t a = { (lv_coord_t)(x0 + x * m), (lv_coord_t)(y0 + y * m), (lv_coord_t)(x0 + (e + 1) * m - 1), (lv_coord_t)(y0 + (y + 1) * m - 1) };
            lv_draw_rect(g, &d, &a);
            x = e;
        }
}

void artRestart(float t) {
    t = fmodf(t, 6.0f);
    const float held = clamp01((t - 0.5f) / 4.0f), push = bump(t, 0.3f, 4.8f, 0.15f);
    ring(0, 0, 82, 5, hex(DIM));
    arc(0, 0, 82, 5, 0, 360 * held * (t < 4.9f), s_accent);
    knob(0, push, 62);
    disc(0, 0, 40, hex(FACE), 0.92f);
    if (t < 4.7f) { char b[4]; snprintf(b, sizeof b, "%d", (int)(held * 8 + 0.01f)); word(0, 0, b, &font_de_48, hex(WHITE)); }
    else word(0, 0, LV_SYMBOL_REFRESH, &lv_font_montserrat_48, s_accent);
}

// ---- the pages --------------------------------------------------------------------------------
struct Page { void (*art)(float); int app; const char *en, *de, *enText, *deText; };
const Page PAGES[] = {
    { artHello, -1, "Quick guide", "Kurzanleitung",
      "Turn the knob or swipe to leaf through. A push closes it.",
      "Drehen oder wischen bl\xC3\xA4ttert weiter. Dr\xC3\xBC" "cken schlie\xC3\x9Ft die Hilfe." },
    { artSwipe, -1, "Change app", "App wechseln",
      "Swipe to the left or right.",
      "Nach links oder rechts wischen." },
    { artMenu, -1, "App menu", "App-Men\xC3\xBC",
      "Pull down from the top, or turn the knob briefly back and forth.",
      "Von oben nach unten ziehen oder den Knopf kurz hin und her drehen." },
    { artHold, -1, "Quick menu", "Schnellmen\xC3\xBC",
      "Rest a finger on the glass: alarm, brightness, volume, night mode, help.",
      "Finger liegen lassen: Wecker, Helligkeit, Lautst\xC3\xA4rke, Nachtmodus, Hilfe." },
    { artKnob, -1, "The knob", "Der Drehknopf",
      "Turning chooses, pushing opens or confirms.",
      "Drehen w\xC3\xA4hlt aus, Dr\xC3\xBC" "cken \xC3\xB6" "ffnet oder best\xC3\xA4tigt." },
    { artClock, app_shell::APP_CLOCK, "Clock", "Uhr", nullptr, nullptr },           // its text depends: textOf()
    { artFlight, app_shell::APP_FLIGHT, "Flight Tracker", "Flugradar",
      "Tap an aircraft for its card, empty sky closes it. The knob goes through them too.",
      "Flugzeug antippen zeigt die Karte, leerer Himmel schlie\xC3\x9Ft sie. Drehen geht auch." },
#if WEATHER_ENABLED
    { artWeather, app_shell::APP_WEATHER, "Weather radar", "Wetterradar",
      "A tap or a push of the knob changes between 40 and 160 km.",
      "Antippen oder Dr\xC3\xBC" "cken wechselt zwischen 40 und 160 km." },
#endif
    { artPrice, app_shell::APP_PREIS, "Strompreis", "Strompreis",
      "Follow the ring with a finger, or turn the knob: the price of every hour.",
      "Am Ring entlangfahren oder drehen zeigt den Preis jeder Stunde." },
    { artRadio, app_shell::APP_RADIO, "Radio", "Radio",
      "Tap the round button to play and stop. The knob chooses the station, then the volume.",
      "Runder Knopf: Start und Stopp. Drehen w\xC3\xA4hlt den Sender, beim Spielen die Lautst\xC3\xA4rke." },
    { artAlarm, -1, "Alarm and notices", "Wecker und Hinweise",
      "Tap, swipe or push the knob to confirm.",
      "Tippen, wischen oder den Knopf dr\xC3\xBC" "cken best\xC3\xA4tigt." },
    { artWeb, -1, "On your phone", "Am Handy einstellen", nullptr, nullptr },
    { artRestart, -1, "If it is stuck", "Wenn nichts mehr geht",
      "Hold the knob down for 8 seconds: the IronOrb starts again.",
      "Den Knopf 8 Sekunden gedr\xC3\xBC" "ckt halten: Der IronOrb startet neu." },
};
constexpr int PAGE_COUNT = sizeof PAGES / sizeof PAGES[0];
static_assert(PAGE_COUNT <= 16, "s_pages");

const char *textOf(const Page &p) {
    if (p.art == artClock)
        return forecastOn() ? tr("Tap the sun times for the forecast. While the alarm is set, its bell opens it.",
                                 "Sonnenzeiten antippen: Vorhersage. Ist der Wecker gestellt, \xC3\xB6" "ffnet ihn die Glocke.")
                            : tr("While the alarm is set, a tap on the bell opens it.",
                                 "Ist der Wecker gestellt, \xC3\xB6" "ffnet ihn ein Tippen auf die Glocke.");
    if (p.art == artWeb)
        return s_qrOk ? tr("Scan this in the same WiFi, or open theorb.local. Everything can be set there.",
                           "Im selben WLAN scannen oder theorb.local \xC3\xB6" "ffnen. Dort stellst du alles ein.")
                      : tr("Open theorb.local in the same WiFi. Everything can be set there.",
                           "Im selben WLAN theorb.local \xC3\xB6" "ffnen. Dort stellst du alles ein.");
    return tr(p.enText, p.deText);
}

void place() {
    s_shown = (int)lroundf(s_shift);
    const lv_opa_t o = (lv_opa_t)(255 * clamp01(1 - fabsf(s_shift) / 150));
    lv_obj_set_x(s_title, s_shown); lv_obj_set_x(s_body, s_shown);
    lv_obj_set_style_text_opa(s_title, o, 0); lv_obj_set_style_text_opa(s_body, o, 0);
    lv_obj_invalidate(s_art);
}

// Only the picture itself: its strip is as wide as the glass, for the way in and out.
void redraw() {
    const lv_area_t a = { CX - R - 24, CY - R - 4, CX + R + 24, CY + R + 4 };
    lv_obj_invalidate_area(s_art, &a);
}

void fill() {
    const Page &p = PAGES[s_pages[s_at]];
    lv_label_set_text(s_title, tr(p.en, p.de));
    lv_label_set_text(s_body, textOf(p));
    s_still = p.art == artWeb;
#ifdef ARDUINO
    if (s_drawnAt) Serial.printf("[help] %lu pictures in %lu ms\n", (unsigned long)s_drawn, (unsigned long)(lv_tick_get() - s_drawnAt));
#endif
    s_drawn = 0; s_drawnAt = lv_tick_get();
    s_since = lv_tick_get();
    place();
}

void go(int to) {
    to = to < 0 ? 0 : to >= s_n ? s_n - 1 : to;
    if (to == s_at) return;                                 // the end: whatever hangs on the finger swings back
    s_shift = to > s_at ? 130 : -130;
    s_at = to;
    fill();
}

void onArt(lv_event_t *e) {
    g = lv_event_get_draw_ctx(e);
    ox = CX + s_shown; oy = CY;
    ++s_drawn;
    PAGES[s_pages[s_at]].art((lv_tick_get() - s_since) / 1000.0f);
}

// Where a piece of the rim is, from its ends and its middle.
lv_area_t pieceBox(int i) {
    const float step = TAU / s_n;
    lv_area_t a = { SCREEN_W, SCREEN_H, 0, 0 };
    for (int k = -1; k <= 1; ++k) {
        const int x = CX + (int)(sinf((i + k * 0.5f) * step) * RIM_R), y = SCREEN_H / 2 - (int)(cosf((i + k * 0.5f) * step) * RIM_R);
        a.x1 = LV_MIN(a.x1, x - 9); a.y1 = LV_MIN(a.y1, y - 9); a.x2 = LV_MAX(a.x2, x + 9); a.y2 = LV_MAX(a.y2, y + 9);
    }
    return a;
}

// The rim: one piece a page, the light runs to the one that is open.
void onPanel(lv_event_t *e) {
    g = lv_event_get_draw_ctx(e);
    const lv_area_t &c = *g->clip_area;                     // nothing of the rim in here? then not one arc
    const int fx = LV_MAX(LV_ABS(c.x1 - CX), LV_ABS(c.x2 - CX)), fy = LV_MAX(LV_ABS(c.y1 - SCREEN_H / 2), LV_ABS(c.y2 - SCREEN_H / 2));
    if (fx * fx + fy * fy < 218 * 218) return;
    ox = CX; oy = SCREEN_H / 2;
    const float step = 360.0f / s_n;
    for (int i = 0; i < s_n; ++i) {
        const float on = clamp01(1 - fabsf(i - s_mark));
        const lv_area_t b = pieceBox(i);
        if (b.x1 > c.x2 || b.x2 < c.x1 || b.y1 > c.y2 || b.y2 < c.y1) continue;
        arc(0, 0, RIM_R, 7, i * step - step / 2 + 3, i * step + step / 2 - 3, lv_color_mix(s_accent, hex(0x262B31), (uint8_t)(255 * on)));
    }
}

lv_obj_t *plain(lv_obj_t *parent, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *label(lv_obj_t *parent, int y, int w, const lv_font_t *f, uint32_t c) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, w);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    return l;
}

}   // namespace

bool showing() { return s_panel != nullptr; }

void open(lv_color_t accent, const char *url) {
    if (s_panel) return;
    s_accent = accent;
    s_soft = lv_color_mix(accent, lv_color_black(), 150);
    s_qrOk = false;
    if (url && *url) {
        uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(4)];
        s_qrOk = qrcodegen_encodeText(url, tmp, s_qr, qrcodegen_Ecc_LOW, 1, 4, qrcodegen_Mask_AUTO, true);
    }
    s_n = 0;
    for (int i = 0; i < PAGE_COUNT; ++i)
        if (PAGES[i].app < 0 || !app_shell::hiddenAt(PAGES[i].app)) s_pages[s_n++] = i;
    s_panel = plain(lv_layer_top(), 0, 0, SCREEN_W, SCREEN_H);
    lv_obj_set_style_bg_color(s_panel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(s_panel, onPanel, LV_EVENT_DRAW_MAIN_END, nullptr);
    s_art = plain(s_panel, 0, CY - R - 4, SCREEN_W, 2 * R + 8);
    lv_obj_add_event_cb(s_art, onArt, LV_EVENT_DRAW_MAIN, nullptr);
    s_title = label(s_panel, TITLE_Y, 360, &font_de_24, 0xFFFFFF);
    s_body = label(s_panel, BODY_Y, BODY_W, &font_de_18, 0xB9C0C8);
    lv_obj_t *done = plain(s_panel, CX - DONE_W / 2, DONE_Y, DONE_W, DONE_H);
    lv_obj_set_style_radius(done, DONE_H / 2, 0);
    lv_obj_set_style_bg_color(done, lv_color_hex(0x23262B), 0);
    lv_obj_set_style_bg_opa(done, LV_OPA_COVER, 0);
    lv_obj_t *t = label(done, 0, DONE_W, &font_de_18, 0xFFFFFF);
    lv_label_set_text(t, tr("Done", "Fertig"));
    lv_obj_center(t);
    s_at = 0; s_mark = 0; s_shift = 0; s_finger = false;
    s_frame = lv_tick_get();
    fill();
}

void close() {
    if (!s_panel) return;
    lv_obj_del(s_panel);
    s_panel = nullptr;
}

void turn(int delta) { if (s_panel && delta) go(s_at + delta); }

void down(int x, int y) { s_x0 = x; s_y0 = y; s_dx = s_dy = 0; s_finger = true; }

void move(int x, int y) {
    if (!s_finger) return;
    s_dx = x - s_x0; s_dy = y - s_y0;
}

bool up() {
    if (!s_panel || !s_finger) return false;
    s_finger = false;
    if (LV_ABS(s_dx) >= 40 && LV_ABS(s_dx) > LV_ABS(s_dy)) { go(s_at + (s_dx < 0 ? 1 : -1)); return false; }
    if (LV_ABS(s_dy) >= 40) { go(s_at + (s_dy < 0 ? 1 : -1)); return false; }          // up and down leaf as well
    return LV_ABS(s_x0 - CX) <= DONE_W / 2 + 14 && s_y0 >= DONE_Y - 12;
}

void tick() {
    if (!s_panel) return;
    const uint32_t now = lv_tick_get();
    if (now - s_frame < FRAME_MS) return;
    const float dt = LV_MIN(now - s_frame, 120u) / 1000.0f;
    s_frame = now;
    const bool end = (s_at == 0 && s_dx > 0) || (s_at == s_n - 1 && s_dx < 0);
    const float want = s_finger ? s_dx * (end ? 0.25f : 0.8f) : 0;
    s_shift += (want - s_shift) * (1 - expf(-dt * (s_finger ? 25 : 11)));
    if (!s_finger && fabsf(s_shift) < 0.6f) s_shift = 0;
    if (s_shown != (int)lroundf(s_shift)) place();
    else if (!s_still) redraw();
    if (s_mark != s_at) {
        const int from = (int)floorf(LV_MIN(s_mark, (float)s_at)), to = (int)ceilf(LV_MAX(s_mark, (float)s_at));
        s_mark += (s_at - s_mark) * (1 - expf(-dt * 12));
        if (fabsf(s_at - s_mark) < 0.01f) s_mark = s_at;
        for (int i = from; i <= to; ++i) { const lv_area_t b = pieceBox(i); lv_obj_invalidate_area(s_panel, &b); }
    }
}

}   // namespace quick_help
