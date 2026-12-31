/**
 * Plane Radar 2.0 — LVGL v8.x configuration.
 * Reached via -DLV_CONF_INCLUDE_SIMPLE (LVGL does #include "lv_conf.h").
 * Only the settings we care about are listed; everything else falls back to the
 * library defaults in lv_conf_internal.h. Tuned for the CO5300 466x466 AMOLED.
 */
#if 1 /* Enable content */

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/*====================
   COLOR SETTINGS
 *====================*/
#define LV_COLOR_DEPTH 16
/* 0: native RGB565 order — paired with gfx->draw16bitRGBBitmap() in the flush_cb.
   If colors look byte-swapped on hardware, set this to 1 and use draw16bitBeRGBBitmap(). */
#define LV_COLOR_16_SWAP 0
// ON since 2026-09-27, and it is not optional for a feature this firmware already ships.
//
// LVGL's own template says it plainly: "It's required if opa, and transform_* style
// properties are used." The Headlines screen's Angle control sets transform_angle on the
// headline block. With this at 0, lv_draw_sw_layer_create refuses the layer outright and
// the block is NOT DRAWN — while still being touchable, because hit-testing does not care
// whether anything was painted. Drewzy reported exactly that on 2026-09-27: headlines gone
// at any angle, but tapping blind still opened a story.
//
// Measured rather than argued, on the News screen at 20 degrees: 4,124 lit pixels in the
// headline band with this on, and 0 with it off.
//
// The risk it carries is that the DISPLAY's default background becomes transparent
// (lv_hal_disp.c). That is harmless here because every screen in this firmware sets its own
// LV_OPA_COVER background explicitly — clock, intel, settings, weather and spycam all do,
// and were checked before this was changed.
#define LV_COLOR_SCREEN_TRANSP 1
#define LV_COLOR_MIX_ROUND_OFS 0
#define LV_COLOR_CHROMA_KEY lv_color_hex(0x00ff00)

/*=========================
   MEMORY SETTINGS
 *=========================*/
/* Object/style pool (internal RAM). Big bitmap draw buffers are allocated
   separately in PSRAM in display.cpp. Bump this if the radar UI grows. */
// LVGL's heap comes from PSRAM, not the 64 KB internal pool it used to own. A theme's
// font is parsed into this heap by lv_font_load(), and one 71 px face is 44 KB, which the
// old pool could not serve — LVGL does not check the failed allocation and panics on the
// null pointer. See include/lv_psram_alloc.h for the full reasoning.
#define LV_MEM_CUSTOM 1

/* Render one object into an image buffer. Used by the radar to etch the map
 * (roads/coastline/airports) ONCE per location instead of re-vectoring 513
 * polylines on every frame — measured at ~25% of the radar's frame budget. */
#define LV_USE_SNAPSHOT 1
#define LV_MEM_CUSTOM_INCLUDE "lv_psram_alloc.h"
#define LV_MEM_CUSTOM_ALLOC   orb_lv_malloc
#define LV_MEM_CUSTOM_FREE    orb_lv_free
#define LV_MEM_CUSTOM_REALLOC orb_lv_realloc
#define LV_MEM_ADR 0
#define LV_MEM_BUF_MAX_NUM 16
#define LV_MEMCPY_MEMSET_STD 0

/*====================
   HAL SETTINGS
 *====================*/
#define LV_DISP_DEF_REFR_PERIOD 16   /* ms; ~60 Hz cap (SPI bandwidth is the real limit) */
#define LV_INDEV_DEF_READ_PERIOD 20  /* ms */

/* On the device, drive LVGL's tick from Arduino's millis() — no separate ticker.
   On the native SDL simulator there is no Arduino.h, so fall back to lv_tick_inc()
   (called from the sim main loop). */
#if defined(ARDUINO) || defined(ESP_PLATFORM)
#  define LV_TICK_CUSTOM 1
#  define LV_TICK_CUSTOM_INCLUDE "Arduino.h"
#  define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())
#else
#  define LV_TICK_CUSTOM 0
#endif

#define LV_DPI_DEF 130

/*=======================
   FEATURE / DRAW CONFIG
 *=======================*/
#define LV_DRAW_COMPLEX 1
#define LV_SHADOW_CACHE_SIZE 0
#define LV_CIRCLE_CACHE_SIZE 4
#define LV_DISP_ROT_MAX_BUF (10 * 1024)

/*==================
   LOG (serial)
 *==================*/
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

/*==================
   ASSERTS / DEBUG
 *==================*/
#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0
#define LV_USE_REFR_DEBUG 0

/*==================
   FONTS
 *==================*/
#define LV_USE_QRCODE 1             /* its generator: the code on the help's phone page (quick_help.cpp) */
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 1   /* large-text mode: 14 -> 18 */
#define LV_FONT_MONTSERRAT_20 1   /* large-text mode: 16 -> 20 */
/* 22..44: the Headlines screen's size ladder (THEME_CAPS 12). A theme picks a face from
   this set and nothing else — LVGL fonts are compiled glyph bitmaps, so a size that is not
   linked in cannot be drawn at all, and the whole ladder has to exist in the binary for a
   slider to be able to land on it. Roughly 20-60 KB of flash each at these sizes, which is
   what buys headlines readable from across a room. */
#define LV_FONT_MONTSERRAT_22 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_26 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_32 1
/* 36, 40 and 44 went in 2.48.0 to make room for the Strom app and what comes after it (about
   200 KB): font_ladder.h hands a design that asks for them 32 instead. */
#define LV_FONT_MONTSERRAT_36 0
#define LV_FONT_MONTSERRAT_40 0
#define LV_FONT_MONTSERRAT_44 0
#define LV_FONT_MONTSERRAT_48 1   /* big clock face (app shell), and the top of the ladder */
/* German umlauts for the built-in Montserrat sizes: font_de_NN carries the umlauts, sharp s
 * and degree sign and falls back to lv_font_montserrat_NN for everything else (src/font_de_*.c,
 * tools/gen_lv_font.py). Every screen uses font_de_NN where it used the Montserrat, so German
 * text never draws holes; declared here so no file has to remember to declare them. */
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(font_de_12) LV_FONT_DECLARE(font_de_14) LV_FONT_DECLARE(font_de_16) LV_FONT_DECLARE(font_de_18) LV_FONT_DECLARE(font_de_20) LV_FONT_DECLARE(font_de_22) LV_FONT_DECLARE(font_de_24) LV_FONT_DECLARE(font_de_26) LV_FONT_DECLARE(font_de_28) LV_FONT_DECLARE(font_de_32) LV_FONT_DECLARE(font_de_48)
#define LV_FONT_DEFAULT &font_de_14

/*==================
   WIDGETS
 *==================*/
/* Core widgets default to enabled in v8. Spinner lives in "extra" — enable it
   explicitly for the M0 hello screen. */
#define LV_USE_ARC 1
#define LV_USE_LABEL 1
#define LV_USE_SPINNER 1
#define LV_USE_LIST 1
#define LV_USE_TILEVIEW 1

#endif /* LV_CONF_H */
#endif /* Enable content */
