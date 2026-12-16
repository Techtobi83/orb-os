// The podcast notice. See podcast.h for what it does and why it is built this way.
#include "podcast.h"

#ifdef ARDUINO
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <SD.h>
#include <TJpg_Decoder.h>
#include <esp_heap_caps.h>
#include <time.h>
#include "theme_style.h"
#include <lvgl.h>
#include "config.h"
#include "net_fetch.h"
#include "sdcard.h"
#include "lang.h"
#include "audio.h"
#include "app_shell.h"
#include "update_ui.h"
#include "knob_help.h"
#include "wind_notice.h"
#include "alarm.h"
#include "diag_log.h"

namespace podcast {
namespace {

constexpr uint32_t CHECK_EVERY_MS = 4UL * 60UL * 60UL * 1000UL;   // the owner's choice: every 4 hours
constexpr uint32_t RETRY_MS       = 15UL * 60UL * 1000UL;         // after a failed read
constexpr uint32_t FIRST_READ_MS  = 60UL * 1000UL;                // after boot: let the feeds that are on screen go first
constexpr size_t   FEED_MAX       = 64 * 1024;                    // the newest <item> is normally under 10 KB
constexpr size_t   ART_MAX        = 1536 * 1024;                  // a podcast's artwork, before the proxy takes over
constexpr int      COVER_PX       = 200;                          // the picture's longest side on the glass
constexpr int      COVER_RADIUS   = 22;
const char *const  COVER_DIR      = "/podcast";
const char *const  COVER_PATH     = "/podcast/cover.bin";
const char *const  NS             = "capsuleradar";               // the namespace never changes; see main.cpp

struct Episode {
    char     show[64]  = "";
    char     title[120] = "";
    uint32_t when = 0;
    char     dur[12] = "";
};

// Everything both cores touch, guarded by s_mux. Copies in and out, never pointers held.
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
char     s_feed[256] = "";
uint32_t s_gen = 0;                 // bumped whenever the feed changes: a read of the old one is dropped
Episode  s_latest;                  // newest episode seen
uint32_t s_latestHash = 0;
bool     s_haveLatest = false;
Episode  s_pending;                 // waiting to be answered
uint32_t s_pendingHash = 0;
uint32_t s_seenHash = 0;            // last one answered (or taken note of)
bool     s_soundOwed = false;       // a new episode was found by a read, not remembered from NVS
uint32_t s_artHash = 0;             // the artwork whose picture is on the card
volatile bool s_coverOnSd = false;
bool     s_lastOk = false;
uint32_t s_lastCheckMs = 0;
bool     s_checked = false;
uint32_t s_nextAt = 0;
bool     s_dirty = false;           // NVS to be written, by core 1
bool     s_enabled = true;          // Settings > Podcast notice > Notice
// The picture, decoded on core 0 and written to the card by core 1.
uint16_t *s_handPx = nullptr;
int       s_handW = 0, s_handH = 0;
uint32_t  s_handArt = 0, s_handGen = 0;

struct Lock { Lock() { taskENTER_CRITICAL(&s_mux); } ~Lock() { taskEXIT_CRITICAL(&s_mux); } };

uint32_t fnv(const char *s) {
    uint32_t h = 0x811c9dc5u;
    for (; s && *s; ++s) { h ^= (uint8_t)*s; h *= 0x01000193u; }
    return h ? h : 1;               // 0 means "none" everywhere here
}

// ---- reading the feed (core 0) --------------------------------------------------------------

// GET into a fresh PSRAM buffer, NUL-terminated. HTTP/1.0, so the body is never chunked and is
// read straight off the socket; redirects are followed; the read stops at `stopAt` when given.
// `tooBig` reports a Content-Length over maxLen (the read is abandoned unless stopAt is set).
uint8_t *http_read(const char *url, size_t maxLen, const char *stopAt, size_t *outLen, bool *tooBig) {
    *outLen = 0;
    if (tooBig) *tooBig = false;
    if (WiFi.status() != WL_CONNECTED) return nullptr;
    const bool secure = !strncmp(url, "https://", 8);
    WiFiClient plain;
    WiFiClientSecure *tls = secure ? new WiFiClientSecure() : nullptr;
    if (tls) tls->setInsecure();    // hobby device, as everywhere else on it
    struct Del { WiFiClientSecure *p; ~Del() { delete p; } } del{tls};
    WiFiClient &cli = tls ? static_cast<WiFiClient &>(*tls) : plain;
    HTTPClient http;
    http.setReuse(false);
    http.useHTTP10(true);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    http.setRedirectLimit(5);
    http.setConnectTimeout(8000);
    http.setTimeout(15000);
    if (!http.begin(cli, url)) { Serial.printf("[podcast] begin failed: %s\n", url); return nullptr; }
    http.setUserAgent(ADSB_USER_AGENT);
    const int code = http.GET();
    if (code != 200) {
        Serial.printf("[podcast] HTTP %d: %s\n", code, url);
        http.end(); return nullptr;
    }
    const int len = http.getSize();
    if (len > 0 && (size_t)len > maxLen) {
        if (tooBig) *tooBig = true;
        if (!stopAt) { Serial.printf("[podcast] %d bytes, over %u: %s\n", len, (unsigned)maxLen, url); http.end(); return nullptr; }
    }
    const size_t cap = (len > 0 && (size_t)len < maxLen) ? (size_t)len : maxLen;
    uint8_t *buf = (uint8_t *)heap_caps_malloc(cap + 1, MALLOC_CAP_SPIRAM);
    if (!buf) { http.end(); return nullptr; }
    WiFiClient *stream = http.getStreamPtr();
    size_t got = 0;
    const size_t stopLen = stopAt ? strlen(stopAt) : 0;
    bool found = false;
    uint32_t last = millis();
    // Read, do not ask what is available first. Over TLS, available() only counts what is
    // already decrypted, and a record (up to 16 KB) cannot be decrypted until all of it has
    // arrived. Waiting on available() stalled the first test after 4344 bytes, three TCP
    // segments into Apfelfunk's first record, until the timeout. read() pulls the record in.
    while (got < cap && !found && millis() - last < 15000UL) {
        const size_t want = cap - got < 4096 ? cap - got : 4096;
        const int r = stream->read(buf + got, want);
        if (r > 0) {
            const size_t from = got > stopLen ? got - stopLen : 0;
            got += r; last = millis();
            buf[got] = 0;
            if (stopAt && strstr((const char *)buf + from, stopAt)) found = true;
        } else if (!stream->connected() && !stream->available()) {
            break;
        } else {
            delay(5);
        }
    }
    http.end();
    buf[got] = 0;
    if (!got) { heap_caps_free(buf); return nullptr; }
    *outLen = got;
    return buf;
}

// One UTF-8 code point to what the Orb's fonts can draw: ASCII, the German letters and the
// degree sign. Typographic quotes and dashes become their plain forms, accented Latin letters
// lose the accent, anything else (emoji, mostly) is left out.
void put_cp(uint32_t cp, char *&o, const char *end) {
    auto put = [&](const char *s) { while (*s && o < end) *o++ = *s++; };
    if (cp < 0x80) { if (o < end) *o++ = (char)cp; return; }
    switch (cp) {
        case 0xC4: put("\xC3\x84"); return; case 0xD6: put("\xC3\x96"); return; case 0xDC: put("\xC3\x9C"); return;
        case 0xE4: put("\xC3\xA4"); return; case 0xF6: put("\xC3\xB6"); return; case 0xFC: put("\xC3\xBC"); return;
        case 0xDF: put("\xC3\x9F"); return; case 0xB0: put("\xC2\xB0"); return;
        case 0xA0: case 0x2009: case 0x202F: put(" "); return;
        case 0x201E: case 0x201C: case 0x201D: case 0xAB: case 0xBB: put("\""); return;
        case 0x201A: case 0x2018: case 0x2019: case 0x2039: case 0x203A: put("'"); return;
        case 0x2013: case 0x2014: case 0x2212: put("-"); return;
        case 0x2026: put("..."); return;
        case 0xB7: case 0x2022: put("-"); return;
    }
    if (cp >= 0xC0 && cp <= 0xFF) {        // Latin-1 letters without their accents
        static const char fold[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
        const char c = fold[cp - 0xC0];
        if (o < end) *o++ = c;
    }
}

// The text of an element, with CDATA unwrapped, entities decoded, tags in the text dropped,
// whitespace collapsed and the characters folded to what the fonts have.
void clean_text(const char *s, const char *e, char *out, size_t n) {
    char *o = out; const char *end = out + n - 1;
    bool space = false;
    auto emit = [&](uint32_t cp) {
        if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n') { space = (o != out); return; }
        if (space) { if (o < end) *o++ = ' '; space = false; }
        put_cp(cp, o, end);
    };
    while (s < e && o < end) {
        if (!strncmp(s, "<![CDATA[", 9)) {
            s += 9;
            const char *ce = strstr(s, "]]>");
            if (!ce || ce > e) ce = e;
            while (s < ce && o < end) {
                const uint8_t c = (uint8_t)*s;
                uint32_t cp; int k;
                if (c < 0x80) { cp = c; k = 1; }
                else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; k = 2; }
                else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; k = 3; }
                else { cp = c & 0x07; k = 4; }
                for (int i = 1; i < k && s + i < ce; ++i) cp = (cp << 6) | ((uint8_t)s[i] & 0x3F);
                s += k;
                if (cp == '<') {            // markup inside CDATA (show notes): skip the tag
                    while (s < ce && *s != '>') ++s;
                    if (s < ce) ++s;
                    space = (o != out);
                    continue;
                }
                emit(cp);
            }
            s = ce + 3;
            continue;
        }
        if (*s == '<') { while (s < e && *s != '>') ++s; if (s < e) ++s; continue; }
        if (*s == '&') {
            const char *semi = (const char *)memchr(s, ';', (size_t)(e - s) < 10 ? (size_t)(e - s) : 10);
            if (semi) {
                uint32_t cp = 0;
                if (s[1] == '#') cp = (s[2] == 'x' || s[2] == 'X') ? strtoul(s + 3, nullptr, 16) : strtoul(s + 2, nullptr, 10);
                else if (!strncmp(s, "&amp;", 5))  cp = '&';
                else if (!strncmp(s, "&lt;", 4))   cp = '<';
                else if (!strncmp(s, "&gt;", 4))   cp = '>';
                else if (!strncmp(s, "&quot;", 6)) cp = '"';
                else if (!strncmp(s, "&apos;", 6)) cp = '\'';
                else if (!strncmp(s, "&nbsp;", 6)) cp = ' ';
                if (cp) { emit(cp); s = semi + 1; continue; }
            }
        }
        const uint8_t c = (uint8_t)*s;
        uint32_t cp; int k;
        if (c < 0x80) { cp = c; k = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; k = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; k = 3; }
        else { cp = c & 0x07; k = 4; }
        for (int i = 1; i < k && s + i < e; ++i) cp = (cp << 6) | ((uint8_t)s[i] & 0x3F);
        s += k;
        emit(cp);
    }
    *o = 0;
}

// The text of the first <tag> or <tag ...> between s and e. False when there is none.
bool tag_text(const char *s, const char *e, const char *tag, char *out, size_t n) {
    out[0] = 0;
    const size_t tl = strlen(tag);
    for (const char *p = s; (p = strstr(p, "<")) && p < e; ++p) {
        if (strncmp(p + 1, tag, tl) || (p[1 + tl] != '>' && p[1 + tl] != ' ')) continue;
        const char *b = strchr(p, '>');
        if (!b || b >= e) return false;
        if (b[-1] == '/') return false;                 // <tag/>: empty
        ++b;
        char close[40];
        snprintf(close, sizeof(close), "</%s>", tag);
        const char *ce = strstr(b, close);
        if (!ce || ce > e) return false;
        clean_text(b, ce, out, n);
        return out[0] != 0;
    }
    return false;
}

// The value of attr="..." in the first <tag ...> between s and e.
bool tag_attr(const char *s, const char *e, const char *tag, const char *attr, char *out, size_t n) {
    out[0] = 0;
    const size_t tl = strlen(tag);
    for (const char *p = s; (p = strstr(p, "<")) && p < e; ++p) {
        if (strncmp(p + 1, tag, tl) || p[1 + tl] != ' ') continue;
        const char *te = strchr(p, '>');
        if (!te || te > e) return false;
        char key[24];
        snprintf(key, sizeof(key), "%s=\"", attr);
        const char *v = strstr(p, key);
        if (!v || v > te) return false;
        v += strlen(key);
        const char *ve = strchr(v, '"');
        if (!ve || ve > te) return false;
        size_t k = 0;
        for (; v < ve && k + 1 < n; ++v) {
            if (!strncmp(v, "&amp;", 5)) { out[k++] = '&'; v += 4; } else out[k++] = *v;
        }
        out[k] = 0;
        return k > 0;
    }
    return false;
}

// RFC 822, as RSS dates are: "Wed, 02 Dec 2026 23:24:16 +0000". 0 if it is not one.
uint32_t parse_date(const char *s) {
    static const char *M = "JanFebMarAprMayJunJulAugSepOctNovDec";
    while (*s && !isdigit((unsigned char)*s)) ++s;
    int d = 0, y = 0, hh = 0, mm = 0, ss = 0;
    char mon[4] = "";
    if (sscanf(s, "%d %3s %d %d:%d:%d", &d, mon, &y, &hh, &mm, &ss) < 5) return 0;
    const char *mp = strstr(M, mon);
    if (!mp || !mon[0]) return 0;
    const int m = (int)(mp - M) / 3 + 1;
    if (y < 100) y += 2000;
    // days from civil (Howard Hinnant)
    const int yy = y - (m <= 2);
    const int era = yy / 400;
    const unsigned yoe = (unsigned)(yy - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long days = (long)era * 146097 + (long)doe - 719468;
    long t = days * 86400L + hh * 3600L + mm * 60L + ss;
    const char *z = s;
    for (int sp = 0; *z && sp < 4; ++z) if (*z == ' ') ++sp;    // past "02 Dec 2026 23:24:16 "
    if (*z == '+' || *z == '-') {
        const int v = atoi(z + 1);
        const long off = (v / 100) * 3600L + (v % 100) * 60L;
        t += (*z == '+') ? -off : off;
    }
    return t > 0 ? (uint32_t)t : 0;
}

// "01:51:28", "51:28" or "6688" seconds, to "1:51 h" or "52 min".
void format_duration(const char *s, char *out, size_t n) {
    out[0] = 0;
    int a = 0, b = 0, c = 0;
    const int k = sscanf(s, "%d:%d:%d", &a, &b, &c);
    long secs = k == 3 ? a * 3600L + b * 60L + c : k == 2 ? a * 60L + b : k == 1 ? a : 0;
    if (secs <= 0) return;
    const long mins = (secs + 30) / 60;
    if (mins >= 60) snprintf(out, n, "%ld:%02ld h", mins / 60, mins % 60);
    else            snprintf(out, n, "%ld min", mins);
}

// ---- the picture (core 0) ------------------------------------------------------------------

uint16_t *s_dec = nullptr;
int s_decW = 0, s_decH = 0, s_tgtW = 0, s_tgtH = 0;

// TJpgDec hands over blocks at the decoded size; each pixel lands on its nearest spot in the
// smaller target. A downscale by under 2x after the decoder's own 1/2-1/8, so nearest is enough.
bool cover_out(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bmp) {
    for (int j = 0; j < h; ++j) {
        const int yy = y + j;
        if (yy < 0 || yy >= s_decH) continue;
        const int ty = yy * s_tgtH / s_decH;
        for (int i = 0; i < w; ++i) {
            const int xx = x + i;
            if (xx < 0 || xx >= s_decW) continue;
            s_dec[ty * s_tgtW + xx * s_tgtW / s_decW] = bmp[j * w + i];
        }
    }
    return true;
}

bool decode_cover(const uint8_t *jpg, size_t len, uint16_t *&px, int &w, int &h) {
    px = nullptr;
    uint16_t jw = 0, jh = 0;
    if (TJpgDec.getJpgSize(&jw, &jh, jpg, len) != JDR_OK || !jw || !jh) return false;
    const int big = jw > jh ? jw : jh;
    uint8_t scale = 1;
    while (scale < 8 && big / (scale * 2) >= COVER_PX) scale <<= 1;
    s_decW = (jw + scale - 1) / scale;
    s_decH = (jh + scale - 1) / scale;
    const int dbig = s_decW > s_decH ? s_decW : s_decH;
    s_tgtW = dbig > COVER_PX ? s_decW * COVER_PX / dbig : s_decW;
    s_tgtH = dbig > COVER_PX ? s_decH * COVER_PX / dbig : s_decH;
    if (s_tgtW < 8 || s_tgtH < 8) return false;
    s_dec = (uint16_t *)heap_caps_calloc((size_t)s_tgtW * s_tgtH, 2, MALLOC_CAP_SPIRAM);
    if (!s_dec) return false;
    TJpgDec.setJpgScale(scale);
    TJpgDec.setSwapBytes(false);
    TJpgDec.setCallback(cover_out);
    const JRESULT r = TJpgDec.drawJpg(0, 0, jpg, len);
    if (r != JDR_OK) {
        Serial.printf("[podcast] picture: decode failed (%d), %ux%u\n", (int)r, jw, jh);
        heap_caps_free(s_dec); s_dec = nullptr;
        return false;
    }
    px = s_dec; w = s_tgtW; h = s_tgtH; s_dec = nullptr;
    Serial.printf("[podcast] picture: %ux%u -> %dx%d (1/%d)\n", jw, jh, w, h, scale);
    return true;
}

void fetch_cover(const char *imgUrl, uint32_t artHash, uint32_t gen) {
    uint16_t *px = nullptr; int w = 0, h = 0;
    size_t len = 0;
    uint8_t *jpg = http_read(imgUrl, ART_MAX, nullptr, &len, nullptr);
    if (jpg) { decode_cover(jpg, len, px, w, h); heap_caps_free(jpg); }
    if (!px) {
        // Progressive JPEG, PNG, or too large: the image proxy the flight photos use hands
        // back a small baseline JPEG of it.
        String enc;
        for (const char *p = imgUrl; *p; ++p) {
            const char c = *p;
            if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') enc += c;
            else { char b[4]; snprintf(b, sizeof(b), "%%%02X", (uint8_t)c); enc += b; }
        }
        char prox[600];
        snprintf(prox, sizeof(prox), "https://images.weserv.nl/?url=%s&w=%d&h=%d&fit=inside&output=jpg",
                 enc.c_str(), COVER_PX, COVER_PX);
        jpg = http_read(prox, 256 * 1024, nullptr, &len, nullptr);
        if (jpg) { decode_cover(jpg, len, px, w, h); heap_caps_free(jpg); }
    }
    if (!px) { Serial.println("[podcast] picture: none"); return; }
    uint16_t *drop = nullptr;
    {
        Lock l;
        if (gen != s_gen) drop = px;             // the feed changed while this was on its way
        else { drop = s_handPx; s_handPx = px; s_handW = w; s_handH = h; s_handArt = artHash; s_handGen = gen; }
    }
    if (drop) heap_caps_free(drop);
}

// ---- the notice (core 1) -------------------------------------------------------------------

lv_obj_t     *s_panel = nullptr;
uint8_t      *s_px = nullptr;        // the picture on the glass, RGB565 + alpha
lv_img_dsc_t  s_dsc;
uint32_t      s_shownHash = 0;
uint32_t      s_quietUntil = 0;

lv_color_t GOLD = LV_COLOR_MAKE(0xF5, 0xB3, 0x42);   // the theme's pageAccent, read when the notice goes up

// The card's picture into PSRAM, with rounded, anti-aliased corners. Returns the average colour
// for the glow behind it.
bool load_cover(lv_color_t &avg) {
    if (!s_coverOnSd || !sdcard::mounted()) return false;
    File f = SD.open(COVER_PATH, FILE_READ);
    if (!f) return false;
    uint8_t hd[8];
    if (f.read(hd, 8) != 8 || memcmp(hd, "PCV1", 4)) { f.close(); return false; }
    const int w = hd[4] | hd[5] << 8, h = hd[6] | hd[7] << 8;
    if (w < 8 || h < 8 || w > 256 || h > 256) { f.close(); return false; }
    const size_t n = (size_t)w * h;
    uint16_t *raw = (uint16_t *)heap_caps_malloc(n * 2, MALLOC_CAP_SPIRAM);
    s_px = (uint8_t *)heap_caps_malloc(n * 3, MALLOC_CAP_SPIRAM);
    if (!raw || !s_px || f.read((uint8_t *)raw, n * 2) != (int)(n * 2)) {
        f.close(); if (raw) heap_caps_free(raw); if (s_px) heap_caps_free(s_px); s_px = nullptr; return false;
    }
    f.close();
    uint32_t sr = 0, sg = 0, sb = 0;
    const float R = COVER_RADIUS;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint16_t v = raw[y * w + x];
            sr += v >> 11; sg += (v >> 5) & 0x3F; sb += v & 0x1F;
            // distance into a corner's quarter circle, for the alpha
            const float cx = x + 0.5f < R ? R : (x + 0.5f > w - R ? w - R : x + 0.5f);
            const float cy = y + 0.5f < R ? R : (y + 0.5f > h - R ? h - R : y + 0.5f);
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            const float d = sqrtf(dx * dx + dy * dy) - R;     // > 0 outside the corner
            const int a = d <= -0.5f ? 255 : (d >= 0.5f ? 0 : (int)((0.5f - d) * 255.0f));
            uint8_t *o = s_px + (size_t)(y * w + x) * 3;
            o[0] = v & 0xFF; o[1] = v >> 8; o[2] = (uint8_t)a;
        }
    }
    heap_caps_free(raw);
    avg = lv_color_make((uint8_t)((sr / n) << 3), (uint8_t)((sg / n) << 2), (uint8_t)((sb / n) << 3));
    memset(&s_dsc, 0, sizeof(s_dsc));
    s_dsc.header.always_zero = 0;
    s_dsc.header.w = w; s_dsc.header.h = h;
    s_dsc.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    s_dsc.data_size = (uint32_t)n * 3;
    s_dsc.data = s_px;
    return true;
}

