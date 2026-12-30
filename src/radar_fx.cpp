#include "radar_fx.h"
#include "config.h"
#include "display.h"
#include "ui.h"
#include "radar_view.h"
#include "theme_style.h"
#include "wx_radar.h"
#include "wx_relief.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <string.h>

namespace radar_fx {
namespace {

constexpr int W = SCREEN_W, H = SCREEN_H;
constexpr int BAND = display::BAND_ROWS;
constexpr int BANDS = (H + BAND - 1) / BAND;
constexpr int CX = SCREEN_CX, CY = SCREEN_CY;

bool     s_enabled = true, s_active = false, s_demo = false, s_frozen = false;
uint32_t s_retryAt = 0;                           // no memory: the old beam runs until then
enum Src : uint8_t { NONE, WEATHER, FLIGHT };
Src      s_src = NONE;
radar::Beam s_beam;
constexpr int MAX_BLIPS = 48;
radar::Blip s_blips[MAX_BLIPS];
int      s_blipN = 0;
constexpr int   HALO_R = 26;
constexpr float HALO_DEG = 100.0f;                // how long an aircraft glows after the beam
uint8_t *s_root = nullptr;                        // [HALO_R^2 + 1]: distance in 1/8 px by squared distance (PSRAM)
uint32_t s_periodUs = 25000;

// One word a pixel: bearing in the top 12 bits (clockwise from north), then 3 bits of rim
// coverage (0 = beyond the beam's reach, 7 = fully inside), then "it rains here".
uint16_t *s_tab = nullptr;
uint8_t  *s_trail = nullptr, *s_echo = nullptr;   // brightness by angle behind the beam
int       s_trailN = 0, s_echoN = 0;
bool      s_haveRain = false;
const uint8_t *s_land = nullptr;                  // the contour lines, asked for anew before each picture
uint8_t   s_flare[128];                           // their glow by angle behind the beam, 16 table steps each
uint32_t  s_rainVer = 0;
int       s_R = 0;
uint8_t   s_line[64];                             // by distance from the beam, 1/8 px steps
float     s_deg = 0;
int64_t   s_lastUs = 0, s_nextUs = 0;

struct Span { int16_t a, b; };                    // inclusive; a > b = empty
Span s_prev[BANDS];
bool s_all = false;                               // the next picture must be a whole one
int  s_since = 0;

uint32_t s_n = 0, s_sumMs = 0, s_maxMs = 0, s_px = 0, s_maxWork = 0;
uint64_t s_work = 0;

struct Rgb { int r, g, b; };
Rgb s_col, s_lead;

const uint8_t BAYER[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };

inline void clearSpans(Span *s) { for (int i = 0; i < BANDS; ++i) s[i] = { (int16_t)W, (int16_t)-1 }; }
inline void grow(Span &s, int a, int b) { if (a < s.a) s.a = (int16_t)a; if (b > s.b) s.b = (int16_t)b; }

struct Halo { int16_t x, y; uint8_t lut[HALO_R * 8 + 1]; };
Halo *s_halo = nullptr;                           // 16 of them

void buildTable(int R) {
    static uint16_t ang[CX + 1];
    static uint8_t  cov[CX + 1];
    for (int ady = 0; ady <= CY; ++ady) {
        for (int adx = 0; adx <= CX; ++adx) {
            ang[adx] = (uint16_t)(atan2f((float)adx, (float)ady) * (32768.0f / (float)M_PI));
            const float r = sqrtf((float)(adx * adx + ady * ady));
            const float c = ((float)R + 0.5f - r) * 7.0f / 4.0f;      // fades out over the last 4 px
            cov[adx] = c <= 0 ? 0 : (c >= 7 ? 7 : (uint8_t)c);
        }
        for (int half = 0; half < 2; ++half) {
            const int y = half ? CY + ady : CY - ady;
            if (y < 0 || y >= H) continue;
            uint16_t *row = s_tab + y * W;
            for (int x = 0; x < W; ++x) {
                const int dx = x - CX, adx = dx < 0 ? -dx : dx;
                uint16_t a = ang[adx];                                 // 0 = up, 16384 = right
                if (half) a = (uint16_t)(32768 - a);
                if (dx < 0) a = (uint16_t)(65536 - a);
                row[x] = (uint16_t)((a & 0xFFF0) | (cov[adx] << 1));
            }
        }
    }
}

// Painted storm cells, to see the echoes light up on a dry day.
bool demoAt(int x, int y, uint16_t *c) {
    static const int16_t B[][3] = { { 300, 150, 46 }, { 335, 178, 34 }, { 268, 168, 26 }, { 150, 300, 40 },
                                    { 178, 326, 30 }, { 120, 275, 22 }, { 330, 320, 28 }, { 130, 160, 24 } };
    float f = 0;
    for (auto &b : B) {
        const float dx = (float)(x - b[0]), dy = (float)(y - b[1]);
        if (dx * dx + dy * dy > 5.0f * b[2] * b[2]) continue;
        f += expf(-(dx * dx + dy * dy) / (0.5f * b[2] * b[2]));
    }
    if (f < 0.30f) return false;
    *c = f > 1.0f ? 0xFD20 : f > 0.75f ? 0xFFE0 : f > 0.5f ? 0x05E0 : 0x03BF;
    return true;
}

void loadRain() {
    const uint8_t *m = s_src == WEATHER ? wx_rain_mask() : nullptr;
    s_haveRain = false;
    for (int i = 0; i < W * H; ++i) {
        bool r = m && (m[i >> 3] & (1u << (i & 7)));
        if (s_demo && s_src == WEATHER) { uint16_t c; r = demoAt(i % W, i / W, &c); }
        if (r) { s_tab[i] |= 1; s_haveRain = true; } else s_tab[i] &= (uint16_t)~1u;
    }
}

bool setup() {
    const int R = constrain(s_beam.R, 20, 233);
    s_tab = display::scratch();
    if (!s_trail) s_trail = (uint8_t *)heap_caps_malloc(2048, MALLOC_CAP_SPIRAM);
    if (!s_echo)  s_echo  = (uint8_t *)heap_caps_malloc(2048, MALLOC_CAP_SPIRAM);
    if (!s_halo)  s_halo  = (Halo *)heap_caps_malloc(16 * sizeof(Halo), MALLOC_CAP_SPIRAM);
    if (!s_root)  s_root  = (uint8_t *)heap_caps_malloc(HALO_R * HALO_R + 1, MALLOC_CAP_SPIRAM);
    if (!s_tab || !s_trail || !s_echo || !s_halo || !s_root) return false;
    buildTable(R); s_R = R;

    const float trailDeg = (float)constrain(s_beam.trailDeg, 1, 175);
    const float top = constrain(s_beam.opacity, 0, 100) * 2.55f;
    s_trailN = min(2047, (int)(trailDeg * 4096.0f / 360.0f));
    for (int i = 0; i < s_trailN; ++i) {
        const float back = (float)i / (float)s_trailN, left = 1.0f - back, deg = back * trailDeg;
        // A phosphor screen: a bright flare just behind the beam, then a long fade.
        const float v = top * (0.80f * left * left + 0.20f * left) + top * 0.8f * expf(-deg / 2.2f) * left;
        s_trail[i] = (uint8_t)min(235.0f, v);
    }
    // Rain flashes up under the beam and fades over 110 degrees. It never gets darker than
    // the map's own colour, so the picture stays readable at every moment.
    s_echoN = (int)(110.0f * 4096.0f / 360.0f);
    for (int i = 0; i < s_echoN; ++i) {
        const float left = 1.0f - (float)i / (float)s_echoN;
        s_echo[i] = (uint8_t)(92.0f * left * left * left);
    }
    for (int i = 0; i < 128; ++i) {
        const float left = max(0.0f, 1.0f - i * 16.0f / (float)s_echoN);
        s_flare[i] = (uint8_t)(WX_RELIEF_FLARE * left * left);
    }
    const float half = max(1, s_beam.leadWidth) * 0.5f;
    for (int i = 0; i < 64; ++i) {
        const float d = i / 8.0f;
        const float core = constrain(half + 0.8f - d, 0.0f, 1.0f);
        const float halo = 0.28f * (1.0f - d / 8.0f) * (1.0f - d / 8.0f);
        s_line[i] = (uint8_t)(235.0f * max(core, halo));
    }
    auto rgb = [](uint32_t c) { return Rgb{ (int)(c >> 16 & 255), (int)(c >> 8 & 255), (int)(c & 255) }; };
    s_col = rgb(s_beam.color); s_lead = rgb(s_beam.lead);
    s_lead.r += (255 - s_lead.r) * 2 / 5; s_lead.g += (255 - s_lead.g) * 2 / 5; s_lead.b += (255 - s_lead.b) * 2 / 5;
    for (int i = 0; i <= HALO_R * HALO_R; ++i) s_root[i] = (uint8_t)min(255.0f, sqrtf((float)i) * 8.0f);
    s_rainVer = wx_rain_version();
    loadRain();
    clearSpans(s_prev); s_all = true;
    return true;
}

void teardown() {
    heap_caps_free(s_trail); heap_caps_free(s_echo);
    s_tab = nullptr; s_trail = s_echo = nullptr;
}

// Which columns of each band the glowing wedge touches: walk its outline.
void wedgeSpans(float deg, Span *out, bool whole) {
    clearSpans(out);
    auto put = [&](float x, float y) {
        const int xi = (int)x, yi = (int)y;
        for (int b = max(0, (yi - 9) / BAND); b <= min(BANDS - 1, (yi + 9) / BAND); ++b)
            grow(out[b], max(0, xi - 10), min(W - 1, xi + 10));
    };
    const float back = (whole ? (float)max(s_trailN, s_echoN) : (float)s_trailN) * 360.0f / 4096.0f;
    for (int e = 0; e < 2; ++e) {
        const float a = (deg - (e ? back : 0)) * (float)M_PI / 180.0f, sx = sinf(a), sy = -cosf(a);
        for (int r = 0; r <= s_R; r += 5) put(CX + sx * r, CY + sy * r);
    }
    for (float d = 0; d <= back; d += 1.5f) {
        const float a = (deg - d) * (float)M_PI / 180.0f;
        put(CX + sinf(a) * s_R, CY - cosf(a) * s_R);
    }
}

inline uint16_t swap16(uint16_t v) { return __builtin_bswap16(v); }

__attribute__((optimize("O3")))
void rowOut(int y, int x0, int w, uint16_t *dst, uint16_t beam, int32_t sn, int32_t cs, bool swap) {
    const uint16_t *src = display::frame() + y * W + x0;
    const uint16_t *tab = s_tab + y * W + x0;
    const uint8_t *dith = BAYER[y & 3];
    // Signed distance from the beam's line and distance along it, both in 1/65536 px, and
    // both change by a constant from one pixel to the next.
    int32_t off   = (x0 - CX) * cs + (y - CY) * sn;
    int32_t along = (x0 - CX) * sn - (y - CY) * cs;
    const int trailN = s_trailN, echoN = s_haveRain ? s_echoN : 0;
    const uint8_t *land = s_land;
    size_t at = (size_t)y * W + x0;
    for (int i = 0; i < w; ++i, ++at, off += cs, along += sn) {
        uint32_t p = src[i];
        const uint32_t t = tab[i], cov = (t >> 1) & 7;
        if (cov) {
            const uint32_t ph = (uint16_t)(beam - t) >> 4;
            int a = ph < (uint32_t)trailN ? s_trail[ph] : 0;
            const int e = ((t & 1) && ph < (uint32_t)echoN) ? s_echo[ph] : 0;
            const int32_t ad = off < 0 ? -off : off;
            int l = (ad < (8 << 16) && along > 0) ? s_line[ad >> 13] : 0;
            int k = 0;                             // a contour line, where no rain lies on it
            if (land && ph < 2048 && !(t & 1)) {
                const int n = land[at >> 1] >> (at & 1 ? 4 : 0) & 15;
                if (n) k = s_flare[ph >> 4] * n / 15;
            }
            if (a | e | l | k) {
                if (cov != 7) { a = a * (int)cov / 7; l = l * (int)cov / 7; }
                int r = (p >> 8) & 0xF8, g = (p >> 3) & 0xFC, b = (p << 3) & 0xF8;
                if (e) { r += ((255 - r) * e) >> 8; g += ((255 - g) * e) >> 8; b += ((255 - b) * e) >> 8; }
                if (k) {
                    constexpr int R0 = wx_relief::TINT >> 16 & 255, G0 = wx_relief::TINT >> 8 & 255, B0 = wx_relief::TINT & 255;
                    if (R0 > r) r += ((R0 - r) * k) >> 8;
                    if (G0 > g) g += ((G0 - g) * k) >> 8;
                    if (B0 > b) b += ((B0 - b) * k) >> 8;
                }
                if (a) {
                    if (s_col.r > r) r += ((s_col.r - r) * a) >> 8;
                    if (s_col.g > g) g += ((s_col.g - g) * a) >> 8;
                    if (s_col.b > b) b += ((s_col.b - b) * a) >> 8;
                }
                if (l) {
                    if (s_lead.r > r) r += ((s_lead.r - r) * l) >> 8;
                    if (s_lead.g > g) g += ((s_lead.g - g) * l) >> 8;
                    if (s_lead.b > b) b += ((s_lead.b - b) * l) >> 8;
                }
                // Dithered, or the faint end of an amber trail would turn green: green has
                // twice the steps of red in RGB565 and would survive longer.
                const int d = dith[(x0 + i) & 3];
                r = (r + d) >> 3; if (r > 31) r = 31;
                g = (g + (d >> 1)) >> 2; if (g > 63) g = 63;
                b = (b + d) >> 3; if (b > 31) b = 31;
                p = (uint32_t)((r << 11) | (g << 5) | b);
            }
        }
        dst[i] = swap ? swap16((uint16_t)p) : (uint16_t)p;
    }
}

// Asked every time: leaving the page gives the lines back.
void aimLand() { s_land = s_src == WEATHER ? wx_relief::levels() : nullptr; }

void beamTerms(float deg, uint16_t *beam, int32_t *sn, int32_t *cs) {
    const float a = deg * (float)M_PI / 180.0f;
    *beam = (uint16_t)(uint32_t)(deg * 65536.0f / 360.0f);
    *sn = (int32_t)(sinf(a) * 65536.0f); *cs = (int32_t)(cosf(a) * 65536.0f);
}

// An aircraft the beam has just passed: a flash on the icon and a ring that opens and fades.
// The position is the real one and never moves here; only the light on it changes.
int  s_haloN = 0;

void aimHalos(Span *cur) {
    s_haloN = 0;
    if (s_src != FLIGHT) return;
    s_blipN = radar::beamBlips(s_blips, MAX_BLIPS);
    for (int i = 0; i < s_blipN && s_haloN < 16; ++i) {
        const int dx = s_blips[i].x - CX, dy = s_blips[i].y - CY;
        if (dx * dx + dy * dy > s_R * s_R) continue;                      // the beam never reaches it
        const float at = atan2f((float)dx, (float)-dy) * 180.0f / (float)M_PI;
        const float behind = fmodf(s_deg - at + 720.0f, 360.0f);
        if (behind >= HALO_DEG) continue;
        const float t = behind / HALO_DEG, left = 1.0f - t, open = 1.0f - left * left * left;
        Halo &h = s_halo[s_haloN++];
        h.x = s_blips[i].x; h.y = s_blips[i].y;
        const float ring = 6.0f + 17.0f * open;
        for (int k = 0; k <= HALO_R * 8; ++k) {
            const float r = k / 8.0f, edge = min(1.0f, (HALO_R - r) / 4.0f);
            const float core = 0.70f * left * left * max(0.0f, 1.0f - r / 15.0f);
            const float w = fabsf(r - ring) / 2.2f, rim = w < 1 ? 0.55f * left * left * (1.0f - w * w) : 0.0f;
            h.lut[k] = (uint8_t)(255.0f * min(1.0f, core + rim) * edge);
        }
        for (int b = max(0, (h.y - HALO_R) / BAND); b <= min(BANDS - 1, (h.y + HALO_R) / BAND); ++b)
            grow(cur[b], max(0, h.x - HALO_R), min(W - 1, h.x + HALO_R));
    }
}

__attribute__((optimize("O3")))
void halosOut(int y, int x0, int w, uint16_t *dst, bool swap) {
    const uint8_t *dith = BAYER[y & 3];
    for (int k = 0; k < s_haloN; ++k) {
        const Halo &h = s_halo[k];
        const int dy = y - h.y;
        if (dy < -HALO_R || dy > HALO_R) continue;
        for (int x = max(x0, h.x - HALO_R); x <= min(x0 + w - 1, h.x + HALO_R); ++x) {
            const int d2 = (x - h.x) * (x - h.x) + dy * dy;
            if (d2 > HALO_R * HALO_R) continue;
            const int v = h.lut[min((int)s_root[d2], HALO_R * 8)];
            if (v < 3) continue;
            uint32_t p = dst[x - x0];
            if (swap) p = __builtin_bswap16((uint16_t)p);
            int r = (p >> 8) & 0xF8, g = (p >> 3) & 0xFC, b = (p << 3) & 0xF8;
            if (s_lead.r > r) r += ((s_lead.r - r) * v) >> 8;
            if (s_lead.g > g) g += ((s_lead.g - g) * v) >> 8;
            if (s_lead.b > b) b += ((s_lead.b - b) * v) >> 8;
            const int d = dith[x & 3];
            r = min(31, (r + d) >> 3); g = min(63, (g + (d >> 1)) >> 2); b = min(31, (b + d) >> 3);
            p = (uint32_t)((r << 11) | (g << 5) | b);
            dst[x - x0] = swap ? __builtin_bswap16((uint16_t)p) : (uint16_t)p;
        }
    }
}

// The selection card lies above the beam.
struct Card { bool on; int x1, y1, x2, y2; } s_card;
void aimCard() { s_card.on = s_src == FLIGHT && radar::beamCard(s_card.x1, s_card.y1, s_card.x2, s_card.y2); }
void cardOut(int y, int x0, int w, uint16_t *dst, bool swap) {
    if (!s_card.on || y < s_card.y1 || y > s_card.y2) return;
    const uint16_t *src = display::frame() + y * W;
    for (int x = max(x0, s_card.x1); x <= min(x0 + w - 1, s_card.x2); ++x) dst[x - x0] = swap ? swap16(src[x]) : src[x];
}

void draw() {
    Span cur[BANDS];
    aimLand();
    // The rain and the lines glow on for 110 degrees, three times as far as the beam's own trail,
    // and redrawing all of it every time took 37 ms a picture instead of 25. That far back it
    // fades too slowly to see a step, so it is redrawn with every third picture only.
    const bool glow = s_haveRain || s_land, whole = !glow || s_all || ++s_since >= 3;
    if (whole) s_since = 0;
    s_all = false;
    wedgeSpans(s_deg, cur, glow && whole);
    aimHalos(cur);
    aimCard();
    uint16_t beam; int32_t sn, cs;
    beamTerms(s_deg, &beam, &sn, &cs);
    for (int b = 0; b < BANDS; ++b) {
        Span s = cur[b];
        if (whole) {                               // what the last whole one lit is put out again
            if (s_prev[b].a <= s_prev[b].b) grow(s, s_prev[b].a, s_prev[b].b);
            s_prev[b] = cur[b];
        }
        int16_t da, db;
        if (display::takeDirty(b, &da, &db)) grow(s, da, db);
        if (s.a > s.b) continue;
        s.a &= ~1; s.b |= 1;
        const int y0 = b * BAND, rows = min(BAND, H - y0), w = s.b - s.a + 1;
        uint16_t *buf = display::bandBuffer();
        for (int r = 0; r < rows; ++r) {
            rowOut(y0 + r, s.a, w, buf + r * w, beam, sn, cs, true);
            halosOut(y0 + r, s.a, w, buf + r * w, true);
            cardOut(y0 + r, s.a, w, buf + r * w, true);
        }
        display::bandPush(s.a, y0, w, rows);
        s_px += (uint32_t)(w * rows);
    }
    display::bandEnd();
}

bool usable() { return s_enabled && millis() >= s_retryAt && display::rotation() == 0 && display::frame(); }

// Whose beam belongs on the glass now, with its look in `b`.
Src showing(radar::Beam &b) {
    if (s_frozen || lv_disp_get_scr_prev(NULL)) return NONE;   // a page is moving
    lv_obj_t *top = lv_layer_top();
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(top); ++i)   // menu, notices, warnings
        if (!lv_obj_has_flag(lv_obj_get_child(top, i), LV_OBJ_FLAG_HIDDEN)) return NONE;
    if (wanted() && ui_weather_radar_showing()) {
        const theme_style::Weather &ws = theme_style::weather();
        b = { (int)ws.sweepLength, (int)ws.sweepTrailDeg, (int)ws.sweepOpacity, (int)ws.sweepLeadWidth, (int)ws.sweepSpeed,
              (uint32_t)ws.sweepColor, (uint32_t)ws.sweepLeadColor };
        return WEATHER;
    }
    if (usable() && radar::beam(b) && radar::beamShowing()) return FLIGHT;
    return NONE;
}

void stop() {
    s_active = false;
    display::absorb(false);
    display::pushFrame();       // whatever LVGL drew meanwhile, without the beam
    teardown();
}

}   // namespace

