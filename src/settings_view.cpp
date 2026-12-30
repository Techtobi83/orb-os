#include "settings_view.h"
#include "app_shell.h"
#include "app_theme.h"
#include "theme_select.h"   // which Launch Kit design (of however many are installed on the SD card) is active
#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <lvgl.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>   // strdup, free: the wheel rows keep their full text on the label (fit_label)
#include "config.h"     // SCREEN_W / SCREEN_H
#include "splash_art.h" // splash_art_decode() — the boot splash, reused for the About page
#include "splash_lines.h" // the three standing lines and the glass over them
#include "diag_log.h"
#include "custom_settings.h"    // CUSTOM_HAS_SETTINGS (compile-time show/hide gate) + compiled fallback defaults — see theme_style.h
#include "settings_sprite.h"    // settings_custom_plate()/settings_custom_overlay() — the editor's baked background / CRT+glass
#include "settings_text.h"      // settings_text::draw_item() — the wheel's glow-capable text, shared by every list
#include "theme_style.h"
#include "lang.h"         // Settings > Language, and tr() for every word on these pages
#include "theme_font.h"   // per-theme fonts, with the compiled font as fallback        // per-theme wheel geometry/colors/highlight/default-selection — the runtime half of custom_settings.h's macros

// Shared with main.cpp.
extern int  host_get_brightness();
extern void host_set_brightness(int v, bool save);
extern uint32_t host_get_idle_ms();
extern void     host_set_idle_ms(uint32_t ms);
extern int      host_get_auto_page_min();          // 0 = off
extern void     host_set_auto_page_min(int minutes);
extern int      host_get_night_mode();             // 0 off, 1 22-07, 2 always
extern void     host_set_night_mode(int mode);
extern int      host_get_night_from();             // night hours, 2.43.0 (main.cpp)
extern int      host_get_night_to();
extern void     host_set_night_hours(int from, int to);
extern void host_set_location(double lat, double lon);              // saves + reboots
extern void host_set_location_named(const char *name, double lat, double lon);  // + records in recents
extern bool host_locate_current();                                 // IP-locate + set + reboot; false = failed, didn't reboot
extern void host_geocode_request(const char *query);   // asks the network task; never blocks
extern int  host_geocode_result(char names[][40], double *lats, double *lons, int maxN);   // -1 = still looking
extern int  host_recents_get(char names[][40], double *lats, double *lons, int maxN);
// What this place is CALLED, saved beside the coordinates by whichever path set them.
// Lerxtwood asked for it on the Location page as well as on the flight tracker, and said
// the Settings one is fine always on, which is how it is drawn: it is not themeable and
// there is nothing to switch.
extern bool host_location_name(char *out, size_t n);
extern void host_recents_add(const char *name, double lat, double lon);
extern int  host_get_volume();
extern void host_set_volume(int v, bool save);
extern bool host_sound_radar();
extern void host_sound_set_radar(bool on);
extern bool host_sound_chime();
extern void host_sound_set_chime(bool on);
extern void host_sound_preview_chime();
extern void host_sound_preview_beep();
extern bool host_sound_special();
extern void host_sound_set_special(bool on);
extern void host_sound_preview_special();
extern int  host_chime_count();
extern const char *host_chime_name(int idx);
extern int  host_chime_index();
extern void host_chime_set(int idx);
extern void host_chime_preview(int idx);
extern void host_wifi_scan_start();
extern int  host_wifi_scan_result(char names[][33], int8_t *rssi, bool *isOpen, int maxN);
extern void host_wifi_connect(const char *ssid, const char *pass);
extern void host_wifi_commit_credentials(const char *ssid, const char *pass);  // only once associated
extern void host_wifi_restore_saved();   // put the previous network back after a failed attempt
extern int  host_wifi_connect_status();
extern const char *host_wifi_failure_text();   // why the last join failed, in a few words
extern void host_wifi_connected_reboot();
extern void host_wifi_settings_hold();  // keeps the network task's own search out of the way
extern void host_factory_reset();          // wipes WiFi + all saved settings, reboots
extern bool host_wx_is_imperial();         // resolved (mode + Auto-detected location) weather units
extern int  host_wx_units_mode();          // 0=Auto 1=Metric 2=Imperial (raw saved mode)
extern void host_wx_units_set(int mode);
// Flight Tracker display range. Lives here because touch was removed: this used to be
// the on-screen zoom button in ui.cpp, which was the only way to change range and died
// with the touchscreen. host_set_range_km() persists to NVS and re-renders, exactly as
// that button's callback did.
extern float host_get_range_km();
extern void  host_set_range_km(float km);
// The Livestream app's camera URL. Saved to NVS and handed to the running app at once.
extern void host_livestream_url_get(char *out, size_t n);
extern void host_livestream_url_set(const char *url);
extern bool host_livestream_shown();
extern void host_livestream_set_shown(bool on);
// Settings > Satellites > Show app (main.cpp; NVS "satShow").
extern bool host_sats_shown();
extern void host_sats_set_shown(bool on);
// Settings > MeshCore > Show app (main.cpp; NVS "meshShow").
extern bool host_mesh_shown();
extern void host_mesh_id_get(char *out, size_t n);   // Settings > MeshCore: is a node set
extern void host_podcast_line(char *out, size_t n);   // Settings > Podcast notice: what is set
extern bool host_podcast_enabled();
extern void host_podcast_set_enabled(bool on);
extern void host_update_lines(char *state, size_t n, char *how, size_t m);   // Settings > Check for update
extern void host_update_check_now();
extern void host_mesh_set_shown(bool on);
// Settings > Apps (main.cpp): every app on or off, through one switch.
extern int  host_app_count();
extern int  host_app_slot(int i);
extern bool host_app_listed(int slot);
extern bool host_app_on(int slot);
extern bool host_app_set_on(int slot, bool on);   // false: it would leave no app on
extern bool host_alarm_on();                       // the Alarm page (2.46.0, alarm.h)
extern void host_alarm_set_on(bool on);
extern int  host_alarm_minutes();
extern void host_alarm_step(int quarters);
extern void host_info_lines(char *top, size_t n, char *bottom, size_t m);   // the Info page (main.cpp)

namespace {
    // MODE_LOCATION is a 4-item menu (current / search / recent / back); MODE_RECENT is
    // the scrollable list of recent cities you reach from that menu.
    enum Mode { MODE_MENU, MODE_DISPLAY, MODE_BRIGHT, MODE_LOCATION, MODE_RECENT, MODE_SEARCH, MODE_SOUND, MODE_VOLUME, MODE_ABOUT,
                MODE_WIFI_LIST, MODE_WIFI_PASSWORD, MODE_WIFI_STATUS, MODE_RESET_CONFIRM, MODE_UNITS, MODE_CHIME_SELECT,
                MODE_THEME_SELECT, MODE_THEME_NOTICE, MODE_DESIGN_SELECT, MODE_DESIGN_NOTICE, MODE_RANGE,
                MODE_FIRSTBOOT, MODE_FIRSTBOOT_PHONE, MODE_NO_SDCARD, MODE_STREAM_URL, MODE_LANGUAGE, MODE_STREAM, MODE_APPS, MODE_MESH, MODE_PODCAST, MODE_UPDATE, MODE_ALARM, MODE_INFO };

    // --- main settings menu ---
    // ITEM_RANGE was added when touch (and with it the on-screen zoom button) was
    // removed. Inserting mid-list shifts the numeric meaning of a theme's saved
    // "default selection", so an older theme may now open Settings on a neighbouring
    // item. Cosmetic only, and DEFAULT_SEL below still clamps anything out of range.
    // ITEM_STREAM (the Livestream app's camera URL) was inserted after Range the same way,
    // and ITEM_LANGUAGE after Theme, and ITEM_SATS (the Satellites app's switch, now ITEM_APPS) after Livestream, and ITEM_MESH after that,
    // and ITEM_PODCAST (where the podcast notice is set, which is in a browser) after MeshCore.
    // ITEM_UPDATE (2.38.0, is there a newer firmware) before About.
    // ITEM_ABOUT left the list in 2.46.1: Info in the app menu says what it said and more, and
    // two pages both meaning "about this Orb" read as the same thing twice. The page itself
    // stays, for openAboutPage() (a splash pushed from Orb Studio lands on it at boot).
    // ITEM_APPS (2.45.0, every app on or off) took the Satellites row's place in the count and
    // moved up after Display, so a theme's default selection past Display moves by at most one.
    enum { ITEM_DISPLAY = 0, ITEM_APPS, ITEM_LOCATION, ITEM_SOUND, ITEM_UNITS, ITEM_RANGE, ITEM_STREAM, ITEM_MESH, ITEM_PODCAST, ITEM_WIFI, ITEM_DESIGN, ITEM_LANGUAGE, ITEM_UPDATE, ITEM_RESET, ITEM_BACK, ITEM_COUNT };
    const char *ITEM_LABELS[ITEM_COUNT]    = { "Display", "Apps", "Location", "Sound", "Units", "Range", "Livestream", "MeshCore", "Podcast notice", "WiFi", "Theme", "Language", "Check for update", "Reset", "Back" };
    const char *ITEM_LABELS_DE[ITEM_COUNT] = { "Anzeige", "Apps", "Standort", "Ton", "Einheiten", "Reichweite", "Livestream", "MeshCore", "Podcast-Hinweis", "WLAN", "Design", "Sprache", "Update prüfen", "Zurücksetzen", "Zurück" };
    // Settings > Language: each language named in itself, so whoever cannot read the current
    // one can still find their own.
    enum { LNG_EN = 0, LNG_DE, LNG_BACK, LNG_COUNT };
    // Settings > Livestream: the URL and Back. Whether the app is on is Settings > Apps.
    enum { STR_URL = 0, STR_BACK, STR_COUNT };
    // Settings > Apps: one row per app this build carries and the theme shows, then Back.
    constexpr int APPS_ROWS_MAX = app_shell::APP_COUNT + 1;
    enum { MSH_BACK = 0, MSH_COUNT };                // Settings > MeshCore: where the node is set
    enum { PCN_SHOW = 0, PCN_BACK, PCN_COUNT };      // Settings > Podcast notice: on/off, and where it is set
    enum { UPD_CHECK = 0, UPD_BACK, UPD_COUNT };     // Settings > Check for update: ask now, and where to install
    // The Alarm page (2.46.0): on/off, the time, Back. Not a Settings item: it is its own entry
    // in the app menu (app_shell::APP_ALARM), drawn on this screen, and Back leaves to the menu.
    enum { ALM_ON = 0, ALM_TIME, ALM_BACK, ALM_COUNT };
    // The Info page (2.46.0): read-only, so Back is its only row. Its own entry in the app menu.
    enum { INF_BACK = 0, INF_COUNT };
    // A Launch Kit push's "Default selection" (was editor-preview-only; now baked
    // in) — which item the main menu opens on, both at first boot and every time
    // the app switcher hands control back to Settings. Out-of-range (a stale
    // design from before ITEM_COUNT grew, say) falls back to item 0 rather than
    // reading garbage. Runtime (per active SD theme, see theme_style.h) rather than
    // constexpr — the same identifier, used the same way, just resolved at each
    // reference instead of baked in, since ArduinoJson can't produce a compile-time
    // constant.
    #define DEFAULT_SEL ((theme_style::settings().defaultSel >= 0 && theme_style::settings().defaultSel < ITEM_COUNT) ? theme_style::settings().defaultSel : 0)

    // --- units submenu (Weather app metric/imperial, Auto by default) ---
    enum { UNIT_MODE = 0, UNIT_BACK, UNIT_COUNT };

    // --- range submenu (Flight Tracker display range; steps come from config.h) ---
    enum { RNG_VALUE = 0, RNG_BACK, RNG_COUNT };
    const int RANGE_N = (int)(sizeof(RANGE_STEPS_KM) / sizeof(RANGE_STEPS_KM[0]));

    // --- display submenu (screen timeout + brightness) ---
    // No "Theme" row here any more. It picked between the two palettes compiled into the
    // firmware (Default, Office), which was the whole of theming before Orb Studio existed
    // and is now a faint "THEME DEFAULT" at the foot of the wheel that means nothing to a
    // person whose themes come from Studio (Zion, 2026-09-14). The palettes themselves
    // stay compiled in as the fallback; only the control is gone. The main menu's Theme
    // entry, which switches between installed designs, is the real one.
    // Night from / Night until (2.43.0): a push takes the row into editing, turning moves the
    // hour, a second push puts it down. Saved on every step, like the brightness.
    enum { DSP_SCREEN = 0, DSP_AUTO, DSP_NIGHT, DSP_NFROM, DSP_NTO, DSP_BRIGHT, DSP_BACK, DSP_COUNT };
    const uint32_t IDLE_MS[] = { 0, 28800000UL, 14400000UL, 7200000UL, 3600000UL, 1800000UL, 600000UL, 120000UL };
    const char *IDLE_LABELS[] = { "Always on", "8 hours", "4 hours", "2 hours", "1 hour", "30 min", "10 min", "2 min" };
    const char *IDLE_LABELS_DE[] = { "Immer an", "8 Std.", "4 Std.", "2 Std.", "1 Std.", "30 Min.", "10 Min.", "2 Min." };
    const int IDLE_N = (int)(sizeof(IDLE_MS) / sizeof(IDLE_MS[0]));
    // Auto page: minutes left alone before the Orb moves to the next app (0 = off). The
    // values are the owner's; the labels are a table beside them, so the two cannot drift.
    const uint16_t AUTO_MIN[] = { 0, 5, 10, 15, 20, 30, 60 };
    const char *AUTO_LABELS[] = { "Off", "5 min", "10 min", "15 min", "20 min", "30 min", "60 min" };
    const char *AUTO_LABELS_DE[] = { "Aus", "5 Min.", "10 Min.", "15 Min.", "20 Min.", "30 Min.", "60 Min." };
    const int AUTO_N = (int)(sizeof(AUTO_MIN) / sizeof(AUTO_MIN[0]));
    static_assert(sizeof(AUTO_LABELS) / sizeof(AUTO_LABELS[0]) == sizeof(AUTO_MIN) / sizeof(AUTO_MIN[0]),
                  "every Auto page value needs a label");

    constexpr int WIFI_MAX = 12;   // most-scanned networks shown, strongest signal wins on duplicates

    // Main-menu "wheel": the selected item always sits at dead center (the highlight
    // bar never moves — the items scroll past it instead), and neighbors are placed
    // by angle around a virtual cylinder rather than a flat linear list. sin() bunches
    // spacing up compressed toward the top/bottom the further an item is from the
    // selection, exactly like watching a real wheel turn edge-on, and doubles as the
    // fix for too many items crowding a round screen: distance-based fade + shrink
    // means only ~3 rows either side ever have any real presence, everything past that
    // is fully transparent, regardless of how many items ITEM_COUNT grows to.
    // A Launch Kit push overrides these five per the active SD theme (theme_style.h)
    // — same identifiers, resolved at each reference now instead of baked in as a
    // single shared compile-time constant (see DEFAULT_SEL above for why).
    // Every drawing value a Settings page uses, from ONE place, because the alternative was
    // tried and it lost. Rule six in CLAUDE.md: when something must never happen, make the
    // shared path enforce it — a warning beside one call site protects one call site.
    //
    // The first pass at making setup screens theme-proof guarded the two spots where the
    // fault had been noticed, wheel_layout() and style_highlight(). It missed the wheel's
    // GEOMETRY, which is equally the theme's, and it missed the plate and the glass
    // entirely — so the network list still drew a themed background, which is what Zion
    // found next. Guarding the noticed spots is exactly the mistake rule six describes.
    //
    // So the theme is no longer reachable from a drawing site at all: everything reads
    // chrome(), and on the setup path chrome() cannot return theme data. Somebody adding a
    // setup screen later reaches for chrome() because it is what every neighbour uses, and
    // is correct without knowing why.
    struct Chrome {
        float    wheelR, wheelRx, wheelStepDeg, wheelCy, wheelFade;
        uint32_t itemColor, selColor, itemGlowColor, selGlowColor;
        int      itemOpa, selOpa, itemGlow, selGlow;
        int      hlW, hlH, hlRadius, hlOpacity;
        uint32_t hlColor;
        bool     hlShow;
        bool     themed;   // false on the setup path; see mode_is_system_chrome()
    };
    bool s_systemChromeFwd();   // defined with the flag below
    // The stock chrome on the wheel pages: the small page title at the top ("Display",
    // "Theme") and the one-line knob hint at the foot ("turn to browse, push to select").
    // Compiled grey Montserrat, so on a themed Orb they are the one thing on the page the
    // design did not dress, they land on whatever the plate has painted there, and Orb
    // Studio's settings preview shows neither. Zion, on a Steam Punk Orb: "why is it giving
    // me that notification now?" They stay on the setup path, where a stranger meets the
    // knob for the first time, and go with the theme everywhere else; the main wheel never
    // had either. Registered as they are built, shown or hidden in show_page().
    lv_obj_t *s_hints[32] = { nullptr };
    int       s_hintN = 0;
    void reg_hint(lv_obj_t *h) { if (h && s_hintN < (int)(sizeof(s_hints) / sizeof(s_hints[0]))) s_hints[s_hintN++] = h; }
    const Chrome &chrome() {
        // Fixed, and deliberately the stock values rather than a copy of any theme's.
        static const Chrome SYSTEM = {
            150.0f, 26.0f, 26.0f, 0.0f, 1.0f,
            0xC8D0DA, 0xFFFFFF, 0x000000, 0x000000,
            255, 255, 0, 0,
            300, 44, 10, 255,
            0x2A2E33,
            true,
            false,
        };
        if (s_systemChromeFwd()) return SYSTEM;
        static Chrome t;
        const theme_style::Settings &ss = theme_style::settings();
        t = Chrome{ (float)ss.wheelR, (float)ss.wheelRx, (float)ss.wheelStepDeg,
                    (float)ss.wheelCy, (float)ss.wheelFade,
                    ss.itemColor, ss.selColor, ss.itemGlowColor, ss.selGlowColor,
                    ss.itemOpa, ss.selOpa, ss.itemGlow, ss.selGlow,
                    ss.hlW, ss.hlH, ss.hlRadius, ss.hlOpacity, ss.hlColor, ss.hlShow,
                    true };
        return t;
    }
    #define WHEEL_R        (chrome().wheelR)
    #define WHEEL_RX       (chrome().wheelRx)
    #define WHEEL_STEP_DEG (chrome().wheelStepDeg)
    #define WHEEL_CY       (chrome().wheelCy)
    #define WHEEL_FADE     (chrome().wheelFade)

    // --- sound submenu ---
    enum { SND_RADAR = 0, SND_SPECIAL, SND_CHIME, SND_CHIME_SEL, SND_VOLUME, SND_BACK, SND_COUNT };

    constexpr int VOL_STEP = 10;

    // --- chime picker (Sound > Chime sound) ---
    // Only "Westminster" exists today, but the list is sized for future named chimes
    // (see audio_chime_count() / chime_westminster.h) without any UI changes needed.
    // Room for every chime the device can offer: the flash library plus one per installed
    // theme, which is theme_select::MAX_THEMES. It was 8, sized when the only source was
    // flash and only Westminster existed; the moment themes started carrying chimes, a card
    // with nine of them would have written "Back" past the end of s_chimeSelItems.
    constexpr int CHIME_UI_MAX = theme_select::MAX_THEMES + 4;

    // --- location submenu ---
    enum { LM_CURRENT = 0, LM_SEARCH, LM_RECENT, LM_BACK, LM_COUNT };
    const char *LM_LABELS[LM_COUNT] = { "Current location", "Search city", "Recent cities", "Back" };
    const char *LM_LABELS_DE[LM_COUNT] = { "Aktueller Standort", "Stadt suchen", "Letzte Städte", "Zurück" };

    // Seed the recents list once (first boot) so "Recent cities" isn't empty.
    struct City { const char *name; double lat; double lon; };
    const City SEED_CITIES[] = {
        {"Phoenix, AZ",    33.4484, -112.0740},
        {"Ithaca, NY",     42.4406,  -76.4966},
        {"Pueblo, CO",     38.2544, -104.6091},
        {"Denver, CO",     39.7400, -104.9900},
        {"Dallas, TX",     32.7831,  -96.8067},
        {"Chicago, IL",    41.8500,  -87.6500},
        {"New York, NY",   40.7100,  -74.0100},
        {"Los Angeles",    34.0522, -118.2437},
    };
    const int SEED_COUNT = (int)(sizeof(SEED_CITIES) / sizeof(SEED_CITIES[0]));

    constexpr int RECENTS_MAX = 8;

    // Search keyboard: 26 letters, a comma, '<' (backspace) and '_' (space).
    //
    // The comma is how you say WHICH Leeds. The geocoder answers "Leeds, UT" with exactly
    // one place and "Leeds UT" with none, and a bare "Leeds" puts Leeds, Utah fifth on a
    // list this screen only has room to show four of, so it could not be reached at all.
    // Lerxtwood hit that looking for his own town, forked the firmware and added this key
    // himself (2026-09-23): "Worked like a charm." The other half of his report, scrolling
    // past the first four matches, would mean rebuilding this panel; a comma costs one
    // character and answers the same question.
    //
    // Counted rather than stated. It was a hand-written 28 sitting two lines under the
    // string it counts, which is a number that goes wrong the first time somebody adds a key.
    const char KEYS[]   = "ABCDEFGHIJKLMNOPQRSTUVWXYZ,<_";
    const int  N_KEYS   = (int)(sizeof(KEYS) - 1);

    constexpr int BRI_MIN = 8, BRI_MAX = 255, BRI_STEP = 13;

    Mode s_mode  = MODE_MENU;
    int  s_sel   = DEFAULT_SEL; // main-menu selection
    int  s_bri   = 200;
    int  s_lmSel = 0;          // location-menu selection
    int  s_sndSel = 0;         // sound-menu selection
    int  s_chimeSel = 0;       // chime-picker selection (0..count-1 = a chime, count = Back)
    int  s_unitsSel = 0;       // units-menu selection
    int  s_rangeSel = 0;       // range-menu selection
    int  s_dspSel = 0;         // display-menu selection
    int  s_themeSel = 0;       // theme-picker selection (0..APP_THEME_COUNT-1 = a theme, APP_THEME_COUNT = Back)
    int  s_designSel = 0;      // design-picker selection (0..s_designCount-1 = a theme, s_designCount = Back)
    int  s_vol   = 60;         // volume working value

    // Installed Launch Kit themes (/themes/<slug>/ on the SD card), rescanned each
    // time the Design picker is entered — see refresh_designSelect().
    char s_designSlugs[theme_select::MAX_THEMES][theme_select::MAX_SLUG_LEN];
    int  s_designCount = 0;

    // recent cities
    char   s_recNames[RECENTS_MAX][40];
    double s_recLat[RECENTS_MAX], s_recLon[RECENTS_MAX];
    int    s_recCount = 0;
    int    s_recSel   = 0;     // 0..s_recCount-1 = a city, s_recCount = Back

    // WiFi setup (fully encoder-driven, styled like the rest of Settings)
    char    s_wifiNames[WIFI_MAX][33];
    int8_t  s_wifiRssi[WIFI_MAX];
    bool    s_wifiOpen[WIFI_MAX];
    int     s_wifiCount   = 0;
    int     s_wifiSel     = 0;         // list selection: 0..count-1 networks, count=Rescan, count+1=Back
    bool    s_wifiScanning = false;
    char    s_wifiSelSsid[33] = "";
    bool    s_wifiSelOpen     = false;
    bool     s_wifiConnecting  = false;
    uint32_t s_connectStartMs  = 0;    // bounds the attempt; see wifi_tick()
    // How long to let an attempt run before calling it failed. Association plus DHCP is a
    // few seconds on a healthy network; twenty is generous and, crucially, finite.
    static const uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;