// "Do, 3. Dez." or "Thu, Dec 3", in the Orb's own time zone.
void format_when(uint32_t t, char *out, size_t n) {
    out[0] = 0;
    if (!t) return;
    time_t tt = (time_t)t; struct tm lt;
    localtime_r(&tt, &lt);
    static const char *WD_DE[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
    static const char *WD_EN[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char *MO_DE[] = {"Jan.", "Feb.", "M\xC3\xA4rz", "Apr.", "Mai", "Juni", "Juli", "Aug.", "Sep.", "Okt.", "Nov.", "Dez."};
    static const char *MO_EN[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (lang::de()) snprintf(out, n, "%s, %d. %s", WD_DE[lt.tm_wday], lt.tm_mday, MO_DE[lt.tm_mon]);
    else            snprintf(out, n, "%s, %s %d", WD_EN[lt.tm_wday], MO_EN[lt.tm_mon], lt.tm_mday);
}

// Two lines at most: words come off the end until it fits.
void fit_two_lines(char *t, const lv_font_t *font, int width) {
    const int line = lv_font_get_line_height(font);
    for (int guard = 0; guard < 40; ++guard) {
        lv_point_t sz;
        lv_txt_get_size(&sz, t, font, 0, 0, width, LV_TEXT_FLAG_NONE);
        if (sz.y <= line * 2 + 2) return;
        char *sp = strrchr(t, ' ');
        if (!sp) return;
        *sp = 0;
        size_t l = strlen(t);
        while (l && (t[l - 1] == ',' || t[l - 1] == ':' || t[l - 1] == '-' || t[l - 1] == ' ')) t[--l] = 0;
        if (l + 4 < 120) strcat(t, "...");
        // the "..." is taken off again by the next pass if this still does not fit
        if (guard < 39) {
            lv_txt_get_size(&sz, t, font, 0, 0, width, LV_TEXT_FLAG_NONE);
            if (sz.y <= line * 2 + 2) return;
            t[strlen(t) - 3] = 0;
        }
    }
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t col) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, col, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}

void raise(const Episode &e) {
    GOLD = lv_color_hex(theme_style::settings().pageAccent);
    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_panel, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_panel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_panel, 0, 0);
    lv_obj_set_style_radius(s_panel, 0, 0);
    lv_obj_set_style_pad_all(s_panel, 0, 0);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *col = lv_obj_create(s_panel);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, 380, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(col, 6, 0);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    lv_color_t avg;
    if (load_cover(avg)) {
        lv_obj_t *img = lv_img_create(col);
        lv_img_set_src(img, &s_dsc);
        // A soft glow in the picture's own colour, the way a lit screen spills onto a desk.
        lv_obj_set_style_radius(img, COVER_RADIUS, 0);
        lv_obj_set_style_shadow_width(img, 70, 0);
        lv_obj_set_style_shadow_spread(img, 4, 0);
        lv_obj_set_style_shadow_color(img, avg, 0);
        lv_obj_set_style_shadow_opa(img, LV_OPA_50, 0);
        lv_obj_t *gap = lv_obj_create(col);
        lv_obj_remove_style_all(gap);
        lv_obj_set_size(gap, 1, 8);
    }

    lv_obj_t *head = label(col, tr("NEW EPISODE", "NEUE FOLGE"), &font_de_16, GOLD);
    lv_obj_set_style_text_letter_space(head, 2, 0);

    char title[124];
    snprintf(title, sizeof(title), "%s", e.title[0] ? e.title : e.show);
    fit_two_lines(title, &font_de_24, 360);
    lv_obj_t *t = label(col, title, &font_de_24, lv_color_hex(0xF2F0EA));
    lv_obj_set_width(t, 360);
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);

    char when[32]; format_when(e.when, when, sizeof(when));
    char meta[140] = "";
    auto add = [&](const char *s) {
        if (!s[0]) return;
        if (meta[0]) strncat(meta, "  |  ", sizeof(meta) - strlen(meta) - 1);
        strncat(meta, s, sizeof(meta) - strlen(meta) - 1);
    };
    add(e.show); add(when); add(e.dur);
    lv_obj_t *m = label(col, meta, &font_de_16, lv_color_hex(0xA9B0B8));
    lv_obj_set_width(m, 340);
    lv_label_set_long_mode(m, LV_LABEL_LONG_DOT);

    lv_obj_t *gap2 = lv_obj_create(col);
    lv_obj_remove_style_all(gap2);
    lv_obj_set_size(gap2, 1, 8);

    lv_obj_t *ok = lv_obj_create(col);
    lv_obj_remove_style_all(ok);
    lv_obj_set_size(ok, 120, 44);
    lv_obj_set_style_radius(ok, 22, 0);
    lv_obj_set_style_bg_color(ok, GOLD, 0);
    lv_obj_set_style_bg_opa(ok, LV_OPA_COVER, 0);
    lv_obj_clear_flag(ok, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *okl = label(ok, "OK", &font_de_20, lv_color_hex(0x1A1206));
    lv_obj_center(okl);

    lv_obj_center(col);
    lv_obj_invalidate(lv_layer_top());
}

void take_down() {
    if (s_panel) { lv_obj_del(s_panel); s_panel = nullptr; }
    if (s_px) { heap_caps_free(s_px); s_px = nullptr; }
    if (lv_obj_t *scr = lv_scr_act()) lv_obj_invalidate(scr);
    lv_obj_invalidate(lv_layer_top());
}

bool may_raise() {
    if (app_shell::count() == 0 || (int32_t)(millis() - s_quietUntil) < 0) return false;
    if (update_ui::awaitingAck() || knob_help::showing() || wind_notice::showing() || alarm_clock::showing()) return false;
    if (app_shell::browsing() || app_shell::onSettings()) return false;
    return true;
}

void save_pending(Preferences &p, const Episode &e, uint32_t hash) {
    p.putUInt("pcNew", hash);
    p.putString("pcShow", e.show);
    p.putString("pcTitle", e.title);
    p.putUInt("pcWhen", e.when);
    p.putString("pcDur", e.dur);
}

}  // namespace

