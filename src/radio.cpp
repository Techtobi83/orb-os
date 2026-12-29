// Internet radio. Two sides, both on core 0:
//
//   fetch  - the network task itself (radio::serviceNet), which stands down from everything
//            else while a station plays. Opens the station's URL (HTTP or HTTPS, redirects followed), strips the ICY
//            metadata out of the byte stream (that is where the song title comes from) and
//            pours the MP3 bytes into a ring buffer in PSRAM.
//   decode - takes bytes from the ring, decodes MP3 frames with minimp3 (public domain,
//            lib/minimp3) and writes the PCM to the speaker through audio_stream_write().
//
// The ring is what keeps the sound steady: about four seconds of a 128 kbit/s stream, and
// playback starts only once a second's worth is in. A network hiccup empties the ring instead
// of the speaker; if it runs dry the screen says "Buffering" and playback resumes by itself.
//
// Memory, the reason for most of the shape of this file: internal RAM is scarce (a TLS session
// needs most of what is left), so everything that can live in PSRAM does: the ring, the
// decoder's state, the decode task's stack and the decoder's 16 KB scratch, which minimp3
// keeps on the stack. Only the TLS session takes internal RAM, which is why the network task
// fetches nothing else while a station plays (see busy()).
#include "radio.h"
#include "audio.h"
#include "config.h"
#include "diag_log.h"
#include "lang.h"
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "esp_heap_caps.h"
#include <type_traits>

#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#include "minimp3.h"

