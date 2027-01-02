#include "strom_view.h"
#include "config.h"
#include "lang.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <new>
#include <time.h>
#include "diag_log.h"
#include "display.h"      // orb_screen_covered()
#include "net_fetch.h"
#include "strom_germany.h"

LV_FONT_DECLARE(font_strom_64b);   // Montserrat 700: the renewable share
LV_FONT_DECLARE(font_strom_26b);   // ...the frequency and the load
LV_FONT_DECLARE(font_strom_20b);   // ...the values on page 2

// How it is put together.
//
// The feed task fetches two small JSON documents while the page is open, at most every
// STROM_REFRESH_MS, keeps the figures shown and publishes them under s_mux. Nothing about the
// network runs on the LVGL thread.
//
// The LVGL side draws into one canvas in two layers, as the MeshCore page does. The base holds
// what changes only with new data: Germany's outline (its brightness follows the renewable
// share), the frequency ring's coloured zones and both rings' ticks. Each frame copies the base
// and draws the moving part over it: the generation ring, the filled part of the load ring and
// the two markers. Frames are drawn only while something moves (opening the page, new figures,
// turning to the other page). In between only light moves (fx_draw): small pieces, each pixel put
// back from an undo list before the next picture, so nothing is drawn whole. Words are LVGL
// labels, built on entry and deleted on exit. All of it is PSRAM and given back on exit.
//
// Angles run clockwise from 12 o'clock, in degrees. The two scales are the same size, 126
// degrees each, the frequency's centred on 12 and the load's on 6 (the owner's layout).