// ---- public ----------------------------------------------------------------------------------

void begin() {
    Preferences p; p.begin(NS, true);
    char feed[256] = PODCAST_DEFAULT_FEED;   // never set: the default; set to "" stays ""
    Episode pend; uint32_t pendHash = 0, seen = 0, art = 0;
    if (p.isKey("pcFeed")) p.getString("pcFeed", feed, sizeof(feed));
    seen = p.getUInt("pcSeen", 0);
    const bool on = p.getBool("pcOn", true);
    art = p.getUInt("pcArt", 0);
    pendHash = p.getUInt("pcNew", 0);
    if (pendHash) {
        if (p.isKey("pcShow"))  p.getString("pcShow", pend.show, sizeof(pend.show));
        if (p.isKey("pcTitle")) p.getString("pcTitle", pend.title, sizeof(pend.title));
        pend.when = p.getUInt("pcWhen", 0);
        if (p.isKey("pcDur"))   p.getString("pcDur", pend.dur, sizeof(pend.dur));
    }
    p.end();
    const bool onCard = art && sdcard::mounted() && SD.exists(COVER_PATH);
    {
        Lock lk;
        snprintf(s_feed, sizeof(s_feed), "%s", feed);
        s_seenHash = seen; s_artHash = art;
        s_pending = pend; s_pendingHash = pendHash;
        if (pendHash) { s_latest = pend; s_latestHash = pendHash; s_haveLatest = true; }
        s_coverOnSd = onCard;
        s_enabled = on;
        s_nextAt = millis() + FIRST_READ_MS;
    }
    s_quietUntil = millis() + 10000UL;
    Serial.printf("[podcast] feed %s, waiting %s, picture %s\n", feed[0] ? "set" : "none",
                  pendHash ? "yes" : "no", onCard ? "on card" : "none");
}