bool wanted() { return usable() && theme_style::weather().sweepEnabled; }
bool wantedFlight() { radar::Beam b; return usable() && radar::beam(b); }

bool repaint() {
    if (!s_active) return false;
    for (Span &s : s_prev) s = { 0, (int16_t)(W - 1) };
    s_all = true;
    draw();
    return true;
}

// The beam is baked into the picture and the table's memory is free for the incoming page.
void freeze() {
    if (!s_active || s_frozen) return;
    uint16_t *line = (uint16_t *)heap_caps_malloc(W * 2, MALLOC_CAP_SPIRAM);
    aimLand();
    uint16_t beam; int32_t sn, cs;
    beamTerms(s_deg, &beam, &sn, &cs);
    for (int y = 0; line && y < H; ++y) {
        uint16_t *row = display::frame() + y * W;
        rowOut(y, 0, W, line, beam, sn, cs, false);
        halosOut(y, 0, W, line, false);
        cardOut(y, 0, W, line, false);
        memcpy(row, line, W * 2);
    }
    heap_caps_free(line);
    s_active = false; s_frozen = true;
    display::absorb(false);
}

void thaw(bool resume) {
    if (!s_frozen) return;
    s_frozen = false;
    if (!resume) { teardown(); return; }
    display::absorb(true);                    // the page anew, without the beam in it
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(NULL);
    if (setup()) { s_active = true; s_lastUs = 0; s_nextUs = 0; repaint(); }
    else { teardown(); display::absorb(false); }
}

