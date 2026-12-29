#include "radio_fx.h"
#include "config.h"
#include "display.h"
#include "page_slide.h"    // help(): the other core
#include "radio.h"
#include "radio_view.h"
#include "theme_style.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <string.h>

namespace radio_fx {
namespace {

constexpr int W = SCREEN_W, H = SCREEN_H, CX = SCREEN_CX, CY = SCREEN_CY;
constexpr int BAND = display::BAND_ROWS;
constexpr uint32_t PERIOD_MS = 33;
constexpr int REACH = 50;                    // the light lives in the outer 50 px
constexpr int RAY_FROM = 22, RAY_MAX = 27;   // the volume ring ends 21 px from the edge
constexpr int BARS = 48;                     // a side, mirrored about the top
constexpr int N = 256, BINS = N / 2;         // the transform; radio::tap gives about 11 kHz
constexpr int BTN_Y = CY + 14, WAVE_R0 = 58, WAVE_R1 = 132;
constexpr uint32_t WAVE_MS = 850, WAVE_GAP_MS = 620;

// Every pixel of the ring carries one number: its place in the table of this frame's light.
constexpr int COMET_D = 12, ANG = 256;       // the outermost px know their angle, for the circling light
constexpr int L_EDGE = 1 + ANG * COMET_D, L_RAY = L_EDGE + RAY_FROM - COMET_D;       // 0 = never lit
constexpr int L_COUNT = L_RAY + BARS * 2 * (RAY_MAX + 4);

struct Row { uint32_t at; int16_t a0, a1, b0, b1; };
// Everything in one PSRAM block, there only while the page shows light.
struct Mem {
    Row      row[H];
    float    re[N], im[N], cosT[N / 2], sinT[N / 2], win[N], mag[BINS];
    int16_t  pcm[N];
    float    level[BARS];
    uint32_t light[L_COUNT], wave[256];       // colours, packed for lit()
    uint8_t  root[(WAVE_R1 + 8) * (WAVE_R1 + 8) / 16 + 2];
};
Mem      *M = nullptr;
uint16_t *s_px = nullptr;                    // for each px of the ring its place in light[]

bool     s_active = false;
uint32_t s_next = 0, s_last = 0, s_waveAt = 0, s_retryAt = 0;
float    s_peak = 1, s_bassAvg = 0, s_loud = 0, s_fade = 0, s_comet = 0, s_cometDeg = 0;
bool     s_waving = false;
int      s_wr = 0;
struct Rgb { int r, g, b; } s_col;

uint32_t s_n = 0, s_us = 0, s_since = 0, s_beats = 0;

void *psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }

bool setup() {
    M = (Mem *)heap_caps_calloc(1, sizeof(Mem), MALLOC_CAP_SPIRAM);
    if (!M) return false;
    uint32_t n = 0;
    const int Ro = 233, Ri = Ro - REACH;
    for (int y = 0; y < H; ++y) {
        const int dy = y - CY, o = Ro * Ro - dy * dy, i = Ri * Ri - dy * dy;
        const int ho = o > 0 ? (int)sqrtf((float)o) : 0, hi = i > 0 ? (int)sqrtf((float)i) : 0;
        Row &r = M->row[y];
        r.at = n;
        r.a0 = (int16_t)max(0, CX - ho); r.b1 = (int16_t)min(W, CX + ho);
        r.a1 = (int16_t)(hi ? CX - hi : r.b1); r.b0 = (int16_t)(hi ? CX + hi : r.b1);
        n += (uint32_t)((r.a1 - r.a0) + (r.b1 - r.b0));
    }
    s_px = (uint16_t *)psram(n * 2);
    if (!s_px) return false;
    for (int y = 0; y < H; ++y) {
        const Row &r = M->row[y];
        uint16_t *p = s_px + r.at;
        for (int seg = 0; seg < 2; ++seg)
            for (int x = seg ? r.b0 : r.a0; x < (seg ? r.b1 : r.a1); ++x, ++p) {
                const float dx = (float)(x - CX), dy = (float)(y - CY);
                float a = atan2f(dx, -dy); if (a < 0) a += 2 * (float)M_PI;
                const int depth = constrain((int)(Ro - sqrtf(dx * dx + dy * dy)), 0, 63);
                const int ang = (int)(a * (1024.0f / (2 * (float)M_PI))) & 1023, side = ang < 512 ? ang : 1023 - ang;
                const int d = depth - RAY_FROM, in = side & 7;            // a ray is 6 of 8 steps wide, the outer two dimmer
                *p = depth < COMET_D ? 1 + (ang * ANG / 1024) * COMET_D + depth
                   : d < 0 ? L_EDGE + depth - COMET_D
                   : side < BARS * 8 && d < RAY_MAX + 4 && in < 6 ? L_RAY + ((side >> 3) * 2 + (in > 0 && in < 5)) * (RAY_MAX + 4) + d
                   : 0;
            }
    }
    for (int i = 0; i < N / 2; ++i) { M->cosT[i] = cosf(2 * (float)M_PI * i / N); M->sinT[i] = -sinf(2 * (float)M_PI * i / N); }
    for (int i = 0; i < N; ++i) M->win[i] = 0.5f - 0.5f * cosf(2 * (float)M_PI * i / (N - 1));
    for (size_t i = 0; i < sizeof(M->root); ++i) M->root[i] = (uint8_t)min(255.0f, sqrtf(i * 16.0f));
    const uint32_t c = theme_style::settings().pageAccent;
    s_col = { (int)(c >> 16 & 255), (int)(c >> 8 & 255), (int)(c & 255) };
    s_peak = 1; s_bassAvg = 0; s_loud = s_fade = s_comet = 0; s_waving = false; s_wr = 0;
    return true;
}

void teardown() {
    heap_caps_free(M); heap_caps_free(s_px);
    M = nullptr; s_px = nullptr;
}

// Radix-2, in place.
__attribute__((optimize("O3")))
void fft() {
    float *re = M->re, *im = M->im;
    for (int i = 1, j = 0; i < N; ++i) {
        int bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { const float t = re[i]; re[i] = re[j]; re[j] = t; }      // im is still all zero
    }
    for (int len = 2; len <= N; len <<= 1) {
        const int half = len / 2, step = N / len;
        for (int i = 0; i < N; i += len)
            for (int k = 0; k < half; ++k) {
                const float c = M->cosT[k * step], s = M->sinT[k * step];
                const float xr = re[i + k + half] * c - im[i + k + half] * s, xi = re[i + k + half] * s + im[i + k + half] * c;
                re[i + k + half] = re[i + k] - xr; im[i + k + half] = im[i + k] - xi;
                re[i + k] += xr; im[i + k] += xi;
            }
    }
}

void listen(float dt, bool sounding, uint32_t now) {
    const bool heard = sounding && radio::tap(M->pcm, N);
    float bass = 0, total = 0;
    if (heard) {
        for (int i = 0; i < N; ++i) { M->re[i] = M->pcm[i] / 32768.0f * M->win[i]; M->im[i] = 0; }
        fft();
        for (int i = 0; i < BINS; ++i) M->mag[i] = sqrtf(M->re[i] * M->re[i] + M->im[i] * M->im[i]);
        bass = M->mag[1] + M->mag[2] + M->mag[3];
    }
    // Quiet stations and loud ones look alike: everything is measured against the loudest of the
    // last few seconds.
    float top = 0.4f;
    const float fall = expf(-dt / 0.16f), rise = 1.0f - expf(-dt / 0.028f);
    for (int k = 0; k < BARS; ++k) {
        float v = 0;
        if (heard) {
            const float f = 1.4f * powf((BINS - 8) / 1.4f, k / (float)(BARS - 1));      // about 60 Hz to 5 kHz
            const int i = (int)f;
            const float m = M->mag[i] + (M->mag[i + 1] - M->mag[i]) * (f - i);
            v = m * (0.55f + 2.6f * k / BARS);                                           // music falls off upwards
        }
        if (v > top) top = v;
        const float want = min(1.0f, powf(v / s_peak, 0.7f));
        float &l = M->level[k];
        l = want > l ? l + (want - l) * rise : max(want, l * fall);
        total += l;
    }
    s_peak = top > s_peak ? s_peak + (top - s_peak) * 0.35f : max(0.4f, s_peak * expf(-dt / 5.0f));
    const float loud = total / BARS;
    s_loud += (loud - s_loud) * min(1.0f, dt * 12);
    if (heard && bass > s_bassAvg * 1.45f && bass > 0.12f * s_peak && now - s_waveAt > WAVE_GAP_MS) {
        s_waveAt = now; s_waving = true; ++s_beats;
    }
    s_bassAvg += (bass - s_bassAvg) * min(1.0f, dt * 2.5f);
}

inline uint16_t swap16(uint16_t v) { return __builtin_bswap16(v); }

// Red, green and blue in one word, each with a spare bit above it that catches the overflow.
constexpr uint32_t pack(int r, int g, int b) { return (uint32_t)r << 22 | (uint32_t)g << 11 | (uint32_t)b; }
constexpr uint32_t SPARE = 1u << 30 | 1u << 19 | 1u << 8;
uint32_t colour(int v, int hot) {            // v bright, hot towards white
    if (v <= 3) return 0;
    if (v > 255) v = 255;
    return pack(((s_col.r + (((255 - s_col.r) * hot) >> 8)) * v) >> 8, ((s_col.g + (((255 - s_col.g) * hot) >> 8)) * v) >> 8,
                ((s_col.b + (((255 - s_col.b) * hot) >> 8)) * v) >> 8);
}
__attribute__((always_inline)) inline uint16_t lit(uint16_t c, uint32_t light, uint32_t dither) {
    uint32_t s = ((uint32_t)(c & 0xF800) << 14 | (uint32_t)(c & 0x07E0) << 8 | (uint32_t)(c & 0x1F) << 3) + light + dither;
    const uint32_t over = s & SPARE;
    s |= over - (over >> 8);
    return (uint16_t)((s >> 14 & 0xF800) | (s >> 8 & 0x07E0) | (s >> 3 & 0x1F));
}
#define DI(n) pack(n, (n) >> 1, n)
const uint32_t BAYER[4][4] = { { DI(0), DI(4), DI(1), DI(5) }, { DI(6), DI(2), DI(7), DI(3) }, { DI(1), DI(5), DI(0), DI(4) }, { DI(7), DI(3), DI(6), DI(2) } };
#undef DI

// The light of this frame as colours, so that a pixel only looks its own up.
void aim(uint32_t now, float dt) {
    uint32_t *ray = M->light + L_RAY;
    for (int k = 0; k < BARS; ++k, ray += 2 * (RAY_MAX + 4)) {
        const float level = M->level[k], len = s_fade * (1.5f + level * (RAY_MAX - 2)), full = 255 * s_fade * (0.45f + 0.55f * level);
        for (int d = 0; d < RAY_MAX + 4; ++d) {
            const int v = (int)(full * constrain(len - d, 0.0f, 1.0f));
            const int hot = v ? (int)(200 * constrain(1.0f - (len - d) / 7.0f, 0.0f, 1.0f) * level) : 0;     // white at the tip
            ray[d] = colour((v * 110) >> 8, hot);
            ray[RAY_MAX + 4 + d] = colour(v, hot);
        }
    }
    const float glow = s_fade * min(1.0f, s_loud * 2.2f);
    int edge[RAY_FROM];
    for (int d = 0; d < RAY_FROM; ++d) edge[d] = (int)(200 * glow * expf(-d / 4.5f));
    for (int d = COMET_D; d < RAY_FROM; ++d) M->light[L_EDGE + d - COMET_D] = colour(edge[d], 0);
    s_cometDeg = fmodf(s_cometDeg + dt * 230.0f, 360.0f);
    const bool circling = s_comet >= 0.02f;
    uint32_t plain[COMET_D];
    for (int d = 0; d < COMET_D; ++d) plain[d] = colour(edge[d], 0);
    for (int a = 0; a < ANG; ++a) {
        uint32_t *l = M->light + 1 + a * COMET_D;
        int c = 0;
        if (circling) {
            const float behind = fmodf(s_cometDeg - a * (360.0f / ANG) + 720.0f, 360.0f);
            if (behind < 130) c = (int)(255 * s_comet * (1 - behind / 130) * (1 - behind / 130));
        }
        if (!c) { memcpy(l, plain, sizeof plain); continue; }
        for (int d = 0; d < COMET_D; ++d) l[d] = colour(edge[d] + c * (COMET_D - d) / COMET_D, c >> 1);
    }
    s_wr = 0;
    if (s_waving) {
        const float t = (now - s_waveAt) / (float)WAVE_MS;
        if (t >= 1) s_waving = false;
        else {
            const float r = WAVE_R0 + (WAVE_R1 - WAVE_R0) * (1 - (1 - t) * (1 - t)), amp = 0.62f * (1 - t) * s_fade;
            for (int i = 0; i < 256; ++i) { const float q = (i - r) / 2.4f; M->wave[i] = fabsf(q) < 3 ? colour((int)(255 * amp * expf(-q * q)), 60) : 0; }
            s_wr = min(WAVE_R1 + 6, (int)r + 8);
        }
    }
}

// The page's row x0..x1 (exclusive) with the light on it, in the panel's byte order.
__attribute__((optimize("O3")))
void rowOut(int y, int x0, int x1, uint16_t *out) {
    memcpy(out, display::frame() + y * W + x0, (x1 - x0) * 2);
    const uint32_t *dith = BAYER[y & 3], *light = M->light;
    const Row &r = M->row[y];
    for (int seg = 0; seg < 2; ++seg) {
        const int s0 = seg ? r.b0 : r.a0, a = max(x0, s0), b = min(x1, (int)(seg ? r.b1 : r.a1));
        const uint16_t *p = s_px + r.at + (seg ? r.a1 - r.a0 : 0) + (a - s0);
        for (int x = a; x < b; ++x, ++p) {
            const uint32_t l = light[*p];
            if (l) out[x - x0] = lit(out[x - x0], l, dith[x & 3]);
        }
    }
    const int dy = y - BTN_Y;
    if (s_wr && dy > -s_wr && dy < s_wr) {
        const int half = (int)sqrtf((float)(s_wr * s_wr - dy * dy));
        for (int x = max(x0, CX - half); x < min(x1, CX + half); ++x) {
            const int d2 = (x - CX) * (x - CX) + dy * dy;
            if (d2 < WAVE_R0 * WAVE_R0) continue;
            const uint32_t l = M->wave[M->root[d2 >> 4]];
            if (l) out[x - x0] = lit(out[x - x0], l, dith[x & 3]);
        }
    }
    for (int i = 0; i < x1 - x0; ++i) out[i] = swap16(out[i]);
}

// Eight rows: which pieces of them have light, computed one after the other into one buffer.
constexpr int STRIP = BAND / 2;
struct Strip {
    int y0, wr, da, db;                      // da..db: what LVGL repainted, da > db = nothing
    uint16_t *buf;
    int n;
    struct { int x0, w; uint16_t *at; } out[3];
};

__attribute__((optimize("O3")))
void strip_out(void *arg) {
    Strip &s = *(Strip *)arg;
    const int rows = min(STRIP, H - s.y0);
    struct { int a, b; } seg[3] = { { W, 0 }, { W, 0 }, { W, 0 } };
    for (int y = s.y0; y < s.y0 + rows; ++y) {
        const Row &r = M->row[y];
        if (r.a1 > r.a0) { seg[0].a = min(seg[0].a, (int)r.a0); seg[0].b = max(seg[0].b, (int)r.a1); }
        if (r.b1 > r.b0) { seg[2].a = min(seg[2].a, (int)r.b0); seg[2].b = max(seg[2].b, (int)r.b1); }
        const int dy = y - BTN_Y;
        if (s.wr && dy > -s.wr && dy < s.wr) {
            const int half = (int)sqrtf((float)(s.wr * s.wr - dy * dy));
            seg[1].a = min(seg[1].a, CX - half); seg[1].b = max(seg[1].b, CX + half + 1);
        }
    }
    if (s.da <= s.db) { seg[1].a = min(seg[1].a, s.da); seg[1].b = max(seg[1].b, s.db + 1); }
    for (int i = 0; i < 2; ++i)              // pieces that touch go together, so all three fit the buffer
        if (seg[i].a < seg[i].b)
            for (int k = i + 1; k < 3; ++k)
                if (seg[k].a < seg[k].b && seg[k].a <= seg[i].b + 8 && seg[i].a <= seg[k].b + 8) {
                    seg[k].a = min(seg[k].a, seg[i].a); seg[k].b = max(seg[k].b, seg[i].b);
                    seg[i].a = W; seg[i].b = 0;
                    break;
                }
    s.n = 0;
    uint16_t *d = s.buf;
    for (auto &q : seg) {
        if (q.a >= q.b) continue;
        const int x0 = max(0, q.a) & ~1, x1 = min(W, (q.b + 1) & ~1), w = x1 - x0;
        s.out[s.n++] = { x0, w, d };
        for (int y = s.y0; y < s.y0 + rows; ++y, d += w) rowOut(y, x0, x1, d);
    }
}

void strip_push(const Strip &s) {
    for (int i = 0; i < s.n; ++i) display::slotPush(s.out[i].at, s.out[i].x0, s.y0, s.out[i].w, min(STRIP, H - s.y0));
}

// On both cores, as page_slide does it. The decoder on the other core has the higher priority:
// when it needs the time it takes it, and the picture waits.
void draw() {
    static int lastWr = 0;
    const int wr = max(s_wr, lastWr);        // where the wave was has to be wiped
    lastWr = s_wr;
    int k = 0;
    for (int b = 0, y0 = 0; y0 < H; ++b, y0 += BAND, k ^= 2) {
        int16_t da = 1, db = 0;
        if (!display::takeDirty(b, &da, &db)) { da = 1; db = 0; }
        Strip s = { y0, wr, da, db, display::slot(k), 0, {} }, q = { y0 + STRIP, wr, da, db, display::slot(k + 1), 0, {} };
        const bool two = q.y0 < H, helped = two && page_slide::help(strip_out, &q);
        strip_out(&s);
        strip_push(s);
        if (!two) break;
        if (helped) page_slide::helpDone(); else strip_out(&q);
        strip_push(q);
    }
    display::bandEnd();
}

bool eligible() {
    if (display::rotation() != 0 || !display::frame() || !radioview::showing() || lv_disp_get_scr_prev(NULL)) return false;
    lv_obj_t *top = lv_layer_top();
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(top); ++i)
        if (!lv_obj_has_flag(lv_obj_get_child(top, i), LV_OBJ_FLAG_HIDDEN)) return false;
    return true;
}