void setFeed(const char *in) {
    char url[256] = "";
    // trim, and accept only what a GET can fetch
    while (in && *in && isspace((unsigned char)*in)) ++in;
    snprintf(url, sizeof(url), "%s", in ? in : "");
    for (size_t l = strlen(url); l && isspace((unsigned char)url[l - 1]); ) url[--l] = 0;
    if (strncmp(url, "https://", 8) && strncmp(url, "http://", 7)) url[0] = 0;
    {
        Lock lk;
        if (!strcmp(url, s_feed)) { s_nextAt = millis(); return; }    // same feed: just read it now
        snprintf(s_feed, sizeof(s_feed), "%s", url);
        ++s_gen;
        s_seenHash = 0; s_pendingHash = 0; s_latestHash = 0; s_haveLatest = false;
        s_artHash = 0; s_coverOnSd = false; s_checked = false; s_soundOwed = false;
        s_nextAt = millis();
    }
    if (s_panel) { take_down(); s_shownHash = 0; }
    if (sdcard::mounted() && SD.exists(COVER_PATH)) SD.remove(COVER_PATH);
    Preferences p; p.begin(NS, false);
    p.putString("pcFeed", url);
    p.putUInt("pcSeen", 0); p.putUInt("pcNew", 0); p.putUInt("pcArt", 0);
    p.end();
    diag::log("podcast feed %s", url[0] ? "set" : "cleared");
}