    // password entry (same character-strip picker as the city search)
    char    s_pass[65]  = "";
    int     s_wkbIdx    = 0;
    // printable password charset + two trailing virtual keys: DEL and OK(connect)
    const char WKEYS[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !@#$%^&*()-_=+.,:;?/";
    const int  N_WKEYS = (int)(sizeof(WKEYS) - 1);
    const int  WK_DEL  = N_WKEYS;          // strip index for backspace
    const int  WK_OK   = N_WKEYS + 1;      // strip index for connect
    // A VISIBLE way out, and the reason it exists is worth keeping.
    //
    // This screen first got an escape as a gesture: backspace past the start of an empty
    // field, matching the city search. It worked, and it did not help. Zion walked the
    // screen the next morning, emptied the field, found nothing that looked like an exit,
    // pressed OK because OK was the only exit he could see, and ended up power cycling —
    // which is the outcome CUT-05 exists to prevent. The gesture was not just
    // undiscoverable, it was counterintuitive: it asks you to press backspace on an
    // already-empty field, which nobody has a reason to do.
    //
    // UX-004 says nothing in normal use requires reading documentation, and a way out you
    // have to be told about is documentation. So there is now an item you can scroll to.
    const int  WK_BACK = N_WKEYS + 2;      // strip index for "give up and go back"
    const int  WK_TOTAL = N_WKEYS + 3;

    // Livestream URL entry: the same page and strip as the password, with its own text.
    // It opens on the saved URL (or "http://" when there is none), because a changed port
    // or stream name is an edit at the end, and retyping the whole address by knob is not.
    char    s_url[LIVECAM_URL_MAX] = "";

    // Four, not five. At 26 px five rows spanned 280 px and pushed the title off the top
    // while the hint collided with the last row — caught by rendering it, not by reasoning
    // about it. Larger type means fewer rows, which is the same trade the character strip
    // makes: this is a scrolling list, so what is visible at once was never the whole set.
    constexpr int WIFI_VISIBLE = 4;        // rows shown at once in the scrolling network list
    constexpr int WIFI_ROW_DY  = 56;   // was 44; 26 px rows need the room

    // search state
    char   s_str[28]   = "";
    int    s_kbIdx     = 0;
    char   s_sugName[4][40];
    double s_sugLat[4], s_sugLon[4];
    int    s_sugCount  = 0;
    bool   s_pending   = false;
    int    s_countdown = 0;
    bool   s_searching = false;
    uint32_t s_searchAt = 0;   // when the running search was asked

    lv_obj_t *s_screen  = nullptr;
    lv_obj_t *s_menu    = nullptr;
    lv_obj_t *s_hl      = nullptr;
    lv_obj_t *s_items[ITEM_COUNT] = { nullptr };
    lv_obj_t *s_bright  = nullptr;
    lv_obj_t *s_barFill = nullptr;
    lv_obj_t *s_pct     = nullptr;
    lv_obj_t *s_lmPage  = nullptr;   // location menu
    lv_obj_t *s_lmHl    = nullptr;
    lv_obj_t *s_lmItems[LM_COUNT] = { nullptr };
    lv_obj_t *s_recPage = nullptr;   // recent cities scroller
    lv_obj_t *s_recName = nullptr;
    lv_obj_t *s_recCoord= nullptr;
    lv_obj_t *s_srchPage= nullptr;
    lv_obj_t *s_srchText= nullptr;
    lv_obj_t *s_strip[7]= { nullptr };
    lv_obj_t *s_sug[4]  = { nullptr };
    lv_obj_t *s_dspPage = nullptr;   // display menu (screen timeout + brightness)
    lv_obj_t *s_dspHl   = nullptr;
    lv_obj_t *s_dspItems[DSP_COUNT] = { nullptr };
    int       s_dspEdit = -1;          // DSP_NFROM / DSP_NTO while its hour is being turned, else -1
    lv_obj_t *s_sndPage = nullptr;   // sound menu
    lv_obj_t *s_sndHl   = nullptr;
    lv_obj_t *s_sndItems[SND_COUNT] = { nullptr };
    lv_obj_t *s_unitsPage = nullptr;   // units menu
    lv_obj_t *s_unitsHl   = nullptr;
    lv_obj_t *s_unitsItems[UNIT_COUNT] = { nullptr };
    lv_obj_t *s_rangePage = nullptr;   // range menu (Flight Tracker display range)
    lv_obj_t *s_rangeHl   = nullptr;
    lv_obj_t *s_rangeItems[RNG_COUNT] = { nullptr };
    lv_obj_t *s_chimeSelPage = nullptr;   // chime picker (Sound > Chime sound)
    lv_obj_t *s_chimeSelHl   = nullptr;
    lv_obj_t *s_chimeSelItems[CHIME_UI_MAX + 1] = { nullptr };   // chimes + Back
    lv_obj_t *s_themeSelPage = nullptr;   // theme picker (Display > Theme)
    lv_obj_t *s_themeSelHl   = nullptr;
    lv_obj_t *s_themeSelItems[APP_THEME_COUNT + 1] = { nullptr };   // themes + Back
    lv_obj_t *s_themeNoticePage = nullptr;   // "restarting..." heads-up, shown right before the reboot
    lv_obj_t *s_noticeMsg = nullptr;         // its text: theme, or language
    lv_obj_t *s_strPage   = nullptr;         // Settings > Livestream
    lv_obj_t *s_strHl     = nullptr;
    lv_obj_t *s_strItems[STR_COUNT] = { nullptr };
    int       s_strSel    = 0;
    lv_obj_t *s_satPage   = nullptr;         // Settings > Apps (was Settings > Satellites)
    lv_obj_t *s_satHl     = nullptr;
    lv_obj_t *s_satItems[APPS_ROWS_MAX] = { nullptr };
    lv_obj_t *s_satNote   = nullptr;         // "at least one app stays on"
    int       s_satSel    = 0;
    int       s_appSlots[APPS_ROWS_MAX];
    int       s_appRows   = 0;               // apps listed; Back is row s_appRows
    lv_obj_t *s_mshPage   = nullptr;         // Settings > MeshCore
    lv_obj_t *s_mshHl     = nullptr;
    lv_obj_t *s_mshItems[MSH_COUNT] = { nullptr };
    lv_obj_t *s_mshState  = nullptr;         // "Knoten eingetragen" / "Noch kein Knoten"
    lv_obj_t *s_mshHow    = nullptr;         // where it is set
    int       s_mshSel    = 0;
    lv_obj_t *s_pcnPage   = nullptr;         // Settings > Podcast notice
    lv_obj_t *s_pcnHl     = nullptr;
    lv_obj_t *s_pcnItems[PCN_COUNT] = { nullptr };
    lv_obj_t *s_pcnState  = nullptr;         // "Eingetragen: Apfelfunk"
    lv_obj_t *s_pcnHow    = nullptr;         // how to set it
    int       s_pcnSel    = 0;
    lv_obj_t *s_updPage   = nullptr;         // Settings > Check for update
    lv_obj_t *s_updHl     = nullptr;
    lv_obj_t *s_updItems[UPD_COUNT] = { nullptr };
    lv_obj_t *s_updState  = nullptr;         // "Neu: 2.38.0  (hier 2.37.2)"
    lv_obj_t *s_updHow    = nullptr;         // where and how to install
    int       s_updSel    = 0;
    lv_obj_t *s_almPage   = nullptr;         // the Alarm page (its own entry in the app menu)
    lv_obj_t *s_almHl     = nullptr;
    lv_obj_t *s_almItems[ALM_COUNT] = { nullptr };
    int       s_almSel    = 0;
    bool      s_almEdit   = false;           // the time is being turned
    lv_obj_t *s_infPage   = nullptr;         // the Info page (its own entry in the app menu)
    lv_obj_t *s_infHl     = nullptr;
    lv_obj_t *s_infItems[INF_COUNT] = { nullptr };
    lv_obj_t *s_infTop    = nullptr;         // firmware and IP, large
    lv_obj_t *s_infBottom = nullptr;         // theorb.local, WiFi, theme
    lv_obj_t *s_infCred   = nullptr;         // the data credits (were on About)
    lv_obj_t *s_langPage  = nullptr;         // Settings > Language
    lv_obj_t *s_langHl    = nullptr;
    lv_obj_t *s_langItems[LNG_COUNT] = { nullptr };
    int       s_langSel   = 0;
    lv_obj_t *s_designPage = nullptr;   // design picker (top-level Design item)
    lv_obj_t *s_designHl   = nullptr;
    lv_obj_t *s_designItems[theme_select::MAX_THEMES + 1] = { nullptr };   // installed themes + Back
    lv_obj_t *s_designNoticePage = nullptr;   // "restarting..." heads-up, shown right before the reboot
    lv_obj_t *s_volPage = nullptr;   // volume adjuster
    lv_obj_t *s_volFill = nullptr;
    lv_obj_t *s_volPct  = nullptr;
    lv_obj_t *s_plateImg = nullptr;    // themed background, built on enter / freed on exit
    lv_obj_t *s_ovImg    = nullptr;    // themed CRT+glass, same lifecycle
    lv_obj_t *s_aboutPage = nullptr;   // About: the boot splash, push to return
    // The version, address and credit lines used to be three labels built here at hardcoded
    // offsets. They are theme data now (splash_style.json) and are drawn by splash_lines,
    // which the boot splash also uses, so the two places that show this picture cannot
    // drift apart again.
    char      s_netInfo[112] = "";     // last line handed to setNetInfo(), replayed on page open
    char      s_homeCoords[48] = "";   // last value handed to setHomeCoords(), same contract
    lv_obj_t *s_lmCoords = nullptr;    // the readout under the Location page's title
    lv_obj_t *s_lmCity   = nullptr;    // the place's NAME, above those coordinates
    lv_obj_t *s_aboutImg  = nullptr;   // decoded fresh each time (see refresh_about()) — cheap, avoids relying on splash_art's shared decode buffer staying valid
    // --- first-boot WiFi choice (UX-019 as amended 2026-08-30, UX-022) ---
    //
    // The one screen on the device that offers a choice the owner did not arrive wanting to
    // make. UX-005 forbids that everywhere else and the amendment carves out this screen
    // only: the first minute with a new object is the one moment where somebody who cannot
    // find their way has no fallback and no reason to persist. The on-device path is
    // pre-selected, so the default is still a single press.
    enum { FB_ONDEVICE = 0, FB_PHONE, FB_COUNT };
    const char *FB_LABELS[FB_COUNT] = { "Choose a network here", "Use my phone instead" };
    const char *FB_LABELS_DE[FB_COUNT] = { "Netzwerk hier wählen", "Lieber mein Handy" };
    // Pick the row text for the language the Orb booted in. The arrays are filled before
    // setup() reads the language, so they cannot call tr() themselves.
    inline const char *L(const char *const *en, const char *const *de, int i) { return lang::de() ? de[i] : en[i]; }
    lv_obj_t *s_fbPage  = nullptr;
    lv_obj_t *s_fbHl    = nullptr;
    lv_obj_t *s_fbItems[FB_COUNT] = { nullptr, nullptr };
    // Fixed rows. Type is large across this whole path because of UX-058: large text mode
    // is the accessibility answer, and it lives in Settings — which needs a working device,
    // which needs this path. So these screens are the one place that cannot lean on the
    // accessibility feature and must be legible to everybody by default. Same circular
    // dependency as the theme, one layer up.
    const int FB_ROW1_Y = -40;
    const int FB_ROW2_Y =  48;
    int       s_fbSel   = FB_ONDEVICE;
    // Set when boot wanted the WiFi choice but the card notice had to come first.
    bool      s_pendingWifiSetup = false;
    lv_obj_t *s_fbPhonePage = nullptr;

    // --- no readable SD card (UX-024) ---
    //
    // Dismissible with a press, deliberately. UX-024 asks the Orb to SAY it needs a card,
    // in words rather than an error code; it does not ask it to refuse to run, and UX-041
    // says a screen the owner cannot turn away from is its own fault. The device does in
    // fact still work without a card — it falls back to the flash-baked artwork — so
    // trapping somebody on this notice would break a working Orb to report a degraded one.
    // Said once, unmissably, at the only moment it is actionable.
    lv_obj_t *s_noSdPage = nullptr;

    // Is the page currently on screen part of the path from "no network" to "network"?
    // Those screens are SYSTEM CHROME: fixed white on black, the compiled font, no theme
    // lookups at all. Everything else in Settings stays themed as before.
    //
    // Three reasons, and the third is the one that decides it.
    //
    // A theme can wreck the layout, which is the obvious one. Themes live on the SD card,
    // and this path is reachable when there is no readable card at all — the no-card notice
    // most of all — so styling it from theme data is a recovery screen depending on a file
    // whose absence is the thing being recovered from. And there is no way out: a theme that
    // renders these screens illegibly can only be changed from Settings, which needs a
    // working device, which needs setup. A bad theme would strand a stranger with no path
    // back and nothing on screen to explain why.
    //
    // The network list and the character strip are reachable from Settings on a working
    // device too, so they are unthemed there as well. That is deliberate rather than a side
    // effect: they are recovery surfaces and it is honest for them to look like it.
    //
    // The splash is NOT in this set even though it precedes setup. It is decorative and
    // transient, and a splash that renders badly still lets you reach everything below.
    bool s_systemChrome = false;
    bool s_systemChromeFwd() { return s_systemChrome; }
    bool mode_is_system_chrome(Mode m) {
        return m == MODE_NO_SDCARD  || m == MODE_FIRSTBOOT      || m == MODE_FIRSTBOOT_PHONE
            || m == MODE_WIFI_LIST  || m == MODE_WIFI_PASSWORD  || m == MODE_WIFI_STATUS;
    }

    // Pages that paint their OWN full-screen picture, so the Settings plate and glass must
    // not sit over them.
    //
    // Deliberately a wider set than mode_is_system_chrome(), and asked as its own question
    // rather than folded into that one. System chrome means "this is the setup path, so the
    // wheel's VALUES go stock too", because a theme must never be able to render the screen
    // somebody fixes their WiFi on illegible. About is not a setup screen - it is the boot
    // splash, opened from Settings - and it wants none of those value swaps. It just owns
    // every pixel while it is up. Conflating the two is what left the Settings glass
    // composited over the splash: settings_overlay.png is move_foreground()'d, so Aviator's
    // "SETTINGS" wordmark and winged badge sat on top of the ORB logo.
    bool mode_paints_its_own_screen(Mode m) {
        return m == MODE_ABOUT || m == MODE_STREAM_URL || mode_is_system_chrome(m);
    }

    lv_obj_t *s_resetPage = nullptr;   // Reset: warning + confirm, push to wipe, turn to cancel

    // WiFi setup pages (encoder-driven, same look as the rest of Settings)
    lv_obj_t *s_wifiListPage  = nullptr;    // scrolling network list
    lv_obj_t *s_wifiHl        = nullptr;    // highlight bar
    lv_obj_t *s_wifiRows[WIFI_VISIBLE] = { nullptr };
    lv_obj_t *s_wifiListHint  = nullptr;
    bool      s_firstBootPrompt = false;    // set by openWifiSetupPrompt(); swaps the WiFi list's hint text
    lv_obj_t *s_wifiPassPage  = nullptr;    // password: text line + character strip
    lv_obj_t *s_wifiPassTitle = nullptr;
    lv_obj_t *s_passText      = nullptr;
    lv_obj_t *s_wkStrip[7]    = { nullptr };
    lv_obj_t *s_wifiPassHint  = nullptr;
    lv_obj_t *s_wifiStatusPage= nullptr;
    lv_obj_t *s_wifiStatusLbl = nullptr;
    lv_obj_t *s_wifiStatusHint= nullptr;

    // Runtime-set from app_theme::palette() at init() — Office swaps every one of these
    // (see settingsview::init()) the same way ui.cpp's UI_* variables do.
    lv_color_t C_WHITE = LV_COLOR_MAKE(0xFF, 0xFF, 0xFF);   // primary text (selected row)
    lv_color_t C_GREY  = LV_COLOR_MAKE(0x6A, 0x70, 0x78);   // secondary text (unselected rows)
    lv_color_t C_DIM   = LV_COLOR_MAKE(0x9A, 0xA0, 0xA6);   // hints
    lv_color_t C_ACCENT= LV_COLOR_MAKE(0x4F, 0xC3, 0xF7);   // slider fill / links
    lv_color_t C_BG    = lv_color_black();                  // screen background
    lv_color_t C_HL    = lv_color_hex(0x232A36);            // selected-row pill fill
    lv_color_t C_TRACK = lv_color_hex(0x2A2E33);            // slider track

    // Every one of the 7 highlight pills (main menu + the 6 sub-lists below)
    // calls this right after lv_obj_create(), so a Launch Kit push's highlight
    // style is identical everywhere instead of only the top-level list —
    // matching wheel_layout()'s own already-shared color/shape.
    void style_highlight(lv_obj_t *hl) {
        lv_obj_remove_style_all(hl);
        // One path. chrome() has already decided whether this page may see the theme.
        const Chrome &c = chrome();
        lv_obj_set_size(hl, c.hlW, c.hlH);
        lv_obj_set_style_radius(hl, c.hlRadius, 0);
        lv_obj_set_style_bg_color(hl, lv_color_hex(c.hlColor), 0);
        lv_obj_set_style_bg_opa(hl, c.hlShow ? (lv_opa_t)c.hlOpacity : LV_OPA_TRANSP, 0);
    }

    // Shared by every fixed-item menu in Settings (main menu, Display, Sound, Location)
    // so they all roll the same way and one tuning change (WHEEL_R etc.) moves them all
    // together. The selected item sits at a fixed vertical spot (screen center plus
    // WHEEL_CY, 0 by default); hl (if given) sits fixed there too — nothing slides,
    // the wheel scrolls past a stationary highlight/gate.
    // Cut a row's text to fit maxW in its face, ending in "...", from the full text the
    // label was last given. The full text lives on the label's user data: set by a
    // refresh_*() through lv_label_set_text, and recognised here because anything the
    // label shows that is not "the remembered text, or a cut of it" is a new text.
    bool is_cut_of(const char *shown, const char *full) {
        const size_t n = strlen(shown);
        if (n < 3 || strcmp(shown + n - 3, "...") != 0) return false;
        return strncmp(shown, full, n - 3) == 0;
    }
    void fit_label(lv_obj_t *lbl, const lv_font_t *font, float maxW) {
        const char *shown = lv_label_get_text(lbl);
        char *full = (char *)lv_obj_get_user_data(lbl);
        if (!full || (strcmp(shown, full) != 0 && !is_cut_of(shown, full))) {
            free(full);
            full = strdup(shown);
            lv_obj_set_user_data(lbl, full);
        }
        if (!full) return;
        lv_point_t sz;
        lv_txt_get_size(&sz, full, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if ((float)sz.x <= maxW) { if (strcmp(shown, full) != 0) lv_label_set_text(lbl, full); return; }
        // Same rule as settings_text::draw_item: drop letters from the end until the rest
        // plus "..." fits, and never end on a space.
        char buf[64];
        size_t keep = strlen(full);
        if (keep > sizeof(buf) - 4) keep = sizeof(buf) - 4;
        for (;;) {
            memcpy(buf, full, keep);
            buf[keep] = '.'; buf[keep + 1] = '.'; buf[keep + 2] = '.'; buf[keep + 3] = '\0';
            lv_txt_get_size(&sz, buf, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if ((float)sz.x <= maxW || keep <= 1) break;
            --keep;
            while (keep > 1 && full[keep - 1] == ' ') --keep;
        }
        if (strcmp(shown, buf) != 0) lv_label_set_text(lbl, buf);
    }

    void wheel_layout(lv_obj_t **items, int count, int sel, lv_obj_t *hl) {
#if CUSTOM_HAS_SETTINGS
        // A Launch Kit push draws every item itself, on the shared glow-capable
        // canvas (settings_text.cpp) — LVGL labels have no glow, the same reason
        // the app-switcher menu overlay isn't plain labels either. One frame
        // per call (this fires once per knob turn, cheap): clear, then redraw
        // every item this list currently has. The label objects still exist and
        // still get positioned below (harmless, just invisible) so nothing else
        // that reads their geometry breaks.
        settings_text::begin_frame();
#endif
        for (int i = 0; i < count; ++i) {
            const int d = i - sel;
            const float angleDeg = fabsf((float)d) * WHEEL_STEP_DEG;
            // Past a quarter turn there is no more dial to put anything on.
            //
            // This angle used to be CLAMPED to 90 rather than cut off, which is what made a
            // long list pile up: at 22 degrees a step, everything five or more rows from the
            // selection got exactly 90, sin(90) is 1 for all of them, and they landed on the
            // same pixel at the top of the wheel drawn over one another. On the ten-row main
            // list, scrolling to the bottom stacked five labels in one place.
            //
            // They were supposed to be invisible by then, and on paper they are: cos(90) is
            // 0, so the falloff below is 0. In floating point cosf(M_PI/2) is about -4.4e-8,
            // a tiny NEGATIVE number, and powf(negative, fractional) is NaN. Any Fade that
            // is not a whole or half number makes that exponent fractional, and the NaN cast
            // to lv_opa_t is whatever the conversion happens to produce. So the row that
            // should have been invisible was drawn, at an opacity nobody chose.
            //
            // Cut off rather than clamped, and the falloff floored at 0 so no value of Fade
            // can produce a NaN.
            const bool offDial = angleDeg >= 90.0f;
            const float angleRad = fminf(angleDeg, 90.0f) * (float)M_PI / 180.0f;
            const float sy = WHEEL_CY + (d < 0 ? -1.0f : 1.0f) * WHEEL_R * sinf(angleRad);
            const float sx = WHEEL_RX * (1.0f - cosf(angleRad));
            lv_obj_align(items[i], LV_ALIGN_CENTER, (lv_coord_t)lroundf(sx), (lv_coord_t)lroundf(sy));
            // HOW WIDE THIS ROW MAY BE. The screen is round, so a row's room depends on its
            // height: the chord of the 233 px circle at sy, less the sideways lean sx the
            // wheel gives it, less a margin for the bezel and the black frame round the
            // glass. A row that does not fit is cut with "..." (the themed painter and the
            // plain label both do this below), never wrapped, because a wheel row is one
            // line and a second would land on its neighbour. This is the rule the WiFi
            // list has had since it was built, applied to every wheel; until now the other
            // pages simply drew off the glass, which a big themed face made easy to do.
            constexpr float ROW_MARGIN = 26.0f;
            const float chord = 2.0f * sqrtf(fmaxf(0.0f, 233.0f * 233.0f - sy * sy));
            const float rowMaxW = fmaxf(80.0f, chord - 2.0f * fabsf(sx) - 2.0f * ROW_MARGIN);
            // The plain-label path (stock look, or a theme without glow): a fixed ONE-LINE
            // box and LVGL's end-dot long mode. The themed painter below takes the same
            // width instead.
            //
            // The face is set BEFORE the box, and the box gets an explicit height. Dot mode
            // measures the text against the label's current box, and a content-sized label
            // keeps the height of whatever it last laid out: the width was being set with
            // the previous face still on the label, then the theme's larger face applied,
            // and the first line no longer fit a box one small line tall, so the whole row
            // became "...". That is the "three dots for each theme" Zion saw in the Theme
            // picker, and it came and went with whichever face the label held before.
            const int ad = abs(d);
            const lv_font_t *font;
            if      (ad == 0) font = &font_de_20;
            else if (ad == 1) font = &font_de_16;
            else              font = &font_de_14;
            const Chrome &ch = chrome();
            const lv_font_t *labelFont = font;
#if CUSTOM_HAS_SETTINGS
            if (ch.themed) labelFont = (i == sel) ? theme_font::settings_sel() : theme_font::settings_item();
#endif
            lv_obj_set_style_text_font(items[i], labelFont, 0);
            lv_obj_set_size(items[i], (lv_coord_t)lroundf(rowMaxW), lv_font_get_line_height(labelFont));
            lv_obj_set_style_text_align(items[i], LV_TEXT_ALIGN_CENTER, 0);
            // The cut is done HERE, by measuring, not by LVGL's dot mode. Dot mode edits the
            // label's own text against the box it happens to have at that moment, and on
            // the first show of a page (stale box, face just swapped) it cut every row down
            // to "..." until the next turn re-laid the wheel (CanadianAvenger, 2.16.17).
            // The full text is kept on the label's user data, so a re-layout after a cut
            // measures the whole row again and a wider spot gets its letters back.
            lv_label_set_long_mode(items[i], LV_LABEL_LONG_CLIP);
            fit_label(items[i], labelFont, rowMaxW);
            lv_obj_align(items[i], LV_ALIGN_CENTER, (lv_coord_t)lroundf(sx), (lv_coord_t)lroundf(sy));

            // Continuous falloff off the same angle used for position — cos(angle)
            // raised to 2*WHEEL_FADE — rather than a fixed per-row table, so Fade
            // is a real dial (Launch Kit's Wheel shape > Fade) instead of 4 baked
            // numbers. Font stepping stays a fixed 3-step table: it's cosmetic,
            // stock-look-only (a Launch Kit push draws one uniform size — see
            // settings_text::draw_item below), and unrelated to the fade itself.
            const float fall = fmaxf(0.0f, cosf(angleRad));
            const lv_opa_t opa = offDial ? 0
                               : (lv_opa_t)lroundf(255.0f * powf(fall, 2.0f * WHEEL_FADE));
            if (!ch.themed) {
                // Setup path. Stock sizing and fixed colours, so no theme can hide the words
                // somebody needs to read in order to leave this screen — and this is the one
                // screen they cannot leave in order to go and change the theme.
                lv_obj_set_style_text_opa(items[i], opa, 0);
                lv_obj_set_style_text_color(items[i], i == sel ? C_WHITE : C_GREY, 0);
                continue;
            }
#if CUSTOM_HAS_SETTINGS
          // The theme's own opacity for this row, MULTIPLIED into the wheel's distance fade
          // rather than replacing it. The fade is what makes the wheel read as a wheel; a
          // theme asking for faint text is asking for faint text at every position on it.
          const lv_opa_t rowOpa = (lv_opa_t)((int)opa *
              ((i == sel) ? ch.selOpa : ch.itemOpa) / 255);
          if (settings_text::available()) {
            lv_obj_set_style_text_opa(items[i], LV_OPA_TRANSP, 0);   // the native label draws nothing; the canvas draws the real glyphs below
            // Positioned above like every other row, so anything reading these objects'
            // geometry still finds them where it expects; simply not drawn.
            if (offDial) continue;
            settings_text::draw_item(lv_label_get_text(items[i]), 233.0f + sx, 233.0f + sy,
                                     lv_color_hex(i == sel ? ch.selColor : ch.itemColor), rowOpa,
                                     i == sel ? ch.selGlow : ch.itemGlow,
                                     lv_color_hex(i == sel ? ch.selGlowColor : ch.itemGlowColor),
                                     i == sel ? theme_font::settings_sel() : theme_font::settings_item(),
                                     rowMaxW);
          } else {
            // No canvas (either it could not be allocated, or the theme asks for no glow
            // so we deliberately skipped it). Draw with plain labels, but still using the
            // THEME's font and colours: the canvas only ever added glow on top of those,
            // and falling back to the stock font stepping made a themed device suddenly
            // render Settings in the wrong size and weight. The face itself went on above,
            // before the box was sized.
            lv_obj_set_style_text_opa(items[i], rowOpa, 0);
            lv_obj_set_style_text_color(items[i],
                lv_color_hex(i == sel ? ch.selColor : ch.itemColor), 0);
            (void)font;   // stock 3-step sizing is not used when a theme is active
          }
#else
            lv_obj_set_style_text_opa(items[i], opa, 0);
            lv_obj_set_style_text_color(items[i], i == sel ? C_WHITE : C_GREY, 0);
#endif
        }
        if (hl) lv_obj_align(hl, LV_ALIGN_CENTER, 0, (lv_coord_t)lroundf(WHEEL_CY));
    }

    void refresh_menu() { wheel_layout(s_items, ITEM_COUNT, s_sel, s_hl); }

    int idle_index() {   // which IDLE_MS entry the current timeout matches (default 1 hour)
        const uint32_t cur = host_get_idle_ms();
        for (int i = 0; i < IDLE_N; ++i) if (IDLE_MS[i] == cur) return i;
        return 4;   // 1 hour
    }

    int auto_index() {   // which AUTO_MIN entry is set; an unknown stored value reads as Off
        const int cur = host_get_auto_page_min();
        for (int i = 0; i < AUTO_N; ++i) if (AUTO_MIN[i] == cur) return i;
        return 0;
    }

    void refresh_display() {
        char b[40];
        snprintf(b, sizeof(b), tr("Screen   %s", "Bildschirm   %s"), L(IDLE_LABELS, IDLE_LABELS_DE, idle_index()));
        lv_label_set_text(s_dspItems[DSP_SCREEN], b);
        snprintf(b, sizeof(b), tr("Auto page   %s", "Auto-Seite   %s"), L(AUTO_LABELS, AUTO_LABELS_DE, auto_index()));
        lv_label_set_text(s_dspItems[DSP_AUTO], b);
        {
            const int m = host_get_night_mode() % 3;
            char v[12];
            if (m == 1) snprintf(v, sizeof(v), "%02d-%02d", host_get_night_from(), host_get_night_to());
            else        snprintf(v, sizeof(v), "%s", m == 0 ? tr("OFF", "AUS") : tr("ON", "AN"));
            snprintf(b, sizeof(b), tr("Night mode   %s", "Nachtmodus   %s"), v);
            lv_label_set_text(s_dspItems[DSP_NIGHT], b);
        }
        for (int k = 0; k < 2; ++k) {
            const int row = k == 0 ? DSP_NFROM : DSP_NTO;
            const int hr = k == 0 ? host_get_night_from() : host_get_night_to();
            const char *name = k == 0 ? tr("Night from", "Nacht ab") : tr("Night until", "Nacht bis");
            if (s_dspEdit == row) snprintf(b, sizeof(b), "%s   < %02d:00 >", name, hr);
            else                  snprintf(b, sizeof(b), "%s   %02d:00", name, hr);
            lv_label_set_text(s_dspItems[row], b);
        }
        lv_label_set_text(s_dspItems[DSP_BRIGHT], tr("Brightness", "Helligkeit"));
        lv_label_set_text(s_dspItems[DSP_BACK], tr("Back", "Zurück"));
        wheel_layout(s_dspItems, DSP_COUNT, s_dspSel, s_dspHl);
    }

    void refresh_bright() {
        int pct = (int)lroundf((s_bri - BRI_MIN) * 100.0f / (BRI_MAX - BRI_MIN));
        lv_obj_set_width(s_barFill, (lv_coord_t)(4 + pct * (236 - 4) / 100));
        char buf[8];
        snprintf(buf, sizeof(buf), "%d%%", pct);
        lv_label_set_text(s_pct, buf);
    }

    void refresh_sound() {
        char b[40];
        snprintf(b, sizeof(b), tr("Radar sounds   %s", "Radartöne   %s"), host_sound_radar() ? tr("ON", "AN") : tr("OFF", "AUS"));
        lv_label_set_text(s_sndItems[SND_RADAR], b);
        snprintf(b, sizeof(b), tr("Special alert   %s", "Sonderalarm   %s"), host_sound_special() ? tr("ON", "AN") : tr("OFF", "AUS"));
        lv_label_set_text(s_sndItems[SND_SPECIAL], b);
        snprintf(b, sizeof(b), tr("Clock chime   %s", "Stundenschlag   %s"), host_sound_chime() ? tr("ON", "AN") : tr("OFF", "AUS"));
        lv_label_set_text(s_sndItems[SND_CHIME], b);
        snprintf(b, sizeof(b), tr("Audio: %s", "Klang: %s"), host_chime_name(host_chime_index()));
        lv_label_set_text(s_sndItems[SND_CHIME_SEL], b);
        snprintf(b, sizeof(b), tr("Volume   %d%%", "Lautstärke   %d%%"), host_get_volume());
        lv_label_set_text(s_sndItems[SND_VOLUME], b);
        lv_label_set_text(s_sndItems[SND_BACK], tr("Back", "Zurück"));
        wheel_layout(s_sndItems, SND_COUNT, s_sndSel, s_sndHl);
    }

    // Chime picker: turning previews each chime live (host_chime_preview), pressing
    // confirms it (host_chime_set) and returns to Sound. Sized for CHIME_UI_MAX chimes
    // though only one ("Westminster") exists today.
    // Clamped HERE as well as sized above, because this count feeds the wheel's navigation
    // and the array index that writes "Back". Two guards for one array, and the cheaper one
    // is the one that cannot be defeated by a card holding more themes than anybody expected.
    int chime_shown() {
        const int n = host_chime_count();
        return n > CHIME_UI_MAX ? CHIME_UI_MAX : n;
    }
    int chime_item_count() { return chime_shown() + 1; }   // chimes + Back

    void refresh_chimeSelect() {
        const int n = chime_shown();
        for (int i = 0; i < n; ++i)
            lv_label_set_text(s_chimeSelItems[i], host_chime_name(i));
        lv_label_set_text(s_chimeSelItems[n], tr("Back", "Zurück"));
        wheel_layout(s_chimeSelItems, chime_item_count(), s_chimeSel, s_chimeSelHl);
    }

    // Theme picker: turning browses Default/Office, pressing shows the restart notice
    // and applies it (settingsview::onPress). Sized for APP_THEME_COUNT themes.
    void refresh_themeSelect() {
        for (int i = 0; i < APP_THEME_COUNT; ++i)
            lv_label_set_text(s_themeSelItems[i], app_theme::name(i));
        lv_label_set_text(s_themeSelItems[APP_THEME_COUNT], tr("Back", "Zurück"));
        wheel_layout(s_themeSelItems, APP_THEME_COUNT + 1, s_themeSel, s_themeSelHl);
    }

    int design_item_count() { return s_designCount + 1; }   // installed themes + Back

    // Design picker (top-level "Design" item): turning browses whichever Launch Kit
    // themes are actually installed on the SD card, pressing shows the restart
    // notice and applies it (settingsview::onPress) — same shape as the Theme
    // (Default/Office) picker above, just backed by theme_select's dynamic slug
    // list instead of a fixed 2-entry enum. Rescans the card every time this page
    // is entered (see show_page's MODE_DESIGN_SELECT dispatch) rather than once at
    // boot, so a card swapped since boot (or a fresh export copied over) shows up
    // without a full reboot just to see it.
    void refresh_designSelect() {
        s_designCount = theme_select::listInstalled(s_designSlugs);
        if (s_designCount > theme_select::MAX_THEMES) s_designCount = theme_select::MAX_THEMES;
        // Show each theme's display name, never its folder slug. The theme shown as
        // "Modern" lives in a folder called `the-office` (its former name), and putting
        // the slug on screen made the two look like different themes.
        //
        // UNLESS two of them say the same thing, which happens more than it should: Studio
        // gives a new theme a new folder, so saving a design twice under one name leaves two
        // folders on the card, both calling themselves Aviator. Two identical rows and no
        // way to tell which is which is worse than showing a folder name, so a name that
        // collides earns its slug in brackets and a name that does not is left alone.
        for (int i = 0; i < s_designCount; ++i) {
            char label[32];
            theme_style::labelFor(s_designSlugs[i], label, sizeof(label));
            bool clash = false;
            for (int j = 0; j < s_designCount && !clash; ++j) {
                if (j == i) continue;
                char other[32];
                theme_style::labelFor(s_designSlugs[j], other, sizeof(other));
                clash = strcmp(label, other) == 0;
            }
            if (clash) {
                char shown[64];
                snprintf(shown, sizeof(shown), "%.20s (%.16s)", label, s_designSlugs[i]);
                lv_label_set_text(s_designItems[i], shown);
            } else {
                lv_label_set_text(s_designItems[i], label);
            }
        }
        lv_label_set_text(s_designItems[s_designCount], tr("Back", "Zurück"));
        for (int i = s_designCount + 1; i < theme_select::MAX_THEMES + 1; ++i) lv_label_set_text(s_designItems[i], "");
        if (s_designSel > s_designCount) s_designSel = s_designCount;
        wheel_layout(s_designItems, design_item_count(), s_designSel, s_designHl);
    }

    void refresh_stream_menu() {
        lv_label_set_text(s_strItems[STR_URL], tr("Stream URL", "Stream-URL"));
        lv_label_set_text(s_strItems[STR_BACK], tr("Back", "Zurück"));
        wheel_layout(s_strItems, STR_COUNT, s_strSel, s_strHl);
    }

    void refresh_apps_menu() {
        s_appRows = 0;
        for (int i = 0; i < host_app_count() && s_appRows < APPS_ROWS_MAX - 1; ++i) {
            const int slot = host_app_slot(i);
            if (host_app_listed(slot)) s_appSlots[s_appRows++] = slot;
        }
        char b[48];
        for (int r = 0; r < s_appRows; ++r) {
            snprintf(b, sizeof(b), "%s   %s", app_shell::nameAt(s_appSlots[r]),
                     host_app_on(s_appSlots[r]) ? tr("ON", "AN") : tr("OFF", "AUS"));
            lv_label_set_text(s_satItems[r], b);
        }
        lv_label_set_text(s_satItems[s_appRows], tr("Back", "Zurück"));
        for (int r = s_appRows + 1; r < APPS_ROWS_MAX; ++r) lv_label_set_text(s_satItems[r], "");
        if (s_satSel > s_appRows) s_satSel = s_appRows;
        lv_obj_set_style_text_color(s_satNote, lv_color_hex(chrome().itemColor), 0);
        wheel_layout(s_satItems, s_appRows + 1, s_satSel, s_satHl);
    }

    void refresh_mesh_menu() {
        char id[80]; host_mesh_id_get(id, sizeof(id));
        lv_label_set_text(s_mshState, id[0] ? tr("Node set", "Knoten eingetragen") : tr("No node set yet", "Noch kein Knoten eingetragen"));
        // The theme's own colour, as on the podcast page: these are the page, not stock hints.
        const lv_color_t c = lv_color_hex(chrome().itemColor);
        lv_obj_set_style_text_color(s_mshState, c, 0);
        lv_obj_set_style_text_color(s_mshHow, c, 0);
        lv_label_set_text(s_mshItems[MSH_BACK], tr("Back", "Zurück"));
        wheel_layout(s_mshItems, MSH_COUNT, s_mshSel, s_mshHl);
    }

    void refresh_podcast_menu() {
        char b[96];
        host_podcast_line(b, sizeof(b));
        lv_label_set_text(s_pcnState, b);
        // In the theme's own item colour: on this page the text is the content, so it is not
        // one of the stock hints a theme hides (s_hints), and it should look like the page.
        const lv_color_t c = lv_color_hex(chrome().itemColor);
        lv_obj_set_style_text_color(s_pcnState, c, 0);
        lv_obj_set_style_text_color(s_pcnHow, c, 0);
        snprintf(b, sizeof(b), tr("Notice   %s", "Hinweis   %s"),
                 host_podcast_enabled() ? tr("ON", "AN") : tr("OFF", "AUS"));
        lv_label_set_text(s_pcnItems[PCN_SHOW], b);
        lv_label_set_text(s_pcnItems[PCN_BACK], tr("Back", "Zurück"));
        wheel_layout(s_pcnItems, PCN_COUNT, s_pcnSel, s_pcnHl);
    }

    void refresh_update_menu() {
        char st[64], how[160];
        host_update_lines(st, sizeof(st), how, sizeof(how));
        // Only when it changed: the page refreshes itself while a check runs (wifi_tick).
        if (strcmp(lv_label_get_text(s_updState), st)) lv_label_set_text(s_updState, st);
        if (strcmp(lv_label_get_text(s_updHow), how))   lv_label_set_text(s_updHow, how);
        const lv_color_t c = lv_color_hex(chrome().itemColor);   // the page's content, as on the podcast page
        lv_obj_set_style_text_color(s_updState, c, 0);
        lv_obj_set_style_text_color(s_updHow, c, 0);
        lv_label_set_text(s_updItems[UPD_CHECK], tr("Check now", "Jetzt prüfen"));
        lv_label_set_text(s_updItems[UPD_BACK], tr("Back", "Zurück"));
        wheel_layout(s_updItems, UPD_COUNT, s_updSel, s_updHl);
    }

    // The Alarm page. Pressing Time turns the knob into the time, a quarter hour a detent,
    // the way the night hours are set on the Display page; pressing again leaves it.
    void refresh_alarm_menu() {
        char b[48];
        snprintf(b, sizeof(b), tr("Alarm   %s", "Wecker   %s"), host_alarm_on() ? tr("ON", "AN") : tr("OFF", "AUS"));
        lv_label_set_text(s_almItems[ALM_ON], b);
        const int m = host_alarm_minutes();
        if (s_almEdit) snprintf(b, sizeof(b), tr("Time   < %02d:%02d >", "Weckzeit   < %02d:%02d >"), m / 60, m % 60);
        else           snprintf(b, sizeof(b), tr("Time   %02d:%02d", "Weckzeit   %02d:%02d"), m / 60, m % 60);
        lv_label_set_text(s_almItems[ALM_TIME], b);
        lv_label_set_text(s_almItems[ALM_BACK], tr("Back", "Zurück"));
        wheel_layout(s_almItems, ALM_COUNT, s_almSel, s_almHl);
    }

    void refresh_info() {
        char top[96], bottom[160];
        host_info_lines(top, sizeof(top), bottom, sizeof(bottom));
        // Only when it changed: this runs every 300 ms while the page is open.
        if (strcmp(lv_label_get_text(s_infTop), top))       lv_label_set_text(s_infTop, top);
        if (strcmp(lv_label_get_text(s_infBottom), bottom)) lv_label_set_text(s_infBottom, bottom);
        const lv_color_t c = lv_color_hex(chrome().itemColor);   // the page's content, as on the podcast page
        lv_obj_set_style_text_color(s_infTop, c, 0);
        lv_obj_set_style_text_color(s_infBottom, c, 0);
        lv_obj_set_style_text_color(s_infCred, c, 0);
        lv_obj_set_style_text_opa(s_infCred, LV_OPA_70, 0);   // the small print, a step back
        lv_label_set_text(s_infItems[INF_BACK], tr("Back", "Zurück"));
        wheel_layout(s_infItems, INF_COUNT, 0, s_infHl);
    }

    void refresh_language() {
        lv_label_set_text(s_langItems[LNG_EN], "English");
        lv_label_set_text(s_langItems[LNG_DE], "Deutsch");
        lv_label_set_text(s_langItems[LNG_BACK], tr("Back", "Zurück"));
        wheel_layout(s_langItems, LNG_COUNT, s_langSel, s_langHl);
    }

    void refresh_units() {
        const int mode = host_wx_units_mode();
        const char *resolved = host_wx_is_imperial() ? "F, mi" : "C, km";
        char b[36];
        if (mode == 0) snprintf(b, sizeof(b), tr("Units   Auto (%s)", "Einheiten   Auto (%s)"), resolved);
        else           snprintf(b, sizeof(b), tr("Units   %s", "Einheiten   %s"), mode == 2 ? "Imperial (F, mi)" : tr("Metric (C, km)", "Metrisch (C, km)"));
        lv_label_set_text(s_unitsItems[UNIT_MODE], b);
        lv_label_set_text(s_unitsItems[UNIT_BACK], tr("Back", "Zurück"));
        wheel_layout(s_unitsItems, UNIT_COUNT, s_unitsSel, s_unitsHl);
    }

    void refresh_range() {
        char b[36];
        snprintf(b, sizeof(b), tr("Range   %.0f km", "Reichweite   %.0f km"), (double)host_get_range_km());
        lv_label_set_text(s_rangeItems[RNG_VALUE], b);
        lv_label_set_text(s_rangeItems[RNG_BACK], tr("Back", "Zurück"));
        wheel_layout(s_rangeItems, RNG_COUNT, s_rangeSel, s_rangeHl);
    }

    void refresh_vol() {
        lv_obj_set_width(s_volFill, (lv_coord_t)(4 + s_vol * (236 - 4) / 100));
        char buf[8];
        snprintf(buf, sizeof(buf), "%d%%", s_vol);
        lv_label_set_text(s_volPct, buf);
    }

    void refresh_locmenu() {
        // The centre point first, so somebody arriving to check their location can read the
        // answer without selecting anything. This is the receipt for CUT-18 - the location
        // you set is the location it uses - and it used to be legible only on the splash,
        // for three seconds, at the bottom of a crowded dial.
        if (s_lmCoords) lv_label_set_text(s_lmCoords, s_homeCoords[0] ? s_homeCoords : tr("location not set", "Standort nicht gesetzt"));
        // Hidden rather than blank when nothing has named this position: an Orb given bare
        // coordinates over the cable genuinely does not know, and an empty line in the
        // primary ink reads as something failing to load.
        if (s_lmCity) {
            char city[48] = "";
            if (host_location_name(city, sizeof(city))) {
                lv_label_set_text(s_lmCity, city);
                lv_obj_clear_flag(s_lmCity, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(s_lmCity, LV_OBJ_FLAG_HIDDEN);
            }
        }
        wheel_layout(s_lmItems, LM_COUNT, s_lmSel, s_lmHl);
    }

    // NOT the wheel, and that is the point rather than an omission.
    //
    // A wheel is the right shape for a list of unknown length — the network list is one —
    // and the wrong shape for a fixed choice of two. On the wheel both rows moved and
    // resized as the knob turned, which reads as "there is more below", and there is not.
    // Both rows are pinned here and only the highlight travels.
    void refresh_firstboot() {
        for (int i = 0; i < FB_COUNT; ++i) {
            const bool sel = (i == s_fbSel);
            lv_obj_align(s_fbItems[i], LV_ALIGN_CENTER, 0, i == 0 ? FB_ROW1_Y : FB_ROW2_Y);
            lv_obj_set_style_text_font(s_fbItems[i], &font_de_26, 0);
            lv_obj_set_style_text_color(s_fbItems[i], sel ? C_WHITE : C_GREY, 0);
            lv_obj_set_style_text_opa(s_fbItems[i], LV_OPA_COVER, 0);
        }
        // The pill is sized to the WIDEST row rather than to a fixed width. The shared
        // system-chrome pill is 300 px, which is right for the network list's shorter
        // entries and too narrow for these two at 26 px — the text hung over both ends of
        // it. Measuring means the copy can change without anybody remembering to re-measure.
        lv_coord_t wid = 0;
        for (int i = 0; i < FB_COUNT; ++i) {
            lv_point_t sz;
            lv_txt_get_size(&sz, L(FB_LABELS, FB_LABELS_DE, i), &font_de_26,
                            0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (sz.x > wid) wid = sz.x;
        }
        lv_obj_set_size(s_fbHl, wid + 44, 52);
        lv_obj_align(s_fbHl, LV_ALIGN_CENTER, 0, s_fbSel == 0 ? FB_ROW1_Y : FB_ROW2_Y);
    }

    void refresh_recent() {
        if (s_recCount == 0) {
            lv_label_set_text(s_recName, tr("No recent cities", "Keine letzten Städte"));
            lv_label_set_text(s_recCoord, tr("search to add one", "per Suche hinzufügen"));
        } else if (s_recSel < s_recCount) {
            lv_label_set_text(s_recName, s_recNames[s_recSel]);
            char b[32]; snprintf(b, sizeof(b), "%.2f, %.2f", s_recLat[s_recSel], s_recLon[s_recSel]);
            lv_label_set_text(s_recCoord, b);
        } else {
            lv_label_set_text(s_recName, tr("Back", "Zurück"));
            lv_label_set_text(s_recCoord, "");
        }
    }

    void load_recents() {
        s_recCount = host_recents_get(s_recNames, s_recLat, s_recLon, RECENTS_MAX);
        s_recSel   = 0;
    }

    void refresh_search() {
        lv_label_set_text(s_srchText, s_str[0] ? s_str : tr("type a city name", "Stadtnamen eingeben"));
        const bool inKeys = (s_kbIdx < N_KEYS);
        const int  center = inKeys ? s_kbIdx : N_KEYS - 1;
        for (int k = 0; k < 7; ++k) {
            const int idx = center - 3 + k;
            char c[2] = { 0, 0 };
            if (idx >= 0 && idx < N_KEYS) c[0] = KEYS[idx];
            lv_label_set_text(s_strip[k], c);
            const bool hot = inKeys && (k == 3);
            lv_obj_set_style_text_color(s_strip[k], hot ? C_WHITE : C_GREY, 0);
            lv_obj_set_style_text_font(s_strip[k], hot ? &font_de_28 : &font_de_20, 0);
        }
        if (s_searching) {
            lv_label_set_text(s_sug[0], tr("searching...", "suche..."));
            lv_obj_set_style_text_color(s_sug[0], C_GREY, 0);
            for (int j = 1; j < 4; ++j) lv_label_set_text(s_sug[j], "");
        } else {
            for (int j = 0; j < 4; ++j) {
                if (j < s_sugCount) {
                    lv_label_set_text(s_sug[j], s_sugName[j]);
                    const bool hot = !inKeys && (s_kbIdx - N_KEYS == j);
                    lv_obj_set_style_text_color(s_sug[j], hot ? C_ACCENT : C_DIM, 0);
                } else lv_label_set_text(s_sug[j], "");
            }
        }
    }

    void refresh_wifi_list();     // defined below (used by show_page)
    void refresh_wifi_pass();
    void refresh_stream_url();

    // Re-decodes on every entry rather than caching: splash_art_decode()'s target buffer
    // is shared with ui_splash_show(), so holding onto a stale lv_img_dsc_t across a boot
    // splash redecode would be wrong. Decoding is a one-time-per-visit PNG unpack, cheap.
    void refresh_about() {
        static lv_img_dsc_t aboutImg;
        if (splash_art_decode(app_theme::get() == APP_THEME_OFFICE, &aboutImg))
            lv_img_set_src(s_aboutImg, &aboutImg);
        // Built on entry rather than at init: the canvas is 651 KB of PSRAM and this page
        // is visited, not lived on. release() runs when the page closes.
        splash_lines::attach(s_aboutPage);
        splash_lines::setNetwork(s_netInfo);
    }

    void show_page(Mode m) {
        s_mode = m;
        // Before the refresh_*() calls below, which is where the drawing decisions happen.
        s_systemChrome = mode_is_system_chrome(m);
        // The plate and the glass are OBJECTS rather than values, so chrome() cannot reach
        // them and they have to be hidden here. The glass is the worse of the two: it is
        // move_foreground()'d, so a themed CRT layer sat OVER the setup text rather than
        // under it. Both are PNGs on the SD card, which is the circularity this whole rule
        // is about — the no-card notice was being dressed by a file whose absence it exists
        // to report.
        // Gated on mode_paints_its_own_screen(), NOT on s_systemChrome. The two were the same
        // test until About turned out to need the art hidden without needing stock values.
        const bool ownsScreen = mode_paints_its_own_screen(m);
        if (s_plateImg) { if (ownsScreen) lv_obj_add_flag(s_plateImg, LV_OBJ_FLAG_HIDDEN);
                          else            lv_obj_clear_flag(s_plateImg, LV_OBJ_FLAG_HIDDEN); }
        if (s_ovImg)    { if (ownsScreen) lv_obj_add_flag(s_ovImg, LV_OBJ_FLAG_HIDDEN);
                          else            lv_obj_clear_flag(s_ovImg, LV_OBJ_FLAG_HIDDEN); }
        // The guard, and it is here rather than in a comment because this is the second pass
        // at the same rule and the first one was a comment. Rule six: a comment cannot fail,
        // a guard can.
        //
        // chrome() makes the VALUES unreachable from a drawing site, which handles the class
        // of mistake that caused this. Themed ART is an object and cannot be routed the same
        // way, so it is asserted instead: on a setup page nothing themed may be visible, and
        // if it is, the device says so by name rather than waiting for somebody to notice a
        // background at the knob. Costs one comparison per page change.
        if (s_systemChrome) {
            const bool plateShown = s_plateImg && !lv_obj_has_flag(s_plateImg, LV_OBJ_FLAG_HIDDEN);
            const bool glassShown = s_ovImg    && !lv_obj_has_flag(s_ovImg,    LV_OBJ_FLAG_HIDDEN);
            if (plateShown || glassShown || chrome().themed) {
                diag::log("settings: THEMED ART ON A SETUP SCREEN (mode %d): plate=%d glass=%d values=%d",
                          (int)m, (int)plateShown, (int)glassShown, (int)chrome().themed);
                diag::log("settings: a theme that renders a setup screen illegibly cannot be "
                          "changed - see mode_is_system_chrome()");
            }
        }
        // The wheel-list text canvas (settings_text) is the topmost child of
        // s_screen — drawn over whichever page is visible — but it's only ever
        // cleared inside wheel_layout(), called from each *list* page's own
        // refresh_*(). A non-list page (About, Reset confirm, WiFi status, the
        // theme/design notices) never calls that, so without this the canvas
        // just keeps showing whatever list was drawn last, bled on top of
        // whatever's underneath. Clearing unconditionally here, before the mode
        // switch below, means every page starts blank and a list page's own
        // refresh_*() (called a few lines down) redraws its own items right
        // back — cheap (one canvas clear) and safe even in stock builds, where
        // begin_frame() is a no-op with no canvas to clear.
        settings_text::begin_frame();
        // The page titles and picker hints: stock chrome only. See s_hints.
        for (int i = 0; i < s_hintN; ++i) {
            if (chrome().themed) lv_obj_add_flag(s_hints[i], LV_OBJ_FLAG_HIDDEN);
            else                 lv_obj_clear_flag(s_hints[i], LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_add_flag(s_menu, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_bright, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_lmPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_recPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_srchPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_sndPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_chimeSelPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_unitsPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_rangePage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_volPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_aboutPage, LV_OBJ_FLAG_HIDDEN);
        // Hiding the About page does not free its canvas, and that canvas is 651 KB of
        // PSRAM. Every other page here is a handful of labels; this one is not, so it is
        // the one page that has to give its memory back when it leaves the screen.
        splash_lines::release();
        lv_obj_add_flag(s_resetPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_fbPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_fbPhonePage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_noSdPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_wifiListPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_wifiPassPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_wifiStatusPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_dspPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_themeSelPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_themeNoticePage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_langPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_strPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_satPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_mshPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_pcnPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_updPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_almPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_infPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_designPage, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_designNoticePage, LV_OBJ_FLAG_HIDDEN);
        if (m == MODE_MENU)          { lv_obj_clear_flag(s_menu, LV_OBJ_FLAG_HIDDEN);    refresh_menu(); }
        else if (m == MODE_DISPLAY)  { lv_obj_clear_flag(s_dspPage, LV_OBJ_FLAG_HIDDEN); refresh_display(); }
        else if (m == MODE_BRIGHT)   { lv_obj_clear_flag(s_bright, LV_OBJ_FLAG_HIDDEN);  refresh_bright(); }
        else if (m == MODE_LOCATION) { lv_obj_clear_flag(s_lmPage, LV_OBJ_FLAG_HIDDEN);  refresh_locmenu(); }
        else if (m == MODE_RECENT)   { lv_obj_clear_flag(s_recPage, LV_OBJ_FLAG_HIDDEN); refresh_recent(); }
        else if (m == MODE_SOUND)    { lv_obj_clear_flag(s_sndPage, LV_OBJ_FLAG_HIDDEN); refresh_sound(); }
        else if (m == MODE_CHIME_SELECT) { lv_obj_clear_flag(s_chimeSelPage, LV_OBJ_FLAG_HIDDEN); refresh_chimeSelect(); }
        else if (m == MODE_UNITS)    { lv_obj_clear_flag(s_unitsPage, LV_OBJ_FLAG_HIDDEN); refresh_units(); }
        else if (m == MODE_LANGUAGE) { lv_obj_clear_flag(s_langPage, LV_OBJ_FLAG_HIDDEN); refresh_language(); }
        else if (m == MODE_STREAM)   { lv_obj_clear_flag(s_strPage, LV_OBJ_FLAG_HIDDEN); refresh_stream_menu(); }
        else if (m == MODE_APPS)     { lv_obj_clear_flag(s_satPage, LV_OBJ_FLAG_HIDDEN); lv_label_set_text(s_satNote, ""); refresh_apps_menu(); }
        else if (m == MODE_MESH)     { lv_obj_clear_flag(s_mshPage, LV_OBJ_FLAG_HIDDEN); refresh_mesh_menu(); }
        else if (m == MODE_PODCAST)  { lv_obj_clear_flag(s_pcnPage, LV_OBJ_FLAG_HIDDEN); refresh_podcast_menu(); }
        else if (m == MODE_UPDATE)   { lv_obj_clear_flag(s_updPage, LV_OBJ_FLAG_HIDDEN); refresh_update_menu(); }
        else if (m == MODE_ALARM)    { lv_obj_clear_flag(s_almPage, LV_OBJ_FLAG_HIDDEN); refresh_alarm_menu(); }
        else if (m == MODE_INFO)     { lv_obj_clear_flag(s_infPage, LV_OBJ_FLAG_HIDDEN); refresh_info(); }
        else if (m == MODE_RANGE)    { lv_obj_clear_flag(s_rangePage, LV_OBJ_FLAG_HIDDEN); refresh_range(); }
        else if (m == MODE_VOLUME)   { lv_obj_clear_flag(s_volPage, LV_OBJ_FLAG_HIDDEN); refresh_vol(); }
        else if (m == MODE_ABOUT)    { lv_obj_clear_flag(s_aboutPage, LV_OBJ_FLAG_HIDDEN); refresh_about(); }
        else if (m == MODE_RESET_CONFIRM) { lv_obj_clear_flag(s_resetPage, LV_OBJ_FLAG_HIDDEN); }
        else if (m == MODE_FIRSTBOOT)       { lv_obj_clear_flag(s_fbPage, LV_OBJ_FLAG_HIDDEN); refresh_firstboot(); }
        else if (m == MODE_FIRSTBOOT_PHONE) { lv_obj_clear_flag(s_fbPhonePage, LV_OBJ_FLAG_HIDDEN); }
        else if (m == MODE_NO_SDCARD)       { lv_obj_clear_flag(s_noSdPage, LV_OBJ_FLAG_HIDDEN); }
        else if (m == MODE_WIFI_LIST)     { lv_obj_clear_flag(s_wifiListPage, LV_OBJ_FLAG_HIDDEN); refresh_wifi_list(); }
        else if (m == MODE_WIFI_PASSWORD) { lv_obj_clear_flag(s_wifiPassPage, LV_OBJ_FLAG_HIDDEN); refresh_wifi_pass(); }
        else if (m == MODE_STREAM_URL)    { lv_obj_clear_flag(s_wifiPassPage, LV_OBJ_FLAG_HIDDEN); refresh_stream_url(); }
        else if (m == MODE_WIFI_STATUS)   { lv_obj_clear_flag(s_wifiStatusPage, LV_OBJ_FLAG_HIDDEN); }
        else if (m == MODE_THEME_SELECT)  { lv_obj_clear_flag(s_themeSelPage, LV_OBJ_FLAG_HIDDEN); refresh_themeSelect(); }
        else if (m == MODE_THEME_NOTICE)  { lv_obj_clear_flag(s_themeNoticePage, LV_OBJ_FLAG_HIDDEN); }
        else if (m == MODE_DESIGN_SELECT) { lv_obj_clear_flag(s_designPage, LV_OBJ_FLAG_HIDDEN); refresh_designSelect(); }
        else if (m == MODE_DESIGN_NOTICE) { lv_obj_clear_flag(s_designNoticePage, LV_OBJ_FLAG_HIDDEN); }
        else                         { lv_obj_clear_flag(s_srchPage, LV_OBJ_FLAG_HIDDEN); refresh_search(); }
    }

    void mark_dirty() { s_pending = true; s_countdown = 3; refresh_search(); }   // ~600ms debounce

    void search_tick(lv_timer_t * /*t*/) {
        if (s_mode != MODE_SEARCH) return;
        if (s_searching) {                        // the network task is looking; the knob stays live
            const int n = host_geocode_result(s_sugName, s_sugLat, s_sugLon, 4);
            if (n < 0) {
                if (millis() - s_searchAt < 15000UL) return;
                s_sugCount = 0;                   // no answer in 15 s: stop saying "searching"
            } else {
                s_sugCount = n;
            }
            s_searching = false;
            const int total = N_KEYS + s_sugCount;
            if (s_kbIdx >= total) s_kbIdx = total - 1;
            refresh_search();
            return;
        }
        if (!s_pending) return;
        if (--s_countdown > 0) return;
        s_pending = false;
        if (strlen(s_str) < 2) { s_sugCount = 0; refresh_search(); return; }
        s_searching = true; s_searchAt = millis();
        host_geocode_request(s_str);
        refresh_search();                         // paints "searching"; the answer comes in later ticks
    }

    // ---- WiFi setup (encoder-driven: scrolling list -> character-strip password) ----

    int wifi_item_count() { return s_wifiCount + 2; }   // networks + "Rescan" + "Back"

    void wifi_item_name(int idx, char *out, size_t n) {
        if (idx < s_wifiCount)       snprintf(out, n, "%s", s_wifiNames[idx]);
        else if (idx == s_wifiCount) snprintf(out, n, tr("Rescan", "Neu suchen"));
        else                         snprintf(out, n, tr("Back", "Zurück"));
    }

    void refresh_wifi_list() {
        if (s_wifiScanning) {
            lv_obj_add_flag(s_wifiHl, LV_OBJ_FLAG_HIDDEN);
            for (int r = 0; r < WIFI_VISIBLE; ++r) lv_label_set_text(s_wifiRows[r], "");
            lv_label_set_text(s_wifiRows[WIFI_VISIBLE / 2], tr("Scanning...", "Suche..."));
            lv_obj_set_style_text_color(s_wifiRows[WIFI_VISIBLE / 2], C_DIM, 0);
            lv_label_set_text(s_wifiListHint, "");
            return;
        }
        const int total = wifi_item_count();
        int top = s_wifiSel - WIFI_VISIBLE / 2;
        if (top > total - WIFI_VISIBLE) top = total - WIFI_VISIBLE;
        if (top < 0) top = 0;
        for (int r = 0; r < WIFI_VISIBLE; ++r) {
            const int idx = top + r;
            if (idx < total) {
                char nm[40];
                wifi_item_name(idx, nm, sizeof(nm));
                const bool isSel = (idx == s_wifiSel);
                // A name too long for the dial is END-elided, because the beginning is the
                // part people recognise. Three full stops rather than an ellipsis: Montserrat
                // has no glyph at U+2026 and draws an empty box for it, which intel_view.cpp
                // already learned the hard way.
                //
                // The SELECTED row scrolls instead, so the one network you are about to pick
                // can always be read in full. Unselected rows never move, so a screen nobody
                // is touching is still.
                lv_label_set_long_mode(s_wifiRows[r],
                    isSel ? LV_LABEL_LONG_SCROLL_CIRCULAR : LV_LABEL_LONG_DOT);
                lv_label_set_text(s_wifiRows[r], nm);
                lv_obj_set_style_text_color(s_wifiRows[r], isSel ? C_WHITE : C_GREY, 0);
            } else {
                lv_label_set_text(s_wifiRows[r], "");
            }
        }
        const int hlRow = s_wifiSel - top;
        lv_obj_clear_flag(s_wifiHl, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(s_wifiHl, LV_ALIGN_CENTER, 0, -(WIFI_VISIBLE - 1) * WIFI_ROW_DY / 2 + hlRow * WIFI_ROW_DY);
        lv_label_set_text(s_wifiListHint, s_firstBootPrompt ? tr("Start by connecting to your local Wi-Fi", "Verbinde den IronOrb zuerst mit deinem WLAN")
                                                             : tr("turn to choose, push to select", "drehen zum Wählen, drücken zum Öffnen"));
    }

    void refresh_key_strip();

    void refresh_wifi_pass() {
        lv_label_set_long_mode(s_passText, LV_LABEL_LONG_DOT);   // the URL page wraps it
        lv_obj_align(s_passText, LV_ALIGN_CENTER, 0, -70);
        lv_label_set_text(s_wifiPassHint, tr("turn to a key, push to enter it\nOK connects, Back returns", "zur Taste drehen, drücken zum Eingeben\nOK verbindet, Zurück bricht ab"));
        lv_label_set_text(s_passText, s_pass[0] ? s_pass : tr("(enter password)", "(Passwort eingeben)"));
        lv_obj_set_style_text_font(s_passText, &font_de_26, 0);   // reading back what you typed matters
        refresh_key_strip();
    }

    void refresh_stream_url() {
        lv_label_set_text(s_wifiPassTitle, tr("Livestream URL", "Livestream-URL"));
        lv_label_set_text(s_wifiPassHint, tr("push adds the key, DEL removes the last\nOK saves, Back keeps the old URL", "drücken fügt hinzu, DEL löscht\nOK speichert, Zurück behält die alte URL"));
        // A URL is long and every character of it matters, so it wraps rather than being
        // cut with dots, and only its tail is shown once it outgrows three lines: typing
        // happens at the end, so the end is what has to be visible.
        lv_label_set_long_mode(s_passText, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(s_passText, &font_de_18, 0);
        lv_obj_align(s_passText, LV_ALIGN_CENTER, 0, -62);
        constexpr size_t SHOW = 72;
        const size_t L = strlen(s_url);
        if (!L)            lv_label_set_text(s_passText, tr("(enter the stream URL)", "(Stream-URL eingeben)"));
        else if (L > SHOW) lv_label_set_text_fmt(s_passText, "...%s", s_url + (L - SHOW));
        else               lv_label_set_text(s_passText, s_url);
        refresh_key_strip();
    }

    void refresh_key_strip() {
        for (int k = 0; k < 7; ++k) {
            const int idx = s_wkbIdx - 3 + k;
            const bool hot = (k == 3);
            char c[8] = { 0 };
            if (idx < 0 || idx >= WK_TOTAL) c[0] = 0;
            else if (idx == WK_DEL) snprintf(c, sizeof(c), "DEL");
            else if (idx == WK_OK)  snprintf(c, sizeof(c), "OK");
            else if (idx == WK_BACK) snprintf(c, sizeof(c), tr("Back", "Zurück"));
            else if (WKEYS[idx] == ' ') snprintf(c, sizeof(c), "SP");   // show space as "SP"
            else { c[0] = WKEYS[idx]; c[1] = 0; }
            lv_label_set_text(s_wkStrip[k], c);
            lv_obj_set_style_text_color(s_wkStrip[k], hot ? C_WHITE : C_GREY, 0);
            // The strip already fades off both edges — it is a scroll, not a row, so it was
            // never showing the whole set and fewer visible at once costs nothing. Somebody
            // is picking one character at a time, so the one they are on is the only one
            // that has to be truly readable, and it was the same size as its neighbours.
            lv_obj_set_style_text_font(s_wkStrip[k], hot ? &font_de_48 : &font_de_22, 0);   // 44 left the binary in 2.48.0
        }
        // Position from MEASURED widths, not a fixed pitch.
        //
        // These sat on a 48 px pitch set once when the page was built, which is right for
        // single glyphs and wrong for DEL, OK and Back — they are words, so they are wider
        // than any character even at the small size, and the selected one at 44 px is wider
        // still. The three of them are adjacent at the end of the strip, so scrolling into
        // them put a large OK straight through DEL on one side and Back on the other.
        //
        // Measuring and walking outward from the selected cell handles any mix of widths,
        // so a longer key label later cannot bring this back.
        {
            constexpr int GAP = 18;      // clear space between neighbouring keys, px
            constexpr int Y   = 20;      // the strip's line, unchanged
            int w[7];
            for (int k = 0; k < 7; ++k) {
                lv_point_t sz;
                lv_txt_get_size(&sz, lv_label_get_text(s_wkStrip[k]),
                                (k == 3) ? &font_de_48 : &font_de_22,
                                0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                w[k] = sz.x;
            }
            lv_obj_align(s_wkStrip[3], LV_ALIGN_CENTER, 0, Y);
            int edge = w[3] / 2;                       // outward to the right
            for (int k = 4; k < 7; ++k) {
                const int cx = edge + GAP + w[k] / 2;
                lv_obj_align(s_wkStrip[k], LV_ALIGN_CENTER, cx, Y);
                edge = cx + w[k] / 2;
            }
            edge = -w[3] / 2;                          // and to the left
            for (int k = 2; k >= 0; --k) {
                const int cx = edge - GAP - w[k] / 2;
                lv_obj_align(s_wkStrip[k], LV_ALIGN_CENTER, cx, Y);
                edge = cx - w[k] / 2;
            }
        }
    }

    void start_wifi_scan() {
        s_wifiScanning = true;
        s_wifiCount = 0;
        s_wifiSel = 0;
        diag::log("wifi: scan start");
        host_wifi_scan_start();
        refresh_wifi_list();
    }

    void wifi_begin_connect(const char *pass) {
        s_wifiConnecting = true;
        s_connectStartMs = lv_tick_get();   // lv_tick_get, not millis: this file also builds for the desktop simulator
        // s_firstBootPrompt stays set through to the connect result — wifi_tick() uses it
        // to decide whether to auto-locate on success (see there).
        lv_label_set_text_fmt(s_wifiStatusLbl, tr("Connecting to\n%s...", "Verbinde mit\n%s..."), s_wifiSelSsid);
        lv_label_set_text(s_wifiStatusHint, "");
        host_wifi_connect(s_wifiSelSsid, pass);
        show_page(MODE_WIFI_STATUS);
    }

    // Selecting a network from the list: connect straight away if open, else ask for a password.
    void wifi_pick_network(int idx) {
        snprintf(s_wifiSelSsid, sizeof(s_wifiSelSsid), "%s", s_wifiNames[idx]);
        s_wifiSelOpen = s_wifiOpen[idx];
        if (s_wifiSelOpen) {
            wifi_begin_connect("");
        } else {
            s_pass[0] = 0; s_wkbIdx = 0;
            lv_label_set_text_fmt(s_wifiPassTitle, tr("Password: %s", "Passwort: %s"), s_wifiSelSsid);
            refresh_wifi_pass();
            show_page(MODE_WIFI_PASSWORD);
        }
    }

    void wifi_tick(lv_timer_t * /*t*/) {
        // Any WiFi page open: the network task does not search or reconnect on its own while it
        // is (see host_wifi_settings_hold in main.cpp). Renewed on every tick, so leaving the
        // pages, by any route, lets it go again within three seconds.
        if (s_mode == MODE_WIFI_LIST || s_mode == MODE_WIFI_PASSWORD || s_mode == MODE_WIFI_STATUS)
            host_wifi_settings_hold();
        if (s_mode == MODE_UPDATE) { refresh_update_menu(); return; }   // a check running shows its answer
        if (s_mode == MODE_INFO)   { refresh_info(); return; }          // a reconnect shows its new address
        if (s_mode == MODE_WIFI_LIST && s_wifiScanning) {
            const int n = host_wifi_scan_result(s_wifiNames, s_wifiRssi, s_wifiOpen, WIFI_MAX);
            if (n == -1) return;                        // scan still running
            s_wifiScanning = false;
            s_wifiCount = (n < 0) ? 0 : n;
            s_wifiSel = 0;
            diag::log("wifi: scan done, %d networks", s_wifiCount);
            refresh_wifi_list();
        } else if (s_mode == MODE_WIFI_STATUS && s_wifiConnecting) {
            int st = host_wifi_connect_status();
            // A BOUNDED attempt, and without this the screen never came back.
            //
            // host_wifi_connect_status() only reports failure for WL_CONNECT_FAILED and
            // WL_NO_SSID_AVAIL. A wrong password on this chip usually settles at
            // WL_DISCONNECTED or WL_IDLE_STATUS, neither of which is in that list, so the
            // status stayed 0 for ever. And the press handler ignores input while
            // s_wifiConnecting is true, so the knob went dead and stayed dead: the exact
            // hang UX-015 and UX-041 forbid, reached by typing a password wrong.
            if (st == 0 && lv_tick_get() - s_connectStartMs > WIFI_CONNECT_TIMEOUT_MS) {
                diag::log("wifi: connect to %s timed out after %lus", s_wifiSelSsid,
                          (unsigned long)(WIFI_CONNECT_TIMEOUT_MS / 1000));
                st = 2;   // treat as a plain failure, which already has a screen and a way back
            }
            if (st == 0) return;                        // still connecting
            s_wifiConnecting = false;
            // Failed or timed out: give the owner back the network they had. host_wifi_connect
            // stashed it before the attempt, precisely so a wrong password on somebody else's
            // SSID cannot cost them their own. Costs nothing when there was nothing stored.
            if (st != 1) host_wifi_restore_saved();
            if (st == 1) {
                // Associated, so the credentials are finally a fact and can be written. Up
                // to here WiFi.persistent(false) has kept the previously saved network
                // untouched, so every path that reaches the failure branch below leaves the
                // owner exactly where they started. See host_wifi_connect() in main.cpp.
                host_wifi_commit_credentials(s_wifiSelSsid, s_pass);
                lv_label_set_text(s_wifiStatusLbl, tr("Connected!", "Verbunden!"));
                if (s_firstBootPrompt) {
                    // First-time setup (fresh out of the box, or right after a Reset):
                    // auto-detect location from the IP instead of making them go set it
                    // manually. host_locate_current() reboots on success and never
                    // returns; it only returns (false) if the lookup itself failed, in
                    // which case fall back to a plain reboot so this doesn't just hang.
                    lv_label_set_text(s_wifiStatusHint, tr("finding your location...", "suche deinen Standort..."));
                    lv_refr_now(NULL);
                    if (!host_locate_current()) {
                        lv_label_set_text(s_wifiStatusHint, tr("restarting...", "starte neu..."));
                        host_wifi_connected_reboot();
                    }
                } else {
                    lv_label_set_text(s_wifiStatusHint, tr("restarting...", "starte neu..."));
                    host_wifi_connected_reboot();
                }
            } else {
                // Which thing failed, from the driver's own reason: a password the network
                // refused is one of several, and blaming it for all of them sent the owner
                // round in circles with a password that was right.
                lv_label_set_text_fmt(s_wifiStatusLbl, tr("Couldn't connect to\n%s.\n%s", "Keine Verbindung zu\n%s.\n%s"), s_wifiSelSsid,
                                      host_wifi_failure_text());
                lv_label_set_text(s_wifiStatusHint, tr("push to go back", "drücken für zurück"));
            }
        }
    }
}

void settingsview::onTurn(int delta) {
    const int step = (delta > 0) ? 1 : -1;
    if (s_mode == MODE_MENU) {
        s_sel = (s_sel + step < 0) ? 0 : (s_sel + step >= ITEM_COUNT ? ITEM_COUNT - 1 : s_sel + step);
        refresh_menu();
    } else if (s_mode == MODE_DISPLAY && s_dspEdit >= 0) {    // editing a night hour: turn moves it
        int f = host_get_night_from(), t = host_get_night_to();
        if (s_dspEdit == DSP_NFROM) f += step; else t += step;
        host_set_night_hours(f, t);
        refresh_display();
    } else if (s_mode == MODE_DISPLAY) {
        s_dspSel += step;
        if (s_dspSel < 0) s_dspSel = 0;
        if (s_dspSel >= DSP_COUNT) s_dspSel = DSP_COUNT - 1;
        refresh_display();
    } else if (s_mode == MODE_BRIGHT) {
        s_bri += delta * BRI_STEP;
        if (s_bri < BRI_MIN) s_bri = BRI_MIN;
        if (s_bri > BRI_MAX) s_bri = BRI_MAX;
        host_set_brightness(s_bri, false);
        refresh_bright();
    } else if (s_mode == MODE_FIRSTBOOT) {
        s_fbSel += step;
        if (s_fbSel < 0) s_fbSel = 0;
        if (s_fbSel >= FB_COUNT) s_fbSel = FB_COUNT - 1;
        refresh_firstboot();
    } else if (s_mode == MODE_FIRSTBOOT_PHONE) {
        // Nothing to move between. The only action is Back, and it is on the press.
    } else if (s_mode == MODE_LOCATION) {
        s_lmSel += step;
        if (s_lmSel < 0) s_lmSel = 0;
        if (s_lmSel >= LM_COUNT) s_lmSel = LM_COUNT - 1;
        refresh_locmenu();
    } else if (s_mode == MODE_RECENT) {
        s_recSel += step;
        if (s_recSel < 0) s_recSel = 0;
        if (s_recSel > s_recCount) s_recSel = s_recCount;   // last stop is Back
        refresh_recent();
    } else if (s_mode == MODE_SOUND) {
        s_sndSel += step;
        if (s_sndSel < 0) s_sndSel = 0;
        if (s_sndSel >= SND_COUNT) s_sndSel = SND_COUNT - 1;
        refresh_sound();
    } else if (s_mode == MODE_CHIME_SELECT) {
        const int total = chime_item_count();
        s_chimeSel += step;
        if (s_chimeSel < 0) s_chimeSel = 0;
        if (s_chimeSel >= total) s_chimeSel = total - 1;
        refresh_chimeSelect();
        if (s_chimeSel < chime_shown()) host_chime_preview(s_chimeSel);   // hear it as you browse
    } else if (s_mode == MODE_STREAM) {
        s_strSel += step;
        if (s_strSel < 0) s_strSel = 0;
        if (s_strSel >= STR_COUNT) s_strSel = STR_COUNT - 1;
        refresh_stream_menu();
    } else if (s_mode == MODE_APPS) {
        s_satSel += step;
        if (s_satSel < 0) s_satSel = 0;
        if (s_satSel > s_appRows) s_satSel = s_appRows;
        lv_label_set_text(s_satNote, "");
        refresh_apps_menu();
    } else if (s_mode == MODE_ALARM && s_almEdit) {      // turning the time: a quarter hour a detent
        host_alarm_step(step);
        refresh_alarm_menu();
    } else if (s_mode == MODE_ALARM) {
        s_almSel += step;
        if (s_almSel < 0) s_almSel = 0;
        if (s_almSel >= ALM_COUNT) s_almSel = ALM_COUNT - 1;
        refresh_alarm_menu();
    } else if (s_mode == MODE_UPDATE) {
        s_updSel += step;
        if (s_updSel < 0) s_updSel = 0;
        if (s_updSel >= UPD_COUNT) s_updSel = UPD_COUNT - 1;
        refresh_update_menu();
    } else if (s_mode == MODE_PODCAST) {
        s_pcnSel += step;
        if (s_pcnSel < 0) s_pcnSel = 0;
        if (s_pcnSel >= PCN_COUNT) s_pcnSel = PCN_COUNT - 1;
        refresh_podcast_menu();
    } else if (s_mode == MODE_MESH) {
        s_mshSel += step;
        if (s_mshSel < 0) s_mshSel = 0;
        if (s_mshSel >= MSH_COUNT) s_mshSel = MSH_COUNT - 1;
        refresh_mesh_menu();
    } else if (s_mode == MODE_LANGUAGE) {
        s_langSel += step;
        if (s_langSel < 0) s_langSel = 0;
        if (s_langSel >= LNG_COUNT) s_langSel = LNG_COUNT - 1;
        refresh_language();
    } else if (s_mode == MODE_UNITS) {
        s_unitsSel += step;
        if (s_unitsSel < 0) s_unitsSel = 0;
        if (s_unitsSel >= UNIT_COUNT) s_unitsSel = UNIT_COUNT - 1;
        refresh_units();
    } else if (s_mode == MODE_RANGE) {
        s_rangeSel += step;
        if (s_rangeSel < 0) s_rangeSel = 0;
        if (s_rangeSel >= RNG_COUNT) s_rangeSel = RNG_COUNT - 1;
        refresh_range();
    } else if (s_mode == MODE_VOLUME) {
        s_vol += delta * VOL_STEP;
        if (s_vol < 0) s_vol = 0;
        if (s_vol > 100) s_vol = 100;
        host_set_volume(s_vol, false);      // live preview level
        refresh_vol();
    } else if (s_mode == MODE_WIFI_LIST) {
        const int total = wifi_item_count();
        s_wifiSel += step;
        if (s_wifiSel < 0) s_wifiSel = 0;
        if (s_wifiSel >= total) s_wifiSel = total - 1;
        refresh_wifi_list();
    } else if (s_mode == MODE_WIFI_PASSWORD) {
        // Wraps, per UX-013: no dead end, and no first or last item to get stuck against.
        // It clamped before, which on an 88-key strip meant scrolling the whole way back to
        // reach DEL or OK. It also compounds with WK_BACK being last: one detent LEFT from
        // the first character now lands on Back, so the way out is one turn away wherever
        // you are standing, rather than eighty-odd.
        s_wkbIdx = (s_wkbIdx + step + WK_TOTAL) % WK_TOTAL;
        refresh_wifi_pass();
    } else if (s_mode == MODE_STREAM_URL) {
        s_wkbIdx = (s_wkbIdx + step + WK_TOTAL) % WK_TOTAL;   // wraps, as the password strip does
        refresh_stream_url();
    } else if (s_mode == MODE_THEME_SELECT) {
        s_themeSel += step;
        if (s_themeSel < 0) s_themeSel = 0;
        if (s_themeSel >= APP_THEME_COUNT + 1) s_themeSel = APP_THEME_COUNT;
        refresh_themeSelect();
    } else if (s_mode == MODE_DESIGN_SELECT) {
        const int total = design_item_count();
        s_designSel += step;
        if (s_designSel < 0) s_designSel = 0;
        if (s_designSel >= total) s_designSel = total - 1;
        wheel_layout(s_designItems, total, s_designSel, s_designHl);   // rescanning the card every turn would be wasteful — just re-layout
    } else if (s_mode == MODE_ABOUT) {
        // Turning backs out to the list, the same way the reset confirmation does.
        //
        // This page used to ignore the knob entirely, and a page that ignores the knob is
        // the one place on this device where the only control does nothing. Pressing left
        // to the app switcher, which is a fine way out of Settings but the wrong way out of
        // ONE PAGE of it: you came here from the list and the list is where back means.
        s_sel = DEFAULT_SEL;     // no row of its own in the list any more (2.46.1)
        show_page(MODE_MENU);
    } else if (s_mode == MODE_WIFI_STATUS || s_mode == MODE_THEME_NOTICE || s_mode == MODE_DESIGN_NOTICE) {
        // static pages — turning does nothing here
    } else if (s_mode == MODE_RESET_CONFIRM) {
        s_sel = ITEM_RESET;      // turning either way backs out — this page is confirm/cancel only
        show_page(MODE_MENU);
    } else {  // MODE_SEARCH
        const int total = N_KEYS + s_sugCount;
        s_kbIdx += step;
        if (s_kbIdx < 0) s_kbIdx = 0;
        if (s_kbIdx >= total) s_kbIdx = total - 1;
        refresh_search();
    }
}

// Called by the app shell when Settings becomes the active app (fresh entry from
// the switcher). Reset to the top menu; the shell has already captured the knob.
namespace {
    void settings_art_acquire() {
        if (!s_plateImg) {
            if (const lv_img_dsc_t *plate = settings_custom_plate()) {
                s_plateImg = lv_img_create(s_screen);
                lv_img_set_src(s_plateImg, plate);
                lv_obj_center(s_plateImg);
                lv_obj_move_background(s_plateImg);   // behind every page
            }
        }
        if (!s_ovImg) {
            if (const lv_img_dsc_t *ov = settings_custom_overlay()) {
                s_ovImg = lv_img_create(s_screen);
                lv_img_set_src(s_ovImg, ov);
                lv_obj_center(s_ovImg);
            }
        }
        if (s_ovImg) lv_obj_move_foreground(s_ovImg);   // CRT/glass over everything
    }

    void settings_art_release() {
        if (s_plateImg) { lv_obj_del(s_plateImg); s_plateImg = nullptr; }
        if (s_ovImg)    { lv_obj_del(s_ovImg);    s_ovImg    = nullptr; }
        settings_sprite_release();   // hand the decoded PSRAM back too
    }
}

// Called by app_shell when the shell switches away from Settings. Gives back the text
// canvas and the background art so they are not held while another app needs the PSRAM.
void settingsview::onExit() {
    settings_text::release();
    settings_art_release();
}

void settingsview::onEnter() {
    settings_art_acquire();
    settings_text::acquire();
    s_sel = DEFAULT_SEL;
    show_page(MODE_MENU);
}

void settingsview::onEnterAlarm() {
    settings_art_acquire();
    settings_text::acquire();
    s_almSel = 0;
    s_almEdit = false;
    show_page(MODE_ALARM);
}

void settingsview::onEnterInfo() {
    settings_art_acquire();
    settings_text::acquire();
    show_page(MODE_INFO);
}

void settingsview::onPress() {
    if (s_mode == MODE_FIRSTBOOT) {
        if (s_fbSel == FB_ONDEVICE) {
            // Straight into the scan/pick/type flow that has existed in this file all
            // along and was unreachable at boot for six weeks behind the CUT-03 enum bug.
            s_firstBootPrompt = true;
            start_wifi_scan();
            show_page(MODE_WIFI_LIST);
        } else {
            show_page(MODE_FIRSTBOOT_PHONE);
        }
        return;
    }
    if (s_mode == MODE_NO_SDCARD) {
        // Said once. Where it goes next is whatever the boot would have shown anyway: the
        // WiFi choice if there is also no network, otherwise out to the app switcher.
        if (s_pendingWifiSetup) { s_pendingWifiSetup = false; s_fbSel = FB_ONDEVICE; show_page(MODE_FIRSTBOOT); }
        else { app_shell::setCaptured(false); app_shell::openSwitcher(); }
        return;
    }
    if (s_mode == MODE_FIRSTBOOT_PHONE) {
        s_fbSel = FB_ONDEVICE;      // Back lands on the on-device row, as agreed
        show_page(MODE_FIRSTBOOT);
        return;
    }
    if (s_mode == MODE_MENU) {
        if (s_sel == ITEM_DISPLAY) { s_dspSel = 0; s_dspEdit = -1; show_page(MODE_DISPLAY); }
        else if (s_sel == ITEM_LOCATION) { s_lmSel = 0; show_page(MODE_LOCATION); }
        else if (s_sel == ITEM_SOUND) { s_sndSel = 0; show_page(MODE_SOUND); }
        else if (s_sel == ITEM_UNITS) { s_unitsSel = 0; show_page(MODE_UNITS); }
        else if (s_sel == ITEM_LANGUAGE) { s_langSel = lang::get(); show_page(MODE_LANGUAGE); }
        else if (s_sel == ITEM_RANGE) { s_rangeSel = 0; show_page(MODE_RANGE); }
        else if (s_sel == ITEM_STREAM) { s_strSel = 0; show_page(MODE_STREAM); }
        else if (s_sel == ITEM_APPS) { s_satSel = 0; show_page(MODE_APPS); }
        else if (s_sel == ITEM_MESH) { s_mshSel = 0; show_page(MODE_MESH); }
        else if (s_sel == ITEM_PODCAST) { s_pcnSel = 0; show_page(MODE_PODCAST); }
        else if (s_sel == ITEM_UPDATE)  { s_updSel = 0; show_page(MODE_UPDATE); }
        else if (s_sel == ITEM_WIFI) { diag::log("wifi: enter (open list)"); start_wifi_scan(); show_page(MODE_WIFI_LIST); }
        else if (s_sel == ITEM_DESIGN) { s_designSel = 0; show_page(MODE_DESIGN_SELECT); }
        else if (s_sel == ITEM_RESET) { show_page(MODE_RESET_CONFIRM); }
        else {                                          // Back -> return to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_DISPLAY) {
        if (s_dspSel == DSP_SCREEN) {                   // cycle the screen-dim timeout
            host_set_idle_ms(IDLE_MS[(idle_index() + 1) % IDLE_N]);
            refresh_display();
        } else if (s_dspSel == DSP_AUTO) {              // cycle the auto-page interval
            host_set_auto_page_min(AUTO_MIN[(auto_index() + 1) % AUTO_N]);
            refresh_display();
        } else if (s_dspSel == DSP_NIGHT) {             // cycle Off -> by the clock -> On
            host_set_night_mode((host_get_night_mode() + 1) % 3);
            refresh_display();
        } else if (s_dspSel == DSP_NFROM || s_dspSel == DSP_NTO) {   // into editing, or out of it
            s_dspEdit = (s_dspEdit == s_dspSel) ? -1 : s_dspSel;
            refresh_display();
        } else if (s_dspSel == DSP_BRIGHT) {
            s_bri = host_get_brightness();
            show_page(MODE_BRIGHT);
        } else {                                        // Back -> exit Settings to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_BRIGHT) {
        host_set_brightness(s_bri, true);
        app_shell::setCaptured(false);      // back always exits to the switcher, not one level up
        app_shell::openSwitcher();
    } else if (s_mode == MODE_ABOUT) {
        app_shell::setCaptured(false);      // push anywhere on this page exits to the switcher
        app_shell::openSwitcher();
    } else if (s_mode == MODE_RESET_CONFIRM) {
        host_factory_reset();          // wipes + shows its own countdown + reboots; doesn't return
    } else if (s_mode == MODE_WIFI_LIST) {
        if (s_wifiScanning) { /* wait for scan */ }
        else if (s_wifiSel < s_wifiCount) wifi_pick_network(s_wifiSel);
        else if (s_wifiSel == s_wifiCount) start_wifi_scan();          // Rescan
        else { app_shell::setCaptured(false); app_shell::openSwitcher(); }   // Back
    } else if (s_mode == MODE_WIFI_PASSWORD) {
        if (s_wkbIdx < N_WKEYS) {                                       // add a character
            const int L = (int)strlen(s_pass);
            if (L < (int)sizeof(s_pass) - 1) { s_pass[L] = WKEYS[s_wkbIdx]; s_pass[L + 1] = 0; }
            refresh_wifi_pass();
        } else if (s_wkbIdx == WK_DEL) {                               // backspace, or the way out
            const int L = (int)strlen(s_pass);
            // Backspace on an empty password goes BACK, and until now it did nothing at all.
            //
            // This screen had no exit. The strip is characters, DEL and OK — no Back row —
            // and Settings captures the knob on entry, so once you were here the only ways
            // off it were typing a password that connects or holding the knob to reboot.
            // UX-041 says an app never traps the knob and a broken app is still a screen the
            // owner can turn away from; a reboot is not turning away from a screen.
            //
            // It sits on the first-boot path a stranger walks, which is where it costs most:
            // pick the wrong network, or reach the password prompt and realise you do not
            // know it, and the device has nothing to offer but a power cycle.
            //
            // Same gesture the city search already uses — backspace past the start of an
            // empty field leaves — so this is the grammar the device has taught, not a new
            // one. Back to the network list rather than out to the switcher, because the
            // list is where the mistake was made and it is one turn from the right network.
            if (L > 0) { s_pass[L - 1] = 0; refresh_wifi_pass(); }
            else       { show_page(MODE_WIFI_LIST); }
        } else if (s_wkbIdx == WK_BACK) {                              // give up, keep the network list
            show_page(MODE_WIFI_LIST);
        } else {                                                       // OK -> connect
            wifi_begin_connect(s_pass);
        }
    } else if (s_mode == MODE_STREAM_URL) {
        const int L = (int)strlen(s_url);
        if (s_wkbIdx < N_WKEYS) {                                       // add a character
            if (L < (int)sizeof(s_url) - 1) { s_url[L] = WKEYS[s_wkbIdx]; s_url[L + 1] = 0; }
            refresh_stream_url();
        } else if (s_wkbIdx == WK_DEL) {                               // backspace; on empty, leave
            if (L > 0) { s_url[L - 1] = 0; refresh_stream_url(); }
            else       { s_strSel = STR_URL; show_page(MODE_STREAM); }
        } else if (s_wkbIdx == WK_BACK) {                              // leave, nothing saved
            s_strSel = STR_URL; show_page(MODE_STREAM);
        } else {                                                       // OK: save and use it now
            // "http://" alone is only the starting text, so saving it means "no URL".
            host_livestream_url_set(strcmp(s_url, "http://") ? s_url : "");
            s_strSel = STR_URL; show_page(MODE_STREAM);
        }
    } else if (s_mode == MODE_WIFI_STATUS) {
        if (!s_wifiConnecting) show_page(MODE_WIFI_LIST);   // ignore while actively connecting
    } else if (s_mode == MODE_STREAM) {
        if (s_strSel == STR_URL) {
            host_livestream_url_get(s_url, sizeof(s_url));
            if (!s_url[0]) strcpy(s_url, "http://");
            s_wkbIdx = 0;
            show_page(MODE_STREAM_URL);
        } else {                                        // Back -> exit Settings to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_APPS) {
        if (s_satSel < s_appRows) {
            const int slot = s_appSlots[s_satSel];
            const bool ok = host_app_set_on(slot, !host_app_on(slot));
            lv_label_set_text(s_satNote, ok ? "" : tr("At least one app stays on", "Mindestens eine App bleibt an"));
            refresh_apps_menu();
        } else {                                        // Back -> to the list, on this row
            s_sel = ITEM_APPS;
            show_page(MODE_MENU);
        }
    } else if (s_mode == MODE_UPDATE) {
        if (s_updSel == UPD_CHECK) {
            host_update_check_now();
            refresh_update_menu();
        } else {                                        // Back -> to the list, on this row
            s_sel = ITEM_UPDATE;
            show_page(MODE_MENU);
        }
    } else if (s_mode == MODE_INFO) {                  // Back, its one row -> the app menu
        app_shell::setCaptured(false);
        app_shell::openSwitcher();
    } else if (s_mode == MODE_ALARM) {
        if (s_almSel == ALM_ON) {
            host_alarm_set_on(!host_alarm_on());
            refresh_alarm_menu();
        } else if (s_almSel == ALM_TIME) {              // into turning the time, or out of it
            s_almEdit = !s_almEdit;
            refresh_alarm_menu();
        } else {                                        // Back -> the app menu, as from Settings
            s_almEdit = false;
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_PODCAST) {
        if (s_pcnSel == PCN_SHOW) {
            host_podcast_set_enabled(!host_podcast_enabled());
            refresh_podcast_menu();
        } else {                                        // Back -> exit Settings to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_MESH) {
        app_shell::setCaptured(false);                  // Back -> exit Settings to the app switcher
        app_shell::openSwitcher();
    } else if (s_mode == MODE_LANGUAGE) {
        if (s_langSel < LNG_BACK && s_langSel != lang::get()) {
            // In the language being chosen: it is the one the person can read.
            lv_label_set_text(s_noticeMsg, s_langSel == LNG_DE ? "Der IronOrb startet jetzt\nauf Deutsch neu."
                                                               : "The IronOrb will now\nrestart in English.");
            show_page(MODE_THEME_NOTICE);
            lv_refr_now(NULL);           // the notice onto the panel before the restart below
            lang::set(s_langSel);        // restarts on the device; never returns there
        }
        app_shell::setCaptured(false);   // back always exits to the switcher, not one level up
        app_shell::openSwitcher();
    } else if (s_mode == MODE_UNITS) {
        if (s_unitsSel == UNIT_MODE) {
            host_wx_units_set((host_wx_units_mode() + 1) % 3);   // Auto -> Metric -> Imperial -> Auto
            refresh_units();
        } else {                                        // Back -> exit Settings to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_RANGE) {
        if (s_rangeSel == RNG_VALUE) {
            // Cycle to the next step up, wrapping at the top. Find where we are by
            // nearest match rather than storing an index, so a range restored from NVS
            // (or set by a Launch Kit push) that is not exactly on a step still lands
            // somewhere sensible instead of jumping to 10 km.
            const float cur = host_get_range_km();
            int best = 0; float bd = 1e9f;
            for (int i = 0; i < RANGE_N; ++i) {
                float d = cur - RANGE_STEPS_KM[i];
                if (d < 0) d = -d;
                if (d < bd) { bd = d; best = i; }
            }
            host_set_range_km(RANGE_STEPS_KM[(best + 1) % RANGE_N]);
            refresh_range();
        } else {                                        // Back -> exit Settings to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_SOUND) {
        if (s_sndSel == SND_RADAR) {
            const bool on = !host_sound_radar();
            host_sound_set_radar(on);
            refresh_sound();
            if (on) host_sound_preview_beep();
        } else if (s_sndSel == SND_SPECIAL) {
            const bool on = !host_sound_special();
            host_sound_set_special(on);
            refresh_sound();
            if (on) host_sound_preview_special();          // hear what it will sound like
        } else if (s_sndSel == SND_CHIME) {
            const bool on = !host_sound_chime();
            host_sound_set_chime(on);
            refresh_sound();
            if (on) host_sound_preview_chime();
        } else if (s_sndSel == SND_CHIME_SEL) {
            s_chimeSel = host_chime_index();
            show_page(MODE_CHIME_SELECT);
            host_chime_preview(s_chimeSel);             // preview the current pick on entry
        } else if (s_sndSel == SND_VOLUME) {
            s_vol = host_get_volume();
            show_page(MODE_VOLUME);
        } else {                                        // Back -> exit Settings to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_CHIME_SELECT) {
        if (s_chimeSel < host_chime_count()) host_chime_set(s_chimeSel);   // Back leaves it unchanged
        app_shell::setCaptured(false);      // back always exits to the switcher, not one level up
        app_shell::openSwitcher();
    } else if (s_mode == MODE_THEME_SELECT) {
        if (s_themeSel < APP_THEME_COUNT && s_themeSel != app_theme::get()) {
            show_page(MODE_THEME_NOTICE);
            lv_refr_now(NULL);           // force the notice onto the panel before the blocking reboot below
            app_theme::set(s_themeSel);  // reboots on device (never returns there); applies live + returns on the sim
        }
        app_shell::setCaptured(false);   // back always exits to the switcher, not one level up
        app_shell::openSwitcher();
    } else if (s_mode == MODE_THEME_NOTICE) {
        // transitional page — the device reboots before this could ever fire; only
        // reachable at all on the sim, and only if something presses during that instant
    } else if (s_mode == MODE_DESIGN_SELECT) {
        if (s_designSel < s_designCount && strcmp(s_designSlugs[s_designSel], theme_select::activeSlug()) != 0) {
            show_page(MODE_DESIGN_NOTICE);
            lv_refr_now(NULL);                              // force the notice onto the panel before the blocking reboot below
            theme_select::set(s_designSlugs[s_designSel]);  // reboots on device (never returns there); re-execs on the sim
        }
        app_shell::setCaptured(false);   // back always exits to the switcher, not one level up
        app_shell::openSwitcher();
    } else if (s_mode == MODE_DESIGN_NOTICE) {
        // transitional page — the device reboots before this could ever fire; only
        // reachable at all on the sim, and only if something presses during that instant
    } else if (s_mode == MODE_VOLUME) {
        host_set_volume(s_vol, true);
        host_sound_preview_beep();                      // hear the new level
        app_shell::setCaptured(false);      // back always exits to the switcher, not one level up
        app_shell::openSwitcher();
    } else if (s_mode == MODE_LOCATION) {
        if (s_lmSel == LM_CURRENT) {
            lv_label_set_text(s_lmItems[LM_CURRENT], tr("Locating...", "Orte..."));
            lv_refr_now(NULL);
            host_locate_current();                      // reboots on success
            lv_label_set_text(s_lmItems[LM_CURRENT], L(LM_LABELS, LM_LABELS_DE, LM_CURRENT));  // came back = failed
        } else if (s_lmSel == LM_SEARCH) {
            s_str[0] = 0; s_kbIdx = 0; s_sugCount = 0; s_pending = false; s_searching = false;
            show_page(MODE_SEARCH);
        } else if (s_lmSel == LM_RECENT) {
            load_recents();
            show_page(MODE_RECENT);
        } else {                                        // Back -> exit Settings to the app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else if (s_mode == MODE_RECENT) {
        if (s_recCount > 0 && s_recSel < s_recCount)
            host_set_location_named(s_recNames[s_recSel], s_recLat[s_recSel], s_recLon[s_recSel]);
        else {                                              // Back (or empty list) -> app switcher
            app_shell::setCaptured(false);
            app_shell::openSwitcher();
        }
    } else {  // MODE_SEARCH
        const int L = (int)strlen(s_str);
        // WHICH KEY, by the character it is, not by where it sits.
        //
        // This branched on the index: under 26 a letter, 26 backspace, 27 space. Adding one
        // comma to KEYS on 2026-09-23 therefore moved every special key one place along, and
        // the comma ran the backspace branch, backspace ran the space branch, and space fell
        // through to the suggestion branch and did nothing at all. Lerxtwood found it within
        // a day of the release, having asked for the comma in the first place.
        //
        // Reading the character is what makes that impossible rather than merely fixed: the
        // next key anybody adds goes in the string and nothing else has to be told about it.
        const char key = (s_kbIdx >= 0 && s_kbIdx < N_KEYS) ? KEYS[s_kbIdx] : '\0';
        if (key == '<') {                                   // backspace (empty -> exit search)
            if (L > 0) { s_str[L - 1] = 0; mark_dirty(); }
            else { app_shell::setCaptured(false); app_shell::openSwitcher(); }   // exit to switcher
        } else if (key == '_') {                            // space
            if (L > 0 && L < (int)sizeof(s_str) - 1) { s_str[L] = ' '; s_str[L + 1] = 0; }
            mark_dirty();
        } else if (key) {                                   // a letter, or the comma
            if (L < (int)sizeof(s_str) - 1) { s_str[L] = key; s_str[L + 1] = 0; }
            mark_dirty();
        } else {                                            // a suggestion
            const int j = s_kbIdx - N_KEYS;
            if (j >= 0 && j < s_sugCount) host_set_location_named(s_sugName[j], s_sugLat[j], s_sugLon[j]);
        }
    }
}

void settingsview::init() {
    if (app_theme::get() == APP_THEME_OFFICE) {
        const AppPalette &p = app_theme::palette();
        C_WHITE = p.ink; C_GREY = p.soft; C_DIM = p.dim; C_ACCENT = p.accent;
        C_BG = p.bg; C_HL = p.highlight; C_TRACK = p.hairline;
    }

    s_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_screen, C_BG, 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);

    // A Launch Kit push's baked background sits right on top of the plain
    // bg_color fill above. Every sub-page below (brightness, WiFi, Display,
    // etc.) is its own transparent container (lv_obj_remove_style_all, no
    // bg_opa of its own) stacked on s_screen, so this one background shows
    // through consistently across all of Settings, not just the main wheel
    // menu the design was authored against.
    // Background art is NOT decoded here any more: see settings_art_acquire(). At 466x466
    // it costs ~636 KB of PSRAM, and holding it from boot (plus the same again for the
    // glass layer) starved screens that were actually on display.

    // --- main menu page ---
    s_menu = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_menu);
    lv_obj_set_size(s_menu, SCREEN_W, SCREEN_H); lv_obj_center(s_menu);
    lv_obj_clear_flag(s_menu, LV_OBJ_FLAG_SCROLLABLE);

    s_hl = lv_obj_create(s_menu);
    style_highlight(s_hl);

    for (int i = 0; i < ITEM_COUNT; ++i) {
        s_items[i] = lv_label_create(s_menu);
        lv_label_set_text(s_items[i], L(ITEM_LABELS, ITEM_LABELS_DE, i));
        // Font, opacity, and position are all set dynamically in refresh_menu() —
        // they depend on distance from the current selection (the wheel effect).
    }
    // --- brightness page ---
    s_bright = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_bright);
    lv_obj_set_size(s_bright, SCREEN_W, SCREEN_H); lv_obj_center(s_bright);
    lv_obj_clear_flag(s_bright, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *blabel = lv_label_create(s_bright);
    lv_label_set_text(blabel, tr("Brightness", "Helligkeit"));
    lv_obj_set_style_text_color(blabel, C_WHITE, 0);
    lv_obj_set_style_text_font(blabel, &font_de_20, 0);
    lv_obj_align(blabel, LV_ALIGN_CENTER, 0, -70);
    lv_obj_t *track = lv_obj_create(s_bright);
    lv_obj_remove_style_all(track);
    lv_obj_set_size(track, 240, 18);
    lv_obj_set_style_radius(track, 9, 0);
    lv_obj_set_style_bg_color(track, C_TRACK, 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_clear_flag(track, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, 0);
    s_barFill = lv_obj_create(track);
    lv_obj_remove_style_all(s_barFill);
    lv_obj_set_size(s_barFill, 120, 14);
    lv_obj_set_style_radius(s_barFill, 7, 0);
    lv_obj_set_style_bg_color(s_barFill, C_ACCENT, 0);
    lv_obj_set_style_bg_opa(s_barFill, LV_OPA_COVER, 0);
    lv_obj_align(s_barFill, LV_ALIGN_LEFT_MID, 2, 0);
    s_pct = lv_label_create(s_bright);
    lv_label_set_text(s_pct, "--%");
    lv_obj_set_style_text_color(s_pct, C_WHITE, 0);
    lv_obj_set_style_text_font(s_pct, &font_de_20, 0);
    lv_obj_align(s_pct, LV_ALIGN_CENTER, 0, 50);
    lv_obj_t *bhint = lv_label_create(s_bright);
    lv_label_set_text(bhint, tr("turn to adjust, push to save", "drehen zum Einstellen, drücken zum Speichern"));
    lv_obj_set_style_text_color(bhint, C_GREY, 0);
    lv_obj_set_style_text_font(bhint, &font_de_14, 0);
    lv_obj_align(bhint, LV_ALIGN_CENTER, 0, 110);
    reg_hint(bhint);

    // --- location menu page (Current / Search / Recent / Back) ---
    s_lmPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_lmPage);
    lv_obj_set_size(s_lmPage, SCREEN_W, SCREEN_H); lv_obj_center(s_lmPage);
    lv_obj_clear_flag(s_lmPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *lmtitle = lv_label_create(s_lmPage);
    lv_label_set_text(lmtitle, tr("Location", "Standort"));
    lv_obj_set_style_text_color(lmtitle, C_DIM, 0);
    lv_obj_set_style_text_font(lmtitle, &font_de_16, 0);
    // Lifted from -122 to make room for the place's name underneath it. The name is the
    // line somebody actually came here to read; the coordinates below stay exactly where
    // they have always been, because the wheel's upper rows pass through that band and the
    // spacing there is already tuned against them.
    lv_obj_align(lmtitle, LV_ALIGN_CENTER, 0, -146);
    reg_hint(lmtitle);
    // The name, in the primary ink rather than the secondary: between "Leeds, Utah" and
    // "37.23859, -113.35912" it is the first one that answers the question.
    s_lmCity = lv_label_create(s_lmPage);
    lv_label_set_text(s_lmCity, "");
    lv_obj_set_style_text_color(s_lmCity, C_WHITE, 0);
    lv_obj_set_style_text_font(s_lmCity, &font_de_18, 0);
    lv_obj_set_style_text_align(s_lmCity, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_lmCity, LV_ALIGN_CENTER, 0, -122);
    // Directly under the title and above the wheel, in the dim ink the other secondary
    // readouts use. Text is set in refresh_locmenu(), which runs on every entry.
    s_lmCoords = lv_label_create(s_lmPage);
    lv_label_set_text(s_lmCoords, "");
    lv_obj_set_style_text_color(s_lmCoords, C_GREY, 0);
    lv_obj_set_style_text_font(s_lmCoords, &font_de_14, 0);
    lv_obj_set_style_text_align(s_lmCoords, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_lmCoords, LV_ALIGN_CENTER, 0, -100);
    s_lmHl = lv_obj_create(s_lmPage);
    style_highlight(s_lmHl);
    for (int i = 0; i < LM_COUNT; ++i) {
        s_lmItems[i] = lv_label_create(s_lmPage);
        lv_label_set_text(s_lmItems[i], L(LM_LABELS, LM_LABELS_DE, i));
        // Font, opacity, position: wheel_layout(), called from refresh_locmenu().
    }
    lv_obj_t *lmhint = lv_label_create(s_lmPage);
    lv_label_set_text(lmhint, tr("turn to choose, push to select", "drehen zum Wählen, drücken zum Öffnen"));
    lv_obj_set_style_text_color(lmhint, C_GREY, 0);
    lv_obj_set_style_text_font(lmhint, &font_de_14, 0);
    lv_obj_align(lmhint, LV_ALIGN_CENTER, 0, 150);
    reg_hint(lmhint);

    // --- first boot: which way do you want to give it WiFi? ---
    //
    // Five lines in a 466 px circle. At 90 px above and below centre the chord is still
    // 430 px wide and the inscribed area is about 330 px tall, so this sits inside the
    // budget at readable sizes with room left: nothing here is shrunk to fit.
    s_fbPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_fbPage);
    lv_obj_set_size(s_fbPage, SCREEN_W, SCREEN_H); lv_obj_center(s_fbPage);
    // Opaque black, not a transparent overlay: this is the first thing a stranger sees and
    // it must not have the clock it cannot trust showing through from behind.
    lv_obj_set_style_bg_color(s_fbPage, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_fbPage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_fbPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *fbTitle = lv_label_create(s_fbPage);
    lv_label_set_text(fbTitle, tr("IronOrb needs WiFi", "IronOrb braucht WLAN"));
    lv_obj_set_style_text_color(fbTitle, lv_color_white(), 0);
    lv_obj_set_style_text_font(fbTitle, &font_de_28, 0);
    lv_obj_align(fbTitle, LV_ALIGN_CENTER, 0, -146);
    // Load-bearing, not decoration. The S3 has no 5 GHz radio, so a 5 GHz-only network
    // never appears in the scan at all — and before this line the screen offered no reason
    // why, leaving a stranger looking at a list with their own network missing from it.
    lv_obj_t *fbBand = lv_label_create(s_fbPage);
    lv_label_set_text(fbBand, tr("2.4 GHz only", "nur 2,4 GHz"));
    lv_obj_set_style_text_color(fbBand, C_DIM, 0);
    lv_obj_set_style_text_font(fbBand, &font_de_20, 0);
    lv_obj_align(fbBand, LV_ALIGN_CENTER, 0, -108);
    s_fbHl = lv_obj_create(s_fbPage);
    style_highlight(s_fbHl);
    for (int i = 0; i < FB_COUNT; ++i) {
        s_fbItems[i] = lv_label_create(s_fbPage);
        lv_label_set_text(s_fbItems[i], L(FB_LABELS, FB_LABELS_DE, i));
        // Font, opacity, position: wheel_layout(), called from refresh_firstboot().
    }
    // A sixth line, and the one addition to the agreed copy. This is the only screen whose
    // audience has never touched the knob before, so the one place the grammar cannot be
    // assumed. Same wording and position the location menu already uses.
    // "OR", so the two read as alternatives rather than a sequence. Dim and small: it is
    // punctuation between the choices, not a third thing to choose.
    lv_obj_t *fbOr = lv_label_create(s_fbPage);
    lv_label_set_text(fbOr, tr("OR", "ODER"));
    lv_obj_set_style_text_color(fbOr, C_GREY, 0);
    lv_obj_set_style_text_font(fbOr, &font_de_18, 0);
    lv_obj_align(fbOr, LV_ALIGN_CENTER, 0, 4);

    lv_obj_t *fbHint = lv_label_create(s_fbPage);
    lv_label_set_text(fbHint, tr("turn to choose, push to select", "drehen zum Wählen, drücken zum Öffnen"));
    lv_obj_set_style_text_color(fbHint, C_GREY, 0);
    lv_obj_set_style_text_font(fbHint, &font_de_18, 0);
    lv_obj_align(fbHint, LV_ALIGN_CENTER, 0, 150);
    reg_hint(fbHint);

    // --- first boot: the phone path ---
    //
    // Instruction only. The access point is already running by the time this screen can be
    // reached: autoConnect() raises "The Orb Setup" before main.cpp selects Settings, so
    // there is nothing to start here and nothing to tear down on the way back.
    s_fbPhonePage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_fbPhonePage);
    lv_obj_set_size(s_fbPhonePage, SCREEN_W, SCREEN_H); lv_obj_center(s_fbPhonePage);
    lv_obj_set_style_bg_color(s_fbPhonePage, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_fbPhonePage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_fbPhonePage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *fpLead = lv_label_create(s_fbPhonePage);
    lv_label_set_text(fpLead, tr("On your phone, join", "Verbinde dein Handy mit"));
    lv_obj_set_style_text_color(fpLead, C_DIM, 0);
    lv_obj_set_style_text_font(fpLead, &font_de_20, 0);
    lv_obj_align(fpLead, LV_ALIGN_CENTER, 0, -78);
    // The network name is the one thing on this screen a person has to copy correctly, so
    // it is the one thing set larger than everything around it.
    lv_obj_t *fpSsid = lv_label_create(s_fbPhonePage);
    lv_label_set_text(fpSsid, "IronOrb Setup");
    lv_obj_set_style_text_color(fpSsid, lv_color_white(), 0);
    lv_obj_set_style_text_font(fpSsid, &font_de_32, 0);   // 36 left the binary in 2.48.0
    lv_obj_align(fpSsid, LV_ALIGN_CENTER, 0, -36);
    lv_obj_t *fpL1 = lv_label_create(s_fbPhonePage);
    lv_label_set_text(fpL1, tr("A page opens by itself.", "Eine Seite öffnet sich von selbst."));
    lv_obj_set_style_text_color(fpL1, lv_color_white(), 0);
    lv_obj_set_style_text_font(fpL1, &font_de_22, 0);
    lv_obj_align(fpL1, LV_ALIGN_CENTER, 0, 24);
    lv_obj_t *fpL2 = lv_label_create(s_fbPhonePage);
    lv_label_set_text(fpL2, tr("Pick your network there.", "Wähle dort dein Netzwerk."));
    lv_obj_set_style_text_color(fpL2, lv_color_white(), 0);
    lv_obj_set_style_text_font(fpL2, &font_de_22, 0);
    lv_obj_align(fpL2, LV_ALIGN_CENTER, 0, 52);
    lv_obj_t *fpBack = lv_label_create(s_fbPhonePage);
    lv_label_set_text(fpBack, tr(LV_SYMBOL_LEFT "  Back", LV_SYMBOL_LEFT "  Zurück"));
    lv_obj_set_style_text_color(fpBack, C_GREY, 0);
    lv_obj_set_style_text_font(fpBack, &font_de_26, 0);
    lv_obj_align(fpBack, LV_ALIGN_CENTER, 0, 120);

    // --- no readable SD card ---
    s_noSdPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_noSdPage);
    lv_obj_set_size(s_noSdPage, SCREEN_W, SCREEN_H); lv_obj_center(s_noSdPage);
    lv_obj_set_style_bg_color(s_noSdPage, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_noSdPage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_noSdPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *sdTitle = lv_label_create(s_noSdPage);
    // The same voice as "The Orb needs WiFi", on purpose: these are the two things it can
    // be missing, and a person who meets both should not have to learn two tones.
    lv_label_set_text(sdTitle, tr("IronOrb needs\nan SD card", "IronOrb braucht\neine SD-Karte"));
    lv_obj_set_style_text_color(sdTitle, lv_color_white(), 0);
    lv_obj_set_style_text_font(sdTitle, &font_de_28, 0);
    lv_obj_set_style_text_align(sdTitle, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(sdTitle, LV_ALIGN_CENTER, 0, -60);
    // Why, in one line. UX-006: nothing on screen is unexplained. Without this the notice
    // is a demand with no reason attached, which is the shape of an error code in words.
    lv_obj_t *sdWhy = lv_label_create(s_noSdPage);
    lv_label_set_text(sdWhy, tr("Designs live on the card.", "Designs liegen auf der Karte."));
    lv_obj_set_style_text_color(sdWhy, C_DIM, 0);
    lv_obj_set_style_text_font(sdWhy, &font_de_20, 0);
    lv_obj_align(sdWhy, LV_ALIGN_CENTER, 0, 16);
    lv_obj_t *sdHow = lv_label_create(s_noSdPage);
    lv_label_set_text(sdHow, tr("Insert one and restart.", "Karte einlegen, neu starten."));
    lv_obj_set_style_text_color(sdHow, lv_color_white(), 0);
    lv_obj_set_style_text_font(sdHow, &font_de_22, 0);
    lv_obj_align(sdHow, LV_ALIGN_CENTER, 0, 46);
    lv_obj_t *sdHint = lv_label_create(s_noSdPage);
    lv_label_set_text(sdHint, tr("push to carry on without one", "drücken, um ohne weiterzumachen"));
    lv_obj_set_style_text_color(sdHint, C_GREY, 0);
    lv_obj_set_style_text_font(sdHint, &font_de_18, 0);
    lv_obj_align(sdHint, LV_ALIGN_CENTER, 0, 130);

    // --- recent cities page (single-item scroller) ---
    s_recPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_recPage);
    lv_obj_set_size(s_recPage, SCREEN_W, SCREEN_H); lv_obj_center(s_recPage);
    lv_obj_clear_flag(s_recPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *rtitle = lv_label_create(s_recPage);
    lv_label_set_text(rtitle, tr("Recent cities", "Letzte Städte"));
    lv_obj_set_style_text_color(rtitle, C_DIM, 0);
    lv_obj_set_style_text_font(rtitle, &font_de_16, 0);
    lv_obj_align(rtitle, LV_ALIGN_CENTER, 0, -70);
    reg_hint(rtitle);
    s_recName = lv_label_create(s_recPage);
    lv_label_set_text(s_recName, "");
    lv_obj_set_style_text_color(s_recName, C_WHITE, 0);
    lv_obj_set_style_text_font(s_recName, &font_de_20, 0);
    lv_obj_align(s_recName, LV_ALIGN_CENTER, 0, -14);
    s_recCoord = lv_label_create(s_recPage);
    lv_label_set_text(s_recCoord, "");
    lv_obj_set_style_text_color(s_recCoord, C_GREY, 0);
    lv_obj_set_style_text_font(s_recCoord, &font_de_14, 0);
    lv_obj_align(s_recCoord, LV_ALIGN_CENTER, 0, 20);
    lv_obj_t *rhint = lv_label_create(s_recPage);
    lv_label_set_text(rhint, tr("turn to choose, push to set", "drehen zum Wählen, drücken zum Setzen"));
    lv_obj_set_style_text_color(rhint, C_GREY, 0);
    lv_obj_set_style_text_font(rhint, &font_de_14, 0);
    lv_obj_align(rhint, LV_ALIGN_CENTER, 0, 110);
    reg_hint(rhint);

    // --- search page ---
    s_srchPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_srchPage);
    lv_obj_set_size(s_srchPage, SCREEN_W, SCREEN_H); lv_obj_center(s_srchPage);
    lv_obj_clear_flag(s_srchPage, LV_OBJ_FLAG_SCROLLABLE);
    s_srchText = lv_label_create(s_srchPage);
    lv_label_set_text(s_srchText, tr("type a city name", "Stadtnamen eingeben"));
    lv_obj_set_style_text_color(s_srchText, C_WHITE, 0);
    lv_obj_set_style_text_font(s_srchText, &font_de_20, 0);
    lv_obj_align(s_srchText, LV_ALIGN_CENTER, 0, -135);
    for (int k = 0; k < 7; ++k) {
        s_strip[k] = lv_label_create(s_srchPage);
        lv_label_set_text(s_strip[k], "");
        lv_obj_set_style_text_color(s_strip[k], C_GREY, 0);
        lv_obj_set_style_text_font(s_strip[k], &font_de_20, 0);
        lv_obj_align(s_strip[k], LV_ALIGN_CENTER, (k - 3) * 48, -75);
    }
    for (int j = 0; j < 4; ++j) {
        s_sug[j] = lv_label_create(s_srchPage);
        lv_label_set_text(s_sug[j], "");
        lv_obj_set_style_text_color(s_sug[j], C_DIM, 0);
        lv_obj_set_style_text_font(s_sug[j], &font_de_16, 0);
        lv_obj_align(s_sug[j], LV_ALIGN_CENTER, 0, -5 + j * 34);
    }
    lv_obj_t *shint = lv_label_create(s_srchPage);
    lv_label_set_text(shint, tr("turn to letters then cities", "drehen: erst Buchstaben, dann Städte"));
    lv_obj_set_style_text_color(shint, C_GREY, 0);
    lv_obj_set_style_text_font(shint, &font_de_14, 0);
    lv_obj_align(shint, LV_ALIGN_CENTER, 0, 150);

    // --- display menu page (Screen timeout / Brightness / Back) ---
    s_dspPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_dspPage);
    lv_obj_set_size(s_dspPage, SCREEN_W, SCREEN_H); lv_obj_center(s_dspPage);
    lv_obj_clear_flag(s_dspPage, LV_OBJ_FLAG_SCROLLABLE);
    {
        lv_obj_t *dtitle = lv_label_create(s_dspPage);
        lv_label_set_text(dtitle, tr("Display", "Anzeige"));
        lv_obj_set_style_text_color(dtitle, C_DIM, 0);
        lv_obj_set_style_text_font(dtitle, &font_de_16, 0);
        lv_obj_align(dtitle, LV_ALIGN_CENTER, 0, -110);
        reg_hint(dtitle);
        s_dspHl = lv_obj_create(s_dspPage);
        style_highlight(s_dspHl);
        for (int i = 0; i < DSP_COUNT; ++i) {
            s_dspItems[i] = lv_label_create(s_dspPage);
            lv_label_set_text(s_dspItems[i], "");
            // Font, opacity, position: wheel_layout(), called from refresh_display().
        }
        lv_obj_t *dhint = lv_label_create(s_dspPage);
        lv_label_set_text(dhint, tr("turn to choose, push to select", "drehen zum Wählen, drücken zum Öffnen"));
        lv_obj_set_style_text_color(dhint, C_GREY, 0);
        lv_obj_set_style_text_font(dhint, &font_de_14, 0);
        lv_obj_align(dhint, LV_ALIGN_CENTER, 0, 150);
        reg_hint(dhint);
    }

    // --- sound menu page (Radar / Chime / Volume / Back) ---
    s_sndPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_sndPage);
    lv_obj_set_size(s_sndPage, SCREEN_W, SCREEN_H); lv_obj_center(s_sndPage);
    lv_obj_clear_flag(s_sndPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *sndtitle = lv_label_create(s_sndPage);
    lv_label_set_text(sndtitle, tr("Sound", "Ton"));
    lv_obj_set_style_text_color(sndtitle, C_DIM, 0);
    lv_obj_set_style_text_font(sndtitle, &font_de_16, 0);
    lv_obj_align(sndtitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(sndtitle);
    s_sndHl = lv_obj_create(s_sndPage);
    style_highlight(s_sndHl);
    for (int i = 0; i < SND_COUNT; ++i) {
        s_sndItems[i] = lv_label_create(s_sndPage);
        lv_label_set_text(s_sndItems[i], "");
        // Font, opacity, position: wheel_layout(), called from refresh_sound().
    }
    lv_obj_t *sndhint = lv_label_create(s_sndPage);
    lv_label_set_text(sndhint, tr("turn to choose, push to toggle", "drehen zum Wählen, drücken zum Umschalten"));
    lv_obj_set_style_text_color(sndhint, C_GREY, 0);
    lv_obj_set_style_text_font(sndhint, &font_de_14, 0);
    lv_obj_align(sndhint, LV_ALIGN_CENTER, 0, 150);

    // --- chime picker page (Sound > Chime sound) ---
    s_chimeSelPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_chimeSelPage);
    lv_obj_set_size(s_chimeSelPage, SCREEN_W, SCREEN_H); lv_obj_center(s_chimeSelPage);
    lv_obj_clear_flag(s_chimeSelPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *chimetitle = lv_label_create(s_chimeSelPage);
    lv_label_set_text(chimetitle, tr("Chime sound", "Klang"));
    lv_obj_set_style_text_color(chimetitle, C_DIM, 0);
    lv_obj_set_style_text_font(chimetitle, &font_de_16, 0);
    lv_obj_align(chimetitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(chimetitle);
    s_chimeSelHl = lv_obj_create(s_chimeSelPage);
    style_highlight(s_chimeSelHl);
    for (int i = 0; i < CHIME_UI_MAX + 1; ++i) {
        s_chimeSelItems[i] = lv_label_create(s_chimeSelPage);
        lv_label_set_text(s_chimeSelItems[i], "");
        // Font, opacity, position: wheel_layout(), called from refresh_chimeSelect().
    }
    lv_obj_t *chimehint = lv_label_create(s_chimeSelPage);
    lv_label_set_text(chimehint, tr("turn to preview, push to select", "drehen zum Anhören, drücken zum Wählen"));
    lv_obj_set_style_text_color(chimehint, C_GREY, 0);
    lv_obj_set_style_text_font(chimehint, &font_de_14, 0);
    lv_obj_align(chimehint, LV_ALIGN_CENTER, 0, 150);
    reg_hint(chimehint);

    // --- theme picker page (Display > Theme) ---
    s_themeSelPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_themeSelPage);
    lv_obj_set_size(s_themeSelPage, SCREEN_W, SCREEN_H); lv_obj_center(s_themeSelPage);
    lv_obj_clear_flag(s_themeSelPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *themetitle = lv_label_create(s_themeSelPage);
    lv_label_set_text(themetitle, tr("Theme", "Design"));
    lv_obj_set_style_text_color(themetitle, C_DIM, 0);
    lv_obj_set_style_text_font(themetitle, &font_de_16, 0);
    lv_obj_align(themetitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(themetitle);
    s_themeSelHl = lv_obj_create(s_themeSelPage);
    style_highlight(s_themeSelHl);
    for (int i = 0; i < APP_THEME_COUNT + 1; ++i) {
        s_themeSelItems[i] = lv_label_create(s_themeSelPage);
        lv_label_set_text(s_themeSelItems[i], "");
        // Font, opacity, position: wheel_layout(), called from refresh_themeSelect().
    }
    lv_obj_t *themehint = lv_label_create(s_themeSelPage);
    lv_label_set_text(themehint, tr("turn to browse, push to select", "drehen zum Blättern, drücken zum Wählen"));
    lv_obj_set_style_text_color(themehint, C_GREY, 0);
    lv_obj_set_style_text_font(themehint, &font_de_14, 0);
    lv_obj_align(themehint, LV_ALIGN_CENTER, 0, 150);
    reg_hint(themehint);

    // --- theme restart notice (Display > Theme > pick one) ---
    // Reuses the picker's own background/ink so it reads as one continuous flow (pick ->
    // notice -> reboot) instead of a jarring color flash right before the screen blanks.
    s_themeNoticePage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_themeNoticePage);
    lv_obj_set_size(s_themeNoticePage, SCREEN_W, SCREEN_H); lv_obj_center(s_themeNoticePage);
    lv_obj_set_style_bg_color(s_themeNoticePage, C_BG, 0);
    lv_obj_set_style_bg_opa(s_themeNoticePage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_themeNoticePage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *noticeMsg = lv_label_create(s_themeNoticePage);
    s_noticeMsg = noticeMsg;
    lv_label_set_text(noticeMsg, tr("The IronOrb will now\nrestart under the\nnew theme.", "Der IronOrb startet jetzt\nmit dem neuen\nDesign neu."));
    lv_obj_set_style_text_align(noticeMsg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(noticeMsg, C_WHITE, 0);
    lv_obj_set_style_text_font(noticeMsg, &font_de_20, 0);
    lv_obj_center(noticeMsg);

    // --- design picker page (top-level Design item) — same shape as the theme
    // picker above, sized for theme_select::MAX_THEMES installed slugs + Back
    // instead of a fixed APP_THEME_COUNT. Labels are set in refresh_designSelect().
    s_designPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_designPage);
    lv_obj_set_size(s_designPage, SCREEN_W, SCREEN_H); lv_obj_center(s_designPage);
    lv_obj_clear_flag(s_designPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *designtitle = lv_label_create(s_designPage);
    lv_label_set_text(designtitle, tr("Theme", "Design"));
    lv_obj_set_style_text_color(designtitle, C_DIM, 0);
    lv_obj_set_style_text_font(designtitle, &font_de_16, 0);
    lv_obj_align(designtitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(designtitle);
    s_designHl = lv_obj_create(s_designPage);
    style_highlight(s_designHl);
    for (int i = 0; i < theme_select::MAX_THEMES + 1; ++i) {
        s_designItems[i] = lv_label_create(s_designPage);
        lv_label_set_text(s_designItems[i], "");
        // Font, opacity, position: wheel_layout(), called from refresh_designSelect().
    }
    lv_obj_t *designhint = lv_label_create(s_designPage);
    lv_label_set_text(designhint, tr("turn to browse, push to select", "drehen zum Blättern, drücken zum Wählen"));
    lv_obj_set_style_text_color(designhint, C_GREY, 0);
    lv_obj_set_style_text_font(designhint, &font_de_14, 0);
    lv_obj_align(designhint, LV_ALIGN_CENTER, 0, 150);
    reg_hint(designhint);

    // --- design restart notice (Design > pick one) ---
    // Reuses the picker's own background/ink so it reads as one continuous flow (pick ->
    // notice -> reboot) instead of a jarring color flash right before the screen blanks.
    s_designNoticePage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_designNoticePage);
    lv_obj_set_size(s_designNoticePage, SCREEN_W, SCREEN_H); lv_obj_center(s_designNoticePage);
    lv_obj_set_style_bg_color(s_designNoticePage, C_BG, 0);
    lv_obj_set_style_bg_opa(s_designNoticePage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_designNoticePage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *designNoticeMsg = lv_label_create(s_designNoticePage);
    lv_label_set_text(designNoticeMsg, tr("The IronOrb will now\nrestart under the\nnew design.", "Der IronOrb startet jetzt\nmit dem neuen\nDesign neu."));
    lv_obj_set_style_text_align(designNoticeMsg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(designNoticeMsg, C_WHITE, 0);
    lv_obj_set_style_text_font(designNoticeMsg, &font_de_20, 0);
    lv_obj_center(designNoticeMsg);

    // --- range menu page (Flight Tracker display range cycle / Back) ---
    s_rangePage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_rangePage);
    lv_obj_set_size(s_rangePage, SCREEN_W, SCREEN_H); lv_obj_center(s_rangePage);
    lv_obj_clear_flag(s_rangePage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *rangetitle = lv_label_create(s_rangePage);
    lv_label_set_text(rangetitle, tr("Range", "Reichweite"));
    lv_obj_set_style_text_color(rangetitle, C_DIM, 0);
    lv_obj_set_style_text_font(rangetitle, &font_de_16, 0);
    lv_obj_align(rangetitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(rangetitle);
    s_rangeHl = lv_obj_create(s_rangePage);
    style_highlight(s_rangeHl);
    for (int i = 0; i < RNG_COUNT; ++i) {
        s_rangeItems[i] = lv_label_create(s_rangePage);
        lv_label_set_text(s_rangeItems[i], "");
        // Font, opacity, position: wheel_layout(), called from refresh_range().
    }
    lv_obj_t *rangehint = lv_label_create(s_rangePage);
    lv_label_set_text(rangehint, tr("push to cycle how far the scope sees", "drücken: wie weit das Radar sieht"));
    lv_obj_set_style_text_color(rangehint, C_GREY, 0);
    lv_obj_set_style_text_font(rangehint, &font_de_14, 0);
    lv_obj_align(rangehint, LV_ALIGN_CENTER, 0, 122);

    // --- Livestream page (Stream URL / Show app / Back) ---
    s_strPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_strPage);
    lv_obj_set_size(s_strPage, SCREEN_W, SCREEN_H); lv_obj_center(s_strPage);
    lv_obj_clear_flag(s_strPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *strtitle = lv_label_create(s_strPage);
    lv_label_set_text(strtitle, "Livestream");
    lv_obj_set_style_text_color(strtitle, C_DIM, 0);
    lv_obj_set_style_text_font(strtitle, &font_de_16, 0);
    lv_obj_align(strtitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(strtitle);
    s_strHl = lv_obj_create(s_strPage);
    style_highlight(s_strHl);
    for (int i = 0; i < STR_COUNT; ++i) {
        s_strItems[i] = lv_label_create(s_strPage);
        lv_label_set_text(s_strItems[i], "");
    }

    // --- Apps page: one row per app, ON/OFF, and Back ---
    s_satPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_satPage);
    lv_obj_set_size(s_satPage, SCREEN_W, SCREEN_H); lv_obj_center(s_satPage);
    lv_obj_clear_flag(s_satPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *sattitle = lv_label_create(s_satPage);
    lv_label_set_text(sattitle, "Apps");
    lv_obj_set_style_text_color(sattitle, C_DIM, 0);
    lv_obj_set_style_text_font(sattitle, &font_de_16, 0);
    lv_obj_align(sattitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(sattitle);
    s_satHl = lv_obj_create(s_satPage);
    style_highlight(s_satHl);
    for (int i = 0; i < APPS_ROWS_MAX; ++i) {
        s_satItems[i] = lv_label_create(s_satPage);
        lv_label_set_text(s_satItems[i], "");
    }
    s_satNote = lv_label_create(s_satPage);
    lv_label_set_text(s_satNote, "");
    lv_obj_set_style_text_font(s_satNote, &font_de_14, 0);
    lv_obj_align(s_satNote, LV_ALIGN_CENTER, 0, 124);

    // --- MeshCore page (Show app / Back, and where the node is chosen) ---
    s_mshPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_mshPage);
    lv_obj_set_size(s_mshPage, SCREEN_W, SCREEN_H); lv_obj_center(s_mshPage);
    lv_obj_clear_flag(s_mshPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *mshtitle = lv_label_create(s_mshPage);
    lv_label_set_text(mshtitle, "MeshCore");
    lv_obj_set_style_text_color(mshtitle, C_DIM, 0);
    lv_obj_set_style_text_font(mshtitle, &font_de_16, 0);
    lv_obj_align(mshtitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(mshtitle);
    // The node is 64 hex characters, which nobody should spell with a knob: it is set in a
    // browser, and this says where. Not reg_hint(): under a theme the stock hints are hidden,
    // and this one was, so a themed Orb never said where the node is set.
    s_mshState = lv_label_create(s_mshPage);
    lv_label_set_text(s_mshState, "");
    lv_label_set_long_mode(s_mshState, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_mshState, 320);
    lv_obj_set_style_text_align(s_mshState, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(s_mshState, C_DIM, 0);
    lv_obj_set_style_text_font(s_mshState, &font_de_16, 0);
    lv_obj_align(s_mshState, LV_ALIGN_CENTER, 0, -98);
    lv_obj_t *mshhint = s_mshHow = lv_label_create(s_mshPage);
    lv_label_set_text(mshhint, tr("Set the node in a browser:\ntheorb.local/meshcore\nor the IronOrb's IP address /meshcore",
                                  "Knoten im Browser eintragen:\ntheorb.local/meshcore\noder IP-Adresse des IronOrbs /meshcore"));
    lv_obj_set_style_text_align(mshhint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(mshhint, C_DIM, 0);
    lv_obj_set_style_text_font(mshhint, &font_de_14, 0);
    lv_obj_align(mshhint, LV_ALIGN_CENTER, 0, 124);
    s_mshHl = lv_obj_create(s_mshPage);
    style_highlight(s_mshHl);
    for (int i = 0; i < MSH_COUNT; ++i) {
        s_mshItems[i] = lv_label_create(s_mshPage);
        lv_label_set_text(s_mshItems[i], "");
    }

    // --- Podcast notice page: what is set, and where to set it ---
    // A feed address is a long URL, which nobody should spell with a knob, so this page does
    // not take one. It says what is set and how to set it, and Back is its only row.
    s_pcnPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_pcnPage);
    lv_obj_set_size(s_pcnPage, SCREEN_W, SCREEN_H); lv_obj_center(s_pcnPage);
    lv_obj_clear_flag(s_pcnPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *pcntitle = lv_label_create(s_pcnPage);
    lv_label_set_text(pcntitle, tr("Podcast notice", "Podcast-Hinweis"));
    lv_obj_set_style_text_color(pcntitle, C_DIM, 0);
    lv_obj_set_style_text_font(pcntitle, &font_de_16, 0);
    lv_obj_align(pcntitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(pcntitle);
    s_pcnState = lv_label_create(s_pcnPage);
    lv_label_set_text(s_pcnState, "");
    lv_label_set_long_mode(s_pcnState, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_pcnState, 320);
    lv_obj_set_style_text_align(s_pcnState, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(s_pcnState, C_DIM, 0);
    lv_obj_set_style_text_font(s_pcnState, &font_de_16, 0);
    // Between the title (-122) and the row above the selection (-66 on the stock wheel), and
    // the instructions below the row under it, so neither lands on a row whichever is chosen.
    lv_obj_align(s_pcnState, LV_ALIGN_CENTER, 0, -98);
    // Not reg_hint(): the stock hints are hidden under a theme, and on a themed Orb this page
    // then showed nothing but Back (found on the owner's Adventsring, 2.36.0 before release).
    lv_obj_t *pcnhint = s_pcnHow = lv_label_create(s_pcnPage);
    lv_label_set_text(pcnhint, tr("Set the feed (RSS) in a browser:\ntheorb.local/podcast\nor the IronOrb's IP address /podcast",
                                  "Feed (RSS) im Browser eintragen:\ntheorb.local/podcast\noder IP-Adresse des IronOrbs /podcast"));
    lv_obj_set_style_text_align(pcnhint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(pcnhint, C_DIM, 0);
    lv_obj_set_style_text_font(pcnhint, &font_de_14, 0);
    lv_obj_align(pcnhint, LV_ALIGN_CENTER, 0, 124);
    s_pcnHl = lv_obj_create(s_pcnPage);
    style_highlight(s_pcnHl);
    for (int i = 0; i < PCN_COUNT; ++i) {
        s_pcnItems[i] = lv_label_create(s_pcnPage);
        lv_label_set_text(s_pcnItems[i], "");
    }

    // --- Check for update: what is installed, what GitHub has, where to install it ---
    // Installing is done in a browser on a PC over USB (update_check.h says why), so this page
    // says where, and its one action is to ask GitHub again now.
    s_updPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_updPage);
    lv_obj_set_size(s_updPage, SCREEN_W, SCREEN_H); lv_obj_center(s_updPage);
    lv_obj_clear_flag(s_updPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *updtitle = lv_label_create(s_updPage);
    lv_label_set_text(updtitle, tr("Firmware", "Firmware"));
    lv_obj_set_style_text_color(updtitle, C_DIM, 0);
    lv_obj_set_style_text_font(updtitle, &font_de_16, 0);
    lv_obj_align(updtitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(updtitle);
    s_updState = lv_label_create(s_updPage);              // not reg_hint(): see the podcast page
    lv_label_set_text(s_updState, "");
    lv_label_set_long_mode(s_updState, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_updState, 320);
    lv_obj_set_style_text_align(s_updState, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(s_updState, C_DIM, 0);
    lv_obj_set_style_text_font(s_updState, &font_de_16, 0);
    lv_obj_align(s_updState, LV_ALIGN_CENTER, 0, -98);
    s_updHow = lv_label_create(s_updPage);
    lv_label_set_text(s_updHow, "");
    lv_obj_set_style_text_align(s_updHow, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(s_updHow, C_DIM, 0);
    lv_obj_set_style_text_font(s_updHow, &font_de_14, 0);
    lv_obj_align(s_updHow, LV_ALIGN_CENTER, 0, 124);
    s_updHl = lv_obj_create(s_updPage);
    style_highlight(s_updHl);
    for (int i = 0; i < UPD_COUNT; ++i) {
        s_updItems[i] = lv_label_create(s_updPage);
        lv_label_set_text(s_updItems[i], "");
    }

    // --- Alarm page: on/off, the time, Back ---
    s_almPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_almPage);
    lv_obj_set_size(s_almPage, SCREEN_W, SCREEN_H); lv_obj_center(s_almPage);
    lv_obj_clear_flag(s_almPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *almtitle = lv_label_create(s_almPage);
    lv_label_set_text(almtitle, tr("Alarm", "Wecker"));
    lv_obj_set_style_text_color(almtitle, C_DIM, 0);
    lv_obj_set_style_text_font(almtitle, &font_de_16, 0);
    lv_obj_align(almtitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(almtitle);
    s_almHl = lv_obj_create(s_almPage);
    style_highlight(s_almHl);
    for (int i = 0; i < ALM_COUNT; ++i) {
        s_almItems[i] = lv_label_create(s_almPage);
        lv_label_set_text(s_almItems[i], "");
    }

    // --- Info page: firmware and IP large above the row, the rest below it, Back ---
    s_infPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_infPage);
    lv_obj_set_size(s_infPage, SCREEN_W, SCREEN_H); lv_obj_center(s_infPage);
    lv_obj_clear_flag(s_infPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *inftitle = lv_label_create(s_infPage);
    lv_label_set_text(inftitle, "Info");
    lv_obj_set_style_text_color(inftitle, C_DIM, 0);
    lv_obj_set_style_text_font(inftitle, &font_de_16, 0);
    lv_obj_align(inftitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(inftitle);
    s_infTop = lv_label_create(s_infPage);                // not reg_hint(): see the podcast page
    lv_label_set_text(s_infTop, "");
    lv_obj_set_style_text_align(s_infTop, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_infTop, &font_de_22, 0);
    lv_obj_set_style_text_line_space(s_infTop, 4, 0);
    lv_obj_align(s_infTop, LV_ALIGN_CENTER, 0, -66);
    s_infBottom = lv_label_create(s_infPage);
    lv_label_set_text(s_infBottom, "");
    lv_label_set_long_mode(s_infBottom, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_infBottom, 330);
    lv_obj_set_style_text_align(s_infBottom, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_infBottom, &font_de_16, 0);
    lv_obj_set_style_text_line_space(s_infBottom, 3, 0);
    lv_obj_align(s_infBottom, LV_ALIGN_CENTER, 0, 82);
    // The data credits, which lived on Settings > About until it left the list (2.46.1). OSM's
    // ODbL wants its credit where somebody can find it, and a theme cannot switch this one off.
    lv_obj_t *infcred = s_infCred = lv_label_create(s_infPage);
    // The same words as the splash (splash_lines.cpp); these fonts carry no copyright sign.
    lv_label_set_text(infcred, tr("Aircraft: adsb.lol / adsb.fi\nMap data: OpenStreetMap contributors",
                                  "Flugdaten: adsb.lol / adsb.fi\nKartendaten: OpenStreetMap-Mitwirkende"));
    lv_obj_set_style_text_align(infcred, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(infcred, C_DIM, 0);
    lv_obj_set_style_text_font(infcred, &font_de_12, 0);
    lv_obj_align(infcred, LV_ALIGN_CENTER, 0, 152);
    s_infHl = lv_obj_create(s_infPage);
    style_highlight(s_infHl);
    for (int i = 0; i < INF_COUNT; ++i) {
        s_infItems[i] = lv_label_create(s_infPage);
        lv_label_set_text(s_infItems[i], "");
    }

    // --- language page (English / Deutsch / Back) ---
    s_langPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_langPage);
    lv_obj_set_size(s_langPage, SCREEN_W, SCREEN_H); lv_obj_center(s_langPage);
    lv_obj_clear_flag(s_langPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *langtitle = lv_label_create(s_langPage);
    lv_label_set_text(langtitle, "Language / Sprache");
    lv_obj_set_style_text_color(langtitle, C_DIM, 0);
    lv_obj_set_style_text_font(langtitle, &font_de_16, 0);
    lv_obj_align(langtitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(langtitle);
    s_langHl = lv_obj_create(s_langPage);
    style_highlight(s_langHl);
    for (int i = 0; i < LNG_COUNT; ++i) {
        s_langItems[i] = lv_label_create(s_langPage);
        lv_label_set_text(s_langItems[i], "");
    }

    // --- units menu page (Auto/Metric/Imperial cycle / Back) ---
    s_unitsPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_unitsPage);
    lv_obj_set_size(s_unitsPage, SCREEN_W, SCREEN_H); lv_obj_center(s_unitsPage);
    lv_obj_clear_flag(s_unitsPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *unitstitle = lv_label_create(s_unitsPage);
    lv_label_set_text(unitstitle, tr("Units", "Einheiten"));
    lv_obj_set_style_text_color(unitstitle, C_DIM, 0);
    lv_obj_set_style_text_font(unitstitle, &font_de_16, 0);
    lv_obj_align(unitstitle, LV_ALIGN_CENTER, 0, -122);
    reg_hint(unitstitle);
    s_unitsHl = lv_obj_create(s_unitsPage);
    style_highlight(s_unitsHl);
    for (int i = 0; i < UNIT_COUNT; ++i) {
        s_unitsItems[i] = lv_label_create(s_unitsPage);
        lv_label_set_text(s_unitsItems[i], "");
        // Font, opacity, position: wheel_layout(), called from refresh_units().
    }
    lv_obj_t *unitshint = lv_label_create(s_unitsPage);
    lv_label_set_text(unitshint, tr("push to cycle Auto / Metric / Imperial", "drücken: Auto / Metrisch / Imperial"));
    lv_obj_set_style_text_color(unitshint, C_GREY, 0);
    lv_obj_set_style_text_font(unitshint, &font_de_14, 0);
    lv_obj_align(unitshint, LV_ALIGN_CENTER, 0, 150);

    // --- volume page ---
    s_volPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_volPage);
    lv_obj_set_size(s_volPage, SCREEN_W, SCREEN_H); lv_obj_center(s_volPage);
    lv_obj_clear_flag(s_volPage, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *vlabel = lv_label_create(s_volPage);
    lv_label_set_text(vlabel, tr("Volume", "Lautstärke"));
    lv_obj_set_style_text_color(vlabel, C_WHITE, 0);
    lv_obj_set_style_text_font(vlabel, &font_de_20, 0);
    lv_obj_align(vlabel, LV_ALIGN_CENTER, 0, -70);
    lv_obj_t *vtrack = lv_obj_create(s_volPage);
    lv_obj_remove_style_all(vtrack);
    lv_obj_set_size(vtrack, 240, 18);
    lv_obj_set_style_radius(vtrack, 9, 0);
    lv_obj_set_style_bg_color(vtrack, C_TRACK, 0);
    lv_obj_set_style_bg_opa(vtrack, LV_OPA_COVER, 0);
    lv_obj_clear_flag(vtrack, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(vtrack, LV_ALIGN_CENTER, 0, 0);
    s_volFill = lv_obj_create(vtrack);
    lv_obj_remove_style_all(s_volFill);
    lv_obj_set_size(s_volFill, 120, 14);
    lv_obj_set_style_radius(s_volFill, 7, 0);
    lv_obj_set_style_bg_color(s_volFill, C_ACCENT, 0);
    lv_obj_set_style_bg_opa(s_volFill, LV_OPA_COVER, 0);
    lv_obj_align(s_volFill, LV_ALIGN_LEFT_MID, 2, 0);
    s_volPct = lv_label_create(s_volPage);
    lv_label_set_text(s_volPct, "--%");
    lv_obj_set_style_text_color(s_volPct, C_WHITE, 0);
    lv_obj_set_style_text_font(s_volPct, &font_de_20, 0);
    lv_obj_align(s_volPct, LV_ALIGN_CENTER, 0, 50);
    lv_obj_t *vhint = lv_label_create(s_volPage);
    lv_label_set_text(vhint, tr("turn to adjust, push to test", "drehen zum Einstellen, drücken zum Testen"));
    lv_obj_set_style_text_color(vhint, C_GREY, 0);
    lv_obj_set_style_text_font(vhint, &font_de_14, 0);
    lv_obj_align(vhint, LV_ALIGN_CENTER, 0, 110);

    // --- About page: the boot splash image, push anywhere to return ---
    s_aboutPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_aboutPage);
    // Explicit opaque backing, same defensive reasoning as s_resetPage below:
    // this page is meant to be a full-screen splash with nothing else visible,
    // unlike every other sub-page (see the comment above s_screen's own bg),
    // which deliberately stay transparent so the shared Settings backdrop
    // shows through. Without this, the persistent "SETTINGS" header label
    // (drawn directly on s_screen, never hidden by show_page()) showed
    // through whenever the splash image didn't land as a perfectly opaque
    // pixel-for-pixel 466x466 cover.
    lv_obj_set_style_bg_color(s_aboutPage, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_aboutPage, LV_OPA_COVER, 0);
    lv_obj_set_size(s_aboutPage, SCREEN_W, SCREEN_H); lv_obj_center(s_aboutPage);
    lv_obj_clear_flag(s_aboutPage, LV_OBJ_FLAG_SCROLLABLE);
    s_aboutImg = lv_img_create(s_aboutPage);
    lv_obj_center(s_aboutImg);

    // The version, the config address and the data credits are drawn by splash_lines on
    // entry, from splash_style.json. They were three labels nailed here at CENTER +120,
    // +152 and +186; the compiled defaults in theme_style::Splash are those same offsets,
    // so a theme that says nothing about them is unchanged.

    // --- Reset confirm: warning + push-to-confirm/turn-to-cancel, same red as the
    // other destructive-action warning (main.cpp's g_holdWarning) ---
    s_resetPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_resetPage);
    lv_obj_set_size(s_resetPage, SCREEN_W, SCREEN_H); lv_obj_center(s_resetPage);
    lv_obj_set_style_bg_color(s_resetPage, lv_color_hex(0x3A0000), 0);
    lv_obj_set_style_bg_opa(s_resetPage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_resetPage, LV_OBJ_FLAG_SCROLLABLE);
    {
        lv_obj_t *warn = lv_label_create(s_resetPage);
        lv_label_set_text(warn, tr("This erases Wi-Fi and\nall saved settings.", "Das löscht das WLAN und\nalle Einstellungen."));
        lv_obj_set_style_text_color(warn, lv_color_white(), 0);
        lv_obj_set_style_text_font(warn, &font_de_20, 0);
        lv_obj_set_style_text_align(warn, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(warn, LV_ALIGN_CENTER, 0, -30);

        lv_obj_t *action = lv_label_create(s_resetPage);
        lv_label_set_text(action, tr("push to confirm\nturn to cancel", "drücken zum Bestätigen\ndrehen zum Abbrechen"));
        lv_obj_set_style_text_color(action, lv_color_hex(0xFFB2B2), 0);
        lv_obj_set_style_text_font(action, &font_de_16, 0);
        lv_obj_set_style_text_align(action, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(action, LV_ALIGN_CENTER, 0, 40);
    }

    // --- WiFi: scrolling network list (same look as the main menu) ---
    s_wifiListPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_wifiListPage);
    lv_obj_set_size(s_wifiListPage, SCREEN_W, SCREEN_H); lv_obj_center(s_wifiListPage);
    // Its own opaque ground. remove_style_all leaves a page transparent, which is why the
    // theme's plate was still showing through the setup path after the text was fixed.
    lv_obj_set_style_bg_color(s_wifiListPage, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_wifiListPage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_wifiListPage, LV_OBJ_FLAG_SCROLLABLE);
    {
        lv_obj_t *wtitle = lv_label_create(s_wifiListPage);
        lv_label_set_text(wtitle, tr("WiFi", "WLAN"));
        lv_obj_set_style_text_color(wtitle, C_DIM, 0);
        lv_obj_set_style_text_font(wtitle, &font_de_20, 0);
        lv_obj_align(wtitle, LV_ALIGN_CENTER, 0, -122);   // below the persistent "SETTINGS" header

        s_wifiHl = lv_obj_create(s_wifiListPage);
        lv_obj_remove_style_all(s_wifiHl);
        lv_obj_set_size(s_wifiHl, 320, 40);
        lv_obj_set_style_radius(s_wifiHl, 10, 0);
        lv_obj_set_style_bg_color(s_wifiHl, C_HL, 0);
        lv_obj_set_style_bg_opa(s_wifiHl, LV_OPA_COVER, 0);
        for (int r = 0; r < WIFI_VISIBLE; ++r) {
            s_wifiRows[r] = lv_label_create(s_wifiListPage);
            lv_label_set_text(s_wifiRows[r], "");
            lv_label_set_long_mode(s_wifiRows[r], LV_LABEL_LONG_DOT);
            lv_obj_set_width(s_wifiRows[r], 300);
            lv_obj_set_style_text_align(s_wifiRows[r], LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_font(s_wifiRows[r], &font_de_26, 0);
            // Only the selected row ever scrolls (set per-refresh below), so a resting
            // screen stays still. Width is bounded so LVGL knows when to start.
            lv_obj_set_width(s_wifiRows[r], 400);
            lv_obj_align(s_wifiRows[r], LV_ALIGN_CENTER, 0, -(WIFI_VISIBLE - 1) * WIFI_ROW_DY / 2 + r * WIFI_ROW_DY);
        }
        s_wifiListHint = lv_label_create(s_wifiListPage);
        lv_label_set_text(s_wifiListHint, "");
        lv_obj_set_style_text_color(s_wifiListHint, C_GREY, 0);
        lv_obj_set_style_text_font(s_wifiListHint, &font_de_14, 0);
        lv_obj_align(s_wifiListHint, LV_ALIGN_CENTER, 0, 150);
    }

    // --- WiFi: password entry (character strip, same as the city search) ---
    s_wifiPassPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_wifiPassPage);
    lv_obj_set_size(s_wifiPassPage, SCREEN_W, SCREEN_H); lv_obj_center(s_wifiPassPage);
    // Its own opaque ground. remove_style_all leaves a page transparent, which is why the
    // theme's plate was still showing through the setup path after the text was fixed.
    lv_obj_set_style_bg_color(s_wifiPassPage, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_wifiPassPage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_wifiPassPage, LV_OBJ_FLAG_SCROLLABLE);
    {
        s_wifiPassTitle = lv_label_create(s_wifiPassPage);
        lv_label_set_text(s_wifiPassTitle, tr("Password", "Passwort"));
        lv_label_set_long_mode(s_wifiPassTitle, LV_LABEL_LONG_DOT);
        lv_obj_set_width(s_wifiPassTitle, 300);
        lv_obj_set_style_text_color(s_wifiPassTitle, C_DIM, 0);
        lv_obj_set_style_text_font(s_wifiPassTitle, &font_de_16, 0);
        lv_obj_set_style_text_align(s_wifiPassTitle, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(s_wifiPassTitle, LV_ALIGN_CENTER, 0, -118);   // below the "SETTINGS" header

        s_passText = lv_label_create(s_wifiPassPage);
        lv_label_set_text(s_passText, tr("(enter password)", "(Passwort eingeben)"));
        lv_label_set_long_mode(s_passText, LV_LABEL_LONG_DOT);
        lv_obj_set_width(s_passText, 320);
        lv_obj_set_style_text_align(s_passText, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(s_passText, C_WHITE, 0);
        lv_obj_set_style_text_font(s_passText, &font_de_20, 0);
        lv_obj_align(s_passText, LV_ALIGN_CENTER, 0, -70);

        for (int k = 0; k < 7; ++k) {
            s_wkStrip[k] = lv_label_create(s_wifiPassPage);
            lv_label_set_text(s_wkStrip[k], "");
            lv_obj_set_style_text_color(s_wkStrip[k], C_GREY, 0);
            lv_obj_set_style_text_font(s_wkStrip[k], &font_de_18, 0);
            lv_obj_align(s_wkStrip[k], LV_ALIGN_CENTER, (k - 3) * 48, 20);
        }
        s_wifiPassHint = lv_label_create(s_wifiPassPage);
        lv_label_set_text(s_wifiPassHint, // Names Back as well as OK. The old wording listed only OK, which is the same
        // discoverability gap the Back key was added to close — a way out nobody is told
        // about is a way out nobody finds.
        tr("turn to a key, push to enter it\nOK connects, Back returns", "zur Taste drehen, drücken zum Eingeben\nOK verbindet, Zurück bricht ab"));
        lv_obj_set_style_text_align(s_wifiPassHint, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(s_wifiPassHint, C_GREY, 0);
        lv_obj_set_style_text_font(s_wifiPassHint, &font_de_14, 0);
        lv_obj_align(s_wifiPassHint, LV_ALIGN_CENTER, 0, 120);
    }

    // --- WiFi: connect status page ---
    s_wifiStatusPage = lv_obj_create(s_screen);
    lv_obj_remove_style_all(s_wifiStatusPage);
    lv_obj_set_size(s_wifiStatusPage, SCREEN_W, SCREEN_H); lv_obj_center(s_wifiStatusPage);
    // Its own opaque ground. remove_style_all leaves a page transparent, which is why the
    // theme's plate was still showing through the setup path after the text was fixed.
    lv_obj_set_style_bg_color(s_wifiStatusPage, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_wifiStatusPage, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_wifiStatusPage, LV_OBJ_FLAG_SCROLLABLE);
    {
        s_wifiStatusLbl = lv_label_create(s_wifiStatusPage);
        lv_label_set_text(s_wifiStatusLbl, "");
        lv_obj_set_style_text_color(s_wifiStatusLbl, C_WHITE, 0);
        lv_obj_set_style_text_font(s_wifiStatusLbl, &font_de_20, 0);
        lv_obj_set_style_text_align(s_wifiStatusLbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(s_wifiStatusLbl, LV_ALIGN_CENTER, 0, -20);

        s_wifiStatusHint = lv_label_create(s_wifiStatusPage);
        lv_label_set_text(s_wifiStatusHint, "");
        lv_obj_set_style_text_color(s_wifiStatusHint, C_GREY, 0);
        lv_obj_set_style_text_font(s_wifiStatusHint, &font_de_14, 0);
        lv_obj_set_style_text_align(s_wifiStatusHint, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(s_wifiStatusHint, LV_ALIGN_CENTER, 0, 90);
    }

    // First boot: seed the recents list so "Recent cities" starts populated.
    {
        char   tn[RECENTS_MAX][40];
        double tla[RECENTS_MAX], tlo[RECENTS_MAX];
        if (host_recents_get(tn, tla, tlo, RECENTS_MAX) == 0)
            for (int i = SEED_COUNT - 1; i >= 0; --i)      // reversed so SEED_CITIES[0] lands on top
                host_recents_add(SEED_CITIES[i].name, SEED_CITIES[i].lat, SEED_CITIES[i].lon);
    }

    // The shared wheel-text canvas — created after every sub-page (so it's the
    // topmost child, on top of whichever page's own now-invisible labels) but
    // before the CRT/glass overlay below, so scanlines/glass still sit over
    // the text like a real screen, matching every other custom compositor's
    // background -> content -> overlay order.
    settings_text::init(s_screen);

    // CRT + glass on top of everything — created last, after every sub-page
    // above, so it's the topmost child of s_screen regardless of which page is
    // currently shown (same background -> content -> overlay order the other
    // custom compositors use).
    // Glass likewise built on entry, not at boot (see settings_art_acquire()).

    s_bri = host_get_brightness();
    show_page(MODE_MENU);
    lv_timer_create(search_tick, 200, nullptr);
    lv_timer_create(wifi_tick, 300, nullptr);
}

lv_obj_t *settingsview::screen() { return s_screen; }

// Called once from main.cpp's setup() when the device booted with the "needs WiFi
// setup" flag set (fresh out of the box, or just after a Reset) — jumps straight past
// the main menu into the WiFi list with a first-run prompt instead of the usual hint.
// UX-024. `alsoNeedsWifi` chains the two notices rather than letting one hide the other: a
// device out of the box with neither card nor network is missing two things and should say
// both, in the order they have to be fixed. The card comes first because it is the one that
// needs somebody to go and find a physical object.
void settingsview::openNoSdCardNotice(bool alsoNeedsWifi) {
    s_pendingWifiSetup = alsoNeedsWifi;
    s_sel = ITEM_WIFI;
    show_page(MODE_NO_SDCARD);
}

void settingsview::openWifiSetupPrompt() {
    // The choice screen first, not the scan. Both paths lead somewhere that works, and the
    // on-device one is pre-selected so the default is still a single press — see the
    // FB_LABELS block above for why this screen is allowed to ask at all.
    //
    // s_firstBootPrompt is set when the on-device row is taken rather than here, because it
    // is what swaps the WiFi list's hint text and the list is no longer where this lands.
    s_sel   = ITEM_WIFI;
    s_fbSel = FB_ONDEVICE;
    show_page(MODE_FIRSTBOOT);
}

// Called once from main.cpp's setup() right after a Launch Kit push leaves a
// custom splash active — jumps straight to the About page, which holds the same
// splash art up indefinitely (push the knob to leave) instead of the normal boot
// splash's 2s-then-fade, so a just-pushed design stays on screen to look at.
const char *settingsview::designRowText(int i) {
    if (s_mode != MODE_DESIGN_SELECT || i < 0 || i >= design_item_count()) return nullptr;
    return lv_label_get_text(s_designItems[i]);
}

// The search keyboard, for the self-test. searchType() puts the ring on the key carrying
// `c` and presses it through the same handler a knob press reaches, so the test exercises
// the real dispatch rather than a copy of it.
const char *settingsview::searchKeys() { return KEYS; }

const char *settingsview::searchType(char c) {
    const char *at = strchr(KEYS, c);
    if (!at) return s_str;
    s_mode  = MODE_SEARCH;
    s_kbIdx = (int)(at - KEYS);
    settingsview::onPress();
    return s_str;
}

void settingsview::openLocationPage() {
    s_sel = ITEM_LOCATION;
    s_lmSel = 0;
    show_page(MODE_LOCATION);
}

// nullptr when the line is hidden, which is the state an Orb is in when it was handed
// coordinates and never told what they mean. Reading the label rather than calling
// host_location_name() again is the point: this asserts what is ON THE GLASS.
const char *settingsview::locCityText() {
    if (!s_lmCity || lv_obj_has_flag(s_lmCity, LV_OBJ_FLAG_HIDDEN)) return nullptr;
    return lv_label_get_text(s_lmCity);
}

void settingsview::openAboutPage() {
    s_sel = DEFAULT_SEL;
    show_page(MODE_ABOUT);
}

// Called from the host's status loop. Stored rather than drawn immediately: the About
// page is usually hidden, and the loop runs far more often than anyone opens it.
void settingsview::setHomeCoords(double lat, double lon, bool set) {
    if (set) snprintf(s_homeCoords, sizeof(s_homeCoords), "%.5f, %.5f", lat, lon);
    else     s_homeCoords[0] = '\0';
    if (s_mode == MODE_LOCATION) refresh_locmenu();
}

void settingsview::setNetInfo(const char *line) {
    if (!line) return;
    snprintf(s_netInfo, sizeof(s_netInfo), "%s", line);
    if (s_mode == MODE_ABOUT) splash_lines::setNetwork(s_netInfo);
}
