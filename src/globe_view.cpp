#include "globe_view.h"
#include "config.h"
#include "display.h"       // orb_screen_covered()
#include "lang.h"

#if GLOBE_ENABLED

#include <Arduino.h>
#include <TJpg_Decoder.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <time.h>
#include "theme_sd.h"
#include "page_slide.h"    // help(): the second core
#include "earth_images.h"
#include "diag_log.h"
#include "theme_font.h"
#include "theme_select.h"
#include "theme_style.h"   // settings().pageInk: the name and time on a theme's globe

LV_FONT_DECLARE(font_sat_18);   // Sora, shared with the Satellites app
LV_FONT_DECLARE(font_sat_12);

// How it is drawn, and why it is fast enough.
//
// The globe is an orthographic projection seen from above the home latitude. Spinning the
// Earth about its axis does not change which latitude a screen pixel sees, only which
// longitude, and on an equirectangular picture a change of longitude is a change of column.
// So the whole projection is worked out once, on entry: for every pixel on the disc, the
// picture row it shows, its picture column at rotation zero and how far it is from the limb.
// A frame is then a table walk, one addition for the column, and the lighting from three
// small tables. No trigonometry runs per pixel at all.
//
// Memory, all PSRAM and all given back on exit: day picture 590 KB, night lights 295 KB,
// the projection table 4 bytes a pixel (~480 KB), and the 434 KB canvas.

