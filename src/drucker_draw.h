#pragma once
// The pictures of the 3D printer page (drucker_view.cpp): the spools of filament and the strand
// round the glass that is the progress. Plain C++ without Arduino or LVGL, so the same code can
// be tried on a PC.
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace druck3d {

constexpr int   SCR = 466;
constexpr float TAU = 6.2831853f, RING_R = 221, RING_HW = 5;

struct Rgb { float r, g, b; };                            // 0..255
inline Rgb mix(Rgb a, Rgb b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline int mini(int a, int b) { return a < b ? a : b; }
inline int maxi(int a, int b) { return a > b ? a : b; }
inline uint16_t pack(Rgb c) {
    const int r = c.r > 255 ? 255 : c.r < 0 ? 0 : (int)c.r, g = c.g > 255 ? 255 : c.g < 0 ? 0 : (int)c.g, b = c.b > 255 ? 255 : c.b < 0 ? 0 : (int)c.b;
    return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}
inline Rgb unpack(uint16_t p) { return { (float)(p >> 8 & 0xF8), (float)(p >> 3 & 0xFC), (float)(p << 3 & 0xF8) }; }
// ---- a spool of filament ----
constexpr int SPOOL_R = 33;
inline void spool(uint16_t *pix, int cx, int cy, Rgb col, float rot, bool there, bool lit) {
    const float lum = 0.3f * col.r + 0.59f * col.g + 0.11f * col.b;
    if (lum < 46) col = mix(col, { 92, 98, 112 }, (46 - lum) / 46 * 0.72f);
    for (int y = cy - SPOOL_R - 5; y <= cy + SPOOL_R + 5; ++y) for (int x = cx - SPOOL_R - 5; x <= cx + SPOOL_R + 5; ++x) {
        const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, r = sqrtf(dx * dx + dy * dy);
        Rgb c = { 0, 0, 0 };
        if (!there) {                                      // an empty place: a dashed circle
            const float a = atan2f(dy, dx) * 12 / TAU; const float k = clamp01(1.6f - fabsf(r - SPOOL_R + 2) * 1.4f);
            if (a - floorf(a) < 0.55f) c = mix(c, { 88, 94, 106 }, k);
        } else if (r < SPOOL_R + 0.5f) {
            const float li = 0.72f + 0.40f * (-dx * 0.5f - dy * 0.8f) / SPOOL_R;
            const Rgb rim = { 74 * li, 79 * li, 90 * li }, hole = { 6, 7, 9 };
            const float turn = 0.90f + 0.10f * cosf(r * 3.1f), a = atan2f(dy, dx) - rot, sheen = 0.80f + 0.30f * fabsf(cosf(atan2f(dy, dx) + 0.9f));
            const Rgb fil = { fminf(255, col.r * turn * sheen), fminf(255, col.g * turn * sheen), fminf(255, col.b * turn * sheen) };
            float w = a * 3 / TAU; w = fabsf(w - floorf(w) - 0.5f) * TAU / 3 * r;             // across a spoke
            const float open = clamp01(w - 2.6f + 0.5f) * clamp01(r - 13.5f) * clamp01(28.5f - r);
            c = mix(rim, fil, open);
            c = mix(c, hole, clamp01(7.5f - r));
            c = mix(c, { 150, 156, 168 }, clamp01(1 - fabsf(r - 8.2f)) * 0.6f);
            const float e = clamp01(SPOOL_R + 0.5f - r); c = { c.r * e, c.g * e, c.b * e };
        }
        if (lit) c = mix(c, { 255, 178, 84 }, clamp01(1.5f - fabsf(r - SPOOL_R - 3)));
        pix[y * SCR + x] = pack(c);
    }
}

// ---- the ring ----
struct RingPx { uint32_t pos; uint16_t ang; uint8_t cov; int8_t off; };     // ang: 1/65536 turn from 12 o'clock
constexpr int RING_MAX = 23000;
inline int ring_build(RingPx *out) {
    int n = 0;
    constexpr float OUT = RING_R + RING_HW + 4, IN = RING_R - RING_HW - 4;
    for (int y = 0; y < SCR; ++y) for (int side = 0; side < 2; ++side) {   // only the two pieces of each row that hold any of it
        const float dy = y + 0.5f - 233, qo = OUT * OUT - dy * dy, qi = IN * IN - dy * dy;
        if (qo <= 0) continue;
        const int ho = (int)sqrtf(qo) + 1, hi = qi > 0 ? (int)sqrtf(qi) : 0;
        for (int x = maxi(0, side ? 233 + hi : 233 - ho), e = mini(SCR, side ? 233 + ho : 233 - hi); x < e; ++x) {
        const float dx = x + 0.5f - 233, r = sqrtf(dx * dx + dy * dy), d = r - RING_R;
        if (fabsf(d) > RING_HW + 3 || n >= RING_MAX) continue;
        float a = atan2f(dx, -dy) / TAU; if (a < 0) a += 1;
        out[n++] = { (uint32_t)(y * SCR + x), (uint16_t)(a * 65535), (uint8_t)(255 * clamp01(RING_HW - fabsf(d) + 0.5f)), (int8_t)(d * 14) };
        }
    }
    return n;
}
// The layers across the strand: 200 fine waves round the glass.
inline float wave(uint16_t ang) {
    static float t[64]; static bool have = false;
    if (!have) { for (int i = 0; i < 64; ++i) t[i] = 0.93f + 0.07f * cosf(i * TAU / 64); have = true; }
    return t[(ang * 200u & 65535u) >> 10];
}
// The strand's own look, once per colour: laid, and still to come.
inline uint16_t ring_base(const RingPx &q, Rgb col, bool laid) {
    const float d = q.off / 14.0f, cov = q.cov / 255.0f;
    const float round = fmaxf(0, 1 - (d / RING_HW) * (d / RING_HW));           // a strand, not a band
    if (!laid) { const bool tick = (q.ang * 20u & 65535u) < 5900u; return pack(tick ? Rgb{ 52 * cov, 56 * cov, 66 * cov } : Rgb{ 24 * cov, 26 * cov, 32 * cov }); }
    const float li = (0.40f + 0.66f * round) * wave(q.ang);
    const Rgb c = mix({ col.r * li, col.g * li, col.b * li }, { 255, 255, 255 }, 0.20f * clamp01((d - 0.5f) * 0.5f) * round);
    return pack({ c.r * cov, c.g * cov, c.b * cov });
}
// What moves: the molten end at `p` and a light at `gleam` (< 0 none), as tables by distance,
// 1/512 turn a step. Then one pixel is little more than a look into them.
struct RingLight {
    int head, gleam; bool on, shine;
    float heat[128], shine_[32], halo[32], across[256];
};
inline void ring_light(RingLight &l, float p, float hot, float gleam) {
    l.head = (int)(p * 65535); l.on = p > 0.0005f; l.shine = gleam >= 0; l.gleam = (int)(gleam * 65535);
    for (int i = 0; i < 128; ++i) l.heat[i] = hot * expf(-i / 512.0f * 26);
    for (int i = 0; i < 32; ++i) { const float g = i / 512.0f * 40, e = i / 2048.0f; l.shine_[i] = 0.45f * expf(-g * g); l.halo[i] = hot * expf(-e * e * 9000); }
    if (l.across[128] != 1) for (int i = 0; i < 256; ++i) { const float d = (i - 128) / 14.0f; l.across[i] = expf(-d * d / 30); }
}
inline uint16_t ring_px(const RingPx &q, const RingLight &l, uint16_t laid, uint16_t open) {
    const int back = l.head - (int)q.ang;
    const bool in = back >= 0 && l.on;
    uint16_t px = in ? laid : open;
    if (!l.on) return px;
    const int hi = back >> 7;
    float h = in && hi < 128 ? l.heat[hi] : 0, g = 0, halo = 0;
    if (in && l.shine) { int e = (int)q.ang - l.gleam; if (e < 0) e = -e; e >>= 7; if (e < 32) g = l.shine_[e]; }
    { int e = back < 0 ? -back : back; if (e > 32767) e = 65535 - e; e >>= 5; if (e < 32) halo = l.halo[e] * l.across[q.off + 128]; }
    if (h < 0.02f && g < 0.02f && halo < 0.02f) return px;
    const float cov = q.cov * (1 / 255.0f);
    Rgb o = unpack(px);
    if (h >= 0.02f) { const float w = h * h * h; o = mix(o, { 255 * cov, (110 + 136 * w) * cov, (20 + 200 * w) * cov }, h); }
    if (g >= 0.02f) o = mix(o, { 255 * cov, 255 * cov, 255 * cov }, g);
    if (halo >= 0.02f) { o.r += (255 - o.r) * halo; if (o.g < 190) o.g += (190 - o.g) * halo; if (o.b < 90) o.b += (90 - o.b) * halo; }
    return pack(o);
}

}  // namespace druck3d
