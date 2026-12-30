#include "wx_relief.h"
#ifndef ARDUINO
namespace wx_relief {   // the simulator draws the map without the land
void open(double, double, double) {}
void close() {}
void tick() {}
bool step() { return false; }
void blend(uint16_t *) {}
void engrave(uint16_t *, const uint8_t *) {}
const uint8_t *levels() { return nullptr; }
}
#else
#include "config.h"
#include "net_fetch.h"
#include "theme_sd.h"
#include "theme_style.h"
#include "wx_radar.h"
#include <Arduino.h>
#include <PNGdec.h>
#include <SD.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <mutex>
#include <new>

namespace wx_relief {
namespace {

constexpr int    SZ = WX_RADAR_SIZE, C = SZ / 2, R_MAP = C - 2;   // the same circle the roads use
constexpr size_t BYTES = (size_t)SZ * SZ / 2;
constexpr int    N = SZ / 2 + 3;                 // heights every 2 px, from -1 px to past the edge
constexpr int    UNIT = 3;                       // heights in 1/3 m: 10 km still fits 16 bits
constexpr int    MAX_TILES = 12;

struct Head { char magic[4]; int32_t lat, lon, range, size; };

std::mutex       s_mx;                           // s_lv changes hands under it
uint8_t         *s_lv = nullptr;
Head             s_have = {}, s_need = {};
volatile bool    s_open = false, s_want = false, s_save = false;
bool             s_ready = false;                // levels(): cut to what the page shows
bool             s_keep = false;                 // no card: hold on to it, or every visit downloads again

struct Build {
    Head     key;
    int      z, tx0, ty0, nx, ny, at;
    int32_t  col[N], row[N];                     // the world pixel under each column and row
    int      tx, ty, lines; bool bad;
    int16_t  h[N * N];
    int16_t  keep[3][N];
};
Build   *B = nullptr;
int      s_fails = 0;
uint32_t s_retryAt = 0, s_t0 = 0;

const char *path(const Head &h) { return h.range > (int32_t)lround(WX_RADAR_RANGE_KM * 10) ? "/relief2.map" : "/relief.map"; }
bool same(const Head &a, const Head &b) { return !memcmp(&a, &b, sizeof(Head)); }

// How far out the lines go: as far as the beam does, so the dial's own rim stays clean.
int reach() {
    const theme_style::Weather &w = theme_style::weather();
    return w.sweepEnabled ? constrain((int)w.sweepLength, 60, R_MAP) : R_MAP;
}

// Take away what the page never shows, so the beam does not light it: outside the dial and
// inside a design's keep-out areas. The file keeps everything, for the next design.
void cut(uint8_t *lv) {
    const int r2 = reach() * reach();
    for (int y = 0; y < SZ; ++y) for (int x = 0; x < SZ; ++x) {
        const size_t i = (size_t)y * SZ + x;
        if (!(lv[i >> 1] & (i & 1 ? 0xF0 : 0x0F))) continue;
        if ((x - C) * (x - C) + (y - C) * (y - C) <= r2 && !wx_map_hidden(x, y)) continue;
        lv[i >> 1] &= i & 1 ? 0x0F : 0xF0;
    }
}

bool load(const Head &want, uint8_t *into) {
    bool ok = false;
    theme_sd::lock();
    if (File f = SD.open(path(want), "r")) {
        Head h;
        ok = f.read((uint8_t *)&h, sizeof h) == sizeof h && same(h, want) && f.read(into, BYTES) == BYTES;
        f.close();
    }
    theme_sd::unlock();
    return ok;
}

bool save(const Head &h, const uint8_t *lv) {
    theme_sd::lock();
    bool ok = false;
    if (File f = SD.open(path(h), FILE_WRITE)) {
        const Head none = {};                    // the real head goes in last: a cut write is no map
        ok = f.write((const uint8_t *)&none, sizeof none) == sizeof none && f.write(lv, BYTES) == BYTES
             && f.seek(0) && f.write((const uint8_t *)&h, sizeof h) == sizeof h;
        f.close();
    }
    theme_sd::unlock();
    return ok;
}

int onLine(PNGDRAW *d) {
    Build &b = *(Build *)d->pUser;
    if (d->iPixelType != PNG_PIXEL_TRUECOLOR || d->iBpp != 8 || d->iWidth != 256) { b.bad = true; return 0; }
    ++b.lines;
    const int32_t gy = b.ty * 256 + d->y, x0 = b.tx * 256;
    for (int r = 0; r < N; ++r) {
        if (b.row[r] != gy) continue;
        for (int c = 0; c < N; ++c) {
            const int32_t x = b.col[c] - x0;
            if (x < 0 || x > 255) continue;
            const uint8_t *p = d->pPixels + x * 3;
            const float m = p[0] * 256.0f + p[1] + p[2] / 256.0f - 32768.0f;
            b.h[r * N + c] = (int16_t)(constrain(m, -400.0f, 10000.0f) * UNIT);
        }
    }
    return 1;
}

bool plan() {
    const double lat = s_need.lat / 1e4, lon = s_need.lon / 1e4, km = s_need.range / 10.0;
    const double perPx = km / R_MAP, cosl = max(0.15, cos(lat * DEG_TO_RAD));
    for (B->z = 9; B->z > 3; --B->z) {
        const double w = 256.0 * (1 << B->z);
        for (int i = 0; i < N; ++i) {
            const double off = (2 * i - 1 - C) * perPx / 111.32;      // degrees, as the roads count them
            const double la = constrain(lat - off, -85.0, 85.0) * DEG_TO_RAD;
            B->col[i] = (int32_t)floor((lon + off / cosl + 180.0) / 360.0 * w);
            B->row[i] = (int32_t)floor((1.0 - asinh(tan(la)) / M_PI) / 2.0 * w);
        }
        B->tx0 = B->col[0] >> 8; B->ty0 = max(0, (int)(B->row[0] >> 8));
        B->nx = (B->col[N - 1] >> 8) - B->tx0 + 1; B->ny = (B->row[N - 1] >> 8) - B->ty0 + 1;
        if (B->nx * B->ny <= MAX_TILES) return true;
    }
    return false;
}

bool tile() {
    B->tx = B->tx0 + B->at % B->nx; B->ty = B->ty0 + B->at / B->nx; B->lines = 0; B->bad = false;
    const int w = 1 << B->z;
    if (B->ty >= w) return true;
    char url[112];
    snprintf(url, sizeof url, "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/%d/%d/%d.png",
             B->z, ((B->tx % w) + w) % w, B->ty);
    uint8_t *img = nullptr; size_t len = 0;
    {
        NetTlsPermit tls;
        if (!net_fetch_psram(url, ADSB_USER_AGENT, &img, &len, 260000, 5000, 9000)) return false;
    }
    void *mem = heap_caps_malloc(sizeof(PNG), MALLOC_CAP_SPIRAM);
    bool ok = false;
    if (mem) {
        PNG *png = new (mem) PNG();
        if (png->openRAM(img, len, onLine) == PNG_SUCCESS) {
            ok = png->decode(B, 0) == PNG_SUCCESS && !B->bad && B->lines == 256;
            png->close();
        }
        png->~PNG(); heap_caps_free(mem);
    }
    heap_caps_free(img);
    return ok;
}

// [1 4 6 4 1] along and across: the lines of a hand-drawn map, not of every bump.
void smooth() {
    for (int y = 0; y < N; ++y) {
        int16_t *r = B->h + y * N, *t = B->keep[0];
        memcpy(t, r, N * 2);
        for (int x = 0; x < N; ++x)
            r[x] = (int16_t)((t[max(0, x - 2)] + 4 * t[max(0, x - 1)] + 6 * t[x] + 4 * t[min(N - 1, x + 1)] + t[min(N - 1, x + 2)]) / 16);
    }
    int16_t *a = B->keep[0], *b = B->keep[1], *c = B->keep[2];         // rows y-2, y-1, y as they were
    memcpy(a, B->h, N * 2); memcpy(b, B->h, N * 2);
    for (int y = 0; y < N; ++y) {
        int16_t *r = B->h + y * N;
        const int16_t *d = B->h + min(N - 1, y + 1) * N, *e = B->h + min(N - 1, y + 2) * N;
        memcpy(c, r, N * 2);
        for (int x = 0; x < N; ++x) r[x] = (int16_t)((a[x] + 4 * b[x] + 6 * c[x] + 4 * d[x] + e[x]) / 16);
        int16_t *old = a; a = b; b = c; c = old;
    }
}

void lines(uint8_t *out) {
    float lo = 1e9f, hi = -1e9f;
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
        const int dx = 2 * x - 1 - C, dy = 2 * y - 1 - C;
        if (dx * dx + dy * dy > R_MAP * R_MAP) continue;
        const float m = B->h[y * N + x] / (float)UNIT;
        if (m < lo) lo = m;
        if (m > hi) hi = m;
    }
    lo = max(lo, -10.0f);
    // At most 16 lines from the lowest to the highest point, every fourth or fifth a strong one.
    static const uint16_t STEP[][2] = { { 5, 25 }, { 10, 50 }, { 20, 100 }, { 25, 100 }, { 50, 200 },
                                        { 100, 500 }, { 200, 1000 }, { 250, 1000 }, { 500, 2000 } };
    size_t k = 0;
    while (k < 8 && (hi - lo) / STEP[k][0] > 16.0f) ++k;
    const float fine = STEP[k][0], strong = STEP[k][1];
    // The sea bed is flat here, a little below zero, so the line at zero is the shore.
    const int16_t sea = (int16_t)(-0.3f * fine * UNIT);
    for (int i = 0; i < N * N; ++i) if (B->h[i] < sea) B->h[i] = sea;
    smooth();
    Serial.printf("[relief] %d to %d m, a line every %d m\n", (int)lo, (int)hi, (int)fine);
    if (hi - lo < 8.0f) return;                  // flat as the sea: no lines, and that is right
    auto near = [](float m, float step, float g, float w) {
        const float u = m / step, d = fabsf(u - roundf(u)) * step / g;
        const float c = constrain(w - d, 0.0f, 1.0f), steep = g / (step * 0.04f);
        return steep < 1.0f ? c * steep : c;     // where it hardly slopes a line would be a blot
    };
    for (int y = 0; y < SZ; ++y) {
        const int gy = (y + 1) >> 1; const float fy = ((y + 1) & 1) * 0.5f;
        for (int x = 0; x < SZ; ++x) {
            if ((x - C) * (x - C) + (y - C) * (y - C) > R_MAP * R_MAP) continue;
            const int gx = (x + 1) >> 1; const float fx = ((x + 1) & 1) * 0.5f;
            const int16_t *p = B->h + gy * N + gx;
            const float a = p[0], b = p[1], c = p[N], d = p[N + 1];
            const float m = ((a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy) / UNIT;
            const float dx = ((b - a) * (1 - fy) + (d - c) * fy) * (0.5f / UNIT);
            const float dy = ((c - a) * (1 - fx) + (d - b) * fx) * (0.5f / UNIT);
            const float g = sqrtf(dx * dx + dy * dy) + 0.001f;
            const float v = max(near(m, fine, g, 0.85f) * 0.5f, near(m, strong, g, 1.25f) * 0.75f)
                            * (0.35f + 0.65f * constrain((m - lo) / (hi - lo), 0.0f, 1.0f));
            const int n = min(15, (int)(v * 20.0f + 0.5f));            // 0.75 is the most: use all 15 steps
            if (n) { const size_t i = (size_t)y * SZ + x; out[i >> 1] |= (uint8_t)(i & 1 ? n << 4 : n); }
        }
        if ((y & 31) == 31) delay(1);
    }
}

void drop() { heap_caps_free(B); B = nullptr; }

}   // namespace

void open(double lat, double lon, double rangeKm) {
    const Head h = { { 'R', 'L', 'F', '1' }, (int32_t)lround(lat * 1e4), (int32_t)lround(lon * 1e4),
                     (int32_t)lround(rangeKm * 10), SZ };
    s_open = true;
    std::lock_guard<std::mutex> lock(s_mx);
    s_want = false;                              // whatever was still being fetched was for another range
    if (s_lv && same(s_have, h)) return;
    if (!s_lv) s_lv = (uint8_t *)heap_caps_malloc(BYTES, MALLOC_CAP_SPIRAM);
    if (s_save) save(s_have, s_lv);              // finished this very moment: not again
    s_ready = s_save = s_keep = false;
    const uint32_t t0 = millis();
    if (s_lv && load(h, s_lv)) {
        s_have = h; cut(s_lv); s_ready = true;
        Serial.printf("[relief] from the card in %lu ms\n", (unsigned long)(millis() - t0));
        return;
    }
    heap_caps_free(s_lv); s_lv = nullptr;
    s_need = h; s_fails = 0; s_retryAt = 0; s_want = true;
}

void close() {
    s_open = false;                              // step() goes on: what has been downloaded is kept
    std::lock_guard<std::mutex> lock(s_mx);
    if (s_save || s_keep) return;                // tick() puts it on the card first
    s_ready = false;
    heap_caps_free(s_lv); s_lv = nullptr;
}

void tick() {
    if (!s_save) return;
    std::lock_guard<std::mutex> lock(s_mx);
    if (!s_lv) { s_save = false; return; }
    s_keep = !save(s_have, s_lv);
    Serial.printf("[relief] %s\n", s_keep ? "no card to keep it on; it stays in memory" : "on the card");
    s_save = false;
    cut(s_lv); s_ready = true;
    if (!s_open && !s_keep) { s_ready = false; heap_caps_free(s_lv); s_lv = nullptr; }
}

bool step() {
    if (!s_want) { if (B) drop(); s_fails = 0; s_retryAt = 0; return false; }
    if (WiFi.status() != WL_CONNECTED || (s_retryAt && (int32_t)(millis() - s_retryAt) < 0)) return false;
    if (s_fails >= 3) { if (B) drop(); return false; }   // until the page is opened again
    if (B && !same(B->key, s_need)) drop();      // the Orb has moved meanwhile
    if (!B) {
        B = (Build *)heap_caps_calloc(1, sizeof(Build), MALLOC_CAP_SPIRAM);
        if (!B || !plan()) { if (B) drop(); ++s_fails; s_retryAt = millis() + 20000; return false; }
        B->key = s_need;
        s_t0 = millis();
        Serial.printf("[relief] %d height tiles at zoom %d\n", B->nx * B->ny, B->z);
    }
    if (B->at < B->nx * B->ny) {
        if (tile()) { ++B->at; s_fails = 0; }
        else { ++s_fails; s_retryAt = millis() + 5000; Serial.printf("[relief] tile %d did not come\n", B->at); }
        return false;
    }
    uint8_t *out = (uint8_t *)heap_caps_calloc(1, BYTES, MALLOC_CAP_SPIRAM);
    if (!out) { ++s_fails; s_retryAt = millis() + 20000; return false; }
    const uint32_t t = millis();
    const Head made = B->key;
    lines(out);
    drop();
    Serial.printf("[relief] drawn in %lu ms, %lu ms in all\n", (unsigned long)(millis() - t), (unsigned long)(millis() - s_t0));
    std::lock_guard<std::mutex> lock(s_mx);
    if (!s_want || !same(made, s_need)) { heap_caps_free(out); return false; }   // the page changed range meanwhile
    s_want = false;
    heap_caps_free(s_lv); s_lv = out; s_have = s_need; s_save = true;
    return s_open;
}

void blend(uint16_t *frame) {
    std::lock_guard<std::mutex> lock(s_mx);
    if (!s_lv || !frame) return;
    const int rr = reach(), r2 = rr * rr;
    const int tr = TINT >> 16 & 255, tg = TINT >> 8 & 255, tb = TINT & 255;
    for (int y = C - rr; y <= C + rr; ++y) for (int x = C - rr; x <= C + rr; ++x) {
        const size_t i = (size_t)y * SZ + x;
        const int n = s_lv[i >> 1] >> (i & 1 ? 4 : 0) & 15;
        if (!n || (x - C) * (x - C) + (y - C) * (y - C) > r2) continue;
        const int a = n * WX_RELIEF_REST / 15;                         // of 255
        const uint16_t p = frame[i];
        int r = p >> 8 & 0xF8, g = p >> 3 & 0xFC, b = p << 3 & 0xF8;
        if (tr > r) r += (tr - r) * a >> 8;
        if (tg > g) g += (tg - g) * a >> 8;
        if (tb > b) b += (tb - b) * a >> 8;
        frame[i] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
    }
}

void engrave(uint16_t *frame, const uint8_t *rain) {
    std::lock_guard<std::mutex> lock(s_mx);
    if (!s_lv || !frame || !rain) return;
    for (size_t i = 0; i < (size_t)SZ * SZ; ++i) {
        if (!(rain[i >> 3] & (1u << (i & 7)))) { if (!(i & 7) && !rain[i >> 3]) i += 7; continue; }
        const int n = s_lv[i >> 1] >> (i & 1 ? 4 : 0) & 15;
        if (n) frame[i] = wx_darker(frame[i], n * WX_RAIN_OVER_LINE / 15);
    }
}

const uint8_t *levels() { return s_ready ? s_lv : nullptr; }

}   // namespace wx_relief
#endif