bool active() { return s_active; }

// One step of the beam, if it is time for one.
static void step() {
    const int64_t now = esp_timer_get_time();
    if (now < s_nextUs) return;
    s_nextUs = (s_nextUs && now - s_nextUs < (int64_t)s_periodUs) ? s_nextUs + s_periodUs : now + s_periodUs;
    if (s_lastUs) {
        const uint32_t dt = (uint32_t)(now - s_lastUs);
        // By the clock, so the beam is where it belongs even after a late frame.
        s_deg = fmodf(s_deg + constrain(s_beam.speed, 1, 360) * (dt > 500000 ? 0.025f : dt / 1e6f), 360.0f);
        const uint32_t ms = dt / 1000;
        ++s_n; s_sumMs += ms; if (ms > s_maxMs) s_maxMs = ms;
    }
    s_lastUs = now;
    draw();
    const uint32_t work = (uint32_t)(esp_timer_get_time() - now);
    s_work += work; if (work > s_maxWork) s_maxWork = work;
}

// LVGL renders the page in strips and hands each over (display's flush), and between two of them
// its buffer is free. A selection card takes it 0.1 s; without this the beam stood still for it.
void keepUp() { if (s_active && !s_frozen) step(); }

void tick() {
    if (s_frozen) return;
    radar::Beam want = {};
    const Src src = showing(want);
    if (s_active && (src != s_src || memcmp(&want, &s_beam, sizeof want))) stop();
    if (src == NONE) return;
    if (!s_active) {
        s_src = src; s_beam = want;
        if (!setup()) { teardown(); s_retryAt = millis() + 30000; Serial.println("[fx] no memory; the old beam for now"); return; }
        s_active = true; s_lastUs = 0; s_nextUs = 0;
        display::absorb(true);
    }
    if (wx_rain_version() != s_rainVer) { s_rainVer = wx_rain_version(); loadRain(); }
    step();
}

