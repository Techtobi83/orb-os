#include "road_maps.h"
#include "config.h"
#include "diag_log.h"
#include "net_fetch.h"
#include "sdcard.h"
#include "theme_sd.h"
#include <Arduino.h>
#include <SD.h>
#include <WiFi.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <math.h>

namespace road_maps {
namespace {

constexpr int  MAX_PACKS = 6;
constexpr int  STEP = 10;                       // degrees a packet is wide and high
const char    *SOURCE = "/roads/source";

int      s_la0, s_la1, s_lo0, s_lo1;            // the tiles wanted, corners included; longitudes not yet wrapped
struct Pack { int16_t la, lo; } s_pack[MAX_PACKS];
int      s_packs = 0;
char     s_key[32] = "";
std::atomic<int>  s_at{ -1 };                   // the packet being fetched or unpacked; -1 = nothing to do
std::atomic<bool> s_full{ false };              // s_buf belongs to the UI thread while set, else to the network task
uint8_t *s_buf = nullptr;
size_t   s_len = 0, s_body = 0;
int      s_tile = 0, s_written = 0;
int      s_fails = 0;
uint32_t s_nextAt = 0, s_lastWrite = 0;

int down(double v, int step) { return (int)floor(v / step) * step; }
int wrap(int lon) { return ((lon + 180) % 360 + 360) % 360 - 180; }

template <class T> T at(size_t o) { T v; memcpy(&v, s_buf + o, sizeof v); return v; }

bool sound(const uint8_t *b, size_t n) {
    if (n < 6 || memcmp(b, "RDB1", 4)) return false;
    uint16_t tiles; memcpy(&tiles, b + 4, 2);
    size_t need = 6 + (size_t)tiles * 8;
    if (tiles > STEP * STEP || need > n) return false;
    for (int i = 0; i < tiles; ++i) { uint32_t l; memcpy(&l, b + 6 + i * 8 + 4, 4); if (l > n) return false; need += l; }
    return need == n;                           // cut short, or not a packet at all: ask again
}

bool wanted(int la, int lo) {
    if (la < s_la0 || la > s_la1) return false;
    for (int l = s_lo0; l <= s_lo1; ++l) if (wrap(l) == lo) return true;
    return false;
}

// A whole tile is on the card already: it stays. Tiles somebody made themselves are finer than ours
// (tools/gen_road_tiles.py), and one cut short by a power cut does not add up.
bool present(const char *path) {
    theme_sd::lock();
    bool ok = false;
    if (SD.exists(path)) {
        if (File f = SD.open(path, "r")) {
            uint8_t h[6]; uint16_t lines; uint32_t pts;
            if (f.read(h, 6) == 6) {
                memcpy(&lines, h, 2); memcpy(&pts, h + 2, 4);
                ok = f.size() == 6 + (size_t)lines * 2 + (size_t)pts * 4;
            }
            f.close();
        }
    }
    theme_sd::unlock();
    return ok;
}

bool write(const char *path, const uint8_t *p, size_t n) {
    theme_sd::lock();
    bool ok = false;
    if (File f = SD.open(path, FILE_WRITE)) { ok = f.write(p, n) == n; f.close(); }
    theme_sd::unlock();
    return ok;
}

void giveUp(const char *why) {
    Serial.printf("[roads] %s\n", why);
    diag::log("roads: %s", why);
    s_at = -1;
}

}   // namespace

void begin(double lat, double lon, bool located) {
    if (!located || !sdcard::mounted() || s_at >= 0) return;
    // As many tiles as roads_sd's wide weather map reaches for.
    const double c = max(0.15, cos(lat * DEG_TO_RAD));
    const int ny = (int)ceil(WX_RADAR_WIDE_KM / 111.0), nx = (int)ceil(WX_RADAR_WIDE_KM / (111.0 * c));
    const int la = down(lat, 1), lo = down(lon, 1);
    s_la0 = max(-90, la - ny); s_la1 = min(89, la + ny); s_lo0 = lo - nx; s_lo1 = lo + nx;
    snprintf(s_key, sizeof s_key, "world v1 %d %d", la, lo);
    char have[32] = "";
    theme_sd::lock();
    if (File f = SD.open(SOURCE, "r")) { const int n = f.read((uint8_t *)have, sizeof have - 1); have[n > 0 ? n : 0] = 0; f.close(); }
    theme_sd::unlock();
    if (!strcmp(have, s_key)) return;
    s_packs = 0;
    for (int a = down(s_la0, STEP); a <= s_la1; a += STEP)
        for (int o = down(s_lo0, STEP); o <= s_lo1; o += STEP)
            if (s_packs < MAX_PACKS) s_pack[s_packs++] = { (int16_t)a, (int16_t)wrap(o) };
    s_tile = s_written = s_fails = 0;
    s_nextAt = millis() + 15000;                // the first screens come before the map
    s_at = 0;
    Serial.printf("[roads] %d packets to fetch for %s\n", s_packs, s_key);
}

bool busy() { return s_at >= 0; }

bool fetchWanted() { return s_at >= 0 && !s_full && WiFi.status() == WL_CONNECTED && (int32_t)(millis() - s_nextAt) >= 0; }

void fetch() {
    const Pack p = s_pack[s_at];
    char url[112];
    snprintf(url, sizeof url, "https://" ORB_UPDATE_PAGE "/roads/v1/b%d_%d.bin", p.la, p.lo);
    uint8_t *b = nullptr; size_t n = 0;
    bool ok;
    { NetTlsPermit tls; ok = net_fetch_psram(url, ADSB_USER_AGENT, &b, &n, 400000, 6000, 20000); }
    if (ok && !sound(b, n)) { heap_caps_free(b); ok = false; }
    if (!ok) {
        ++s_fails;                              // 30 s, 1, 2, 4 ... minutes, then every hour
        s_nextAt = millis() + min(3600000UL, 30000UL << min(s_fails - 1, 7));
        Serial.printf("[roads] packet %d_%d did not come (%d)\n", p.la, p.lo, s_fails);
        return;
    }
    s_fails = 0;
    s_buf = b; s_len = n; s_tile = 0; s_body = 6 + (size_t)at<uint16_t>(4) * 8;
    s_full = true;
}

bool tick() {
    if (!s_full || millis() - s_lastWrite < 60) return false;       // a file is some 20 ms: spread out, nobody sees it
    const int tiles = at<uint16_t>(4);
    while (s_tile < tiles) {
        const size_t e = 6 + (size_t)s_tile * 8;
        const int la = at<int16_t>(e), lo = at<int16_t>(e + 2);
        const uint32_t n = at<uint32_t>(e + 4);
        const uint8_t *body = s_buf + s_body;
        ++s_tile; s_body += n;
        if (!wanted(la, lo)) continue;
        if (!s_written) { theme_sd::lock(); SD.mkdir("/roads"); theme_sd::unlock(); }
        char path[40];
        snprintf(path, sizeof path, "/roads/r%d_%d.bin", la, lo);
        s_lastWrite = millis();
        if (present(path)) return false;
        if (!write(path, body, n)) {
            heap_caps_free(s_buf); s_buf = nullptr;
            giveUp("the card did not take a tile");                 // and the next start tries again
            s_full = false;
            return false;
        }
        ++s_written;
        return false;
    }
    heap_caps_free(s_buf); s_buf = nullptr;
    if (s_at + 1 < s_packs) { ++s_at; s_nextAt = millis() + 500; s_full = false; return false; }
    s_at = -1;
    s_full = false;
    write(SOURCE, (const uint8_t *)s_key, strlen(s_key));           // last: a start in between begins again
    if (s_written) { theme_sd::lock(); SD.remove(WX_WIDE_ROADS_FILE); theme_sd::unlock(); }
    Serial.printf("[roads] %d tiles on the card\n", s_written);
    diag::log("roads: %d tiles on the card", s_written);
    return s_written > 0;
}

}   // namespace road_maps
