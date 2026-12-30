#include "page_slide.h"
#include "app_shell.h"
#include "config.h"
#include "display.h"
#include "input_router.h"
#include "radar_fx.h"
#include "theme_style.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <atomic>
#include <math.h>
#include <string.h>

LV_FONT_DECLARE(font_de_28);

namespace page_slide {
namespace {

constexpr int W = SCREEN_W, H = SCREEN_H, CX = SCREEN_CX, CY = SCREEN_CY;
constexpr int BAND = display::BAND_ROWS;
constexpr size_t PX_BYTES = (size_t)W * H * 2;
constexpr float DEG = (float)M_PI / 180.0f;

void *psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

// ---- the kept pictures ------------------------------------------------------------------
//
// Two blocks, taken once at the start so that they lie beside everything else and never leave
// a hole in the memory the apps need in big pieces. The weather radar is the tight one: it
// wants several pieces of 434 KB, and with the pictures in the middle of it the rain stopped
// loading (2.49.0-t4). So the big block goes back before it opens, and the small one, which
// stays, always has room for the pages on either side of it.
// A small QOI-style code for RGB565: repeats, recently seen colours, small steps.
constexpr size_t   BLOCK[2] = { 512 * 1024, 640 * 1024 };
constexpr uint32_t BESIDE_RADAR = 280 * 1024;         // of the small block, for those two pages
struct Pic { int app, blk; uint32_t at, len; };
uint8_t *s_block[2] = { nullptr, nullptr };
bool     s_home[2] = { false, false };                // still where begin() put it
uint32_t s_used[2] = { 0, 0 };
Pic      s_pics[24];
int      s_picN = 0;

bool besideRadar(int app) { return abs(app - app_shell::APP_WEATHER) == 1; }

inline uint32_t hash565(uint16_t p) { return (p ^ (p >> 5) ^ (p >> 11)) & 63; }

__attribute__((optimize("O3")))
size_t encode(const uint16_t *src, uint8_t *out, size_t cap) {
    uint16_t seen[64] = {}, prev = 0;
    uint8_t *o = out, *end = out + cap - 4;
    int run = 0;
    for (int y = 0; y < H; ++y) {
        const int dy = y - CY, half = (int)sqrtf((float)max(0, 234 * 234 - dy * dy));
        for (int x = max(0, CX - half); x < min(W, CX + half); ++x) {
            const uint16_t p = src[y * W + x];
            if (p == prev) { if (++run == 62) { if (o >= end) return 0; *o++ = 0xC0 | 61; run = 0; } continue; }
            if (o >= end) return 0;
            if (run) { *o++ = (uint8_t)(0xC0 | (run - 1)); run = 0; }
            const uint32_t h = hash565(p);
            if (seen[h] == p) { *o++ = (uint8_t)h; prev = p; continue; }
            seen[h] = p;
            const int r = (p >> 11) - (prev >> 11), g = ((p >> 5) & 63) - ((prev >> 5) & 63), b = (p & 31) - (prev & 31);
            if (r >= -2 && r < 2 && g >= -2 && g < 2 && b >= -2 && b < 2)
                *o++ = (uint8_t)(0x40 | ((r + 2) << 4) | ((g + 2) << 2) | (b + 2));
            else if (g >= -32 && g < 32 && r >= -8 && r < 8 && b >= -8 && b < 8) {
                *o++ = (uint8_t)(0x80 | (g + 32)); *o++ = (uint8_t)(((r + 8) << 4) | (b + 8));
            } else { *o++ = 0xFE; *o++ = (uint8_t)p; *o++ = (uint8_t)(p >> 8); }
            prev = p;
        }
    }
    if (run) *o++ = (uint8_t)(0xC0 | (run - 1));
    return (size_t)(o - out);
}

__attribute__((optimize("O3")))
void decode(const uint8_t *in, uint16_t *dst) {
    uint16_t seen[64] = {}, p = 0;
    int run = 0;
    memset(dst, 0, PX_BYTES);
    for (int y = 0; y < H; ++y) {
        const int dy = y - CY, half = (int)sqrtf((float)max(0, 234 * 234 - dy * dy));
        for (int x = max(0, CX - half); x < min(W, CX + half); ++x) {
            if (run) { --run; dst[y * W + x] = p; continue; }
            const uint8_t c = *in++;
            if (c < 0x40) p = seen[c];
            else if (c < 0x80) {
                p = (uint16_t)((((p >> 11) + ((c >> 4) & 3) - 2) << 11) | ((((p >> 5) & 63) + ((c >> 2) & 3) - 2) << 5) | ((p & 31) + (c & 3) - 2));
                seen[hash565(p)] = p;
            } else if (c < 0xC0) {
                const uint8_t d = *in++;
                p = (uint16_t)((((p >> 11) + (d >> 4) - 8) << 11) | ((((p >> 5) & 63) + (c & 63) - 32) << 5) | ((p & 31) + (d & 15) - 8));
                seen[hash565(p)] = p;
            } else if (c == 0xFE) { p = (uint16_t)(in[0] | (in[1] << 8)); in += 2; seen[hash565(p)] = p; }
            else run = c - 0xC0;
            dst[y * W + x] = p;
        }
    }
}

void dropPic(int i) {
    const int blk = s_pics[i].blk;
    const uint32_t at = s_pics[i].at, len = s_pics[i].len;
    memmove(s_block[blk] + at, s_block[blk] + at + len, s_used[blk] - at - len);
    s_used[blk] -= len;
    for (int k = i; k + 1 < s_picN; ++k) s_pics[k] = s_pics[k + 1];
    --s_picN;
    for (int k = 0; k < s_picN; ++k) if (s_pics[k].blk == blk && s_pics[k].at > at) s_pics[k].at -= len;
}

int findPic(int app) { for (int i = 0; i < s_picN; ++i) if (s_pics[i].app == app) return i; return -1; }

bool tryPic(int app, const uint16_t *src, int blk) {
    if (!s_block[blk]) return false;
    size_t cap = BLOCK[blk];
    if (blk == 0 && !besideRadar(app)) {              // leave the reserved part alone
        uint32_t reserved = 0;
        for (int i = 0; i < s_picN; ++i) if (s_pics[i].blk == 0 && besideRadar(s_pics[i].app)) reserved += s_pics[i].len;
        cap -= BESIDE_RADAR > reserved ? BESIDE_RADAR - reserved : 0;
    }
    if (cap < s_used[blk] + 4096) return false;
    const size_t len = encode(src, s_block[blk] + s_used[blk], cap - s_used[blk]);
    if (!len) return false;
    s_pics[s_picN++] = { app, blk, s_used[blk], (uint32_t)len };
    s_used[blk] += len;
    return true;
}

void keepPic(int app, const uint16_t *src) {
    for (int b = 0; b < 2; ++b)
        if (!s_block[b] && heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > BLOCK[b] + 1700 * 1024 && app_shell::index() != app_shell::APP_WEATHER) {
            s_block[b] = (uint8_t *)psram(BLOCK[b]);
            s_home[b] = false; s_used[b] = 0;
        }
    const int old = findPic(app);
    if (old >= 0) dropPic(old);
    if (s_picN == 24) dropPic(0);
    for (;;) {
        if (tryPic(app, src, 0) || (!besideRadar(app) && tryPic(app, src, 1))) return;
        int k = 0;                                    // the oldest goes, but not the two that are reserved
        while (k < s_picN && (besideRadar(s_pics[k].app) || (besideRadar(app) && s_pics[k].blk != 0))) ++k;
        if (k == s_picN) return;
        dropPic(k);
    }
}

void dropBlock(int b) {
    if (!s_block[b]) return;
    for (int i = s_picN - 1; i >= 0; --i) if (s_pics[i].blk == b) {
        for (int k = i; k + 1 < s_picN; ++k) s_pics[k] = s_pics[k + 1];
        --s_picN;
    }
    heap_caps_free(s_block[b]); s_block[b] = nullptr; s_used[b] = 0;
}

// The neighbour into `dst`: its name, always, over a dimmed picture of it as last seen or over
// black. Showing the name only when there was no picture made the pages look unalike, and a
// page still waiting for its data came in as a dark nothing (owner, 2026-12-29).
void pictureOf(int app, uint16_t *dst) {
    const int i = findPic(app);
    if (i >= 0) {
        decode(s_block[s_pics[i].blk] + s_pics[i].at, dst);
        for (int k = 0; k < W * H; ++k) {                  // three eighths of the light, one behind the name
            const uint16_t p = dst[k];
            if (!p) continue;
            const int off = abs(k / W - CY);
            dst[k] = off < 24 ? (p >> 3) & 0x18E3 : off < 40 ? (p >> 2) & 0x39E7 : (uint16_t)(((p >> 2) & 0x39E7) + ((p >> 3) & 0x18E3));
        }
    } else memset(dst, 0, PX_BYTES);
    lv_obj_t *c = lv_canvas_create(lv_layer_sys());
    lv_obj_add_flag(c, LV_OBJ_FLAG_HIDDEN);
    lv_canvas_set_buffer(c, dst, W, H, LV_IMG_CF_TRUE_COLOR);
    lv_draw_label_dsc_t d; lv_draw_label_dsc_init(&d);
    d.color = lv_color_hex(theme_style::radar().sweepColor);
    d.font = &font_de_28;
    d.align = LV_TEXT_ALIGN_CENTER;
    lv_canvas_draw_text(c, 40, CY - 17, W - 80, &d, app_shell::nameAt(app));
    lv_obj_del(c);
}

// ---- the rim ----------------------------------------------------------------------------
constexpr int RIM = 30;                        // how far the light and the lens reach inwards
struct RimPx { uint16_t ad; int8_t dx, dy; };  // angle (10 bits, clockwise from up) << 6 | depth in half px; pull
struct RimRow { uint32_t at; int16_t a0, a1, b0, b1; };   // columns [a0,a1) and [b0,b1)
RimPx  *s_rim = nullptr;
RimRow *s_rows = nullptr;
bool    s_lens = true;

bool buildRim() {
    if (s_rim) return true;
    s_rows = (RimRow *)psram(sizeof(RimRow) * H);
    if (!s_rows) return false;
    uint32_t n = 0;
    const float Ro = 233.0f, Ri = Ro - RIM;
    for (int y = 0; y < H; ++y) {
        const float dy = (float)(y - CY);
        const float o = Ro * Ro - dy * dy, i = Ri * Ri - dy * dy;
        const int ho = o > 0 ? (int)sqrtf(o) : 0, hi = i > 0 ? (int)sqrtf(i) : 0;
        RimRow &r = s_rows[y];
        r.at = n;
        r.a0 = (int16_t)max(0, CX - ho);
        r.b1 = (int16_t)min(W, CX + ho);
        r.a1 = (int16_t)(hi ? CX - hi : r.b1);
        r.b0 = (int16_t)(hi ? CX + hi : r.b1);
        n += (uint32_t)((r.a1 - r.a0) + (r.b1 - r.b0));
    }
    s_rim = (RimPx *)psram(n * sizeof(RimPx));
    if (!s_rim) { heap_caps_free(s_rows); s_rows = nullptr; return false; }
    RimPx *p = s_rim;
    for (int y = 0; y < H; ++y) {
        const RimRow &r = s_rows[y];
        for (int seg = 0; seg < 2; ++seg)
            for (int x = seg ? r.b0 : r.a0; x < (seg ? r.b1 : r.a1); ++x, ++p) {
                const float dx = (float)(x - CX), dy = (float)(y - CY), rad = sqrtf(dx * dx + dy * dy);
                float a = atan2f(dx, -dy); if (a < 0) a += 2 * (float)M_PI;
                const float depth = constrain(Ro - rad, 0.0f, (float)RIM);
                p->ad = (uint16_t)((((int)(a * (1024.0f / (2 * (float)M_PI))) & 1023) << 6) | min(63, (int)(depth * 2)));
                // Like the ground edge of a lens: the nearer the rim, the further inwards the
                // picture is taken from, so it is stretched outwards and curls up at the edge.
                const float k = 1.0f - depth / RIM, pull = 15.0f * k * k;
                p->dx = (int8_t)lroundf(-dx / max(1.0f, rad) * pull);
                p->dy = (int8_t)lroundf(-dy / max(1.0f, rad) * pull);
            }
    }
    return true;
}

struct Light {
    float focus = 0;       // degrees, where it is brightest
    float amp = 0;         // 0..1
    float base = 0;        // the whole rim, faintly
    float tail = 0;        // how far it trails behind the focus, degrees; the sign is the side
};
struct Rgb { int r, g, b; };
// Light on a rim pixel = colour[angle] * depth + white[angle] * core, red and blue in one word.
struct Shade { uint32_t crb[512], erb[512]; uint8_t cg[512], eg[512], i[512], depth[64], core[64]; };
Shade *s_shadeA = nullptr, *s_shadeB = nullptr;      // one for each task

float *s_sin = nullptr;                        // 512 steps, PSRAM
void shadeOnce(Shade &s) {
    for (int k = 0; k < 512; ++k) s_sin[k] = sinf(k * 2 * (float)M_PI / 512.0f);
    for (int d = 0; d < 64; ++d) {
        const float px = d * 0.5f;
        const float line = px < 2.5f ? 1.0f : expf(-(px - 2.5f) * (px - 2.5f) / 14.0f);
        const float glow = expf(-px / 10.0f) * (1.0f - px / 32.0f);
        s.depth[d] = (uint8_t)(255 * min(1.0f, 0.75f * line + 0.85f * glow));
        s.core[d]  = (uint8_t)(240 * line * s.depth[d] / 255);
    }
}

void shade(Shade &s, const Light &l) {
    // The owner's choice of 2026-12-29, the same in every design: a white core between royal
    // blue and an orange edge. One runs into the other through the white, never through grey.
    static const float BLUE[3] = { 24, 92, 255 }, PALE[3] = { 206, 200, 255 }, WARM[3] = { 255, 96, 30 };
    const float tail = fabsf(l.tail);
    const int t1 = (int)(millis() * 0.171f) & 511, t2 = (int)(millis() * 0.291f) & 511;
    for (int k = 0; k < 512; ++k) {
        const float th = k * (360.0f / 512.0f);
        float d = fmodf(th - l.focus + 540.0f + 720.0f, 360.0f) - 180.0f;     // signed distance from the focus
        if (l.tail < 0) d = -d;                                              // now "behind" is always negative
        const float w = d < 0 ? 36.0f + tail : 36.0f;
        const float e = d * d / (w * w), main = e > 7 ? 0.0f : expf(-e);
        const float drift = 0.5f + 0.5f * s_sin[(k * 3 + t1) & 511] * s_sin[(k * 2 - t2) & 511];
        const float v = l.amp * (0.92f * main) + l.base * (0.25f + 0.35f * drift);
        s.i[k] = (uint8_t)(255 * constrain(v, 0.0f, 1.0f));
        const float hot = constrain(main * 1.15f - (d < 0 ? -d / (tail + 60.0f) : 0.0f), 0.0f, 1.0f), lit = s.i[k] / 255.0f;
        // Blue behind the focus and orange ahead of it; far from it one orange stretch drifts
        // slowly through the blue.
        const float far = constrain(0.30f + 0.75f * s_sin[(k * 2 + t1) & 511], 0.0f, 1.0f);
        const float near = constrain(0.5f + d / 70.0f, 0.0f, 1.0f);
        const float m = near * main + far * (1.0f - main);
        const float *u = m < 0.5f ? BLUE : PALE, *v2 = m < 0.5f ? PALE : WARM;
        const float f = m < 0.5f ? m * 2 : m * 2 - 1;
        const float r = u[0] + (v2[0] - u[0]) * f, g = u[1] + (v2[1] - u[1]) * f, b = u[2] + (v2[2] - u[2]) * f;
        const Rgb white = { 255, 252, 255 };
        s.crb[k] = ((uint32_t)(r * lit) << 16) | (uint32_t)(b * lit);
        s.cg[k] = (uint8_t)(g * lit);
        s.erb[k] = ((uint32_t)((white.r - r) * hot * lit) << 16) | (uint32_t)((white.b - b) * hot * lit);
        s.eg[k] = (uint8_t)((white.g - g) * hot * lit);
    }
}

const uint8_t DITH[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };

// What the glass shows without the rim: page A shifted by `o` with page B beside it.
struct Scene { const uint16_t *a, *b; int o; };
inline uint16_t at(const Scene &s, int x, int y) {
    const int sx = x + s.o;
    if ((unsigned)sx < (unsigned)W) return s.a[y * W + sx];
    if (!s.b) return 0;
    return s.b[y * W + (sx < 0 ? sx + W : sx - W)];
}

__attribute__((optimize("O3")))
void rimSeg(const Scene &s, const Shade &sh, int y, int x0, int x1, const RimPx *p, uint16_t *out, int lens) {
    const uint8_t *dith = DITH[y & 3];
    for (int x = x0; x < x1; ++x, ++p, ++out) {
        const uint32_t depth = p->ad & 63, k = p->ad >> 7;
        // `out` already holds the picture; only bent pixels are fetched again.
        uint16_t c = *out;
        if (lens && (p->dx | p->dy)) c = at(s, x + ((p->dx * lens) >> 8), y + ((p->dy * lens) >> 8));
        const uint32_t D = sh.depth[depth];
        if (sh.i[k] * D > 511) {
            const uint32_t K = sh.core[depth];
            const uint32_t rb = sh.crb[k] * D + sh.erb[k] * K, gg = sh.cg[k] * D + sh.eg[k] * K;
            const uint32_t d = dith[x & 3];
            uint32_t r = ((c >> 8) & 0xF8) + (rb >> 24) + d, g = ((c >> 3) & 0xFC) + (gg >> 8) + (d >> 1),
                     b = ((c << 3) & 0xF8) + ((rb >> 8) & 255) + d;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            c = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
        *out = c;
    }
}

inline void swapRow(uint16_t *p, int n) {
    uint32_t *q = (uint32_t *)p;                 // rows start on even columns, so always aligned
    for (int i = 0; i < n / 2; ++i) { const uint32_t v = q[i]; q[i] = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu); }
}

TaskHandle_t s_orbit = nullptr;               // the helper on core 0
uint16_t *s_snap = nullptr;                    // a copy of what goes to the glass, for snap()

// One whole frame: the pages, the lens, the light.
struct Job { const Scene *s; int lens, y0; uint16_t *d; } s_job;
std::atomic<bool> s_jobBusy { false }, s_fnBusy { false };
void (*s_fn)(void *) = nullptr;
void *s_fnArg = nullptr;
bool s_orbiting = false;

__attribute__((optimize("O3")))
void bandOut(const Scene &s, int lens, int y0, uint16_t *d) {
    const int rows = min(BAND / 2, H - y0), o = s.o;
    for (int y = y0; y < y0 + rows; ++y, d += W) {
        const uint16_t *a = s.a + y * W, *b = s.b ? s.b + y * W : nullptr;
        if (o >= 0) {
            memcpy(d, a + o, (size_t)(W - o) * 2);
            if (o) { if (b) memcpy(d + W - o, b, (size_t)o * 2); else memset(d + W - o, 0, (size_t)o * 2); }
        } else {
            memcpy(d - o, a, (size_t)(W + o) * 2);
            if (b) memcpy(d, b + W + o, (size_t)-o * 2); else memset(d, 0, (size_t)-o * 2);
        }
        const RimRow &r = s_rows[y];
        const RimPx *p = s_rim + r.at;
        rimSeg(s, *s_shadeA, y, r.a0, r.a1, p, d + r.a0, lens);
        rimSeg(s, *s_shadeA, y, r.b0, r.b1, p + (r.a1 - r.a0), d + r.b0, lens);
        if (s_snap) memcpy(s_snap + y * W, d, W * 2);
        swapRow(d, W);
    }
}

// Strips are computed in pairs, one on each core, while the pair before is on the wire.
void renderAll(const Scene &s, const Light &l, int lens) {
    shade(*s_shadeA, l);
    constexpr int STRIP = BAND / 2;
    int k = 0;
    for (int y0 = 0; y0 < H; y0 += 2 * STRIP, k ^= 2) {
        const bool two = y0 + STRIP < H;
        if (two && s_orbit) {
            s_job = { &s, lens, y0 + STRIP, display::slot(k + 1) };
            s_jobBusy.store(true, std::memory_order_release);
            xTaskNotifyGive(s_orbit);
        }
        bandOut(s, lens, y0, display::slot(k));
        display::slotPush(display::slot(k), 0, y0, W, min(STRIP, H - y0));
        if (!two) break;
        if (s_orbit) while (s_jobBusy.load(std::memory_order_acquire)) { }
        else bandOut(s, lens, y0 + STRIP, display::slot(k + 1));
        display::slotPush(display::slot(k + 1), 0, y0 + STRIP, W, min(STRIP, H - y0 - STRIP));
    }
    display::bandEnd();
}

// Only the rim, over a page that stands still.
void renderRim(const Scene &s, Shade &sh, const Light &l, int lens, int band) {
    shade(sh, l);
    for (int y0 = 0; y0 < H; y0 += band) {
        const int rows = min(band, H - y0);
        for (int seg = 0; seg < 2; ++seg) {
            int x0 = W, x1 = 0;
            for (int y = y0; y < y0 + rows; ++y) {
                const RimRow &r = s_rows[y];
                const int a = seg ? r.b0 : r.a0, b = seg ? r.b1 : r.a1;
                if (a < b) { x0 = min(x0, a); x1 = max(x1, b); }
            }
            if (x0 >= x1) continue;
            x0 &= ~1; x1 = min(W, (x1 + 1) & ~1);
            const int w = x1 - x0;
            uint16_t *d = display::bandBuffer();
            for (int y = y0; y < y0 + rows; ++y, d += w) {
                const RimRow &r = s_rows[y];
                for (int x = x0; x < x1; ++x) d[x - x0] = at(s, x, y);
                const RimPx *p = s_rim + r.at;
                if (seg) rimSeg(s, sh, y, r.b0, r.b1, p + (r.a1 - r.a0), d + r.b0 - x0, lens);
                else     rimSeg(s, sh, y, r.a0, r.a1, p, d + r.a0 - x0, lens);
                swapRow(d, w);
            }
            display::bandPush(x0, y0, w, rows);
        }
    }
    display::bandEnd();
}

// ---- the light that runs while the page loads -------------------------------------------
//
// Loading holds the loop task, so this runs on the other core. LVGL draws into
// display::frame() meanwhile and never touches the panel, so the bus has one user.
StaticTask_t s_orbitTcb;
SemaphoreHandle_t s_orbitDone = nullptr;
volatile bool s_orbitStop = false;
Scene s_orbitScene;

// Leafing on (3.1.0). A page used to be loaded as soon as it had slid in, and until it was there
// (0.4 to 2 s) the glass was deaf. Now it rests as a picture for a moment first: a finger that
// lands meanwhile takes that picture and pulls the next one in, and only the page somebody stops
// at is loaded. While one loads, the other core keeps reading the glass.
constexpr uint32_t REST_MS = 300, REST_ON_MS = 450;   // the second once somebody is leafing
int  s_at = -1;                        // the page on the glass as a picture only; -1 = the real one
bool s_landed = false;                 // a finger is down and its stroke is still to be handled
volatile int s_queued = 0;             // a swipe that came and went while a page loaded
volatile bool s_listen = false;        // loading: the rim's task reads the glass
int here() { return s_at >= 0 ? s_at : app_shell::index(); }
Light s_orbitLight;
float s_orbitDir = 1;
uint16_t *s_orbitBuf[2] = { nullptr, nullptr };
constexpr int ORBIT_BAND = 2;          // the rim is thin: these stay small and are taken once, or they break up internal RAM

void orbitTask(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (s_jobBusy.load(std::memory_order_acquire)) {
            bandOut(*s_job.s, s_job.lens, s_job.y0, s_job.d);
            s_jobBusy.store(false, std::memory_order_release);
            continue;
        }
        if (s_fnBusy.load(std::memory_order_acquire)) {
            s_fn(s_fnArg);
            s_fnBusy.store(false, std::memory_order_release);
            continue;
        }
        uint32_t last = millis();
        const uint32_t t0 = last;
        while (!s_orbitStop) {
            const uint32_t now = millis();
            const float dt = (now - last) / 1000.0f; last = now;
            // One quick lap on arrival, then a calm one for as long as it takes.
            const float speed = now - t0 < 420 ? 760.0f : 300.0f;
            s_orbitLight.focus = fmodf(s_orbitLight.focus + s_orbitDir * speed * dt + 360.0f, 360.0f);
            s_orbitLight.tail = s_orbitDir * 70.0f;
            s_orbitLight.amp += (0.9f - s_orbitLight.amp) * min(1.0f, dt * 8);
            renderRim(s_orbitScene, *s_shadeB, s_orbitLight, 0, ORBIT_BAND);
            if (s_listen) {                              // the loop task is busy: nobody else is on the I2C bus
                const touch_swipe::Result q = touch_swipe::poll(millis());
                if (q == touch_swipe::NEXT) s_queued = 1;
                else if (q == touch_swipe::PREV) s_queued = -1;
            }
            const uint32_t took = millis() - now;
            vTaskDelay(pdMS_TO_TICKS(took < 28 ? 30 - took : 2));
        }
        xSemaphoreGive(s_orbitDone);
    }
}

bool orbitStart(const uint16_t *page, const Light &l, float dir) {
    if (!s_orbit) return false;
    if (!s_orbitBuf[0] || !s_orbitBuf[1]) return false;
    display::bandBuffers(s_orbitBuf[0], s_orbitBuf[1]);
    s_orbitScene = { page, nullptr, 0 };
    s_orbitLight = l; s_orbitDir = dir;
    s_orbitStop = false;
    s_orbiting = true;
    xTaskNotifyGive(s_orbit);
    return true;
}
void orbitEnd() {
    s_orbitStop = true;
    xSemaphoreTake(s_orbitDone, portMAX_DELAY);
    s_orbiting = false;
    display::bandBuffers(nullptr, nullptr);
}

// ---- the change itself ------------------------------------------------------------------
struct Fps { uint32_t n = 0, t0 = 0, last = 0, worst = 0;
    void tick() { const uint32_t t = millis(); if (!n) t0 = t; else worst = max(worst, t - last); last = t; ++n; }
    uint32_t rate() const { return n > 1 && last > t0 ? (n - 1) * 1000 / (last - t0) : 0; } };

float angleOf(int x, int y) {
    float a = atan2f((float)(x - CX), (float)(CY - y)) / DEG;
    return a < 0 ? a + 360.0f : a;
}
float turn(float from, float to) { return fmodf(to - from + 540.0f, 360.0f) - 180.0f; }

// The page has arrived as a picture. Rest there for a moment, unless `now`; if no finger wants it
// further, make it real behind the picture and dissolve into it.
void arrive(int idx, uint16_t *pic, Light l, float dir, bool now = false) {
    const uint32_t t0 = millis();
    const bool first = s_at < 0;
    if (!s_landed || first) {
        const bool lit = !s_landed && orbitStart(pic, l, dir);
        if (first) {                                        // display::frame() still holds the page we came from
            radar_fx::thaw(false);
            keepPic(app_shell::index(), display::frame());
        }
        s_at = idx;
        while (!now && !s_landed && millis() - t0 < (first ? REST_MS : REST_ON_MS)) {
            feedLoopWDT();
            if (touch_swipe::poll(millis()) == touch_swipe::TOUCH) s_landed = true;
            else delay(2);
        }
        if (lit) { orbitEnd(); l = s_orbitLight; }
    }
    s_at = idx;
    if (s_landed) { memcpy(display::frame(), pic, PX_BYTES); return; }   // the next stroke starts from the picture
    const uint32_t t1 = millis();
    const bool orbit = orbitStart(pic, l, dir);
    s_queued = 0; s_listen = orbit;
    const int from = app_shell::index();
    display::absorb(true);
    app_shell::open(idx);
    s_at = -1;
    if (idx == from) lv_obj_invalidate(lv_scr_act());       // all the way round, or back: LVGL has nothing new to draw
    // Pages that finish their art on a timer get two rounds of it, with the drawing held back:
    // each round used to paint the whole page, three times in all.
    lv_timer_t *paint = lv_disp_get_default()->refr_timer;
    if (paint) lv_timer_pause(paint);
    for (int i = 0; i < 2; ++i) lv_timer_handler();
    if (paint) lv_timer_resume(paint);
    const uint32_t tp = millis();
    lv_refr_now(NULL);
    const uint32_t t2 = millis();
    if (orbit) {
        orbitEnd();
        l = s_orbitLight;
    }
    s_listen = false;
    int fx, fy;
    s_landed = !s_queued && touch_swipe::finger(fx, fy, fx, fy);
    // Dissolve in place: the picture walks towards the live page, the light goes out.
    const uint16_t *live = display::frame();
    for (int k = s_landed || s_queued ? 5 : 1; k <= 5; ++k) {
        if (k < 5 && touch_swipe::poll(millis()) == touch_swipe::TOUCH) { s_landed = true; k = 5; }
        const uint32_t w = k == 5 ? 32 : (uint32_t)k * 32 / 5;
        if (w == 32) memcpy(pic, live, PX_BYTES);
        else {
            const uint32_t step = 32 / (6 - k);             // of what is left
            for (int i = 0; i < W * H; ++i) {
                const uint32_t a = pic[i], b = live[i];
                if (a == b) continue;
                const uint32_t x = (a | (a << 16)) & 0x07E0F81Fu, z = (b | (b << 16)) & 0x07E0F81Fu;
                const uint32_t m = ((((z - x) * step) >> 5) + x) & 0x07E0F81Fu;
                pic[i] = (uint16_t)(m | (m >> 16));
            }
        }
        l.amp *= 0.62f; l.base *= 0.5f;
        l.focus += dir * 14.0f;
        if (k == 5) l.amp = l.base = 0;
        renderAll({ pic, nullptr, 0 }, l, 0);
    }
    display::absorb(false);
    Serial.printf("[slide] rested %lu ms, page ready %lu ms (paint %lu)%s, pictures %d/%u KB\n",
                  (unsigned long)(t1 - t0), (unsigned long)(t2 - t1), (unsigned long)(t2 - tp),
                  s_landed ? ", finger waiting" : s_queued ? ", swipe waiting" : "", s_picN, (unsigned)((s_used[0] + s_used[1]) / 1024));
}

bool possible() {
    return s_rim && s_shadeA && s_shadeB && display::rotation() == 0 && display::frame() && input_router::swipeFree();
}

// From `pos` px at `vel` px/s to `goal`, as a damped spring. Runs until it is there.
void settle(Scene s, float pos, float vel, float goal, Light &l, float lens, Fps &fps) {
    uint32_t last = micros();
    const uint32_t t0 = last;
    for (;;) {
        const uint32_t now = micros();
        float dt = min(0.05f, (now - last) / 1e6f); last = now;
        for (; dt > 0; dt -= 0.002f) {
            const float h = min(dt, 0.002f);
            vel += (300.0f * (goal - pos) - 31.0f * vel) * h;
            pos += vel * h;
        }
        const bool done = (fabsf(goal - pos) < 0.7f && fabsf(vel) < 40) || now - t0 > 900000UL;
        s.o = done ? (int)goal : constrain((int)lroundf(pos), -W, W);
        lens *= 0.86f;
        l.focus = fmodf(l.focus + (goal >= 0 ? -1 : 1) * 5.0f + 360.0f, 360.0f);
        if (goal == 0) { l.amp *= 0.8f; l.base *= 0.8f; if (done) l.amp = l.base = 0; }
        renderAll(s, l, done ? 0 : (int)lens);
        fps.tick();
        if (done) return;
        // The next finger is there already: the page jumps the rest of the way.
        if (goal != 0 && touch_swipe::poll(millis()) == touch_swipe::TOUCH) {
            s_landed = true;
            s.o = (int)goal;
            renderAll(s, l, 0);
            return;
        }
    }
}

// Nothing came of it: light out, and the page exactly as it was.
void letGo(Light l) {
    for (int k = 0; k < 4 && l.amp > 0.05f; ++k) {
        l.amp *= 0.55f; l.base *= 0.5f;
        renderRim({ display::frame(), nullptr, 0 }, *s_shadeA, l, 0, BAND);
    }
    if (!radar_fx::repaint()) display::pushFrame();
}

}   // namespace