void capture(uint16_t *dst) {
    if (!s_active) { memcpy(dst, display::frame(), W * H * 2); return; }
    aimLand();
    uint16_t beam; int32_t sn, cs;
    beamTerms(s_deg, &beam, &sn, &cs);
    for (int y = 0; y < H; ++y) {
        rowOut(y, 0, W, dst + y * W, beam, sn, cs, false);
        halosOut(y, 0, W, dst + y * W, false);
        cardOut(y, 0, W, dst + y * W, false);
    }
}

void setEnabled(bool on) {
    if (s_active) stop();
    s_enabled = on;
    lv_obj_invalidate(lv_scr_act());
}
void setPeriodMs(uint32_t ms) { s_periodUs = constrain(ms, 10u, 200u) * 1000u; }

void demoRain(bool on) {
    s_demo = on;
    if (!s_active || s_src != WEATHER) return;
    if (on) {
        uint16_t *f = display::frame();
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            uint16_t c;
            if ((x - CX) * (x - CX) + (y - CY) * (y - CY) < 205 * 205 && demoAt(x, y, &c)) f[y * W + x] = c;
        }
        display::pushFrame();
    } else lv_obj_invalidate(lv_scr_act());
    loadRain();
}

Stats stats(bool reset) {
    Stats s = { s_n, s_n ? s_sumMs / s_n : 0, s_maxMs, s_n ? (uint32_t)(s_work / s_n) : 0, s_maxWork, s_n ? s_px / s_n : 0 };
    if (reset) { s_n = s_sumMs = s_maxMs = s_px = s_maxWork = 0; s_work = 0; }
    return s;
}

}   // namespace radar_fx
