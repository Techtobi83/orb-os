// Shared streamed-download helper (see net_fetch.h). Mirrors the proven pattern in
// photo_client.cpp: Content-Length -> stream into PSRAM; chunked -> getString decode.
#include "net_fetch.h"
#ifdef ARDUINO
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_heap_caps.h>
#include "mbedtls/platform.h"

// The root certificates ESP-IDF builds in.
extern const uint8_t ROOTS_START[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t ROOTS_END[]   asm("_binary_x509_crt_bundle_end");

namespace {
struct Post { const char *bearer, *json; int code; };

bool run(const char *url, const char *userAgent, Post *post,
         uint8_t **out, size_t *outLen, size_t maxLen,
         int connectTimeoutMs, int totalTimeoutMs) {
    *out = nullptr; *outLen = 0;
    if (WiFi.status() != WL_CONNECTED) return false;

    // The transport follows the URL, which it did not used to. This built a
    // WiFiClientSecure for every call, and a secure client handshakes on connect whatever
    // the scheme says, so an http:// URL still did TLS and still failed -32512 on a board
    // that cannot raise the two contiguous ~16 KB internal blocks a handshake needs.
    //
    // Every caller of this helper was therefore dead for the same reason and it looked
    // like several separate faults: the weather radar's tiles, the photo feed and the
    // cloud imagery were each written off as "that service forces HTTPS" when the force
    // was here. An https:// URL still gets a secure client and will still fail, which is
    // honest, and the log below says which one it was.
    const bool secure = !strncmp(url, "https://", 8);
    // The secure client only when the URL asks for one. Built on every call, it took its
    // TLS context out of internal RAM even for plain http:// downloads (all of them, on this
    // board), on a heap where the largest free internal block can be down to 2-3 KB.
    WiFiClient plain;
    WiFiClientSecure *tls = secure ? new WiFiClientSecure() : nullptr;
    if (tls && post) tls->setCACertBundle(ROOTS_START, ROOTS_END - ROOTS_START);   // a key goes out: be sure to whom
    else if (tls) tls->setInsecure();         // hobby device (matches the other clients)
    struct Del { WiFiClientSecure *p; ~Del() { delete p; } } del{tls};
    WiFiClient &cli = tls ? static_cast<WiFiClient &>(*tls) : plain;
    HTTPClient http;
    http.setReuse(false);
    http.setConnectTimeout(connectTimeoutMs);
    http.setTimeout(totalTimeoutMs);
    if (!http.begin(cli, url)) { Serial.printf("[net] begin failed: %s\n", url); return false; }
    if (userAgent) http.setUserAgent(userAgent);
    static const char *KEEP[] = { "Transfer-Encoding" };   // read below: chunked or not
    http.collectHeaders(KEEP, 1);

    if (post) {
        http.addHeader("Content-Type", "application/json");
        if (*post->bearer) http.addHeader("Authorization", String("Bearer ") + post->bearer);
    }
    const int code = post ? http.POST((uint8_t *)post->json, strlen(post->json)) : http.GET();
    if (post) post->code = code;
    if (code != 200 && !(post && code == 400)) {
        Serial.printf("[net] HTTP %d over %s: %s\n", code, secure ? "TLS" : "plain", url);
        if (tls) {   // what TLS itself said, which the HTTP code does not
            char why[120] = ""; const int e = tls->lastError(why, sizeof(why));
            Serial.printf("[net] TLS error %d: %s  (internal largest %u, PSRAM largest %u)\n", e, why,
                          (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
        }
        http.end(); return false;
    }

    const int len = http.getSize();           // >0 = Content-Length; -1 = chunked/unknown
    uint8_t *buf = nullptr;
    size_t got = 0;

    if (len > 0) {
        // Known length: stream the body straight into a PSRAM buffer.
        const size_t cap = ((size_t)len <= maxLen) ? (size_t)len : maxLen;
        buf = (uint8_t *)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
        if (!buf) { http.end(); return false; }
        WiFiClient *stream = http.getStreamPtr();
        uint32_t last = millis();
        while (got < cap && (millis() - last) < (uint32_t)totalTimeoutMs) {
            const size_t avail = stream->available();
            if (avail) {
                const size_t want = (cap - got < avail) ? (cap - got) : avail;
                const int r = stream->readBytes(buf + got, want);
                if (r > 0) { got += r; last = millis(); }
            } else if (!http.connected()) {
                break;
            } else {
                delay(5);
            }
        }
    } else {
        // Chunked or close-delimited: decoded here, straight into PSRAM.
        //
        // This was http.getString(), and its chunk decode loses bytes. On the owner's Orb on
        // 2026-12-05 CoreScope's 117 KB node reply arrived with "...\"snr\":-0.2,\"tim" joined
        // straight onto "ename\":\"RogueOne..." from further on, so ArduinoJson said
        // InvalidInput about a reply that was valid on the wire, and the MeshCore page stayed
        // empty until a later try happened to come through whole. Every caller of this
        // helper whose server chunks (CoreScope, GitHub's release check) was exposed, so the
        // decode is fixed here, once, rather than worked round in each of them.
        const bool chunked = http.header("Transfer-Encoding").equalsIgnoreCase("chunked");
        WiFiClient *st = http.getStreamPtr();
        uint32_t last = millis();
        bool broken = false;
        // One byte, waiting for it while the connection lives; false at the end or on timeout.
        auto next = [&](uint8_t &c) -> bool {
            for (;;) {
                if (st->available()) { const int r = st->read(); if (r >= 0) { c = (uint8_t)r; last = millis(); return true; } }
                if (!http.connected() && !st->available()) return false;
                if (millis() - last >= (uint32_t)totalTimeoutMs) return false;
                delay(2);
            }
        };
        size_t cap = 0;
        auto room = [&](size_t want) -> bool {      // grow the buffer to hold `want` bytes
            if (want > maxLen) return false;
            if (want <= cap) return true;
            size_t n = cap ? cap : 16384;
            while (n < want) n *= 2;
            if (n > maxLen) n = maxLen;
            uint8_t *nb = (uint8_t *)heap_caps_realloc(buf, n, MALLOC_CAP_SPIRAM);
            if (!nb) return false;
            buf = nb; cap = n; return true;
        };
        if (chunked) {
            for (;;) {
                char line[24]; size_t k = 0; uint8_t c;
                bool ok = false;
                while (next(c)) {                        // the size line, hex, maybe ";ext"
                    if (c == '\n') { ok = true; break; }
                    if (c != '\r' && k + 1 < sizeof(line)) line[k++] = (char)c;
                }
                line[k] = 0;
                if (!ok) { broken = true; break; }
                if (!k) continue;                        // the blank line after a chunk's data
                const size_t n = strtoul(line, nullptr, 16);
                if (n == 0) break;                       // the last chunk
                if (!room(got + n)) { broken = true; break; }
                size_t left = n;                         // the data, in blocks, every byte of it
                while (left) {
                    const int avail = st->available();
                    if (avail > 0) {
                        const int r = st->read(buf + got, left < (size_t)avail ? left : (size_t)avail);
                        if (r > 0) { got += r; left -= r; last = millis(); continue; }
                    }
                    if ((!http.connected() && !st->available()) || millis() - last >= (uint32_t)totalTimeoutMs) { broken = true; break; }
                    delay(2);
                }
                if (broken) break;
            }
        } else {
            uint8_t c;
            while (next(c)) {
                if (!room(got + 1)) { broken = true; break; }
                buf[got++] = c;
            }
        }
        if (broken) {   // a short or cut reply is no reply: half a JSON parses as garbage
            Serial.printf("[net] %s body cut off after %u bytes: %s\n", chunked ? "chunked" : "streamed", (unsigned)got, url);
            got = 0;
        }
    }
    http.end();
    if (got == 0) {
        // Said out loud: this used to fail in silence, and "the service is not answering" on
        // screen was then the only clue, when the service had answered and the Orb could not
        // take the reply. Internal heap is what a socket's buffers come out of.
        Serial.printf("[net] no body (len %d): internal heap %u free, largest %u: %s\n", len,
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), url);
        if (buf) heap_caps_free(buf);
        return false;
    }
    *out = buf; *outLen = got;
    return true;
}
}   // namespace

bool net_fetch_psram(const char *url, const char *userAgent,
                     uint8_t **out, size_t *outLen, size_t maxLen,
                     int connectTimeoutMs, int totalTimeoutMs) {
    return run(url, userAgent, nullptr, out, outLen, maxLen, connectTimeoutMs, totalTimeoutMs);
}

bool net_post_psram(const char *url, const char *userAgent, const char *bearer, const char *json,
                    uint8_t **out, size_t *outLen, size_t maxLen,
                    int connectTimeoutMs, int totalTimeoutMs, int *code) {
    *out = nullptr; *outLen = 0; *code = -1;
    if (strncmp(url, "https://", 8)) return false;         // never in the clear
    Post p = { bearer, json, -1 };
    const bool ok = run(url, userAgent, &p, out, outLen, maxLen, connectTimeoutMs, totalTimeoutMs);
    *code = p.code;
    return ok;
}

#else
// Desktop/native build: no PSRAM, no fragmented-heap concerns — a single libcurl GET
// straight into a malloc'd buffer covers it. The maxLen cap is preserved so a runaway
// response still aborts instead of growing unbounded.
#include <curl/curl.h>
#include <cstdlib>
#include <cstring>
#include <cstdio>

namespace {
    struct NetBuf { uint8_t *data; size_t len, cap; };
    size_t write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
        NetBuf *b = (NetBuf *)userdata;
        const size_t n = size * nmemb;
        if (b->len + n > b->cap) return 0;   // over budget -> libcurl aborts the transfer
        memcpy(b->data + b->len, ptr, n);
        b->len += n;
        return n;
    }
}

bool net_fetch_psram(const char *url, const char *userAgent,
                     uint8_t **out, size_t *outLen, size_t maxLen,
                     int connectTimeoutMs, int totalTimeoutMs) {
    *out = nullptr; *outLen = 0;
    CURL *curl = curl_easy_init();
    if (!curl) return false;
    NetBuf buf = { (uint8_t *)malloc(maxLen), 0, maxLen };
    if (!buf.data) { curl_easy_cleanup(curl); return false; }
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buf);
    if (userAgent) curl_easy_setopt(curl, CURLOPT_USERAGENT, userAgent);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, (long)connectTimeoutMs);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)totalTimeoutMs);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    const CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);
    if (res != CURLE_OK || code != 200 || buf.len == 0) {
        fprintf(stderr, "[net] HTTP %ld (curl: %s) %s\n", code, curl_easy_strerror(res), url);
        free(buf.data);
        return false;
    }
    *out = buf.data; *outLen = buf.len;
    return true;
}
#endif