void feed(char *out, size_t n) { Lock lk; snprintf(out, n, "%s", s_feed); }

bool enabled() { Lock lk; return s_enabled; }

void setEnabled(bool on) {
    {
        Lock lk;
        if (s_enabled == on) return;
        s_enabled = on;
        if (on) s_nextAt = millis();             // on again: read now rather than in 4 hours
    }
    // Off takes a notice down without answering it: it is still new when the notice comes on again.
    if (!on && s_panel) { take_down(); s_shownHash = 0; }
    Preferences p; p.begin(NS, false); p.putBool("pcOn", on); p.end();
    diag::log("podcast notice %s", on ? "on" : "off");
}

void status(Status &s) {
    Lock lk;
    snprintf(s.show, sizeof(s.show), "%s", s_latest.show);
    snprintf(s.title, sizeof(s.title), "%s", s_latest.title);
    s.when = s_latest.when;
    snprintf(s.dur, sizeof(s.dur), "%s", s_latest.dur);
    s.haveEpisode = s_haveLatest;
    s.pending = s_pendingHash != 0;
    s.lastOk = s_lastOk;
    s.lastCheckS = s_checked ? (millis() - s_lastCheckMs) / 1000UL : UINT32_MAX;
    s.haveCover = s_coverOnSd;
    s.enabled = s_enabled;
}