void begin() {
    display::scratch();
    for (auto &b : s_orbitBuf) b = (uint16_t *)heap_caps_malloc(W * ORBIT_BAND * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    for (int b = 0; b < 2; ++b) { s_block[b] = (uint8_t *)psram(BLOCK[b]); s_home[b] = s_block[b] != nullptr; }
    s_shadeA = (Shade *)psram(sizeof(Shade));
    s_shadeB = (Shade *)psram(sizeof(Shade));
    s_sin = (float *)psram(512 * sizeof(float));
    if (!s_sin) return;
    if (s_shadeA && s_shadeB) { shadeOnce(*s_shadeA); shadeOnce(*s_shadeB); }
    s_orbitDone = xSemaphoreCreateBinary();
    StackType_t *stack = (StackType_t *)psram(6144);
    if (stack && s_orbitDone) s_orbit = xTaskCreateStaticPinnedToCore(orbitTask, "rim", 6144, nullptr, 2, stack, &s_orbitTcb, 0);
    const uint32_t t = millis();
    const bool ok = buildRim();
    Serial.printf("[slide] rim %s in %lu ms\n", ok ? "ready" : "FAILED", (unsigned long)(millis() - t));
}

bool help(void (*fn)(void *), void *arg) {
    if (!s_orbit || s_orbiting) return false;
    s_fn = fn; s_fnArg = arg;
    s_fnBusy.store(true, std::memory_order_release);
    xTaskNotifyGive(s_orbit);
    return true;
}
void helpDone() { while (s_fnBusy.load(std::memory_order_acquire)) { } }

void setLens(bool on) { s_lens = on; }

bool snap(uint16_t *dst, int pos, int focus) {
    const int idx = pos ? app_shell::neighbour(pos) : -1;
    if (!possible()) return false;
    uint16_t *pic = idx >= 0 ? display::scratch() : nullptr;
    radar_fx::freeze();
    if (pic) pictureOf(idx, pic);
    Light l; l.focus = (float)focus; l.amp = 1; l.base = 0.35f + 0.4f * min(1.0f, abs(pos) / 120.0f); l.tail = 30;
    s_snap = dst;
    const uint32_t t = micros();
    renderAll({ display::frame(), pic, constrain(pos, -W, W) }, l, s_lens ? (int)(90 + 166 * min(1.0f, abs(pos) / 120.0f)) : 0);
    Serial.printf("[slide] one frame %lu us\n", (unsigned long)(micros() - t));
    s_snap = nullptr;
    radar_fx::thaw(true);
    if (!radar_fx::active()) display::pushFrame();
    return true;
}

void makeRoom(size_t need) {
    for (int b = 1; b >= 0; --b)
        if (s_block[b] && heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < need) {
            Serial.printf("[slide] block %d given back (%u KB free, %u wanted)\n", b,
                          (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024), (unsigned)(need / 1024));
            dropBlock(b);
        }
}
void beforeRadar() {
    dropBlock(1);
    if (!s_home[0]) dropBlock(0);
}

namespace {
bool oneStep(int dir) {
    const int idx = app_shell::neighbour(dir, here());
    if (idx < 0) return false;
    uint16_t *pic = display::scratch();
    if (!pic) return false;
    radar_fx::freeze();
    pictureOf(idx, pic);
    Light l; l.focus = dir > 0 ? 90 : 270; l.amp = 0.8f; l.base = 0.5f;
    Fps fps;
    settle({ display::frame(), pic, 0 }, 0, dir * 500.0f, (float)(dir * W), l, s_lens ? 256 : 0, fps);
    Serial.printf("[slide] step: %lu frames, %lu fps, slowest %lu ms\n", (unsigned long)fps.n, (unsigned long)fps.rate(), (unsigned long)fps.worst);
    arrive(idx, pic, l, dir > 0 ? -1 : 1);
    return true;
}

touch_swipe::Result oneStroke() {
    using namespace touch_swipe;
    int x0, y0, x, y;
    finger(x0, y0, x, y);
    Light l; l.focus = angleOf(x, y);
    Result r = NONE;
    const uint32_t t0 = millis();
    uint32_t last = t0;
    bool drag = false;
    // On a radar the beam keeps turning under a finger that only taps, and the rim stays dark
    // until the page really moves: both draw the same edge, and a tap on an aircraft stopped the
    // beam for as long as the finger was down, plus a whole new picture after it.
    const bool beam = radar_fx::active();
    // A page with a ring to touch (Strompreis) gets the finger that lands on it and follows it, or
    // rests on it. One that leaves it towards the middle is an ordinary swipe.
    bool ring = s_at < 0 && input_router::ringAt(x0, y0);
    const bool dark = beam || ring;                      // no light under this finger
    int moved = 0;
    // 1. The finger rests or has not decided: the rim wakes up under it.
    for (;;) {
        feedLoopWDT();
        r = poll(millis());
        if (!finger(x0, y0, x, y)) break;
        const int dx = x - x0, dy = y - y0;
        const uint32_t now = millis();
        moved = max(moved, max(abs(dx), abs(dy)));
        if (ring && (moved >= 12 || now - t0 > 250)) {
            const int rx = x0 - W / 2, ry = y0 - H / 2;
            if (moved < 12 || abs(dx * ry - dy * rx) >= abs(dx * rx + dy * ry)) return RING;
            ring = false;
        }
        if (abs(dx) >= 14 && abs(dx) * 10 >= abs(dy) * 14) { drag = true; break; }
        if (!ring && s_at < 0 && moved <= TOUCH_HOLD_PX && now - t0 >= TOUCH_HOLD_MS) {
            if (!dark) letGo(l);
            return HOLD;
        }
        if (now - t0 > 900) break;                       // resting, or the Orb is being carried
        if (dark) { l.focus = angleOf(x, y); radar_fx::keepUp(); delay(1); continue; }
        const float dt = (now - last) / 1000.0f; last = now;
        l.amp += (0.75f - l.amp) * min(1.0f, dt * 9);
        l.base += (0.25f - l.base) * min(1.0f, dt * 6);
        l.focus = fmodf(l.focus + turn(l.focus, angleOf(x, y)) * 0.4f + 360.0f, 360.0f);
        renderRim({ display::frame(), nullptr, 0 }, *s_shadeA, l, 0, BAND);
    }
    if (!drag) {
        if (r == NEXT || r == PREV) { if (oneStep(r == NEXT ? 1 : -1)) return NONE; }   // quicker than the first look
        if (!dark) letGo(l);
        return r == TAP || r == MENU ? r : NONE;
    }

    // 2. The page is on the finger.
    uint16_t *pic = display::scratch();
    if (!pic) {                                          // no memory: the plain change, on lifting
        while (finger(x0, y0, x, y)) { feedLoopWDT(); r = poll(millis()); delay(5); }
        letGo(l);
        return r;
    }
    radar_fx::freeze();
    int side = 0, idx = -1;
    float pos = 0, lens = 0, vel = 0;
    const int xLock = x0 + (x > x0 ? 14 : -14);
    Fps fps;
    int lastX = x; uint32_t lastXAt = millis();
    const uint32_t d0 = millis();
    bool gone = false;
    for (;;) {
        feedLoopWDT();
        r = poll(millis());
        int nx = x, ny = y;
        const bool on = finger(x0, y0, nx, ny);
        if (on) { x = nx; y = ny; }
        const float want = (float)(xLock - x);           // to the left: the next page comes in
        if (fabsf(want) > 3 && (want > 0 ? 1 : -1) != side) {
            side = want > 0 ? 1 : -1;
            idx = app_shell::neighbour(side, here());
            if (idx >= 0) pictureOf(idx, pic);
        }
        pos += (want - pos) * 0.65f;
        const uint32_t now = millis();
        if (now - lastXAt >= 30) {
            const float v = (lastX - x) * 1000.0f / (now - lastXAt);
            vel += (v - vel) * 0.6f; lastX = x; lastXAt = now;
        }
        if (!on) { gone = true; break; }
        if (now - d0 > 15000) break;
        const float reach = min(1.0f, fabsf(pos) / 120.0f);
        lens += ((s_lens ? 90 + 166 * reach : 0) - lens) * 0.35f;
        l.amp += (1.0f - l.amp) * 0.25f;
        l.base += (0.35f + 0.4f * reach - l.base) * 0.2f;
        l.focus = fmodf(l.focus + turn(l.focus, angleOf(x, y)) * 0.45f + 360.0f, 360.0f);
        l.tail = constrain(vel * 0.05f, -60.0f, 60.0f);
        Scene s = { display::frame(), idx >= 0 ? pic : nullptr, constrain((int)lroundf(pos), -W, W) };
        renderAll(s, l, (int)lens);
        fps.tick();
    }
    // 3. Let go: on to the next page, or back.
    const bool same = vel * side > 0;
    const bool go = gone && idx >= 0 && ((r == NEXT && side > 0) || (r == PREV && side < 0) ||
                    (fabsf(pos) > W * 0.36f && !(!same && fabsf(vel) > 250)) || (same && fabsf(vel) > 450 && fabsf(pos) > 30));
    const Scene s = { display::frame(), idx >= 0 ? pic : nullptr, 0 };
    settle(s, pos, constrain(vel, -2500.0f, 2500.0f), go ? (float)(side * W) : 0.0f, l, lens, fps);
    Serial.printf("[slide] finger: %s, %lu frames, %lu fps, slowest %lu ms\n", go ? "next page" : "back",
                  (unsigned long)fps.n, (unsigned long)fps.rate(), (unsigned long)fps.worst);
    if (go) arrive(idx, pic, l, side > 0 ? -1 : 1);
    else { radar_fx::thaw(true); if (!radar_fx::active()) display::pushFrame(); }
    return NONE;
}

// Whatever is still waiting: the next finger, a swipe made while a page loaded, or a picture that
// nobody pulled any further and that now has to become its page.
touch_swipe::Result goOn(touch_swipe::Result r) {
    for (;;) {
        if (s_at < 0 && (s_landed || s_queued) && !possible()) { s_landed = false; s_queued = 0; return touch_swipe::NONE; }
        if (s_landed) { s_landed = false; r = oneStroke(); continue; }
        if (s_queued) { const int d = s_queued; s_queued = 0; r = touch_swipe::NONE; oneStep(d); continue; }
        if (s_at < 0) return r;
        uint16_t *pic = display::scratch();
        memcpy(pic, display::frame(), PX_BYTES);
        Light l; l.focus = 0; l.amp = 0.3f; l.base = 0.3f;
        arrive(s_at, pic, l, 1, true);
        if (r == touch_swipe::TAP) r = touch_swipe::NONE;       // it stopped the leafing, it was not for the page
    }
}
}   // namespace

bool step(int dir) {
    if (!dir) return false;
    dir = dir > 0 ? 1 : -1;                              // one page: the distance is worked out from it, and "swipe 380" over USB wrote far outside the picture
    s_at = -1; s_landed = false; s_queued = 0;
    if (!possible() || !oneStep(dir)) return false;
    goOn(touch_swipe::NONE);
    return true;
}

touch_swipe::Result stroke() {
    if (!possible()) return touch_swipe::NONE;
    s_at = -1; s_landed = false; s_queued = 0;
    return goOn(oneStroke());
}

}   // namespace page_slide