namespace {

constexpr int   SCR = SCREEN_W;
constexpr float CX = 233.0f, CY = 233.0f;
constexpr float RING_R = 212.0f, RING_HW = 5.0f;          // both scales: radius, half width
constexpr float FREQ_HALF = 63.0f;                        // 49.8 .. 50.2 Hz over -63 .. +63 deg
constexpr float LOAD_A0 = 117.0f, LOAD_A1 = 243.0f;       // 80 GW at 117 deg, 0 GW at 243 deg
constexpr float LOAD_MAX = 80.0f;
constexpr float DONUT_R0 = 118.0f, DONUT_R1 = 138.0f;
constexpr float RAD = 0.017453293f;
constexpr uint32_t FRAME_MS = 33, ANIM_MS = 900;
// Page 1's rows (centres), set for the owner's eyes on the real glass: one size up, no title.
constexpr int Y_BIG = 178, Y_TOP = 226, Y_REN = 259, Y_FOS = 287, Y_TRADE = 315, Y_STAND = 340;

const lv_color_t C_GREEN = LV_COLOR_MAKE(0x2F, 0xBF, 0x5F);
const lv_color_t C_AMBER = LV_COLOR_MAKE(0xE0, 0xA0, 0x30);
const lv_color_t C_ORANGE= LV_COLOR_MAKE(0xE0, 0x96, 0x2A);
const lv_color_t C_RED   = LV_COLOR_MAKE(0xD9, 0x40, 0x40);
const lv_color_t C_FOS   = LV_COLOR_MAKE(0x8A, 0x7A, 0x6A);
const lv_color_t C_BLUE  = LV_COLOR_MAKE(0x46, 0xB0, 0xD0);
const lv_color_t C_SUN   = LV_COLOR_MAKE(0xF2, 0xC2, 0x30);
const lv_color_t C_INK   = LV_COLOR_MAKE(0xFF, 0xFF, 0xFF);
const lv_color_t C_SOFT  = LV_COLOR_MAKE(0xCC, 0xCC, 0xCC);
const lv_color_t C_MUTED = LV_COLOR_MAKE(0x88, 0x88, 0x88);
const lv_color_t C_DIM   = LV_COLOR_MAKE(0x77, 0x77, 0x77);
const lv_color_t C_GREY  = LV_COLOR_MAKE(0x6A, 0x6A, 0x6A);
const lv_color_t C_TRACK = LV_COLOR_MAKE(0x2A, 0x2A, 0x2A);
const lv_color_t C_DEAD  = LV_COLOR_MAKE(0x44, 0x44, 0x44);
const lv_color_t C_WARN  = LV_COLOR_MAKE(0xC0, 0x80, 0x40);

// The sources of page 2, in its order: the four renewable ones above the line, then the rest.
constexpr int NSRC = 8, NREN = 4;
const lv_color_t SRC_COL[NSRC] = {
    LV_COLOR_MAKE(0x46, 0xB0, 0xD0), LV_COLOR_MAKE(0xF2, 0xC2, 0x30), LV_COLOR_MAKE(0x6A, 0xA8, 0x4F), LV_COLOR_MAKE(0x2A, 0x8F, 0xB0),
    LV_COLOR_MAKE(0x9A, 0x73, 0x56), LV_COLOR_MAKE(0x7D, 0x85, 0x90), LV_COLOR_MAKE(0xE8, 0x81, 0x2F), LV_COLOR_MAKE(0xD8, 0xD8, 0xD8) };
const char *src_name(int i) {
    static const char *EN[NSRC] = { "Wind", "Solar", "Biomass", "Hydro", "Lignite", "Hard coal", "Gas", "Other" };
    static const char *DE[NSRC] = { "Wind", "Solar", "Biomasse", "Wasser", "Braunkohle", "Steinkohle", "Gas", "Sonstige" };
    return lang::de() ? DE[i] : EN[i];
}

// ---- the data -------------------------------------------------------------------------------
struct Data {
    bool     ha = false;             // stromnetz-live answered at least once
    uint32_t haAt = 0;               // millis() of its last answer
    float    hz = 50, load = 0, trade = 0, gen = 0, share = 0;
    int      co2 = 0;
    bool     mix = false;            // Energy-Charts answered at least once
    uint32_t mixUnix = 0;            // the quarter hour its figures are for
    float    src[NSRC] = {};         // GW
};
struct Shared { Data pub, work, view; };
Shared *S = nullptr;
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t s_seq = 0;
volatile bool s_shown = true, s_active = false;
volatile bool s_tried = false;
uint32_t s_lastTry = 0;

// What the page shows, worked out from the data.
struct Fig {
    bool  any = false, stale = false, mix = false;
    float hz = 50, load = 0, ren = 0, fos = 0, share = 0, trade = 0;
    int   top = 0;                   // the largest source
};
Fig figures(const Data &d, uint32_t now) {
    Fig f;
    f.any = d.ha || d.mix;
    f.stale = !d.ha || now - d.haAt > STROM_STALE_MS;
    f.hz = d.hz; f.load = d.load; f.trade = d.trade;
    if (d.mix) {
        f.mix = true;
        for (int i = 0; i < NSRC; ++i) { (i < NREN ? f.ren : f.fos) += d.src[i]; if (d.src[i] > d.src[f.top]) f.top = i; }
    } else if (d.ha && d.gen > 0) {                    // no breakdown yet: stromnetz-live's own share
        f.ren = d.gen * d.share / 100.0f; f.fos = d.gen - f.ren;
    }
    const float tot = f.ren + f.fos;
    f.share = tot > 0 ? 100.0f * f.ren / tot : 0;
    return f;
}

// ---- the LVGL side --------------------------------------------------------------------------
lv_obj_t   *s_scr = nullptr, *s_canvas = nullptr;
lv_timer_t *s_timer = nullptr;
lv_color_t *s_pix = nullptr, *s_base = nullptr;
uint8_t    *s_mask = nullptr;        // Germany: alpha at full brightness, 0..255; kept once built
int         s_page = 0;
uint32_t    s_viewSeq = 0;
Fig         s_fig;
float       s_baseK = -1; bool s_baseStale = false;
bool        s_dirty = false;
int         s_undo = 0;             // pixels the light has changed since frame()
uint32_t    s_lastStaleCheck = 0;

// What moves: drawn at from + (to - from) * ease(t).
struct Pose { float sweep = 0, renA = 0, hz = 49.8f, load = 0, ren = 0; };
Pose s_from, s_to;
uint32_t s_animAt = 0; bool s_anim = false;

// Labels. Both pages share the rings' words; the rest belongs to one page.
lv_obj_t *l_hz, *l_nl, *l_load, *l_fsc[4], *l_lsc[2];
lv_obj_t *l_title, *l_big, *l_top, *l_lgN[3], *l_lgV[3], *l_lgS, *l_stand;
lv_obj_t *l_title2, *l_srcN[NSRC], *l_srcV[NSRC], *l_foot;

// ---- drawing ---------------------------------------------------------------------------------
inline void blend(lv_color_t *buf, int x, int y, lv_color_t c, float a) {
    if ((unsigned)x >= (unsigned)SCR || (unsigned)y >= (unsigned)SCR || a <= 0.004f) return;
    lv_color_t &d = buf[y * SCR + x];
    d = a >= 0.996f ? c : lv_color_mix(c, d, (uint8_t)(a * 255));
}
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline void pt(float r, float deg, float &x, float &y) { x = CX + r * sinf(deg * RAD); y = CY - r * cosf(deg * RAD); }

// A ring segment from a0 to a1 (a1 > a0, either may be negative), r0..r1, edges smoothed.
void arc(lv_color_t *buf, float r0, float r1, float a0, float a1, lv_color_t c, float alpha = 1) {
    const float span = a1 - a0;
    if (span <= 0) return;
    // The bounding box: both ends at both radii, and every quarter the segment passes.
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f, x, y;
    auto grow = [&](float r, float a) { pt(r, a, x, y); bx0 = fminf(bx0, x); bx1 = fmaxf(bx1, x); by0 = fminf(by0, y); by1 = fmaxf(by1, y); };
    grow(r0, a0); grow(r1, a0); grow(r0, a1); grow(r1, a1);
    for (int q = -360; q <= 720; q += 90) if (q > a0 && q < a1) grow(r1, (float)q);
    const int y0 = (int)floorf(by0) - 1, y1 = (int)ceilf(by1) + 1;
    const int xa = (int)floorf(bx0) - 1, xb = (int)ceilf(bx1) + 1;
    for (int py = y0; py <= y1; ++py) {
        const float dy = py + 0.5f - CY;
        if (fabsf(dy) > r1 + 1) continue;
        const float xo = sqrtf(fmaxf(0, (r1 + 1) * (r1 + 1) - dy * dy));
        const float xi = fabsf(dy) < r0 - 1 ? sqrtf((r0 - 1) * (r0 - 1) - dy * dy) : 0;
        // One span where the row misses the hole, else the two either side of it.
        const int spans = xi > 0 ? 2 : 1;
        for (int side = 0; side < spans; ++side) {
            int sx0, sx1;
            if (spans == 1)  { sx0 = (int)floorf(CX - xo); sx1 = (int)ceilf(CX + xo); }
            else if (!side)  { sx0 = (int)floorf(CX - xo); sx1 = (int)ceilf(CX - xi); }
            else             { sx0 = (int)floorf(CX + xi); sx1 = (int)ceilf(CX + xo); }
            if (sx0 < xa) sx0 = xa;
            if (sx1 > xb) sx1 = xb;
            for (int px = sx0; px <= sx1; ++px) {
                const float dx = px + 0.5f - CX;
                const float r = sqrtf(dx * dx + dy * dy);
                const float cr = clamp01(r1 + 0.5f - r) * clamp01(r - r0 + 0.5f);
                if (cr <= 0) continue;
                float a = atan2f(dx, -dy) / RAD;               // clockwise from 12
                float rel = fmodf(a - a0, 360.0f); if (rel < 0) rel += 360.0f;
                float ca;
                if (rel <= span) ca = clamp01(fminf(rel, span - rel) * RAD * r + 0.5f);
                else             ca = clamp01(0.5f - fminf(rel - span, 360.0f - rel) * RAD * r);
                blend(buf, px, py, c, cr * ca * alpha);
            }
        }
    }
}

// A segment w wide with round ends, smoothed.
void seg(lv_color_t *buf, float x0, float y0, float x1, float y1, float w, lv_color_t c, float alpha = 1) {
    const float hw = w / 2, dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    const int ax = (int)floorf(fminf(x0, x1) - hw - 1), bx = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    const int ay = (int)floorf(fminf(y0, y1) - hw - 1), by = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    for (int py = ay; py <= by; ++py)
        for (int px = ax; px <= bx; ++px) {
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
// A soft halo: strongest in the middle, nothing at r.
void glow(lv_color_t *buf, float cx, float cy, float r, lv_color_t c, float alpha) {
    for (int py = (int)(cy - r); py <= (int)(cy + r); ++py)
        for (int px = (int)(cx - r); px <= (int)(cx + r); ++px) {
            const float d = sqrtf((px + 0.5f - cx) * (px + 0.5f - cx) + (py + 0.5f - cy) * (py + 0.5f - cy)) / r;
            if (d < 1) blend(buf, px, py, c, (1 - d) * (1 - d) * alpha);
        }
}
void rect(lv_color_t *buf, int x, int y, int w, int h, lv_color_t c) {
    for (int py = y; py < y + h; ++py) for (int px = x; px < x + w; ++px) blend(buf, px, py, c, 1);
}

inline float f2a(float hz) { return fmaxf(-FREQ_HALF, fminf(FREQ_HALF, (hz - 50.0f) / 0.2f * FREQ_HALF)); }
inline float l2a(float gw) { return LOAD_A1 - fmaxf(0, fminf(LOAD_MAX, gw)) / LOAD_MAX * (LOAD_A1 - LOAD_A0); }

// Germany, once per visit: a faint fill brighter towards the middle and a fine outline, as
// alpha. Scanline fill at four rows per pixel; the outline is smoothed.
void build_mask() {
    memset(s_mask, 0, (size_t)SCR * SCR);
    const float bx0 = DE_BBOX[0], by0 = DE_BBOX[1], bx1 = DE_BBOX[2], by1 = DE_BBOX[3];
    const float gcx = bx0 + 0.5f * (bx1 - bx0), gcy = by0 + 0.45f * (by1 - by0);
    const float grx = 0.6f * (bx1 - bx0), gry = 0.6f * (by1 - by0);
    constexpr int NP = sizeof(DE_POLY_LENS) / sizeof(DE_POLY_LENS[0]);
    float xs[64];
    uint8_t cov[SCR];
    for (int py = (int)by0; py <= (int)by1 + 1 && py < SCR; ++py) {
        memset(cov, 0, sizeof(cov));
        for (int sub = 0; sub < 4; ++sub) {
            const float sy = py + (sub + 0.5f) / 4.0f;
            int n = 0, base = 0;
            for (int p = 0; p < NP; ++p) {
                const int len = DE_POLY_LENS[p];
                for (int i = 0; i < len; ++i) {
                    const int j = (i + 1) % len;
                    const float ax = DE_POLY_PTS[2 * (base + i)] / 4.0f, ay = DE_POLY_PTS[2 * (base + i) + 1] / 4.0f;
                    const float cx = DE_POLY_PTS[2 * (base + j)] / 4.0f, cy = DE_POLY_PTS[2 * (base + j) + 1] / 4.0f;
                    if ((ay <= sy) != (cy <= sy) && n < 64) xs[n++] = ax + (sy - ay) / (cy - ay) * (cx - ax);
                }
                base += len;
            }
            for (int a = 1; a < n; ++a) for (int b = a; b > 0 && xs[b] < xs[b - 1]; --b) { float t = xs[b]; xs[b] = xs[b - 1]; xs[b - 1] = t; }
            for (int k = 0; k + 1 < n; k += 2)
                for (int px = (int)lroundf(xs[k]); px < (int)lroundf(xs[k + 1]) && px < SCR; ++px) if (px >= 0) cov[px] += 64;
        }
        for (int px = 0; px < SCR; ++px) {
            if (!cov[px]) continue;
            const float dx = (px + 0.5f - gcx) / grx, dy = (py + 0.5f - gcy) / gry;
            const float d = fminf(1, sqrtf(dx * dx + dy * dy));
            const float a = (0.15f + (0.04f - 0.15f) * d) * (cov[px] >= 255 ? 1.0f : cov[px] / 256.0f);
            s_mask[py * SCR + px] = (uint8_t)(a * 255);
        }
    }
    // The outline: alpha 0.32, 1.2 px, over the fill.
    int base = 0;
    for (int p = 0; p < NP; ++p) {
        const int len = DE_POLY_LENS[p];
        for (int i = 0; i < len; ++i) {
            const int j = (i + 1) % len;
            const float x0 = DE_POLY_PTS[2 * (base + i)] / 4.0f, y0 = DE_POLY_PTS[2 * (base + i) + 1] / 4.0f;
            const float x1 = DE_POLY_PTS[2 * (base + j)] / 4.0f, y1 = DE_POLY_PTS[2 * (base + j) + 1] / 4.0f;
            const float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy, hw = 0.6f;
            for (int py = (int)floorf(fminf(y0, y1) - 2); py <= (int)ceilf(fmaxf(y0, y1) + 2); ++py)
                for (int px = (int)floorf(fminf(x0, x1) - 2); px <= (int)ceilf(fmaxf(x0, x1) + 2); ++px) {
                    if ((unsigned)px >= (unsigned)SCR || (unsigned)py >= (unsigned)SCR) continue;
                    const float qx = px + 0.5f - x0, qy = py + 0.5f - y0;
                    const float t = l2 > 0 ? clamp01((qx * dx + qy * dy) / l2) : 0;
                    const float ex = qx - t * dx, ey = qy - t * dy;
                    const float e = clamp01(hw + 0.5f - sqrtf(ex * ex + ey * ey)) * 0.32f;
                    uint8_t &m = s_mask[py * SCR + px];
                    const float now = m / 255.0f, out = e + now * (1 - e);
                    if (out > now) m = (uint8_t)(out * 255);
                }
        }
        base += len;
    }
}

// Words set along a circle of radius rb, centred at angle ac, reading clockwise with their tops
// outwards: at 9 o'clock they read upwards, at 3 o'clock downwards. LVGL draws them flat into a
// scratch canvas (white on black, so the brightness is the coverage); each pixel of the dial
// near the circle then looks up where it falls in that strip, smoothed between four pixels.
void arctext(lv_color_t *buf, const char *txt, const lv_font_t *font, lv_color_t c, int spacing, float rb, float ac) {
    lv_point_t sz;
    lv_txt_get_size(&sz, txt, font, spacing, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int w = sz.x + 2, h = sz.y;
    lv_color_t *tmp = (lv_color_t *)heap_caps_malloc((size_t)w * h * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    if (!tmp) return;
    lv_obj_t *cv = lv_canvas_create(s_scr);
    lv_canvas_set_buffer(cv, tmp, w, h, LV_IMG_CF_TRUE_COLOR);
    lv_canvas_fill_bg(cv, lv_color_black(), LV_OPA_COVER);
    lv_draw_label_dsc_t d; lv_draw_label_dsc_init(&d);
    d.font = font; d.color = lv_color_white(); d.letter_space = spacing;
    lv_canvas_draw_text(cv, 1, 0, w, &d, txt);
    lv_obj_del(cv);
    auto cov = [&](int x, int y) -> float {
        if ((unsigned)x >= (unsigned)w || (unsigned)y >= (unsigned)h) return 0;
        return lv_color_brightness(tmp[y * w + x]) / 255.0f;
    };
    const float half = (w / 2.0f + 2) / rb / RAD;                 // half the strip, in degrees
    const float r0 = rb - h / 2.0f - 2, r1 = rb + h / 2.0f + 2;
    float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f, x, y;
    for (float a = ac - half; a <= ac + half + 0.01f; a += 1.0f)
        for (float r : { r0, r1 }) { pt(r, a, x, y); bx0 = fminf(bx0, x); bx1 = fmaxf(bx1, x); by0 = fminf(by0, y); by1 = fmaxf(by1, y); }
    for (int py = (int)by0 - 1; py <= (int)by1 + 1; ++py)
        for (int px = (int)bx0 - 1; px <= (int)bx1 + 1; ++px) {
            const float dx = px + 0.5f - CX, dy = py + 0.5f - CY;
            const float r = sqrtf(dx * dx + dy * dy);
            if (r < r0 || r > r1) continue;
            float a = atan2f(dx, -dy) / RAD - ac;
            while (a > 180) a -= 360;
            while (a < -180) a += 360;
            const float sx = w / 2.0f + a * RAD * rb - 0.5f, sy = h / 2.0f - (r - rb) - 0.5f;
            const int ix = (int)floorf(sx), iy = (int)floorf(sy);
            const float fx = sx - ix, fy = sy - iy;
            const float v = cov(ix, iy) * (1 - fx) * (1 - fy) + cov(ix + 1, iy) * fx * (1 - fy)
                          + cov(ix, iy + 1) * (1 - fx) * fy + cov(ix + 1, iy + 1) * fx * fy;
            blend(buf, px, py, c, v);
        }
    heap_caps_free(tmp);
}

// A small arrow along the same circle, from angle a0 to its tip at a1 (clockwise when a1 > a0).
void arcarrow(lv_color_t *buf, float rb, float a0, float a1, lv_color_t c) {
    arc(buf, rb - 1, rb + 1, fminf(a0, a1), fmaxf(a0, a1), c);
    float tx, ty; pt(rb, a1, tx, ty);
    const float s = a1 > a0 ? 1 : -1, th = a1 * RAD;
    const float ux = cosf(th) * s, uy = sinf(th) * s;              // along the circle, towards the tip
    const float nx = sinf(th), ny = -cosf(th);                     // outwards
    seg(buf, tx, ty, tx - 6 * ux + 4 * nx, ty - 6 * uy + 4 * ny, 2, c);
    seg(buf, tx, ty, tx - 6 * ux - 4 * nx, ty - 6 * uy - 4 * ny, 2, c);
}

// The two marks that stand for the words "renewable" and "fossil": a leaf and a chimney.
void icon_leaf(lv_color_t *buf, float cx, float cy, lv_color_t c) {
    const float co = 0.7071f, a = 9.5f, b = 5.0f;       // an ellipse turned 45 degrees
    for (int py = (int)cy - 11; py <= (int)cy + 11; ++py)
        for (int px = (int)cx - 11; px <= (int)cx + 11; ++px) {
            const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            const float u = (dx * co - dy * co) / a, v = (dx * co + dy * co) / b;
            const float r = sqrtf(u * u + v * v);
            blend(buf, px, py, c, clamp01((1 - r) * 5));
        }
    seg(buf, cx - 6, cy + 6, cx + 6, cy - 6, 1.3f, lv_color_black());   // the midrib
    seg(buf, cx - 6, cy + 6, cx - 9, cy + 9, 2, c);                      // the stalk
}
void icon_chimney(lv_color_t *buf, float cx, float cy, lv_color_t c) {
    rect(buf, (int)cx - 9, (int)cy + 1, 18, 8, c);                       // the works
    rect(buf, (int)cx + 3, (int)cy - 9, 5, 11, c);                       // the stack
    disc(buf, cx + 3.5f, cy - 12, 2.6f, C_GREY);                         // smoke
    disc(buf, cx - 1, cy - 15, 2.0f, C_GREY, 0.7f);
}

// Export: an arrow leaving a box up to the right. Import: one coming into it from there.
void icon_trade(lv_color_t *buf, float cx, float cy, bool out, lv_color_t c) {
    const float l = cx - 9, t = cy - 6, r = cx + 5, b = cy + 9;      // the box, open at the top right
    seg(buf, l, t, l, b, 2, c); seg(buf, l, b, r, b, 2, c);
    seg(buf, l, t, cx - 3, t, 2, c); seg(buf, r, cy + 3, r, b, 2, c);
    const float x0 = cx - 2, y0 = cy + 2, x1 = cx + 9, y1 = cy - 9;  // the diagonal
    seg(buf, x0, y0, x1, y1, 2, c);
    if (out) { seg(buf, x1, y1, x1 - 7, y1, 2, c); seg(buf, x1, y1, x1, y1 + 7, 2, c); }
    else     { seg(buf, x0, y0, x0 + 7, y0, 2, c); seg(buf, x0, y0, x0, y0 - 7, 2, c); }
}

// The base layer: what changes only with new figures.
void build_base() {
    const float k = s_fig.stale ? 0.4f : 0.35f + 0.9f * s_fig.share / 100.0f;   // brighter with more green power
    for (int i = 0; i < SCR * SCR; ++i) {
        const uint8_t m = s_mask[i];
        s_base[i] = m ? lv_color_mix(C_BLUE, lv_color_black(), (uint8_t)fminf(255, m * k)) : lv_color_black();
    }
    const bool st = s_fig.stale;
    // The frequency's zones: red, orange, green, orange, red.
    const float z[6] = { 49.8f, 49.85f, 49.95f, 50.05f, 50.15f, 50.2f };
    const lv_color_t zc[5] = { C_RED, C_ORANGE, C_GREEN, C_ORANGE, C_RED };
    for (int i = 0; i < 5; ++i)
        arc(s_base, RING_R - RING_HW, RING_R + RING_HW, f2a(z[i]) + 0.6f, f2a(z[i + 1]) - 0.6f, st ? C_DEAD : zc[i], 0.85f);
    float x0, y0, x1, y1;
    for (int i = 0; i <= 8; ++i) {
        const float a = f2a(49.8f + 0.05f * i);
        pt(RING_R - 12, a, x0, y0); pt(RING_R - 20, a, x1, y1);
        seg(s_base, x0, y0, x1, y1, 2, i == 4 ? lv_color_hex(0xBBBBBB) : C_DIM);
    }
    arc(s_base, RING_R - RING_HW, RING_R + RING_HW, LOAD_A0, LOAD_A1, C_TRACK);
    for (int v = 0; v <= 80; v += 10) {
        const float a = l2a((float)v);
        pt(RING_R - 12, a, x0, y0); pt(RING_R - 20, a, x1, y1);
        seg(s_base, x0, y0, x1, y1, 2, lv_color_hex(0x666666));
    }
    // In the gaps at 9 and 3 o'clock: which ring is which, each with an arrow towards its own.
    const lv_color_t lc = C_MUTED;
    // Both read clockwise along the ring; each arrow carries on past its word to its own scale.
    arctext(s_base, tr("GRID FREQ.", "NETZFREQ."), &font_de_14, lc, 2, RING_R, 265);
    arcarrow(s_base, RING_R, 279, 287, lc);
    arctext(s_base, tr("GRID LOAD", "NETZLAST"), &font_de_14, lc, 2, RING_R, 84);
    arcarrow(s_base, RING_R, 98, 106, lc);
    s_baseK = k; s_baseStale = st;
}

float ease(float t) { t = clamp01(t); const float u = 1 - t; return 1 - u * u * u; }

Pose pose_now(uint32_t now) {
    if (!s_anim) return s_to;
    const float e = ease((float)(now - s_animAt) / ANIM_MS);
    Pose p;
    p.sweep = s_from.sweep + (s_to.sweep - s_from.sweep) * e;
    p.renA  = s_from.renA  + (s_to.renA  - s_from.renA)  * e;
    p.hz    = s_from.hz    + (s_to.hz    - s_from.hz)    * e;
    p.load  = s_from.load  + (s_to.load  - s_from.load)  * e;
    p.ren   = s_from.ren   + (s_to.ren   - s_from.ren)   * e;
    if (now - s_animAt >= ANIM_MS) s_anim = false;
    return p;
}

Pose target() {
    Pose p;
    const float tot = s_fig.ren + s_fig.fos;
    p.sweep = tot > 0 ? 360.0f : 0;
    p.renA = tot > 0 ? 360.0f * s_fig.ren / tot : 0;
    p.hz = s_fig.hz; p.load = s_fig.load; p.ren = s_fig.ren;
    return p;
}

void start_anim(const Pose &from) {
    s_from = from; s_to = target(); s_animAt = millis(); s_anim = true;
}

void frame(uint32_t now) {
    memcpy(s_pix, s_base, (size_t)SCR * SCR * sizeof(lv_color_t));
    s_undo = 0;                                        // the light is gone with it
    const Pose p = pose_now(now);
    const bool st = s_fig.stale, data = s_fig.any;
    float x, y;
    if (data) {
        // The load: the blue part from 0 GW up to the load, renewable generation as a green mark.
        const float la = l2a(p.load);
        arc(s_pix, RING_R - RING_HW, RING_R + RING_HW, la, LOAD_A1, st ? C_DEAD : C_BLUE);
        if (!st && s_fig.ren > 0) {
            float x0, y0, x1, y1; const float ra = l2a(p.ren);
            pt(RING_R + 11, ra, x0, y0); pt(RING_R - 11, ra, x1, y1);
            seg(s_pix, x0, y0, x1, y1, 4, C_GREEN);
        }
        pt(RING_R, la, x, y);
        disc(s_pix, x, y, 16, st ? C_GREY : C_BLUE, 0.22f);
        disc(s_pix, x, y, 11, lv_color_black());
        disc(s_pix, x, y, 9, st ? C_GREY : C_BLUE);
        // The frequency: the sun on its ring, with a warning glow outside the green zone.
        const float off = fabsf(s_fig.hz - 50.0f);
        pt(RING_R, f2a(p.hz), x, y);
        if (!st && off > 0.05f) glow(s_pix, x, y, 24, off > 0.15f ? C_RED : C_ORANGE, 0.85f);
        else disc(s_pix, x, y, 16, C_SUN, st ? 0.08f : 0.25f);
        disc(s_pix, x, y, 11, lv_color_black());
        disc(s_pix, x, y, 9, st ? C_GREY : C_SUN);
    }
    // Which page: two dots under the frequency.
    for (int i = 0; i < 2; ++i) {
        disc(s_pix, CX - 7 + 14 * i, 86, 3.6f, lv_color_hex(0xDDDDDD));
        if (i != s_page) disc(s_pix, CX - 7 + 14 * i, 86, 2.4f, lv_color_black());
    }
    if (s_page == 0) {
        // Renewable against fossil, growing from 12 o'clock when the page opens.
        if (data && p.sweep > 0) {
            if (p.renA > 2) arc(s_pix, DONUT_R0, DONUT_R1, 1, p.renA - 1, st ? lv_color_hex(0x3A3A3A) : C_GREEN);
            if (p.sweep - p.renA > 2) arc(s_pix, DONUT_R0, DONUT_R1, p.renA + 1, p.sweep - 1, st ? lv_color_hex(0x2E2E2E) : C_FOS);
        } else arc(s_pix, DONUT_R0, DONUT_R1, 0, 360, C_TRACK);
        if (data && s_fig.ren + s_fig.fos > 0) {
            icon_leaf(s_pix, CX - 50, Y_REN, st ? C_GREY : C_GREEN);
            icon_chimney(s_pix, CX - 50, Y_FOS, st ? C_GREY : C_FOS);
        }
        if (data && S->view.ha)
            icon_trade(s_pix, CX - 50, Y_TRADE, s_fig.trade < 0, st ? C_GREY : s_fig.trade < 0 ? C_GREEN : C_AMBER);
    } else if (data && s_fig.mix) {
        float mx = 0.01f;
        for (int i = 0; i < NSRC; ++i) mx = fmaxf(mx, S->view.src[i]);
        for (int i = 0; i < NSRC; ++i) {
            const int yc = 150 + 26 * i + (i >= NREN ? 4 : 0);
            rect(s_pix, 212, yc - 8, 116, 16, lv_color_hex(0x1D1D1D));
            const int w = S->view.src[i] > 0 ? (int)fmaxf(4, 116 * S->view.src[i] / mx) : 0;
            if (w) rect(s_pix, 212, yc - 8, w, 16, st ? C_GREY : SRC_COL[i]);
        }
        rect(s_pix, 90, 150 + 26 * 4 - 14, 290, 1, lv_color_hex(0x333333));
    }
    lv_obj_invalidate(s_canvas);
}

// ---- light: power that flows ---------------------------------------------------------------
constexpr int FX_UNDO = 16000, FX_ANG = 1024, FX_ITEMS = 18, FX_PX = 28000;
struct Polar { uint32_t *px; uint32_t at[FX_ANG + 1]; };   // a ring's pixels in order of their angle: place | coverage << 18
struct Fx {
    Polar    mix, load;
    uint32_t px[FX_PX];
    uint32_t pos[FX_UNDO];
    lv_color_t was[FX_UNDO];
    lv_area_t box[FX_ITEMS], old[FX_ITEMS];
    float    along[1];                                    // the border's length up to each corner; as many as it has
};
Fx   *F = nullptr;
int   s_border0 = 0, s_borderN = 0;
float s_loadPhase = 0, s_fxAmp = 0;
uint32_t s_fxAt = 0;
bool  s_fxWanted = false;             // set up once the page has grown in: a pause nobody sees, and opening stays quick

uint32_t *polar_build(Polar &p, uint32_t *mem, float r0, float r1, float a0, float a1) {
    p.px = mem;
    // Counted first, then filed: two passes over the ring's box.
    for (int pass = 0; pass < 2; ++pass) {
        if (!pass) memset(p.at, 0, sizeof(p.at));
        for (int y = 0; y < SCR; ++y) {
            const float dy = y + 0.5f - CY;
            if (fabsf(dy) > r1 + 1) continue;
            const float in = fabsf(dy) < r0 - 1 ? sqrtf((r0 - 1) * (r0 - 1) - dy * dy) : 0, out = sqrtf((r1 + 1) * (r1 + 1) - dy * dy);
            for (int side = 0; side < 2; ++side) {
                const int xa = (int)(side ? CX + in : CX - out), xb = (int)(side ? CX + out : CX - in);
                for (int x = xa; x < xb; ++x) {
                    const float dx = x + 0.5f - CX, r = sqrtf(dx * dx + dy * dy);
                    const float c = clamp01(r1 + 0.5f - r) * clamp01(r - r0 + 0.5f);
                    if (c < 0.05f || (unsigned)x >= (unsigned)SCR) continue;
                    float a = atan2f(dx, -dy) / RAD; if (a < 0) a += 360;
                    if (a < a0 || a > a1) continue;
                    const int k = (int)(a * (FX_ANG / 360.0f)) & (FX_ANG - 1);
                    if (!pass) ++p.at[k + 1];
                    else p.px[p.at[k]++] = (uint32_t)(y * SCR + x) | (uint32_t)(c * 63) << 18;
                }
            }
        }
        if (!pass) for (int k = 0; k < FX_ANG; ++k) p.at[k + 1] += p.at[k];
        else { for (int k = FX_ANG; k > 0; --k) p.at[k] = p.at[k - 1]; p.at[0] = 0; }
        if (!pass && mem + p.at[FX_ANG] > F->px + FX_PX) { memset(p.at, 0, sizeof(p.at)); return mem; }
    }
    return mem + p.at[FX_ANG];
}

void fx_setup() {
    constexpr int NP = sizeof(DE_POLY_LENS) / sizeof(DE_POLY_LENS[0]);
    s_borderN = 0;
    for (int i = 0, b = 0; i < NP; b += DE_POLY_LENS[i++]) if (DE_POLY_LENS[i] > s_borderN) { s_borderN = DE_POLY_LENS[i]; s_border0 = b; }
    F = (Fx *)heap_caps_malloc(sizeof(Fx) + (s_borderN + 1) * sizeof(float), MALLOC_CAP_SPIRAM);
    if (!F) return;                                       // no light then; the page itself is whole
    uint32_t *m = polar_build(F->mix, F->px, DONUT_R0, DONUT_R1, 0, 360);
    polar_build(F->load, m, RING_R - RING_HW, RING_R + RING_HW, LOAD_A0, LOAD_A1);
    F->along[0] = 0;
    for (int i = 0; i < s_borderN; ++i) {
        const auto *a = DE_POLY_PTS + 2 * (s_border0 + i), *b = DE_POLY_PTS + 2 * (s_border0 + (i + 1) % s_borderN);
        const float dx = (b[0] - a[0]) / 4.0f, dy = (b[1] - a[1]) / 4.0f;
        F->along[i + 1] = F->along[i] + sqrtf(dx * dx + dy * dy);
    }
    for (int i = 0; i < FX_ITEMS; ++i) F->old[i] = { 1, 1, 0, 0 };
    s_undo = 0; s_fxAmp = 0; s_fxAt = 0;
}

// One pixel lit, remembered in the undo list and in its piece's box.
inline void fx_px(uint32_t pos, lv_color_t c, float a, lv_area_t &b) {
    if (a <= 0.01f || s_undo >= FX_UNDO) return;
    F->pos[s_undo] = pos; F->was[s_undo++] = s_pix[pos];
    s_pix[pos] = lv_color_mix(c, s_pix[pos], (uint8_t)(fminf(1, a) * 255));
    const lv_coord_t x = pos % SCR, y = pos / SCR;
    if (b.x1 > b.x2) { b = { x, y, x, y }; return; }
    if (x < b.x1) b.x1 = x; if (x > b.x2) b.x2 = x;
    if (y < b.y1) b.y1 = y; if (y > b.y2) b.y2 = y;
}
inline void fx_xy(int x, int y, lv_color_t c, float a, lv_area_t &b) {
    if ((unsigned)x < (unsigned)SCR && (unsigned)y < (unsigned)SCR) fx_px(y * SCR + x, c, a, b);
}
// A soft ring of light about a marker; the marker itself stays as it is.
void fx_halo(float cx, float cy, float r, lv_color_t c, float alpha, lv_area_t &b) {
    for (int y = (int)(cy - r); y <= (int)(cy + r); ++y)
        for (int x = (int)(cx - r); x <= (int)(cx + r); ++x) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy);
            if (d > 11 && d < r) { const float q = (r - d) / (r - 11); fx_xy(x, y, c, alpha * q * q, b); }
        }
}

void fx_draw(uint32_t now) {
    const uint32_t t0 = micros();
    const float dt = s_fxAt ? fminf(0.1f, (now - s_fxAt) / 1000.0f) : 0;
    s_fxAt = now;
    s_fxAmp = fminf(1, s_fxAmp + dt * 1.5f);
    while (s_undo > 0) { --s_undo; s_pix[F->pos[s_undo]] = F->was[s_undo]; }     // backwards: a pixel may be lit twice
    for (int i = 0; i < FX_ITEMS; ++i) F->box[i] = { 1, 1, 0, 0 };
    const float sec = (now % 3600000) / 1000.0f, amp = s_fxAmp;
    const bool data = s_fig.any && !s_fig.stale, mix = data && s_fig.ren + s_fig.fos > 0;
    const lv_color_t white = lv_color_white();
    if (s_page == 0 && (mix || !s_fig.any)) {
        // The mix ring: three pulses going round, green in the green part, embers in the other.
        // With no figures yet one light circles on the empty ring.
        const lv_color_t cg = lv_color_mix(white, C_GREEN, 130), cf = LV_COLOR_MAKE(0xFF, 0xA0, 0x58);
        const lv_color_t cb = lv_color_mix(white, C_BLUE, 90);
        const int n = mix ? 3 : 1, tail = mix ? 150 : 330, edge = (int)(s_to.renA * (FX_ANG / 360.0f));
        const int head0 = (int)(fmodf(sec * (mix ? 48.0f : 190.0f), 360.0f) * (FX_ANG / 360.0f));
        for (int i = 0; i < n; ++i)
            for (int k = -5; k < tail; ++k) {
                const int a = (head0 + i * FX_ANG / n - k + 2 * FX_ANG) & (FX_ANG - 1);
                if (mix && (a < 4 || a > FX_ANG - 5 || abs(a - edge) < 5)) continue;          // the gaps between the parts
                const float q = k < 0 ? (k + 6) / 6.0f : 1 - k / (float)tail, v = 0.62f * amp * q * q;
                const lv_color_t c = !mix ? cb : a < edge ? cg : cf;
                for (uint32_t j = F->mix.at[a]; j < F->mix.at[a + 1]; ++j) fx_px(F->mix.px[j] & 0x3FFFF, c, v * (F->mix.px[j] >> 18) / 63.0f, F->box[i]);
            }
    }
    if (data && S->view.ha) {
        // The load: pulses from 0 GW to the marker, faster the more the country draws.
        const float la = l2a(s_to.load), ra = l2a(s_to.ren), span = LOAD_A1 - la - 5;
        const lv_color_t c = lv_color_mix(white, C_BLUE, 190);
        s_loadPhase = fmodf(s_loadPhase + dt * (10 + 0.45f * s_fig.load) / fmaxf(20, span), 1.0f);
        for (int i = 0; span > 8 && i < 3; ++i) {
            const float f = fmodf(s_loadPhase + i / 3.0f, 1.0f), head = LOAD_A1 - f * span, ends = fminf(1, fminf(f, 1 - f) * 7);
            for (float d = -1; d < 15; d += 360.0f / FX_ANG) {
                const float a = head + d;
                if (a > LOAD_A1 || a < la + 4 || (s_fig.ren > 0 && fabsf(a - ra) < 1.2f)) continue;
                const float q = d < 0 ? 1 + d : 1 - d / 15, v = 0.8f * amp * ends * q * q;
                const int k = (int)(a * (FX_ANG / 360.0f));
                for (uint32_t j = F->load.at[k]; j < F->load.at[k + 1]; ++j) fx_px(F->load.px[j] & 0x3FFFF, c, v * (F->load.px[j] >> 18) / 63.0f, F->box[3 + i]);
            }
        }
        // The two markers breathe, not in step.
        float x, y;
        pt(RING_R, la, x, y);
        fx_halo(x, y, 25, C_BLUE, amp * (0.32f + 0.28f * sinf(sec * 2.1f)), F->box[8]);
        if (fabsf(s_fig.hz - 50.0f) <= 0.05f) {
            pt(RING_R, f2a(s_to.hz), x, y);
            fx_halo(x, y, 25, C_SUN, amp * (0.32f + 0.28f * sinf(sec * 2.1f + 2)), F->box[9]);
        }
    }
    if (data && s_page == 0 && s_borderN > 2) {
        // Two sparks along the country's border, behind the ring.
        const float all = F->along[s_borderN];
        const lv_color_t c = lv_color_mix(white, C_BLUE, 110);
        for (int i = 0; i < 2; ++i) {
            const float head = fmodf(sec * 62 + i * all / 2, all);
            int k = 0;
            while (k < s_borderN - 1 && F->along[k + 1] < head) ++k;
            for (int d = 0; d < 95; ++d) {
                float at = head - d; if (at < 0) at += all;
                for (int guard = 0; guard < s_borderN && (at < F->along[k] || at > F->along[k + 1]); ++guard) k = k ? k - 1 : s_borderN - 1;
                const auto *p = DE_POLY_PTS + 2 * (s_border0 + k), *q = DE_POLY_PTS + 2 * (s_border0 + (k + 1) % s_borderN);
                const float u = (at - F->along[k]) / fmaxf(0.01f, F->along[k + 1] - F->along[k]);
                const float x = (p[0] + (q[0] - p[0]) * u) / 4.0f, y = (p[1] + (q[1] - p[1]) * u) / 4.0f;
                const float r = sqrtf((x - CX) * (x - CX) + (y - CY) * (y - CY));
                if ((r > DONUT_R0 - 4 && r < DONUT_R1 + 4) || r > RING_R - 26) continue;
                const float v = amp * (1 - d / 95.0f) * (1 - d / 95.0f), w = d < 3 ? 3.4f - 0.5f * d : 1.7f;
                for (int yy = (int)(y - w); yy <= (int)(y + w); ++yy)
                    for (int xx = (int)(x - w); xx <= (int)(x + w); ++xx) {
                        const float ex = xx + 0.5f - x, ey = yy + 0.5f - y, e = 1 - sqrtf(ex * ex + ey * ey) / w;
                        if (e > 0) fx_xy(xx, yy, c, 0.6f * v * e, F->box[6 + i]);
                    }
            }
        }
    }
    if (data && s_page == 1 && s_fig.mix) {
        // A gleam through every bar, one after the other down the page.
        float mx = 0.01f;
        for (int i = 0; i < NSRC; ++i) mx = fmaxf(mx, S->view.src[i]);
        for (int i = 0; i < NSRC; ++i) {
            const int w = S->view.src[i] > 0 ? (int)fmaxf(4, 116 * S->view.src[i] / mx) : 0, yc = 150 + 26 * i + (i >= NREN ? 4 : 0);
            const float head = fmodf(sec * 85 - i * 22 + 2000, 200) - 10;
            for (int x = (int)fmaxf(0, head - 40); x < w && x < head + 6; ++x) {
                const float q = x > head ? 1 - (x - head) / 6 : 1 - (head - x) / 40;
                for (int y = yc - 8; y < yc + 8; ++y) fx_xy(212 + x, y, white, 0.55f * amp * q * q, F->box[10 + i]);
            }
        }
    }
    for (int i = 0; i < FX_ITEMS; ++i) {
        lv_area_t a = F->box[i], &o = F->old[i];
        const bool n = a.x1 <= a.x2, was = o.x1 <= o.x2;
        const lv_area_t next = a;
        if (n && was && LV_MAX(a.x2, o.x2) - LV_MIN(a.x1, o.x1) < 200) {      // moved a little: both places in one
            a = { LV_MIN(a.x1, o.x1), LV_MIN(a.y1, o.y1), LV_MAX(a.x2, o.x2), LV_MAX(a.y2, o.y2) };
            lv_obj_invalidate_area(s_canvas, &a);
        } else {
            if (was) lv_obj_invalidate_area(s_canvas, &o);
            if (n) lv_obj_invalidate_area(s_canvas, &a);
        }
        o = next;
    }
    static uint32_t n = 0, us = 0, since = 0, most = 0;
    ++n; us += micros() - t0; most = LV_MAX(most, (uint32_t)s_undo);
    if (now - since >= 15000) {
        if (since && now - since < 17000) Serial.printf("[strom] light %lu fps, %lu us each, up to %lu px\n", (unsigned long)(n * 1000 / (now - since)), (unsigned long)(us / n), (unsigned long)most);
        since = now; n = us = most = 0;
    }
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
// Centred on (cx, cy) whatever the text.
void at_center(lv_obj_t *l, float cx, float cy) { lv_obj_align(l, LV_ALIGN_CENTER, (int)lroundf(cx - CX), (int)lroundf(cy - CY)); }
// Left edge x, vertically centred on cy.
void at_left(lv_obj_t *l, int x, int cy) {
    lv_obj_update_layout(l);
    lv_obj_set_pos(l, x, cy - lv_obj_get_height(l) / 2);
}
// Right edge x, vertically centred on cy.
void at_right(lv_obj_t *l, int x, int cy) {
    lv_obj_update_layout(l);
    lv_obj_set_pos(l, x - lv_obj_get_width(l), cy - lv_obj_get_height(l) / 2);
}
void show(lv_obj_t *l, bool on) { if (on) lv_obj_clear_flag(l, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN); }

void build_labels() {
    l_hz = mk(&font_strom_26b, C_INK);
    l_nl = mk(&font_de_12, C_MUTED, 2);
    l_load = mk(&font_strom_26b, C_INK);
    for (auto &l : l_fsc) l = mk(&font_de_12, C_MUTED);
    for (auto &l : l_lsc) l = mk(&font_de_12, C_MUTED);
    l_title = mk(&font_de_12, C_MUTED, 3);
    l_big = mk(&font_strom_64b, C_GREEN);
    l_top = mk(&font_de_22, C_BLUE);
    for (int i = 0; i < 3; ++i) { l_lgN[i] = mk(&font_de_16, C_SOFT); l_lgV[i] = mk(&font_de_22, C_INK); }
    l_lgS = mk(&font_de_16, C_GREEN);
    l_stand = mk(&font_de_14, C_DIM);
    l_title2 = mk(&font_de_14, C_MUTED, 3);
    for (int i = 0; i < NSRC; ++i) { l_srcN[i] = mk(&font_de_20, lv_color_hex(0xDDDDDD)); l_srcV[i] = mk(&font_strom_20b, C_INK); }
    l_foot = mk(&font_de_12, C_MUTED);

    // Fixed words and places.
    static const float FS[4] = { 49.8f, 49.9f, 50.1f, 50.2f };
    for (int i = 0; i < 4; ++i) {
        char t[8]; num(t, sizeof(t), FS[i], 1); lv_label_set_text(l_fsc[i], t);
        float x, y; pt(RING_R - 30, f2a(FS[i]), x, y); at_center(l_fsc[i], x, y + 1);
    }
    { float x, y; lv_label_set_text(l_lsc[0], "0");     pt(RING_R - 30, l2a(0), x, y);  at_center(l_lsc[0], x, y); }
    { float x, y; lv_label_set_text(l_lsc[1], "80 GW"); pt(RING_R - 36, l2a(80), x, y); at_center(l_lsc[1], x, y); }
    lv_obj_add_flag(l_nl, LV_OBJ_FLAG_HIDDEN);                      // the ring's name is at 3 o'clock now
    lv_label_set_text(l_title, tr("POWER MIX DE", "STROMMIX DE"));  at_center(l_title, CX, 152);
    lv_label_set_text(l_title2, tr("GENERATION DE", "ERZEUGER DE"));at_center(l_title2, CX, 119);
    for (int i = 0; i < NSRC; ++i) { lv_label_set_text(l_srcN[i], src_name(i)); at_left(l_srcN[i], 90, 150 + 26 * i + (i >= NREN ? 4 : 0)); }
}

void delete_labels() {
    lv_obj_t **all[] = { &l_hz, &l_nl, &l_load, &l_fsc[0], &l_fsc[1], &l_fsc[2], &l_fsc[3], &l_lsc[0], &l_lsc[1],
                         &l_title, &l_big, &l_top, &l_lgN[0], &l_lgN[1], &l_lgN[2], &l_lgV[0], &l_lgV[1], &l_lgV[2],
                         &l_lgS, &l_stand, &l_title2, &l_foot };
    for (lv_obj_t **o : all) if (*o) { lv_obj_del(*o); *o = nullptr; }
    for (int i = 0; i < NSRC; ++i) {
        if (l_srcN[i]) { lv_obj_del(l_srcN[i]); l_srcN[i] = nullptr; }
        if (l_srcV[i]) { lv_obj_del(l_srcV[i]); l_srcV[i] = nullptr; }
    }
}

void set_texts() {
    const Fig &f = s_fig;
    const Data &d = S->view;
    const bool st = f.stale, p1 = s_page == 0, p2 = !p1;
    char t[64], a[24], b[24];
    // The rings' words.
    if (d.ha) { num(a, sizeof(a), f.hz, 3); snprintf(t, sizeof(t), "%s Hz", a); } else snprintf(t, sizeof(t), "-- Hz");
    lv_label_set_text(l_hz, t);
    lv_obj_set_style_text_color(l_hz, st ? C_GREY : C_INK, 0);
    at_center(l_hz, CX, 58);
    if (d.ha) { num(a, sizeof(a), f.load, 1); snprintf(t, sizeof(t), "%s GW", a); } else snprintf(t, sizeof(t), "-- GW");
    lv_label_set_text(l_load, t);
    lv_obj_set_style_text_color(l_load, st ? C_GREY : C_INK, 0);
    at_center(l_load, CX, 398);
    for (auto l : l_fsc) show(l, p1);
    for (auto l : l_lsc) show(l, p1);

    // Page 1.
    show(l_title, false);                              // the page says what it is without one
    const bool gen = f.ren + f.fos > 0;
    if (gen) snprintf(t, sizeof(t), "%d %%", (int)lroundf(f.share));
    else snprintf(t, sizeof(t), "%s", "");
    lv_label_set_text(l_big, t);
    lv_obj_set_style_text_color(l_big, st ? C_GREY : f.share >= 70 ? C_GREEN : f.share >= 40 ? C_AMBER : C_FOS, 0);
    at_center(l_big, CX, Y_BIG);
    show(l_big, p1);
    if (!f.any) snprintf(t, sizeof(t), "%s", s_tried ? tr("SOURCE NOT ANSWERING", "QUELLE ANTWORTET NICHT") : tr("LOADING ...", "LADE DATEN ..."));
    else if (f.mix) {
        const float tot = f.ren + f.fos;
        snprintf(t, sizeof(t), tr("led by %s %d %%", "davon %s %d %%"), src_name(f.top), (int)lroundf(tot > 0 ? 100 * d.src[f.top] / tot : 0));
    } else snprintf(t, sizeof(t), "%s", tr("renewable", "erneuerbar"));
    lv_label_set_text(l_top, t);
    lv_obj_set_style_text_color(l_top, st || !f.mix ? (f.any ? C_GREY : C_MUTED) : SRC_COL[f.top], 0);
    at_center(l_top, CX, Y_TOP);
    show(l_top, p1);
    // Leaf and chimney with their GW (the marks are drawn on the canvas), then the trade.
    const float vals[2] = { f.ren, f.fos };
    const int ys[2] = { Y_REN, Y_FOS };
    for (int i = 0; i < 2; ++i) {
        num(a, sizeof(a), vals[i], 1); snprintf(t, sizeof(t), "%s GW", a);
        lv_label_set_text(l_lgV[i], t);
        lv_obj_set_style_text_color(l_lgV[i], st ? C_GREY : C_INK, 0);
        at_left(l_lgV[i], (int)CX - 32, ys[i]);
        show(l_lgV[i], p1 && f.any && gen);
        show(l_lgN[i], false);
    }
    num(a, sizeof(a), fabsf(f.trade), 1);
    snprintf(t, sizeof(t), "%s GW", a);                // the mark beside it says which way
    lv_label_set_text(l_lgV[2], t);
    lv_obj_set_style_text_color(l_lgV[2], st ? C_GREY : f.trade < 0 ? C_GREEN : C_AMBER, 0);
    at_left(l_lgV[2], (int)CX - 32, Y_TRADE);
    show(l_lgV[2], p1 && f.any && d.ha);
    show(l_lgN[2], false);
    show(l_lgS, false);
    a[0] = 0;
    if (d.mix && d.mixUnix) { time_t u = d.mixUnix; struct tm lt; localtime_r(&u, &lt); snprintf(a, sizeof(a), "%02d:%02d", lt.tm_hour, lt.tm_min); }
    if (st && f.any) snprintf(t, sizeof(t), "%s", tr("out of date", "veraltet"));   // short: the ring is narrow here
    else if (a[0]) snprintf(t, sizeof(t), tr("as of %s", "Stand %s"), a);
    else t[0] = 0;
    lv_label_set_text(l_stand, t);
    lv_obj_set_style_text_color(l_stand, st ? C_WARN : C_DIM, 0);
    at_center(l_stand, CX, Y_STAND);
    show(l_stand, false);                              // page 2 says when; no room for it here

    // Page 2.
    show(l_title2, p2);
    for (int i = 0; i < NSRC; ++i) {
        const int yc = 150 + 26 * i + (i >= NREN ? 4 : 0);
        num(b, sizeof(b), d.src[i], 1);
        lv_label_set_text(l_srcV[i], b);
        lv_obj_set_style_text_color(l_srcV[i], st ? C_GREY : d.src[i] > 0.05f ? C_INK : lv_color_hex(0x666666), 0);
        lv_obj_set_style_text_color(l_srcN[i], st ? C_GREY : lv_color_hex(0xDDDDDD), 0);
        at_right(l_srcV[i], 380, yc);
        show(l_srcN[i], p2 && d.mix); show(l_srcV[i], p2 && d.mix);
    }
    if (!d.mix) snprintf(t, sizeof(t), "%s", f.any ? tr("no breakdown yet", "noch keine Aufteilung") : tr("LOADING ...", "LADE DATEN ..."));
    else if (st) snprintf(t, sizeof(t), "%s", tr("no current data", "keine aktuellen Daten"));
    else if (d.ha && d.co2 > 0) snprintf(t, sizeof(t), tr("GW  /  %d g CO2/kWh  /  as of %s", "GW  /  %d g CO2/kWh  /  Stand %s"), d.co2, a);
    else snprintf(t, sizeof(t), tr("GW  /  as of %s", "GW  /  Stand %s"), a);
    lv_label_set_text(l_foot, t);
    lv_obj_set_style_text_color(l_foot, st ? C_WARN : C_MUTED, 0);
    at_center(l_foot, CX, d.mix ? 362 : 233);
    show(l_foot, p2);
}

void tick_cb(lv_timer_t *) {
    if (!s_active || !s_pix) return;
    const uint32_t now = millis();
    bool fresh = false;
    portENTER_CRITICAL(&s_mux);
    if (s_seq != s_viewSeq) { S->view = S->pub; s_viewSeq = s_seq; fresh = true; }
    portEXIT_CRITICAL(&s_mux);
    if (!fresh && now - s_lastStaleCheck > 1000) {        // the figures can go grey with no news
        s_lastStaleCheck = now;
        if (figures(S->view, now).stale != s_fig.stale) fresh = true;
    }
    if (fresh) {
        const Pose was = pose_now(now);
        s_fig = figures(S->view, now);
        if (s_fig.stale != s_baseStale || fabsf((s_fig.stale ? 0.4f : 0.35f + 0.9f * s_fig.share / 100.0f) - s_baseK) > 0.01f) build_base();
        set_texts();
        start_anim(was);
        s_dirty = true;
    }
    if (s_anim || s_dirty) { s_dirty = false; frame(now); if (s_anim) return; }
    if (s_shown && lv_scr_act() == s_scr && !lv_disp_get_scr_prev(NULL) && !orb_screen_covered()) {
        if (s_fxWanted) { s_fxWanted = false; fx_setup(); Serial.printf("[strom] light ready in %lu ms\n", (unsigned long)(millis() - now)); }
        else if (F) fx_draw(now);
    }
}

void release_all() {
    if (s_canvas) { lv_obj_del(s_canvas); s_canvas = nullptr; }
    if (s_pix)  { heap_caps_free(s_pix);  s_pix = nullptr; }
    if (s_base) { heap_caps_free(s_base); s_base = nullptr; }
    if (F)      { heap_caps_free(F); F = nullptr; }
    s_undo = 0;
}

}  // namespace

namespace stromview {

void init() {
    void *mem = heap_caps_calloc(1, sizeof(Shared), MALLOC_CAP_SPIRAM);
    if (mem) S = new (mem) Shared();
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    s_timer = lv_timer_create(tick_cb, FRAME_MS, nullptr);
}

lv_obj_t *screen() { return s_scr; }

void onEnter() {
    if (!S) return;
    const size_t px = (size_t)SCR * SCR;
    s_pix  = (lv_color_t *)heap_caps_malloc(px * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_base = (lv_color_t *)heap_caps_malloc(px * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    // Germany's outline never changes, so its 217 KB of PSRAM is built once and kept: building it
    // was most of the half second the page took to open.
    const bool needMask = !s_mask;
    if (needMask) s_mask = (uint8_t *)heap_caps_malloc(px, MALLOC_CAP_SPIRAM);
    if (!s_pix || !s_base || !s_mask) { release_all(); diag::log("strom: no PSRAM"); return; }
    const uint32_t t0 = millis();
    if (needMask) build_mask();
    s_fxWanted = true;
    s_canvas = lv_canvas_create(s_scr);
    lv_canvas_set_buffer(s_canvas, s_pix, SCR, SCR, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(s_canvas);
    lv_obj_move_background(s_canvas);
    build_labels();
    s_page = 0;
    portENTER_CRITICAL(&s_mux);
    S->view = S->pub; s_viewSeq = s_seq;
    portEXIT_CRITICAL(&s_mux);
    const uint32_t now = millis();
    s_fig = figures(S->view, now);
    s_lastStaleCheck = now;
    build_base();
    set_texts();
    start_anim(Pose());                               // grow in: ring from 12 o'clock, markers from the scales' start
    s_active = true;
    frame(now);
    Serial.printf("[strom] page built in %lu ms\n", (unsigned long)(millis() - t0));
}

void onExit() {
    s_active = false;
    s_anim = false;
    delete_labels();
    release_all();
}

void onTurn(int delta) {
    if (!S || !s_active || !delta) return;
    s_page ^= 1;                                       // every detent, either way: the other page
    set_texts();
    s_dirty = true; s_fxAmp = 0;
}

void setShown(bool shown) { s_shown = shown; }

bool fetchWanted() {
    if (!S || !s_shown || !s_active) return false;
    return !s_lastTry || millis() - s_lastTry >= STROM_REFRESH_MS;
}

void fetch() {
    if (!S) return;
    s_lastTry = millis();
    s_tried = true;
    Data &w = S->work;
    portENTER_CRITICAL(&s_mux);
    w = S->pub;                                        // what one source does not answer stays as it was
    portEXIT_CRITICAL(&s_mux);
    bool any = false;
    NetTlsPermit tls;
    uint8_t *body = nullptr; size_t len = 0;
    // 1. stromnetz-live: frequency, load, trade, CO2 (about 1 KB).
    if (net_fetch_psram(STROM_HA_URL, ADSB_USER_AGENT, &body, &len, 16384, 6000, 12000)) {
        JsonDocument doc;
        const DeserializationError e = deserializeJson(doc, (const char *)body, len);
        heap_caps_free(body); body = nullptr;
        if (!e && !doc["freq_hz"].isNull()) {
            w.hz = doc["freq_hz"] | w.hz;
            w.load = doc["load_gw"] | w.load;
            w.trade = doc["net_trade_gw"] | w.trade;
            w.gen = doc["generation_gw"] | w.gen;
            w.share = doc["renewable_share_gen_pct"] | w.share;
            w.co2 = doc["co2_g_kwh"] | w.co2;
            w.ha = true; w.haAt = millis(); any = true;
        } else Serial.printf("[strom] stromnetz-live: %s\n", e ? e.c_str() : "no frequency");
    }
    // 2. Energy-Charts: the public net generation by source, today so far.
    const time_t now = time(nullptr);
    if (now > 1700000000) {
        // Today's figures, about 5 KB. A start/end window of the last six hours is smaller, but
        // the server left it unanswered for over 40 s on 2026-12-27 while this answered at once.
        char url[200];
        snprintf(url, sizeof(url), "%s?country=de", STROM_EC_URL);
        if (net_fetch_psram(url, ADSB_USER_AGENT, &body, &len, 65536, 6000, 15000)) {
            JsonDocument doc;
            const DeserializationError e = deserializeJson(doc, (const char *)body, len);
            heap_caps_free(body); body = nullptr;
            JsonArrayConst ts = doc["unix_seconds"].as<JsonArrayConst>();
            JsonArrayConst types = doc["production_types"].as<JsonArrayConst>();
            // The newest quarter hour that has all five big sources. Wind alone is not enough: on
            // 2027-01-02 it was there an hour and a quarter before coal and gas, those counted as
            // nothing, and the page said 99 % renewable where 65 % was true. At night solar is 0, not
            // missing. With no whole quarter yet, just after midnight, the earlier figures stay.
            static const char *const MUST[] = { "Wind onshore", "Solar", "Fossil brown coal / lignite", "Fossil hard coal", "Fossil gas" };
            JsonArrayConst big[5];
            for (JsonObjectConst pt : types)
                for (int k = 0; k < 5; ++k) if (!strcmp(pt["name"] | "", MUST[k])) big[k] = pt["data"].as<JsonArrayConst>();
            int last = (int)ts.size() - 1;
            for (; last >= 0; --last) {
                bool whole = true;
                for (int k = 0; k < 5 && whole; ++k) whole = !big[k][last].isNull();
                if (whole) break;
            }
            if (!e && last >= 0 && last < (int)ts.size()) {
                float src[NSRC] = {};
                for (JsonObjectConst pt : types) {
                    const char *n = pt["name"] | "";
                    int k = -1;
                    if (!strcmp(n, "Wind onshore") || !strcmp(n, "Wind offshore")) k = 0;
                    else if (!strcmp(n, "Solar")) k = 1;
                    else if (!strcmp(n, "Biomass")) k = 2;
                    else if (!strcmp(n, "Hydro Run-of-River") || !strcmp(n, "Hydro water reservoir")) k = 3;
                    else if (!strcmp(n, "Fossil brown coal / lignite")) k = 4;
                    else if (!strcmp(n, "Fossil hard coal")) k = 5;
                    else if (!strcmp(n, "Fossil gas")) k = 6;
                    else if (!strcmp(n, "Fossil oil") || !strcmp(n, "Fossil coal-derived gas") || !strcmp(n, "Others") ||
                             !strcmp(n, "Waste") || !strcmp(n, "Hydro pumped storage") || !strcmp(n, "Geothermal")) k = 7;
                    if (k < 0) continue;                 // load, trade, storage pumping, shares: not generation
                    JsonArrayConst v = pt["data"].as<JsonArrayConst>();
                    if (last < (int)v.size() && !v[last].isNull()) src[k] += fmaxf(0, v[last].as<float>()) / 1000.0f;
                }
                memcpy(w.src, src, sizeof(src));
                w.mixUnix = ts[last] | 0u;
                w.mix = true; any = true;
                float ren = 0, all = 0;
                for (int i = 0; i < NSRC; ++i) { all += src[i]; if (i < NREN) ren += src[i]; }
                Serial.printf("[strom] quarter %d of %d, %.1f of %.1f GW renewable\n", last + 1, (int)ts.size(), ren, all);
            } else Serial.printf("[strom] energy-charts: %s\n", e ? e.c_str() : "no whole quarter hour yet");
        }
    }
    if (any) {
        portENTER_CRITICAL(&s_mux);
        S->pub = w; s_seq = s_seq + 1;
        portEXIT_CRITICAL(&s_mux);
    } else {
        portENTER_CRITICAL(&s_mux);
        s_seq = s_seq + 1;                             // nothing new, but "loading" is now "not answering"
        portEXIT_CRITICAL(&s_mux);
    }
    Serial.printf("[strom] %s: %.3f Hz, load %.1f GW, mix %s\n", any ? "updated" : "no answer", w.hz, w.load, w.mix ? "yes" : "no");
}

}  // namespace stromview