void showAgain() {
    Lock lk;
    if (!s_haveLatest) return;
    s_pending = s_latest; s_pendingHash = s_latestHash;
    s_soundOwed = true; s_dirty = true;
}

bool fetchWanted() {
    Lock lk;
    return s_enabled && s_feed[0] && WiFi.status() == WL_CONNECTED && (int32_t)(millis() - s_nextAt) >= 0;
}

void fetch() {
    char url[256]; uint32_t gen;
    {
        Lock lk;
        snprintf(url, sizeof(url), "%s", s_feed);
        gen = s_gen;
        s_nextAt = millis() + RETRY_MS;          // unless it works
    }
    if (!url[0]) return;
    NetTlsPermit tls;
    size_t len = 0;
    uint8_t *buf = http_read(url, FEED_MAX, "</item>", &len, nullptr);
    Episode e; char guid[200] = "", img[300] = "";
    bool ok = false;
    if (buf) {
        const char *s = (const char *)buf, *end = s + len;
        const char *item = strstr(s, "<item");
        const char *itemEnd = item ? strstr(item, "</item>") : nullptr;
        if (item && itemEnd) {
            tag_text(s, item, "title", e.show, sizeof(e.show));
            tag_text(item, itemEnd, "title", e.title, sizeof(e.title));
            char d[64];
            if (tag_text(item, itemEnd, "pubDate", d, sizeof(d))) e.when = parse_date(d);
            if (tag_text(item, itemEnd, "itunes:duration", d, sizeof(d))) format_duration(d, e.dur, sizeof(e.dur));
            if (!tag_text(item, itemEnd, "guid", guid, sizeof(guid)) && !tag_text(item, itemEnd, "link", guid, sizeof(guid)))
                snprintf(guid, sizeof(guid), "%s|%lu", e.title, (unsigned long)e.when);
            // The episode's own picture when it has one, else the podcast's.
            if (!tag_attr(item, itemEnd, "itunes:image", "href", img, sizeof(img))
                && !tag_attr(s, item, "itunes:image", "href", img, sizeof(img)))
                tag_text(s, item, "url", img, sizeof(img));
            ok = e.title[0] != 0;
        } else {
            Serial.printf("[podcast] no complete <item> in the first %u bytes\n", (unsigned)len);
        }
        (void)end;
        heap_caps_free(buf);
    }
    const uint32_t hash = ok ? fnv(guid) : 0;
    const uint32_t artHash = img[0] ? fnv(img) : 0;
    bool wantArt = false;
    {
        Lock lk;
        if (gen != s_gen) return;                // the feed was changed meanwhile
        s_checked = true; s_lastCheckMs = millis(); s_lastOk = ok;
        if (ok) {
            s_latest = e; s_latestHash = hash; s_haveLatest = true;
            if (!s_seenHash && !s_pendingHash) {
                s_seenHash = hash; s_dirty = true;            // the first read only takes note
            } else if (hash != s_seenHash && hash != s_pendingHash) {
                s_pending = e; s_pendingHash = hash; s_soundOwed = true; s_dirty = true;
            }
            s_nextAt = millis() + CHECK_EVERY_MS;
            wantArt = artHash && (artHash != s_artHash || !s_coverOnSd) && !s_handPx;
        }
    }
    Serial.printf("[podcast] %s: \"%s\" (%s)%s\n", ok ? "read" : "failed", e.title, e.show,
                  hash && hash == s_pendingHash ? "  NEW" : "");
    if (wantArt) fetch_cover(img, artHash, gen);
}