void stop() {
    s_active = false;
    display::absorb(false);
    display::pushFrame();
    teardown();
}

}   // namespace

void tick() {
    const uint32_t now = millis();
    const bool want = radio::playing();
    if (!eligible() || (!want && !s_active)) { if (s_active) stop(); return; }
    if (!s_active) {
        if ((int32_t)(now - s_retryAt) < 0) return;
        if (!setup()) { teardown(); s_retryAt = now + 30000; Serial.println("[radiofx] no memory; no light for now"); return; }
        s_active = true; s_last = millis(); s_next = 0;
        display::absorb(true);
        Serial.printf("[radiofx] ready in %lu ms\n", (unsigned long)(millis() - now));
    }
    if ((int32_t)(now - s_next) < 0) return;
    s_next = now + PERIOD_MS;
    const float dt = min(0.1f, (now - s_last) / 1000.0f); s_last = now;
    const bool sounding = want && radio::sounding();
    s_fade += ((sounding ? 1.0f : 0.0f) - s_fade) * min(1.0f, dt * 5);
    s_comet += ((want && !sounding ? 0.8f : 0.0f) - s_comet) * min(1.0f, dt * 5);
    if (!want && s_fade < 0.02f && s_comet < 0.02f) { stop(); return; }
    const uint32_t t0 = micros();
    listen(dt, sounding, now);
    aim(now, dt);
    draw();
    ++s_n; s_us += micros() - t0;
    if (now - s_since >= 15000) {
        if (s_since && s_n > 5) Serial.printf("[radiofx] %lu fps, %lu us each, %lu beats, loud %d%%\n", (unsigned long)(s_n * 1000 / (now - s_since)),
                                              (unsigned long)(s_us / s_n), (unsigned long)s_beats, (int)(s_loud * 100));
        s_since = now; s_n = s_us = s_beats = 0;
    }
}

}   // namespace radio_fx