namespace {

constexpr int TEX_W = 768, TEX_H = 384;           // the pictures' size (gen_earth_textures.py)
constexpr int SCR = SCREEN_W;
constexpr int R = GLOBE_RADIUS_PX;               // globe radius on the 466 px dial
constexpr int GLOW_PX = 9;                        // the atmosphere's width outside the limb
// The theme's own globe (globe.jpg in its folder, as on the Satellites page, 2.39.0): its colours
// by day, a warm shadow by night instead of black and city lights, a dark rim, no blue.
bool s_themed = false;
constexpr float VIEW_LAT_BELOW_HOME = 3.0f;       // look from a little south of home: more of the south shows
constexpr int DEG_PER_DETENT = 8;
constexpr uint32_t HOME_AFTER_MS = 5000;          // stillness before it glides back home
constexpr uint32_t TICK_MS = 33;

lv_obj_t   *s_scr = nullptr, *s_canvas = nullptr, *s_msg = nullptr;
// The time, small, in the lower fifth over the globe. Over the bright day side white alone
// would vanish, so a black copy one pixel down and right sits behind it as a shadow.
lv_obj_t   *s_time = nullptr, *s_timeShadow = nullptr;
int         s_shownMinute = -1;
// Home: a small dot with a ring and the place's name, as on the Satellites screen. It moves
// with the globe when the knob spins it and hides when home turns to the far side.
lv_obj_t   *s_home = nullptr, *s_homeShadow = nullptr;
float       s_homeLat = 0, s_homeLon = 0;
char        s_homeName[40] = "";
constexpr int TIME_Y = 400;                       // centre of the line, of 466

lv_timer_t *s_timer = nullptr;
lv_color_t *s_pix = nullptr;                     // canvas, SCR x SCR
// The big tables are held in bands of rows, never in one block. After a few hours of uptime
// PSRAM had 2.9 MB free but no single 620 KB piece left, and the one-block version said
// "not enough memory" (owner, 2026-10-03). Bands of ~40 KB fit in whatever is there.
constexpr int BAND = 32;                          // rows per allocation
constexpr int NBAND_TEX = (TEX_H + BAND - 1) / BAND, NBAND_SCR = (SCR + BAND - 1) / BAND;
uint16_t   *s_dayBand[NBAND_TEX] = {};            // TEX_W x TEX_H RGB565
uint8_t    *s_nightBand[NBAND_TEX] = {};          // TEX_W x TEX_H lights, 0..255
uint32_t   *s_lutBand[NBAND_SCR] = {};            // per disc pixel: u0 (10) | v (9) << 10 | z (8) << 19
bool        s_lutReady = false;
inline uint16_t *dayRow(int v)   { return s_dayBand[v / BAND] + (v % BAND) * TEX_W; }
inline uint8_t  *nightRow(int v) { return s_nightBand[v / BAND] + (v % BAND) * TEX_W; }
// The small tables, ~7 KB together, in ONE PSRAM block that exists only while the app is
// open. As file-scope arrays they sat in internal RAM for the life of the firmware, on a
// chip where internal RAM is the scarcest thing there is: with them, a few hours of uptime
// left 2.5 KB as the largest free internal block and the weather map's tile download
// failed ("RainViewer is not answering", owner, 2026-10-03).
struct Tables {
    uint32_t *lutRow[SCR];                       // each row's first entry, inside its band
    int16_t   x0[SCR], x1[SCR];                  // disc span per row; x0 > x1 = none
    int16_t   sinLat[TEX_H], cosLat[TEX_H];      // Q14, by picture row
    int16_t   cosLon[TEX_W];                     // Q14, by column difference
    uint16_t  spare[2][SCR];                     // one row between strips, for each core
    uint8_t   twi[513];                          // cos(zenith) >> 6 (+256) -> daylight 0..255
};
Tables *T = nullptr;
#define s_lutRow (T->lutRow)
#define s_x0     (T->x0)
#define s_x1     (T->x1)
#define s_sinLat (T->sinLat)
#define s_cosLat (T->cosLat)
#define s_cosLon (T->cosLon)
#define s_twi    (T->twi)

float    s_offsetDeg = 0;                         // the knob's spin, away from home
uint32_t s_lastTurnMs = 0;
int      s_drawnRot = INT32_MIN, s_drawnSun = INT32_MIN;
bool     s_active = false;

// ---- loading ---------------------------------------------------------------------------------
enum Target { T_DAY, T_NIGHT };
Target s_target = T_DAY;

bool jpg_out(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bmp) {
    for (int j = 0; j < h; ++j) {
        const int yy = y + j;
        if (yy < 0 || yy >= TEX_H) continue;
        for (int i = 0; i < w; ++i) {
            const int xx = x + i;
            if (xx < 0 || xx >= TEX_W) continue;
            const uint16_t p = bmp[j * w + i];
            if (s_target == T_DAY) dayRow(yy)[xx] = p;
            else {   // the night picture is grey: its green channel is its brightness
                nightRow(yy)[xx] = (uint8_t)(((p >> 5) & 0x3F) * 255 / 63);
            }
        }
    }
    return true;
}

bool load_jpg(const char *path, Target t) {
    size_t len = 0;
    uint8_t *buf = theme_sd::read_whole(path, len, 1024 * 1024);
    const uint8_t *src = buf;
    if (!buf) {   // not on the card: the copy built into the firmware (earth_images.h)
        src = earth_images::builtin(path, len);
        if (!src) { Serial.printf("[globe] cannot read %s\n", path); return false; }
        Serial.printf("[globe] %s: built-in copy\n", path);
    }
    uint16_t w = 0, h = 0;
    bool ok = TJpgDec.getJpgSize(&w, &h, src, len) == JDR_OK && w == TEX_W && h == TEX_H;
    if (ok) {
        s_target = t;
        TJpgDec.setJpgScale(1);
        TJpgDec.setSwapBytes(false);
        TJpgDec.setCallback(jpg_out);
        ok = TJpgDec.drawJpg(0, 0, src, len) == JDR_OK;
    } else {
        Serial.printf("[globe] %s is %ux%u, expected %dx%d baseline JPEG\n", path, w, h, TEX_W, TEX_H);
    }
    if (buf) theme_sd::free(buf);
    return ok;
}

// ---- the projection, once per entry ---------------------------------------------------------
bool build(double homeLat, double homeLon) {
    for (int v = 0; v < TEX_H; ++v) {
        const double lat = (90.0 - (v + 0.5) * 180.0 / TEX_H) * M_PI / 180.0;
        s_sinLat[v] = (int16_t)lround(sin(lat) * 16384);
        s_cosLat[v] = (int16_t)lround(cos(lat) * 16384);
    }
    for (int d = 0; d < TEX_W; ++d) s_cosLon[d] = (int16_t)lround(cos(d * 2 * M_PI / TEX_W) * 16384);
    for (int i = 0; i < 513; ++i) {
        // A soft twilight band, +-6 degrees of solar elevation either side of the terminator.
        const float c = (i - 256) / 256.0f;
        float t = (c + 0.10f) / 0.20f;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        s_twi[i] = (uint8_t)lroundf(t * 255);
    }

    int n = 0;
    for (int y = 0; y < SCR; ++y) {
        const float dy = (y + 0.5f) - SCR / 2.0f;
        if (fabsf(dy) >= R) { s_x0[y] = 1; s_x1[y] = 0; continue; }
        const float half = sqrtf((float)R * R - dy * dy);
        s_x0[y] = (int16_t)ceilf(SCR / 2.0f - half);
        s_x1[y] = (int16_t)floorf(SCR / 2.0f + half - 1);
        if (s_x1[y] >= s_x0[y]) n += s_x1[y] - s_x0[y] + 1;
    }
    for (int b = 0; b < NBAND_SCR; ++b) {
        int cnt = 0;
        for (int y = b * BAND; y < SCR && y < (b + 1) * BAND; ++y)
            if (s_x1[y] >= s_x0[y]) cnt += s_x1[y] - s_x0[y] + 1;
        if (!cnt) continue;
        s_lutBand[b] = (uint32_t *)heap_caps_malloc((size_t)cnt * 4, MALLOC_CAP_SPIRAM);
        if (!s_lutBand[b]) return false;
        uint32_t *q = s_lutBand[b];
        for (int y = b * BAND; y < SCR && y < (b + 1) * BAND; ++y) {
            s_lutRow[y] = q;
            if (s_x1[y] >= s_x0[y]) q += s_x1[y] - s_x0[y] + 1;
        }
    }
    (void)n;

    // Single precision throughout: the S3's FPU does float in hardware and double in
    // software, which made the first version of this loop take eight seconds.
    const float phi0 = (float)(homeLat - VIEW_LAT_BELOW_HOME) * (float)M_PI / 180.0f;
    const float sp = sinf(phi0), cp = cosf(phi0);
    const float lon0 = (float)homeLon + 180.0f;              // degrees, 0..360 at the centre
    const float toCol = TEX_W / 360.0f, toRow = TEX_H / 180.0f, deg = 180.0f / (float)M_PI;
    for (int y = 0; y < SCR; ++y) {
        const float py = -((y + 0.5f) - SCR / 2.0f) / R;
        uint32_t *row = s_lutRow[y];
        int k = 0;
        for (int x = s_x0[y]; x <= s_x1[y]; ++x) {
            const float px = ((x + 0.5f) - SCR / 2.0f) / R;
            const float z = sqrtf(fmaxf(0.0f, 1 - px * px - py * py));
            const float lat = asinf(fmaxf(-1.0f, fminf(1.0f, z * sp + py * cp)));
            float lonDeg = lon0 + atan2f(px, z * cp - py * sp) * deg;
            while (lonDeg >= 360.0f) lonDeg -= 360.0f;
            while (lonDeg < 0.0f) lonDeg += 360.0f;
            int u = (int)(lonDeg * toCol); if (u >= TEX_W) u -= TEX_W;
            int v = (int)((90.0f - lat * deg) * toRow); v = v < 0 ? 0 : (v >= TEX_H ? TEX_H - 1 : v);
            const int zq = (int)(z * 255.0f + 0.5f);
            row[k++] = (uint32_t)u | ((uint32_t)v << 10) | ((uint32_t)zq << 19);
        }
    }
    s_lutReady = true;
    return true;
}

// The atmosphere: a thin blue glow just outside the limb, drawn once; frames never touch it.
void draw_glow() {
    for (int y = 0; y < SCR; ++y) {
        for (int x = 0; x < SCR; ++x) {
            const float dx = (x + 0.5f) - SCR / 2.0f, dy = (y + 0.5f) - SCR / 2.0f;
            const float d = sqrtf(dx * dx + dy * dy) - R;
            uint16_t c = 0;
            if (d >= -1 && d < GLOW_PX) {
                const float g = 1.0f - (d + 1) / (GLOW_PX + 1);
                const float a = g * g * 0.55f;
                const float cr = s_themed ? 0.23f : 0.25f, cg = s_themed ? 0.16f : 0.55f, cb = s_themed ? 0.10f : 1.0f;
                const int r = (int)(cr * 255 * a), gg = (int)(cg * 255 * a), b = (int)(cb * 255 * a);
                c = (uint16_t)(((r >> 3) << 11) | ((gg >> 2) << 5) | (b >> 3));
            }
            s_pix[y * SCR + x].full = c;
        }
    }
}

// ---- a frame -------------------------------------------------------------------------------
void sun_now(int &sunCol, int16_t &sinS, int16_t &cosS) {
    const time_t now = time(nullptr);
    struct tm g;
    gmtime_r(&now, &g);
    const double decl = -23.44 * cos(2 * M_PI / 365.0 * (g.tm_yday + 1 + 10));
    const double h = g.tm_hour + g.tm_min / 60.0;
    double slon = -(h - 12.0) * 15.0;                         // the subsolar longitude
    sinS = (int16_t)lround(sin(decl * M_PI / 180) * 16384);
    cosS = (int16_t)lround(cos(decl * M_PI / 180) * 16384);
    double c = fmod(slon + 180.0, 360.0); if (c < 0) c += 360;
    sunCol = (int)(c / 360.0 * TEX_W) % TEX_W;
}

inline void blend(int x, int y, lv_color_t c, uint8_t a) {
    if ((unsigned)x >= (unsigned)SCR || (unsigned)y >= (unsigned)SCR) return;
    lv_color_t &d = s_pix[y * SCR + x];
    d = lv_color_mix(c, d, a);
}

// ---- home sends out waves (2.49.0) ------------------------------------------------------------
//
// So the eye finds it: the dot breathes softly, and every few seconds two fine rings run
// outwards from it. Only this box is repainted: the globe under it is kept as rendered, with
// each pixel's distance from home beside it, and a frame is a copy and two table lookups a pixel.
constexpr int WAVE_R = 46, WAVE_D = 2 * WAVE_R + 2;
constexpr uint32_t WAVE_EVERY_MS = 4600, WAVE_RUN_MS = 2300, WAVE_GAP_MS = 650, BREATH_MS = 2800;
struct Waves {
    lv_color_t under[WAVE_D * WAVE_D];
    uint8_t    dist[WAVE_D * WAVE_D];            // quarter pixels, 255 = beyond the waves
    uint8_t    light[256], dark[256];            // by distance, this frame
};
Waves     *s_waves = nullptr;
bool       s_wavesOn = false;                    // home is on the near side and `under` is good
int        s_wx = 0, s_wy = 0;                   // the box's corner
lv_color_t s_waveInk;

void waves_aim(float x, float y) {
    s_wavesOn = false;
    if (!s_waves) return;
    s_wx = (int)x - WAVE_R; s_wy = (int)y - WAVE_R;
    if (s_wx < 0 || s_wy < 0 || s_wx + WAVE_D > SCR || s_wy + WAVE_D > SCR) return;
    for (int j = 0; j < WAVE_D; ++j) {
        memcpy(s_waves->under + j * WAVE_D, s_pix + (s_wy + j) * SCR + s_wx, WAVE_D * sizeof(lv_color_t));
        for (int i = 0; i < WAVE_D; ++i) {
            const float dx = s_wx + i + 0.5f - x, dy = s_wy + j + 0.5f - y, d = sqrtf(dx * dx + dy * dy);
            s_waves->dist[j * WAVE_D + i] = d >= WAVE_R ? 255 : (uint8_t)(d * 4.0f);
        }
    }
    s_wavesOn = true;
}

void waves_draw() {
    if (!s_wavesOn) return;
    const uint32_t now = millis(), at = now % WAVE_EVERY_MS;
    const float breath = 0.5f + 0.5f * sinf((float)(now % BREATH_MS) * (2.0f * (float)M_PI / BREATH_MS));
    float rad[2], amp[2];
    for (int k = 0; k < 2; ++k) {
        const int32_t since = (int32_t)at - (int32_t)(k * WAVE_GAP_MS);
        const float f = since < 0 || since >= (int32_t)WAVE_RUN_MS ? -1.0f : (float)since / WAVE_RUN_MS;
        rad[k] = 6.0f + (WAVE_R - 9.0f) * (1.0f - (1.0f - f) * (1.0f - f));        // quick at first, then easing out
        amp[k] = f < 0 ? 0.0f : (f < 0.12f ? f / 0.12f : 1.0f) * (1.0f - f) * (k ? 0.65f : 1.0f);
    }
    for (int i = 0; i < 256; ++i) {
        const float d = i / 4.0f;
        // The dot itself keeps its colour; the glow starts at its edge.
        float a = d < 3.4f ? 0.0f : (0.16f + 0.34f * breath) * expf(-(d - 3.4f) / (3.0f + 2.5f * breath)), b = 0.0f;
        for (int k = 0; k < 2; ++k) {
            if (amp[k] <= 0) continue;
            const float w = (d - rad[k]) / 1.5f, o = (d - rad[k] - 2.6f) / 1.8f;
            if (fabsf(w) < 3) a += 0.90f * amp[k] * expf(-w * w);
            if (fabsf(o) < 3) b += 0.38f * amp[k] * expf(-o * o);                  // a dark edge, for the day side
        }
        s_waves->light[i] = (uint8_t)(255.0f * (a > 1 ? 1 : a));
        s_waves->dark[i]  = (uint8_t)(255.0f * (b > 1 ? 1 : b));
    }
    s_waves->light[255] = s_waves->dark[255] = 0;
    for (int j = 0; j < WAVE_D; ++j) {
        lv_color_t *out = s_pix + (s_wy + j) * SCR + s_wx;
        const lv_color_t *u = s_waves->under + j * WAVE_D;
        const uint8_t *dist = s_waves->dist + j * WAVE_D;
        for (int i = 0; i < WAVE_D; ++i) {
            lv_color_t c = u[i];
            const uint8_t dk = s_waves->dark[dist[i]], li = s_waves->light[dist[i]];
            if (dk > 3) c = lv_color_mix(lv_color_black(), c, dk);
            if (li > 3) c = lv_color_mix(s_waveInk, c, li);
            out[i] = c;
        }
    }
    const lv_area_t box = { (lv_coord_t)s_wx, (lv_coord_t)s_wy, (lv_coord_t)(s_wx + WAVE_D - 1), (lv_coord_t)(s_wy + WAVE_D - 1) };
    lv_obj_invalidate_area(s_canvas, &box);
    static uint32_t n = 0, since = 0;
    ++n;
    if (now - since >= 15000) {
        if (since) Serial.printf("[globe] waves %lu fps, %lu ms each\n", (unsigned long)(n * 1000 / (now - since)), (unsigned long)(millis() - now));
        since = now; n = 0;
    }
}

// Where home is on the glass for a view turned rotDeg away from it. false = on the far side.
bool home_at(float rotDeg, float &x, float &y) {
    const float D2R = (float)M_PI / 180.0f;
    const float lat0 = (s_homeLat - VIEW_LAT_BELOW_HOME) * D2R, lon0 = (s_homeLon + rotDeg) * D2R;
    const float lat = s_homeLat * D2R, d = s_homeLon * D2R - lon0;
    const float cl = cosf(lat), sl = sinf(lat), cd = cosf(d);
    x = SCR / 2.0f + R * cl * sinf(d); y = SCR / 2.0f - R * (sl * cosf(lat0) - cl * sinf(lat0) * cd);
    return sl * sinf(lat0) + cl * cosf(lat0) * cd >= 0.05f;
}

void draw_home(float rotDeg) {
    float x, y;
    if (!home_at(rotDeg, x, y)) {
        lv_obj_add_flag(s_home, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(s_homeShadow, LV_OBJ_FLAG_HIDDEN);
        s_wavesOn = false;
        return;
    }
    const lv_color_t ink = lv_color_hex(s_themed ? 0x1E1610 : 0xF2F0EA);   // dark ink on the paper globe
    for (int yy = (int)y - 9; yy <= (int)y + 9; ++yy)
        for (int xx = (int)x - 9; xx <= (int)x + 9; ++xx) {
            const float r = sqrtf((xx + 0.5f - x) * (xx + 0.5f - x) + (yy + 0.5f - y) * (yy + 0.5f - y));
            if (r <= 3.4f) blend(xx, yy, ink, 255);                                   // the dot
            else if (r > 5.4f && r < 7.0f) blend(xx, yy, ink, 170);                   // the ring
            else if (r >= 3.4f && r < 7.8f) blend(xx, yy, lv_color_black(), 90);     // a dark edge for the day side
        }
    waves_aim(x, y);
    lv_obj_set_pos(s_home, (lv_coord_t)(x + 11), (lv_coord_t)(y - 8));
    lv_obj_set_pos(s_homeShadow, (lv_coord_t)(x + 12), (lv_coord_t)(y - 7));
    lv_obj_clear_flag(s_home, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(s_homeShadow, LV_OBJ_FLAG_HIDDEN);
}

struct View { int rot, fine, sunCol; int16_t sinS, cosS; float hx, hy; bool home; };

__attribute__((always_inline)) inline uint16_t lit(int u, int v, int lz, const View &w) {
    int du = u - w.sunCol; if (du < 0) du += TEX_W;
    const int cosz = ((int)s_sinLat[v] * w.sinS + (((int)s_cosLat[v] * ((w.cosS * (int)s_cosLon[du]) >> 14)))) >> 14;
    const int t = s_twi[(cosz >> 6) + 256];                       // daylight 0..255
    const uint16_t p = dayRow(v)[u];
    const int r8 = (p >> 11) << 3, g8 = ((p >> 5) & 0x3F) << 2, b8 = (p & 0x1F) << 3;
    int r, g, b;
    if (s_themed) {   // night as candlelight shadow: dimmer and warmer, never black
        const int f = 92 + ((163 * t) >> 8);
        r = (((r8 * f) >> 8) * lz) >> 8;
        g = (((g8 * (f - ((255 - t) * 14 >> 8))) >> 8) * lz) >> 8;
        b = (((b8 * (f - ((255 - t) * 34 >> 8))) >> 8) * lz) >> 8;
        if (g < 0) g = 0;
        if (b < 0) b = 0;
    } else {
        const int dg = (t * (90 + ((166 * t) >> 8))) >> 8;        // day: dimmer toward dusk
        const int nt = 255 - t, L = nt ? nightRow(v)[u] : 0;
        r = ((r8 * dg) >> 8) + ((((r8 * 13) >> 8) + L) * nt >> 8);
        g = ((g8 * dg) >> 8) + ((((g8 * 13) >> 8) + ((L * 209) >> 8)) * nt >> 8);
        b = ((b8 * dg) >> 8) + ((((b8 * 13) >> 8) + ((L * 140) >> 8)) * nt >> 8);
        r = (r * lz) >> 8; g = (g * lz) >> 8; b = (b * lz) >> 8;
    }
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

__attribute__((always_inline)) inline uint16_t shade(uint32_t e, const View &w) {
    int u = (int)(e & 0x3FF) + w.rot; if (u >= TEX_W) u -= TEX_W;
    return lit(u, (int)((e >> 10) & 0x1FF), 140 + ((115 * (int)(e >> 19)) >> 8), w);   // limb darkening
}

struct Half { const View *w; int first; };
__attribute__((optimize("O3")))
void render_half(void *arg) {
    const Half &h = *(const Half *)arg;
    const View w = *h.w;
    for (int y0 = h.first; y0 < SCR; y0 += 16)
        for (int y = y0; y < y0 + 8 && y < SCR; ++y) {
            const uint32_t *row = s_lutRow[y];
            uint16_t *out = (uint16_t *)s_pix + y * SCR + s_x0[y];
            for (int k = 0, n = s_x1[y] - s_x0[y]; k <= n; ++k) out[k] = shade(row[k], w);
        }
}

void render(const View &w) {
    Half a = { &w, 0 }, b = { &w, 8 };
    const bool two = page_slide::help(render_half, &b);
    render_half(&a);
    if (two) page_slide::helpDone(); else render_half(&b);
    lv_obj_invalidate(s_canvas);
}

// ---- turning ---------------------------------------------------------------------------------
//
// A frame in full takes too long to turn with: seven a second, in jumps of a whole detent. While
// the globe turns every second pixel of every second row is computed and the rest is filled in
// between, on both cores, strip by strip straight to the panel (as page_slide does it). The name
// and the time lie over the globe as LVGL labels, so for that long they are kept as masks and
// laid over each strip. A quarter of a second after it stops, the full picture takes over.
struct Mask { uint8_t *a = nullptr; int w = 0, h = 0; };
Mask s_timeMask, s_nameMask;
int  s_timeX = 0, s_timeY = 0;

void mask_free(Mask &m) { heap_caps_free(m.a); m = Mask(); }
void mask_make(Mask &m, lv_obj_t *label) {
    mask_free(m);
    const char *txt = lv_label_get_text(label);
    const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
    const int space = lv_obj_get_style_text_letter_space(label, 0);
    lv_point_t sz;
    lv_txt_get_size(&sz, txt, font, space, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (sz.x <= 0 || sz.y <= 0 || sz.x > 400 || sz.y > 60) return;
    m.a = (uint8_t *)heap_caps_calloc(1, (size_t)sz.x * sz.y, MALLOC_CAP_SPIRAM);
    if (!m.a) return;
    m.w = sz.x; m.h = sz.y;
    int pen = 0;
    for (uint32_t i = 0;;) {
        const uint32_t ch = _lv_txt_encoded_next(txt, &i);
        if (!ch) break;
        uint32_t peek = i;
        const uint32_t next = _lv_txt_encoded_next(txt, &peek);
        lv_font_glyph_dsc_t g;
        if (!lv_font_get_glyph_dsc(font, &g, ch, next)) continue;
        const uint8_t *bmp = g.box_w && g.box_h ? lv_font_get_glyph_bitmap(g.resolved_font ? g.resolved_font : font, ch) : nullptr;
        if (bmp && g.bpp && g.bpp <= 8) {
            const int top = lv_font_get_line_height(font) - font->base_line - g.box_h - g.ofs_y, full = (1 << g.bpp) - 1;
            uint32_t bit = 0;
            for (int y = 0; y < g.box_h; ++y)
                for (int x = 0; x < g.box_w; ++x, bit += g.bpp) {
                    const int v = (bmp[bit >> 3] >> (8 - g.bpp - (bit & 7))) & full;
                    const int px = pen + g.ofs_x + x, py = top + y;
                    if (v && px >= 0 && py >= 0 && px < m.w && py < m.h) m.a[py * m.w + px] = (uint8_t)(v * 255 / full);
                }
        }
        pen += g.adv_w + space;
    }
}

void mask_row(const Mask &m, int mx, int my, int y, uint16_t *row, lv_color_t ink, int opa) {
    if (!m.a || y < my || y >= my + m.h) return;
    const uint8_t *a = m.a + (y - my) * m.w;
    for (int i = 0; i < m.w; ++i) {
        const int x = mx + i;
        if (!a[i] || x < 0 || x >= SCR) continue;
        lv_color_t d; d.full = row[x];
        row[x] = lv_color_mix(ink, d, (uint8_t)(a[i] * opa / 255)).full;
    }
}

// The globe's map at half size with day and night already in it, for turning: the sun does not
// move meanwhile, and lighting each pixel anew was most of a frame. One more column than the map
// has, so that the pixel to the right never needs a wrap. 148 KB.
constexpr int LIT_W = TEX_W / 2, LIT_H = TEX_H / 2;
uint16_t *s_lit = nullptr;
int       s_litSun = INT32_MIN;

inline uint16_t mid(uint32_t a, uint32_t b) { return (uint16_t)((a & b) + (((a ^ b) & 0xF7DE) >> 1)); }

__attribute__((optimize("O3")))
void lit_half(void *arg) {
    const Half &h = *(const Half *)arg;
    const View w = *h.w;
    for (int V = h.first; V < LIT_H; V += 2) {
        uint16_t *out = s_lit + V * (LIT_W + 1);
        for (int U = 0; U < LIT_W; ++U) out[U] = mid(lit(2 * U, 2 * V, 256, w), lit(2 * U + 1, 2 * V + 1, 256, w));
        out[LIT_W] = out[0];
    }
}
void lit_build(const View &w) {
    if (!s_lit) s_lit = (uint16_t *)heap_caps_malloc((size_t)(LIT_W + 1) * LIT_H * 2, MALLOC_CAP_SPIRAM);
    s_litSun = w.sunCol;
    if (!s_lit) return;                                       // turns in full frames then, slower
    Half a = { &w, 0 }, b = { &w, 1 };
    const bool two = page_slide::help(lit_half, &b);
    lit_half(&a);
    if (two) page_slide::helpDone(); else lit_half(&b);
}

// A pixel of the turning globe: between two columns of that map, in eighths, so the picture
// glides by half pixels instead of stepping from column to column.
__attribute__((always_inline)) inline uint16_t glide(uint32_t e, int fine) {
    int at = (int)(e & 0x3FF) * 4 + fine; if (at >= LIT_W * 8) at -= LIT_W * 8;
    const uint16_t *m = s_lit + ((e >> 11) & 0xFF) * (LIT_W + 1) + (at >> 3);
    const uint32_t f = at & 7, dim = (140 + ((115 * (e >> 19)) >> 8) + 1) >> 3;
    const uint32_t a = (m[0] | ((uint32_t)m[0] << 16)) & 0x07E0F81Fu, b = (m[1] | ((uint32_t)m[1] << 16)) & 0x07E0F81Fu;
    const uint32_t x = ((a * (8 - f) + b * f) >> 3) & 0x07E0F81Fu;
    const uint32_t y = ((x * dim) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(y | (y >> 16));
}

// A row at half the width, filled in between, and what lies outside the disc as it is.
__attribute__((optimize("O3")))
void row_half(const View &w, int y, uint16_t *out) {
    const uint16_t *pix = (const uint16_t *)s_pix + y * SCR;
    const int x0 = s_x0[y], x1 = s_x1[y];
    if (x1 - x0 < 4) { memcpy(out, pix, SCR * 2); return; }
    memcpy(out, pix, x0 * 2);
    memcpy(out + x1 + 1, pix + x1 + 1, (SCR - 1 - x1) * 2);
    const uint32_t *row = s_lutRow[y] - x0;
    const int e0 = (x0 + 1) & ~1, e1 = x1 & ~1;
    const int fine = w.fine;
    uint16_t last = glide(row[e0], fine);
    if (e0 > x0) out[x0] = last;
    out[e0] = last;
    for (int x = e0 + 2; x <= e1; x += 2) {
        const uint16_t c = glide(row[x], fine);
        out[x - 1] = mid(last, c);
        out[x] = last = c;
    }
    if (x1 > e1) out[x1] = last;
}

struct Strip { const View *w; int y0; uint16_t *d; uint16_t *spare; };
constexpr int STRIP = display::BAND_ROWS / 2;

__attribute__((optimize("O3")))
void strip_out(void *arg) {
    const Strip &s = *(const Strip *)arg;
    const View w = *s.w;
    const int rows = LV_MIN(STRIP, SCR - s.y0);
    for (int j = 0; j < rows; j += 2) row_half(w, s.y0 + j, s.d + j * SCR);
    for (int j = 1; j < rows; j += 2) {
        const int y = s.y0 + j;
        uint16_t *out = s.d + j * SCR;
        const uint16_t *up = out - SCR, *dn = up;
        if (j + 1 < rows) dn = out + SCR;
        else if (y + 1 < SCR) { row_half(w, y + 1, s.spare); dn = s.spare; }
        const int dy = dn == up ? y - 1 : y + 1;
        memcpy(out, (const uint16_t *)s_pix + y * SCR, SCR * 2);
        for (int x = s_x0[y]; x <= s_x1[y]; ++x) {
            const bool a = x >= s_x0[y - 1] && x <= s_x1[y - 1], b = x >= s_x0[dy] && x <= s_x1[dy];
            out[x] = a && b ? mid(up[x], dn[x]) : a ? up[x] : b ? dn[x] : out[x];
        }
    }
    const lv_color_t ink = lv_obj_get_style_text_color(s_time, 0), dark = lv_obj_get_style_text_color(s_timeShadow, 0);
    const lv_color_t dot = lv_color_hex(s_themed ? 0x1E1610 : 0xF2F0EA);
    for (int j = 0; j < rows; ++j) {
        const int y = s.y0 + j;
        uint16_t *row = s.d + j * SCR;
        if (w.home) {
            if (fabsf(y + 0.5f - w.hy) < 9)
                for (int x = LV_MAX(0, (int)w.hx - 9); x <= LV_MIN(SCR - 1, (int)w.hx + 9); ++x) {
                    const float d = sqrtf((x + 0.5f - w.hx) * (x + 0.5f - w.hx) + (y + 0.5f - w.hy) * (y + 0.5f - w.hy));
                    lv_color_t c; c.full = row[x];
                    if (d <= 3.4f) c = dot;
                    else if (d > 5.4f && d < 7.0f) c = lv_color_mix(dot, c, 170);
                    else if (d < 7.8f) c = lv_color_mix(lv_color_black(), c, 90);
                    row[x] = c.full;
                }
            mask_row(s_nameMask, (int)(w.hx + 12), (int)(w.hy - 7), y, row, dark, LV_OPA_70);
            mask_row(s_nameMask, (int)(w.hx + 11), (int)(w.hy - 8), y, row, ink, 255);
        }
        mask_row(s_timeMask, s_timeX + 1, s_timeY + 1, y, row, dark, LV_OPA_70);
        mask_row(s_timeMask, s_timeX, s_timeY, y, row, ink, 255);
    }
    uint32_t *q = (uint32_t *)s.d;
    for (int i = 0; i < rows * SCR / 2; ++i) { const uint32_t v = q[i]; q[i] = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu); }
}

void turn_frame(const View &w) {
    int k = 0;
    for (int y0 = 0; y0 < SCR; y0 += 2 * STRIP, k ^= 2) {
        Strip a = { &w, y0, display::slot(k), T->spare[0] }, b = { &w, y0 + STRIP, display::slot(k + 1), T->spare[1] };
        const bool two = b.y0 < SCR, helped = two && page_slide::help(strip_out, &b);
        strip_out(&a);
        display::slotPush(a.d, 0, a.y0, SCR, LV_MIN(STRIP, SCR - a.y0));
        if (!two) break;
        if (helped) page_slide::helpDone(); else strip_out(&b);
        display::slotPush(b.d, 0, b.y0, SCR, LV_MIN(STRIP, SCR - b.y0));
    }
    display::bandEnd();
}

bool can_turn() {
    if (!s_lit || !display::direct() || lv_scr_act() != s_scr || lv_disp_get_scr_prev(NULL) || orb_screen_covered()) return false;
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(lv_layer_top()); ++i)
        if (!lv_obj_has_flag(lv_obj_get_child(lv_layer_top(), i), LV_OBJ_FLAG_HIDDEN)) return false;
    return true;
}

void update_time() {
    const time_t now = time(nullptr);
    if (now < 1700000000) return;                 // no clock yet: leave it blank
    struct tm t;
    localtime_r(&now, &t);
    const int m = t.tm_hour * 60 + t.tm_min;
    if (m == s_shownMinute) return;
    s_shownMinute = m;
    char b[8];
    snprintf(b, sizeof(b), "%02d:%02d", t.tm_hour, t.tm_min);
    lv_label_set_text(s_time, b);
    lv_label_set_text(s_timeShadow, b);
}

// s_offsetDeg is where the knob wants the globe, s_viewDeg where it is: it follows softly, so a
// detent is a push and not a jump. Neither is wrapped while it turns, or a quick spin past the
// far side would run back the short way.
float    s_viewDeg = 0;
bool     s_homing = false, s_turning = false;
uint32_t s_tickAt = 0, s_movedAt = 0;

void tick_cb(lv_timer_t *) {
    if (!s_active || !s_lutReady) return;
    const uint32_t now = millis();
    const float dt = LV_MIN(now - s_tickAt, 100u);
    s_tickAt = now;
    // Glide home after a few seconds of stillness, the short way round.
    if (s_offsetDeg != 0 && now - s_lastTurnMs > HOME_AFTER_MS) {
        s_viewDeg -= 360.0f * roundf(s_offsetDeg / 360.0f);
        s_offsetDeg = 0; s_homing = true;
    }
    const bool moving = s_viewDeg != s_offsetDeg;
    if (moving) {
        s_viewDeg += (s_offsetDeg - s_viewDeg) * (1.0f - expf(-dt / (s_homing ? 380.0f : 110.0f)));
        if (fabsf(s_offsetDeg - s_viewDeg) < 0.25f) s_viewDeg = s_offsetDeg;
    }
    View w;
    w.rot = (int)lroundf(s_viewDeg / 360.0f * TEX_W) % TEX_W; if (w.rot < 0) w.rot += TEX_W;
    w.fine = (int)lroundf(s_viewDeg / 360.0f * (LIT_W * 8)) % (LIT_W * 8); if (w.fine < 0) w.fine += LIT_W * 8;
    sun_now(w.sunCol, w.sinS, w.cosS);
    if (moving && can_turn()) {
        if (!s_turning) {
            s_turning = true; s_wavesOn = false;
            mask_make(s_timeMask, s_time); mask_make(s_nameMask, s_home);
            lv_area_t a; lv_obj_get_coords(s_time, &a);
            s_timeX = a.x1; s_timeY = a.y1;
            lv_timer_set_period(s_timer, 10);
        }
        w.home = home_at((float)w.fine * 360.0f / (LIT_W * 8), w.hx, w.hy);
        const uint32_t t0 = micros();
        turn_frame(w);
        static uint32_t n = 0, us = 0, since = 0;
        if (now - s_movedAt > 500) { n = us = 0; since = now; }
        ++n; us += micros() - t0;
        if (n == 30) { Serial.printf("[globe] turning %lu fps, %lu us each\n", (unsigned long)(29000 / LV_MAX(1u, now - since)), (unsigned long)(us / n)); n = us = 0; since = now; }
        s_movedAt = now;
        return;
    }
    if (s_turning) {
        if (now - s_movedAt < 250 && can_turn()) return;      // perhaps the next detent is on its way
        s_turning = false; s_drawnRot = INT32_MIN;            // now in full
        mask_free(s_timeMask); mask_free(s_nameMask);
        lv_timer_set_period(s_timer, TICK_MS);
    }
    update_time();
    if (w.rot == s_drawnRot && w.sunCol == s_drawnSun) {
        if (s_litSun != w.sunCol) lit_build(w);
        if (lv_scr_act() == s_scr && !orb_screen_covered()) waves_draw();
        return;
    }
    s_drawnRot = w.rot; s_drawnSun = w.sunCol;
    const uint32_t t0 = micros();
    render(w);
    draw_home((float)w.rot * 360.0f / TEX_W);
    static uint32_t s_logged = 0;
    if (millis() - s_logged > 3000) { s_logged = millis(); Serial.printf("[globe] frame %lu us\n", (unsigned long)(micros() - t0)); }
}

void release_all() {
    if (s_canvas) { lv_obj_del(s_canvas); s_canvas = nullptr; }
    if (s_pix)   { heap_caps_free(s_pix);   s_pix = nullptr; }
    for (auto &b : s_dayBand)   if (b) { heap_caps_free(b); b = nullptr; }
    for (auto &b : s_nightBand) if (b) { heap_caps_free(b); b = nullptr; }
    for (auto &b : s_lutBand)   if (b) { heap_caps_free(b); b = nullptr; }
    s_lutReady = false;
    if (T) { heap_caps_free(T); T = nullptr; }
    if (s_waves) { heap_caps_free(s_waves); s_waves = nullptr; }
    s_wavesOn = false;
    if (s_turning) { s_turning = false; lv_timer_set_period(s_timer, TICK_MS); }
    mask_free(s_timeMask); mask_free(s_nameMask);
    heap_caps_free(s_lit); s_lit = nullptr; s_litSun = INT32_MIN;
}

void show_msg(const char *t) {
    lv_label_set_text(s_msg, t);
    lv_obj_clear_flag(s_msg, LV_OBJ_FLAG_HIDDEN);
}

}  // namespace

namespace globeview {

void init() {
    s_scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    s_msg = lv_label_create(s_scr);
    lv_obj_set_style_text_font(s_msg, &font_de_16, 0);
    lv_obj_set_style_text_color(s_msg, lv_color_hex(0xB0B6BE), 0);
    lv_obj_set_style_text_align(s_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_msg);
    lv_obj_add_flag(s_msg, LV_OBJ_FLAG_HIDDEN);
    for (lv_obj_t **l : { &s_timeShadow, &s_time }) {
        *l = lv_label_create(s_scr);
        lv_obj_set_style_text_font(*l, theme_font::page(&font_sat_18), 0);
        lv_obj_set_style_text_letter_space(*l, 1, 0);
        lv_label_set_text(*l, "");
    }
    lv_obj_set_style_text_color(s_time, lv_color_hex(0xF2F0EA), 0);
    lv_obj_set_style_text_color(s_timeShadow, lv_color_black(), 0);
    lv_obj_set_style_text_opa(s_timeShadow, LV_OPA_70, 0);
    lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, TIME_Y - 12);
    lv_obj_align(s_timeShadow, LV_ALIGN_TOP_MID, 1, TIME_Y - 11);
    for (lv_obj_t **l : { &s_homeShadow, &s_home }) {
        *l = lv_label_create(s_scr);
        lv_obj_set_style_text_font(*l, theme_font::page(&font_sat_12), 0);
        lv_obj_set_style_text_letter_space(*l, 1, 0);
        lv_label_set_text(*l, "");
        lv_obj_add_flag(*l, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_text_color(s_home, lv_color_hex(0xF2F0EA), 0);
    lv_obj_set_style_text_color(s_homeShadow, lv_color_black(), 0);
    lv_obj_set_style_text_opa(s_homeShadow, LV_OPA_70, 0);
    s_timer = lv_timer_create(tick_cb, TICK_MS, nullptr);
}

lv_obj_t *screen() { return s_scr; }

void onEnter(double homeLat, double homeLon, const char *homeName) {
    s_homeLat = (float)homeLat; s_homeLon = (float)homeLon;
    // The name in capitals, German umlauts included (UTF-8 0xC3 0xA4/B6/BC -> 0x84/96/9C).
    snprintf(s_homeName, sizeof(s_homeName), "%s", (homeName && *homeName) ? homeName : tr("HOME", "ZUHAUSE"));
    for (char *p = s_homeName; *p; ++p) {
        if (*p >= 'a' && *p <= 'z') *p -= 32;
        else if ((uint8_t)p[0] == 0xC3 && ((uint8_t)p[1] == 0xA4 || (uint8_t)p[1] == 0xB6 || (uint8_t)p[1] == 0xBC)) { p[1] -= 0x20; ++p; }
    }
    lv_label_set_text(s_home, s_homeName);
    lv_label_set_text(s_homeShadow, s_homeName);
    const uint32_t t0 = millis();
    lv_obj_add_flag(s_msg, LV_OBJ_FLAG_HIDDEN);
    s_offsetDeg = s_viewDeg = 0; s_homing = false; s_tickAt = millis(); s_drawnRot = s_drawnSun = INT32_MIN;
    s_shownMinute = -1;                           // the time is set on the first tick
    lv_obj_add_flag(s_home, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(s_homeShadow, LV_OBJ_FLAG_HIDDEN);   // until drawn
    s_pix   = (lv_color_t *)heap_caps_malloc((size_t)SCR * SCR * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    T = (Tables *)heap_caps_calloc(1, sizeof(Tables), MALLOC_CAP_SPIRAM);
    bool ok = s_pix != nullptr && T != nullptr;
    for (int b = 0; ok && b < NBAND_TEX; ++b) {
        s_dayBand[b]   = (uint16_t *)heap_caps_malloc((size_t)TEX_W * BAND * 2, MALLOC_CAP_SPIRAM);
        s_nightBand[b] = (uint8_t *)heap_caps_malloc((size_t)TEX_W * BAND, MALLOC_CAP_SPIRAM);
        ok = s_dayBand[b] && s_nightBand[b];
    }
    if (!ok) {
        Serial.printf("[globe] no PSRAM: free %u, largest block %u\n",
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
        release_all();
        diag::log("globe: no PSRAM");
        show_msg(tr("Not enough memory", "Nicht genug Speicher"));
        return;
    }
    char globe[64];
    snprintf(globe, sizeof(globe), "/themes/%s/globe.jpg", theme_select::activeSlug());
    s_themed = theme_select::activeSlug()[0] && theme_sd::exists(globe) && load_jpg(globe, T_DAY);
    // On a theme's globe the time and the name take the theme's page ink (settings_style
    // pageInk), with a shadow of the opposite brightness. This was a fixed dark brown on a
    // cream shadow, right for RustyIron's paper globe (whose ink is that brown) and unreadable
    // on Sauerland's dark one.
    uint32_t ink = 0xF2F0EA;
    bool lightInk = true;
    if (s_themed) {
        ink = theme_style::settings().pageInk;
        lightInk = (((ink >> 16) & 255) * 3 + ((ink >> 8) & 255) * 6 + (ink & 255)) / 10 > 128;
    }
    lv_obj_set_style_text_color(s_time, lv_color_hex(ink), 0);
    lv_obj_set_style_text_color(s_home, lv_color_hex(ink), 0);
    for (lv_obj_t *l : { s_timeShadow, s_homeShadow })
        lv_obj_set_style_text_color(l, lightInk ? lv_color_black() : lv_color_hex(0xEADFC4), 0);
    if (!s_themed && (!load_jpg("/earth/day.jpg", T_DAY) || !load_jpg("/earth/night.jpg", T_NIGHT))) {
        release_all();
        show_msg(tr("Earth pictures missing\n/earth/day.jpg, night.jpg\non the SD card",
                    "Erdbilder fehlen\n/earth/day.jpg, night.jpg\nauf der SD-Karte"));
        return;
    }
    if (!build(homeLat, homeLon)) {
        Serial.printf("[globe] no PSRAM for the projection: free %u, largest block %u\n",
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
        release_all();
        show_msg(tr("Not enough memory", "Nicht genug Speicher"));
        return;
    }
    s_canvas = lv_canvas_create(s_scr);
    lv_canvas_set_buffer(s_canvas, s_pix, SCR, SCR, LV_IMG_CF_TRUE_COLOR);
    lv_obj_center(s_canvas);
    lv_obj_move_background(s_canvas);
    draw_glow();
    s_waves = (Waves *)heap_caps_malloc(sizeof(Waves), MALLOC_CAP_SPIRAM);   // without it: the still dot
    s_waveInk = lv_color_hex(theme_style::radar().sweepColor);
    s_active = true;
    tick_cb(nullptr);
    Serial.printf("[globe] ready in %lu ms, home %.2f %.2f\n", (unsigned long)(millis() - t0), homeLat, homeLon);
}

void onExit() {
    s_active = false;
    release_all();
}

void onTurn(int delta) {
    if (!s_active) return;
    s_offsetDeg += delta * DEG_PER_DETENT;
    s_homing = false;
    s_lastTurnMs = millis();
}

}  // namespace globeview

#else
namespace globeview {
void init() {}
lv_obj_t *screen() { return nullptr; }
void onEnter(double, double, const char *) {}
void onExit() {}
void onTurn(int) {}
}
#endif