bool tick() {
    // A picture handed over by the network task goes to the card.
    uint16_t *px = nullptr; int w = 0, h = 0; uint32_t art = 0, gen = 0;
    {
        Lock lk;
        if (s_handPx) { px = s_handPx; w = s_handW; h = s_handH; art = s_handArt; gen = s_handGen; s_handPx = nullptr; }
    }
    if (px) {
        bool stored = false;
        if (sdcard::mounted()) {
            if (!SD.exists(COVER_DIR)) SD.mkdir(COVER_DIR);
            File f = SD.open(COVER_PATH, FILE_WRITE);
            if (f) {
                const uint8_t hd[8] = { 'P', 'C', 'V', '1', (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h, (uint8_t)(h >> 8) };
                const size_t bytes = (size_t)w * h * 2;
                stored = f.write(hd, 8) == 8 && f.write((const uint8_t *)px, bytes) == bytes;
                f.close();
            }
        }
        heap_caps_free(px);
        bool same;
        { Lock lk; same = gen == s_gen; if (same && stored) { s_artHash = art; s_coverOnSd = true; } }
        if (same && stored) { Preferences p; p.begin(NS, false); p.putUInt("pcArt", art); p.end(); }
        Serial.printf("[podcast] picture %s\n", stored ? "stored on the card" : "NOT stored (no card?)");
    }

    // What the network task decided, into NVS.
    bool dirty; uint32_t seen, pend; Episode e;
    {
        Lock lk;
        dirty = s_dirty; s_dirty = false;
        seen = s_seenHash; pend = s_pendingHash; e = s_pending;
    }
    if (dirty) {
        Preferences p; p.begin(NS, false);
        p.putUInt("pcSeen", seen);
        if (pend) save_pending(p, e, pend); else p.putUInt("pcNew", 0);
        p.end();
    }

    // Up, when something is waiting and the glass is free.
    if (s_panel || !pend || !enabled() || !may_raise()) return false;
    bool sound;
    { Lock lk; sound = s_soundOwed; s_soundOwed = false; e = s_pending; pend = s_pendingHash; }
    if (!pend) return false;
    raise(e);
    s_shownHash = pend;
    if (sound) audio_play(AUDIO_SPECIAL);        // silent when muted or at night, as every cue is
    diag::log("podcast notice up");
    return true;
}

bool showing() { return s_panel != nullptr; }

void dismiss() {
    if (!s_panel) return;
    take_down();
    uint32_t seen; bool cleared;
    {
        Lock lk;
        if (s_shownHash) s_seenHash = s_shownHash;
        // A newer episode found while this one was up stays waiting, and goes up next.
        cleared = s_pendingHash == s_shownHash;
        if (cleared) s_pendingHash = 0;
        seen = s_seenHash;
    }
    s_shownHash = 0;
    Preferences p; p.begin(NS, false);
    p.putUInt("pcSeen", seen);
    if (cleared) p.putUInt("pcNew", 0);
    p.end();
    Serial.println("[podcast] notice answered");
}

}  // namespace podcast

#else   // the simulator: no network, no card, never a notice

namespace podcast {
void begin() {}
void setFeed(const char *) {}
void feed(char *out, size_t n) { if (n) out[0] = 0; }
bool enabled() { return true; }
void setEnabled(bool) {}
void status(Status &s) { s = Status{}; s.lastCheckS = 0xFFFFFFFFu; }
void showAgain() {}
bool fetchWanted() { return false; }
void fetch() {}
bool tick() { return false; }
bool showing() { return false; }
void dismiss() {}
}

#endif