namespace {

// ---- settings ----------------------------------------------------------------------------
char s_name[radio::MAX_STATIONS][33];
char s_url[radio::MAX_STATIONS][201];
volatile int s_sel = 0;
volatile int s_vol = 40;
uint32_t s_volDirtyAt = 0;            // millis() of the last change not yet written

// ---- state shared between the UI and the tasks --------------------------------------------
volatile bool     s_want = false;     // somebody pressed Play
volatile uint32_t s_gen  = 0;         // bumped on play/stop/station change: start over
volatile uint32_t s_changes = 0;
char s_status[48] = "";
char s_title[96]  = "";
portMUX_TYPE s_txtMux = portMUX_INITIALIZER_UNLOCKED;

void set_status(const char *s) {
    portENTER_CRITICAL(&s_txtMux);
    snprintf(s_status, sizeof(s_status), "%s", s);
    portEXIT_CRITICAL(&s_txtMux);
    ++s_changes;
}
void set_title(const char *s) {
    portENTER_CRITICAL(&s_txtMux);
    snprintf(s_title, sizeof(s_title), "%s", s);
    portEXIT_CRITICAL(&s_txtMux);
    ++s_changes;
}

// ---- the ring: fetch writes, decode reads -------------------------------------------------
constexpr size_t RING_SIZE = 64 * 1024;
constexpr size_t PREBUFFER = 16 * 1024;     // ~1 s at 128 kbit/s before the first sound
uint8_t *s_ring = nullptr;
volatile size_t s_rHead = 0, s_rTail = 0;   // head: next write, tail: next read
volatile uint32_t s_ringGen = 0;            // the generation the bytes in the ring belong to
portMUX_TYPE s_ringMux = portMUX_INITIALIZER_UNLOCKED;

size_t ring_used() {
    portENTER_CRITICAL(&s_ringMux);
    const size_t u = (s_rHead + RING_SIZE - s_rTail) % RING_SIZE;
    portEXIT_CRITICAL(&s_ringMux);
    return u;
}
void ring_clear(uint32_t gen) {
    portENTER_CRITICAL(&s_ringMux);
    s_rHead = s_rTail = 0;
    s_ringGen = gen;
    portEXIT_CRITICAL(&s_ringMux);
}
// Writes what fits; returns how much that was.
size_t ring_write(const uint8_t *p, size_t n) {
    const size_t freeB = RING_SIZE - 1 - ring_used();
    if (n > freeB) n = freeB;
    size_t head = s_rHead;
    for (size_t i = 0; i < n; ) {
        const size_t run = min(n - i, RING_SIZE - head);
        memcpy(s_ring + head, p + i, run);
        head = (head + run) % RING_SIZE;
        i += run;
    }
    portENTER_CRITICAL(&s_ringMux);
    s_rHead = head;
    portEXIT_CRITICAL(&s_ringMux);
    return n;
}
size_t ring_read(uint8_t *p, size_t n) {
    const size_t used = ring_used();
    if (n > used) n = used;
    size_t tail = s_rTail;
    for (size_t i = 0; i < n; ) {
        const size_t run = min(n - i, RING_SIZE - tail);
        memcpy(p + i, s_ring + tail, run);
        tail = (tail + run) % RING_SIZE;
        i += run;
    }
    portENTER_CRITICAL(&s_ringMux);
    s_rTail = tail;
    portEXIT_CRITICAL(&s_ringMux);
    return n;
}

bool still_wanted(uint32_t gen) { return s_want && s_gen == gen; }

// The network task's watchdog (main.cpp net_watch) restarts the Orb when the task sits in one
// stage for ten minutes. A station plays for longer than that, so the stream says it is alive.
void (*s_alive)() = nullptr;
uint32_t s_aliveAt = 0;
void alive() {
    if (s_alive && millis() - s_aliveAt > 1000) { s_aliveAt = millis(); s_alive(); }
}

// The fetch task's working buffers, in PSRAM (static arrays would have sat in internal RAM).
constexpr size_t NET_BUF = 1024;
uint8_t *s_netBuf = nullptr;
char    *s_meta   = nullptr;          // ICY metadata: up to 255 x 16 bytes

// ---- fetch --------------------------------------------------------------------------------
struct Url { bool tls; char host[96]; uint16_t port; char path[400]; };

// Text the fetch side works in, in PSRAM: it runs on the network task, whose stack has a few
// KB to spare and needs them for the TLS handshake. A CDN's redirect carries a token in the
// address: about 200 characters, measured on WDR's.
struct NetScratch { char url[480]; char next[480]; char line[480]; Url u; };
NetScratch *s_ns = nullptr;

bool parse_url(const char *u, Url &out) {
    if (!strncmp(u, "https://", 8))     { out.tls = true;  out.port = 443; u += 8; }
    else if (!strncmp(u, "http://", 7)) { out.tls = false; out.port = 80;  u += 7; }
    else return false;
    const char *slash = strchr(u, '/');
    const size_t hostLen = slash ? (size_t)(slash - u) : strlen(u);
    if (hostLen == 0 || hostLen >= sizeof(out.host)) return false;
    memcpy(out.host, u, hostLen); out.host[hostLen] = 0;
    if (char *colon = strchr(out.host, ':')) { out.port = (uint16_t)atoi(colon + 1); *colon = 0; }
    snprintf(out.path, sizeof(out.path), "%s", slash ? slash : "/");
    return out.host[0] && out.port;
}

// One line of the response head, without its CR LF. False on timeout or a dropped link.
template <class C>
bool read_line(C &c, char *buf, size_t cap, uint32_t gen) {
    size_t n = 0;
    const uint32_t until = millis() + 8000;
    while ((int32_t)(millis() - until) < 0 && still_wanted(gen)) {
        if (!c.available()) { if (!c.connected()) return false; delay(5); continue; }
        const int ch = c.read();
        if (ch < 0) continue;
        if (ch == '\n') { buf[n] = 0; if (n && buf[n - 1] == '\r') buf[n - 1] = 0; return true; }
        if (n + 1 < cap) buf[n++] = (char)ch;
    }
    return false;
}

// StreamTitle='Artist - Song';StreamUrl='...';
void parse_icy(const char *meta) {
    const char *t = strstr(meta, "StreamTitle='");
    if (!t) return;
    t += 13;
    const char *end = strstr(t, "';");
    if (!end) end = t + strlen(t);
    char buf[96];
    size_t n = (size_t)(end - t);
    if (n >= sizeof(buf)) n = sizeof(buf) - 1;
    memcpy(buf, t, n); buf[n] = 0;
    set_title(buf);
}

const char *const REDIRECT = "redirect";
const char *const NO_CONNECTION = "\x01";   // hop() could not connect; see stream_url()

// One request on an open connection. Returns nullptr when the stream stopped being wanted,
// REDIRECT with `next` filled in, or a failure text for the screen. A template rather than a
// WiFiClient&: connect() is not virtual, and through a base reference the TLS client would
// have connected in the clear.
template <class C>
const char *hop(C &c, const Url &u, uint32_t gen, char *next, size_t nextCap) {
    set_status(tr("Connecting...", "Verbinde..."));
    if (!c.connect(u.host, u.port, 8000)) {
        Serial.printf("[radio] connect to %s:%u failed (internal largest %u)\n", u.host, (unsigned)u.port,
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if constexpr (std::is_same<C, WiFiClientSecure>::value) {
            char why[100] = "";
            const int e = c.lastError(why, sizeof(why));
            Serial.printf("[radio] TLS error %d: %s\n", e, why);
        }
        return NO_CONNECTION;
    }
    // HTTP/1.0 on purpose: no chunked transfer to undo, and Icecast answers it the same.
    c.printf("GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: " ORB_USER_AGENT "\r\n"
             "Icy-MetaData: 1\r\nAccept: */*\r\nConnection: close\r\n\r\n", u.path, u.host);
    char *const line = s_ns->line;
    const size_t LINE = sizeof(s_ns->line);
    if (!read_line(c, line, LINE, gen)) { c.stop(); return still_wanted(gen) ? tr("No answer", "Keine Antwort") : nullptr; }
    // "HTTP/1.1 200 OK" or Shoutcast's "ICY 200 OK"
    const char *sp = strchr(line, ' ');
    const int code = sp ? atoi(sp + 1) : 0;
    int metaInt = 0;
    bool mpeg = true;
    next[0] = 0;
    while (read_line(c, line, LINE, gen) && line[0]) {
        if (!strncasecmp(line, "icy-metaint:", 12)) metaInt = atoi(line + 12);
        else if (!strncasecmp(line, "location:", 9)) {
            const char *v = line + 9; while (*v == ' ') ++v;
            snprintf(next, nextCap, "%s", v);
        } else if (!strncasecmp(line, "content-type:", 13)) {
            const char *v = line + 13; while (*v == ' ') ++v;
            mpeg = !strncasecmp(v, "audio/mpeg", 10) || !strncasecmp(v, "audio/mp3", 9) ||
                   !strncasecmp(v, "application/octet-stream", 24);
        }
    }
    if (!still_wanted(gen)) { c.stop(); return nullptr; }
    if (code >= 300 && code < 400 && next[0]) { c.stop(); Serial.printf("[radio] %d -> %s\n", code, next); return REDIRECT; }
    if (code != 200) {
        c.stop();
        Serial.printf("[radio] HTTP %d from %s\n", code, u.host);
        static char err[40];
        snprintf(err, sizeof(err), tr("Station answers %d", "Sender antwortet %d"), code);
        return err;
    }
    if (!mpeg) { c.stop(); return tr("Not an MP3 stream", "Kein MP3-Stream"); }
    Serial.printf("[radio] streaming %s (metaint %d)\n", u.host, metaInt);
    diag::log("radio: %s", u.host);
    set_status(tr("Buffering...", "Puffere..."));

    // The body: MP3 bytes, interrupted every metaInt bytes by a length byte (x16) and that
    // much metadata.
    uint8_t *const buf = s_netBuf;      // PSRAM, see radio::begin()
    char *const meta = s_meta;
    int untilMeta = metaInt;
    uint32_t lastData = millis();
    while (still_wanted(gen)) {
        const int avail = c.available();
        if (avail <= 0) {
            if (!c.connected()) { c.stop(); return tr("Stream ended", "Stream beendet"); }
            if (millis() - lastData > 10000) { c.stop(); return tr("Stream stalled", "Stream hängt"); }
            delay(10);
            continue;
        }
        lastData = millis();
        alive();
        if (metaInt > 0 && untilMeta == 0) {
            const int lenByte = c.read();
            if (lenByte < 0) continue;
            const int mlen = lenByte * 16;
            if (mlen > 0) {
                int got = 0;
                const uint32_t until = millis() + 3000;
                while (got < mlen && (int32_t)(millis() - until) < 0 && still_wanted(gen)) {
                    const int r = c.read((uint8_t *)meta + got, mlen - got);
                    if (r > 0) got += r; else delay(5);
                }
                meta[got] = 0;
                parse_icy(meta);
            }
            untilMeta = metaInt;
            continue;
        }
        int want = avail < (int)NET_BUF ? avail : (int)NET_BUF;
        if (metaInt > 0 && want > untilMeta) want = untilMeta;
        const int r = c.read(buf, want);
        if (r <= 0) continue;
        if (metaInt > 0) untilMeta -= r;
        // Full ring: wait for the speaker to make room. Real time sets the pace.
        size_t off = 0;
        while (off < (size_t)r && still_wanted(gen)) {
            off += ring_write(buf + off, r - off);
            if (off < (size_t)r) delay(20);
        }
    }
    c.stop();
    return nullptr;
}

// Plays one URL until it ends, fails or is no longer wanted, following redirects.
const char *stream_url(const char *startUrl, uint32_t gen) {
    char *const url = s_ns->url;
    char *const next = s_ns->next;
    Url &u = s_ns->u;
    snprintf(url, sizeof(s_ns->url), "%s", startUrl);
    for (int n = 0; n < 5; ++n) {
        if (!parse_url(url, u)) return tr("Invalid address", "Ungültige Adresse");
        const char *r;
        if (u.tls) {
            WiFiClientSecure c;
            c.setInsecure();   // a radio stream, not a secret: no root store on a hobby device
            r = hop(c, u, gen, next, sizeof(s_ns->next));
            // HTTPS that could not even connect: this board's TLS takes two ~16 KB blocks of
            // INTERNAL RAM for the handshake (the precompiled mbedTLS allocates nowhere else),
            // and they are rarely there. A radio stream is public, so the same server is asked
            // over plain HTTP, which Icecast serves alike; WDR's https address redirects to
            // plain HTTP itself (measured 2026-12-11).
            if (r == NO_CONNECTION && still_wanted(gen)) {
                Serial.println("[radio] TLS failed; trying the same address over http");
                u.tls = false;
                if (u.port == 443) u.port = 80;
                WiFiClient pc;
                r = hop(pc, u, gen, next, sizeof(s_ns->next));
            }
        } else {
            WiFiClient c;
            r = hop(c, u, gen, next, sizeof(s_ns->next));
        }
        if (r == NO_CONNECTION) return tr("No connection", "Keine Verbindung");
        if (r != REDIRECT) return r;
        snprintf(url, sizeof(s_ns->url), "%s", next);
    }
    return tr("Too many redirects", "Zu viele Umleitungen");
}


// ---- decode -------------------------------------------------------------------------------
constexpr size_t IN_CAP = 16 * 1024;

// The copy radio::tap() hands out: written here, read by the loop task. A reader may catch a few
// samples of the next frame, which a picture never notices, so there is no lock.
constexpr int TAP_N = 1024;                                    // a power of two
int16_t *s_tap = nullptr;
volatile uint32_t s_tapAt = 0;
volatile bool s_sounding = false;

void tap_in(const int16_t *pcm, int samples, int channels, int hz) {
    if (!s_tap) return;
    const int step = hz > 30000 ? 4 : 2;
    uint32_t at = s_tapAt;
    for (int i = 0; i + step <= samples; i += step) {
        int32_t sum = 0;
        for (int k = 0; k < step; ++k) sum += channels == 2 ? (pcm[(i + k) * 2] + pcm[(i + k) * 2 + 1]) / 2 : pcm[i + k];
        s_tap[at++ & (TAP_N - 1)] = (int16_t)(sum / step);
    }
    s_tapAt = at;
}

void decode_task(void *) {
    s_tap = (int16_t *)heap_caps_calloc(TAP_N, sizeof(int16_t), MALLOC_CAP_SPIRAM);
    uint8_t *in = (uint8_t *)heap_caps_malloc(IN_CAP, MALLOC_CAP_SPIRAM);
    int16_t *pcm = (int16_t *)heap_caps_malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    mp3dec_t *dec = (mp3dec_t *)heap_caps_malloc(sizeof(mp3dec_t), MALLOC_CAP_SPIRAM);
    if (!in || !pcm || !dec) { Serial.println("[radio] decoder buffers failed"); vTaskDelete(nullptr); return; }
    size_t inLen = 0;
    uint32_t myGen = 0xFFFFFFFF;
    bool started = false, open = false;
    for (;;) {
        const uint32_t gen = s_gen;
        s_sounding = open;
        if (!s_want) {
            if (open) { audio_stream_close(); open = false; }
            inLen = 0; started = false; myGen = gen;
            delay(50);
            continue;
        }
        if (gen != myGen || s_ringGen != gen) {          // a new start: forget what was here
            if (open) { audio_stream_close(); open = false; }
            mp3dec_init(dec);
            inLen = 0; started = false; myGen = gen;
            if (s_ringGen != gen) { delay(20); continue; }   // the fetch side has not caught up
        }
        if (!started) {
            if (ring_used() + inLen < PREBUFFER) { delay(30); continue; }
            started = true;
        }
        inLen += ring_read(in + inLen, IN_CAP - inLen);
        if (inLen < 2048 && ring_used() == 0) {               // ran dry: wait for a cushion again
            set_status(tr("Buffering...", "Puffere..."));
            if (open) { audio_stream_close(); open = false; } // silence, not a stuck buzz
            started = false;
            delay(30);
            continue;
        }
        mp3dec_frame_info_t info;
        const uint32_t t0 = micros();
        const int samples = mp3dec_decode_frame(dec, in, (int)inLen, pcm, &info);
        {   // how the decoder keeps up: once a minute while playing
            static uint32_t s_frames = 0, s_us = 0, s_wus = 0, s_logAt = 0;
            s_us += micros() - t0;
            if (samples > 0) ++s_frames;
            if (millis() - s_logAt > 60000) {
                if (s_frames) Serial.printf("[radio] %u frames, decode %u us/frame, write %u us/frame, ring %u KB, %d Hz %d ch\n",
                                            (unsigned)s_frames, (unsigned)(s_us / s_frames), (unsigned)(s_wus / s_frames),
                                            (unsigned)(ring_used() / 1024), info.hz, info.channels);
                s_frames = 0; s_us = 0; s_wus = 0; s_logAt = millis();
            }
        }
        if (info.frame_bytes > 0) {
            const size_t used = (size_t)info.frame_bytes > inLen ? inLen : (size_t)info.frame_bytes;
            memmove(in, in + used, inLen - used);
            inLen -= used;
        } else if (inLen == IN_CAP) {
            inLen = 0;                                        // 16 KB without a frame: not MP3
        }
        if (samples <= 0) { if (info.frame_bytes == 0) delay(5); continue; }
        if (!audio_stream_open((uint32_t)info.hz)) { delay(100); continue; }   // cheap when the rate is unchanged
        if (!open) { open = true; set_status(tr("Playing", "Spielt")); }
        tap_in(pcm, samples, info.channels, info.hz);
        if (!audio_stream_write(pcm, (size_t)samples, info.channels, s_vol)) {
            // The alarm took the speaker.
            audio_stream_close(); open = false;
            s_want = false; ++s_gen;
            set_status(tr("Stopped for the alarm", "Für den Wecker gestoppt"));
        }
    }
}

int first_with_url(int from, int dir) {
    for (int k = 0; k < radio::MAX_STATIONS; ++k) {
        const int i = ((from + dir * k) % radio::MAX_STATIONS + radio::MAX_STATIONS) % radio::MAX_STATIONS;
        if (s_url[i][0]) return i;
    }
    return -1;
}

void key(char *out, const char *pre, int i) { snprintf(out, 8, "%s%d", pre, i); }

}  // namespace

// One go at the chosen station, on the network task (see radio.h): returns when the stream
// ends, fails (after a few seconds' pause, so the next call is the retry) or is stopped.
void radio::serviceNet(void (*aliveFn)()) {
    s_alive = aliveFn;
    if (!s_want) return;
    const uint32_t gen = s_gen;
    ring_clear(gen);
    if (!s_ns) return;
    char url[201];
    snprintf(url, sizeof(url), "%s", s_url[s_sel]);
    if (!url[0]) { s_want = false; set_status(tr("No station set", "Kein Sender eingetragen")); return; }
    if (WiFi.status() != WL_CONNECTED) {
        set_status(tr("No WiFi", "Kein WLAN"));
        for (int i = 0; i < 30 && still_wanted(gen); ++i) delay(100);
        return;
    }
    const char *why = stream_url(url, gen);
    if (why && still_wanted(gen)) {
        // Try again in a few seconds: a station that drops its listeners now and then is
        // normal, and the person pressed Play, not "Play once".
        set_status(why);
        Serial.printf("[radio] %s; retrying\n", why);
        for (int i = 0; i < 50 && still_wanted(gen); ++i) { delay(100); alive(); }
    }
}

void radio::begin() {
    Preferences p;
    p.begin("capsuleradar", true);
    for (int i = 0; i < MAX_STATIONS; ++i) {
        char k[8];
        // Station 1 of an Orb that never saved one is the default; a cleared one stays cleared.
        const bool dflt = i == 0;
        key(k, "rdN", i); snprintf(s_name[i], sizeof(s_name[i]), "%s", p.getString(k, dflt ? RADIO_DEFAULT_NAME : "").c_str());
        key(k, "rdU", i); snprintf(s_url[i],  sizeof(s_url[i]),  "%s", p.getString(k, dflt ? RADIO_DEFAULT_URL : "").c_str());
    }
    s_vol = p.getInt("rdVol", 40);
    s_sel = p.getInt("rdSel", 0);
    p.end();
    if (s_sel < 0 || s_sel >= MAX_STATIONS || !s_url[s_sel][0]) { const int f = first_with_url(0, 1); s_sel = f < 0 ? 0 : f; }
    set_status(tr("Stopped", "Gestoppt"));

    s_ring = (uint8_t *)heap_caps_malloc(RING_SIZE, MALLOC_CAP_SPIRAM);
    s_netBuf = (uint8_t *)heap_caps_malloc(NET_BUF, MALLOC_CAP_SPIRAM);
    s_ns     = (NetScratch *)heap_caps_calloc(1, sizeof(NetScratch), MALLOC_CAP_SPIRAM);
    s_meta   = (char *)heap_caps_malloc(16 * 255 + 1, MALLOC_CAP_SPIRAM);
    static StaticTask_t decodeTcb;
    constexpr uint32_t DECODE_STACK = 32 * 1024;   // minimp3 keeps a 16 KB scratch on the stack
    StackType_t *ds = (StackType_t *)heap_caps_malloc(DECODE_STACK, MALLOC_CAP_SPIRAM);
    if (!s_ring || !s_netBuf || !s_meta || !s_ns || !ds) { Serial.println("[radio] no PSRAM for the radio"); return; }
    // No fetch task of its own: the stream is read by the network task, which fetches nothing
    // else while a station plays. A task of its own would need an INTERNAL stack (lwIP refuses
    // a socket from a PSRAM stack: assert in lwip_hook_tcp_isn, 2026-12-11), and its 8 KB took
    // the largest free block below what the TLS handshake needs (the connect then failed).
    // Above the network and audio tasks: a late frame is a click in the music.
    xTaskCreateStaticPinnedToCore(decode_task, "radio_mp3", DECODE_STACK, nullptr, 3, ds, &decodeTcb, 0);
    Serial.printf("[radio] ready, %d station(s)\n", stationCount());
}

const char *radio::name(int i) { return (i >= 0 && i < MAX_STATIONS) ? s_name[i] : ""; }
const char *radio::url(int i)  { return (i >= 0 && i < MAX_STATIONS) ? s_url[i] : ""; }

bool radio::setStation(int i, const char *nm, const char *u) {
    if (i < 0 || i >= MAX_STATIONS) return false;
    if (!u) u = "";
    while (*u == ' ') ++u;
    if (u[0] && strncmp(u, "http://", 7) && strncmp(u, "https://", 8)) return false;
    if (strlen(u) >= sizeof(s_url[i])) return false;
    const bool wasPlaying = s_want && s_sel == i && strcmp(s_url[i], u) != 0;
    snprintf(s_name[i], sizeof(s_name[i]), "%s", nm ? nm : "");
    snprintf(s_url[i], sizeof(s_url[i]), "%s", u);
    Preferences p;
    p.begin("capsuleradar", false);
    char k[8];
    key(k, "rdN", i); p.putString(k, s_name[i]);
    key(k, "rdU", i); p.putString(k, s_url[i]);
    p.end();
    if (!s_url[s_sel][0]) { const int f = first_with_url(0, 1); s_sel = f < 0 ? 0 : f; }
    if (wasPlaying) { if (s_url[i][0]) ++s_gen; else stop(); }
    ++s_changes;
    return true;
}

int radio::stationCount() {
    int n = 0;
    for (int i = 0; i < MAX_STATIONS; ++i) if (s_url[i][0]) ++n;
    return n;
}

int radio::selected() { return s_sel; }

void radio::select(int i) {
    if (i < 0 || i >= MAX_STATIONS || !s_url[i][0] || i == s_sel) return;
    s_sel = i;
    set_title("");
    if (s_want) ++s_gen;
    Preferences p; p.begin("capsuleradar", false); p.putInt("rdSel", i); p.end();
    ++s_changes;
}

void radio::step(int dir) {
    const int n = first_with_url(s_sel + (dir > 0 ? 1 : -1), dir > 0 ? 1 : -1);
    if (n >= 0) select(n);
}

void radio::play() {
    if (s_want) return;
    if (!s_url[s_sel][0]) { set_status(tr("No station set", "Kein Sender eingetragen")); return; }
    set_title("");
    ++s_gen;
    s_want = true;
    set_status(tr("Connecting...", "Verbinde..."));
    diag::log("radio play %d", s_sel);
}

void radio::stop() {
    if (!s_want) return;
    s_want = false;
    ++s_gen;
    set_status(tr("Stopped", "Gestoppt"));
    diag::log("radio stop");
}

bool radio::playing() { return s_want; }
bool radio::busy()    { return s_want; }

bool radio::sounding() { return s_sounding && s_want; }
bool radio::tap(int16_t *out, int n) {
    const uint32_t at = s_tapAt;
    if (!s_tap || at < (uint32_t)n) return false;
    for (int i = 0; i < n; ++i) out[i] = s_tap[(at - n + i) & (TAP_N - 1)];
    return true;
}
int radio::volume() { return s_vol; }
void radio::setVolume(int pct) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (pct == s_vol) return;
    s_vol = pct;
    s_volDirtyAt = millis() ? millis() : 1;
    ++s_changes;
}

const char *radio::status() {
    static char out[48];
    portENTER_CRITICAL(&s_txtMux);
    memcpy(out, s_status, sizeof(out));
    portEXIT_CRITICAL(&s_txtMux);
    return out;
}
const char *radio::title() {
    static char out[96];
    portENTER_CRITICAL(&s_txtMux);
    memcpy(out, s_title, sizeof(out));
    portEXIT_CRITICAL(&s_txtMux);
    return out;
}
uint32_t radio::changes() { return s_changes; }

void radio::tick() {
    if (s_volDirtyAt && millis() - s_volDirtyAt > 3000) {   // not a flash write per detent
        s_volDirtyAt = 0;
        Preferences p; p.begin("capsuleradar", false); p.putInt("rdVol", s_vol); p.end();
    }
}