// ---- TLS: the allocator and the permit (net_fetch.h) ----------------------------------------
//
// This build's mbedTLS allocates internally (INTERNAL_MEM_ALLOC), and a handshake needs two
// 16 KB record buffers in one piece each on a heap whose largest free internal block is under
// 10 KB, so every https:// fetch failed at connect ("HTTP -1 over TLS"). MBEDTLS_PLATFORM_MEMORY
// is on without the calloc macros, so the allocator can be swapped at runtime.
//
// With a permit held, everything goes to PSRAM first. Only the big buffers in PSRAM was tried
// and was not enough: records then failed part way (TLS error 0x31) with the largest internal
// block at 7 KB; with everything in PSRAM the MeshCore analyzer's JSON arrives every time.
// Without a permit it allocates exactly as the stock esp_mbedtls_mem_calloc does, internal
// only, so nothing that did not ask for TLS behaves any differently from before 2.33.0.
static volatile int s_tlsPermits = 0;

static void *tls_calloc(size_t n, size_t size) {
    if (s_tlsPermits > 0) {
        void *p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM);
        return p ? p : heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
    return heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
static void tls_free(void *p) { heap_caps_free(p); }

void net_tls_install() { mbedtls_platform_set_calloc_free(tls_calloc, tls_free); }
void net_tls_permit(bool on) { s_tlsPermits = s_tlsPermits + (on ? 1 : -1); if (s_tlsPermits < 0) s_tlsPermits = 0; }
