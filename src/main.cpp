// The Orb OS — entry point / glue. SKELETON: TODOs mark what to implement.
// Order of work is in CLAUDE.md (milestones). Bring up the Waveshare demo first.
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <vector>
#include <map>
#include "config.h"
#include "aircraft.h"
#include "geo.h"
#include "adsb_client.h"
#include "route.h"
#include "route_client.h"
#include "photo.h"
#include "photo_client.h"
#include "weather.h"
#include "weather_client.h"
#include "wx_radar.h"
#include "wx_radar_client.h"
#include "cloud_image.h"
#include "cloud_image_client.h"
#include "radar_view.h"
#include "radar_sprite.h"   // radar_sprite_release() — Flight Tracker's onExit
#include "custom_radar.h"             // CUSTOM_HAS_RADAR — a Launch Kit push changes the Flight Tracker knob's behavior
#include "ui.h"
#include "app_theme.h"
#include "theme_select.h"  // which Launch Kit theme (of however many are on the SD card) is active
#include "theme_art.h"     // pre-baked RGB565 art in flash: no SD read, no decode, no PSRAM
#include "theme_font.h"    // per-theme fonts, loaded from that same partition
#include "update_ui.h"     // on-screen "updating…" status, so mid-update never looks like broken
#include "orb_link.h"
#include "theme_pull.h"      // USB serial command channel: how a browser (Orb Studio) talks to this device
#include "custom_weld.h"   // CUSTOM_WELD_HASH — lets a push tell whether new firmware is needed
#include "orb_time.h"      // one honest read of the wall clock; NOT Arduino's retrying getLocalTime
#include "theme_style.h"   // per-theme app roster (theme_style::apps())
#include "clock_wind.h"    // the clock's virtual mainspring, THEME_CAPS 37
#include "wind_notice.h"   // ...and the panel that asks for it
#include "podcast.h"       // a new episode of the chosen podcast, on the glass until answered
#include "radio.h"         // internet radio (2.47.0): stations from theorb.local/radio
#include "radio_view.h"
#include "strom_view.h"     // "Stromnetz" (2.48.0): Germany's grid, frequency, load and generation
#include "drucker.h"
#include "drucker_view.h"
#include "aktien_view.h"    // "Aktien" (3.1.0): up to four shares, funds or indices
#include "tibber.h"         // Strompreis from the owner's Tibber contract (3.6.0)
#include "road_maps.h"      // fetches the road map for this place (3.4.0)
#include "quick_menu.h"     // a finger resting on the glass (3.4.0)
#include "wx_relief.h"      // the land's contour lines under the weather map (3.3.0)
#include "preis_view.h"     // "Strompreis" (2.48.0): today's household power price where the Orb stands
#include "alarm.h"         // the alarm clock (2.46.0): daily, to the quarter hour, answered with OK
#include "update_check.h"  // is there a newer firmware on GitHub (installed from a PC, over USB)
#include "theme_audio.h"   // sounds a theme brings with it: wind.pcm, chime.pcm
#include "chime_library.h" // every chime on the device, from flash and from every theme
#include "display.h"                  // M0: CO5300 + LVGL bring-up
#include "lv_psram_alloc.h"            // OrbLvPsramScope, for building Settings in PSRAM
extern "C" { volatile int orb_lv_psram_scope = 0; }   // declared in lv_psram_alloc.h
#include "imu_qmi8658.h"             // face-down sleep
#include "battery.h"                 // AXP2101 battery gauge
#include "rtc_pcf85063.h"            // PCF85063 RTC (offline clock + date)
#include "audio.h"                   // ES8311 alert pings
#include "lang.h"                    // English / Deutsch: read first in setup(), tr() everywhere
#include "net_fetch.h"               // the city search streams into PSRAM
#include "knob.h"                    // rotary encoder on the 8-pin header
#include "app_shell.h"               // "channel changer": knob flips between apps
#include "input_router.h"            // shared knob->app_shell routing (device + sim)
#include "page_slide.h"               // the page follows the finger, under a lit rim
#include "touch_swipe.h"             // sideways swipe on the glass (TOUCH_SWIPE_ENABLED)
#include "forecast_view.h"           // "Vorhersage", the forecast dial (FORECAST_ENABLED)
#include "mesh_view.h"               // "MeshCore": the owner's repeater and its neighbours (MESH_ENABLED)
#include "sat_view.h"                // "Satelliten": ISS, Tiangong, Hubble, Webb (SAT_ENABLED)
#include "globe_view.h"              // "Erde", the globe with the real sun (GLOBE_ENABLED)
#include "diag_log.h"                // RTC-memory event ring buffer, survives a reboot
#include "sdcard.h"                  // microSD (TF) slot, SPI mode
#include "roads_sd.h"                // worldwide roads read off the SD card
#include "clock_view.h"              // clock app (app two)
#include "weather_view.h"           // animated weather-radar app (knob channel)
#include "settings_view.h"          // settings app (menu; captures the knob)
#include "custom_boot_target.h"       // CUSTOM_BOOT_TARGET — set by whichever Launch Kit push (clock/splash/radar) ran last
#include "custom_apps.h"              // CUSTOM_APP_* — which apps a theme flash includes in the menu
#include "spycam_view.h"             // Spy Cam: looping "security camera" flip-book
#include "livecam_view.h"            // Livestream: a network camera, URL set on the device
#include "intel_view.h"
#include "ticker_view.h"
#include "ticker.h"              // world headlines, read through the gateway
#include <set>                       // audio: track which contacts are in range
#include <string>
#include <WiFiManager.h>             // captive portal
#if __has_include("secrets.h")
#include "secrets.h"                 // optional, gitignored: DEV_WIFI_SSID / DEV_WIFI_PASS
#endif
#include <esp_task_wdt.h>           // the loop watch at the end of setup()
#include <Preferences.h>            // NVS (persist theme/settings)
#include <time.h>                   // NTP/RTC clock + date
#include <WebServer.h>              // configuration web page
#include <ESPmDNS.h>                // http://theorb.local
// Wireless firmware update (ArduinoOTA + the browser upload page). Needs a second app
// partition to write the incoming image into, and partitions_16MB_themeart.csv gives
// that 6.25 MB to pre-baked theme art instead. Flip this and the partition table
// together, never one alone: with no OTA partition present the code below would compile
// and run but fail at the first write, which is worse than not offering it.
#define ORB_OTA_ENABLED 0
#if ORB_OTA_ENABLED
#include <ArduinoOTA.h>             // OTA firmware update over WiFi (PlatformIO/espota)
#include <Update.h>                 // browser OTA: self-flash an uploaded .bin
#endif
#include <esp_system.h>             // esp_reset_reason() for /health
#include <SD.h>                     // /sdput: write theme files straight to the microSD
#include <esp_heap_caps.h>          // largest-free-block metric (heap health)
#include <esp_wifi.h>               // WiFi driver control (reset must survive the reboot)
#include <nvs.h>                    // erase the driver's "nvs.net80211" namespace (WiFi reset)

// ---- shared state ----
static std::vector<Aircraft> g_aircraft;      // latest snapshot: g_acTable, flattened, every poll
static std::map<std::string, Aircraft> g_acTable;   // hex -> last known fix. Upserted, never wholesale
                                                     // replaced, so one missed poll dims a contact
                                                     // instead of deleting it. See applyPolledAircraft().
static SemaphoreHandle_t     g_ac_mutex;      // guards g_aircraft
// Handles captured at creation, purely so /taskmem can ask each task how much of its own
// stack it has ever come within of using (uxTaskGetStackHighWaterMark). Phase 0 of the
// 2026-08-22 memory investigation: before trimming anything, find out who is actually
// holding the internal RAM that ADS-B polling needs.
static TaskHandle_t          g_adsbTaskHandle = nullptr;
// What the network task is doing, and since when (millis). Set before every step that waits
// on the network; read by loop() for the [memdbg] line and the stuck check (net_watch()).
// On 2026-11-26 the owner's Orb had fetched nothing for an unknown time, flight radar and
// weather radar both, while the screen ran on: the network task had stopped somewhere and
// nothing on the device could say where.
static volatile const char  *g_netStage   = "start";
static volatile uint32_t     g_netStageAt = 0;
static inline void net_stage(const char *what) { g_netStage = what; g_netStageAt = millis(); }
static TaskHandle_t          g_audioTaskHandle = nullptr;
static volatile bool         g_acDirty = false; // set when a new snapshot is ready
static AdsbClient            g_adsb;
static RadarSettings         g_settings;
static WiFiManager           g_wm;
static int                   g_brightnessDay = BRIGHTNESS_DEFAULT;   // user brightness (web/NVS)
static int                   g_volume = 60;                          // alert volume 0..100 (web/NVS)
static bool                  g_muted  = false;                       // mute alert pings
static int                   g_chimeIdx = 0;                         // selected chime (Settings/NVS)
static bool                  g_soundRadar = false;                   // on-device: radar pings on/off
static bool                  g_specialAlert = true;                  // Settings > Sound > Special alert
static volatile bool          g_flightOn = true;                      // Settings > Apps: no background feed while the Flight Radar is off
// Night mode (Settings > Display): 0 off, 1 by the clock (from g_nightFrom to g_nightTo, in
// whole hours, 22-07 unless the owner set other hours, 2.43.0), 2 always. While it is active
// the panel runs at half the owner's brightness and the speaker is silent.
static int                   g_nightMode = 0;
static bool                  g_nightActive = false;
static constexpr int         NIGHT_FROM_DEFAULT = 22, NIGHT_TO_DEFAULT = 7;
static int                   g_nightFrom = NIGHT_FROM_DEFAULT, g_nightTo = NIGHT_TO_DEFAULT;
static bool                  g_soundChime = false;                   // on-device: top-of-hour clock chime
static int                   g_alertMode = 2;                        // 0=off 1=emergencies 2=new+emergencies (web/NVS)
static float                 g_proximityKm = 0.0f;                   // proximity alert radius, km (0=off) (web/NVS)
static uint32_t              g_idleDimMs = IDLE_DIM_MS;              // dim after this idle time (0 = never)
static uint16_t              g_autoPageMin = 0;                      // Settings > Display > Auto page (0 = off)
static uint32_t              g_lastHandMs  = 0;                      // last knob or touch input, for Auto page
static bool                  g_showSweep = true;                     // rotating sweep line on/off (web/NVS)
static int                   g_units = 0;                            // 0=Aviation 1=Metric 2=Imperial (web/NVS)
static int                   g_wxUnits = 0;                          // Weather app only: 0=Auto 1=Metric 2=Imperial (Settings/NVS)
// The weather app's two requests to the network task, which owns the frame buffers.
//
// The UI never allocates or frees them. It says "I have been opened" and "I have been
// closed", and the task acts on that between fetches, when it knows it is not writing into
// them. Freeing from the UI thread hung the device inside a minute: a decode already in
// flight kept writing into memory that had just been handed back.
static volatile bool         g_wxOpened   = false;
static volatile bool         g_wxClosed   = false;
static int                   g_wxZoomTier = 0;                       // Weather map range: 0=50mi 1=100mi (Settings/NVS)
static volatile bool         g_wxZoomChanged = false;                // set on cycle so adsb_task refetches immediately
static bool                  g_showAirports = true;                  // airport markers on/off (web/NVS)
static bool                  g_hideGround   = false;                 // skip on-ground aircraft in the feed (web/NVS)
static int                   g_minAltFt     = 0;                     // only show aircraft above this altitude, ft (0 = off) (web/NVS)
static int                   g_deadZonePx   = 0;                     // ignore aircraft inside this many px of scope center (0 = off) (pushed design)
static bool                  g_milOnly      = false;                 // only show military-flagged aircraft (web/NVS)
static bool                  g_acClass      = true;                  // aircraft drawn by size class (web/NVS "acclass"), radar_view.cpp
// Has a real location ever been established on this device? (NVS "locSet")
//
// Read by core 0 to decide whether polling the aircraft feed is worth doing at all, and by
// the status tick to tell the Flight Tracker whether it can honestly draw a sky. False on a
// fresh or factory-reset device until either the network lookup succeeds or the owner picks
// somewhere in Settings. Without it there was no difference between a device that had never
// located itself and one legitimately sitting on the compiled default, so a failed lookup
// showed the default's sky with the same confidence as a real fix.
static volatile bool         g_locationSet  = false;
// Has this boot already asked the network where it is? One attempt per boot: a network that
// refuses the lookup will keep refusing it, and the owner can always pick a place in
// Settings. File scope rather than a static inside loop() so host_location_reset() below can
// set it — without that, clearing locSet over the debug channel would fire the retry on the
// very next tick and the state under test would last about a second.
static bool                  g_locateTried  = false;
static int                   g_rotation = 0;                         // clockwise display rotation, 0..359° (web/NVS)
static int                   g_trailLen = 2;                         // aircraft trails 0=off 1=short 2=med 3=long (web/NVS)
static int                   g_maxAc = 12;                           // max aircraft drawn on the scope (web/NVS)
static bool                  g_bigText = false;                      // accessibility: large fonts (web/NVS, applied at boot)
static volatile bool         g_onBattery = false;                    // discharging (set on core 1, read on core 0)
static bool                  g_rtcSynced = false;                    // RTC written from NTP this session?
static std::vector<Aircraft> g_snap;                                 // last snapshot (instant re-render on zoom)
static volatile bool         g_requery = false;                      // range changed -> adsb_task re-begins
// Diagnostic override for the ADS-B poll interval (0 = use the compiled default). Exists
// because the poll is the biggest periodic work on the device and the prime suspect for a
// periodic frame hitch: proving that by changing one number live beats one flash per guess.
static volatile uint32_t     g_pollOverrideMs = 0;
// Set from the web /rdbg AND from the cable (orb_link "poll"). The cable matters: the whole
// point of this investigation is a device whose memory is too low to serve its own web page,
// which is precisely when the WiFi route to these controls stops existing.
void host_set_poll_override(uint32_t ms) { g_pollOverrideMs = ms; }
uint32_t host_get_poll_override() { return g_pollOverrideMs; }
static float                 g_requeryKm = 0.0f;
static volatile bool         g_feedOk = true;                        // ADS-B feed healthy? (HUD warning)
// Flight Tracker is the only consumer of ADS-B data, but adsb_task used to poll it
// every 2s regardless of which app was on screen. Each poll opens a fresh TLS
// session (WiFiClientSecure), and mbedTLS's handshake buffers come from internal
// RAM, not PSRAM — dozens of alloc/free cycles a minute fragment that heap even
// while the user is sitting on Clock or the menu. Set true only while Flight
// Tracker is the entered app (radar_show_home_custom / radar_exit_release_style).
static volatile bool         g_radarViewActive = false;
static volatile uint32_t     g_lastFeedOkMs = 0;                     // millis() of the last good poll (HUD staleness)

static volatile uint32_t     g_rebootAtMs = 0;
// /theme?slug=... — applied from loop() rather than the request handler, because
// theme_select::set() reboots and would cut the HTTP reply off mid-flight.
static String                g_pendingSlug;
static volatile uint32_t     g_applySlugAtMs = 0;                       // !=0: reboot when millis() reaches it (clean start after WiFi config)
static String                g_tz = TZ_STR;                          // POSIX timezone (web-configurable, NVS); applied via configTzTime
// Where g_tz came from, saved beside it as "tzSrc" by tz_store(), the only writer. LEGACY means
// a zone saved before 2.33.6, which never said. See tz_store() for why this has to be known.
enum : uint8_t { TZ_SRC_LEGACY = 0, TZ_SRC_LOCATED = 1, TZ_SRC_HOME = 2, TZ_SRC_CHOSEN = 3 };
static uint8_t               g_tzSrc = TZ_SRC_LEGACY;
// The name of wherever the Orb is, as the person who set it would say it ("Leeds, Utah").
// Beside g_tz because it is loaded in the same block and for the same reason: both are what
// a position MEANS rather than the position itself. Empty until something names it, which is
// the honest state for a device handed bare coordinates. THEME_CAPS 54.
static String                g_locName;
static volatile bool         g_weatherDirty = false;
// The network task's reconnect loop stands down until this millis() while Settings > WiFi
// scans; see host_wifi_scan_start(). Written by the UI task, read by the network task.
static volatile uint32_t     g_wifiScanHoldUntil = 0;
static volatile bool         g_wifiScanPausedAuto = false;   // auto-reconnect is off for a scan; put it back
// The hold is also renewed for as long as any Settings > WiFi page is open (list, password,
// connecting): see host_wifi_settings_hold(). Typing a password with the knob takes minutes,
// and the network task's own search for known networks used to run every 20 s meanwhile,
// sharing the driver's one scan buffer with Settings and keeping the radio "connecting" to a
// network that is not there, so the join that followed was refused or misjudged (2026-12-11).
static bool wifi_settings_holding() { return (int32_t)(millis() - g_wifiScanHoldUntil) < 0; }
void host_wifi_settings_hold() {
    const uint32_t until = millis() + 3000UL;   // renewed every 300 ms by Settings' tick
    if ((int32_t)(until - g_wifiScanHoldUntil) > 0) g_wifiScanHoldUntil = until;
}
// Why the station last dropped, as the driver said it (wifi_err_reason_t; 0 = none yet).
static volatile uint8_t      g_wifiLastReason = 0;
// The same, but only for drops of the network a join from Settings (or the cable, or the web)
// is trying, so the reason shown for a failed join is that network's. The old network goes on
// dropping with "no AP found" while the new one is being joined, and its reason used to be
// read as the new join's: the join was failed 0.4 s after it began, before the new network
// had answered at all, and shown as "No answer" (bench, 2026-12-11).
static volatile uint8_t      g_wifiJoinReason = 0;
// The station associated with the network being joined since the join began (password taken),
// whether or not an address followed. Tells "no IP from DHCP" apart from "never got in".
static volatile bool         g_wifiAssociated = false;
static volatile bool         g_wxRadarDirty = false;
static volatile bool         g_wxAnimDirty = false;      // new Weather app: frame set ready
static volatile bool         g_cloudImageDirty = false;
static volatile bool         g_intelDirty = false;      // headlines: a fresh set is in the store
static volatile bool         g_tickerDirty = false;     // quotes: a fresh set is in the store

// Web-selectable time zones (label + POSIX TZ). The <option> value is the index; the save
// handler maps it back to the POSIX string stored in NVS and used by configTzTime at boot.
// (Index avoids putting POSIX strings with '<>' / ',' into HTML attributes.)
// offMin = standard (winter) UTC offset in minutes; dst = 1 if the zone observes DST.
// The web page uses these to auto-pick the visitor's zone from their browser clock.
static const struct { const char *label; const char *tz; int offMin; int dst; } TZOPTS[] = {
    {"UTC",                      "UTC0",                              0, 0},
    {"London / Lisbon",          "GMT0BST,M3.5.0/1,M10.5.0",          0, 1},
    {"Madrid / Paris / Berlin",  "CET-1CEST,M3.5.0,M10.5.0/3",       60, 1},
    {"Athens / Helsinki",        "EET-2EEST,M3.5.0/3,M10.5.0/4",     120, 1},
    {"New York (US Eastern)",    "EST5EDT,M3.2.0,M11.1.0",          -300, 1},
    {"Chicago (US Central)",     "CST6CDT,M3.2.0,M11.1.0",          -360, 1},
    {"Denver (US Mountain)",     "MST7MDT,M3.2.0,M11.1.0",          -420, 1},
    {"Phoenix (Arizona)",        "MST7",                            -420, 0},
    {"Los Angeles (US Pacific)", "PST8PDT,M3.2.0,M11.1.0",          -480, 1},
    {"Anchorage (Alaska)",       "AKST9AKDT,M3.2.0,M11.1.0",        -540, 1},
    {"Honolulu (Hawaii)",        "HST10",                           -600, 0},
    {"Argentina / Brazil (E)",   "<-03>3",                          -180, 0},
    {"India (IST)",              "<+0530>-5:30",                     330, 0},
    {"China / Singapore",        "<+08>-8",                          480, 0},
    {"Japan / Korea",            "JST-9",                            540, 0},
    {"Sydney (AU Eastern)",      "AEST-10AEDT,M10.1.0,M4.1.0/3",     600, 1},
    {"Auckland (NZ)",            "NZST-12NZDT,M9.5.0,M4.1.0/3",      720, 1},
};
static const int TZOPTS_N = sizeof(TZOPTS) / sizeof(TZOPTS[0]);

// ---- The clock's summer and winter time -----------------------------------------------------
//
// Locating the Orb (IP lookup, Orb Studio) can only store the UTC offset of the moment,
// "<+02>-2" in a German summer, because neither says which rules apply. That clock then stays
// an hour off from the last Sunday in October until it is located again; an owner saw it on
// the morning of the change (2026-10-25). The weather request already names the home's zone
// ("Europe/Berlin", timezone=auto), so each forecast upgrades such a fixed offset to the
// zone's real rules. A zone chosen on the web page is never touched: those all carry their
// rules already, and the bare offsets there (UTC, Arizona, India...) were chosen on purpose.
//
// Only zones that change their clocks are listed. Everything else keeps its fixed offset,
// which for a zone without summer time is simply right.
static const char *posix_tz_for_iana(const char *z) {
    if (!z || !*z) return nullptr;
    static const char *const EU_WET = "WET0WEST,M3.5.0/1,M10.5.0";
    static const char *const EU_UK  = "GMT0BST,M3.5.0/1,M10.5.0";
    static const char *const EU_CET = "CET-1CEST,M3.5.0,M10.5.0/3";
    static const char *const EU_EET = "EET-2EEST,M3.5.0/3,M10.5.0/4";
    static const char *const US_E = "EST5EDT,M3.2.0,M11.1.0",  *const US_C = "CST6CDT,M3.2.0,M11.1.0";
    static const char *const US_M = "MST7MDT,M3.2.0,M11.1.0",  *const US_P = "PST8PDT,M3.2.0,M11.1.0";
    static const char *const US_AK = "AKST9AKDT,M3.2.0,M11.1.0", *const CA_AT = "AST4ADT,M3.2.0,M11.1.0";
    static const char *const AU_E = "AEST-10AEDT,M10.1.0,M4.1.0/3", *const AU_C = "ACST-9:30ACDT,M10.1.0,M4.1.0/3";
    static const char *const NZ = "NZST-12NZDT,M9.5.0,M4.1.0/3";
    static const struct { const char *name; const char *tz; } ZONES[] = {
        {"Europe/London", EU_UK}, {"Europe/Guernsey", EU_UK}, {"Europe/Jersey", EU_UK},
        {"Europe/Isle_of_Man", EU_UK}, {"Europe/Dublin", "GMT0IST,M3.5.0/1,M10.5.0"},
        {"Europe/Lisbon", EU_WET}, {"Atlantic/Canary", EU_WET}, {"Atlantic/Madeira", EU_WET},
        {"Atlantic/Faroe", EU_WET},
        {"Europe/Helsinki", EU_EET}, {"Europe/Mariehamn", EU_EET}, {"Europe/Tallinn", EU_EET},
        {"Europe/Riga", EU_EET}, {"Europe/Vilnius", EU_EET}, {"Europe/Kyiv", EU_EET},
        {"Europe/Kiev", EU_EET}, {"Europe/Uzhgorod", EU_EET}, {"Europe/Zaporozhye", EU_EET},
        {"Europe/Bucharest", EU_EET}, {"Europe/Sofia", EU_EET}, {"Europe/Athens", EU_EET},
        {"Europe/Nicosia", EU_EET}, {"Asia/Nicosia", EU_EET}, {"Asia/Famagusta", EU_EET},
        {"Europe/Chisinau", "EET-2EEST,M3.5.0,M10.5.0/3"},
        // No summer time any more: the fixed offset is right, so no rule.
        {"Europe/Moscow", nullptr}, {"Europe/Minsk", nullptr}, {"Europe/Istanbul", nullptr},
        {"Europe/Kaliningrad", nullptr}, {"Europe/Samara", nullptr}, {"Europe/Volgograd", nullptr},
        {"Europe/Saratov", nullptr}, {"Europe/Ulyanovsk", nullptr}, {"Europe/Astrakhan", nullptr},
        {"Europe/Kirov", nullptr}, {"Europe/Simferopol", nullptr},
        {"Africa/Ceuta", EU_CET}, {"Arctic/Longyearbyen", EU_CET},
        {"America/New_York", US_E}, {"America/Detroit", US_E}, {"America/Toronto", US_E},
        {"America/Nassau", US_E}, {"America/Iqaluit", US_E}, {"America/Grand_Turk", US_E},
        {"America/Indiana/Knox", US_C}, {"America/Indiana/Tell_City", US_C},
        {"America/Chicago", US_C}, {"America/Winnipeg", US_C}, {"America/Menominee", US_C},
        {"America/Matamoros", US_C}, {"America/Rankin_Inlet", US_C}, {"America/Resolute", US_C},
        {"America/Denver", US_M}, {"America/Boise", US_M}, {"America/Edmonton", US_M},
        {"America/Cambridge_Bay", US_M}, {"America/Inuvik", US_M}, {"America/Ciudad_Juarez", US_M},
        {"America/Los_Angeles", US_P}, {"America/Vancouver", US_P}, {"America/Tijuana", US_P},
        {"America/Anchorage", US_AK}, {"America/Juneau", US_AK}, {"America/Sitka", US_AK},
        {"America/Nome", US_AK}, {"America/Yakutat", US_AK}, {"America/Metlakatla", US_AK},
        {"America/Halifax", CA_AT}, {"America/Glace_Bay", CA_AT}, {"America/Moncton", CA_AT},
        {"America/Goose_Bay", CA_AT}, {"America/Thule", CA_AT}, {"Atlantic/Bermuda", CA_AT},
        {"America/St_Johns", "NST3:30NDT,M3.2.0,M11.1.0"},
        {"Australia/Sydney", AU_E}, {"Australia/Melbourne", AU_E}, {"Australia/Hobart", AU_E},
        {"Australia/Canberra", AU_E}, {"Australia/ACT", AU_E}, {"Australia/NSW", AU_E},
        {"Australia/Victoria", AU_E}, {"Australia/Tasmania", AU_E},
        {"Australia/Adelaide", AU_C}, {"Australia/Broken_Hill", AU_C},
        {"Pacific/Auckland", NZ}, {"Antarctica/McMurdo", NZ},
    };
    for (const auto &e : ZONES) if (!strcmp(z, e.name)) return e.tz;
    if (!strncmp(z, "America/Indiana/", 16) || !strncmp(z, "America/Kentucky/", 17)) return US_E;
    if (!strncmp(z, "America/North_Dakota/", 21)) return US_C;
    if (!strncmp(z, "Europe/", 7)) return EU_CET;   // the rest of Europe is Central European Time
    return nullptr;
}

// THE way the time zone is saved: every writer comes through here, so the zone and where it
// came from can never be saved apart. Knowing the source is what lets loadSettings() and
// tz_follow_home() tell an owner's choice from a guess. Without it, a migration inherited
// from upstream turned the correct Berlin rule back into the Arizona default at every boot,
// because upstream's old default had been that same string (found 2026-10-25, the morning
// the clocks went back). The caller opens and closes `p`.
static void tz_store(Preferences &p, const char *tz, uint8_t src) {
    p.putString("tz", tz);
    p.putUChar("tzSrc", src);
    g_tz = tz;
    g_tzSrc = src;
}

// Called with each forecast (network task). Follows the home's zone unless the owner chose
// one on the web page: it replaces the factory default, a bare offset from locating, and its
// own earlier answer when the home has moved. A bare offset chosen on the web page stays.
static void tz_follow_home(const char *iana) {
    if (g_tzSrc == TZ_SRC_CHOSEN) return;
    if (g_tzSrc == TZ_SRC_LEGACY && !g_tz.startsWith("<") && g_tz != TZ_STR) return;   // an old choice
    const char *rule = posix_tz_for_iana(iana);
    if (!rule || g_tz == rule) return;
    Serial.printf("[tz] %s: %s -> %s\n", iana, g_tz.c_str(), rule);
    Preferences p;
    p.begin("capsuleradar", false);
    tz_store(p, rule, TZ_SRC_HOME);
    p.end();
    setenv("TZ", g_tz.c_str(), 1);
    tzset();
    const time_t now = time(nullptr);
    struct tm lt; localtime_r(&now, &lt);
    Serial.printf("[tz] local time now %02d:%02d %s\n", lt.tm_hour, lt.tm_min, lt.tm_isdst > 0 ? "(summer time)" : "");
}

// Upsert this poll's contacts into the persistent table, drop what has aged past
// AC_HARD_EXPIRE_MS, then hand the render side a flat snapshot of everything left.
//
// This is the whole fix for a contact vanishing the instant one poll misses it (routine
// ADS-B reception gaps, not a fault): the table only ever adds and refreshes entries here,
// it never wipes one because THIS poll happened not to mention it. An entry that goes
// unmentioned simply keeps its last known fix and its lastUpdateMs stops advancing, which
// is what lets radar_view.cpp read its age and dim it. Called under g_ac_mutex.
static void applyPolledAircraft(std::vector<Aircraft> &fresh, uint32_t nowMs) {
    for (Aircraft &ac : fresh) {
        ac.lastUpdateMs = nowMs;              // one clock for "when main.cpp last heard this",
        g_acTable[std::string(ac.hex.c_str())] = ac;   // independent of anything adsb_client stamped
    }
    for (auto it = g_acTable.begin(); it != g_acTable.end(); ) {
        it = (nowMs - it->second.lastUpdateMs > AC_HARD_EXPIRE_MS) ? g_acTable.erase(it) : std::next(it);
    }
    g_aircraft.clear();
    g_aircraft.reserve(g_acTable.size());
    for (auto &kv : g_acTable) g_aircraft.push_back(kv.second);
}

// ---- networking task (core 0): fetch + parse, never touches the display ----
static bool wifi_roam_to_known();     // below, with the other WiFi credential code
static void wifi_known_note_link();
static void geocode_service();         // below, with the city search
static void adsb_task(void*) {
    std::vector<Aircraft> fresh;
    bool wasConnected = false;
    uint32_t lastPoll = 0;
    uint32_t adsbBackoffMs = 0;                // extra delay after feed failures (exponential, 30s cap)
    uint32_t nextWeatherAt = UINT32_MAX;       // armed five seconds after WiFi connects
    uint32_t nextWxRadarAt = UINT32_MAX;
    int      wxFailStreak = 0;                 // failed cycles in a row, for the quick retries below
    int      wxFillIdx = WX_RADAR_FRAMES;      // which animation frame to fetch next (== FRAMES: idle)
    uint32_t wxGen = 0;                        // refresh generation, bumped each full loop
    uint32_t lastFeedOk = millis();          // self-heal: time of last good (or no-WiFi) poll
    // Has the feed EVER answered since this boot? The restart below is a recovery, and a
    // recovery needs something to recover to. If no poll has ever succeeded, restarting
    // cannot restore a working state that never existed; it just arrives back in the same
    // place twenty seconds later and tries again, forever. That is exactly what the Flight
    // Tracker was doing on 2026-08-22: rebooting every three minutes against a feed that was
    // refusing the request, which no restart was ever going to change.
    bool feedEverOk = false;
    bool wasRadarActive = false;
    for (;;) {
        net_stage("loop");
        const bool conn = (WiFi.status() == WL_CONNECTED);
        // Whether the theme has a Flight Tracker at all. A theme that hides it entirely has
        // no reachable screen and no reason to fetch. Whether anyone is LOOKING at it is a
        // separate question, answered below by g_radarViewActive, and it decides how often
        // the feed is asked: full rate on screen, and not at all otherwise (see below).
        const bool radarActive = theme_style::apps().flight;
        if (radarActive && !wasRadarActive) {
            // First tick after boot (or after a theme switch turns Flight Tracker back
            // on): poll right away and give the stuck-feed watchdog a fresh 180s window
            // rather than one dated from setup().
            lastPoll = 0;
            lastFeedOk = millis();
        }
        wasRadarActive = radarActive;

        // WIFI DOES NOT COME BACK BY ITSELF. WiFiManager's autoConnect runs once, at boot,
        // and nothing here ever tried again: this loop watched `conn` go false and then just
        // carried on asking a network it no longer had. Measured on the device 2026-08-23 —
        // four hours of uptime showing "No WiFi" with the router two metres away and the
        // credentials still saved, and it reconnected instantly the moment it was rebooted.
        //
        // A desk instrument has to survive its router restarting overnight without a person
        // power-cycling it, so: log the drop (previously silent, which is why this hid for so
        // long), then retry on a slow cadence. 20 s is unhurried enough not to thrash the
        // radio and quick enough that a blip costs one missed poll rather than a whole night.
        if (!conn && wasConnected) {
            Serial.println("[wifi] connection LOST");
            diag::log("wifi lost");
        }
        // The scan's hold is over: the SDK's own auto-reconnect goes back on, then the slow
        // retry below carries on as before.
        if (g_wifiScanPausedAuto && (int32_t)(millis() - g_wifiScanHoldUntil) >= 0) {
            g_wifiScanPausedAuto = false;
            WiFi.setAutoReconnect(true);
        }
        if (!conn && (int32_t)(millis() - g_wifiScanHoldUntil) >= 0) {   // not while a scan runs
            static uint32_t s_wifiRetryAt = 0;
            if (millis() - s_wifiRetryAt > 20000UL) {
                s_wifiRetryAt = millis();
                Serial.println("[wifi] disconnected — reconnecting");
                net_stage("wifi reconnect");
                if (!wifi_roam_to_known()) WiFi.reconnect();
            }
        }
        if (conn && !wasConnected) {
            // disable WiFi modem power-save: on a mains-powered desk gadget it just adds latency
            // and makes RSSI bounce (feed goes stale -> amber bars) even sitting next to the router.
            WiFi.setSleep(false);
            Serial.printf("[adsb] WiFi up, IP %s\n", WiFi.localIP().toString().c_str());
            wifi_known_note_link();   // the one place a network is remembered; see there
            Serial.printf("[wifi] access point %s, channel %d, %d dBm\n",
                          WiFi.BSSIDstr().c_str(), (int)WiFi.channel(), (int)WiFi.RSSI());
            diag::log("wifi up %s, signal %d dBm", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
            configTzTime(g_tz.c_str(), "pool.ntp.org", "time.nist.gov");  // local time (web-configurable TZ)
            Serial.println("[web] config: http://" ORB_MDNS_ADDR "/  (or the IP above)");
            nextWeatherAt = millis() + 5000UL; // let the first ADS-B poll complete before weather TLS
            nextWxRadarAt = millis() + 12000UL;
            // mDNS + OTA are started on core 1 (loop) to keep all mDNS use on one core
        }
        wasConnected = conn;
        // A feed outage is reported, not "recovered" by restarting the device. This used to
        // reboot once per power cycle after 180 s of failed polls, on the theory that the
        // internal heap had fragmented under TLS handshakes. The feeds have been plain HTTP
        // since 2026-08-17, so that theory no longer describes anything, and what the reboot
        // actually did was reset an Orb sitting on the CLOCK because a free public feed had
        // a bad three minutes (CanadianAvenger, 2026-09-16: "just had another reset"). A
        // desk clock does not restart itself over somebody else's server. If the link
        // itself is the problem the network task's own WiFi retry above handles it; if the
        // feed is, the scope says so and the backoff keeps asking politely.
        if (!conn || !radarActive) lastFeedOk = millis();
        else if (!feedEverOk) lastFeedOk = millis();
        else if (millis() - lastFeedOk > 180000UL) {
            lastFeedOk = millis();
            radar::setFeedNote("No aircraft feed\nStill trying\nEverything else still works");
            Serial.println("[adsb] no good poll for 180 s with WiFi up; staying up and retrying");
            diag::log("feed stuck 180s; staying up (heap %u)", (unsigned)ESP.getFreeHeap());
        }
        if (g_requery) {                          // display range changed (double-tap zoom)
            g_adsb.begin(g_settings.homeLat, g_settings.homeLon, g_requeryKm);
            g_requery = false;
            lastPoll = 0;                         // poll immediately at the new radius
        }
        geocode_service();                        // a city search from Settings, if one waits
        // A station playing has the network to itself: its TLS session holds the internal RAM
        // every other fetch would need, and the Radio app says the rest waits (radio.h). This
        // task reads the stream itself, on its own stack, which costs no internal RAM extra.
        if (conn && radio::busy()) {
            net_stage("radio");
            drucker::pause("the radio plays");
            radio::serviceNet([]() { net_stage("radio"); });
        }
        if (conn && !radio::busy()) {
            // The live aircraft feed is the primary job, so poll FIRST every cycle. That keeps
            // it refreshing even while the user taps around — a slow route/photo lookup (below)
            // can block this single network task, so it must never get ahead of the feed.
            const uint32_t nowMs = millis();
            // ONLY WHILE SOMEBODY CAN SEE IT. The feed used to be polled every ten seconds
            // for as long as the theme had a Flight Tracker, clock or no clock, all night:
            // thousands of requests a day to a free public service for data nobody looked
            // at, which CanadianAvenger measured off the serial line and rightly called
            // unfriendly. Now: the tracker on screen polls at the full rate, and off screen it
            // does not poll at all; opening it polls at once, and the "Loading aircraft"
            // notice covers that first second or two.
            //
            // This fork dropped the ten-minute once-a-minute keep-warm that followed leaving
            // the tracker. Its polls, and the kept-alive socket between them, cost internal
            // RAM that the Live Cam's stream needs: with the Cold War theme the largest free
            // block fell to 1.5 KB with both running. (The feed kept a socket open between polls
            // then; since 2.33.7 each poll opens and closes its own HTTPS session.)
            static bool s_wasOnScreen = false;
            const bool onScreen = g_radarViewActive;
            if (onScreen && !s_wasOnScreen) lastPoll = 0;      // just opened: ask now
            s_wasOnScreen = onScreen;
            // The special-aircraft alert promises any screen, and it learns about aircraft only
            // from this feed, which otherwise runs only while the tracker is up: off screen the
            // alert never fired (found in review, 2026-10-03). So with the alert on, the feed
            // also asks once a minute in the background, and gives the socket back after each
            // ask. Not while the Livestream plays, which needs that internal RAM itself.
#if LIVECAM_ENABLED
            const bool camOpen = app_shell::index() == app_shell::APP_LIVECAM;
#else
            const bool camOpen = false;
#endif
            const bool bgAlert = !onScreen && g_specialAlert && !camOpen && g_flightOn;
            const bool warm = onScreen || bgAlert;
            const uint32_t baseInterval =
                g_pollOverrideMs ? g_pollOverrideMs
              : g_onBattery      ? POLL_INTERVAL_BATTERY_MS
                                 : POLL_INTERVAL_MS;
            const uint32_t pollInterval = (onScreen ? baseInterval : SPECIAL_BG_POLL_MS) + adsbBackoffMs;
            // g_locationSet: no centre, no query. The coordinates are 0,0 until the network
            // lookup or Settings supplies a real one, and asking a free non-commercial API
            // every few seconds for the traffic over the Gulf of Guinea is a request nobody
            // wanted answered. The scope says "Location not set" meanwhile, so the silence
            // is explained rather than looking like a dead feed.
            if (radarActive && g_locationSet && warm && (lastPoll == 0 || nowMs - lastPoll >= pollInterval)) {  // aircraft feed, while it can be seen
                lastPoll = nowMs;
                static int failCount = 0;
                // poll() tries the fallback provider after a primary failure; keep the HUD
                // healthy through isolated misses and warn only after a sustained outage.
                // NO SYNTHESISED TRAFFIC. A real Orb shows the real sky, always.
                //
                // This used to fabricate eight aircraft whenever the active theme asked for
                // it, and the flag travelled INSIDE THE THEME FILE. That is the part that
                // made it indefensible rather than merely untidy: a theme is shared, so one
                // designer's debugging state became a stranger's device. Fly4Funn reported
                // his Orb full of SIM00x aircraft on 2026-09-27; he had never asked for
                // them, he had installed somebody else's theme. Panerai Punk was carrying
                // the flag in the library at the time.
                //
                // Zion, 2026-09-28: "on the real orb, it should always be real aircraft
                // traffic. There is never, ever a need for fake simulated air traffic."
                //
                // Orb Studio keeps the switch, because the reason for it is real: designing
                // a scope somewhere with no traffic overhead means nothing to design
                // against. But that is a question about a PREVIEW IN A BROWSER, and it is
                // answered there. Nothing about it reaches the card, and this device can no
                // longer invent an aircraft under any circumstances. A theme.json that still
                // carries the old flag is simply ignored, which is why the parse went too.
                net_stage("aircraft feed");
                const bool okPoll = g_adsb.poll(fresh);
                if (okPoll) {
                    Serial.printf("[adsb] fetched %u aircraft\n", (unsigned)fresh.size());
                    failCount = 0;
                    adsbBackoffMs = 0;                        // recovered: back to real-time polling
                    feedEverOk = true;                        // a restart now has a known-good state to return to
                    radar::setFeedNote(nullptr);              // back to the plain notice if it is somehow still up
                    g_feedOk = true;
                    const uint32_t receivedMs = millis();
                    lastFeedOk = receivedMs;
                    g_lastFeedOkMs = receivedMs;      // HUD: mark data as fresh

                    // Every poll upserts, empty or not: a poll that came back with nothing this
                    // cycle is not "the sky is empty," it is one sample, and the table already
                    // knows how to age a contact it did not hear about this time. See
                    // applyPolledAircraft() for the part that used to be a separate empty-poll
                    // grace timer — aging per contact made that timer's whole job redundant.
                    if (xSemaphoreTake(g_ac_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
                        applyPolledAircraft(fresh, receivedMs);
                        g_acDirty = true;
                        xSemaphoreGive(g_ac_mutex);
                    }
                } else if (g_adsb.lastWasRefused()) {
                    // The SERVER said no (4xx), which no amount of retrying changes. Two things
                    // follow, and both are the opposite of what the branch below does.
                    //
                    // Back off in minutes, not seconds: this is a rate limit, and the honest
                    // response to being told we ask too often is to ask far less often.
                    //
                    // And hold the watchdog off. lastFeedOk is pushed forward so the 180 s
                    // "feed stuck -> reboot" recovery cannot fire, because rebooting does not
                    // clear a rate limit; it just returns in twenty seconds and asks again,
                    // which is precisely how a temporary limit becomes a lasting one. That
                    // recovery exists for a fragmented heap, and this is not that.
                    if (++failCount >= 5) g_feedOk = false;
                    adsbBackoffMs = (adsbBackoffMs < 60000UL) ? 60000UL
                                  : (adsbBackoffMs < 300000UL) ? adsbBackoffMs * 2
                                                               : 300000UL;
                    lastFeedOk = millis();
                    // Say it on the dial too. The "Loading aircraft and location data" notice
                    // clears only when aircraft arrive, so a feed that never answers left it
                    // claiming to be loading for as long as the device was switched on.
                    radar::setFeedNote("No aircraft feed\nThe service is refusing requests\nTrying again in a few minutes");
                    Serial.printf("[adsb] refused by the feed (HTTP %d) — waiting ~%lus, not rebooting\n",
                                  g_adsb.refusedStatus(), (unsigned long)(adsbBackoffMs / 1000));
                } else {
                    if (++failCount >= 5) g_feedOk = false;   // sustained outage -> HUD warning
                    // A failed poll here is the TLS handshake starving on a fragmented internal
                    // heap (SSL -32512). Hammering both hosts only fragments it further and floods
                    // the log; backing off exponentially (2s -> 30s cap) lets the internal heap
                    // coalesce so a later handshake can allocate, and we snap straight back to
                    // real-time the instant a poll succeeds (see the success branch above).
                    adsbBackoffMs = (adsbBackoffMs == 0)     ? 2000UL
                                  : (adsbBackoffMs < 15000UL) ? adsbBackoffMs * 2
                                                              : 30000UL;
                    Serial.printf("[adsb] poll failed (backing off ~%lus)\n",
                                  (unsigned long)(adsbBackoffMs / 1000));
                }
            }
            // Forecasts change slowly. Fetch only after the live ADS-B poll has had priority.
            if ((int32_t)(nowMs - nextWeatherAt) >= 0) {
                Serial.printf("[weather] fetching %.5f, %.5f...\n",
                              g_settings.homeLat, g_settings.homeLon);
                WeatherSnapshot forecast;
                net_stage("weather");
                if (weather_fetch(g_settings.homeLat, g_settings.homeLon, forecast)) {
                    tz_follow_home(forecast.tz);   // summer time, if the zone is still a bare offset
                    weather_store(forecast);
                    g_weatherDirty = true;
                    nextWeatherAt = millis() + WEATHER_REFRESH_MS;
                    Serial.println("[weather] forecast updated");
                } else {
                    nextWeatherAt = millis() + 60000UL;
                    Serial.println("[weather] fetch failed; retrying in 60s");
                }
            }
#if SAT_ENABLED
            // The Satellites app's orbital elements: three small plain-HTTP requests, at most
            // once a day, and none while the app is hidden. Here because this task owns the
            // sockets; the app's own worker has a PSRAM stack, which lwIP refuses.
            if (satview::tleWanted()) { net_stage("satellites"); satview::fetchTle(); }
#endif
#if MESH_ENABLED
            // The MeshCore page's figures: two HTTPS requests, every 12 hours, at most 5 a day, only while it is open.
            if (meshview::fetchWanted()) { net_stage("meshcore"); meshview::fetch(); }
            // The podcast notice's feed: the newest episode only, every 4 hours.
            if (podcast::fetchWanted()) { net_stage("podcast"); podcast::fetch(); }
#endif
            // The Strom page's figures: two small HTTPS requests, at most every 5 minutes, only while it is open.
            if (stromview::fetchWanted()) { net_stage("strom"); stromview::fetch(); }
            // The Strompreis page: the postcode once per location, then two small HTTPS requests at
            // most every 15 minutes, only while it is open.
            if (preisview::fetchWanted()) { net_stage("preis"); preisview::fetch(g_settings.homeLat, g_settings.homeLon, g_locationSet); }
            // The Aktien page: one request a pass, at most every 15 minutes a share, only while it is open.
            if (aktienview::fetchWanted()) { net_stage("aktien"); aktienview::fetch(); }
            // The 3D printer keeps one connection open: read what it has said since the last pass.
            net_stage("drucker"); drucker::service();
            // The road map around this place, once: a few packets of some 50 KB. Not while music plays.
            if (road_maps::fetchWanted() && !radio::playing()) { net_stage("roads"); road_maps::fetch(); }
            // Is there a newer firmware: one small HTTPS request a day, or at once when asked.
            if (update_check::fetchWanted()) { net_stage("update"); update_check::fetch(); }
            // Weather radar animation: fetch the past frames one per pass (not all 9 in one
            // blocking burst) so each ~2-3s tile fetch yields back to the live ADS-B poll
            // between frames instead of freezing the feed for ~25s. wxFillIdx == FRAMES = idle.
            if (g_wxZoomChanged) {                     // zoom changed: restart the loop right away
                g_wxZoomChanged = false;
                wxFillIdx = 0; ++wxGen; nextWxRadarAt = nowMs;
            }
            // Opened: take the buffers and start a cycle NOW rather than waiting out the
            // five-minute refresh in front of somebody who just asked to see the weather.
            if (g_wxOpened) {
                g_wxOpened = false;
                wx_phase_set(WX_PHASE_BUFFERS);
                // The printer's open connection sits in the middle of the free memory and splits
                // it: it steps aside for the frame buffers and comes back in what is left.
                drucker::pause("room for the weather radar");
                wx_rain_clear();
#if WEATHER_ENABLED
                if (theme_style::apps().weather) { net_stage("radar begin"); wx_radar_begin(); }
#endif
                wxFillIdx = 0; ++wxGen; nextWxRadarAt = nowMs;
                wx_phase_set(WiFi.status() == WL_CONNECTED ? WX_PHASE_INDEX : WX_PHASE_NO_WIFI);
            }
            // Closed: give them back, but only from here, and only while idle. wxFillIdx ==
            // WX_RADAR_FRAMES means no frame is part-way through, which is the only moment
            // it is safe: this task is the one that writes into them.
            // The app has gone: abandon whatever is left of the current cycle rather than
            // finishing it. Each remaining frame is a PNG fetched and decoded for a screen
            // nobody is looking at, several seconds apiece, and until the cycle ends the
            // gate below cannot take the 1.2 MB back. Measured stuck at frame 1 of 5 with
            // the app closed, holding the lot.
            //
            // Safe HERE and nowhere else, for the same reason the release itself is: this is
            // the top of the network task's loop, so the fetch that was in flight has
            // already returned and no frame is part-way through being written.
            if (g_wxClosed && wxFillIdx < WX_RADAR_FRAMES) {
                Serial.printf("[wxradar] app closed at frame %d/%d; dropping the rest\n",
                              wxFillIdx, WX_RADAR_FRAMES);
                wxFillIdx = WX_RADAR_FRAMES;
            }
            if (g_wxClosed && wxFillIdx >= WX_RADAR_FRAMES) {
                g_wxClosed = false;
                wx_radar_release();
                wx_fetch_release();   // and the decode buffer + decoder: ~485 KB of PSRAM back
                // The road and coastline masks are NOT freed here. They are 16 KB each and
                // they are the one thing both threads can see, so keeping them makes "the
                // network task is mid-blit while the app closes" a non-question rather than
                // a window to be narrowed. The 1.2 MB of frame buffers is what matters.
                wx_phase_set(WX_PHASE_IDLE);
            }

            // A refresh must not start for an app nobody is looking at. Without the
            // !g_wxClosed here, the periodic timer kept arming a new cycle behind the closed
            // app: wxFillIdx went back to zero before the release gate above could ever
            // catch it idle, so 1.2 MB of frame buffers stayed held for the rest of the
            // session. The release was written to wait for a quiet moment and the refresh
            // guaranteed there was never one.
            //
            // Blocking the whole timer instead was worse and I tried it first: a cycle that
            // was part-way through when the app closed then never finished either, so
            // wxFillIdx never reached the value the gate waits for and the buffers were held
            // just the same. An in-flight fetch has to be allowed to complete, because the
            // task doing it is writing into those buffers and taking them away mid-write is
            // the hang this whole handshake exists to avoid.
            if (wxFillIdx >= WX_RADAR_FRAMES && (int32_t)(nowMs - nextWxRadarAt) >= 0
                && wx_radar_ready() && !g_wxClosed) {
                wxFillIdx = 0; ++wxGen;                // periodic refresh: start a new loop
            }
            if (wxFillIdx < WX_RADAR_FRAMES && (int32_t)(nowMs - nextWxRadarAt) >= 0) {
                net_stage("radar frame");
                const int r = wx_radar_fetch_frame(g_settings.homeLat, g_settings.homeLon,
                                                   g_wxZoomTier, wxGen, wxFillIdx);
                if (r == 1) {
                    g_wxRadarDirty = true;             // new frame committed
                    wxFillIdx++;
                    // Only READY once the whole loop is up. Saying so at the first frame
                    // would clear the notice over a map that still has four frames missing,
                    // and the animation would visibly stutter into life afterwards.
                    wx_phase_set(wxFillIdx >= WX_RADAR_FRAMES ? WX_PHASE_READY : WX_PHASE_FRAMES,
                                 wxFillIdx, WX_RADAR_FRAMES);
                    nextWxRadarAt = millis() + (wxFillIdx >= WX_RADAR_FRAMES ? WX_RADAR_REFRESH_MS : 250UL);
                    wxFailStreak = 0;
                } else if (r == 0) {                   // fewer frames than the loop length — cycle done
                    if (wxFillIdx > 0) g_wxRadarDirty = true;
                    wx_phase_set(wxFillIdx > 0 ? WX_PHASE_READY : WX_PHASE_FAILED, wxFillIdx, WX_RADAR_FRAMES);
                    wxFillIdx = WX_RADAR_FRAMES;
                    nextWxRadarAt = millis() + WX_RADAR_REFRESH_MS;
                    wxFailStreak = 0;
                } else if (r == -3) {                  // the page changed range while it was built: start over
                    wxFillIdx = 0; ++wxGen; nextWxRadarAt = millis();
                } else {                               // error — retry soon, then every 60 s
                    wx_phase_set(r == -2 ? WX_PHASE_MEMORY : WiFi.status() == WL_CONNECTED ? WX_PHASE_FAILED : WX_PHASE_NO_WIFI,
                                 wxFillIdx, WX_RADAR_FRAMES);
                    wxFillIdx = WX_RADAR_FRAMES;
                    // A failure is usually one request that went unanswered, not an outage: in a
                    // 35-minute soak on a real Orb (2026-10-11) four of nine cycles timed out once
                    // and the next attempt went through. Waiting a full minute each time left the
                    // screen on "updating" for that minute. Two quick retries, then the minute.
                    const uint32_t wait = wxFailStreak < 2 ? 10000UL : 60000UL;
                    ++wxFailStreak;
                    nextWxRadarAt = millis() + wait;
                    Serial.printf("[wxradar] fetch failed; retrying in %lus\n", (unsigned long)(wait / 1000));
                }
            }
            // The land under the map, once per location and after the rain: one height tile a pass.
            if (wxFillIdx >= WX_RADAR_FRAMES) {
                net_stage("relief");
                if (wx_relief::step()) { wxFillIdx = 0; ++wxGen; nextWxRadarAt = millis(); }   // a frame with it in
            }
            // Satellite clouds (EUMETSAT) is no longer reachable from the Weather app's
            // knob-push cycle (see weather_press_cycle() in main.cpp) — nothing to spend
            // a periodic fetch + PSRAM cache on. nextCloudImageAt stays permanently
            // un-armed (UINT32_MAX) since it's never referenced now. cloud_image_fetch()
            // itself is untouched if this ever needs to come back on some other input.
            // Intel. One plain-HTTP request against a cached gateway response, well under
            // a kilobyte, so there is nothing to spread over several cycles. fetchStep() owns its own timing and returns immediately when
            // nothing is due, which is almost every pass through this loop.
#if NEWS_ENABLED
            net_stage("headlines");
            if (intelview::fetchStep()) g_intelDirty = true;
#endif
            // Quotes, through the same gateway and for the same reason. Well under a
            // kilobyte for a whole watchlist, so like the headlines there is nothing here
            // worth spreading over several passes; the step owns its own timing and returns
            // immediately when nothing is due, which is almost every pass.
#if !APPS_LAUNCH_ONE
            net_stage("ticker");
            if (theme_style::apps().ticker && ticker_fetch_step()) g_tickerDirty = true;
#endif
            // Then the on-demand lookups for the selected aircraft. Their timeouts are kept
            // short (see photo_client / route_client) so a slow photo server can't freeze the
            // feed for long; the next loop iteration polls again as soon as they return.
            // A FAILED lookup is not an unknown route. It used to be stored the same way, as an
            // empty answer, and an aircraft whose one lookup hit a timeout or a WiFi blip then
            // showed no "from -> to" line for as long as it stayed selected: "sometimes it
            // works, sometimes not" (owner, 2026-10-01). Now only the service's own empty
            // answer is final; a failure is retried every few seconds, three times at most.
            static char     s_routeFailCall[12] = "";
            static uint8_t  s_routeFails = 0;
            static uint32_t s_routeFailAt = 0;
            char wantCall[12];
            if (route_pending(wantCall, sizeof(wantCall))
                && !(strcmp(wantCall, s_routeFailCall) == 0 && millis() - s_routeFailAt < 5000UL)) {
                char from[40] = "", to[40] = "";
                if (route_cache_get(wantCall, from, sizeof(from), to, sizeof(to))) {
                    route_store(wantCall, from, to);                       // NVS hit, no network
                    Serial.printf("[route] %s (cache): '%s' -> '%s'\n", wantCall, from, to);
                } else {
                    net_stage("route lookup");
                    const RouteResult rr = route_fetch(wantCall, from, sizeof(from), to, sizeof(to));
                    if (rr == ROUTE_FOUND) {
                        route_store(wantCall, from, to);
                        route_cache_put(wantCall, from, to);              // remember across reboots
                        Serial.printf("[route] %s (net): '%s' -> '%s'\n", wantCall, from, to);
                    } else if (rr == ROUTE_UNKNOWN) {
                        route_store(wantCall, from, to);   // the service knows none: final for this session
                        Serial.printf("[route] %s: no route known\n", wantCall);
                    } else {
                        if (strcmp(wantCall, s_routeFailCall) != 0) {
                            snprintf(s_routeFailCall, sizeof(s_routeFailCall), "%s", wantCall);
                            s_routeFails = 0;
                        }
                        s_routeFailAt = millis();
                        if (++s_routeFails >= 3) {
                            route_store(wantCall, from, to);   // gave up: stop asking this session
                            Serial.printf("[route] %s: lookup failed 3 times, giving up\n", wantCall);
                        } else {
                            Serial.printf("[route] %s: lookup failed, retrying in 5 s\n", wantCall);
                        }
                    }
                }
            }
            char wantHex[10];
            if (photo_pending(wantHex, sizeof(wantHex))) { net_stage("photo"); photo_fetch(wantHex); }
        }
        net_stage("sleep");
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}

// Settings the ACTIVE THEME gets to override, applied after it has been read.
//
// These four lived at the bottom of loadSettings(), which runs at main.cpp's line ~1971 —
// three lines BEFORE theme_select::init() loads the theme. So every one of them tested a
// theme_style struct that was still all defaults and therefore never fired: a design could
// state range 100 km and 14 aircraft, have both written correctly into radar_style.json,
// have the device read that file at boot, and still draw 5 aircraft at 31 km from its own
// stored settings. Verified on the device with [acdbg]: "drawn=5 cap=5 rangeKm=31" against
// a theme file holding 14 and 100.
//
// Order is the whole fix. Nothing else about these rules changed.
static void applyThemeSettings() {
    // The mainspring belongs to the design, so it is replaced whole every time one is
    // applied. A theme without one can never leave the clock stopped.
    {
        const theme_style::Clock &cs = theme_style::clock();
        clock_wind::applyTheme(cs.windOn, cs.windSecs, cs.windTurns, cs.windSound, cs.windNotice);
        // Its sounds come with it, on the same path, so a theme can never be half applied:
        // wearing one design's clock while clicking in another's voice.
        theme_audio::load();
    }
    const theme_style::Radar &rs = theme_style::radar();
    // -1 (or 0 for range) means "no opinion", leaving the Orb's own stored setting alone.
    if (rs.rangeKm     > 0.0f) g_settings.rangeKm = rs.rangeKm;
    // Clamped on the way in, not just where it is drawn. loadSettings() clamps what NVS
    // held, but this runs afterwards, so a theme written against the old 20/40 dials could
    // put a larger number straight back into g_maxAc. setMaxOnScreen would still cap what
    // reaches the scope, leaving every other reader of g_maxAc (the web UI's selected
    // option, and whatever gets re-persisted on the next save) holding a count this
    // firmware will not draw.
    if (rs.maxAircraft > 0)    g_maxAc     = (rs.maxAircraft > ADSB_MAX_AIRCRAFT)
                                             ? ADSB_MAX_AIRCRAFT : rs.maxAircraft;
    if (rs.minAltFt   >= 0)    g_minAltFt  = rs.minAltFt;
    if (rs.hideGround >= 0)    g_hideGround = (rs.hideGround != 0);
    // Clamped again here even though theme_style clamped it on the way in: this is the
    // value deadZoneKm() divides the dial by, and it is the one operational setting with
    // no device-side control, so there is nowhere to correct it from if it lands wrong.
    if (rs.deadZonePx >= 0)    g_deadZonePx = (rs.deadZonePx > (int)RADAR_R_OUTER_PX)
                                              ? (int)RADAR_R_OUTER_PX : rs.deadZonePx;
    // The simulated badge went with the thing it warned about. It existed because the
    // device could be made to show invented aircraft and somebody had to be told; it
    // cannot any more, so there is nothing to say.
    Serial.printf("[theme] applied: rangeKm=%.0f maxAircraft=%d minAltFt=%d hideGround=%d deadZonePx=%d\n",
                  (double)g_settings.rangeKm, g_maxAc, g_minAltFt, (int)g_hideGround, g_deadZonePx);
}

static void loadSettings() {
    Preferences p;
    p.begin("capsuleradar", true);
    // The owner's, and nothing outranks it. This used to be followed by a
    // CUSTOM_HAS_RADAR_HOME block that overwrote both from whichever design was last
    // compiled in, on every boot, without persisting anything: every unit flashed from one
    // push sat on that push's coordinates, the setup page's lat/lon box accepted an address
    // and silently discarded it, and GPS re-centring was compiled out to stop it fighting
    // back. A theme is data about how the Orb LOOKS; where it is standing is the owner's
    // to say, from the network it joined or from Settings.
    g_settings.homeLat = p.getDouble("homeLat", HOME_LAT_DEFAULT);
    g_settings.homeLon = p.getDouble("homeLon", HOME_LON_DEFAULT);
    // Whether those two mean anything yet. The defaults are 0,0 and are never drawn: until
    // this is true the scope says so instead of guessing, and the feed is not polled.
    //
    // The fallback is isKey("homeLat"), not false, and that is the whole upgrade path. Every
    // Orb already in the world has a good homeLat in NVS and has never heard of locSet, so a
    // plain `false` would have told all of them they had no location, blanked their scope and
    // stopped their feed on the strength of a key this build invented. A stored coordinate IS
    // an established location; only a device that has never had one gets the new state.
    g_locationSet      = p.getBool("locSet", p.isKey("homeLat"));
    // Range, and below it max-aircraft, are read from the owner's saved settings here and
    // may then be overridden by the active theme in applyThemeSettings(), which runs after
    // this. The CUSTOM_RADAR_RANGE_KM / CUSTOM_RADAR_MAXAC blocks that used to sit in
    // between are gone: a value a theme does not state falls back to what this device has
    // saved, not to what somebody else's design happened to weld in.
    g_settings.rangeKm = p.getFloat("rangeKm", RANGE_KM_DEFAULT);
    g_brightnessDay    = p.getInt("bright", BRIGHTNESS_DEFAULT);
    g_volume           = p.getInt("vol", 60);
    g_muted            = p.getBool("mute", false);
    g_soundRadar       = p.getBool("sndRadar", false);
    g_specialAlert     = p.getBool("sndSpecial", true);
    g_nightMode        = constrain(p.getInt("nightMode", 0), 0, 2);
    g_nightFrom        = constrain((int)p.getUChar("nightFrom", NIGHT_FROM_DEFAULT), 0, 23);
    g_nightTo          = constrain((int)p.getUChar("nightTo", NIGHT_TO_DEFAULT), 0, 23);
    g_soundChime       = p.getBool("sndChime", false);
    g_alertMode        = p.getInt("alertmode", 2);
    g_proximityKm      = p.getFloat("proxkm", 0.0f);
    g_trailLen         = p.getInt("traillen", 2);
    g_maxAc            = p.getInt("maxac", 12);
    // Clamp after both sources: an Orb that ran an earlier build has a larger number sitting
    // in NVS (20, 40, 60), and a theme built before the ceiling moved can still carry one.
    // Neither should be able to reintroduce a count the scope no longer supports.
    if (g_maxAc > ADSB_MAX_AIRCRAFT) g_maxAc = ADSB_MAX_AIRCRAFT;
    if (g_maxAc < 1)                 g_maxAc = 1;
    g_idleDimMs        = p.getUInt("idledim", IDLE_DIM_MS);
    g_autoPageMin      = p.getUShort("autopage", 0);   // off unless somebody turned it on
    g_units            = p.getInt("units", 0);
    g_wxUnits          = p.getInt("wxUnits", 0);
    g_wxZoomTier       = 0;   // lean redesign: weather map is a single fixed 50mi range now
                              // (tier 0). Zoom is gone (see weather_press_cycle), so this is
                              // pinned to 0 regardless of any old saved "wxZoom2" value.
    g_tz               = p.getString("tz", TZ_STR);
    g_tzSrc            = p.getUChar("tzSrc", TZ_SRC_LEGACY);
    // Migrate off the old forked-in Spain default so a device that has it saved (from
    // before the default changed) still lands on local time. Re-locating overwrites this.
    // Only a zone saved before tzSrc existed: the same string is now also the right answer
    // for a home in Germany, and dropping it at every boot left that clock on Arizona time.
    if (g_tzSrc == TZ_SRC_LEGACY && g_tz == "CET-1CEST,M3.5.0,M10.5.0/3") g_tz = TZ_STR;
    g_bigText          = p.getBool("bigtext", false);
    g_chimeIdx         = p.getInt("chimeIdx", 0);
    // What this place is CALLED. Every path that sets a location already learns a name:
    // the Settings search, a Studio setloc, and the IP lookup all hand one to
    // host_recents_add(). Until now it was thrown away the moment the position was saved,
    // and the flight tracker had nothing but coordinates to show. Kept as its own pref so
    // the scope can name the place without reverse-geocoding anything, which is the whole
    // reason the Orb needs no city database for this (Lerxtwood's request, 2026-09-25).
    g_locName          = p.getString("homeName", "");
    p.end();
    audio_set_chime(g_chimeIdx);   // no hardware dependency, safe before audio_begin()
    // fonts are baked into the widgets at creation time, so the large-text flag must be
    // in place before display::begin() builds the UI (loadSettings runs first in setup)
    ui_set_large_text(g_bigText);
    radar::setLargeText(g_bigText);
}


// ----------------------------- special aircraft ----------------------------------------
//
// "Something worth looking up for": an emergency squawk, a military aircraft, a rare type,
// a rescue helicopter, or anything passing low and close. Its own switch (Settings > Sound
// > Special alert, on by default) and its own sounds, independent of the per-contact radar
// pings, which most owners keep off because a busy sky makes them constant. Runs on every
// screen, from the same snapshot hand-off as checkAudioEvents(), on the UI thread, so the
// banner can be touched directly.
// g_specialAlert (NVS "sndSpecial") is declared with the other sound settings at the top.

struct SpecialType { const char *icao; const char *label; };
// ICAO type designators. Short on purpose: each one should be a genuine "come and look".
static const SpecialType SPECIAL_TYPES[] = {
    { "A388", "Airbus A380" },  { "A124", "Antonov An-124" }, { "A225", "Antonov An-225" },
    { "BLCF", "Dreamlifter" },  { "A3ST", "Airbus Beluga" },  { "A337", "Beluga XL" },
    { "B741", "Boeing 747" },   { "B742", "Boeing 747" },     { "B743", "Boeing 747" },
    { "B744", "Boeing 747" },   { "B748", "Boeing 747-8" },   { "B52",  "B-52" },
    { "C5M",  "C-5 Galaxy" },   { "A400", "Airbus A400M" },   { "C17",  "C-17" },
    { "U2",   "U-2" },          { "E3TF", "AWACS" },          { "E3CF", "AWACS" },
};
static constexpr float SPECIAL_LOW_FT = 2000.0f;    // a low pass: below this...
static constexpr float SPECIAL_LOW_KM = 5.0f;       // ...and within this of home
static constexpr uint32_t SPECIAL_REPEAT_MS = 30UL * 60UL * 1000UL;   // same aircraft again
static constexpr uint32_t SPECIAL_SOUND_GAP_MS = 8000;                // between two sounds

// Why this aircraft is special, or nullptr. `urgent` marks the emergencies, which get the
// urgent sound. Order matters: an emergency outranks everything else it might also be.
static const char *special_reason(const Aircraft &ac, double distKm, bool &urgent, char *buf, size_t n) {
    urgent = false;
    switch (ac.squawk) {
        case 7700: urgent = true; return tr("EMERGENCY 7700", "NOTFALL 7700");
        case 7600: urgent = true; return tr("RADIO FAILURE 7600", "FUNKAUSFALL 7600");
        case 7500: urgent = true; return tr("HIJACK 7500", "ENTFÜHRUNG 7500");
        default: break;
    }
    for (const SpecialType &t : SPECIAL_TYPES)
        if (ac.type == t.icao) return t.label;
    // Germany's air rescue flies as "Christoph nn", callsign CHXnn, whoever operates it.
    if (ac.flight.startsWith("CHX")) return tr("Rescue helicopter", "Rettungshubschrauber");
    if (ac.military) return tr("Military", "Militär");
    if (!ac.onGround && !isnan(ac.altBaro) && ac.altBaro > 0 && ac.altBaro < SPECIAL_LOW_FT
        && distKm <= SPECIAL_LOW_KM) {
        snprintf(buf, n, tr("Low pass %d ft", "Tiefflug %d ft"), (int)ac.altBaro);
        return buf;
    }
    return nullptr;
}

// The banner: one line across the top of whatever screen is up, for a few seconds. Bordered
// in the theme's own sweep colour, so it belongs to the design it lands on.
static lv_obj_t *g_spotBanner = nullptr;
static lv_obj_t *g_spotLbl    = nullptr;
static uint32_t  g_spotUntil  = 0;
static constexpr uint32_t SPECIAL_BANNER_MS = 6000;

static void special_banner_show(const char *text, bool urgent) {
    if (!g_spotBanner) {
        g_spotBanner = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(g_spotBanner);
        lv_obj_set_size(g_spotBanner, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(g_spotBanner, lv_color_hex(0x14110D), 0);
        lv_obj_set_style_bg_opa(g_spotBanner, LV_OPA_90, 0);
        lv_obj_set_style_radius(g_spotBanner, 16, 0);
        lv_obj_set_style_border_width(g_spotBanner, 2, 0);
        lv_obj_set_style_pad_hor(g_spotBanner, 16, 0);
        lv_obj_set_style_pad_ver(g_spotBanner, 8, 0);
        lv_obj_clear_flag(g_spotBanner, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        g_spotLbl = lv_label_create(g_spotBanner);
        lv_obj_set_style_text_font(g_spotLbl, &font_de_16, 0);
        lv_obj_set_style_text_color(g_spotLbl, lv_color_hex(0xF2F0EA), 0);
        lv_obj_set_style_text_align(g_spotLbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(g_spotLbl);
    }
    lv_obj_set_style_border_color(g_spotBanner,
        urgent ? lv_color_hex(0xFF3B30) : lv_color_hex(theme_style::radar().sweepColor), 0);
    lv_label_set_text(g_spotLbl, text);
    lv_obj_align(g_spotBanner, LV_ALIGN_TOP_MID, 0, 64);
    lv_obj_clear_flag(g_spotBanner, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_spotBanner);
    g_spotUntil = millis() + SPECIAL_BANNER_MS;
}

static void special_banner_tick() {
    if (g_spotBanner && g_spotUntil && (int32_t)(millis() - g_spotUntil) >= 0) {
        lv_obj_add_flag(g_spotBanner, LV_OBJ_FLAG_HIDDEN);
        g_spotUntil = 0;
    }
}

static void checkSpecialAircraft() {
    if (!g_specialAlert) return;
    static std::map<std::string, uint32_t> s_alerted;    // hex -> when it was last announced
    static uint32_t s_lastSound = 0;
    const uint32_t now = millis();
    for (auto it = s_alerted.begin(); it != s_alerted.end();) {          // forget the old ones
        if (now - it->second > SPECIAL_REPEAT_MS) it = s_alerted.erase(it); else ++it;
    }
    for (const Aircraft &ac : g_snap) {
        const double d = geo::haversineKm(g_settings.homeLat, g_settings.homeLon, ac.lat, ac.lon);
        if (d > g_settings.rangeKm) continue;
        const std::string hex = ac.hex.c_str();
        if (s_alerted.count(hex)) continue;
        bool urgent = false;
        char tmp[32];
        const char *why = special_reason(ac, d, urgent, tmp, sizeof(tmp));
        if (!why) continue;
        s_alerted[hex] = now;
        char line[96];
        const char *who = ac.flight.length() ? ac.flight.c_str() : ac.hex.c_str();
        snprintf(line, sizeof(line), "%s\n%s  %.0f km", why, who, d);
        Serial.printf("[special] %s %s (%s) %.1f km\n", who, why, ac.type.c_str(), d);
        diag::log("special %s %s", who, why);
        special_banner_show(line, urgent);
        if (audio_present() && (urgent || now - s_lastSound > SPECIAL_SOUND_GAP_MS)) {
            audio_play(urgent ? AUDIO_EMERGENCY : AUDIO_SPECIAL);
            s_lastSound = now;
        }
    }
}

bool host_sound_special() { return g_specialAlert; }
void host_sound_set_special(bool on) {
    g_specialAlert = on;
    Preferences p; p.begin("capsuleradar", false); p.putBool("sndSpecial", on); p.end();
}
void host_sound_preview_special() { if (audio_present()) audio_play(AUDIO_SPECIAL); }

// ?orb special-test [urgent]: the banner and the sound without waiting for an A380, for
// hearing what it is like and for checking a theme's colours against the banner.
void host_special_test(bool urgent) {
    special_banner_show(urgent ? "EMERGENCY 7700\nTEST  5 km" : "Airbus A380\nTEST  12 km", urgent);
    if (audio_present()) audio_play(urgent ? AUDIO_EMERGENCY : AUDIO_SPECIAL);
}

// Audio alerts. g_alertMode: 0 = off, 1 = emergencies only, 2 = new aircraft + emergencies.
// g_proximityKm > 0 also pings (once) when any aircraft crosses into that radius.
static void checkAudioEvents() {
    if (!audio_present() || !g_soundRadar) return;
    static std::set<std::string> seen, seenProx;
    static bool first = true;
    static uint32_t lastNew = 0;
    std::set<std::string> now, nowProx;
    for (const Aircraft &ac : g_snap) {
        const double d = geo::haversineKm(g_settings.homeLat, g_settings.homeLon, ac.lat, ac.lon);
        if (d > g_settings.rangeKm) continue;                 // in-range only
        const std::string hex = ac.hex.c_str();
        now.insert(hex);
        const bool isNew     = !first && !seen.count(hex);
        const bool emergency = acIsEmergency(ac.squawk) || ac.military;  // military: feed dbFlags

        // proximity: fire once, when an aircraft first crosses into the radius (any aircraft)
        if (g_proximityKm > 0.0f && d <= g_proximityKm) {
            nowProx.insert(hex);
            if (!first && !seenProx.count(hex)) audio_play(AUDIO_ALERT);
        }

        // new-in-range pings (on entry), gated by the alert mode
        if (isNew) {
            // Emergencies and military belong to the special alert when that is on; the
            // plain double beep stays for an Orb that has it switched off.
            if (emergency) { if (g_alertMode >= 1 && !g_specialAlert) audio_play(AUDIO_ALERT); }
            else if (g_alertMode >= 2 && millis() - lastNew > 3000) {
                audio_play(AUDIO_NEW);                                          // new contact (rate-limited)
                lastNew = millis();
            }
        }
    }
    seen.swap(now);
    seenProx.swap(nowProx);
    first = false;
}

// Feed query radius: wider than the display range (so off-range traffic shows as edge
// arrows) AND wide enough to cover the proximity-alert circle (else an alert radius larger
// than the query would never fire), clamped to keep busy-airspace downloads bounded.
static float queryRadiusKm() {
    float km = g_settings.rangeKm * ADSB_QUERY_MULT;
    if (g_proximityKm > 0.0f && g_proximityKm * 1.2f > km) km = g_proximityKm * 1.2f;
    return constrain(km, ADSB_QUERY_MIN_KM, ADSB_QUERY_MAX_KM);
}

// The center dead zone is authored in PIXELS (Launch Kit's Scope card) rather
// than km, because what it exists to clear is a fixed piece of on-screen
// artwork — a center hub, a gear, a hand pivot — that stays the same size on the
// glass whatever the range is. So it becomes a real distance only here, against
// whatever range is currently live, and has to be recomputed whenever the range
// changes. Launch Kit's preview does the identical conversion.
static float deadZoneKm() {
    if (g_deadZonePx <= 0) return 0.0f;
    const float px = (float)min(g_deadZonePx, (int)RADAR_R_OUTER_PX);
    return (px / (float)RADAR_R_OUTER_PX) * g_settings.rangeKm;
}

// Change the display range, persist it, and ask adsb_task to re-query at a matching
// radius (safely, on its own core). Re-render immediately. Reached from Settings >
// Range through host_set_range_km() below. This used to be driven by the on-screen
// zoom button, which was touch-only and went away when touch did.
static void onRangeChange(float km) {
    g_settings.rangeKm = km;
    Preferences p;
    p.begin("capsuleradar", false);
    p.putFloat("rangeKm", km);
    p.end();
    g_adsb.setMinDistKm(deadZoneKm());   // px-based zone, so a new range means a new km threshold
    g_requeryKm = queryRadiusKm();
    g_requery = true;
    radar::update(g_snap, g_settings);   // instant visual zoom from the last snapshot
    ui_on_data_updated();
}

// Settings > Range hooks (declared extern in settings_view.cpp).
float host_get_range_km() { return g_settings.rangeKm; }
void  host_set_range_km(float km) { onRangeChange(km); }

// The Livestream app's camera URL. Two front doors set it, Settings > Livestream on the
// knob and the /livestream web page, and both come through host_livestream_url_set, so
// the trimming, the length limit, the NVS write and the hand-over to the running app are
// the same whichever one was used.
static char g_livestreamUrl[LIVECAM_URL_MAX] = "";

void host_livestream_url_get(char *out, size_t n) { snprintf(out, n, "%s", g_livestreamUrl); }

// MeshCore and Livestream are OFF out of the box (owner, 2026-12-06). Each needs something
// only its owner has, a repeater's key or a camera's URL, and without it it is an empty page
// in the menu of a new Orb. Off is therefore the default both switches read.
//
// That default must not reach an Orb that already ran an earlier firmware: there both pages
// were on by default, and an owner who uses them never had to switch them on, so nothing is
// saved and an update would silently take them away. So before either switch is read, every
// switch never saved gets written once: ON if "fwseen" (namespace "orb", written since 1.15.0
// on every boot of a new build) shows an earlier firmware ran here, OFF on a new Orb and on
// the first boot after Settings > Reset (needsWifiSetup), which wipes the switches but not
// "orb". Both readers below call this, so neither can read the switch before it is seeded.
static void seed_page_switches() {
    static bool done = false;
    if (done) return;
    done = true;
    bool ranBefore = false;
    Preferences orb;
    if (orb.begin("orb", true)) { ranBefore = orb.isKey("fwseen"); orb.end(); }
    Preferences p;
    if (!p.begin("capsuleradar", false)) return;
    const bool afterReset = p.getBool("needsWifiSetup", false);
    const bool on = ranBefore && !afterReset;
    for (const char *k : {"meshShow", "lsShow"}) {
        if (p.isKey(k)) continue;
        p.putBool(k, on);
        Serial.printf("[pages] %s not saved yet: %s (%s)\n", k, on ? "on" : "off",
                      on ? "kept as it was before this firmware" : "new IronOrb or after Reset");
    }
    p.end();
}

// The node MeshCore shows (http://theorb.local/meshcore). Whether the app is on is the shared
// switch below (Settings > Apps). The node is 64 hex characters; the page accepts the CoreScope
// link to it as well.
static bool g_meshLoaded = false;
static char g_meshId[80] = "";
static void mesh_load() {
    if (g_meshLoaded) return;
    Preferences p; p.begin("capsuleradar", true);
    if (p.isKey("meshId")) p.getString("meshId", g_meshId, sizeof(g_meshId));
    p.end();
    g_meshLoaded = true;
}
void host_mesh_id_get(char *out, size_t n) { mesh_load(); snprintf(out, n, "%s", g_meshId); }
// Takes the first run of 64 hex characters in whatever was pasted, so the CoreScope link
// works as well as the bare key. Anything else clears it.
void host_mesh_id_set(const char *in) {
    mesh_load();
    char id[65] = "";
    for (const char *p = in ? in : ""; *p; ++p) {
        int k = 0;
        while (k < 64 && isxdigit((unsigned char)p[k])) ++k;
        if (k == 64 && !isxdigit((unsigned char)p[64])) { for (int i = 0; i < 64; ++i) id[i] = tolower((unsigned char)p[i]); id[64] = 0; break; }
        if (k) p += k - 1;
    }
    snprintf(g_meshId, sizeof(g_meshId), "%s", id);
    Preferences p; p.begin("capsuleradar", false); p.putString("meshId", g_meshId); p.end();
#if MESH_ENABLED
    meshview::setNodeId(g_meshId);
#endif
    diag::log("meshcore node %s", g_meshId[0] ? "set" : "cleared");
}

void host_livestream_url_set(const char *url) {
    if (!url) url = "";
    while (*url == ' ' || *url == '\t') ++url;                  // a pasted URL often
    size_t n = strnlen(url, sizeof(g_livestreamUrl) - 1);       // carries a space
    while (n && (url[n - 1] == ' ' || url[n - 1] == '\t' || url[n - 1] == '\r' || url[n - 1] == '\n')) --n;
    memcpy(g_livestreamUrl, url, n);
    g_livestreamUrl[n] = 0;
    Preferences p;
    p.begin("capsuleradar", false);
    p.putString("lsUrl", g_livestreamUrl);
    p.end();
#if LIVECAM_ENABLED
    livecamview::setUrl(g_livestreamUrl);
#endif
    diag::log("livestream url set (%u chars)", (unsigned)n);
}

// Boot: the saved URL, or secrets.h's LIVECAM_URL (usually "") until one has been saved.
static void load_livestream_url() {
    Preferences p;
    p.begin("capsuleradar", true);
    if (p.isKey("lsUrl")) p.getString("lsUrl", g_livestreamUrl, sizeof(g_livestreamUrl));
    else                  snprintf(g_livestreamUrl, sizeof(g_livestreamUrl), "%s", LIVECAM_URL);
    p.end();
}

// ---- Settings > Apps (2.45.0) --------------------------------------------------------------
//
// One switch per app, and ONE path that sets it: the knob's Settings > Apps, the app pages on
// theorb.local and the USB link all call host_app_set_on(). Satellites, MeshCore and the
// Livestream had a switch each before, in three places with three copies of the same steps;
// their NVS keys are kept, so an update leaves every app as it was.
//
// Off means resting, not just out of the menu: the Satellites stop their daily download,
// MeshCore stops asking CoreScope, the flight feed stops its background poll for the special
// alert. What the clock itself needs (the forecast, for sunrise and the night pictures) keeps
// coming whichever apps are on.
//
// At least one app stays on. Settings is not in the list: it is always reached from the knob.
struct AppSwitch { int slot; const char *key; bool defOn; };
static const AppSwitch APP_SW[] = {
    { app_shell::APP_CLOCK,    "apClock",  true  },
    { app_shell::APP_FLIGHT,   "apFlight", true  },
#if WEATHER_ENABLED
    { app_shell::APP_WEATHER,  "apRain",   true  },
#endif
#if FORECAST_ENABLED
    { app_shell::APP_FORECAST, "apFcast",  true  },
#endif
#if GLOBE_ENABLED
    { app_shell::APP_GLOBE,    "apGlobe",  true  },
#endif
#if SAT_ENABLED
    { app_shell::APP_SATS,     "satShow",  true  },
#endif
#if MESH_ENABLED
    { app_shell::APP_MESH,     "meshShow", false },   // off on a new Orb: see seed_page_switches()
#endif
#if LIVECAM_ENABLED
    { app_shell::APP_LIVECAM,  "lsShow",   false },
#endif
    { app_shell::APP_RADIO,    "radShow",  true  },
    { app_shell::APP_STROM,    "strShow",  true  },
    { app_shell::APP_PREIS,    "prShow",   true  },
    { app_shell::APP_AKTIEN,   "akShow",   true  },
    { app_shell::APP_DRUCKER,  "drShow",   true  },   // shows itself only while a printer prints
};
constexpr int APP_SW_N = sizeof(APP_SW) / sizeof(APP_SW[0]);
static bool g_appOn[APP_SW_N];
static bool g_appLoaded = false;


static int app_sw_index(int slot) {
    for (int i = 0; i < APP_SW_N; ++i) if (APP_SW[i].slot == slot) return i;
    return -1;
}
static void apps_load() {
    if (g_appLoaded) return;
    seed_page_switches();
    Preferences p; p.begin("capsuleradar", true);
    for (int i = 0; i < APP_SW_N; ++i) g_appOn[i] = p.getBool(APP_SW[i].key, APP_SW[i].defOn);
    p.end();
    g_appLoaded = true;
    const int f = app_sw_index(app_shell::APP_FLIGHT);
    g_flightOn = f < 0 || g_appOn[f];
}

// The list Settings > Apps and theorb.local show, in menu order: every app this build carries
// and the theme does not leave out.
int host_app_count() { return APP_SW_N; }
int host_app_slot(int i) { return (i >= 0 && i < APP_SW_N) ? APP_SW[i].slot : -1; }
bool host_app_listed(int slot) {
    if (app_sw_index(slot) < 0) return false;
    // The theme's own hiding, i.e. hidden without the owner's switch being off.
    return !app_shell::leftOutAt(slot) || app_shell::offAt(slot);
}
bool host_app_on(int slot) {
    apps_load();
    const int i = app_sw_index(slot);
    return i < 0 ? true : g_appOn[i];
}
// Returns false, and changes nothing, when the switch would leave no app to show.
bool host_app_set_on(int slot, bool on) {
    apps_load();
    const int i = app_sw_index(slot);
    if (i < 0) return false;
    if (!on) {
        bool other = false;
        for (int k = 0; k < APP_SW_N; ++k)
            // The printer does not count: most of the time it is not there.
            if (k != i && g_appOn[k] && APP_SW[k].slot != app_shell::APP_DRUCKER && host_app_listed(APP_SW[k].slot)) other = true;
        if (!other) return false;
    }
    g_appOn[i] = on;
    Preferences p; p.begin("capsuleradar", false); p.putBool(APP_SW[i].key, on); p.end();
    if (slot == app_shell::APP_FLIGHT) g_flightOn = on;
#if SAT_ENABLED
    if (slot == app_shell::APP_SATS) satview::setShown(on);
#endif
#if MESH_ENABLED
    if (slot == app_shell::APP_MESH) meshview::setShown(on);
#endif
    if (slot == app_shell::APP_STROM) stromview::setShown(on);
    if (slot == app_shell::APP_PREIS) preisview::setShown(on);
    if (slot == app_shell::APP_AKTIEN) aktienview::setShown(on);
    if (slot == app_shell::APP_DRUCKER) drucker::setShown(on);
    app_shell::setOff(slot, !on);
    diag::log("app %s %s", app_shell::nameAt(slot), on ? "on" : "off");
    return true;
}
// At boot, after every app is registered and before app_shell::begin() picks the first one.
static void apps_apply_saved() {
    apps_load();
    for (int i = 0; i < APP_SW_N; ++i) app_shell::setOff(APP_SW[i].slot, !g_appOn[i]);
    drucker::setShown(host_app_on(app_shell::APP_DRUCKER));
    // A card from an older Orb, or a theme that hides the rest, could leave nothing on.
    if (app_shell::home() == app_shell::APP_SETTINGS) {
        for (int i = 0; i < APP_SW_N; ++i)
            if (host_app_listed(APP_SW[i].slot)) { g_appOn[i] = true; app_shell::setOff(APP_SW[i].slot, false); break; }
    }
    const int f = app_sw_index(app_shell::APP_FLIGHT);
    g_flightOn = f < 0 || g_appOn[f];
}

// The names the older pages and the knob's Livestream/MeshCore pages still use.
bool host_sats_shown()                { return host_app_on(app_shell::APP_SATS); }
void host_sats_set_shown(bool on)     { host_app_set_on(app_shell::APP_SATS, on); }
bool host_mesh_shown()                { return host_app_on(app_shell::APP_MESH); }
void host_mesh_set_shown(bool on)     { host_app_set_on(app_shell::APP_MESH, on); }
bool host_livestream_shown()          { return host_app_on(app_shell::APP_LIVECAM); }
void host_livestream_set_shown(bool on) { host_app_set_on(app_shell::APP_LIVECAM, on); }

// Persist the visual theme in NVS (called when the user long-presses to switch).
static void saveTheme(int t) {
    Preferences p;
    p.begin("capsuleradar", false);
    p.putInt("theme", t);
    p.end();
    ui_apply_theme(t);   // keep the HUD chrome in sync with the scope's palette
    diag::log("theme -> %d", t);
}

// Convert a UTC broken-down time to time_t (mktime assumes local TZ, so flip to UTC0).
static time_t utc_to_time(struct tm *utc) {
    setenv("TZ", "UTC0", 1); tzset();
    const time_t t = mktime(utc);
    setenv("TZ", g_tz.c_str(), 1); tzset();   // restore the loaded/located local TZ for getLocalTime()
    return t;
}

// Seed the ESP system clock from the RTC so the clock/date are right before NTP.
static void rtc_seed_clock() {
    struct tm utc;
    if (!rtc_read(&utc)) { Serial.println("[rtc] no valid time stored"); return; }
    const time_t t = utc_to_time(&utc);
    struct timeval tv = { t, 0 };
    settimeofday(&tv, nullptr);
    Serial.println("[rtc] system clock seeded from RTC");
}

// Brightness combines idle auto-dim and face-down sleep (sleep wins -> screen off), and
// an update in progress wins over everything: a theme arriving, a firmware flash about to
// start or the bake after a restart all put the panel at full brightness, however dim the
// owner keeps it and however long it has sat idle. update_ui drives that flag.
static bool g_asleep = false;   // face-down
static bool g_idle   = false;   // no touch for a while
static bool g_updateBright = false;   // an update surface is up (update_ui)
static void applyBrightness() {
    int b = g_brightnessDay;
    if (g_nightActive) b = b / 2 < 8 ? 8 : b / 2;               // night mode: half the owner's level
    if (g_idle  && BRIGHTNESS_IDLE  < b) b = BRIGHTNESS_IDLE;   // idle only dims down
    if (g_asleep) b = 0;                                         // face-down -> screen off
    if (g_updateBright) b = 255;                                 // an update outranks both
    display::setBrightness(b);
}

// Whether an hour lies in the night window [from, to). The window may run over midnight
// (22-07) or lie within one day (13-15, a nap); from == to is an empty window, never night,
// so a slip of the knob cannot leave the Orb dim and silent around the clock.
static bool night_hour_in_window(int h, int from, int to) {
    if (from == to) return false;
    return from < to ? (h >= from && h < to) : (h >= from || h < to);
}

// Is it night, by the mode and the wall clock? Automatic mode needs a clock that has really
// been set: an Orb that has not had NTP yet thinks it is 1970 at midnight, and going dark and
// silent on that guess would be the device acting on something it does not know.
static bool night_should_be_active() {
    if (g_nightMode == 2) return true;
    if (g_nightMode != 1) return false;
    struct tm ti;
    if (!orb_local_time(&ti)) return false;
    return night_hour_in_window(ti.tm_hour, g_nightFrom, g_nightTo);
}

// Called from the loop every few seconds and whenever the mode changes. Acts only on a
// change, so the brightness command goes to the panel twice a day, not every pass.
static void night_update(bool force = false) {
    const bool want = night_should_be_active();
    if (want == g_nightActive && !force) return;
    g_nightActive = want;
    audio_set_night(want);
    applyBrightness();
    Serial.printf("[night] %s\n", want ? "on: half brightness, no sound" : "off");
    diag::log("night %s", want ? "on" : "off");
}

int  host_get_night_mode() { return g_nightMode; }
void host_set_night_mode(int mode) {
    g_nightMode = constrain(mode, 0, 2);
    Preferences p; p.begin("capsuleradar", false); p.putInt("nightMode", g_nightMode); p.end();
    night_update(true);
}
int  host_get_night_from() { return g_nightFrom; }
int  host_get_night_to()   { return g_nightTo; }
// The one way the night hours change (knob, web page, USB): clamped, saved, applied at once.
void host_set_night_hours(int from, int to) {
    g_nightFrom = ((from % 24) + 24) % 24;
    g_nightTo   = ((to % 24) + 24) % 24;
    Preferences p; p.begin("capsuleradar", false);
    p.putUChar("nightFrom", (uint8_t)g_nightFrom); p.putUChar("nightTo", (uint8_t)g_nightTo);
    p.end();
    night_update(true);
}

// update_ui's hook (declared extern there). The transfer counts as activity too, so the
// idle clock starts over when the notice comes down rather than dimming the very next tick
// because the install outlasted the idle time.
void host_update_bright(bool on) {
    g_updateBright = on;
    display::noteActivity();
    g_idle = false;
    applyBrightness();
}

// Shared with the Settings app (settings_view.cpp).
// App-shell onEnter hooks: flip the radar screen's tileview between the radar view
// and the original app's weather view (radar / clouds / forecast).
static void radar_show_home()    { ui_show_view(0); }
// Entering and leaving the weather app. Both only ASK: the network task owns the buffers
// and does the work, because it is the one that writes into them. See g_wxOpened above.
static void radar_show_weather() {
    g_wxClosed = false;
    g_wxZoomTier = 0;                       // every visit starts close to home
    wx_radar_want_tier(0);
    ui_wx_range(0, false);
    // The map under the weather is built HERE, on the UI thread, because it reads road tiles
    // off the SD card and the driver cannot take that from two tasks at once. The network
    // task only ever blits the finished masks. Returns immediately if this centre is built.
    wx_phase_set(WX_PHASE_MAP);
    ui_weather_art_attach();
    wx_map_prepare(g_settings.homeLat, g_settings.homeLon, g_wxZoomTier);
    wx_relief::open(g_settings.homeLat, g_settings.homeLon, WX_RADAR_RANGE_KM);
    // Only NOW ask the network task for frames. Asking first (as this did) let the first frame
    // be composed during the ~2 s map build, from a road mask that was half drawn and, before
    // the masks were zeroed, half uninitialised: noisy blocks and stray lines baked into the
    // frame, and with one frame every five minutes they stayed up for five minutes. Seen on
    // the Orb on 2026-10-01: "gen 1 frame 1/1" logged before "map built".
    g_wxOpened = true;
    ui_show_view(1);   // tile 1 since list/stats went
}

// A tap on the map: the wide view, or back (3.4.0). The old picture stays up, with a note, until
// the new one is there. Order matters: g_wxZoomTier changes only once the roads of the new range
// are finished, because from then on the network task builds frames with them.
void host_wx_tap() {
    if (ui_weather_is_forecast() || !wx_radar_ready()) return;
    const int t = g_wxZoomTier ? 0 : 1;
    const uint32_t t0 = millis();
    wx_radar_want_tier(t);
    ui_wx_range(t, true);
    lv_refr_now(NULL);                      // the note before the card is read
    wx_map_prepare(g_settings.homeLat, g_settings.homeLon, t);
    wx_relief::open(g_settings.homeLat, g_settings.homeLon, t ? WX_RADAR_WIDE_KM : WX_RADAR_RANGE_KM);
    g_wxZoomTier = t;
    g_wxZoomChanged = true;
    Serial.printf("[wxradar] range %d: ready to fetch after %lu ms\n", t, (unsigned long)(millis() - t0));
}

static void radar_hide_weather() {
    ui_wx_range(0, false);
    ui_weather_art_release();   // UI thread, so the plate goes back here rather than by flag
    wx_relief::close();
    g_wxOpened = false;
    g_wxClosed = true;
    Serial.println("[wxradar] app closed; buffers will go back at the next idle moment");
}

// A Launch Kit push with a custom selection design changes what the knob does on
// Flight Tracker: turning cycles the selected aircraft (see selectNext()'s "none"
// stop — no more requires clearing needing a separate gesture) instead of opening
// the app switcher, so the shell captures the knob the same way Settings does.
// Push then means "leave selection mode" (back to the switcher) instead of
// cycling the built-in Orb/Military/Aviator skin, which a custom design overrides
// anyway. Stock behaviour (no custom push) is untouched either way.
// Flight Tracker knob wiring now lives in radar_view (knobEnter/knobPress/
// knobTurn/knobExit) so the device and simulator run one identical state machine:
// land in the default view (knob released, a turn opens the switcher), push to
// enter selection mode (turn cycles aircraft), push again or wait 5s to drop back.
// Flight Tracker's baked plate/overlay (~1.3MB of decoded PSRAM) is freed on exit
// via knobExit(), same discipline as clockview::onExit.
static void radar_show_home_custom() {
    radar_show_home();
    radar::knobEnter();   // re-attach style + land in the default view (knob released)
    g_radarViewActive = true;    // adsb_task may now poll; see g_radarViewActive above
}
static void radar_turn_select(int delta) { radar::knobTurn(delta); }
static void radar_press_custom_or_theme() { radar::knobPress(); }
static void radar_exit_release_style() { radar::knobExit(); g_radarViewActive = false; }
void host_wx_zoom_set(int tier);   // defined below, near the other weather-units hosts
int  host_wx_zoom_tier();

// Knob push while on Weather: one cycle through everything the app shows, no touch
// needed — 50mi -> 100mi radar zoom, then the 3-day forecast, then back to 50mi.
// Satellite clouds isn't in this cycle (see ui_set_weather_forecast()'s comment).
static void weather_press_cycle() {
    // Lean redesign: one fixed 50mi radar range, no user-selectable zoom (see
    // docs/lean-weather-radar-redesign.md). The knob push just toggles forecast <-> radar
    // map; the old 100mi tier and the re-fetch it forced are gone. g_wxZoomTier is pinned
    // to 0 (50mi) in loadSettings, so the radar map is always the 50mi view.
    //
    // 3.5.0: the push changes the range, as a tap does. The forecast it used to put over the map has
    // been an app of its own for long, and lay across the town's name.
    host_wx_tap();
}

// Recovery-reboot warning: the knob's hold-to-reboot is meant for a genuinely stuck
// device, but a silent multi-second countdown means a thumb resting on the button
// during normal browsing can trigger it by accident with zero warning. This shows a
// big on-screen countdown starting partway into any hold, so you can just let go.
static constexpr uint32_t HOLD_WARNING_START_MS = 2500;   // when the countdown appears
static lv_obj_t *g_holdWarning    = nullptr;
static lv_obj_t *g_holdWarningLbl = nullptr;

static void build_hold_warning() {
    g_holdWarning = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(g_holdWarning);
    lv_obj_set_size(g_holdWarning, SCREEN_W, SCREEN_H);
    lv_obj_center(g_holdWarning);
    lv_obj_set_style_bg_color(g_holdWarning, lv_color_hex(0x3A0000), 0);
    lv_obj_set_style_bg_opa(g_holdWarning, LV_OPA_80, 0);
    lv_obj_clear_flag(g_holdWarning, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    g_holdWarningLbl = lv_label_create(g_holdWarning);
    lv_obj_set_style_text_color(g_holdWarningLbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(g_holdWarningLbl, &font_de_20, 0);
    lv_obj_set_style_text_align(g_holdWarningLbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(g_holdWarningLbl);
    lv_obj_add_flag(g_holdWarning, LV_OBJ_FLAG_HIDDEN);
}

// Called every loop(): shows/updates the countdown while held past the warning
// threshold, hides it the instant the button is released (or once it actually reboots).
static void update_hold_warning() {
    if (!g_holdWarning) return;
    const uint32_t held = knob::heldMs();
    if (held < HOLD_WARNING_START_MS) {
        lv_obj_add_flag(g_holdWarning, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const uint32_t total = knob::longPressMs();
    const uint32_t remainMs = (held >= total) ? 0 : (total - held);
    char buf[64];
    snprintf(buf, sizeof(buf), tr("RELEASE TO CANCEL\n\nREBOOTING IN %lus", "LOSLASSEN ZUM ABBRECHEN\n\nNEUSTART IN %lus"),
             (unsigned long)((remainMs + 999) / 1000));
    lv_label_set_text(g_holdWarningLbl, buf);
    lv_obj_clear_flag(g_holdWarning, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_holdWarning);
}

// Countries where everyday weather is reported in Fahrenheit/miles rather than
// Celsius/km: the US (+ territories), Liberia, Myanmar. Approximated with coarse
// bounding boxes — good enough for "Automatic" mode; Settings > Weather > Units always
// lets you override it manually regardless of what this returns.
static bool is_imperial_region(double lat, double lon) {
    if (lat >= 24.0 && lat <= 49.5 && lon >= -125.0 && lon <= -66.0)  return true;   // CONUS
    if (lat >= 51.0 && lat <= 72.0 && lon >= -170.0 && lon <= -129.0) return true;   // Alaska
    if (lat >= 18.5 && lat <= 22.5 && lon >= -161.0 && lon <= -154.0) return true;   // Hawaii
    if (lat >= 4.0  && lat <= 8.6  && lon >= -11.6  && lon <= -7.3)   return true;   // Liberia
    if (lat >= 9.5  && lat <= 28.6 && lon >= 92.0   && lon <= 101.2)  return true;   // Myanmar
    return false;
}

// Resolves the current Weather units mode (0=Auto 1=Metric 2=Imperial) against the home
// location to the actual imperial/metric flag the UI needs. Called at boot and whenever
// the mode changes from Settings; home location itself only ever changes via a reboot
// (host_set_location), so there's no need to re-resolve Auto mode outside of those.
bool host_wx_is_imperial() {
    if (g_wxUnits == 1) return false;
    if (g_wxUnits == 2) return true;
    return is_imperial_region(g_settings.homeLat, g_settings.homeLon);
}
int host_wx_units_mode() { return g_wxUnits; }
void host_wx_units_set(int mode) {
    g_wxUnits = constrain(mode, 0, 2);
    Preferences p;
    p.begin("capsuleradar", false);
    p.putInt("wxUnits", g_wxUnits);
    p.end();
    ui_set_wx_units(host_wx_is_imperial());
}

int host_wx_zoom_tier() { return g_wxZoomTier; }
void host_wx_zoom_set(int tier) {
    g_wxZoomTier = constrain(tier, 0, 1);
    Preferences p;
    p.begin("capsuleradar", false);
    p.putInt("wxZoom2", g_wxZoomTier);
    p.end();
    ui_set_wx_zoom(g_wxZoomTier);
    g_wxZoomChanged = true;   // adsb_task refetches with the new range on its next pass
}

// Remember what this place is called. Separate from persist_location() because a position
// can arrive without a name (?orb setloc with bare coordinates) and a name must never
// overwrite a good one with an empty string.
static void persist_location_name(const char *name) {
    if (!name || !name[0]) return;
    g_locName = name;
    Preferences p;
    p.begin("capsuleradar", false);
    p.putString("homeName", name);
    p.end();
}

// The forecast screen's empty state tells "no WiFi" from "no answer yet".
bool host_wifi_connected() { return WiFi.status() == WL_CONNECTED; }

// For the flight tracker's location line (theme_style Radar::locText) and anything else
// that wants to say where the scope is pointed. False when nothing has ever named it, so
// the caller can draw nothing rather than an empty plate.
//
// The town only: everything from the first comma on is cut, so the lookup's "Altena, North
// Rhine-Westphalia" reads "Altena" on every screen (the owner's call, 2026-09-30). Cut here,
// on the way out, so no screen can forget to; NVS keeps the whole name.
bool host_location_name(char *out, size_t n) {
    if (!n) return false;
    snprintf(out, n, "%s", g_locName.c_str());
    if (char *comma = strchr(out, ',')) *comma = 0;
    return out[0] != 0;
}

// Write a location down. Split out of host_set_location() so the boot-time lookup can save
// a position WITHOUT the reboot below it: an Orb that restarted on its own because it
// worked out where it was would be the device reconfiguring itself, which UX-048 forbids.
static void persist_location(double lat, double lon) {
    Preferences p;
    p.begin("capsuleradar", false);
    p.putDouble("homeLat", lat);
    p.putDouble("homeLon", lon);
    // The device now knows where it is, and will not ask the network again on later boots.
    // Nothing else distinguishes "never located" from "located, and it happens to be here",
    // which is how a failed lookup used to present as a confident wrong position.
    p.putBool("locSet", true);
    // Also clears the post-Reset "needs setup" flag (see host_factory_reset()) — the
    // auto-locate path (host_locate_current()) lands here directly on success, without
    // going through host_wifi_connected_reboot(), so that was the one path that left
    // the flag stuck set and kept forcing WiFi setup open on every boot after.
    p.putBool("needsWifiSetup", false);
    p.end();
    g_locationSet = true;
}

// Move the scope to a new centre while the device is running. This is the body of the GPS
// re-centre block that used to live in loop(): GPS is gone as a location input (UX-025,
// UX-026) but the live-apply it did was the useful half, and the boot-time lookup needs
// exactly it. Everything downstream of the centre re-reads g_settings, and the aircraft
// feed has to be told explicitly or adsb_task keeps querying the old circle.
static void apply_location_live(double lat, double lon) {
    g_settings.homeLat = lat;
    g_settings.homeLon = lon;
    // Set the radius too (same formula as boot/zoom), or adsb_task re-begins with a
    // stale/zero g_requeryKm and fetches 0 aircraft.
    g_requeryKm = queryRadiusKm();
    g_requery = true;
}

// Forget that a location was ever established, and nothing else. Debug channel only
// (`?orb locreset`, see orb_link.cpp).
//
// This exists because the only other way to reach the "no location" state is a factory
// reset plus a network with no route to the internet. That is a bad test harness: it takes
// minutes, it wipes WiFi and the theme selection which have nothing to do with the thing
// under test, and it depends on arranging a broken network on purpose — which already cost
// an evening when a phone hotspot turned out to have working data and the failure path
// never ran at all.
//
// "Location not set" is the promise this firmware makes to a stranger whose lookup failed,
// and a promise nobody can re-check in seconds is one that quietly rots the next time this
// code is touched.
//
// The coordinates are deliberately left in NVS. locSet is the flag every reader consults,
// so clearing it alone reproduces exactly what a failed first-boot lookup leaves behind,
// and leaving the numbers means Settings > Location > Recent can put things back in two
// clicks. g_locateTried is set so the once-per-boot retry does not immediately undo this;
// a reboot with WiFi up is the intended way out, along with Settings > Location.
void host_location_reset() {
    Preferences p;
    p.begin("capsuleradar", false);
    p.putBool("locSet", false);
    p.end();
    g_locationSet = false;
    g_locateTried = true;   // do not re-locate until the next boot
    Serial.println("[locate] locSet cleared by ?orb locreset — the scope should now read "
                   "\"Location not set\" and stop polling. Reboot with WiFi up, or use "
                   "Settings > Location, to restore it.");
}

// Set home location from the Settings menu and reboot to re-center radar + weather
// (mirrors the web /save handler, which also restarts). Reuses the hold-warning overlay
// (built in build_hold_warning()) for a visible countdown first — a silent 250ms-later
// reboot was jarring with no explanation of what was happening or why.
//
// The reboot is fine HERE and only here: every caller is a person who just picked a place,
// and UX-049 wants a step that takes the device out of service to say so, which the
// countdown does. The boot-time lookup uses persist_location() + apply_location_live()
// instead, because nobody asked it for anything.
void host_set_location(double lat, double lon) {
    persist_location(lat, lon);

    if (g_holdWarning && g_holdWarningLbl) {
        lv_obj_clear_flag(g_holdWarning, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_holdWarning);
        for (int s = 3; s >= 1; s--) {
            char buf[48];
            snprintf(buf, sizeof(buf), tr("LOCATION SAVED\n\nRESTARTING IN %ds", "STANDORT GESPEICHERT\n\nNEUSTART IN %ds"), s);
            lv_label_set_text(g_holdWarningLbl, buf);
            lv_refr_now(NULL);
            delay(1000);
        }
    } else {
        delay(250);
    }
    ESP.restart();
}

// Settings > Reset: wipes WiFi credentials and every saved device setting (home
// location, recent cities, theme, brightness, everything under the "capsuleradar"
// Preferences namespace), then reboots straight into WiFi setup — meant for handing
// the device to someone else. Same countdown-warning pattern as host_set_location(),
// and the same WiFi-namespace erase the web /wifi-reset endpoint (handleWifi()) uses.
void host_factory_reset() {
    if (g_holdWarning && g_holdWarningLbl) {
        lv_obj_clear_flag(g_holdWarning, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_holdWarning);
        for (int s = 3; s >= 1; s--) {
            char buf[48];
            snprintf(buf, sizeof(buf), tr("FACTORY RESET\n\nRESTARTING IN %ds", "WERKSEINSTELLUNGEN\n\nNEUSTART IN %ds"), s);
            lv_label_set_text(g_holdWarningLbl, buf);
            lv_refr_now(NULL);
            delay(1000);
        }
    } else {
        delay(250);
    }

    Preferences p;
    p.begin("capsuleradar", false);
    p.clear();
    p.end();

    g_wm.resetSettings();           // best-effort driver-level erase first...
    WiFi.disconnect(false, true);   // ...keep WiFi up so the erase can actually run
    delay(100);
    nvs_handle_t h;                 // ...then the guaranteed path: wipe the driver's namespace
    if (nvs_open("nvs.net80211", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }

    // Written last, after the clear() above, so it survives it — the next boot reads
    // this and walks whoever's setting the device up straight into WiFi setup.
    Preferences p2;
    p2.begin("capsuleradar", false);
    p2.putBool("needsWifiSetup", true);
    p2.end();

    delay(200);
    ESP.restart();
}

int host_get_brightness() { return g_brightnessDay; }
void host_set_brightness(int v, bool save) {
    g_brightnessDay = constrain(v, 8, 255);
    if (save) applyBrightness();                         // the setting itself: night and idle apply
    else display::setBrightness((uint8_t)g_brightnessDay);   // a live preview shows the real level
    if (save) {
        Preferences p;
        p.begin("capsuleradar", false);
        p.putInt("bright", g_brightnessDay);
        p.end();
    }
}

// Screen-dim idle timeout (Settings > Display). 0 = always on / never dim.
uint32_t host_get_idle_ms() { return g_idleDimMs; }
void host_set_idle_ms(uint32_t ms) {
    g_idleDimMs = ms;
    display::noteActivity();                             // reset the idle clock so it doesn't dim mid-change
    Preferences p;
    p.begin("capsuleradar", false);
    p.putUInt("idledim", g_idleDimMs);
    p.end();
}

// Auto page (Settings > Display): minutes left alone before the Orb moves on to the next
// app. 0 = off. The interval is timed in loop(); see "Auto page" there.
int  host_get_auto_page_min() { return g_autoPageMin; }
void host_set_auto_page_min(int minutes) {
    g_autoPageMin = (uint16_t)(minutes < 0 ? 0 : minutes);
    Preferences p;
    p.begin("capsuleradar", false);
    p.putUShort("autopage", g_autoPageMin);
    p.end();
}

// --- Sound settings (on-device menu) ---
int  host_get_volume() { return g_volume; }
void host_set_volume(int v, bool save) {
    g_volume = constrain(v, 0, 100);
    audio_set_volume(g_volume);
    if (save) {
        Preferences p; p.begin("capsuleradar", false);
        p.putInt("vol", g_volume);
        p.end();
    }
}
bool host_sound_radar() { return g_soundRadar; }
void host_sound_set_radar(bool on) {
    g_soundRadar = on;
    Preferences p; p.begin("capsuleradar", false); p.putBool("sndRadar", on); p.end();
}
bool host_sound_chime() { return g_soundChime; }
void host_sound_set_chime(bool on) {
    g_soundChime = on;
    Preferences p; p.begin("capsuleradar", false); p.putBool("sndChime", on); p.end();
}
void host_sound_preview_chime() { if (audio_present()) audio_play(AUDIO_CHIME); }
void host_sound_preview_beep()  { if (audio_present()) audio_play(AUDIO_NEW); }

// The chime picker (Settings > Sound > Chime sound), now spanning every theme on the card as
// well as the ones baked into flash. Settings drives the picker entirely through these five
// functions and needed no changes at all to gain them.
//
// The hour belongs to the DEVICE, not to the worn theme: somebody wearing Steam Punk can ring
// Modern's chime without changing what their clock looks like. A sound you hear once an hour
// and a dial you look at all day are not the same choice.
//
// chime_library persists WHICH chime rather than its position in the list, because installing
// or deleting a theme moves everything after it and a stored index would quietly start meaning
// something else.
int  host_chime_count()            { return chime_library::count(); }
const char *host_chime_name(int i) { return chime_library::name(i); }
int  host_chime_index()            { return chime_library::selected(); }
void host_chime_set(int i)         { chime_library::select(i); }
void host_chime_preview(int i)     { if (audio_present()) chime_library::preview(i); }

void host_recents_add(const char *name, double lat, double lon);   // defined below

// Approximate current location from the public IP (city-level; no GPS on this board).
// Reboots via host_set_location() on success and never returns; returns false quietly
// on failure so a caller that needs a location set either way (first-boot WiFi setup)
// can fall back to something else instead of getting stuck waiting for a reboot that
// isn't coming.
// Build a POSIX TZ string (fixed offset, no DST) from a UTC offset in seconds, as ip-api's
// "offset" field reports it. Correct year-round for zones that don't observe DST (Arizona,
// most of Asia); for DST zones it's correct as of when the device located and drifts an
// hour after the next DST change until it re-locates. Fixed-offset because deriving proper
// POSIX DST rules would need a full timezone database the device doesn't carry.
static void posix_tz_from_offset(long offsetSec, char *out, size_t n) {
    const long offMin  = offsetSec / 60;    // minutes east of UTC (Arizona: -420)
    const long westMin = -offMin;           // POSIX offset field is positive west of UTC
    const char sign = offMin < 0 ? '-' : '+';
    const int aH = (int)(labs(offMin) / 60), aM = (int)(labs(offMin) % 60);
    const int wh = (int)(westMin / 60),       wm = (int)(labs(westMin) % 60);
    if (aM == 0) snprintf(out, n, "<%c%02d>%d", sign, aH, wh);
    else         snprintf(out, n, "<%c%02d%02d>%d:%02d", sign, aH, aM, wh, wm);
}

// Ask the network where it is. ONE copy of the lookup, shared by the two callers below,
// because they differ only in what they do afterwards: the Settings item reboots to apply,
// and the boot-time retry must not. Fills lat/lon and records the city in recents and the
// timezone in NVS — both of those belong to the lookup rather than to either caller, since
// they are true the moment the answer arrives however it gets applied.
//
// Returns false on any failure, having changed nothing but possibly the timezone.
static bool ip_lookup_location(double &lat, double &lon) {
    if (WiFi.status() != WL_CONNECTED) return false;
    WiFiClient client;
    HTTPClient http;
    http.setConnectTimeout(4000);
    http.setTimeout(6000);
    // Ask for `offset` (UTC offset in seconds) alongside the position so the clock's
    // timezone follows the located region, not just the map centre.
    if (!http.begin(client, "http://ip-api.com/json/?fields=status,message,city,region,lat,lon,offset")) return false;
    const int code = http.GET();
    if (code != 200) { http.end(); return false; }
    String body = http.getString();
    http.end();
    JsonDocument doc;
    if (deserializeJson(doc, body)) return false;
    if (String((const char *)(doc["status"] | "")) != "success") return false;
    const double la = doc["lat"] | 1000.0;
    const double lo = doc["lon"] | 1000.0;
    if (!(la >= -90 && la <= 90 && lo >= -180 && lo <= 180)) return false;

    const char *city   = doc["city"]   | "";
    const char *region = doc["region"] | "";
    if (city[0]) {
        char nm[40];
        snprintf(nm, sizeof(nm), "%s%s%s", city, region[0] ? ", " : "", region);
        host_recents_add(nm, la, lo);            // remember where we landed
        persist_location_name(nm);               // and what it is called
    }
    // Derive + persist the timezone, so the clock reads local wherever this landed.
    const long off = doc["offset"] | 0x7FFFFFFFL;
    if (off != 0x7FFFFFFFL && off >= -50400 && off <= 50400) {
        char tz[24];
        posix_tz_from_offset(off, tz, sizeof(tz));
        Preferences p;
        p.begin("capsuleradar", false);
        tz_store(p, tz, TZ_SRC_LOCATED);   // a bare offset; the next forecast adds summer time
        p.end();
        Serial.printf("[locate] tz offset %lds -> %s\n", off, tz);
    }
    lat = la; lon = lo;
    return true;
}

// A position from Orb Studio, over the cable. UX-025 says the Orb has two location inputs,
// the network it joins and a place the owner picks; this is the second one, picked on the
// computer that is already plugged in rather than typed a letter at a time on the dial.
//
// It exists because IP geolocation is only as good as the ISP. It put one builder fifty
// kilometres away in the wrong county, watching London's traffic from Herefordshire, and
// CanadianAvenger's old ISP would have put him in Montreal while he sat in Toronto. A
// browser can do far better: it has WiFi positioning, and it knows its own timezone, which
// the IP lookup only ever guessed at from the same wrong place.
//
// NO RESTART, unlike Settings > Location, and that is the point of doing it here. Somebody
// is standing in Studio with a cable in their hand; taking the device out of service would
// drop the serial session they are using and leave the page hunting for an Orb that is
// rebooting. persist_location() and apply_location_live() exist precisely so a location can
// be applied without a restart, and the boot-time lookup already uses them that way.
void host_set_location_from_studio(const char *name, double lat, double lon,
                                   long tzOffsetSec, bool haveTz) {
    if (name && name[0]) { host_recents_add(name, lat, lon); persist_location_name(name); }
    // The browser's own timezone, which beats the IP lookup's guess for the same reason the
    // position does. Stored the same way and in the same format; the clock reads local from
    // the next second, with no restart, because tzset() is all that stands behind it.
    if (haveTz && tzOffsetSec >= -50400 && tzOffsetSec <= 50400) {
        char tz[24];
        posix_tz_from_offset(tzOffsetSec, tz, sizeof(tz));
        Preferences p;
        p.begin("capsuleradar", false);
        tz_store(p, tz, TZ_SRC_LOCATED);   // a bare offset; the next forecast adds summer time
        p.end();
        setenv("TZ", g_tz.c_str(), 1);
        tzset();
        Serial.printf("[studio] tz offset %lds -> %s\n", tzOffsetSec, tz);
    }
    persist_location(lat, lon);
    apply_location_live(lat, lon);
    Serial.printf("[studio] location set to %.5f,%.5f%s%s\n", lat, lon,
                  (name && name[0]) ? " " : "", (name && name[0]) ? name : "");
}

// Settings > Location > Current, and the tail of first-boot WiFi setup. Somebody asked for
// this, so applying it by restarting is honest and is announced by the countdown inside
// host_set_location(). Returns false only if the lookup failed, in which case it has not
// rebooted and the caller still has a screen to put a message on.
bool host_locate_current() {
    double lat = 0, lon = 0;
    if (!ip_lookup_location(lat, lon)) return false;
    host_set_location(lat, lon);   // saves + reboots — does not return
    return true;
}

// The same lookup, for a device that has never had a location established: one attempt per
// boot, applied WITHOUT a restart. Nobody asked for this one, so it may not take the device
// out of service to apply itself (UX-048) — persist_location() and apply_location_live()
// exist to make that possible.
//
// This is the path that stops a failed first-boot lookup from being permanent. Before it,
// a stranger whose network blocked the lookup during setup sat on the compiled default
// forever, with no retry and nothing on the dial admitting the position was a guess.
static void host_locate_if_unset() {
    if (g_locationSet) return;
    double lat = 0, lon = 0;
    if (!ip_lookup_location(lat, lon)) {
        Serial.println("[locate] no location set and the lookup failed; "
                       "the scope will say so until one is picked in Settings");
        return;
    }
    persist_location(lat, lon);
    apply_location_live(lat, lon);
    Serial.printf("[locate] located to %.4f, %.4f without a restart\n", lat, lon);
}

// Free city search (Open-Meteo geocoding, no key). Fills names/lats/lons with up to
// maxN matches for the query; returns the count. Runs synchronously (~1s).
// The city search, off the UI thread.
//
// It used to run right here, called from Settings on the UI thread: an HTTP lookup with a
// 4 s connect and 6 s read budget, every time the typing paused. The screen and the knob
// froze for as long as the geocoder took, and on a heap this short of internal RAM the
// String body could fail outright; the owner met it as "the Orb hung while I typed a city"
// (2026-10-03). Now Settings asks (host_geocode_request) and polls (host_geocode_result),
// the network task does the fetch, streamed into PSRAM like the weather tiles, and the
// knob keeps working throughout.
static volatile int g_geoState = 0;            // 0 idle, 1 asked, 2 answered
static char   g_geoQuery[64] = "";
static char   g_geoNames[4][40];
static double g_geoLat[4], g_geoLon[4];
static int    g_geoCount = 0;

static int geocode_fetch(const char *query, char names[][40], double *lats, double *lons, int maxN) {
    if (WiFi.status() != WL_CONNECTED || !query || strlen(query) < 2) return 0;
    // Percent-encode anything that is not plainly safe in a query value (the search keyboard
    // has a comma, for "Leeds, UT").
    char url[256];
    int n = snprintf(url, sizeof(url), "http://geocoding-api.open-meteo.com/v1/search?name=");
    for (const char *p = query; *p && n < (int)sizeof(url) - 40; ++p) {
        const unsigned char c = (unsigned char)*p;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') url[n++] = (char)c;
        else n += snprintf(url + n, sizeof(url) - n, "%%%02X", c);
    }
    snprintf(url + n, sizeof(url) - n, "&count=%d&language=en&format=json", maxN);
    uint8_t *body = nullptr; size_t len = 0;
    if (!net_fetch_psram(url, ADSB_USER_AGENT, &body, &len, 32768, 4000, 8000)) return 0;
    JsonDocument filter;
    filter["results"][0]["name"] = true; filter["results"][0]["admin1"] = true;
    filter["results"][0]["country_code"] = true;
    filter["results"][0]["latitude"] = true; filter["results"][0]["longitude"] = true;
    JsonDocument doc;
    const bool bad = (bool)deserializeJson(doc, (const char *)body, len, DeserializationOption::Filter(filter));
    heap_caps_free(body);
    if (bad) return 0;
    int k = 0;
    for (JsonObjectConst r : doc["results"].as<JsonArrayConst>()) {
        if (k >= maxN) break;
        const char *name   = r["name"]   | "";
        const char *admin1 = r["admin1"] | "";
        const char *cc     = r["country_code"] | "";
        const char *sub    = admin1[0] ? admin1 : cc;
        snprintf(names[k], 40, "%s%s%s", name, sub[0] ? ", " : "", sub);
        lats[k] = r["latitude"]  | 1000.0;
        lons[k] = r["longitude"] | 1000.0;
        if (lats[k] <= 90 && lats[k] >= -90) k++;
    }
    return k;
}

void host_geocode_request(const char *query) {
    snprintf(g_geoQuery, sizeof(g_geoQuery), "%s", query ? query : "");
    g_geoState = 1;
}

// -1 while the lookup is still running; otherwise how many places it found (0 = none, or no
// network), copied out, and the slot is free again.
int host_geocode_result(char names[][40], double *lats, double *lons, int maxN) {
    if (g_geoState != 2) return -1;
    const int n = g_geoCount < maxN ? g_geoCount : maxN;
    for (int i = 0; i < n; ++i) {
        memcpy(names[i], g_geoNames[i], 40);
        lats[i] = g_geoLat[i]; lons[i] = g_geoLon[i];
    }
    g_geoState = 0;
    return n;
}

// Network task: answer a waiting search. Called whether or not the link is up, so a search
// made without WiFi answers "nothing" at once instead of waiting forever.
static void geocode_service() {
    if (g_geoState != 1) return;
    char q[64];
    snprintf(q, sizeof(q), "%s", g_geoQuery);
    const uint32_t t0 = millis();
    g_geoCount = geocode_fetch(q, g_geoNames, g_geoLat, g_geoLon, 4);
    Serial.printf("[geocode] '%s': %d place(s) in %lu ms\n", q, g_geoCount, (unsigned long)(millis() - t0));
    if (strcmp(q, g_geoQuery) == 0) g_geoState = 2;   // a newer question was asked meanwhile: answer that one
}

// ---- recent cities (small list persisted in NVS, survives the reboot on location change) ----
static const int RECENTS_MAX = 8;

int host_recents_get(char names[][40], double *lats, double *lons, int maxN) {
    Preferences p;
    p.begin("capsuleradar", true);
    String blob = p.getString("recents", "");
    p.end();
    if (blob.length() == 0) return 0;
    JsonDocument doc;
    if (deserializeJson(doc, blob)) return 0;
    JsonArrayConst arr = doc.as<JsonArrayConst>();
    int n = 0;
    for (JsonObjectConst r : arr) {
        if (n >= maxN) break;
        snprintf(names[n], 40, "%s", (const char *)(r["n"] | ""));
        lats[n] = r["la"] | 1000.0;
        lons[n] = r["lo"] | 1000.0;
        if (names[n][0] && lats[n] <= 90 && lats[n] >= -90) n++;
    }
    return n;
}

void host_recents_add(const char *name, double lat, double lon) {
    if (!name || !name[0]) return;
    char   names[RECENTS_MAX][40];
    double lats[RECENTS_MAX], lons[RECENTS_MAX];
    const int n = host_recents_get(names, lats, lons, RECENTS_MAX);
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    { JsonObject o = arr.add<JsonObject>(); o["n"] = name; o["la"] = lat; o["lo"] = lon; }
    int count = 1;
    for (int i = 0; i < n && count < RECENTS_MAX; ++i) {
        if (strcmp(names[i], name) == 0) continue;      // the new front entry already covers it
        JsonObject o = arr.add<JsonObject>();
        o["n"] = names[i]; o["la"] = lats[i]; o["lo"] = lons[i];
        count++;
    }
    String out;
    serializeJson(doc, out);
    Preferences p;
    p.begin("capsuleradar", false);
    p.putString("recents", out);
    p.end();
}

// Like host_set_location but records the named city in the recents list first (then reboots).
void host_set_location_named(const char *name, double lat, double lon) {
    host_recents_add(name, lat, lon);
    persist_location_name(name);
    host_set_location(lat, lon);
}

// --- On-device WiFi setup (Settings > WiFi) --------------------------------------
// Lets the user scan/select/enter-password entirely from the knob+touchscreen, no
// phone or captive portal needed. Scanning is async (WiFi.scanNetworks(true)) so it
// never blocks the UI thread; settings_view.cpp polls host_wifi_scan_result() from a
// timer. Connecting hands off cleanly from WiFiManager's non-blocking portal, then
// mirrors WiFiManager's own approach on success: reboot for a clean start, since this
// chip's WiFi/web/mDNS stack doesn't reliably hot-swap networks in place.
//
// A station that is still trying to join a network the Orb cannot reach is "connecting" for
// as long as it keeps trying, and the driver refuses to scan while it is: scanNetworks()
// fails at once ("wifi:sta is connecting, return error"), the list comes back empty, and
// Settings > WiFi offers nothing but Rescan. The reconnect loop in the network task and the
// SDK's own auto-reconnect keep it trying for ever, so with the saved network gone (a guest
// WiFi out of range, a router replaced) there was no way to choose another one. Reported by
// the owner, seen in the log on 2026-10-01.
//
// Dropping the attempt is not enough on its own. The attempt that is cut off ends with
// "no AP found", which the core treats as reconnectable (STA.cpp), so with auto-reconnect on
// it starts the next attempt at once and the scan is refused again; the first version of
// this fix did exactly that on the Orb. So, when not connected: auto-reconnect goes OFF for
// the scan, the attempt is dropped (credentials untouched: eraseap false), the network
// task's own retry stands down, and a refused scan is started again from
// host_wifi_scan_result() for a few seconds, without blocking, because the radio can take
// over a second to let go of the attempt it was in (measured: the first scan after boot was
// still refused 600 ms after the disconnect, the next one a few seconds later was not). The
// network task turns auto-reconnect back on when the hold ends. Here, in the functions every
// scan goes through, rather than at the Settings call site.
static uint32_t s_scanRetryUntil = 0;
void host_wifi_scan_start() {
    if (WiFi.status() != WL_CONNECTED) {
        g_wifiScanHoldUntil = millis() + 20000UL;   // past the scan, and past a person reading it
        g_wifiScanPausedAuto = true;
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(false /*wifioff*/, false /*eraseap*/);
    }
    s_scanRetryUntil = millis() + 6000UL;
    WiFi.scanNetworks(true /*async*/);   // refused or not, the result poll takes it from here
}

// Returns: -1 = scan still running, -2 = scan failed, >=0 = number of networks written.
// Deduplicates repeated SSIDs (multiple access points/bands) to the strongest signal.
int host_wifi_scan_result(char names[][33], int8_t *rssi, bool *isOpen, int maxN) {
    const int16_t n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return -1;
    if (n == WIFI_SCAN_FAILED || n < 0) {
        // Refused while the radio was still letting go of a connect attempt: ask again until
        // the deadline, and report "still running" meanwhile, so Settings keeps its
        // "Scanning..." rather than an empty list.
        if ((int32_t)(millis() - s_scanRetryUntil) < 0) {
            WiFi.scanNetworks(true /*async*/);
            return -1;
        }
        Serial.println("[wifi] scan refused by the driver");
        return -2;
    }
    int count = 0;
    for (int i = 0; i < n && count < maxN; ++i) {
        String ssid = WiFi.SSID(i);
        if (ssid.length() == 0) continue;
        int dupIdx = -1;
        for (int j = 0; j < count; ++j) if (strcmp(names[j], ssid.c_str()) == 0) { dupIdx = j; break; }
        const int8_t r = (int8_t)WiFi.RSSI(i);
        if (dupIdx >= 0) { if (r > rssi[dupIdx]) rssi[dupIdx] = r; continue; }   // keep the stronger AP
        snprintf(names[count], 33, "%s", ssid.c_str());
        rssi[count] = r;
        isOpen[count] = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
        count++;
    }
    return count;
}

// THE STRONGEST ACCESS POINT, NOT THE FIRST (from Mark Gavin's fork, 2026-12-20). A house
// with a mesh or a repeater has several access points sharing one network name. Left to its
// defaults the driver stops at the first one that answers and stays there for as long as the
// link holds. So it listens on every channel, which makes each join a little slower, and
// takes the loudest. setScanMethod()/setSortMethod() cover every WiFi.begin(ssid, pass);
// power-up and the driver's own reconnects go by the network in the driver's store, which
// keeps its own copy of both settings, so that copy is corrected once. Same SSID and password
// written back, so nothing the owner saved changes. Never moves an Orb that is connected.
// After WiFi.mode(), before anything joins.
static void wifi_join_strongest() {
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    wifi_config_t cur = {};
    if (esp_wifi_get_config(WIFI_IF_STA, &cur) != ESP_OK || !cur.sta.ssid[0]) return;
    if (cur.sta.scan_method == WIFI_ALL_CHANNEL_SCAN &&
        cur.sta.sort_method == WIFI_CONNECT_AP_BY_SIGNAL) return;
    cur.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    cur.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    const esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &cur);
    Serial.printf("[wifi] the stored network now joins the strongest access point (%s)\n",
                  esp_err_to_name(err));
}

// TRY a network without committing to it. The credentials are a candidate until the Orb has
// actually associated; host_wifi_commit_credentials() below is what makes them permanent.
//
// WiFi.persistent() is the whole fix. Its default on this core is TRUE, so WiFi.begin()
// writes the SSID and password into the driver's own NVS (nvs.net80211) AT THE CALL, before
// a single packet is exchanged — on intent, with no fact behind it. Pressing OK on a
// neighbour's network with a wrong password therefore destroyed the working network the
// owner already had, and a power cycle brought the Orb back asking to be set up again. That
// is UX-021: setup, once completed, stays completed, and a mistyped password is a weaker
// event than the power loss and firmware updates that requirement already survives.
//
// This is the SECOND time this exact fault has shipped. main.cpp's own comment dated
// 2026-08-15 records the first: a secrets.h fallback called WiFi.begin() at boot, "it
// overwrote the user's real saved network on EVERY boot... the device came up in the config
// portal with its good credentials already gone." That call site was fixed and the lesson
// written down. This one reintroduced it from Settings, because the lesson lived in a
// comment beside the old caller rather than in the function every caller goes through.
// Copy whatever network is currently stored into OUR namespace, before anything is allowed
// to disturb it. Restored by host_wifi_restore_credentials() if the attempt fails.
//
// This exists because the previous fix did not work and cost its owner a second setup. That
// one set WiFi.persistent(false) before WiFi.begin(), on the understanding that begin()
// would then leave the stored config alone. Whatever the driver actually does, it is not
// that: a failed attempt against a neighbour's network still destroyed a working one.
//
// So this does not reason about the driver at all. capsuleradar is our namespace and nothing
// in the WiFi stack touches it, so a copy kept there survives whatever begin() decides to do
// to nvs.net80211. The password is written alongside the SSID; it already lives in plain
// form in the driver's own namespace on the same flash, so this moves no secret anywhere it
// was not already, and it is never logged.
static void wifi_backup_credentials() {
    wifi_config_t cur = {};
    if (esp_wifi_get_config(WIFI_IF_STA, &cur) != ESP_OK) return;
    if (cur.sta.ssid[0] == '\0') return;          // nothing stored yet, nothing to protect
    Preferences p;
    p.begin("capsuleradar", false);
    p.putString("wifiBakSsid", (const char *)cur.sta.ssid);
    p.putString("wifiBakPass", (const char *)cur.sta.password);
    p.end();
    Serial.printf("[wifi] stored network '%s' backed up before the attempt\n",
                  (const char *)cur.sta.ssid);
}

// Put it back. Called when an attempt fails or times out, so a wrong password on somebody
// else's network can never cost the owner the network they had.
static void wifi_restore_credentials() {
    Preferences p;
    p.begin("capsuleradar", true);
    const String ssid = p.getString("wifiBakSsid", "");
    const String pass = p.getString("wifiBakPass", "");
    p.end();
    if (ssid.isEmpty()) return;
    WiFi.persistent(true);
    WiFi.begin(ssid.c_str(), pass.c_str());
    Serial.printf("[wifi] attempt failed; restored '%s'\n", ssid.c_str());
}

static void wifi_clear_backup() {
    Preferences p;
    p.begin("capsuleradar", false);
    p.remove("wifiBakSsid");
    p.remove("wifiBakPass");
    p.end();
}

// The stored network's NAME, for ?orb wifisaved. Never the password: the point of the
// command is to let a failed attempt be tested without a reboot and without anybody having
// to read a secret off a screen or a serial line.
void host_wifi_saved_ssid(char *out, size_t n) {
    wifi_config_t cur = {};
    out[0] = '\0';
    if (esp_wifi_get_config(WIFI_IF_STA, &cur) == ESP_OK)
        snprintf(out, n, "%s", (const char *)cur.sta.ssid);
}

void host_wifi_restore_saved() { wifi_restore_credentials(); }
void host_wifi_forget_backup() { wifi_clear_backup(); }

// ----------------------------- the networks this Orb has joined -------------------------
//
// The driver remembers ONE network, so an Orb carried between home and work forgot one to
// learn the other, and coming back meant scanning and typing a password on the knob again
// (owner, 2026-10-02: home network fine, guest network at work never joined by itself).
// This keeps the last three networks it actually got onto, newest first, in our own
// namespace, and the reconnect loop picks from them by what a scan can see.
//
// Written in ONE place, wifi_known_note_link(), called when the link comes up, whichever
// path brought it there: Settings, the cable, the setup portal, or the driver on its own.
// So nothing can be remembered that never worked (a mistyped password never gets a link),
// and no new way of joining can forget to remember, which a call beside each joiner would.
// Same storage rule as the backup above: the password already sits in plain form in the
// driver's namespace on this flash, and it is never logged or sent anywhere.
static constexpr int WIFI_KNOWN_MAX = 3;

static int wifi_known_load(char ssid[][33], char pass[][65]) {
    Preferences p;
    p.begin("capsuleradar", true);
    int n = 0;
    for (int i = 0; i < WIFI_KNOWN_MAX; ++i) {
        char ks[10], kp[10];
        snprintf(ks, sizeof(ks), "wifiK%ds", i);
        snprintf(kp, sizeof(kp), "wifiK%dp", i);
        const String s = p.getString(ks, "");
        if (s.isEmpty()) continue;
        snprintf(ssid[n], 33, "%s", s.c_str());
        snprintf(pass[n], 65, "%s", p.getString(kp, "").c_str());
        ++n;
    }
    p.end();
    return n;
}

// Move (or add) this network to the front. Writes nothing when it is already there with the
// same password, which is every reconnect to the usual network: no flash wear for a router
// that restarts every night.
static void wifi_known_remember(const char *ssid, const char *pass) {
    if (!ssid || !ssid[0]) return;
    if (!pass) pass = "";
    char s[WIFI_KNOWN_MAX][33], pw[WIFI_KNOWN_MAX][65];
    const int n = wifi_known_load(s, pw);
    if (n > 0 && !strcmp(s[0], ssid) && !strcmp(pw[0], pass)) return;
    char ns[WIFI_KNOWN_MAX][33], np[WIFI_KNOWN_MAX][65];
    int m = 0;
    snprintf(ns[m], 33, "%s", ssid);
    snprintf(np[m], 65, "%s", pass);
    ++m;
    for (int i = 0; i < n && m < WIFI_KNOWN_MAX; ++i) {
        if (!strcmp(s[i], ssid)) continue;             // the same network, moved to the front
        snprintf(ns[m], 33, "%s", s[i]);
        snprintf(np[m], 65, "%s", pw[i]);
        ++m;
    }
    Preferences p;
    p.begin("capsuleradar", false);
    for (int i = 0; i < WIFI_KNOWN_MAX; ++i) {
        char ks[10], kp[10];
        snprintf(ks, sizeof(ks), "wifiK%ds", i);
        snprintf(kp, sizeof(kp), "wifiK%dp", i);
        if (i < m) { p.putString(ks, ns[i]); p.putString(kp, np[i]); }
        else       { p.remove(ks); p.remove(kp); }
    }
    p.end();
    Serial.printf("[wifi] remembered '%s' (%d known)\n", ssid, m);
}

// The link is up: remember the network it is up on. The password comes from the driver's
// running config, which is what was actually used to get here.
static void wifi_known_note_link() {
    wifi_config_t cur = {};
    if (esp_wifi_get_config(WIFI_IF_STA, &cur) != ESP_OK) return;
    if (cur.sta.ssid[0] == '\0') return;
    if (WiFi.SSID() != String((const char *)cur.sta.ssid)) return;   // config and link disagree
    wifi_known_remember((const char *)cur.sta.ssid, (const char *)cur.sta.password);
}

// No link: look for any network we know and go to the strongest one in range. Returns false
// when nothing is known, or nothing known is in range, and the caller falls back to the
// driver's own reconnect. A blocking scan, on the network task, which has nothing else to do
// while there is no network. Auto-reconnect is held off around it, because a station that is
// "connecting" refuses to scan (see host_wifi_scan_start).
static bool wifi_roam_to_known() {
    char s[WIFI_KNOWN_MAX][33], pw[WIFI_KNOWN_MAX][65];
    const int n = wifi_known_load(s, pw);
    if (n == 0) return false;
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false /*wifioff*/, false /*eraseap*/);
    // Refused for a moment after the disconnect, while the driver is still winding down the
    // attempt it was in the middle of: measured on the bench as "0 seen" on every try until
    // this waited. Up to about five seconds, then give up until the next round.
    int found = WIFI_SCAN_FAILED;
    for (int attempt = 0; attempt < 10 && found < 0 && !wifi_settings_holding(); ++attempt) {
        delay(attempt == 0 ? 300 : 500);
        found = WiFi.scanNetworks(false /*async*/, false /*hidden*/);
    }
    // Settings > WiFi opened while this round was under way. The scan results belong to the
    // driver's ONE result buffer, which Settings is about to read (or is reading): deleting
    // them here, as the end of this function does, emptied the list under it ("scan refused",
    // seen on the bench 2026-12-11). So stand down without touching the results, and leave
    // auto-reconnect to the hold's end, as host_wifi_scan_start() does.
    if (wifi_settings_holding()) {
        g_wifiScanPausedAuto = true;
        Serial.println("[wifi] known-network search stood down for Settings > WiFi");
        return true;   // "handled": the caller must not start a reconnect either
    }
    int best = -1;
    int32_t bestRssi = -1000;
    for (int i = 0; i < found; ++i) {
        const String name = WiFi.SSID(i);
        for (int k = 0; k < n; ++k) {
            if (name == s[k] && WiFi.RSSI(i) > bestRssi) { best = k; bestRssi = WiFi.RSSI(i); }
        }
    }
    WiFi.scanDelete();
    WiFi.setAutoReconnect(true);
    if (best < 0) {
        Serial.printf("[wifi] none of %d known networks in range (%d seen)\n", n, found < 0 ? 0 : found);
        return false;
    }
    // Persistent on purpose: this network has worked before, and the next boot should try it
    // first rather than the one that is not here.
    WiFi.persistent(true);
    WiFi.begin(s[best], pw[best]);
    Serial.printf("[wifi] known network '%s' in range (%d dBm) - joining\n", s[best], (int)bestRssi);
    diag::log("wifi roam %s", s[best]);
    return true;
}

// The names, for ?orb wifi. Never the passwords.
int host_wifi_known_names(char out[][33], int maxN) {
    char s[WIFI_KNOWN_MAX][33], pw[WIFI_KNOWN_MAX][65];
    const int n = wifi_known_load(s, pw);
    int m = 0;
    for (int i = 0; i < n && m < maxN; ++i) snprintf(out[m++], 33, "%s", s[i]);
    return m;
}

// The join, started and then STARTED AGAIN until the driver takes it.
//
// While the station is still trying to reach the old network (an unreachable saved network
// keeps it trying for ever) the driver refuses a new connect exactly as it refuses a scan:
// "wifi:sta is connecting, return error", WiFi.begin() fails, and the new network's password
// is never even sent. The owner was told "check the password" for a password no router had
// seen (log, 2026-10-01). So, as for the scan: auto-reconnect off, the old attempt dropped,
// the network task kept out of the way, and the begin retried from
// host_wifi_connect_status() until it is accepted, without blocking. Auto-reconnect comes
// back on the moment the new attempt is under way, so a missed handshake inside it is retried
// rather than final, and the drop reasons are cleared then so the old network's "no AP found"
// is never reported as this one's.
static char     s_joinSsid[33] = "", s_joinPass[65] = "";
static bool     s_joinPending = false;
static volatile bool s_joinActive = false;   // a join is under way: drops of s_joinSsid are its own
static volatile uint8_t s_joinAuthFails = 0; // drops of s_joinSsid that blamed the password

static bool wifi_reason_is_auth(uint8_t r) {
    return r == WIFI_REASON_AUTH_FAIL || r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
           r == WIFI_REASON_HANDSHAKE_TIMEOUT || r == WIFI_REASON_802_1X_AUTH_FAILED ||
           r == WIFI_REASON_MIC_FAILURE;
}
// From the driver's event task. Only drops of the network being joined count for the join.
static void wifi_note_drop(const uint8_t *ssid, uint8_t ssidLen, uint8_t reason) {
    g_wifiLastReason = reason;
    if (!s_joinActive) return;
    if (ssidLen != strlen(s_joinSsid) || memcmp(ssid, s_joinSsid, ssidLen) != 0) return;
    g_wifiJoinReason = reason;
    if (wifi_reason_is_auth(reason) && s_joinAuthFails < 255) ++s_joinAuthFails;
}
static void wifi_note_assoc(const uint8_t *ssid, uint8_t ssidLen) {
    if (!s_joinActive) return;
    if (ssidLen != strlen(s_joinSsid) || memcmp(ssid, s_joinSsid, ssidLen) != 0) return;
    g_wifiAssociated = true;
}
static uint32_t s_joinRetryUntil = 0;
static void join_try_begin() {
    // Already in. A begin the driver "refused" has still set the new network's config, and the
    // station can come up on it moments later; beginning again then drops that live link
    // (reason 8, seen on the Orb on 2026-10-01). So a station already on this network counts
    // as the join taken.
    const bool inAlready = WiFi.status() == WL_CONNECTED && WiFi.SSID() == s_joinSsid;
    if (!inAlready && WiFi.begin(s_joinSsid, s_joinPass) == WL_CONNECT_FAILED) return;   // refused: try again
    s_joinPending = false;
    g_wifiLastReason = 0;
    g_wifiJoinReason = 0;
    s_joinAuthFails = 0;
    g_wifiAssociated = false;
    WiFi.setAutoReconnect(true);
    Serial.printf("[wifi] joining '%s'\n", s_joinSsid);
}

void host_wifi_connect(const char *ssid, const char *pass) {
    if (g_wm.getConfigPortalActive()) g_wm.stopConfigPortal();   // hand off cleanly
    wifi_backup_credentials();   // the actual protection; see above
    WiFi.persistent(false);      // belt as well as braces, on the chance it does help
    g_wifiScanPausedAuto = false;
    g_wifiScanHoldUntil = millis() + 30000UL;     // longer than Settings' 20 s attempt
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false /*wifioff*/, false /*eraseap*/);
    snprintf(s_joinSsid, sizeof(s_joinSsid), "%s", ssid);
    snprintf(s_joinPass, sizeof(s_joinPass), "%s", pass);
    g_wifiJoinReason = 0;
    s_joinAuthFails = 0;
    g_wifiAssociated = false;
    s_joinActive = true;
    s_joinPending = true;
    s_joinRetryUntil = millis() + 8000UL;
    join_try_begin();
}

// Now it is true, so now it is written. Called only once the association has actually
// succeeded, which is the fact the write was missing before.
//
// Re-begins with persistence on rather than reaching into the driver's NVS directly: the
// device is already associated with this exact network, so this is cheap, and it is the one
// path the Arduino core documents. The short wait afterwards is because a re-begin can drop
// the link for a moment, and the caller's very next act is either an HTTP location lookup or
// a reboot — neither of which wants to run through a reconnect.
void host_wifi_commit_credentials(const char *ssid, const char *pass) {
    wifi_clear_backup();     // it took, so there is nothing left to fall back to
    WiFi.persistent(true);
    WiFi.begin(ssid, pass);
    const uint32_t until = millis() + 3000;
    while (WiFi.status() != WL_CONNECTED && millis() < until) delay(50);
    Serial.printf("[wifi] credentials committed for %s (link %s)\n",
                  ssid, WiFi.status() == WL_CONNECTED ? "up" : "still settling");
}

// What the last failure was, in words Settings can show. The driver's own reasons, grouped:
// the network refused the password, the network could not be found, or something else.
const char *host_wifi_failure_text() {
    const uint8_t reason = g_wifiJoinReason;   // this network's, never the old one's
    if (wifi_reason_is_auth(reason)) return tr("Check the password.", "Passwort prüfen.");
    switch (reason) {
        case WIFI_REASON_NO_AP_FOUND:
        case WIFI_REASON_BEACON_TIMEOUT:
            return tr("Network not found.", "Netzwerk nicht gefunden.");
        case WIFI_REASON_ASSOC_FAIL:
        case WIFI_REASON_ASSOC_EXPIRE:
        case WIFI_REASON_AUTH_EXPIRE:
            return tr("The network did not answer.", "Das Netzwerk antwortet nicht.");
        case 0:
            // No drop at all. If it associated, the password was right and the address never
            // came: the router's DHCP, not the Orb's credentials.
            return g_wifiAssociated ? tr("Joined, but got no IP address.", "Verbunden, aber keine IP-Adresse.") : tr("No answer in time.", "Keine Antwort.");
        default: {
            static char buf[40];
            snprintf(buf, sizeof(buf), tr("Error %u.", "Fehler %u."), (unsigned)reason);
            return buf;
        }
    }
}

// 0 = still connecting, 1 = connected, 2 = failed/rejected.
int host_wifi_connect_status() {
    if (s_joinPending) {                       // the driver has not taken the join yet
        if ((int32_t)(millis() - s_joinRetryUntil) < 0) { join_try_begin(); return 0; }
        s_joinPending = false;
        WiFi.setAutoReconnect(true);
        Serial.println("[wifi] the driver never took the join");
        return 2;
    }
    // Judged by THIS network's own answers, not WiFi.status(). The status is the station's,
    // and right after the hand-over it still says WL_NO_SSID_AVAIL for the network the Orb
    // could not reach: that used to end the new join 0.4 s after it began (bench, 2026-12-11).
    // A password the network refused ends it at once (twice, as one lost handshake is retried
    // by the driver); anything else is left to the caller's 20 s bound, which then says why.
    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == s_joinSsid) { s_joinActive = false; return 1; }
    if (s_joinAuthFails >= 2) { s_joinActive = false; return 2; }
    return 0;
}

// Called on a successful manual connect: reboot shortly after, mirroring
// g_wm.setSaveConfigCallback() — same reasoning (clean web/mDNS start). Also clears the
// post-Reset "needs setup" flag (see host_factory_reset()) so the next boot is normal.
void host_wifi_connected_reboot() {
    Preferences p;
    p.begin("capsuleradar", false);
    p.putBool("needsWifiSetup", false);
    p.end();
    g_rebootAtMs = millis() + 1500;
}

// ----------------------------- WiFi setup over the cable ------------------------
//
// The same join the Settings screen runs with the knob, driven from Orb Studio instead:
// the owner is sitting at a computer with the cable in, so the network name and password
// come off a keyboard. Same protection as the knob path: the candidate is tried with
// persistence off, the previous network is backed up first, and only an association that
// actually happened is written. On success the Orb finds its location and restarts, which
// is what the first-boot prompt does. Polled by orb_link's "wifi-join-status".
//
// Since 2.41.2 the Orb's own web page (/network) asks for the same join, through this same
// function, so a WiFi change from the browser cannot take a shortcut the cable and the knob
// do not: no credential reaches the driver's store before an association has happened, and
// a failure puts the previous network back. The web caller starts it after a short delay,
// because the attempt drops the very connection its answer has to travel over.
static bool     g_sjActive = false;
static bool     g_sjPendingStart = false;
static uint32_t g_sjStartAtMs = 0;
static uint32_t g_sjStartMs = 0;
static char     g_sjSsid[33] = "";
static char     g_sjPass[65] = "";
static int      g_sjResult = 0;   // 0 joining, 1 joined (restart coming), 2 failed
static char     g_sjWhy[48] = "";
static const char *g_sjVia = "cable";

static void remote_wifi_start() {
    g_sjPendingStart = false;
    g_sjStartMs = millis();
    host_wifi_connect(g_sjSsid, g_sjPass);
    Serial.printf("[wifi] joining '%s' by request over the %s\n", g_sjSsid, g_sjVia);
}

static bool remote_wifi_join(const char *ssid, const char *pass, const char *via, uint32_t delayMs) {
    if (!ssid || !*ssid || strlen(ssid) > 32 || (pass && strlen(pass) > 64)) return false;
    if (g_sjActive) return false;
    snprintf(g_sjSsid, sizeof(g_sjSsid), "%s", ssid);
    snprintf(g_sjPass, sizeof(g_sjPass), "%s", pass ? pass : "");
    g_sjActive = true; g_sjResult = 0; g_sjWhy[0] = '\0';
    g_sjVia = via;
    if (delayMs) { g_sjPendingStart = true; g_sjStartAtMs = millis() + delayMs; }
    else         remote_wifi_start();
    return true;
}
static bool serial_wifi_join(const char *ssid, const char *pass) { return remote_wifi_join(ssid, pass, "cable", 0); }
static int serial_wifi_join_status(const char **why) { *why = g_sjWhy; return g_sjActive ? 0 : g_sjResult; }

static void serial_wifi_join_tick() {
    if (!g_sjActive) return;
    if (g_sjPendingStart) {
        if ((int32_t)(millis() - g_sjStartAtMs) >= 0) remote_wifi_start();
        return;
    }
    int st = host_wifi_connect_status();
    if (st == 0 && millis() - g_sjStartMs > 20000) st = 2;   // the knob path's own bound
    if (st == 0) return;
    g_sjActive = false;
    if (st == 1) {
        host_wifi_commit_credentials(g_sjSsid, g_sjPass);
        g_sjResult = 1;
        const bool web = !strcmp(g_sjVia, "web");
        Serial.printf("[wifi] joined '%s' over the %s; %s\n", g_sjSsid, g_sjVia,
                      web ? "restarting" : "locating, then restarting");
        // Over the cable this is setup, so location first, the way the first-boot prompt
        // does it; that call restarts the Orb itself on success and only returns when the
        // lookup failed. From the web page it is a move between networks of an Orb that is
        // already set up, and an IP lookup would replace a location picked by hand with a
        // city-level guess: it only restarts.
        if (web || !host_locate_current()) host_wifi_connected_reboot();
    } else {
        // Read before the restore, which moves the driver on to the old network.
        const char *why = host_wifi_failure_text();
        host_wifi_restore_saved();
        g_sjResult = 2;
        if (!strcmp(g_sjVia, "web")) snprintf(g_sjWhy, sizeof(g_sjWhy), "%s", why);
        else                         snprintf(g_sjWhy, sizeof(g_sjWhy), "could not join, check the password");
        Serial.printf("[wifi] join of '%s' failed; previous network restored\n", g_sjSsid);
    }
    g_sjPass[0] = '\0';   // never kept longer than the attempt
}

// ----------------------------- configuration web --------------------------------
static WebServer g_web(80);

// The Orb's own front page at http://theorb.local/. What a person should find here: what
// this Orb is running and wearing, and the two things the browser can do for it that the
// knob cannot (install a downloaded theme file, update the firmware over WiFi). The page
// that used to be here was Capsule Radar's configuration form, renamed, with a map to
// drag, a palette picker and a dozen radar knobs that Orb Studio and the Settings screen
// now own; the first stranger to build one found it and asked, reasonably, whether it was
// meant to be there (CanadianAvenger, 2026-09-14). It is not gone, because its endpoints
// are still what the Settings screen calls and Zion still uses the form to poke at a
// device: it lives at /legacy, unadvertised.
//
// Streamed, not assembled. This built the whole page in an Arduino String with
// reserve(2600).
//
// The fault, as observed on 2.16.63: that String came out of the ~320 KB INTERNAL heap,
// which by the time a custom theme is up is fragmented into crumbs, and the page failed in
// SILENCE — Arduino String reports an exhausted heap by quietly truncating, and send() then
// posts the truncation as a 200. Confirmed by curl against a themed Orb: /health answered
// and / did not, the only difference between them being that /health builds into a
// 420-byte stack buffer and asks the heap for nothing. Measured at the time: 2.3 KB free
// internal with a 628-byte largest block.
//
// 2.16.65 lowered the extmem threshold to 512, so a 2.6 KB String now lands in PSRAM and
// the original would most likely survive. This stays, for two reasons that do not depend
// on that number: a page assembled in a heap buffer costs memory proportional to the page
// and this one costs none at all (the static halves stream straight out of flash, and the
// largest allocation is a 200-byte stack row), and silent truncation remains the failure
// mode if it ever is short. It is also how /install has always served its own page.
//
// The body now goes out in chunks straight from flash, so the largest internal block this
// page needs is the ~200-byte row below rather than the whole document. Nothing here
// allocates proportionally to the page any more.
static const char ROOT_HEAD[] PROGMEM =
    "<!DOCTYPE html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>IronOrb</title><style>"
    "body{background:#f5f5f4;color:#2a2622;font-family:system-ui,-apple-system,sans-serif;margin:0 auto;padding:28px 20px;max-width:520px}"
    "h1{font-size:26px;margin:0 0 4px;letter-spacing:-.02em}.sub{color:#7a7570;margin:0 0 22px}"
    "h2{font-size:13px;text-transform:uppercase;letter-spacing:.08em;color:#a65e3f;margin:24px 0 8px 4px}"
    ".card{background:#fff;border:1px solid #e0e0df;border-radius:14px;padding:10px 18px 16px;margin-bottom:14px}"
    "dl{display:grid;grid-template-columns:auto 1fr;gap:6px 16px;margin:6px 0 0;font-size:15px}dt{color:#7a7570}dd{margin:0}"
    "a.b{display:block;padding:12px 14px;border:1px solid #e0e0df;border-radius:10px;color:#2a2622;text-decoration:none;margin-top:8px;font-weight:500}"
    "a.b span{float:right;color:#7a7570;font-weight:400}a.b span.off{color:#b0452e}"
    "a.b:hover{border-color:#a65e3f;color:#a65e3f}small{color:#7a7570;display:block;margin-top:14px;line-height:1.5}"
    "ul.h{margin:8px 0 0;padding-left:20px;font-size:15px;line-height:1.5}ul.h li{margin:7px 0}"
    "</style></head><body>";

// The look of every settings page (2.45.0): the start page's, light. The pages were dark
// before, each with its own copy of the same few rules.
#define WEB_CSS \
    "body{font-family:system-ui,-apple-system,sans-serif;background:#f5f5f4;color:#2a2622;max-width:520px;margin:0 auto;padding:28px 20px;line-height:1.5}" \
    "h2{font-size:24px;letter-spacing:-.01em;margin:.3em 0 .6em}" \
    "input{width:100%;box-sizing:border-box;font-size:16px;padding:9px 10px;margin:.5em 0;background:#fff;color:#2a2622;border:1px solid #d0d0cf;border-radius:9px}" \
    "button{font:600 15px system-ui;padding:9px 16px;border-radius:9px;border:1px solid #a65e3f;background:#a65e3f;color:#fff;cursor:pointer;margin:.3em .5em .3em 0}" \
    "button.alt{background:#fff;color:#a65e3f}" \
    "p.s{color:#2f7d4f}p.e,p.w{color:#b0452e}small{color:#7a7570}a{color:#a65e3f}label{color:#7a7570}" \
    "dl{display:grid;grid-template-columns:max-content 1fr;gap:.3em 1em}dt{color:#7a7570}dd{margin:0;color:#2a2622}"

// One row of the start page: a link, and on the right what it is set to (or nothing).
static void root_link(const char *href, const char *label, const char *state = nullptr, bool off = false) {
    char row[240];
    snprintf(row, sizeof(row), "<a class=b href='%s'>%s%s%s%s</a>", href, label,
             state ? (off ? "<span class=off>" : "<span>") : "", state ? state : "", state ? "</span>" : "");
    g_web.sendContent(row, strlen(row));
}

// The web name of an app: the menu's, except the Satellites, which the page manages.
static const char *app_web_name(int slot) {
#if SAT_ENABLED
    if (slot == app_shell::APP_SATS) return lang::de() ? "Satelliten-Manager" : "Satellite manager";
#endif
    return app_shell::nameAt(slot);
}
// Where an app's page is: its own page where it has settings of its own, else /app.
static void app_web_href(int slot, char *out, size_t n) {
#if MESH_ENABLED
    if (slot == app_shell::APP_MESH) { snprintf(out, n, "/meshcore"); return; }
#endif
#if LIVECAM_ENABLED
    if (slot == app_shell::APP_LIVECAM) { snprintf(out, n, "/livestream"); return; }
#endif
    if (slot == app_shell::APP_RADIO) { snprintf(out, n, "/radio"); return; }
    if (slot == app_shell::APP_AKTIEN) { snprintf(out, n, "/aktien"); return; }
    if (slot == app_shell::APP_DRUCKER) { snprintf(out, n, "/drucker"); return; }
    if (slot == app_shell::APP_PREIS) { snprintf(out, n, "/strompreis"); return; }
    snprintf(out, n, "/app?s=%d", slot);
}

bool host_podcast_enabled();
void host_podcast_set_enabled(bool on);

// The start page (2.45.0): what this Orb is, then its apps, its design and the Orb itself,
// in the Orb's language (Settings > Language, or /language here).
static void handleRoot() {
    const bool de = lang::de();
    // CONTENT_LENGTH_UNKNOWN puts the reply in chunked transfer encoding, which is what
    // lets the body leave in pieces without knowing the total up front.
    g_web.setContentLength(CONTENT_LENGTH_UNKNOWN);
    g_web.send(200, "text/html", "");
    g_web.sendContent_P(ROOT_HEAD);
    char row[260];
    snprintf(row, sizeof(row), "<h1>IronOrb</h1><p class=sub>%s</p><div class=card><dl>",
             de ? "Dieser IronOrb, &uuml;ber dein WLAN" : "This IronOrb, over your WiFi");
    g_web.sendContent(row, strlen(row));
    // The (ptr, len) overloads throughout, never the String ones: sendContent(const char *)
    // converts through an Arduino String, which is an internal-heap allocation and exactly
    // what this page is being moved off.
    snprintf(row, sizeof(row), "<dt>Firmware</dt><dd>%s</dd><dt>%s</dt><dd>%s</dd><dt>%s</dt><dd>%s</dd>",
             FW_VERSION, de ? "Theme" : "Theme", theme_style::themeLabel(), de ? "Adresse" : "Address", WiFi.localIP().toString().c_str());
    g_web.sendContent(row, strlen(row));
    {   // the update check's answer, with the way to act on it
        update_check::Status u; update_check::status(u);
        if (u.newer)
            snprintf(row, sizeof(row), "<dt>Update</dt><dd><b>%s %s</b> &middot; <a href='https://%s/'>%s</a></dd>",
                     u.latest, de ? "verf&uuml;gbar" : "available", ORB_UPDATE_PAGE, de ? "am PC installieren" : "install from a PC");
        else if (u.latest[0])
            snprintf(row, sizeof(row), "<dt>Update</dt><dd>%s</dd>", de ? "aktuell" : "up to date");
        else row[0] = 0;
        if (row[0]) g_web.sendContent(row, strlen(row));
    }
    snprintf(row, sizeof(row), "</dl></div><h2>Apps</h2><div class=card>");
    g_web.sendContent(row, strlen(row));
    char href[32];
    for (int i = 0; i < host_app_count(); ++i) {
        const int slot = host_app_slot(i);
        if (!host_app_listed(slot)) continue;
        const bool on = host_app_on(slot);
        app_web_href(slot, href, sizeof(href));
        root_link(href, app_web_name(slot), on ? (de ? "an" : "on") : (de ? "aus" : "off"), !on);
    }
    {
        const bool on = host_podcast_enabled();
        root_link("/podcast", "Podcast-Info", on ? (de ? "an" : "on") : (de ? "aus" : "off"), !on);
    }
    snprintf(row, sizeof(row), "</div><h2>%s</h2><div class=card>", de ? "Ger&auml;t" : "Device");
    g_web.sendContent(row, strlen(row));
    root_link("/install", "Theme-Manager", theme_style::themeLabel());
    root_link("/language", de ? "Sprache" : "Language", de ? "Deutsch" : "English");
    {
        char t[8] = "";
        if (alarm_clock::enabled()) snprintf(t, sizeof(t), "%02d:%02d", alarm_clock::minutes() / 60, alarm_clock::minutes() % 60);
        root_link("/alarm", de ? "Wecker" : "Alarm", alarm_clock::enabled() ? t : (de ? "aus" : "off"), !alarm_clock::enabled());
    }
    root_link("/night", de ? "Nachtmodus" : "Night mode");
    root_link("/network", de ? "WLAN" : "WiFi network");
    root_link("/updatecheck", de ? "Firmware-Update" : "Firmware update");
    // Upstream 2.16.64 guarded this link: with no OTA partition the page it points at
    // 404s, so advertising it is a lie.
#if ORB_OTA_ENABLED
    root_link("/update", de ? "Firmware &uuml;ber WLAN aufspielen" : "Update the firmware over WiFi");
#endif
    // How to work the Orb, in a few lines (2.45.0): the gestures are not obvious from the
    // device, and this is the page an owner opens first.
    g_web.sendContent(de
        ? "</div><h2>Bedienung</h2><div class=card><ul class=h>"
          "<li><b>Wischen</b> nach links oder rechts auf dem Glas: zur n&auml;chsten App.</li>"
          "<li><b>App-Men&uuml;:</b> den Knopf kurz hin und her drehen, oder auf der oberen H&auml;lfte des Glases "
          "nach unten ziehen. Drehen w&auml;hlt die App, Dr&uuml;cken &ouml;ffnet sie, nach ein paar Sekunden &ouml;ffnet sie sich von selbst.</li>"
          "<li><b>Einstellungen</b> stehen am Ende des App-Men&uuml;s. Drehen w&auml;hlt, Dr&uuml;cken &ouml;ffnet, "
          "&bdquo;Zur&uuml;ck&ldquo; verl&auml;sst sie.</li>"
          "<li><b>In einer App</b> macht der Knopf, was sie anbietet: die Erde drehen, Satelliten oder MeshCore-Nachbarn durchbl&auml;ttern.</li>"
          "<li><b>Antippen:</b> ein Flugzeug zeigt seine Karte, leerer Himmel schlie&szlig;t sie. Den Podcast-Hinweis schlie&szlig;t "
          "OK oder ein Druck auf den Knopf. Auf dem Wetterradar wechselt es zwischen 40 und 160 km, auf der Uhr f&uuml;hren "
          "die Sonnenzeiten zur Vorhersage und die Glocke zum Wecker. Im Radio startet und stoppt der runde Knopf. Klingelt der Wecker, beendet ihn ein Tippen.</li>"
          "<li><b>Strompreis:</b> am Ring entlangfahren zeigt den Preis jeder Stunde.</li>"
          "<li><b>Finger liegen lassen:</b> Schnellmen&uuml; f&uuml;r Helligkeit, Lautst&auml;rke und Nachtmodus. Unter &bdquo;Hilfe&ldquo; steht dort eine Kurzanleitung mit allen Gesten.</li></ul>"
        : "</div><h2>How to use it</h2><div class=card><ul class=h>"
          "<li><b>Swipe</b> left or right on the glass: the next app.</li>"
          "<li><b>App menu:</b> turn the knob briefly back and forth, or pull down on the upper half of the glass. "
          "Turn to choose an app, push to open it; after a few seconds it opens by itself.</li>"
          "<li><b>Settings</b> are at the end of the app menu. Turn to choose, push to open, &ldquo;Back&rdquo; to leave.</li>"
          "<li><b>Inside an app</b> the knob does what the app offers: spin the Earth, step through the satellites or MeshCore neighbours.</li>"
          "<li><b>Tap</b> an aircraft for its card, empty sky to close it. The podcast notice closes with OK or a push of the knob. "
          "On the weather radar a tap changes between 40 and 160 km; on the clock the sun times lead to the forecast and the bell to the alarm. In the radio the round button plays and stops. A ringing alarm ends with a tap.</li>"
          "<li><b>Power price:</b> follow the ring with a finger for the price of every hour.</li>"
          "<li><b>Rest a finger on the glass:</b> a quick menu for brightness, volume and night mode. &ldquo;Help&rdquo; in it is a short guide to every gesture.</li></ul>");
    g_web.sendContent(de ? "</div><small>Alles andere stellst du am IronOrb selbst ein, mit dem Knopf unter Einstellungen: Standort, "
                           "Einheiten, Reichweite, Helligkeit, Bildschirm-Abdunkeln, Ton. Wie die Bildschirme aussehen, bestimmt "
                           "das Theme.</small></body></html>"
                         : "</div><small>Everything else is set on the IronOrb itself, with the knob, under Settings: location, "
                           "units, range, brightness, when the screen dims, sound. What the screens look like is up to the "
                           "theme.</small></body></html>");
    g_web.sendContent("", 0);    // the zero-length chunk that ends a chunked body
}

// An app's on/off switch at the top of its page (2.45.0). It posts to /appset, which goes
// through host_app_set_on(), the same path as Settings > Apps on the knob. slot -1 is the
// podcast notice, which is no app in the menu but is switched the same way.
static void app_switch_html(String &h, int slot, const char *back) {
    const bool de = lang::de();
    const bool on = slot < 0 ? host_podcast_enabled() : host_app_on(slot);
    h += "<style>.sw{display:flex;align-items:center;gap:.8em;margin:1em 0 1.4em;font-weight:600}"
         ".sw input{appearance:none;-webkit-appearance:none;width:3.2em;height:1.8em;border-radius:1em;background:#cfccc8;position:relative;cursor:pointer;margin:0;transition:background .2s}"
         ".sw input:checked{background:#a65e3f}.sw input::after{content:'';position:absolute;top:.2em;left:.2em;width:1.4em;height:1.4em;border-radius:50%;background:#fff;transition:left .2s}"
         ".sw input:checked::after{left:1.6em}a.bk{color:#7a7570;text-decoration:none;font-size:.9em}</style>";
    h += "<a class=bk href='/'>&lsaquo; ";
    h += de ? "&Uuml;bersicht" : "Overview";
    h += "</a><form method=post action=/appset class=sw><input type=hidden name=s value='";
    h += String(slot);
    h += "'><input type=hidden name=b value='";
    h += back;
    h += "'><input type=hidden name=on value='";
    h += on ? "0" : "1";
    h += "'><input type=checkbox onchange='this.form.submit()'";
    if (on) h += " checked";
    h += "><span>";
    if (slot < 0) h += on ? (de ? "Hinweis an" : "Notice on") : (de ? "Hinweis aus" : "Notice off");
    else          h += on ? (de ? "App an: im Men&uuml; des IronOrbs" : "App on: in the IronOrb's menu")
                          : (de ? "App aus: nicht im Men&uuml;, ruht" : "App off: not in the menu, resting");
    h += "</span></form>";
    if (g_web.hasArg("last"))
        h += de ? "<p class=w>Mindestens eine App bleibt an.</p>" : "<p class=w>At least one app stays on.</p>";
}

// POST /appset: s = slot (-1 the podcast notice), on = 1/0, b = the page to go back to.
static void handleAppSet() {
    const int slot = g_web.arg("s").toInt();
    const bool on = g_web.arg("on") == "1";
    bool ok = true;
    if (slot < 0) host_podcast_set_enabled(on);
    else ok = host_app_set_on(slot, on);
    String b = g_web.arg("b");
    if (!b.startsWith("/") || b.startsWith("//")) b = "/";     // only pages of this Orb
    if (!ok) b += (b.indexOf('?') >= 0) ? "&last=1" : "?last=1";
    g_web.sendHeader("Location", b);
    g_web.send(303);
}

// GET /app?s=N: the page of an app without settings of its own: its switch and what it does.
static void handleAppPage() {
    const bool de = lang::de();
    const int slot = g_web.arg("s").toInt();
    if (!host_app_listed(slot)) { g_web.sendHeader("Location", "/"); g_web.send(303); return; }
    String h;
    h.reserve(2400);
    h += "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>";
    h += app_web_name(slot);
    h += "</title><style>" WEB_CSS "</style></head><body>";
    char back[24]; snprintf(back, sizeof(back), "/app?s=%d", slot);
    app_switch_html(h, slot, back);
    h += "<h2>"; h += app_web_name(slot); h += "</h2><p>";
    const char *en = "", *dt = "";
    if (slot == app_shell::APP_CLOCK) {
        dt = "Die analoge Uhr. Wie das Zifferblatt aussieht, bestimmt das Theme (<a href='/install'>Theme-Manager</a>). "
             "Ist die Uhr aus, startet der IronOrb mit der ersten App, die an ist.";
        en = "The analogue clock. What the dial looks like is up to the theme (<a href='/install'>Theme manager</a>). "
             "With the clock off, the IronOrb starts on the first app that is on.";
    } else if (slot == app_shell::APP_FLIGHT) {
        dt = "Flugzeuge in der N&auml;he, live. Ist das Flugradar aus, fragt der IronOrb keine Flugdaten ab, auch nicht im Hintergrund, "
             "und die Sonder-Warnung (Notfall, seltene Typen, Rettungshubschrauber) schweigt.</p><p>"
             "<a href='/legacy'>Flugradar-Einstellungen</a>: Mittelpunkt, Reichweite, Flugh&auml;fen, Spuren, Filter.";
        en = "Aircraft nearby, live. With the flight radar off the IronOrb asks for no flight data, not even in the background, "
             "and the special alert (emergencies, rare types, rescue helicopters) stays silent.</p><p>"
             "<a href='/legacy'>Flight radar settings</a>: centre, range, airports, trails, filters.";
    }
#if WEATHER_ENABLED
    else if (slot == app_shell::APP_WEATHER) {
        dt = "Der Regen der letzten Stunde rund um deinen Standort, 40 km oder, nach Antippen oder einem Druck auf den Knopf, 160 km. Die Bilder l&auml;dt der IronOrb nur, solange die App offen ist. "
             "Darunter liegen H&ouml;henlinien und Hauptstra&szlig;en; die H&ouml;hen holt er einmal je Standort und merkt sie sich auf der Karte.</p><p>"
             "Regen: <a href='https://www.rainviewer.com'>RainViewer</a>. H&ouml;hen: <a href='https://github.com/tilezen/joerd/blob/master/docs/attribution.md'>"
             "Mapzen Terrain Tiles</a> (Quellen dort). Stra&szlig;en: &copy; OpenStreetMap-Mitwirkende.";
        en = "The last hour's rain around your location, 40 km or, after a tap or a push of the knob, 160 km. The IronOrb loads the pictures only while the app is open. "
             "Below it lie contour lines and the main roads; it fetches the heights once per location and keeps them on the card.</p><p>"
             "Rain: <a href='https://www.rainviewer.com'>RainViewer</a>. Heights: <a href='https://github.com/tilezen/joerd/blob/master/docs/attribution.md'>"
             "Mapzen Terrain Tiles</a> (sources there). Roads: &copy; OpenStreetMap contributors.";
    }
#endif
#if FORECAST_ENABLED
    else if (slot == app_shell::APP_FORECAST) {
        dt = "Die Vorhersage als 24-Stunden-Zifferblatt. Die Wetterdaten holt der IronOrb auch, wenn diese App aus ist: "
             "die Uhr braucht sie f&uuml;r Sonnenauf- und -untergang und die Nacht-Zifferbl&auml;tter.";
        en = "The forecast as a 24-hour dial. The IronOrb fetches the weather even with this app off: "
             "the clock needs it for sunrise, sunset and the night dials.";
    }
#endif
#if GLOBE_ENABLED
    else if (slot == app_shell::APP_GLOBE) {
        dt = "Die Erde aus dem All &uuml;ber deinem Zuhause, mit Tag, Nacht und D&auml;mmerung. Den Knopf drehen dreht den Globus.";
        en = "The Earth from space over your home, with day, night and twilight. Turning the knob spins the globe.";
    }
#endif
#if SAT_ENABLED
    else if (slot == app_shell::APP_SATS) {
        dt = "ISS, Tiangong, Hubble und James Webb &uuml;ber dem Globus, mit dem n&auml;chsten &Uuml;berflug &uuml;ber dein Zuhause. "
             "Die Bahndaten holt der IronOrb einmal am Tag von CelesTrak, nur solange die App an ist.";
        en = "The ISS, Tiangong, Hubble and James Webb over the globe, with the next pass over your home. "
             "The IronOrb fetches the orbits from CelesTrak once a day, only while the app is on.";
    }
#endif
    else if (slot == app_shell::APP_STROM) {
        dt = "Deutschlands Stromnetz: oben die Netzfrequenz, unten die Netzlast mit einem gr&uuml;nen Strich, wo die erneuerbare "
             "Erzeugung steht, in der Mitte der Strommix (erneuerbar gegen fossil, der gr&ouml;&szlig;te Erzeuger, Export oder Import). "
             "Den Knopf drehen wechselt zur Seite mit allen Erzeugern und zur&uuml;ck. Der IronOrb holt die Daten h&ouml;chstens alle "
             "5 Minuten und nur, solange die App offen ist; die Erzeugung meldet die Bundesnetzagentur mit 2 bis 3 Stunden Verzug.</p><p>"
             "Daten: <a href='https://stromnetz-live.de'>stromnetz-live.de</a> (Frequenz, Last, Handel) und "
             "<a href='https://www.energy-charts.info'>Energy-Charts</a> des Fraunhofer ISE (Erzeugung, CC BY 4.0). "
             "Umriss: Natural Earth.";
        en = "Germany's power grid: the grid frequency above, the grid load below with a green mark where renewable generation "
             "stands, the power mix in the middle (renewable against fossil, the largest source, export or import). "
             "Turning the knob changes to the page with every source and back. The IronOrb fetches at most every 5 minutes and only "
             "while the app is open; generation is reported by the Bundesnetzagentur 2 to 3 hours late.</p><p>"
             "Data: <a href='https://stromnetz-live.de'>stromnetz-live.de</a> (frequency, load, trade) and Fraunhofer ISE's "
             "<a href='https://www.energy-charts.info'>Energy-Charts</a> (generation, CC BY 4.0). Outline: Natural Earth.";
    }
    else if (slot == app_shell::APP_PREIS) {
        dt = "Der heutige Strompreis f&uuml;r Haushalte am Standort des IronOrbs, wie er mit einem dynamischen Tarif gilt: "
             "B&ouml;rsenpreis plus Netzentgelt, Steuern, Umlagen und Mehrwertsteuer. Oben der Ort und der Preis jetzt, darunter "
             "der Verlauf des Tages mit dem Tagesschnitt; au&szlig;en die 24 Stunden als Balken, je teurer, desto l&auml;nger und "
             "r&ouml;ter, die Sonne steht auf der Uhrzeit, der gr&uuml;ne Bogen &uuml;ber den g&uuml;nstigsten drei Stunden, die "
             "noch kommen. Wer einen festen Tarif hat, zahlt den ganzen Tag dasselbe; f&uuml;r ihn zeigt die App, wann Strom "
             "gerade billig und meist auch gr&uuml;n ist. Nur f&uuml;r Deutschland.</p><p>"
             "Die Postleitzahl ermittelt der IronOrb einmal aus seinem Standort (auf etwa 100 m gerundet) und fragt erst wieder, "
             "wenn der Standort wechselt. Die Preise holt er h&ouml;chstens alle 15 Minuten und nur, solange die App offen ist.</p><p>"
             "Daten: <a href='https://stromnetz-live.de'>stromnetz-live.de</a> (Netzentgelt, Steuern und Umlagen nach "
             "Postleitzahl), <a href='https://www.energy-charts.info'>Energy-Charts</a> des Fraunhofer ISE (B&ouml;rsenpreis, "
             "Bundesnetzagentur / SMARD.de, CC BY 4.0), Postleitzahl: &copy; <a href='https://www.openstreetmap.org/copyright'>"
             "OpenStreetMap</a>-Mitwirkende (Nominatim). Ersatzquelle bei St&ouml;rungen: <a href='https://www.awattar.de'>aWATTar</a> (Stundenpreise).</p><p>"
             "Wer Kunde von <a href='https://tibber.com'>Tibber</a> ist, kann stattdessen die Preise des eigenen Vertrags zeigen: "
             "<a href='/strompreis'>Quelle w&auml;hlen</a>.";
        en = "Today's household power price where the IronOrb stands, as it is on a dynamic tariff: the exchange price plus "
             "network fees, taxes, levies and VAT. The place and the price now above, the day's course below with the day's "
             "average; around the edge the 24 hours as bars, longer and redder the dearer, the sun on the time now, the green "
             "arc over the cheapest three hours still to come. On a fixed tariff the price is the same all day; there the app "
             "shows when power is cheap and usually green. Germany only.</p><p>"
             "The IronOrb looks up the postcode once from its location (rounded to about 100 m) and asks again only when the "
             "location changes. Prices are fetched at most every 15 minutes and only while the app is open.</p><p>"
             "Data: <a href='https://stromnetz-live.de'>stromnetz-live.de</a> (network fees, taxes and levies by postcode), "
             "Fraunhofer ISE's <a href='https://www.energy-charts.info'>Energy-Charts</a> (exchange price, Bundesnetzagentur / "
             "SMARD.de, CC BY 4.0), postcode: &copy; <a href='https://www.openstreetmap.org/copyright'>OpenStreetMap</a> "
             "contributors (Nominatim). Stand-in during outages: <a href='https://www.awattar.de'>aWATTar</a> (hourly prices).</p><p>"
             "Customers of <a href='https://tibber.com'>Tibber</a> can show the prices of their own contract instead: "
             "<a href='/strompreis'>choose the source</a>.";
    }
    h += de ? dt : en;
    h += "</p></body></html>";
    g_web.send(200, "text/html", h);
}

// GET/POST /language: English or German, for the Orb and these pages. Restarts the Orb,
// as Settings > Language does.
static void handleLanguage() {
    if (g_web.hasArg("l")) {
        const int l = g_web.arg("l") == "de" ? lang::DE : lang::EN;
        if (l != lang::get()) {
            g_web.send(200, "text/html", l == lang::DE
                ? "<!doctype html><meta charset=utf-8><meta http-equiv=refresh content='12;url=/'><body style='font-family:system-ui;background:#f5f5f4;color:#2a2622;padding:2em'>Der IronOrb startet jetzt auf Deutsch neu &hellip;"
                : "<!doctype html><meta charset=utf-8><meta http-equiv=refresh content='12;url=/'><body style='font-family:system-ui;background:#f5f5f4;color:#2a2622;padding:2em'>The IronOrb is restarting in English &hellip;");
            delay(300);
            lang::set(l);       // restarts
            return;
        }
        g_web.sendHeader("Location", "/"); g_web.send(303); return;
    }
    const bool de = lang::de();
    String h;
    h.reserve(1200);
    h += "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>";
    h += de ? "Sprache" : "Language";
    h += "</title><style>" WEB_CSS "a.bk{color:#7a7570;text-decoration:none;font-size:.9em}</style></head><body>"
         "<a class=bk href='/'>&lsaquo; ";
    h += de ? "&Uuml;bersicht" : "Overview";
    h += "</a><h2>";
    h += de ? "Sprache" : "Language";
    h += "</h2><form method=post action=/language><button name=l value=en";
    if (de) h += " class=alt";
    h += ">English</button><button name=l value=de";
    if (!de) h += " class=alt";
    h += ">Deutsch</button></form><p><small>";
    h += de ? "F&uuml;r den IronOrb und diese Seiten. Ein Wechsel startet den IronOrb neu. Am IronOrb: Einstellungen &gt; Sprache."
            : "For the IronOrb and these pages. A change restarts the IronOrb. On the IronOrb: Settings &gt; Language.";
    h += "</small></p></body></html>";
    g_web.send(200, "text/html", h);
}

// /updatecheck: asks GitHub at once and shows the answer. The page reloads itself while the
// check runs (a few seconds), then says what there is and links the install page.
static void handleUpdateCheck() {
    const bool de = lang::de();
    if (g_web.hasArg("go")) { update_check::checkNow(); g_web.sendHeader("Location", "/updatecheck"); g_web.send(303); return; }
    update_check::Status u; update_check::status(u);
    String h;
    h.reserve(2600);
    h += "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>";
    if (u.checking) h += "<meta http-equiv=refresh content=3>";
    h += "<title>Update</title><style>body{font-family:system-ui,sans-serif;background:#f5f5f4;color:#2a2622;max-width:34em;margin:2em auto;padding:0 1em;line-height:1.5}"
         ".card{background:#fff;border:1px solid #e0e0df;border-radius:14px;padding:16px 18px;margin-bottom:14px}"
         "a.b{display:inline-block;padding:10px 16px;border:1px solid #a65e3f;border-radius:10px;color:#a65e3f;text-decoration:none;font-weight:600}"
         "small{color:#7a7570}</style></head><body><h1>Firmware</h1><div class=card>";
    h += de ? "<p>Installiert: <b>" : "<p>Installed: <b>";
    h += FW_VERSION; h += "</b><br>";
    if (u.checking)         h += de ? "Frage GitHub &hellip;" : "Asking GitHub &hellip;";
    else if (u.newer)     { h += de ? "Neu auf GitHub: <b>" : "New on GitHub: <b>"; h += u.latest; h += "</b>"; }
    else if (u.latest[0])   h += de ? "Das ist die neueste Version." : "That is the latest version.";
    else                    h += de ? "GitHub war nicht zu erreichen." : "GitHub could not be reached.";
    h += "</p>";
    if (u.newer) {
        h += "<p><a class=b href='https://" ORB_UPDATE_PAGE "/'>";
        h += de ? "Zur Installationsseite" : "To the install page";
        h += "</a></p>";
        h += de ? "<p><small>So geht's: Die Seite am PC in <b>Chrome</b> oder <b>Edge</b> &ouml;ffnen, den IronOrb mit einem USB-C-Kabel "
                  "an den PC stecken, &bdquo;IronOrb aktualisieren&ldquo; klicken, im Fenster den Anschluss w&auml;hlen "
                  "(&bdquo;USB JTAG/serial debug unit&ldquo;) und &bdquo;Installieren&ldquo;. Nach ein bis zwei Minuten startet der "
                  "IronOrb neu. WLAN, Einstellungen und Designs bleiben erhalten.</small></p>"
                : "<p><small>How: open the page on a PC in <b>Chrome</b> or <b>Edge</b>, connect the IronOrb with a USB-C cable, "
                  "click &ldquo;Update the IronOrb&rdquo;, pick the port in the window (&ldquo;USB JTAG/serial debug unit&rdquo;) and "
                  "&ldquo;Install&rdquo;. The IronOrb restarts after a minute or two. WiFi, settings and themes are kept.</small></p>";
    }
    h += "</div><p><a href='/updatecheck?go=1'>";
    h += de ? "Jetzt pr&uuml;fen" : "Check now";
    h += "</a> &middot; <a href='/'>";
    h += de ? "Zur&uuml;ck" : "Back";
    h += "</a></p><p><small>";
    h += de ? "Der IronOrb fragt einmal am Tag selbst nach. Am IronOrb: Einstellungen &gt; Update pr&uuml;fen."
            : "The IronOrb asks once a day by itself. On the IronOrb: Settings &gt; Check for update.";
    h += "</small></p></body></html>";
    g_web.send(200, "text/html", h);
}

static void handleLegacyConfig() {
    const int th = radar::theme();
    const int ranges[] = {10, 15, 25, 30, 50, 100, 150, 250};
    // The value submitted stays in km (the device works in km); only the label is shown in
    // the user's chosen distance unit so the config page matches the screen.
    const float    ufac  = (g_units == 0) ? 0.539957f : (g_units == 2 ? 0.621371f : 1.0f);
    const char    *uname = (g_units == 0) ? "nm" : (g_units == 2 ? "mi" : "km");
    String ropts;
    for (int r : ranges) {
        char o[72];
        snprintf(o, sizeof(o), "<option value=%d%s>%.0f %s</option>",
                 r, (r == (int)(g_settings.rangeKm + 0.5f)) ? " selected" : "", r * ufac, uname);
        ropts += o;
    }
    String topts;
    for (int i = 0; i < THEME_COUNT; ++i) {
        char o[80];
        snprintf(o, sizeof(o), "<option value=%d%s>%s</option>", i, i == th ? " selected" : "", radar::themeName(i));
        topts += o;
    }
    const int idleSecs[] = {10, 20, 30, 60, 120, 300, 1800, 3600, 7200, 14400, 28800};
    const int curIdle = (int)(g_idleDimMs / 1000);
    String iopts;
    for (int sV : idleSecs) {
        char lbl[16];
        if      (sV < 60)   snprintf(lbl, sizeof(lbl), "%d s", sV);
        else if (sV < 3600) snprintf(lbl, sizeof(lbl), "%d min", sV / 60);
        else                snprintf(lbl, sizeof(lbl), "%d h", sV / 3600);
        char o[96];
        snprintf(o, sizeof(o), "<option value=%d%s>%s</option>", sV, sV == curIdle ? " selected" : "", lbl);
        iopts += o;
    }
    { char o[64]; snprintf(o, sizeof(o), "<option value=0%s>Never</option>", curIdle == 0 ? " selected" : ""); iopts += o; }
    const char *unames[] = {"Aviation (ft, kt, nm)", "Metric (m, km/h, km)", "Imperial (ft, mph, mi)"};
    String uopts;
    for (int i = 0; i < 3; ++i) {
        char o[96];
        snprintf(o, sizeof(o), "<option value=%d%s>%s</option>", i, i == g_units ? " selected" : "", unames[i]);
        uopts += o;
    }
    const char *tlnames[] = {"Off", "Short", "Medium", "Long"};
    String tlopts;
    for (int i = 0; i < 4; ++i) {
        char o[64];
        snprintf(o, sizeof(o), "<option value=%d%s>%s</option>", i, i == g_trailLen ? " selected" : "", tlnames[i]);
        tlopts += o;
    }
    const int mxvals[] = {4, 6, 8, 10, 12};          // max aircraft on the scope (<= feed cap)
    String mxopts;
    for (int mv : mxvals) {
        char o[64];
        snprintf(o, sizeof(o), "<option value=%d%s>%d</option>", mv, mv == g_maxAc ? " selected" : "", mv);
        mxopts += o;
    }
    // minimum-altitude filter options (stored in ft; labels show ft + km for clarity)
    const struct { int ft; const char *lbl; } mavals[] = {
        {0, "Off"}, {5000, "&gt; 5,000 ft (1.5 km)"}, {10000, "&gt; 10,000 ft (3 km)"},
        {20000, "&gt; 20,000 ft (6 km)"}, {33000, "&gt; 33,000 ft (10 km)"},
    };
    String maopts;
    for (auto &mv : mavals) {
        char o[96];
        snprintf(o, sizeof(o), "<option value=%d%s>%s</option>", mv.ft, mv.ft == g_minAltFt ? " selected" : "", mv.lbl);
        maopts += o;
    }
    const char *anames[] = {"Off", "Emergencies only", "New aircraft + emergencies"};
    String aopts;
    for (int i = 0; i < 3; ++i) {
        char o[80];
        snprintf(o, sizeof(o), "<option value=%d%s>%s</option>", i, i == g_alertMode ? " selected" : "", anames[i]);
        aopts += o;
    }
    const int proxUnit[] = {0, 2, 5, 10, 25};   // 0 = off; rest in the user's distance unit
    String popts;
    for (int pv : proxUnit) {
        const float pkm = (pv == 0) ? 0.0f : (pv / ufac);   // user unit -> km (value submitted)
        const bool  sel = (pv == 0) ? (g_proximityKm <= 0.0f) : (fabsf(g_proximityKm - pkm) < 0.4f);
        char lbl[24];
        if (pv == 0) snprintf(lbl, sizeof(lbl), "Off");
        else         snprintf(lbl, sizeof(lbl), "%d %s", pv, uname);
        char o[80];
        snprintf(o, sizeof(o), "<option value=%.3f%s>%s</option>", pkm, sel ? " selected" : "", lbl);
        popts += o;
    }
    String tzopts;   // time-zone dropdown (value = index into TZOPTS; mapped to POSIX TZ on save)
    for (int i = 0; i < TZOPTS_N; ++i) {
        char o[128];
        snprintf(o, sizeof(o), "<option value=%d data-off=%d data-dst=%d%s>%s</option>",
                 i, TZOPTS[i].offMin, TZOPTS[i].dst, g_tz == TZOPTS[i].tz ? " selected" : "", TZOPTS[i].label);
        tzopts += o;
    }
    static const size_t BUFSZ = 10240;
    // PSRAM: keep this big page buffer off the scarce internal heap (the contiguous RAM
    // mbedTLS needs).
    //
    // Retried, and loud when it fails. This was `static char *buf = ps_malloc(BUFSZ)`
    // followed by `if (!buf) return;`, which is two faults in two lines. The bare return
    // sent NO HTTP RESPONSE, so the browser sat there until its own timeout and the device
    // looked wedged rather than short of memory. And `static` cached the failure: one
    // unlucky allocation — a themed Orb mid-app-switch is the easy way to get one — meant
    // this page never worked again until a reboot, however much PSRAM freed up afterwards.
    // Allocate on each attempt until one succeeds, and otherwise SAY what was missing.
    static char *buf = nullptr;
    if (!buf) buf = (char *)ps_malloc(BUFSZ);
    if (!buf) {
        char why[192];
        snprintf(why, sizeof(why),
                 "out of memory for this page: wanted %u B of PSRAM, %u KB free, "
                 "largest block %u KB", (unsigned)BUFSZ,
                 (unsigned)(ESP.getFreePsram() / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024));
        Serial.printf("[web] /legacy: %s\n", why);
        g_web.send(503, "text/plain", why);
        return;
    }
    snprintf(buf, BUFSZ,
        "<!DOCTYPE html><html><head><meta charset=utf-8>"
        "<meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>IronOrb</title>"
        "<link rel=stylesheet href='https://unpkg.com/leaflet@1.9.4/dist/leaflet.css'>"
        "<script src='https://unpkg.com/leaflet@1.9.4/dist/leaflet.js'></script>"
        "<style>"
        "*{box-sizing:border-box}"
        "body{background:#f5f5f4;color:#2a2622;"
        "font-family:system-ui,-apple-system,sans-serif;margin:0 auto;padding:20px;max-width:480px;min-height:100vh}"
        ".hd{display:flex;align-items:center;gap:12px;margin-bottom:16px}"
        ".dot{width:44px;height:44px;border-radius:50%%;border:2px solid #a65e3f;position:relative;"
        "overflow:hidden;flex:0 0 auto;box-shadow:0 0 16px rgba(166,94,63,.3)}"
        ".dot::before{content:'';position:absolute;inset:0;animation:sw 3s linear infinite;"
        "background:conic-gradient(from 0deg,rgba(166,94,63,.55),transparent 55%%)}"
        "@keyframes sw{to{transform:rotate(360deg)}}"
        "h1{color:#a65e3f;font-size:20px;margin:0}.sub{color:#7a7570;font-size:12px;margin:2px 0 0}"
        ".t{color:#a65e3f;font-size:11px;letter-spacing:1.5px;text-transform:uppercase;margin-bottom:10px;opacity:.85}"
        "label{display:block;margin:12px 0 4px;color:#7a7570;font-size:13px}"
        "input,select{width:100%%;box-sizing:border-box;padding:10px;border-radius:8px;border:1px solid #d0d0cf;"
        "background:#fff;color:#2a2622;font-size:16px}"
        "input:focus,select:focus{outline:none;border-color:#a65e3f;box-shadow:0 0 0 2px rgba(166,94,63,.18)}"
        "button{margin-top:16px;width:100%%;padding:12px;border:0;border-radius:8px;background:#a65e3f;"
        "color:#fff;font-weight:700;font-size:16px}button:active{opacity:.85}"
        ".w{background:#b0452e}.card{background:#fff;border:1px solid #e0e0df;border-radius:14px;padding:16px;margin-bottom:14px}"
        ".ft{color:#7a7570;font-size:12px;text-align:center;margin-top:6px}.ft code{color:#7a7570}"
        ".ck{width:auto;display:inline;margin-right:8px;vertical-align:middle}"
        ".sec{background:#fff!important;color:#a65e3f!important;border:1px solid #d0d0cf!important}"
        "#map{height:220px;border-radius:10px;margin:6px 0 8px;border:1px solid #d0d0cf;z-index:0}"
        "</style></head><body>"
        "<div class=hd><div class=dot></div><div><h1>IronOrb</h1><p class=sub>Live ADS-B radar &middot; configuration</p></div></div>"
        "<div class=card><div class=t>Location &amp; range</div><form method=POST action=/save>"
        "<label>Center point &mdash; tap the map or drag the pin</label>"
        "<div id=map></div>"
        "<label>Center latitude</label><input id=lat name=lat value='%.5f'>"
        "<label>Center longitude</label><input id=lon name=lon value='%.5f'>"
        // A "Use GPS for location" checkbox sat here on the -G board. Gone with the input
        // itself: the device has two location sources and no more (UX-025), and a fix that
        // quietly moved a location the owner had typed in was the manual one not winning.
        "<label>Display range</label><select name=range>%s</select>"
        "<label>Theme</label><select name=theme>%s</select>"
        "<label>Time zone</label><select name=tz>%s</select>"
        "<button>Save &amp; restart</button></form></div>"
        "<div class=card><div class=t>Display</div>"
        "<label>Brightness</label>"
        "<input type=range min=5 max=255 value='%d' oninput='b(this.value,0)' onchange='b(this.value,1)'>"
        "<label>Dim screen after</label><select onchange='d(this.value)'>%s</select>"
        "<label><input type=checkbox class=ck %s onchange='sw(this.checked)'>Show radar sweep</label>"
        "<label><input type=checkbox class=ck %s onchange='ap(this.checked)'>Show airports</label>"
        "<label><input type=checkbox class=ck %s onchange='hg(this.checked)'>Hide aircraft on the ground</label>"
        "<label>Minimum altitude</label><select onchange='ma(this.value)'>%s</select>"
        "<label><input type=checkbox class=ck %s onchange='mo(this.checked)'>Military aircraft only</label>"
        "<label><input type=checkbox class=ck %s onchange='ac(this.checked)'>Aircraft symbols by size (light, jet, wide-body, helicopter)</label>"
        "<label>Aircraft trails</label><select onchange='tl(this.value)'>%s</select>"
        "<label>Max aircraft on screen</label><select onchange='mx(this.value)'>%s</select>"
        "<label><input type=checkbox class=ck %s onchange='bt(this.checked)'>Large text (restarts the device)</label>"
        "<label>Screen rotation (degrees clockwise)</label>"
        "<input type=number min=0 max=359 step=1 value='%d' onchange='ro(this.value)'>"
        "<label>Units</label><select onchange='u(this.value)'>%s</select></div>"
        "<div class=card><div class=t>Sound</div>"
        "<label>Volume</label>"
        "<input type=range min=0 max=100 value='%d' oninput='v(this.value,0)' onchange='v(this.value,1)'>"
        "<label><input type=checkbox class=ck %s onchange='m(this.checked)'>Mute alerts</label>"
        "<label>Alert on</label><select onchange='al(this.value)'>%s</select>"
        "<label>Proximity alert</label><select onchange='px(this.value)'>%s</select>"
        "<button type=button class=sec onclick='t()'>Test ping</button></div>"
        "<div class=card><div class=t>Network</div>"
        "<p style='color:#7a7570;font-size:13px;margin:0 0 4px'>Forget the saved WiFi and reopen the setup portal.</p>"
        "<form method=POST action=/wifi><button class=w>Reset WiFi</button></form></div>"
        // The "Firmware update" link only exists when there is an OTA partition to write
        // into; otherwise it would advertise a page that 404s.
#if ORB_OTA_ENABLED
        "<p class=ft>Reach me at <code>" ORB_MDNS_ADDR "</code> &middot; <a href=/update style='color:#7a7570'>Firmware update</a> &middot; v" FW_VERSION "</p>"
#else
        "<p class=ft>Reach me at <code>" ORB_MDNS_ADDR "</code> &middot; Update over USB &middot; v" FW_VERSION "</p>"
#endif
        "<script>"
        "var C=[%.5f,%.5f];var MAP=L.map('map').setView(C,10);"
        "L.tileLayer('https://tile.openstreetmap.org/{z}/{x}/{y}.png',{maxZoom:19,attribution:'(c) OpenStreetMap'}).addTo(MAP);"
        "var MK=L.marker(C,{draggable:true}).addTo(MAP);"
        "function S(p){document.getElementById('lat').value=p.lat.toFixed(5);document.getElementById('lon').value=p.lng.toFixed(5);}"
        "MK.on('dragend',function(){S(MK.getLatLng());});"
        "MAP.on('click',function(e){MK.setLatLng(e.latlng);S(e.latlng);});"
        "setTimeout(function(){MAP.invalidateSize();},300);"
        "function b(v,s){fetch('/bright?v='+v+(s?'&save=1':''))}"
        "function v(x,s){fetch('/vol?v='+x+(s?'&save=1':''))}"
        "function m(c){fetch('/vol?mute='+(c?1:0)+'&save=1')}"
        "function t(){fetch('/vol?test=1')}"
        "function d(v){fetch('/idle?v='+v+'&save=1')}"
        "function sw(c){fetch('/sweep?v='+(c?1:0)+'&save=1')}"
        "function ap(c){fetch('/airports?v='+(c?1:0)+'&save=1')}"
        "function hg(c){fetch('/ground?v='+(c?1:0)+'&save=1')}"
        "function ma(v){fetch('/altmin?v='+v+'&save=1')}"
        "function mo(c){fetch('/milonly?v='+(c?1:0)+'&save=1')}"
        "function ac(c){fetch('/acclass?v='+(c?1:0)+'&save=1')}"
        "function tl(v){fetch('/trail?v='+v+'&save=1')}"
        "function mx(v){fetch('/maxac?v='+v+'&save=1')}"
        "function bt(c){fetch('/bigtext?v='+(c?1:0)+'&save=1')}"
        "function ro(v){fetch('/rotate?v='+v+'&save=1')}"
        "function u(v){fetch('/units?v='+v+'&save=1')}"
        "function al(v){fetch('/alerts?mode='+v+'&save=1')}"
        "function px(v){fetch('/alerts?prox='+v+'&save=1')}"
        // auto-pick the visitor's time zone from their browser clock (only if they haven't set one)
        "var TZSET=%d;(function(){if(TZSET)return;"
        "var d=new Date(),j=new Date(d.getFullYear(),0,1).getTimezoneOffset(),"
        "u=new Date(d.getFullYear(),6,1).getTimezoneOffset(),o=-Math.max(j,u),s=(j!=u)?1:0,"
        "e=document.querySelector('select[name=tz]'),b=-1,i;"
        "for(i=0;i<e.options.length;i++){if(+e.options[i].dataset.off===o&&+e.options[i].dataset.dst===s){b=i;break;}}"
        "if(b<0)for(i=0;i<e.options.length;i++){if(+e.options[i].dataset.off===o){b=i;break;}}"
        "if(b>=0)e.selectedIndex=b;})();</script></body></html>",
        g_settings.homeLat, g_settings.homeLon, ropts.c_str(), topts.c_str(),
        tzopts.c_str(),
        g_brightnessDay, iopts.c_str(), g_showSweep ? "checked" : "",
        g_showAirports ? "checked" : "", g_hideGround ? "checked" : "", maopts.c_str(), g_milOnly ? "checked" : "", g_acClass ? "checked" : "",
        tlopts.c_str(), mxopts.c_str(), g_bigText ? "checked" : "", g_rotation, uopts.c_str(),
        g_volume, g_muted ? "checked" : "", aopts.c_str(), popts.c_str(),
        g_settings.homeLat, g_settings.homeLon, (g_tz == TZ_STR ? 0 : 1));
    g_web.send(200, "text/html", buf);
}

// Nothing here used to say anything, in either direction. The page answered "Saved.
// Restarting..." and restarted whether or not a single value had been written, so a save
// that silently did nothing was indistinguishable from one that worked, and the only clue
// was the setting still being on its old value afterwards.
//
// Every branch reports itself now, and putDouble's return is actually read: it is a byte
// count, and zero means the store refused the write.
static void handleSave() {
    Preferences p;
    if (!p.begin("capsuleradar", false)) {
        Serial.println("[web] save: the settings store would not open; nothing written");
        g_web.send(500, "text/plain", "settings store unavailable");
        return;
    }
    Serial.printf("[web] save: %d argument(s)\n", g_web.args());
    for (int i = 0; i < g_web.args(); ++i)
        Serial.printf("[web]   %s = %s\n", g_web.argName(i).c_str(), g_web.arg(i).c_str());
    // Reject out-of-range coordinates so a typo can't leave the radar unusable.
    if (g_web.hasArg("lat")) {
        const double lat = g_web.arg("lat").toDouble();
        if (lat >= -90.0 && lat <= 90.0) {
            const size_t n = p.putDouble("homeLat", lat);
            Serial.printf("[web] save: homeLat=%.5f -> %u bytes\n", lat, (unsigned)n);
        } else {
            Serial.printf("[web] save: homeLat=%.5f out of range, ignored\n", lat);
        }
    }
    if (g_web.hasArg("lon")) {
        const double lon = g_web.arg("lon").toDouble();
        if (lon >= -180.0 && lon <= 180.0) {
            const size_t n = p.putDouble("homeLon", lon);
            Serial.printf("[web] save: homeLon=%.5f -> %u bytes\n", lon, (unsigned)n);
        } else {
            Serial.printf("[web] save: homeLon=%.5f out of range, ignored\n", lon);
        }
    }
    if (g_web.hasArg("range")) p.putFloat("rangeKm", g_web.arg("range").toFloat());
    if (g_web.hasArg("theme")) p.putInt("theme", g_web.arg("theme").toInt());
    if (g_web.hasArg("tz")) {
        const int i = g_web.arg("tz").toInt();
        if (i >= 0 && i < TZOPTS_N) tz_store(p, TZOPTS[i].tz, TZ_SRC_CHOSEN);
    }
    p.end();
    // The warning that used to be built here is gone with the thing it warned about. A
    // design could PIN the location, loadSettings() re-applied the pin on every boot, and
    // the coordinates typed into this box were written and immediately outranked — so this
    // page had to say "Saved" and then take it back in the next paragraph. Location is the
    // owner's now, no installed design can outrank it, and "Saved" is simply true.
    g_web.send(200, "text/html",
               "<meta http-equiv=refresh content='6;url=/'><body style='background:#f5f5f4;"
               "color:#a65e3f;font-family:sans-serif;padding:24px'>Saved. Restarting&hellip;</body>");
    delay(400);
    ESP.restart();
}

static void handleWifi() {
    g_web.send(200, "text/html",
        "<body style='background:#f5f5f4;color:#b0452e;font-family:sans-serif;padding:24px'>"
        "WiFi reset. Connect to the <b>IronOrb Setup</b> network to reconfigure.</body>");
    delay(400);                     // let the response reach the browser
    // The driver stores the saved AP in its own NVS namespace ("nvs.net80211"). On Arduino
    // core 3.x both wm.resetSettings() and WiFi.disconnect(true,true) can silently no-op
    // (they fail once the driver is off), so v1.3.19's reset still reconnected. Erasing that
    // namespace directly is unconditional — it works whatever state the WiFi driver is in.
    g_wm.resetSettings();           // best-effort driver-level erase first...
    WiFi.disconnect(false, true);   // ...keep WiFi up so the erase can actually run
    delay(100);
    nvs_handle_t h;                 // ...then the guaranteed path: wipe the driver's namespace
    if (nvs_open("nvs.net80211", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    delay(300);                     // let NVS finish committing before the reboot
    ESP.restart();
}

static void handleBright() {
    if (g_web.hasArg("v")) {
        g_brightnessDay = constrain((int)g_web.arg("v").toInt(), 0, 255);
        applyBrightness();
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putInt("bright", g_brightnessDay);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleVol() {
    if (g_web.hasArg("v"))    { g_volume = constrain((int)g_web.arg("v").toInt(), 0, 100); audio_set_volume(g_volume); }
    if (g_web.hasArg("mute")) { g_muted = g_web.arg("mute").toInt() != 0; audio_set_muted(g_muted); }
    if (g_web.hasArg("save")) {
        Preferences p;
        p.begin("capsuleradar", false);
        p.putInt("vol", g_volume);
        p.putBool("mute", g_muted);
        p.end();
    }
    if (g_web.hasArg("test")) {
        if (g_web.arg("test").toInt() == 2) audio_selftest();   // long tone, ignores mute
        else audio_play(AUDIO_NEW);
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleAlerts() {   // what triggers the alert sound (live)
    if (g_web.hasArg("mode")) g_alertMode   = constrain((int)g_web.arg("mode").toInt(), 0, 2);
    if (g_web.hasArg("prox")) {
        g_proximityKm = g_web.arg("prox").toFloat();   // km (0 = off)
        g_requeryKm = queryRadiusKm();                 // the query must cover the new alert circle
        g_requery = true;
    }
    if (g_web.hasArg("save")) {
        Preferences p;
        p.begin("capsuleradar", false);
        p.putInt("alertmode", g_alertMode);
        p.putFloat("proxkm", g_proximityKm);
        p.end();
    }
    g_web.send(200, "text/plain", "ok");
}

// http://theorb.local/livestream: the Livestream camera URL from a phone or a laptop, which
// beats spelling sixty characters with a knob. GET shows the form, a submit saves.
static void html_escape_into(String &out, const char *s) {
    for (; *s; ++s) {
        switch (*s) {
            case '&':  out += "&amp;";  break;
            case '<':  out += "&lt;";   break;
            case '>':  out += "&gt;";   break;
            case '"':  out += "&quot;"; break;
            default:   out += *s;
        }
    }
}

static void handleLivestream() {
    const bool saved = g_web.hasArg("url");
    if (saved) host_livestream_url_set(g_web.arg("url").c_str());
    String h;
    h.reserve(1400);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>"
         "<title>Livestream</title><style>" WEB_CSS "</style></head><body>";
    const bool de = lang::de();
#if LIVECAM_ENABLED
    app_switch_html(h, app_shell::APP_LIVECAM, "/livestream");
#endif
    h += "<h2>Livestream</h2>";
    if (saved) h += de ? "<p class=s>Gespeichert. Der IronOrb nutzt sie jetzt.</p>" : "<p class=s>Saved. The IronOrb uses it now.</p>";
    h += "<form method=post action=/livestream><label>";
    h += de ? "Kamera-Adresse" : "Camera URL";
    h += "<input name=url value=\"";
    html_escape_into(h, g_livestreamUrl);
    h += "\" placeholder='http://192.168.1.10:1984/api/stream.mjpeg?src=camera'></label><button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form><p><small>";
    h += de ? "Eine einfache http://-Adresse eines MJPEG-Streams oder JPEG-Schnappschusses, z. B. go2rtc mit "
              "/api/stream.mjpeg?src=NAME. Kleine Bilder (etwa 466x262, wenige KB). Leer lassen l&ouml;scht sie."
            : "A plain http:// MJPEG stream or JPEG snapshot URL, e.g. go2rtc's "
              "/api/stream.mjpeg?src=NAME. Keep frames small (about 466x262, a few KB each). Leave it empty to clear it.";
    h += "</small></p></body></html>";
    g_web.send(200, "text/html", h);
}

// http://theorb.local/radio: the Radio app's stations (2.47.0). Up to three, each a name and an
// MP3 stream address; radio::setStation() checks and stores them, and a station playing right
// now whose address changed is restarted on the new one.
static void handleRadio() {
    const bool de = lang::de();
    bool saved = false, bad = false;
    if (g_web.hasArg("u0")) {
        for (int i = 0; i < radio::MAX_STATIONS; ++i) {
            char kn[4], ku[4];
            snprintf(kn, sizeof(kn), "n%d", i);
            snprintf(ku, sizeof(ku), "u%d", i);
            String nm = g_web.arg(kn); nm.trim();
            String u  = g_web.arg(ku); u.trim();
            if (!radio::setStation(i, nm.c_str(), u.c_str())) bad = true;
        }
        saved = true;
    }
    String h;
    h.reserve(4200);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>"
         "<title>Radio</title><style>" WEB_CSS "</style></head><body>";
    app_switch_html(h, app_shell::APP_RADIO, "/radio");
    h += "<h2>Radio</h2>";
    if (saved && !bad) h += de ? "<p class=s>Gespeichert.</p>" : "<p class=s>Saved.</p>";
    if (bad) h += de ? "<p class=s>Gespeichert, aber eine Adresse wurde nicht angenommen: sie muss mit http:// oder https:// beginnen.</p>"
                     : "<p class=s>Saved, but one address was refused: it has to start with http:// or https://.</p>";
    h += "<form method=post action=/radio>";
    for (int i = 0; i < radio::MAX_STATIONS; ++i) {
        char row[160];
        snprintf(row, sizeof(row), "<label>%s %d<input name=n%d maxlength=32 value=\"", de ? "Sender" : "Station", i + 1, i);
        h += row;
        html_escape_into(h, radio::name(i));
        snprintf(row, sizeof(row), "\" placeholder='%s'></label><label>%s<input name=u%d maxlength=200 value=\"",
                 de ? "Name, z. B. WDR 2" : "Name, e.g. WDR 2", de ? "Stream-Adresse" : "Stream URL", i);
        h += row;
        html_escape_into(h, radio::url(i));
        h += "\" placeholder='https://.../stream.mp3'></label>";
    }
    h += "<button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form><p><small>";
    h += de ? "MP3-Streams (die meisten Radiosender bieten einen an, oft mit &bdquo;mp3&ldquo; und der Bitrate in der Adresse). "
              "Am IronOrb in der App Radio: gestoppt w&auml;hlt Drehen den Sender und Dr&uuml;cken spielt ab; "
              "w&auml;hrend er spielt, regelt Drehen die Lautst&auml;rke und Dr&uuml;cken stoppt. "
              "Solange das Radio spielt, holt der IronOrb keine anderen Daten (Wetter, Flugzeuge, News); "
              "wer die Radio-App verl&auml;sst, beendet den Stream. Leere Adresse l&ouml;scht den Sender."
            : "MP3 streams (most stations offer one, often with \"mp3\" and the bitrate in the address). "
              "On the IronOrb, in the Radio app: stopped, turning chooses the station and pushing plays it; "
              "while it plays, turning sets the volume and pushing stops. "
              "While the radio plays the IronOrb fetches nothing else (weather, aircraft, news); "
              "leaving the Radio app ends the stream. An empty address removes the station.";
    h += "</small></p></body></html>";
    g_web.send(200, "text/html", h);
}

// http://theorb.local/aktien: the Aktien app's shares (3.1.0). A link, an ISIN or a name; the
// network task looks it up, and the page comes back by itself until it can say what was found.
static void handleAktien() {
    const bool de = lang::de();
    using namespace aktienview;
    if (g_web.hasArg("u0")) {
        for (int i = 0; i < MAX; ++i) {
            char kn[4], ku[4];
            snprintf(kn, sizeof(kn), "n%d", i);
            snprintf(ku, sizeof(ku), "u%d", i);
            String nm = g_web.arg(kn); nm.trim();
            String u  = g_web.arg(ku); u.trim();
            if (u != symbol(i) || nm != label(i)) aktienview::set(i, nm.c_str(), u.c_str());
        }
        g_web.sendHeader("Location", "/aktien?s=1"); g_web.send(303); return;
    }
    char found[MAX][120]; Say say_[MAX]; bool wait = false;
    for (int i = 0; i < MAX; ++i) { say_[i] = say(i, found[i], sizeof(found[i])); wait |= say_[i] == SAY_SEARCHING || say_[i] == SAY_LOADING; }
    String h;
    h.reserve(5600);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>";
    if (wait) h += "<meta http-equiv=refresh content='3;url=/aktien?s=1'>";
    h += de ? "<title>Aktien</title>" : "<title>Stocks</title>";
    h += "<style>" WEB_CSS "</style></head><body>";
    app_switch_html(h, app_shell::APP_AKTIEN, "/aktien");
    h += de ? "<h2>Aktien</h2>" : "<h2>Stocks</h2>";
    if (g_web.hasArg("s") && !wait) h += de ? "<p class=s>Gespeichert.</p>" : "<p class=s>Saved.</p>";
    h += "<form method=post action=/aktien>";
    for (int i = 0; i < MAX; ++i) {
        char row[220];
        snprintf(row, sizeof(row), "<label>%d. %s<input name=u%d maxlength=250 value=\"", i + 1, de ? "Link, ISIN oder Name" : "Link, ISIN or name", i);
        h += row;
        html_escape_into(h, symbol(i));
        snprintf(row, sizeof(row), "\" placeholder='%s'></label><label>%s<input name=n%d maxlength=31 value=\"",
                 de ? "z. B. DE0007164600" : "e.g. US0378331005", de ? "Anzeigename (darf leer bleiben)" : "Name on the IronOrb (may stay empty)", i);
        h += row;
        html_escape_into(h, label(i));
        h += "\"></label><p><small>";
        const char *m = "";
        switch (say_[i]) {
            case SAY_OK:        if (found[i][0]) { h += de ? "&#10003; Gefunden: " : "&#10003; Found: "; html_escape_into(h, found[i]); } break;
            case SAY_SEARCHING: m = de ? "Wird gesucht &hellip;" : "Searching &hellip;"; break;
            case SAY_LOADING:   m = de ? "Kurs wird geholt &hellip;" : "Fetching the price &hellip;"; break;
            case SAY_NOT_FOUND: m = de ? "&#9888; Nichts gefunden, der alte Eintrag bleibt." : "&#9888; Nothing found; the old entry stays."; break;
            case SAY_WKN:       m = de ? "&#9888; Eine WKN geht leider nicht, bitte die ISIN nehmen (12 Zeichen)." : "&#9888; A WKN does not work; please use the ISIN (12 characters)."; break;
            case SAY_NO_ISIN:   m = de ? "&#9888; In diesem Link steht keine ISIN. Nimm die ISIN selbst oder den Link von Yahoo Finance." : "&#9888; There is no ISIN in that link. Use the ISIN itself or Yahoo Finance's link."; break;
            case SAY_NO_ANSWER: m = de ? "&#9888; Die Kursquelle hat nicht geantwortet." : "&#9888; The price source did not answer."; break;
            case SAY_EMPTY:     m = de ? "Leer" : "Empty"; break;
        }
        h += m;
        h += "</small></p>";
    }
    h += "<button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form><p><small>";
    h += de ? "Such die Aktie, den ETF oder den Index auf <a href='https://de.finance.yahoo.com'>Yahoo Finance</a> und f&uuml;ge den Link der "
              "Seite ein. Genauso gehen die ISIN (steht in jedem Depot), ein Link, in dem sie vorkommt (z. B. von onvista), oder der Name. "
              "Schau danach, ob das Richtige gefunden wurde: Eine ISIN kann an einer anderen B&ouml;rse landen, dann hilft der Link von "
              "Yahoo Finance. Leeres Feld entfernt den Eintrag.</small></p><p><small>"
              "Am IronOrb wechselt Drehen die Aktie. Au&szlig;en l&auml;uft der B&ouml;rsentag: gr&uuml;n nach au&szlig;en &uuml;ber dem Schlusskurs "
              "vom Vortag, rot nach innen darunter. Geholt wird nur, solange die App offen ist, h&ouml;chstens alle 15 Minuten und nicht bei "
              "geschlossener B&ouml;rse. Kurse von Yahoo Finance, nur f&uuml;r den privaten Gebrauch, ohne Gew&auml;hr und m&ouml;glicherweise verz&ouml;gert."
            : "Find the share, fund or index on <a href='https://finance.yahoo.com'>Yahoo Finance</a> and paste the page's link. The ISIN works "
              "too, as does a link that contains it, or the name. Then check that the right one was found: an ISIN can lead to another "
              "exchange, and Yahoo Finance's link settles that. An empty box removes the entry.</small></p><p><small>"
              "On the IronOrb, turning changes the share. The trading day runs round the edge: green and outwards above yesterday's close, red and "
              "inwards below it. Prices are fetched only while the app is open, at most every 15 minutes and not while the exchange is "
              "closed. Prices from Yahoo Finance, for private use, without guarantee and possibly delayed.";
    h += "</small></p></body></html>";
    g_web.send(200, "text/html", h);
}

// http://theorb.local/strompreis: where the price comes from (3.6.0), the exchange or the owner's Tibber
// contract. The key is never sent back to the browser.
static void handleStrompreis() {
    const bool de = lang::de();
    if (g_web.method() == HTTP_POST) {
        tibber::Entry e = tibber::SAVED; int seen = 0;
        if (g_web.hasArg("forget")) tibber::forget();
        else e = tibber::configure(g_web.arg("src") == "tibber", g_web.arg("key").c_str(), seen);
        char to[48] = "/strompreis";
        if (e == tibber::SAVED) preisview::sourceChanged();
        else snprintf(to, sizeof to, "/strompreis?bad=%d&n=%d", (int)e, seen);
        g_web.sendHeader("Location", to); g_web.send(303); return;
    }
    const bool on = tibber::on(), has = tibber::hasKey();
    const preisview::Say w = preisview::say();
    String h;
    h.reserve(5200);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>";
    if (on && w == preisview::SAY_ASKING && !g_web.hasArg("bad")) h += "<meta http-equiv=refresh content='3;url=/strompreis'>";
    h += de ? "<title>Strompreis</title>" : "<title>Power price</title>";
    h += "<style>" WEB_CSS "</style></head><body>";
    app_switch_html(h, app_shell::APP_PREIS, "/strompreis");
    h += de ? "<h2>Strompreis</h2>" : "<h2>Power price</h2>";
    const char *m; char why[200]; bool good = true;
    if (g_web.hasArg("bad")) {
        good = false;
        const int b = g_web.arg("bad").toInt(), n = g_web.arg("n").toInt();
        if (b == tibber::MISSING) snprintf(why, sizeof why, "%s", de ? "Es kam kein Schl&uuml;ssel an, das Feld war leer. Bitte den Schl&uuml;ssel einf&uuml;gen und dann speichern." : "No key arrived, the field was empty. Please paste the key, then save.");
        else if (b == tibber::TOO_LONG) snprintf(why, sizeof why, "%s", de ? "Das ist zu lang f&uuml;r einen Schl&uuml;ssel. Bitte nur den Schl&uuml;ssel selbst einf&uuml;gen." : "That is too long for a key. Please paste the key alone.");
        else snprintf(why, sizeof why, de ? "Es kamen nur %d Zeichen an, das ist zu kurz f&uuml;r einen Schl&uuml;ssel. Bitte den ganzen Access Token kopieren." : "Only %d characters arrived, too short for a key. Please copy the whole access token.", n);
        m = why;
    }
    else if (!on) m = de ? "Quelle: B&ouml;rsenpreis plus Entgelte, Steuern und Umlagen am Standort." : "Source: the exchange price plus fees, taxes and levies at this location.";
    else switch (w) {
        case preisview::SAY_ASKING:   m = de ? "Frage Tibber &hellip;" : "Asking Tibber &hellip;"; break;
        case preisview::SAY_RADIO:    m = de ? "Das Radio spielt; danach fragt der IronOrb Tibber." : "The radio is playing; the IronOrb asks Tibber afterwards."; break;
        case preisview::SAY_OK:       m = de ? "&#10003; Tibber liefert deine Preise." : "&#10003; Tibber delivers your prices."; break;
        case preisview::SAY_KEY:      good = false; m = de ? "Tibber lehnt den Schl&uuml;ssel ab. Bitte einen neuen erstellen und hier eintragen." : "Tibber refuses the key. Please create a new one and enter it here."; break;
        case preisview::SAY_NO_HOME:  good = false; m = de ? "Der Schl&uuml;ssel stimmt, aber zu diesem Konto gibt es keinen laufenden Vertrag mit Preisen." : "The key is right, but this account has no running contract with prices."; break;
        case preisview::SAY_NOT_EURO: good = false; m = de ? "Dieser Vertrag rechnet nicht in Euro ab. Der IronOrb zeigt nur Preise in Cent." : "This contract is not in euro. The IronOrb shows prices in euro cents only."; break;
        default:                      good = false; m = de ? "Tibber antwortet gerade nicht. Der IronOrb versucht es wieder, solange die App offen ist." : "Tibber is not answering. The IronOrb tries again while the app is open."; break;
    }
    h += good ? "<p class=s>" : "<p class=w>"; h += m; h += "</p>";
    h += "<form method=post action=/strompreis autocomplete=off><p><label><input type=radio name=src value=std style='width:auto'";
    if (!on) h += " checked";
    h += de ? "> B&ouml;rsenpreis am Standort (Standard)</label></p><p><label><input type=radio name=src value=tibber style='width:auto'"
            : "> Exchange price at this location (standard)</label></p><p><label><input type=radio name=src value=tibber style='width:auto'";
    if (on) h += " checked";
    h += de ? "> Mein Tibber-Vertrag</label></p><label>Tibber-Schl&uuml;ssel (Access Token)" : "> My Tibber contract</label></p><label>Tibber key (access token)";
    h += "<input type=password name=key autocomplete=off autocapitalize=off spellcheck=false placeholder='";
    if (has) { h += de ? "gespeichert (" : "saved ("; h += tibber::keyLength(); }
    h += has ? (de ? " Zeichen) &ndash; leer lassen beh&auml;lt ihn" : " characters) &ndash; leave empty to keep it") : (de ? "hier einf&uuml;gen" : "paste it here");
    h += "'></label><button type=submit>"; h += de ? "Speichern" : "Save"; h += "</button></form>";
    if (has) { h += "<form method=post action=/strompreis><input type=hidden name=forget value=1><button type=submit>"; h += de ? "Schl&uuml;ssel l&ouml;schen" : "Delete the key"; h += "</button></form>"; }
    h += de ? "<p><small>Nur f&uuml;r Kunden von Tibber mit Abrechnung in Euro. Den Schl&uuml;ssel erstellst du mit deinem Tibber-Konto auf "
              "<a href='https://developer.tibber.com'>developer.tibber.com</a>.</small></p><p><small>"
              "Mit dem Schl&uuml;ssel l&auml;sst sich dein Tibber-Konto auslesen, auch Adresse und Verbrauch. Gib ihn niemandem. Der IronOrb fragt damit nur die "
              "heutigen Preise und den Ort ab, schickt ihn verschl&uuml;sselt und nur an Tibber und zeigt ihn nie wieder an. Diese Seite selbst ist im "
              "Heimnetz unverschl&uuml;sselt: Trage ihn nur in deinem eigenen WLAN ein. Gibst du den IronOrb weiter, l&ouml;sche ihn vorher.</small></p>"
            : "<p><small>For customers of Tibber billed in euro. Create the key with your Tibber account at "
              "<a href='https://developer.tibber.com'>developer.tibber.com</a>.</small></p><p><small>"
              "The key can read your Tibber account, address and consumption included. Give it to nobody. The IronOrb uses it to ask for today's prices "
              "and the town only, sends it encrypted and only to Tibber, and never shows it again. This page itself is not encrypted in your home "
              "network: enter the key in your own WiFi only. Delete it before you give the IronOrb away.</small></p>";
    char l[120];
    snprintf(l, sizeof l, "<p><a href='/app?s=%d'>%s</a></p></body></html>", (int)app_shell::APP_PREIS, de ? "Mehr &uuml;ber diese App" : "More about this app");
    h += l;
    g_web.send(200, "text/html", h);
}

// http://theorb.local/drucker: the 3D printer (3.2.0). Its address and access code, and what came
// of them; the code itself is never sent back to the browser.
static void handleDrucker() {
    const bool de = lang::de();
    using namespace drucker;
    if (g_web.hasArg("ip")) {
        String ip = g_web.arg("ip"), code = g_web.arg("code"), sn = g_web.arg("sn");
        ip.trim(); code.trim(); sn.trim(); sn.toUpperCase();
        if (ip.startsWith("http://")) ip.remove(0, 7);
        while (ip.endsWith("/")) ip.remove(ip.length() - 1);
        drucker::configure(ip.c_str(), code.c_str(), sn.c_str());
        g_web.sendHeader("Location", "/drucker?s=1"); g_web.send(303); return;
    }
    char ip[48], sn[24]; bool has;
    drucker::config(ip, sizeof(ip), has, sn, sizeof(sn));
    const drucker::Say w = drucker::say();
    String h;
    h.reserve(5200);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>";
    if (w == SAY_CONNECTING) h += "<meta http-equiv=refresh content='3;url=/drucker'>";
    h += de ? "<title>3D-Drucker</title>" : "<title>3D printer</title>";
    h += "<style>" WEB_CSS "</style></head><body>";
    app_switch_html(h, app_shell::APP_DRUCKER, "/drucker");
    h += de ? "<h2>3D-Drucker</h2>" : "<h2>3D printer</h2>";
    const char *m = "";
    bool good = false;
    switch (w) {
        case SAY_NOT_SET:     m = de ? "Noch kein Drucker eingetragen." : "No printer set up yet."; good = true; break;
        case SAY_OFF:         m = de ? "Die App ist aus, der Drucker wird nicht abgefragt." : "The app is off; the printer is not asked."; break;
        case SAY_CONNECTING:  m = de ? "Verbinde mit dem Drucker &hellip;" : "Connecting to the printer &hellip;"; good = true; break;
        case SAY_UNREACHABLE: m = de ? "Der Drucker antwortet nicht. Ist er eingeschaltet, stimmt die IP-Adresse, und darf der IronOrb ihn erreichen (gleiches Netz, Port 8883)?"
                                     : "The printer does not answer. Is it switched on, is the IP address right, and may the IronOrb reach it (same network, port 8883)?"; break;
        case SAY_CODE:        m = de ? "Der Drucker lehnt den Zugangscode ab. Er steht am Drucker und kann sich &auml;ndern." : "The printer refuses the access code. It is shown on the printer and can change."; break;
        case SAY_NO_SERIAL:   m = de ? "Verbunden, aber die Seriennummer war nicht zu erkennen. Bitte unten eintragen." : "Connected, but the serial number could not be read. Please enter it below."; break;
        case SAY_SILENT:      m = de ? "Verbunden, aber es kommen keine Daten. Stimmt die Seriennummer?" : "Connected, but no data arrives. Is the serial number right?"; break;
        case SAY_RADIO:       m = de ? "Das Radio spielt; so lange ruht die Abfrage." : "The radio is playing; the printer waits until it stops."; good = true; break;
        case SAY_OK:          m = de ? "&#10003; Verbunden." : "&#10003; Connected."; good = true; break;
    }
    h += good ? "<p class=s>" : "<p class=w>";
    h += m;
    if (w == SAY_OK) {
        drucker::State *s = new (std::nothrow) drucker::State;
        if (s) {
            drucker::get(*s);
            char t[180] = "";
            if (!s->known) snprintf(t, sizeof(t), "%s", de ? " Warte auf den Stand &hellip;" : " Waiting for its state &hellip;");
            else if (drucker::printing()) snprintf(t, sizeof(t), de ? " Er druckt: %d&nbsp;%%, noch %d&nbsp;min." : " It is printing: %d&nbsp;%%, %d&nbsp;min left.", s->percent, max(0, s->remain));
            else snprintf(t, sizeof(t), "%s", de ? " Gerade druckt er nicht, darum &uuml;berspringen Wischen und automatischer Seitenwechsel die App." : " It is not printing now, so the swipe and Auto page pass the app by.");
            h += t;
            delete s;
        }
    }
    h += "</p><form method=post action=/drucker autocomplete=off><label>";
    h += de ? "IP-Adresse des Druckers" : "The printer's IP address";
    h += "<input name=ip maxlength=47 inputmode=url placeholder='192.168.1.60' value=\"";
    html_escape_into(h, ip);
    h += "\"></label><label>";
    h += de ? "Zugangscode (Access Code)" : "Access code";
    h += "<input name=code maxlength=23 autocapitalize=off autocomplete=off placeholder='";
    h += has ? (de ? "gespeichert &ndash; leer lassen beh&auml;lt ihn" : "saved &ndash; leave empty to keep it") : (de ? "8 Zeichen" : "8 characters");
    h += "'></label><label>";
    h += de ? "Seriennummer (erkennt der IronOrb meist selbst)" : "Serial number (usually found by itself)";
    h += "<input name=sn maxlength=23 autocapitalize=characters value=\"";
    html_escape_into(h, sn);
    h += "\"></label><button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form><p><small>";
    h += de ? "F&uuml;r Drucker von Bambu Lab. IP-Adresse und Zugangscode zeigt der Drucker selbst an: in den Einstellungen unter WLAN oder Netzwerk. "
              "Der Nur-LAN-Modus muss daf&uuml;r nicht an sein.</small></p><p><small>"
              "Beim Wischen und beim automatischen Seitenwechsel erscheint die App nur, solange gedruckt wird, auch bei einer Pause. Im App-Men&uuml; kannst du sie immer &ouml;ffnen.</small></p><p><small>"
              "Der IronOrb spricht direkt mit dem Drucker, ohne Bambu-Cloud und ohne Konto, und liest nur mit. Der Zugangscode bleibt im IronOrb. "
              "Leeres Adressfeld l&ouml;scht alles."
            : "For Bambu Lab printers. The printer shows its IP address and access code itself: in the settings under WLAN or Network. "
              "LAN-only mode need not be on.</small></p><p><small>"
              "The swipe and Auto page show the app only while something is being printed, a pause included. The app menu always opens it.</small></p><p><small>"
              "The IronOrb talks to the printer directly, without the Bambu cloud and without an account, and only reads. The access code stays in the IronOrb. "
              "An empty address box removes everything.";
    h += "</small></p></body></html>";
    g_web.send(200, "text/html", h);
}

// http://theorb.local/night: night mode and its hours (2.43.0), the same three choices and
// the same two hours as Settings > Display on the Orb, through host_set_night_mode() and
// host_set_night_hours(), so both places always show what the other one set.
static void handleNight() {
    const bool de = lang::de();
    const bool saved = g_web.hasArg("mode");
    if (saved) {
        host_set_night_mode((int)g_web.arg("mode").toInt());
        if (g_web.hasArg("from") && g_web.hasArg("to"))
            host_set_night_hours((int)g_web.arg("from").toInt(), (int)g_web.arg("to").toInt());
    }
    String h;
    h.reserve(3600);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'><title>";
    h += de ? "Nachtmodus" : "Night mode";
    h += "</title><style>body{font-family:system-ui,sans-serif;background:#f5f5f4;color:#2a2622;max-width:34em;margin:2em auto;padding:0 1em;line-height:1.5}"
         ".card{background:#fff;border:1px solid #e0e0df;border-radius:14px;padding:16px 18px;margin-bottom:14px}"
         "label{display:block;color:#7a7570;font-size:14px;margin:12px 0 4px}"
         "select{font-size:16px;padding:8px 10px;border:1px solid #d0d0cf;border-radius:9px;background:#fff}"
         "button{font:600 15px system-ui;padding:9px 16px;border-radius:9px;border:1px solid #a65e3f;background:#a65e3f;color:#fff;margin-top:16px}"
         "p.s{color:#2f7d4f}small{color:#7a7570}a{color:#a65e3f}</style></head><body><h1>";
    h += de ? "Nachtmodus" : "Night mode";
    h += "</h1>";
    if (saved) h += de ? "<p class=s>Gespeichert. Der IronOrb verwendet es ab sofort.</p>" : "<p class=s>Saved. The IronOrb uses it now.</p>";
    h += "<form class=card method=post action=/night><label>";
    h += de ? "Modus" : "Mode";
    h += "</label><select name=mode>";
    const char *modes[3][2] = { { "Off", "Aus" }, { "By the clock", "Nach Uhrzeit" }, { "Always", "Immer" } };
    for (int i = 0; i < 3; ++i) {
        char o[80];
        snprintf(o, sizeof(o), "<option value=%d%s>%s</option>", i, i == g_nightMode ? " selected" : "", modes[i][de ? 1 : 0]);
        h += o;
    }
    h += "</select>";
    for (int k = 0; k < 2; ++k) {
        h += "<label>";
        h += k == 0 ? (de ? "Nacht ab" : "Night from") : (de ? "Nacht bis" : "Night until");
        h += k == 0 ? "</label><select name=from>" : "</label><select name=to>";
        const int cur = k == 0 ? g_nightFrom : g_nightTo;
        for (int hr = 0; hr < 24; ++hr) {
            char o[56];
            snprintf(o, sizeof(o), "<option value=%d%s>%02d:00</option>", hr, hr == cur ? " selected" : "", hr);
            h += o;
        }
        h += "</select>";
    }
    h += "<br><button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form><p><small>";
    h += de ? "Solange der Nachtmodus aktiv ist, leuchtet das Display mit halber Helligkeit und der IronOrb bleibt stumm (nur der Wecker klingelt). "
              "&bdquo;Nach Uhrzeit&ldquo; gilt von der ersten bis zur zweiten Stunde, auch &uuml;ber Mitternacht (22 bis 07 Uhr). "
              "Sind beide gleich, ist es nie Nacht. Am IronOrb: Einstellungen &gt; Anzeige."
            : "While night mode is active the screen runs at half brightness and the IronOrb is silent (only the alarm rings). "
              "&ldquo;By the clock&rdquo; runs from the first hour to the second, across midnight too (22 to 07). "
              "If both are the same it is never night. On the IronOrb: Settings &gt; Display.";
    h += "</small></p><p><a href='/'>";
    h += de ? "Zur&uuml;ck" : "Back";
    h += "</a></p></body></html>";
    g_web.send(200, "text/html", h);
}

// http://theorb.local/alarm: the alarm clock (2.46.0). On or off, the time to the quarter hour,
// and a button that rings it now, so the sound can be heard before it is trusted.
static void handleAlarm() {
    const bool de = lang::de();
    const bool saved = g_web.hasArg("min");
    const bool tested = g_web.hasArg("test");
    if (saved) {
        alarm_clock::setMinutes((int)g_web.arg("min").toInt());
        alarm_clock::setEnabled(g_web.hasArg("on"));
    }
    if (tested) {
        alarm_clock::test();
        display::noteActivity();
        if (g_idle) { g_idle = false; applyBrightness(); }
    }
    String h;
    h.reserve(7200);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'><title>";
    h += de ? "Wecker" : "Alarm";
    h += "</title><style>body{font-family:system-ui,sans-serif;background:#f5f5f4;color:#2a2622;max-width:34em;margin:2em auto;padding:0 1em;line-height:1.5}"
         ".card{background:#fff;border:1px solid #e0e0df;border-radius:14px;padding:16px 18px;margin-bottom:14px}"
         "label{display:block;color:#7a7570;font-size:14px;margin:12px 0 4px}label.c{color:#2a2622;font-size:16px}"
         "select{font-size:16px;padding:8px 10px;border:1px solid #d0d0cf;border-radius:9px;background:#fff}"
         "input[type=checkbox]{accent-color:#a65e3f;width:18px;height:18px;vertical-align:-3px;margin-right:8px}"
         "button{font:600 15px system-ui;padding:9px 16px;border-radius:9px;border:1px solid #a65e3f;background:#a65e3f;color:#fff;margin:16px 8px 0 0}"
         "button.alt{background:#fff;color:#a65e3f}"
         "p.s{color:#2f7d4f}small{color:#7a7570}a{color:#a65e3f}a.bk{color:#7a7570;text-decoration:none;font-size:.9em}</style></head><body>"
         "<a class=bk href='/'>&lsaquo; ";
    h += de ? "&Uuml;bersicht" : "Overview";
    h += "</a><h1>";
    h += de ? "Wecker" : "Alarm";
    h += "</h1>";
    if (saved)  h += de ? "<p class=s>Gespeichert.</p>" : "<p class=s>Saved.</p>";
    if (tested) h += de ? "<p class=s>Der IronOrb klingelt jetzt. Mit OK am IronOrb beenden.</p>" : "<p class=s>The IronOrb is ringing now. Answer it with OK on the IronOrb.</p>";
    h += "<form class=card method=post action=/alarm><label class=c><input type=checkbox name=on";
    if (alarm_clock::enabled()) h += " checked";
    h += ">";
    h += de ? "Wecker an" : "Alarm on";
    h += "</label><label>";
    h += de ? "Weckzeit" : "Time";
    h += "</label><select name=min>";
    for (int m = 0; m < 24 * 60; m += 15) {
        char o[56];
        snprintf(o, sizeof(o), "<option value=%d%s>%02d:%02d</option>", m, m == alarm_clock::minutes() ? " selected" : "", m / 60, m % 60);
        h += o;
    }
    h += "</select><br><button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form><form method=post action=/alarm><button class=alt name=test value=1>";
    h += de ? "Jetzt testen" : "Test now";
    h += "</button></form><p><small>";
    h += de ? "Jeden Tag zur Weckzeit erscheint auf dem IronOrb ein Hinweis mit OK, und eine Minute lang ert&ouml;nt ein Signal, "
              "auch im Nachtmodus und wenn der Ton aus ist. OK (Knopf dr&uuml;cken oder auf das Glas tippen) beendet beides. "
              "Am IronOrb: im App-Men&uuml; (Knopf kurz hin und her drehen) &gt; Wecker, die Zeit mit dem Knopf in Viertelstunden."
            : "Every day at the set time the IronOrb shows a notice with OK and sounds a signal for a minute, "
              "in night mode and with sound off too. OK (press the knob or tap the glass) ends both. "
              "On the IronOrb: the app menu (rock the knob) &gt; Alarm, the time with the knob in quarter hours.";
    h += "</small></p></body></html>";
    g_web.send(200, "text/html", h);
}

// http://theorb.local/network: change the Orb's WiFi from a browser (2.41.2).
//
// The join itself is remote_wifi_join(), the one the cable and the knob use: the old network
// is backed up, the new one is tried with persistence off and written only once it actually
// associated, and a failure puts the old one back within about 20 s. The page therefore asks
// and then watches: the Orb is unreachable while it tries, and after a success it restarts
// into the new network, where this page is only reachable from that network.
//
// Not /wifi: a POST there is the old "forget WiFi" reset, and a form aimed at the wrong one
// of the two would wipe the credentials it meant to change.
static void json_escape_into(String &out, const char *s) {
    for (; *s; ++s) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c >= 0x20)        out += (char)c;
    }
}

static const char NETWORK_PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>WiFi</title><style>
body{background:#f5f5f4;color:#2a2622;font-family:system-ui,-apple-system,sans-serif;margin:0 auto;padding:28px 20px;max-width:520px}
h1{font-size:26px;margin:0 0 4px}.sub{color:#7a7570;margin:0 0 22px}
.card{background:#fff;border:1px solid #e0e0df;border-radius:14px;padding:16px 18px;margin-bottom:14px}
dl{display:grid;grid-template-columns:auto 1fr;gap:6px 16px;margin:0}dt{color:#7a7570}dd{margin:0}
label{display:block;color:#7a7570;font-size:14px;margin:12px 0 4px}
input{width:100%;box-sizing:border-box;font-size:16px;padding:9px 10px;border:1px solid #d0d0cf;border-radius:9px}
button{font:600 15px system-ui;padding:9px 16px;border-radius:9px;border:1px solid #d0d0cf;background:#fff;color:#2a2622;cursor:pointer}
button.go{background:#a65e3f;border-color:#a65e3f;color:#fff;margin-top:14px}button:disabled{opacity:.45;cursor:default}
.net{display:flex;justify-content:space-between;width:100%;text-align:left;margin-top:6px;font-weight:500}
.net small{color:#7a7570;font-weight:400}#msg{margin:12px 0 0;line-height:1.5}.ok{color:#2f7d4f}.bad{color:#b23b2a}
a{color:#a65e3f}small.n{color:#7a7570;display:block;margin-top:12px;line-height:1.5}
</style></head><body>
<h1 id=t1>WiFi</h1><p class=sub id=t2></p>
<div class=card><dl id=now></dl></div>
<div class=card>
<button id=scan></button><div id=list></div>
<label for=ssid id=t3></label><input id=ssid maxlength=32 autocomplete=off autocapitalize=none spellcheck=false>
<label for=pass id=t4></label><input id=pass type=password maxlength=64 autocomplete=off>
<label style="display:flex;gap:6px;align-items:center;margin-top:8px"><input type=checkbox id=show style="width:auto"> <span id=t5></span></label>
<button class=go id=join></button>
<p id=msg></p>
</div>
<small class=n id=t6></small>
<p><a href="/" id=t7></a></p>
<script>
const $=i=>document.getElementById(i);let L,st,base=0;
const T={en:{t2:'Move this IronOrb to another network',t3:'Network name',t4:'Password',t5:'Show password',
 scan:'Search for networks',scanning:'Searching…',none:'No networks found.',join:'Connect',back:'Back',
 net:'Network',sig:'Signal',addr:'Address',known:'known',open:'open',
 t6:'The IronOrb tries the new network for up to 20 seconds. If that works it saves it and restarts there; this page is then only reachable from that network. If not, it goes back to the current one by itself and saves nothing.',
 trying:n=>'The IronOrb is trying “'+n+'” now. It is not reachable for up to 20 seconds…',
 done:n=>'Done: the IronOrb is restarting in “'+n+'”. Open theorb.local from a device in that network.',
 fail:w=>'That did not work ('+w+'). The IronOrb is back in its previous network, nothing was saved.',
 busy:'A change is already running.',noname:'Enter the network name.'},
 de:{t2:'Diesen IronOrb in ein anderes Netz bringen',t3:'Netzwerkname',t4:'Passwort',t5:'Passwort zeigen',
 scan:'Netze suchen',scanning:'Suche…',none:'Keine Netze gefunden.',join:'Verbinden',back:'Zurück',
 net:'Netz',sig:'Signal',addr:'Adresse',known:'bekannt',open:'offen',
 t6:'Der IronOrb probiert das neue Netz bis zu 20 Sekunden lang. Klappt es, speichert er es und startet dort neu; diese Seite ist dann nur aus diesem Netz erreichbar. Klappt es nicht, geht er von selbst ins bisherige Netz zurück und speichert nichts.',
 trying:n=>'Der IronOrb versucht jetzt „'+n+'“. Bis zu 20 Sekunden ist er nicht erreichbar…',
 done:n=>'Fertig: Der IronOrb startet in „'+n+'“ neu. theorb.local von einem Gerät in diesem Netz öffnen.',
 fail:w=>'Das hat nicht geklappt ('+w+'). Der IronOrb ist wieder im bisherigen Netz, gespeichert wurde nichts.',
 busy:'Es läuft schon ein Wechsel.',noname:'Bitte den Netzwerknamen eingeben.'}};
const say=(m,c)=>{$('msg').textContent=m;$('msg').className=c||''};
async function get(u,ms){const c=new AbortController(),t=setTimeout(()=>c.abort(),ms||4000);
 try{const r=await fetch(u,{cache:'no-store',signal:c.signal});return await r.json()}catch(e){return null}finally{clearTimeout(t)}}
function draw(){
 const d=$('now');d.textContent='';
 for(const[k,v]of[[L.net,st.ssid],[L.sig,st.rssi+' dBm'],[L.addr,st.ip]]){
  const a=document.createElement('dt');a.textContent=k;const b=document.createElement('dd');b.textContent=v;d.append(a,b)}}
async function load(){
 st=await get('/network/status');if(!st)return;L=st.de?T.de:T.en;base=st.up;
 for(const k of['t2','t3','t4','t5','t6'])$(k).textContent=L[k];
 $('scan').textContent=L.scan;$('join').textContent=L.join;$('t7').textContent='← '+L.back;draw();
 if(st.joining)watch(st.target);}
$('show').onchange=()=>{$('pass').type=$('show').checked?'text':'password'};
$('scan').onclick=async()=>{
 $('scan').disabled=true;$('scan').textContent=L.scanning;$('list').textContent='';
 let r=await get('/network/scan?start=1');const end=Date.now()+15000;
 while(r&&r.scanning&&Date.now()<end){await new Promise(z=>setTimeout(z,1000));r=await get('/network/scan')}
 $('scan').disabled=false;$('scan').textContent=L.scan;
 if(!r||!r.nets||!r.nets.length){$('list').textContent=L.none;return}
 for(const n of r.nets){const b=document.createElement('button');b.className='net';
  const a=document.createElement('span');a.textContent=n.ssid;
  const s=document.createElement('small');s.textContent=[n.rssi+' dBm',n.open?L.open:'',(st.known||[]).includes(n.ssid)?L.known:''].filter(Boolean).join(' · ');
  b.append(a,s);b.onclick=()=>{$('ssid').value=n.ssid;$('pass').value='';$('pass').focus()};$('list').appendChild(b)}};
$('join').onclick=async()=>{
 const ssid=$('ssid').value.trim();if(!ssid){say(L.noname,'bad');return}
 $('join').disabled=true;
 const f=new URLSearchParams();f.set('ssid',ssid);f.set('pass',$('pass').value);
 let r=null;try{r=await(await fetch('/network/join',{method:'POST',body:f})).json()}catch(e){}
 if(!r||!r.ok){say(r&&r.busy?L.busy:(r&&r.error)||'?','bad');$('join').disabled=false;return}
 $('pass').value='';watch(ssid)};
async function watch(n){
 say(L.trying(n));$('join').disabled=true;const end=Date.now()+90000;
 await new Promise(z=>setTimeout(z,3000));
 while(Date.now()<end){
  const s=await get('/network/status',3000);
  if(s){
   if(s.up<base||(!s.joining&&s.join===1)){say(L.done(n),'ok');return}
   if(!s.joining&&s.join===2){say(L.fail(s.why),'bad');st=s;draw();$('join').disabled=false;return}
  }
  await new Promise(z=>setTimeout(z,2000))}
 say(L.done(n),'ok')}
load();
</script></body></html>)HTML";

static void handleNetworkPage() { g_web.send_P(200, "text/html", NETWORK_PAGE); }

static void handleNetworkStatus() {
    String j;
    j.reserve(600);
    char cur[33] = "";
    if (WiFi.status() == WL_CONNECTED) snprintf(cur, sizeof(cur), "%s", WiFi.SSID().c_str());
    else                               host_wifi_saved_ssid(cur, sizeof(cur));
    j += "{\"de\":"; j += lang::de() ? "true" : "false";
    j += ",\"ssid\":\""; json_escape_into(j, cur);
    j += "\",\"ip\":\""; j += WiFi.localIP().toString();
    j += "\",\"rssi\":"; j += String((int)WiFi.RSSI());
    j += ",\"up\":"; j += String((unsigned long)(millis() / 1000));
    j += ",\"joining\":"; j += g_sjActive ? "true" : "false";
    j += ",\"join\":"; j += String(g_sjActive ? 0 : g_sjResult);
    j += ",\"target\":\""; json_escape_into(j, g_sjSsid);
    j += "\",\"why\":\""; json_escape_into(j, g_sjWhy);
    j += "\",\"known\":[";
    char known[3][33];
    const int k = host_wifi_known_names(known, 3);
    for (int i = 0; i < k; ++i) { if (i) j += ','; j += '"'; json_escape_into(j, known[i]); j += '"'; }
    j += "]}";
    g_web.send(200, "application/json", j);
}

static void handleNetworkScan() {
    if (g_web.hasArg("start")) {
        host_wifi_scan_start();
        g_web.send(200, "application/json", "{\"scanning\":true}");
        return;
    }
    static char names[20][33]; int8_t rssi[20]; bool open[20];
    const int n = host_wifi_scan_result(names, rssi, open, 20);
    if (n == -1) { g_web.send(200, "application/json", "{\"scanning\":true}"); return; }
    String j;
    j.reserve(1200);
    j += "{\"nets\":[";
    for (int i = 0; i < n; ++i) {
        if (i) j += ',';
        j += "{\"ssid\":\""; json_escape_into(j, names[i]);
        j += "\",\"rssi\":"; j += String((int)rssi[i]);
        j += ",\"open\":"; j += open[i] ? "true" : "false"; j += '}';
    }
    j += "]}";
    g_web.send(200, "application/json", j);
}

static void handleNetworkJoin() {
    const String ssid = g_web.arg("ssid"), pass = g_web.arg("pass");
    if (g_sjActive) { g_web.send(409, "application/json", "{\"ok\":false,\"busy\":true}"); return; }
    if (!ssid.length() || ssid.length() > 32 || pass.length() > 64) {
        g_web.send(400, "application/json", "{\"ok\":false,\"error\":\"name 1-32, password up to 64 characters\"}");
        return;
    }
    // 800 ms: long enough for this answer to leave before the attempt drops the link.
    if (!remote_wifi_join(ssid.c_str(), pass.c_str(), "web", 800)) {
        g_web.send(409, "application/json", "{\"ok\":false,\"busy\":true}");
        return;
    }
    g_web.send(200, "application/json", "{\"ok\":true}");
}

// http://theorb.local/meshcore: which MeshCore node the MeshCore page shows.
static void handleMeshcore() {
    const bool saved = g_web.hasArg("id");
    if (saved) host_mesh_id_set(g_web.arg("id").c_str());
    char id[80]; host_mesh_id_get(id, sizeof(id));
    const bool de = lang::de();
    String h;
    h.reserve(2400);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>"
         "<title>MeshCore</title><style>" WEB_CSS "</style></head><body>";
#if MESH_ENABLED
    app_switch_html(h, app_shell::APP_MESH, "/meshcore");
#endif
    h += "<h2>MeshCore</h2>";
    if (saved) h += id[0] ? (de ? "<p class=s>Gespeichert. Der IronOrb holt die Daten dieses Knotens jetzt.</p>"
                                : "<p class=s>Saved. The IronOrb fetches this node now.</p>")
                          : (de ? "<p class=e>Darin war kein Knoten-Schl&uuml;ssel; der Knoten ist gel&ouml;scht.</p>"
                                : "<p class=e>No node key found in that; the node is cleared.</p>");
    h += "<form method=post action=/meshcore><label>";
    h += de ? "Knoten (sein &ouml;ffentlicher Schl&uuml;ssel oder der CoreScope-Link zu ihm)"
            : "Node (its public key, or the CoreScope link to it)";
    h += "<input name=id value=\"";
    html_escape_into(h, id);
    h += "\" placeholder='https://corescope.meshrheinland.de/#/nodes/...'></label><button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form><dl><dt>";
    h += de ? "Knoten" : "Node";
    h += "</dt><dd>";
    if (id[0]) { char shortId[16]; snprintf(shortId, sizeof(shortId), "%.8s...", id); h += shortId; }
    else h += de ? "noch keiner" : "none yet";
    h += "</dd></dl>";
    h += de ? "<p><small>So geht's: Deinen Repeater auf <a href='https://corescope.meshrheinland.de'>corescope.meshrheinland.de</a> "
              "suchen und &ouml;ffnen, die Adresse aus der Adresszeile des Browsers kopieren und hier einf&uuml;gen. "
              "Der IronOrb zeigt dann diesen Repeater in der Mitte und seine Nachbarn drumherum, und fragt alle 4 Stunden nach, "
              "nur solange die Seite offen ist. Leer lassen l&ouml;scht den Knoten.</small></p>"
            : "<p><small>How: find your repeater on <a href='https://corescope.meshrheinland.de'>corescope.meshrheinland.de</a>, "
              "open it, copy the address from the browser's address bar and paste it here. The IronOrb then shows that repeater at the centre "
              "with its neighbours around it, and asks every 4 hours, only while the page is open. Leave it empty to clear the node.</small></p>";
    h += "</body></html>";
    g_web.send(200, "text/html", h);
}

// The podcast notice's feed (podcast.h). A feed address is too long for a knob, so it is set
// here, and Settings > Podcast notice on the Orb says where.
static void handlePodcast() {
    bool saved = false, again = false;
    if (g_web.hasArg("feed")) { podcast::setFeed(g_web.arg("feed").c_str()); saved = true; }
    if (g_web.hasArg("again")) { podcast::showAgain(); again = true; }
    char feed[256]; podcast::feed(feed, sizeof(feed));
    podcast::Status st; podcast::status(st);
    const bool de = lang::de();
    String h;
    h.reserve(2600);
    h += "<!doctype html><html><head><meta charset=utf-8>"
         "<meta name=viewport content='width=device-width,initial-scale=1'>"
         "<title>Podcast</title><style>" WEB_CSS "</style></head><body>";
    app_switch_html(h, -1, "/podcast");
    h += "<h2>Podcast-Info</h2>";
    if (saved) h += feed[0] ? (de ? "<p class=s>Gespeichert. Der IronOrb liest den Feed jetzt.</p>" : "<p class=s>Saved. The IronOrb reads the feed now.</p>")
                            : (de ? "<p class=e>Kein Feed (die Adresse muss mit http:// oder https:// beginnen). Der Hinweis ist aus.</p>"
                                  : "<p class=e>No feed (the address must start with http:// or https://). The notice is off.</p>");
    if (again) h += de ? "<p class=s>Die neueste Folge erscheint gleich noch einmal auf dem IronOrb.</p>"
                       : "<p class=s>The newest episode goes up on the IronOrb again in a moment.</p>";
    h += "<form method=post action=/podcast><label>";
    h += de ? "Feed-Adresse (RSS) des Podcasts" : "The podcast's feed address (RSS)";
    h += "<input name=feed value=\"";
    html_escape_into(h, feed);
    h += "\" placeholder='https://...'></label><button type=submit>";
    h += de ? "Speichern" : "Save";
    h += "</button></form>";
    if (feed[0]) {
        h += "<dl>";
        auto row = [&](const char *k, const char *v) { h += "<dt>"; h += k; h += "</dt><dd>"; html_escape_into(h, v); h += "</dd>"; };
        if (st.haveEpisode) {
            row("Podcast", st.show);
            row(de ? "Neueste Folge" : "Newest episode", st.title);
            if (st.when) {
                time_t t = (time_t)st.when; struct tm lt; localtime_r(&t, &lt);
                char d[32]; strftime(d, sizeof(d), "%d.%m.%Y %H:%M", &lt); row(de ? "Erschienen" : "Published", d);
            }
            row(de ? "Bild" : "Picture", st.haveCover ? (de ? "auf der SD-Karte" : "on the SD card") : (de ? "noch keins" : "none yet"));
            row(de ? "Hinweis" : "Notice", st.pending ? (de ? "wartet auf OK" : "waiting for OK") : (de ? "beantwortet" : "answered"));
        }
        char ago[48];
        if (st.lastCheckS == UINT32_MAX) snprintf(ago, sizeof(ago), "%s", de ? "noch nicht" : "not yet");
        else snprintf(ago, sizeof(ago), de ? "vor %lu min, %s" : "%lu min ago, %s", (unsigned long)(st.lastCheckS / 60),
                      st.lastOk ? "OK" : (de ? "fehlgeschlagen" : "failed"));
        row(de ? "Zuletzt gelesen" : "Last read", ago);
        h += "</dl>";
        if (st.haveEpisode) {
            h += "<form method=post action=/podcast><input type=hidden name=again value=1><button type=submit class=alt>";
            h += de ? "Neueste Folge noch einmal zeigen" : "Show the newest episode again";
            h += "</button></form>";
        }
    }
    h += de ? "<p><small>Der IronOrb liest alle 4 Stunden nur die neueste Folge. Erscheint eine neue, zeigt er sie mit dem Bild des Podcasts, "
              "bis du den Knopf dr&uuml;ckst oder auf OK tippst. Mit Ton, wenn der Ton an ist und kein Nachtmodus. "
              "Die Feed-Adresse steht meist auf der Seite des Podcasts (RSS). Leer lassen schaltet den Hinweis aus.</small></p>"
            : "<p><small>The IronOrb reads only the newest episode, every 4 hours. When a new one appears it shows it with the podcast's picture "
              "until you press the knob or tap OK, with a sound when sound is on and night mode is not. "
              "The feed address (RSS) is usually on the podcast's own page. Leave it empty to switch the notice off.</small></p>";
    h += "</body></html>";
    g_web.send(200, "text/html", h);
}

bool host_podcast_enabled() { return podcast::enabled(); }
// The Alarm page (settings_view.cpp reaches the alarm through these, like everything else)
bool host_alarm_on() { return alarm_clock::enabled(); }
void host_alarm_set_on(bool on) { alarm_clock::setEnabled(on); }
int  host_alarm_minutes() { return alarm_clock::minutes(); }
// The Info page (2.46.0): what somebody needs to reach or report on this Orb. `top` is the
// firmware and the address, large; `bottom` the name, the network and the theme. Asked every
// 300 ms while the page is open, so a reconnect shows the new address without leaving it.
void host_info_lines(char *top, size_t n, char *bottom, size_t m) {
    const bool de = lang::de();
    const bool up = WiFi.status() == WL_CONNECTED;
    if (up) snprintf(top, n, "Firmware %s\nIP %s", FW_VERSION, WiFi.localIP().toString().c_str());
    else    snprintf(top, n, de ? "Firmware %s\nIP -  (kein WLAN)" : "Firmware %s\nIP -  (no WiFi)", FW_VERSION);
    if (up) snprintf(bottom, m, de ? "%s\nWLAN %s  (%d dBm)\nDesign %s" : "%s\nWiFi %s  (%d dBm)\nTheme %s",
                     ORB_MDNS_ADDR, WiFi.SSID().c_str(), (int)WiFi.RSSI(), theme_style::themeLabel());
    else    snprintf(bottom, m, de ? "%s\nDesign %s" : "%s\nTheme %s", ORB_MDNS_ADDR, theme_style::themeLabel());
}
void host_alarm_step(int quarters) { alarm_clock::step(quarters); }
void host_podcast_set_enabled(bool on) { podcast::setEnabled(on); }

// Settings > Check for update: the state line and the instructions under it.
void host_update_lines(char *state, size_t n, char *how, size_t m) {
    update_check::Status u; update_check::status(u);
    const bool de = lang::de();
    if (u.checking)        snprintf(state, n, "%s", de ? "Frage GitHub ..." : "Asking GitHub ...");
    else if (u.newer)      snprintf(state, n, de ? "Neu: %s  (hier %s)" : "New: %s  (here %s)", u.latest, FW_VERSION);
    else if (u.latest[0])  snprintf(state, n, de ? "Aktuell: %s" : "Up to date: %s", FW_VERSION);
    else                   snprintf(state, n, de ? "%s  (GitHub nicht erreicht)" : "%s  (GitHub not reached)", FW_VERSION);
    if (u.newer) snprintf(how, m, "%s", de ? "Am PC in Chrome oder Edge öffnen:\n" ORB_UPDATE_PAGE "\nOrb per USB anstecken"
                                            : "Open on a PC in Chrome or Edge:\n" ORB_UPDATE_PAGE "\nconnect the IronOrb by USB");
    else         snprintf(how, m, "%s", de ? "Updates am PC in Chrome oder Edge:\n" ORB_UPDATE_PAGE
                                            : "Updates on a PC in Chrome or Edge:\n" ORB_UPDATE_PAGE);
}
void host_update_check_now() { update_check::checkNow(); }

// Settings > Podcast notice: one line on what is set.
void host_podcast_line(char *out, size_t n) {
    char feed[8]; podcast::feed(feed, sizeof(feed));
    podcast::Status st; podcast::status(st);
    if (!feed[0])             snprintf(out, n, "%s", tr("No podcast set yet", "Noch kein Podcast eingetragen"));
    else if (st.show[0])      snprintf(out, n, "%s%s", tr("Set: ", "Eingetragen: "), st.show);
    else                      snprintf(out, n, "%s", tr("Set, not read yet", "Eingetragen, noch nicht gelesen"));
}

static void handleIdle() {   // idle auto-dim timeout (seconds; 0 = never)
    if (g_web.hasArg("v")) {
        const long s = g_web.arg("v").toInt();
        g_idleDimMs = (s <= 0) ? 0 : (uint32_t)s * 1000;
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putUInt("idledim", g_idleDimMs);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleUnits() {   // measurement units preset (live re-render)
    if (g_web.hasArg("v")) {
        g_units = constrain((int)g_web.arg("v").toInt(), 0, 2);
        ui_set_units(g_units);
        ui_on_data_updated();                  // re-render card/list/stats in the new units
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putInt("units", g_units);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleSweep() {   // show/hide the rotating sweep line (live)
    if (g_web.hasArg("v")) {
        g_showSweep = g_web.arg("v").toInt() != 0;
        radar::setSweepEnabled(g_showSweep);          // loop()/core 1: safe to touch LVGL
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putBool("sweep", g_showSweep);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleTrail() {   // aircraft trail length 0/1/2/3 (live)
    if (g_web.hasArg("v")) {
        g_trailLen = constrain((int)g_web.arg("v").toInt(), 0, 3);
        radar::setTrailLength(g_trailLen);
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putInt("traillen", g_trailLen);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleAltMin() {   // minimum-altitude feed filter, ft (applies from the next poll)
    if (g_web.hasArg("v")) {
        g_minAltFt = constrain((int)g_web.arg("v").toInt(), 0, 60000);
        g_adsb.setMinAltFt((float)g_minAltFt);
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putInt("minalt", g_minAltFt);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleMilOnly() {   // military-only feed filter (applies from the next poll)
    if (g_web.hasArg("v")) {
        g_milOnly = g_web.arg("v").toInt() != 0;
        g_adsb.setMilitaryOnly(g_milOnly);
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putBool("milonly", g_milOnly);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleBigText() {   // accessibility: large fonts. Fonts are baked at UI creation,
    if (g_web.hasArg("v")) {    // so persist the flag and reboot cleanly to apply it.
        g_bigText = g_web.arg("v").toInt() != 0;
        Preferences p;
        p.begin("capsuleradar", false);
        p.putBool("bigtext", g_bigText);
        p.end();
        g_rebootAtMs = millis() + 1200;   // let this response reach the browser first
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleMaxAc() {   // max aircraft drawn on the scope (live)
    if (g_web.hasArg("v")) {
        g_maxAc = constrain((int)g_web.arg("v").toInt(), 1, ADSB_MAX_AIRCRAFT);
        radar::setMaxOnScreen(g_maxAc);
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putInt("maxac", g_maxAc);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleAirports() {   // show/hide airport markers (live)
    if (g_web.hasArg("v")) {
        g_showAirports = g_web.arg("v").toInt() != 0;
        radar::setAirportsEnabled(g_showAirports);
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putBool("airports", g_showAirports);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleAcClass() {   // aircraft by size class on/off (live)
    if (g_web.hasArg("v")) {
        g_acClass = g_web.arg("v").toInt() != 0;
        radar::setClassShapes(g_acClass);
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putBool("acclass", g_acClass);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleGround() {   // hide/show on-ground aircraft (applies from the next feed poll)
    if (g_web.hasArg("v")) {
        g_hideGround = g_web.arg("v").toInt() != 0;
        g_adsb.setHideGround(g_hideGround);
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putBool("hideground", g_hideGround);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

static void handleRotate() {   // arbitrary clockwise display rotation, applied live
    if (g_web.hasArg("v")) {
        g_rotation = constrain((int)g_web.arg("v").toInt(), 0, 359);
        display::setRotation((uint16_t)g_rotation);
        g_rotation = display::rotation();
        if (g_web.hasArg("save")) {
            Preferences p;
            p.begin("capsuleradar", false);
            p.putInt("rotDeg", g_rotation);
            p.end();
        }
    }
    g_web.send(200, "text/plain", "ok");
}

#if ORB_OTA_ENABLED
// ---- browser OTA: upload an app .bin over WiFi and self-flash ----
static void handleUpdatePage() {
    g_web.send(200, "text/html",
        "<!DOCTYPE html><html><head><meta charset=utf-8>"
        "<meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>IronOrb - Update</title><style>"
        "body{background:radial-gradient(circle at 50% -10%,#0a1f15,#04100a 70%);color:#cdd6d1;"
        "font-family:system-ui,sans-serif;margin:0 auto;padding:20px;max-width:480px;min-height:100vh}"
        "h1{color:#1dff86;font-size:20px}.card{background:rgba(10,20,14,.85);border:1px solid #1f3a2b;border-radius:14px;padding:16px}"
        "input,button{width:100%;box-sizing:border-box;padding:11px;border-radius:8px;margin-top:8px;font-size:16px}"
        "input{background:#0c1a12;color:#eafff3;border:1px solid #2a4a39}"
        "button{border:0;background:#1dff86;color:#04140b;font-weight:700}"
        "#bar{height:12px;background:#0c1a12;border-radius:6px;overflow:hidden;margin-top:14px;display:none}"
        "#fill{height:100%;width:0;background:#1dff86;transition:width .2s}#msg{margin-top:10px;color:#9affc8;font-size:13px}"
        "a{color:#1dff86}p{color:#9affc8;font-size:13px}"
        "</style></head><body><h1>Firmware update (OTA)</h1><div class=card>"
        "<p>Upload the <b>app firmware</b> <code>TheOrbOS-ota.bin</code> from the GitHub release. "
        "Do NOT use the merged flash image here.</p>"
        "<input type=file id=f accept='.bin'>"
        "<button onclick=u()>Update over WiFi</button>"
        "<div id=bar><div id=fill></div></div><div id=msg></div></div>"
        "<p style='text-align:center;margin-top:14px'><a href=/>&larr; Back to settings</a></p>"
        "<script>function u(){var f=document.getElementById('f').files[0];if(!f){return}"
        "var x=new XMLHttpRequest(),fd=new FormData();fd.append('f',f);"
        "document.getElementById('bar').style.display='block';"
        "x.upload.onprogress=function(e){if(e.lengthComputable)document.getElementById('fill').style.width=(e.loaded/e.total*100)+'%'};"
        "x.onload=function(){document.getElementById('msg').innerText=x.responseText+' - rebooting...'};"
        "x.onerror=function(){document.getElementById('msg').innerText='Upload failed'};"
        "x.open('POST','/update');x.send(fd);}</script></body></html>");
}

static void handleUpdateUpload() {
    HTTPUpload &up = g_web.upload();
    if (up.status == UPLOAD_FILE_START) {
        Serial.printf("[update] start: %s\n", up.filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
    } else if (up.status == UPLOAD_FILE_END) {
        if (Update.end(true)) Serial.printf("[update] done: %u bytes\n", (unsigned)up.totalSize);
        else Update.printError(Serial);
    }
}
#endif  // ORB_OTA_ENABLED

// ---- theme file upload over WiFi -----------------------------------------
// POST /sdput?path=/themes/<slug>/<file>, multipart body, streamed to the microSD in
// chunks. Theme art no longer lives in the firmware binary (it stopped fitting: a
// detailed design needs several MB against a ~944 KB flash budget), so it has to reach
// the card some other way. The alternative was pulling the card out and using a reader
// on every push. The Orb is already on WiFi with a web server running, so Launch Kit
// POSTs the files here instead.
//
// No concurrency guard needed: g_web.handleClient() and every screen's SD decode both
// run inside loop() on core 1, so card access is serialised by construction. adsb_task
// (core 0) never touches SD.
static File   g_sdUpFile;
static bool   g_sdUpOk = false;
static String g_sdUpPath;

// Confined to /themes/. A malformed or hostile request must not be able to scribble
// over Spy Cam clips, road tiles, or anything else living on the card.
static bool sd_put_path_ok(const String &p) {
    return p.startsWith("/themes/") && p.indexOf("..") < 0 && p.length() > 8 && p.length() < 96;
}

// The Orb's own install page: pick a .orb file, watch it land on the card.
//
// This exists because Studio CANNOT push over the network. Studio is served over HTTPS, the
// Orb can only ever speak HTTP (there is not enough contiguous memory here for TLS), and a
// browser refuses to let a secure page call an insecure address. Turning the direction round
// solves it completely: an HTTP page on the Orb, talking to the Orb, upsets nobody. It also
// means an iPad or a phone can install a theme, which the USB cable can never do.
//
// The unpacking happens HERE, in the browser, not in C++. The file is a trivial container
// (see orb-bundle.ts) and the page POSTs its contents one at a time to /sdput, which already
// streams to the card. So a device with 320 KB of RAM never parses an archive, never holds a
// theme in memory, and this whole feature costs one static page and no new upload code.
static const char INSTALL_PAGE[] PROGMEM = R"HTML(<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<title>My IronOrb</title><style>
*{box-sizing:border-box}
body{font:16px system-ui;margin:0 auto;max-width:520px;padding:28px 20px 60px;background:#f5f5f4;color:#2a2622}
h1{font-size:20px;margin:0 0 2px}h2{font-size:12px;letter-spacing:.14em;text-transform:uppercase;color:#a65e3f;margin:26px 0 10px}
p{color:#7a7570;margin:4px 0 16px;line-height:1.5}
.row{display:flex;align-items:center;gap:10px;padding:12px 14px;border:1px solid #e0e0df;border-radius:12px;margin-bottom:8px;background:#fff}
.row.on{border-color:#a65e3f;background:#fbf3ee}
.nm{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.tag{font-size:11px;padding:2px 8px;border-radius:999px;background:#f3e6df;color:#a65e3f;white-space:nowrap}
button,label.btn{font:14px system-ui;padding:7px 12px;border:1px solid #d0d0cf;border-radius:9px;background:#fff;color:#2a2622;cursor:pointer}
button:hover,label.btn:hover{border-color:#a65e3f;color:#a65e3f}
button:disabled{opacity:.4;cursor:default}
label.btn{display:inline-block}input[type=file]{display:none}
#log{margin-top:14px;font:13px ui-monospace,monospace;white-space:pre-wrap;color:#7a7570}
.ok{color:#2f7d4f}.bad{color:#b0452e}a.bk{color:#7a7570;text-decoration:none;font-size:14px}
</style>
<a class=bk href='/'>&lsaquo; Overview</a>
<h1>My IronOrb</h1>
<p id=sub>Loading…</p>

<h2>Theme manager</h2>
<p>Download a theme from Orb Studio, then choose the file here.</p>
<label class=btn>Choose a .orb file<input type=file accept=".orb" id=f></label>
<div id=log></div>

<h2>On this IronOrb</h2>
<div id=list></div>

<script>
const $=s=>document.querySelector(s), log=$('#log');
const say=(m,c)=>{const d=document.createElement('div');if(c)d.className=c;d.textContent=m;log.appendChild(d)};

async function refresh(){
 const r=await fetch('/themes.json',{cache:'no-store'}); const d=await r.json();
 const box=$('#list'); box.textContent='';
 for(const t of d.themes){
  const worn = t.slug===d.active;
  const row=document.createElement('div'); row.className='row'+(worn?' on':'');
  const nm=document.createElement('span'); nm.className='nm'; nm.textContent=t.name; row.appendChild(nm);
  if(worn){ const g=document.createElement('span'); g.className='tag'; g.textContent='Wearing this'; row.appendChild(g); }
  else{
   const w=document.createElement('button'); w.textContent='Wear'; w.onclick=async()=>{
    w.disabled=true; await fetch('/theme?slug='+encodeURIComponent(t.slug));
    // The Orb reboots into the theme, so there is nothing useful to wait for here.
    nm.textContent=t.name+' — switching, the IronOrb is restarting';
   }; row.appendChild(w);
   const x=document.createElement('button'); x.textContent='Delete'; x.onclick=async()=>{
    if(x.textContent==='Delete'){ x.textContent='Really delete?'; return; }
    x.disabled=true;
    const rr=await fetch('/themedel?slug='+encodeURIComponent(t.slug),{method:'POST'});
    if(rr.ok) refresh(); else { x.textContent=await rr.text(); }
   }; row.appendChild(x);
  }
  box.appendChild(row);
 }
 $('#sub').textContent=d.themes.length+(d.themes.length===1?' theme':' themes')+' on the card. It cannot delete the one it is wearing — switch first.';
}
refresh();

$('#f').onchange=async e=>{
 const file=e.target.files[0]; if(!file) return; log.textContent='';
 try{
  const buf=new Uint8Array(await file.arrayBuffer());
  const v=new DataView(buf.buffer),dec=new TextDecoder();
  if(dec.decode(buf.subarray(0,8))!=='ORBTHM01') throw new Error('That is not an .orb theme file.');
  let at=8;
  const sl=v.getUint16(at,true);at+=2;
  const slug=dec.decode(buf.subarray(at,at+sl));at+=sl;
  const n=v.getUint16(at,true);at+=2;
  const items=[];
  for(let i=0;i<n;i++){
   const nl=v.getUint16(at,true);at+=2;
   const name=dec.decode(buf.subarray(at,at+nl));at+=nl;
   const dl=v.getUint32(at,true);at+=4;
   items.push({name,data:buf.subarray(at,at+dl)});at+=dl;
  }
  // _installed LAST, always. The Orb only counts a folder that has it, so a transfer that
  // dies halfway leaves an invisible folder rather than a half-broken theme in the picker.
  items.sort((a,b)=>(a.name==='_installed')-(b.name==='_installed'));
  say('Installing '+items.length+' files');
  for(let i=0;i<items.length;i++){
   const it=items[i];
   const fd=new FormData();
   fd.append('f',new Blob([it.data]),it.name);
   const r=await fetch('/sdput?path=/themes/'+encodeURIComponent(slug)+'/'+encodeURIComponent(it.name),{method:'POST',body:fd});
   if(!r.ok) throw new Error(it.name+' failed to write ('+r.status+')');
   say((i+1)+'/'+items.length+'  '+it.name);
  }
  say('Done.','ok'); refresh();
 }catch(err){ say(String(err.message||err),'bad'); }
};
</script>)HTML";

static void handleSdPutUpload() {
    HTTPUpload &up = g_web.upload();
    if (up.status == UPLOAD_FILE_START) {
        g_sdUpOk = false;
        g_sdUpPath = g_web.arg("path");
        if (!sdcard::mounted()) { Serial.println("[sdput] no card mounted"); return; }
        if (!sd_put_path_ok(g_sdUpPath)) { Serial.printf("[sdput] rejected path '%s'\n", g_sdUpPath.c_str()); return; }
        // Create every missing level, not just the last one. SD.mkdir() does not create
        // intermediate directories, so on a card that has never held a theme the whole
        // path fails at "/themes" and every upload dies with a bare open failure.
        for (int i = 1; i < (int)g_sdUpPath.length(); ++i) {
            if (g_sdUpPath[i] != '/') continue;
            String part = g_sdUpPath.substring(0, i);
            if (!SD.exists(part) && !SD.mkdir(part)) {
                Serial.printf("[sdput] mkdir failed: %s\n", part.c_str());
                return;
            }
        }
        g_sdUpFile = SD.open(g_sdUpPath.c_str(), FILE_WRITE);   // truncates any existing file
        if (!g_sdUpFile) {
            Serial.printf("[sdput] open failed: %s (card %llu MB, writable?)\n",
                          g_sdUpPath.c_str(), (unsigned long long)(sdcard::sizeBytes() / (1024ULL * 1024ULL)));
            return;
        }
        g_sdUpOk = true;
        Serial.printf("[sdput] start %s\n", g_sdUpPath.c_str());
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (g_sdUpOk && g_sdUpFile.write(up.buf, up.currentSize) != up.currentSize) {
            g_sdUpOk = false;
            Serial.println("[sdput] short write (card full or removed?)");
        }
    } else if (up.status == UPLOAD_FILE_END) {
        if (g_sdUpFile) g_sdUpFile.close();
        if (g_sdUpOk) {
            Serial.printf("[sdput] done %s (%u bytes)\n", g_sdUpPath.c_str(), (unsigned)up.totalSize);
            // Tell the user the device is mid-update. Without this, files arrived in
            // silence and the reboot that follows read as a crash or a stale load.
            static int s_updateFiles = 0;
            const int slash = g_sdUpPath.lastIndexOf('/');
            update_ui::file_received(g_sdUpPath.c_str() + (slash >= 0 ? slash + 1 : 0), ++s_updateFiles);
        }
    }
}

static void handleSdPutDone() {
    g_web.send(g_sdUpOk ? 200 : 500, "text/plain", g_sdUpOk ? "ok" : "failed");
}


// PSRAM ledger. Free memory went from 592 KB (before disabling two unused apps) to
// 105 KB (after), which means something else absorbed the ~3.5 MB that was freed and
// then some. Printing the balance at each stage of boot shows WHERE it goes, instead of
// inferring it from whatever fails to allocate first. Cheap: a handful of prints, once.
static void psram_mark(const char *stage) {
    static uint32_t s_prev = 0;
    const uint32_t now = (uint32_t)ESP.getFreePsram();
    const int32_t delta = s_prev ? (int32_t)((now - s_prev) / 1024) : 0;
    Serial.printf("[psram] %-26s free %6u KB", stage, (unsigned)(now / 1024));
    if (s_prev) Serial.printf("   (%+ld KB)", (long)delta);
    Serial.println();
    s_prev = now;

    // INTERNAL RAM at the same milestones, which is the memory that actually runs out.
    //
    // Every boot marker in this file has reported PSRAM, of which there are megabytes spare,
    // while the resource the networking stack starves for went unmeasured. Measured
    // 2026-08-23 on a clean power-on: 9,480 bytes free with a largest block of 3,316 — and
    // that is the HEALTHY state, before anything goes wrong. A TCP connect plus an HTTP
    // request needs more than that at peak, so ordinary dips take the feed down. It was
    // never a leak; the ceiling is simply too low, and nobody could see it because nobody
    // was printing this number.
    multi_heap_info_t hi;
    heap_caps_get_info(&hi, MALLOC_CAP_INTERNAL);
    static uint32_t s_prevInt = 0;
    const uint32_t nowInt = (uint32_t)hi.total_free_bytes;
    Serial.printf("[intram] %-25s free %6u B  largest %5u B  blocks %u",
                  stage, (unsigned)nowInt, (unsigned)hi.largest_free_block,
                  (unsigned)hi.allocated_blocks);
    if (s_prevInt) Serial.printf("   (%+ld B)", (long)((int32_t)nowInt - (int32_t)s_prevInt));
    Serial.println();
    s_prevInt = nowInt;
}


// Rendered frames per second, sampled between /health calls. The sweep advances a fixed
// step per timer tick rather than by elapsed time, so it visibly runs slow whenever the
// render loop cannot keep its 30 ms cadence — Zion spotted exactly that by comparing the
// device against Launch Kit's preview. This turns that observation into a number.
// Milliseconds of CPU spent per wall-clock second, sampled between /health calls.
// lvgl_ms_per_s near 1000 means the render loop is saturated; flush_ms_per_s says how
// much of that was the QSPI push rather than compositing.
static unsigned host_lvgl_load() {
    static uint32_t last = 0, lastMs = 0;
    const uint32_t us = display_lvgl_us(), now = millis();
    unsigned v = 0;
    if (lastMs && now > lastMs) v = (unsigned)(((us - last) / 1000UL) * 1000UL / (now - lastMs));
    last = us; lastMs = now;
    return v;
}
static unsigned host_flush_load() {
    static uint32_t last = 0, lastMs = 0;
    const uint32_t us = display_flush_us(), now = millis();
    unsigned v = 0;
    if (lastMs && now > lastMs) v = (unsigned)(((us - last) / 1000UL) * 1000UL / (now - lastMs));
    last = us; lastMs = now;
    return v;
}

// Full screens' worth of pixels repainted per second (466x466 = 1 screen). A value near
// the frame rate means every frame repaints essentially the whole display; a value far
// below it means LVGL really is honouring small dirty rectangles. This distinguishes
// "too much area" from "too many layers" — halving the sweep's redraw rate moved the
// frame cost by 0.2%, so one of those two assumptions is wrong.
static unsigned host_screens_per_s() {
    static uint32_t last = 0, lastMs = 0;
    const uint32_t px = display_flushed_px(), now = millis();
    unsigned v = 0;
    const uint32_t perScreen = (uint32_t)SCREEN_W * SCREEN_H;
    if (lastMs && now > lastMs) v = (unsigned)(((px - last) * 100UL / perScreen) * 1000UL / (now - lastMs));
    last = px; lastMs = now;
    return v;   // hundredths of a screen per second
}

static unsigned host_fps() {
    static uint32_t lastFrames = 0, lastMs = 0;
    const uint32_t frames = display_frames();
    const uint32_t now = millis();
    unsigned fps = 0;
    if (lastMs && now > lastMs) fps = (unsigned)((frames - lastFrames) * 1000UL / (now - lastMs));
    lastFrames = frames; lastMs = now;
    return fps;
}

// Theme switching asked for over the USB cable. Same two rules as the /theme endpoint it
// mirrors: only ever switch to a slug that is genuinely installed (a typo would otherwise
// leave the device pointed at an empty folder, drawing stock art and looking broken), and
// defer the actual switch, because theme_select::set() reboots and the caller needs its
// answer first. Shared with orb_link rather than duplicated so the two front doors cannot
// drift apart.
static bool request_theme_switch(const char *slug) {
    if (!slug || !*slug) return false;
    static char slugs[theme_select::MAX_THEMES][theme_select::MAX_SLUG_LEN];
    const int n = theme_select::listInstalled(slugs);
    for (int i = 0; i < n; ++i) {
        if (!strcmp(slug, slugs[i])) {
            g_pendingSlug   = slug;
            g_applySlugAtMs = millis() + 400;
            return true;
        }
    }
    return false;
}


void setup() {
    // Room for one full orb_link put-data line (up to ~5.5 KB since 2.41.0, see
    // orb_link.cpp CMD_LINE_MAX) plus slack to ARRIVE IN ONE USB burst
    // while loop() is busy rendering a frame. The default RX ring is 256 bytes, so a
    // long line overflowed it, the tail was dropped, and the half-line was discarded by
    // the overflow guard — which read as "put-data never gets a reply" while short
    // commands worked perfectly. Must be set before begin().
    Serial.setRxBufferSize(8192);
    Serial.begin(115200);
    lang::init();   // before any screen builds its words; see lang.h
    delay(200);
    Serial.println("\nIronOrb boot");
    orb_link::begin();
    orb_link::setThemeRequestHook(request_theme_switch);
    orb_link::setWifiJoinHooks(serial_wifi_join, serial_wifi_join_status);
    theme_pull::begin();
    theme_pull::setSwitchHook(request_theme_switch);
    diag::boot();   // print + continue the RTC-memory event history across this reboot

    // RTC_NOINIT holds whatever was in it, including rubbish after a real power cycle, so it
    // is only trusted when the companion magic says we wrote it. Same guard diag_log uses.

    // Send large allocations (>=4KB) to PSRAM instead of the ~300KB internal heap.
    // TLS handshakes (WiFiClientSecure, fresh one built for every poll of every feed —
    // ADS-B every 2s, weather, wx radar, cloud imagery, aircraft photos) were the
    // biggest thing routinely landing on the internal heap, and repeatedly allocating
    // and freeing those over a long uptime fragmented it badly enough that eventually
    // no single free block was big enough for the next handshake, even with plenty of
    // total free memory — mbedTLS calls it "SSL - Memory allocation failed", and it was
    // tripping the "feed stuck 180s -> reboot" recovery every few minutes. Internal
    // memory allocations don't get restructured at all; they're just redirected to the
    // ~8MB PSRAM pool, which has vastly more room to absorb the same churn.
    //
    // 512 since 2.31.9, not 4096. Everything under 4 KB still went to internal RAM: HTTP and
    // socket buffers, JSON documents, Strings. On a long run that churn cut the internal heap
    // into pieces, and a soak test ended in a task-watchdog reset with the WiFi driver unable
    // to get a transmit buffer (esf_buf_alloc_dynamic, largest internal block ~5 KB,
    // 2026-10-03). Allocations that must be internal (DMA, ISR, task stacks, the WiFi
    // driver's own) ask for it by capability and are not affected by this threshold.
    heap_caps_malloc_extmem_enable(512);

    // TLS by permit only (net_fetch.h): before the first handshake, and see there for why.
    net_tls_install();

    psram_mark("boot start");
    sdcard::begin();
    psram_mark("after sdcard");

    if (PIN_LCD_SCLK < 0 || PIN_I2C_SDA < 0) {
        Serial.println("[!] Pins in config.h are still -1. Copy them from the Waveshare demo.");
    }
    Serial.printf("PSRAM: %u bytes free\n", (unsigned)ESP.getFreePsram());

    // Reserve the roads projection buffers now, while PSRAM is fresh — by the time
    // the Flight Tracker first runs, the custom design's plate/overlay (~1MB) plus
    // weather/spycam churn have fragmented the pool and a mid-session grab fails.
    roads_sd::init();

    loadSettings();
    route_cache_begin();   // clear stale route cache if the label format changed
    app_theme::init();     // load the saved app skin (Default/Office) before any view reads it
    theme_select::init();  // load the saved Launch Kit theme slug before any screen reads it
    applyThemeSettings();  // ...and only NOW can the theme's own range/count/altitude win
    psram_mark("after theme_select");

    // Map the pre-baked art partition. Must come after theme_select::init() (it needs
    // the active slug) and before any view asks for artwork. The BAKE, though, now runs
    // after display::begin(): it used to run here, before the panel was initialised, so
    // the ~15 s conversion after a theme push happened over a dead screen and looked
    // exactly like a hang. Deferred so the user can watch it instead.
    theme_art::begin();
    psram_mark("after theme_art");

    // --- Display + LVGL (M0) ----------------------------------------------
    // CO5300 AMOLED over QSPI + LVGL draw buffers in PSRAM, then a hello screen.
    // The panel is powered from the always-on DC1 rail, so it lights without the
    // PMIC. Touch (CST9217 indev) + AXP2101 come in later milestones.
    if (!display::begin()) {
        Serial.println("[!] display::begin() failed — check QSPI pins / power.");
    }
    // The owner's own brightness, from here on. display::begin() lights the panel at
    // BRIGHTNESS_DEFAULT and nothing used to correct that until the first idle or wake,
    // so a level set in Settings > Display came back only after the screen had dimmed
    // once. loadSettings() ran above, so the saved value is already in g_brightnessDay.
    applyBrightness();
    page_slide::begin();
    // The bake, now that there is a screen to narrate it on. Only does real work on the
    // first boot after a theme push; the progress callback puts "Preparing theme, k of n"
    // on update_ui's plain panel while it grinds, which is the second-restart leg of an
    // update the user was previously left to guess about.
    //
    // The panel is still dark here: ui_create() no longer raises the splash, so nothing has
    // painted yet. The order below is the one Zion asked for after watching an install:
    // the title card must not appear until the theme is installed, and then it holds for
    // three seconds and gives way to the clock. It used to go up first and carry the bake
    // progress in small type along its bottom edge, which read as "finished, but not".
    // So: bake behind the plain panel, THEN the splash, THEN the panel comes down under
    // it (bake_done repaints, and with the splash already over everything that repaint
    // never shows the Flight Tracker for a frame).
    theme_art::set_progress([](const char *name, int done, int total) {
        if (done == 0 && !name) update_ui::bake_begin(total);
        else update_ui::bake_progress(name, done, total);
    });
    theme_art::bake_active_theme();
    ui_splash_show();          // the theme's title card, clean, with the install behind it
    update_ui::bake_done();    // no-op on an ordinary boot
    // After the bake and after lv_init(): the font loader reads the freshly baked fonts,
    // and every view built below gets the theme's typography on its first label.
    theme_font::begin();
    build_hold_warning();   // hold-to-reboot countdown, sits above every app

    // restore the saved theme, then persist any future change
    {
        Preferences p;
        p.begin("capsuleradar", true);
        // One-time migration: Phosphor and Amber CRT were retired, leaving Orb/Military/
        // Aviator renumbered 0/1/2. Remap whatever's stored (old numbering: 0=Phosphor
        // 1=Orb 2=Amber 3=Military 4=Aviator) once; after that it's already in the new
        // scheme and this is a no-op. Default (no "theme" key at all) reads as old-scheme
        // Aviator so it lands on new Aviator too, same as everything else.
        const bool migratedV2 = p.getBool("themeMigV2", false);
        int t = p.getInt("theme", 4);
        g_showSweep = p.getBool("sweep", true);
        g_showAirports = p.getBool("airports", true);
        // Read only when the active theme has no opinion, and nothing follows this that
        // reads them again. Three CUSTOM_RADAR_{HIDEGROUND,MINALT,DEADZONE} blocks used to
        // sit immediately below and assign unconditionally, which made the guard above
        // ornamental: applyThemeSettings() applied the theme's altitude floor and ground
        // filter, and sixty lines later the macros put the last-pushed design's values back
        // over the top of them. A theme could state both, have both parsed correctly off
        // the card, see them logged as applied, and still fly neither.
        {
            const theme_style::Radar &rs = theme_style::radar();
            if (rs.hideGround < 0) g_hideGround = p.getBool("hideground", false);
            if (rs.minAltFt   < 0) g_minAltFt   = p.getInt("minalt", 0);
        }
        g_milOnly = p.getBool("milonly", false);
        g_acClass = p.getBool("acclass", true);
        // Migrate the old quarter-turn setting (rot=0..3) without changing existing
        // installations' orientation. New firmware stores actual degrees separately.
        g_rotation = p.isKey("rotDeg") ? p.getInt("rotDeg", 0) : p.getInt("rot", 0) * 90;
        g_rotation = constrain(g_rotation, 0, 359);
        p.end();
        if (!migratedV2) {
            switch (t) {                     // old numbering -> new (see comment above)
                case 1:  t = THEME_ORB;      break;
                case 3:  t = THEME_MILITARY; break;
                case 4:  t = THEME_AVIATOR;  break;
                default: t = THEME_AVIATOR;  break;   // old Phosphor(0)/Amber(2)/anything else
            }
            Preferences pw;
            pw.begin("capsuleradar", false);
            pw.putInt("theme", t);
            pw.putBool("themeMigV2", true);
            pw.end();
        }
        radar::setTheme(t);
        ui_apply_theme(t);   // setThemeChangedCb isn't registered yet — paint the HUD explicitly
        radar::setSweepEnabled(g_showSweep);
        radar::setAirportsEnabled(g_showAirports);
        g_adsb.setHideGround(g_hideGround);
        g_adsb.setMinAltFt((float)g_minAltFt);
        g_adsb.setMinDistKm(deadZoneKm());
        g_adsb.setMilitaryOnly(g_milOnly);
        radar::setTrailLength(g_trailLen);
        radar::setMaxOnScreen(g_maxAc);
        radar::setClassShapes(g_acClass);
        display::setRotation((uint16_t)g_rotation);
        g_rotation = display::rotation();
    }
    radar::setThemeChangedCb(saveTheme);
    ui_set_units(g_units);                       // apply saved unit preset
    ui_set_wx_units(host_wx_is_imperial());      // apply saved (or auto-resolved) weather units
    ui_set_wx_zoom(g_wxZoomTier);                 // apply saved weather map zoom tier

    knob::begin();     // rotary encoder on GPIO16/17/18

    // --- App shell: the knob flips between full-screen apps ------------------
    // Clock goes first (app index 0, the boot app) on purpose: it's the only app that
    // needs no network data to be fully correct (RTC-seeded time), so it's what should
    // be sitting there the instant the splash clears, while WiFi/ADS-B/weather are still
    // connecting in the background. See the UI-pump loop below, right before the
    // blocking WiFi connect call, for the other half of that plan.
    // display::begin() already built the radar UI onto the active screen; Flight Tracker
    // and Weather Radar share that screen: "Weather" just jumps its tileview to the
    // original app's weather tile (view 3). List/Stats stay touch-swipe-only (swipe
    // right from Radar) — they don't get their own knob-menu entry. Push while on Radar
    // cycles the visual theme (Phosphor/Orb/Amber/Military/Aviator).
    // App lineup, in app_shell::Slot order. Every app is always registered (so indices never
    // shift), but the ones a Launch Kit theme flash turns off (custom_apps.h) are
    // marked hidden — still built, just skipped when the knob cycles the menu. The
    // default custom_apps.h has all apps on, so a stock build / single-screen push
    // is unchanged.
    lv_obj_t *radarScreen = lv_scr_act();
    psram_mark("after display+radar");
    clockview::init();
    psram_mark("after clockview");
    // onEnter takes the canvas, onExit gives it back. It answers neither a turn nor a press.
    app_shell::add(clockview::screen(), theme_style::names().clock, nullptr, nullptr, false, clockview::onEnter, clockview::onExit, !theme_style::apps().clock);
    app_shell::add(radarScreen, theme_style::names().flight, radar_press_custom_or_theme, radar_turn_select, false, radar_show_home_custom, radar_exit_release_style, !theme_style::apps().flight);
#if WEATHER_ENABLED
    app_shell::add(radarScreen, theme_style::names().weather,  weather_press_cycle, nullptr, false, radar_show_weather, radar_hide_weather, !theme_style::apps().weather);
#endif
#if FORECAST_ENABLED
    forecastview::init();
    psram_mark("after forecastview");
    app_shell::add(forecastview::screen(), FORECAST_NAME, nullptr, nullptr, false,
                   forecastview::onEnter, forecastview::onExit, false);   // reads the stored forecast; no press, no turn
#endif
#if GLOBE_ENABLED
    globeview::init();
    app_shell::add(globeview::screen(), GLOBE_NAME, nullptr, globeview::onTurn, false,
                   []() {
                       char name[40] = "";
                       host_location_name(name, sizeof(name));
                       globeview::onEnter(g_settings.homeLat, g_settings.homeLon, name);
                   },
                   globeview::onExit, false);   // turning spins the globe; it glides home after 5 s
#endif
#if SAT_ENABLED
    satview::init();
    psram_mark("after satview");
    app_shell::add(satview::screen(), SAT_NAME, nullptr, satview::onTurn, false,
                   []() {
                       char name[40] = "";
                       host_location_name(name, sizeof(name));
                       satview::onEnter(g_settings.homeLat, g_settings.homeLon, name);
                   },
                   satview::onExit, false);   // turning steps through the satellites
#endif
    podcast::begin();               // after the card is mounted: its picture lives there
    alarm_clock::begin();
#if MESH_ENABLED
    meshview::init();
    {
        char id[80]; host_mesh_id_get(id, sizeof(id));
        meshview::setNodeId(id);
        meshview::setShown(host_mesh_shown());
    }
    psram_mark("after meshview");
    app_shell::add(meshview::screen(), MESH_NAME, nullptr, meshview::onTurn, false,
                   meshview::onEnter, meshview::onExit, false);   // turning steps from neighbour to neighbour
#endif
#if !APPS_LAUNCH_ONE
    spycamview::init();
    psram_mark("after spycamview");
    app_shell::add(spycamview::screen(), theme_style::names().surveillance, spycamview::onPress, spycamview::onTurn, false, nullptr, nullptr, !theme_style::apps().surveillance);  // push cycles cams; clip loads lazily on commit
#endif
    // Intel before Settings. It used to be appended after, purely because the jumps below
    // were written as bare integers and moving anything would have pointed the jumps at
    // the wrong screen. They name app_shell::Slot now, so the menu can be ordered the way it
    // should read: Settings last, after everything it configures.
#if NEWS_ENABLED
    intelview::init();
    psram_mark("after intelview");
    app_shell::add(intelview::screen(), theme_style::names().headlines,
                   intelview::onPress, intelview::onTurn, false, intelview::onEnter, intelview::onExit, !theme_style::apps().headlines);  // push fetches now, or toggles scroll mode when the type size overflows; onEnter resets to the top
#endif
#if !APPS_LAUNCH_ONE
    tickerview::init();
    psram_mark("after tickerview");
    app_shell::add(tickerview::screen(), theme_style::names().ticker,
                   tickerview::onPress, tickerview::onTurn, false,
                   tickerview::onEnter, tickerview::onExit, !theme_style::apps().ticker);  // turn steps the watchlist; onEnter takes the strip canvas only when the design curves it
#endif
#if LIVECAM_ENABLED
    load_livestream_url();
    livecamview::init(g_livestreamUrl);
    psram_mark("after livecamview");
    app_shell::add(livecamview::screen(), LIVECAM_NAME, nullptr, nullptr, false,
                   livecamview::onEnter, livecamview::onExit, false);  // onEnter opens the stream, onExit closes it
#endif
    radio::begin();
    radioview::init();
    psram_mark("after radioview");
    app_shell::add(radioview::screen(), "Radio", radioview::onPress, radioview::onTurn, false,
                   radioview::onEnter, radioview::onExit, false);   // push plays/stops; turn: station, or volume while playing
    stromview::init();
    app_shell::add(stromview::screen(), "Stromnetz", nullptr, stromview::onTurn, false,
                   stromview::onEnter, stromview::onExit, false);   // turn: the other page
    preisview::init();
    app_shell::add(preisview::screen(), "Strompreis", nullptr, preisview::onTurn, false,
                   preisview::onEnter, preisview::onExit, false);   // turn: an hour of today, back to now by itself
    aktienview::init();
    app_shell::add(aktienview::screen(), lang::de() ? "Aktien" : "Stocks", nullptr, aktienview::onTurn, false,
                   aktienview::onEnter, aktienview::onExit, false);   // turn: the next share
    drucker::begin();
    druckerview::init();
    app_shell::add(druckerview::screen(), lang::de() ? "3D-Drucker" : "3D printer", nullptr, nullptr, false,
                   druckerview::onEnter, druckerview::onExit, false);
    app_shell::setAbsent(app_shell::APP_DRUCKER, true);                 // until a print runs, see loop()
    {
        OrbLvPsramScope psram;   // 48 KB of internal RAM otherwise, for a page rarely open (lv_psram_alloc.h)
        settingsview::init();
    }
    psram_mark("after settingsview");
    // The Alarm page (app_shell::APP_ALARM): Settings' screen, opened straight on its alarm page.
    app_shell::add(settingsview::screen(), lang::de() ? "Wecker" : "Alarm",
                   settingsview::onPress, settingsview::onTurn,
                   true, settingsview::onEnterAlarm, settingsview::onExit, false);
    // Info (app_shell::APP_INFO): firmware, IP, WiFi and theme, on Settings' screen too.
    app_shell::add(settingsview::screen(), "Info",
                   settingsview::onPress, settingsview::onTurn,
                   true, settingsview::onEnterInfo, settingsview::onExit, false);
    app_shell::add(settingsview::screen(), theme_style::names().settings,
                   settingsview::onPress, settingsview::onTurn,
                   true, settingsview::onEnter, settingsview::onExit, false);  // captures the knob on entry; onEnter resets to the menu and takes the text canvas, onExit gives it back
    // Before anything jumps to a slot by name. See app_shell::verifySlots(): the enum and
    // the registration order above have drifted apart twice, and both times the only
    // symptom was the wrong screen appearing with nothing said about it.
#if APPS_LAUNCH_ONE
    // A theme is allowed to ask for an app this build does not carry — theme.json's roster
    // is the design's opinion about a finished product, and TC-008 keeps those keys alive
    // whether or not this firmware acts on them. But asking and silently getting nothing is
    // the shape of every fault this week, so it is said out loud once, here, naming the app.
    {
        const theme_style::Apps &ta = theme_style::apps();
        const struct { bool want; const char *name; } cut[] = {
#if !WEATHER_ENABLED
            { ta.weather,      "Weather Radar" },
#endif
            { ta.surveillance, "Surveillance"  },
            { ta.ticker,       "Stock Ticker"  },
#if !NEWS_ENABLED
            { ta.headlines,    "News"          },
#endif
        };
        for (const auto &c : cut)
            if (c.want)
                Serial.printf("[shell] theme asks for \"%s\" but this build does not carry it "
                              "(APPS_LAUNCH_ONE / NEWS_ENABLED in config.h). Its settings are still "
                              "read and kept; nothing draws them.\n", c.name);
    }
#endif
#if WEATHER_ENABLED
    // The reverse case: the build carries the weather radar and the theme hides it. Legal,
    // but the knob then skips it with nothing on screen to say why.
    if (!theme_style::apps().weather)
        Serial.println("[shell] this build carries \"Weather Radar\" but the theme's theme.json "
                       "sets \"weather\": false, so the knob menu skips it.");
#endif
    app_shell::verifySlots(settingsview::screen());
    apps_apply_saved();                // Settings > Apps, before begin() picks where to start
    app_shell::begin();                // start on home(): the clock, unless it is switched off
    psram_mark("after app_shell::begin");

    // Fresh out of the box, or right after Settings > Reset: skip the clock and walk
    // straight into WiFi setup instead — see host_factory_reset().
    bool wantWifiSetup = false;
    {
        Preferences p;
        p.begin("capsuleradar", true);
        // Set by Settings > Reset. NOT set on a factory-fresh board: an erased NVS reads
        // the default, false, which is why a brand-new Orb never got this prompt and sat
        // on a clock instead. The real answer comes from autoConnect below, which is the
        // only thing that actually knows whether there is a network to join.
        wantWifiSetup = p.getBool("needsWifiSetup", false);
        p.end();
#if CUSTOM_BOOT_TARGET == 1
        // Set only by the splash push (the clock push clears it, even if a custom
        // splash is still baked in) — so this is genuinely "you just pushed the
        // splash," not "a custom splash happens to exist." Lands on the About page,
        // which holds the same splash art up indefinitely (push the knob to leave)
        // instead of the ordinary 2s-hold-then-fade, so it stays put to look at.
        else {
            app_shell::selectApp(app_shell::APP_SETTINGS);
            app_shell::setCaptured(true);
            settingsview::openAboutPage();
        }
#elif CUSTOM_BOOT_TARGET == 2
        // Set only by a Flight Tracker push — boots straight into it instead of
        // landing on the clock and making you swipe/switch over, since a radar
        // push is almost always "I just changed this one screen, go look at it."
        // Selecting APP_FLIGHT runs Flight Tracker's onEnter, which captures the knob for
        // aircraft selection when a custom design is active (see
        // radar_show_home_custom) — left captured on purpose: turning the knob
        // should select an aircraft immediately, not open the switcher, since
        // that's the whole point of landing here. Press the knob to leave
        // selection mode and reach the switcher/menu (Settings -> WiFi etc.) —
        // same gesture Settings itself already uses to back out.
        else {
            app_shell::selectApp(app_shell::APP_FLIGHT);
        }
#endif
    }

    imu_begin();       // face-down sleep (no-op if the IMU isn't detected)
#if TOUCH_SWIPE_ENABLED
    touch_swipe::begin();   // after imu_begin(): that is what brings the shared I2C bus up
#endif
    battery_begin();   // AXP2101 (no-op if not detected / no battery)
    battery_enable_codec_rail();   // power the ES8311 analog rail before audio init

    setenv("TZ", g_tz.c_str(), 1); tzset();   // local time for display even before NTP (loadSettings ran above)
    Serial.printf("[tz] %s (source %u)\n", g_tz.c_str(), (unsigned)g_tzSrc);
    rtc_begin();
    rtc_seed_clock();                   // offline clock/date from the PCF85063
    clock_wind::begin();            // the stored wind, before any screen asks about it
    chime_library::begin();         // every chime on the card, and which one was chosen
    if (audio_begin()) {                // ES8311 alert pings (no-op if codec absent)
        audio_set_volume(g_volume);
        audio_set_muted(g_muted);
    }

    // --- Radar UI ----------------------------------------------------------
    // radar::init() runs inside display::begin() (LVGL must be up first).

    // The splash stays up, frozen, through everything below. Its hold-then-fade timer only
    // advances while lv_timer_handler() runs, and the pump that drives it now sits at the
    // very END of setup(), after WiFi. It used to sit here, which revealed the clock early
    // and then drew a black "connecting" notice over it, and a "Ready" card after that:
    // the clock appeared, so it looked finished, and then it visibly was not. The order
    // Zion asked for is finish everything, then the splash for three seconds, then the
    // clock, and nothing after. The next call blocks for up to twenty seconds, so the
    // splash says what is happening on its own status line meanwhile.
    update_ui::booting("Connecting to your network");

    // --- WiFi (captive portal, non-blocking) ------------------------------
    // First boot opens the "The Orb Setup" AP to enter WiFi creds. Non-blocking
    // so the radar keeps animating while you configure WiFi from your phone.
    g_wm.setConfigPortalBlocking(false);
    g_wm.setTitle("IronOrb");
    // The captive portal wears the web interface's light look (WEB_CSS's colours), so the
    // first page a new owner sees matches theorb.local. Injected after WiFiManager's own
    // stylesheet, so these rules win; its signal icons stay as they are.
    g_wm.setCustomHeadElement(
        "<style>"
        "body{background:#f5f5f4;color:#2a2622;font-family:system-ui,-apple-system,sans-serif;line-height:1.5}"
        "h1,h2,h3{color:#2a2622;font-family:system-ui,-apple-system,sans-serif;letter-spacing:-.01em}"
        "button,input[type=submit],input[type=button],.btn{background:#a65e3f!important;color:#fff!important;"
        "border:0!important;border-radius:9px!important;font-weight:600;font-family:system-ui,sans-serif}"
        "button.D{background:#b0452e!important}"
        "input,select{background:#fff!important;color:#2a2622!important;"
        "border:1px solid #d0d0cf!important;border-radius:9px!important}"
        "input[type=radio],input[type=checkbox]{accent-color:#a65e3f}"
        "a{color:#a65e3f}a:hover{color:#a65e3f}label{color:#7a7570}"
        ".msg{background:#fff;border-color:#e0e0df;border-radius:9px}.msg.P{border-left-color:#a65e3f}.msg.P h4{color:#a65e3f}"
        "</style>");
    // After the portal saves new credentials, reboot for a clean start: WiFiManager's
    // own port-80 server (and mDNS) don't cleanly hand over to our web server / STA
    // interface in non-blocking mode, so the config page is flaky until a fresh boot.
    g_wm.setSaveConfigCallback([]() {
        Serial.println("[wifi] new credentials saved -> rebooting for a clean web/mDNS start");
        g_rebootAtMs = millis() + 2500;   // let the portal deliver its 'saved' page first
    });
    // DISABLED on purpose (2026-08-15). A secrets.h fallback used to run here and it was
    // destructive: WiFi.SSID() is empty this early because the WiFi driver has not loaded
    // the stored credentials yet, so the guard was always true, and the WiFi.begin() below
    // it overwrote the user's real saved network on EVERY boot. When the fallback
    // credentials then failed to associate, the device came up in the config portal with
    // its good credentials already gone.
    //
    // If this comes back, it must (a) determine "no stored network" properly, which means
    // after WiFi.mode(WIFI_STA) or via WiFiManager's own getWiFiSSID(), and (b) never call
    // WiFi.begin() with fallback credentials before autoConnect() has had its turn.
    psram_mark("before wifi connect");
    // Belt as well as braces: ask the SDK to keep the link up on its own, in addition to the
    // explicit retry in adsb_task. This alone is not enough — it gives up after repeated
    // failures, which is exactly the case that stranded the device — but it recovers the
    // common brief blip without waiting for the 20 s retry.
    WiFi.setAutoReconnect(true);
    // Say why the station drops, every time. The core logs it only at a debug level this
    // build silences, so a failed join used to leave nothing to go on but "check the password".
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
        const uint8_t r = info.wifi_sta_disconnected.reason;
        wifi_note_drop(info.wifi_sta_disconnected.ssid, info.wifi_sta_disconnected.ssid_len, r);
        Serial.printf("[wifi] dropped: reason %u (%s)\n", (unsigned)r,
                      WiFi.STA.disconnectReasonName((wifi_err_reason_t)r));
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    // And the two steps between "trying" and "connected": associating with the access point
    // (the password was accepted) and getting an address from it. A join that stops between
    // them is a DHCP problem, not a password one, and it raises no disconnect at all.
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
        wifi_note_assoc(info.wifi_sta_connected.ssid, info.wifi_sta_connected.ssid_len);
        Serial.printf("[wifi] associated with '%.*s' on channel %u; waiting for an address\n",
                      (int)info.wifi_sta_connected.ssid_len, (const char *)info.wifi_sta_connected.ssid,
                      (unsigned)info.wifi_sta_connected.channel);
    }, ARDUINO_EVENT_WIFI_STA_CONNECTED);
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
        Serial.printf("[wifi] got address %s\n", IPAddress(info.got_ip.ip_info.ip.addr).toString().c_str());
    }, ARDUINO_EVENT_WIFI_STA_GOT_IP);
    // WHAT IS STORED, read properly, before anything tries to use it. The driver has to be
    // up for esp_wifi_get_config() to answer (it loads the saved network from NVS as part
    // of coming up), and the return code has to be checked, because an unchecked call
    // leaves the buffer holding whatever the stack held. That unchecked read is what
    // WiFiManager's getWiFiSSID() does, and below it used to run AFTER a failed autoConnect
    // had opened the portal and switched the station side off, which is exactly when the
    // call fails. So a slow first association on a cold boot read back as "no network
    // stored" on some boots and as the right name on others, purely by what the stack
    // happened to hold: CanadianAvenger's 2.16.17 report, "WiFi not remembered" on one
    // power cycle and remembered on the next.
    WiFi.mode(WIFI_STA);
    char storedSsid[33] = {0};
    {
        wifi_config_t cur = {};
        if (esp_wifi_get_config(WIFI_IF_STA, &cur) == ESP_OK)
            snprintf(storedSsid, sizeof(storedSsid), "%s", (const char *)cur.sta.ssid);
    }
    const bool haveStoredNetwork = storedSsid[0] != '\0';
    wifi_join_strongest();
    Serial.printf("[wifi] stored network: %s\n", haveStoredNetwork ? storedSsid : "(none)");
    // NEVER OPEN THE PORTAL OVER A STORED NETWORK. When autoConnect fails it starts the
    // "The Orb Setup" access point, and WiFiManager turns the station side OFF to do it
    // (_disableSTAConn). Nothing ever turned it back on: the SDK's own reconnect has
    // nothing to reconnect, and WiFi.reconnect() from the network task is a no-op with the
    // station disabled. So "reconnecting in the background", which the log promised, was
    // never happening; the Orb sat in AP mode until somebody pulled the plug, and the
    // second power cycle was the one that "brought the WiFi back". With a network stored
    // the portal stays shut, the station side stays up, and a slow router costs a few
    // seconds of "No WiFi" instead of a night of it. The portal still opens when there is
    // nothing stored, or after Settings > Reset, which are the two times it is the answer.
    g_wm.setEnableConfigPortal(wantWifiSetup || !haveStoredNetwork);
    // BOUNDED. There was no connect timeout at all, so autoConnect blocked for the library
    // default while the screen above promised "up to twenty seconds" — measured at about
    // forty-five on the bench. Twelve is comfortably more than a healthy association needs
    // and is the number the boot screen can honestly stand behind. Missing it is no longer
    // costly (see above), so it is not worth stretching for a slow router.
    g_wm.setConnectTimeout(12);
    const bool wifiUp = g_wm.autoConnect("IronOrb Setup");
    if (wifiUp)                          Serial.println("[wifi] connected");
    else if (g_wm.getConfigPortalActive()) Serial.println("[wifi] config portal open - join 'IronOrb Setup' to set WiFi; UI stays live");
    else                                 Serial.printf("[wifi] '%s' did not come up in time; the station side stays on and keeps trying\n", storedSsid);

    // No network means the first thing anyone should see is how to give it one, not a
    // clock that cannot tell the time. Both routes are open from here: the knob walks
    // through scan/pick/password on the screen itself, and the same moment the portal is
    // up on "The Orb Setup" for anyone who would rather type on a phone.
    // "Did not connect just now" and "was never configured" are different things. An Orb
    // with a good saved network that was merely slow, or whose router was still waking up,
    // must not be sent to the setup screen and asked to configure something it already
    // knows. With a network stored and simply not up, the Flight Tracker's "No WiFi" banner
    // says so, the clock shows its face at twelve until the time arrives, and the SDK plus
    // the network task's 20 s retry keep working on it: report the state, keep trying, and
    // do not demand setup for something already set up.
    if (!wifiUp && !haveStoredNetwork) wantWifiSetup = true;
    // UX-024, and it comes before the WiFi choice on purpose. Both are things the Orb is
    // missing, and the card is the one that needs somebody to go and find a physical
    // object, so it is the one worth saying while they are still standing at the desk.
    //
    // The notice is dismissible and the boot continues either way: the device really does
    // run without a card, on the flash-baked artwork, so refusing to start would break a
    // working Orb in order to report a degraded one. What it must not do is stay silent,
    // which is what it did until now — sdcard::begin() returned false, printed one line to
    // a serial port nobody was watching, and the owner was left to work out for themselves
    // why no design would install.
    if (!sdcard::mounted()) {
        app_shell::selectApp(app_shell::APP_SETTINGS);
        app_shell::setCaptured(true);
        settingsview::openNoSdCardNotice(wantWifiSetup);   // chains into WiFi setup if that is owed too
    } else if (wantWifiSetup) {
        app_shell::selectApp(app_shell::APP_SETTINGS);
        app_shell::setCaptured(true);   // Settings captures the knob on entry; match that
        settingsview::openWifiSetupPrompt();
    }

    // --- OTA ---------------------------------------------------------------
    // ArduinoOTA is started from loop() once WiFi connects (see otaUp there).

    // --- ADS-B client + task ----------------------------------------------
    float queryKm = queryRadiusKm();
    g_adsb.begin(g_settings.homeLat, g_settings.homeLon, queryKm);
    // Four 360x360 RGB565 frame buffers, ~1 MB, and until now allocated even when the
    // active theme has Weather Radar switched off. Same reasoning as the Surveillance
    // clip buffer: an app you cannot reach should not be holding a quarter of the memory
    // the visible screens are competing for.
    // NOT here, for either branch. The weather app takes its buffers when it is opened,
    // from the network task that owns them (see radar_show_weather), and an app the theme
    // has switched off can never be opened, so it never asks. The skip is implicit.

    // cloud_image_begin() intentionally not called: the satellite-cloud view was dropped
    // from the Weather app's knob cycle, so its two full-frame PSRAM buffers (~0.5MB) would
    // just sit unused. That memory goes to the Weather Radar animation frames instead.
    g_ac_mutex = xSemaphoreCreateMutex();
    psram_mark("before adsb task");
    // 9 KB since 2.33.0, for TLS. With https:// permitted (net_fetch.h), a full handshake to
    // the MeshCore analyzer measured 7.0 KB of this stack at its peak; at the old 7 KB that is
    // an overflow, not a margin. 2 KB of internal RAM is the price of HTTPS on this task.
    xTaskCreatePinnedToCore(adsb_task, "adsb", 9216, nullptr, 1, &g_adsbTaskHandle, 0);
    // 7168, not 6144. 6144 was tried and MEASURED: under a real fetch the high-water mark
    // fell to 1,012 bytes of headroom, which is not a margin, it is a fuse. A FreeRTOS stack
    // overflow is a hard crash and this task runs unattended for weeks. So the saving here is
    // 1 KB rather than 2; the real memory came from audio (reserving 4 KB to use 0.8) and
    // from keeping allocations off internal RAM in the first place.
    //
    // Measured on the device (uxTaskGetStackHighWaterMark over multi-minute soaks, the feed
    // both succeeding and failing): peak usage ~5.3 KB. Was 16 KB, then 8 KB, now 6 KB.
    //
    // A task stack is INTERNAL RAM, which is the resource this device actually runs out of:
    // a clean boot leaves about 9.5 KB free, and a TCP connect plus an HTTP request needs
    // more than that at peak. Every kilobyte reserved and never touched here is a kilobyte
    // the network cannot have. 6144 keeps ~800 B over the observed peak, and the high-water
    // mark is printed every 15 s in [memdbg] so the margin is watched rather than assumed.
    // The old comment here said "TLS needs a big stack"; that stopped being true when the
    // TLS fallback was disabled above, and even the plain-HTTP path never came close to
    // justifying the size. 8 KB keeps roughly double the observed peak as margin and returns
    // 8 KB of internal RAM, which is the exact resource the feed is starved for.

    // configuration web page (http://theorb.local/)
    g_web.on("/diag", []{ g_web.send(200, "text/plain", diag::text()); });
    // Per-task and heap-fragmentation detail, added for the 2026-08-22 investigation into
    // why ADS-B reads start timing out a minute or two into Flight Tracker. /health already
    // gives one internal-heap number; this is who is holding the rest of it, and how broken
    // up what remains actually is (a device can report 8 KB free and still be unable to
    // satisfy a 2 KB request if that 8 KB is forty scattered 200-byte crumbs).
    g_web.on("/taskmem", []{
        multi_heap_info_t hi;
        heap_caps_get_info(&hi, MALLOC_CAP_INTERNAL);
        char b[640];
        snprintf(b, sizeof(b),
            "{\"internal\":{\"free_bytes\":%u,\"largest_free_block\":%u,"
            "\"free_blocks\":%u,\"allocated_blocks\":%u,\"total_blocks\":%u},"
            "\"stack_free_bytes\":{\"adsb\":%u,\"audio\":%u,\"loop\":%u},"
            "\"radar_active\":%s}",
            (unsigned)hi.total_free_bytes, (unsigned)hi.largest_free_block,
            (unsigned)hi.free_blocks, (unsigned)hi.allocated_blocks,
            (unsigned)(hi.free_blocks + hi.allocated_blocks),
            (unsigned)(g_adsbTaskHandle ? uxTaskGetStackHighWaterMark(g_adsbTaskHandle) : 0),
            (unsigned)audio_stack_free_bytes(),
            (unsigned)uxTaskGetStackHighWaterMark(nullptr),   // nullptr = the calling (loop) task
            g_radarViewActive ? "true" : "false");
        g_web.send(200, "application/json", b);
    });
    // Reboot on request. Added because capturing the boot log (the only place the PSRAM
    // ledger prints) otherwise means physically unplugging the device, and the serial
    // port cannot be held open during a flash anyway. Deliberately delayed so the HTTP
    // response reaches the caller first, same pattern as the settings handlers above.
    g_web.on("/reboot", []{
        g_web.send(200, "text/plain", "rebooting");
        update_ui::rebooting();     // no-op unless the update overlay is up
        g_rebootAtMs = millis() + 400;
    });
    // Switch the active theme, e.g. /theme?slug=modern. Until this existed, pushing a
    // theme from Launch Kit copied its files onto the card but left the device running
    // whichever theme it was already on, so "push Modern to the Orb" produced the old
    // theme's artwork wearing the new theme's compiled fonts. Settings > Design was the
    // only way to actually select one, which is a menu dive for something the push
    // already knows. theme_select::set() persists to NVS and reboots by itself.
    g_web.on("/theme", []{
        const String slug = g_web.arg("slug");
        if (!slug.length()) { g_web.send(400, "text/plain", "missing slug"); return; }
        // Only switch to a theme that is genuinely on the card; a typo would otherwise
        // leave the device pointing at an empty folder and drawing stock art.
        static char slugs[theme_select::MAX_THEMES][theme_select::MAX_SLUG_LEN];
        const int n = theme_select::listInstalled(slugs);
        bool found = false;
        for (int i = 0; i < n && !found; ++i) found = (slug == slugs[i]);
        if (!found) { g_web.send(404, "text/plain", "no such theme on the card"); return; }

        g_web.send(200, "text/plain", "switching");
        Serial.printf("[theme] switching to '%s' by request\n", slug.c_str());
        // Applied from loop(), not here: theme_select::set() reboots, which would cut the
        // HTTP response off before the client ever saw it.
        g_pendingSlug   = slug;
        g_applySlugAtMs = millis() + 400;
    });
    // Diagnostic: hide/show one radar layer live, so each layer's per-frame cost can be
    // priced by watching fps change instead of reflashing once per hypothesis. Nothing
    // persists it; a reboot or re-entering the app puts every layer back.
    g_web.on("/rdbg", []{
        if (g_web.hasArg("poll")) {
            g_pollOverrideMs = (uint32_t)g_web.arg("poll").toInt();
            Serial.printf("[adsb] poll interval override -> %lu ms\n", (unsigned long)g_pollOverrideMs);
            g_web.send(200, "text/plain", "poll set");
            return;
        }
        const int  kind = g_web.arg("layer").toInt();
        const bool hide = (g_web.arg("hide") != "0");
        radar::debugHideLayer(kind, hide);
        g_web.send(200, "text/plain", hide ? "hidden" : "shown");
    });
    // Machine-readable device state, so diagnosis starts from facts instead of from a
    // photograph of the screen (workflow rule R2). largest_block matters as much as
    // free: an allocation can fail with plenty of total free PSRAM if churn has
    // fragmented it below the requested size.
    g_web.on("/health", []{
        char b[420];
        snprintf(b, sizeof(b),
                 // slug is the permanent folder id, theme is the display name. Reporting
                 // only the slug is what made "Modern" and "the-office" look unrelated.
                 // `assets` is the fingerprint of the theme data this device is actually
                 // running. Launch Kit compares it with the staged theme to decide whether
                 // anything needs sending at all, which is what turns a no-op push into a
                 // few seconds instead of shipping twenty unchanged files.
                 "{\"fw\":\"%s\",\"slug\":\"%s\",\"theme\":\"%s\",\"weld\":%lu,\"assets\":%lu,\"uptime_s\":%lu,"
                 "\"psram_free_kb\":%u,\"psram_largest_kb\":%u,"
                 "\"heap_free_kb\":%u,\"heap_largest_kb\":%u,"
                 "\"fps\":%u,\"lvgl_ms_per_s\":%u,\"flush_ms_per_s\":%u,"
                 "\"screens_per_s\":%u,"
                 "\"wifi_rssi\":%d,\"boot_reason\":\"%s\"}",
                 FW_VERSION, theme_select::activeSlug(), theme_style::themeLabel(),
                 (unsigned long)CUSTOM_WELD_HASH,
                 (unsigned long)theme_style::assetsFingerprint(),
                 (unsigned long)(millis() / 1000UL),
                 (unsigned)(ESP.getFreePsram() / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024),
                 (unsigned)(ESP.getFreeHeap() / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024),
                 host_fps(), host_lvgl_load(), host_flush_load(), host_screens_per_s(),
                 (int)WiFi.RSSI(),
                 esp_reset_reason() == ESP_RST_POWERON ? "power-on" :
                 esp_reset_reason() == ESP_RST_SW      ? "software" :
                 esp_reset_reason() == ESP_RST_TASK_WDT ? "watchdog" : "other");
        g_web.send(200, "application/json", b);
    });
    g_web.on("/sdput", HTTP_POST, handleSdPutDone, handleSdPutUpload);   // Launch Kit pushes theme files here
    // The page that drives /sdput from a browser, so a theme can arrive over WiFi from any
    // device on the network rather than only down a USB cable from a Chromium desktop.
    g_web.on("/install", []{ g_web.send_P(200, "text/html", INSTALL_PAGE); });
    // What is on the card, for the page above. The same answer the serial link gives, which
    // matters now that a cable is optional: Studio is served over HTTPS and can never call
    // this, so the device's own page is the only place the card's contents can be seen.
    g_web.on("/themes.json", []{
        static char slugs[theme_select::MAX_THEMES][theme_select::MAX_SLUG_LEN];
        const int n = theme_select::listInstalled(slugs);
        String out = "{\"active\":\"";
        out += theme_select::activeSlug();
        out += "\",\"themes\":[";
        for (int i = 0; i < n; ++i) {
            char label[64];
            theme_style::labelFor(slugs[i], label, sizeof(label));
            // Quotes are the only character that can appear in a theme name and break this;
            // a name is 40 characters of the user's own typing, not arbitrary bytes.
            String name(label);
            name.replace("\"", "'");
            if (i) out += ',';
            out += "{\"slug\":\""; out += slugs[i];
            out += "\",\"name\":\""; out += name; out += "\"}";
        }
        out += "]}";
        g_web.send(200, "application/json", out);
    });
    g_web.on("/themedel", HTTP_POST, []{
        const String slug = g_web.arg("slug");
        if (!slug.length()) { g_web.send(400, "text/plain", "missing slug"); return; }
        // removeInstalled refuses the theme being worn: every screen is drawing from that
        // folder right now. Switch first, then delete.
        if (!theme_select::removeInstalled(slug.c_str())) {
            g_web.send(409, "text/plain", "cannot delete the theme the IronOrb is wearing");
            return;
        }
        Serial.printf("[theme] deleted '%s' by request\n", slug.c_str());
        g_web.send(200, "text/plain", "ok");
    });
    g_web.on("/", handleRoot);
    g_web.on("/app", handleAppPage);              // an app's switch and what it does (2.45.0)
    g_web.on("/appset", HTTP_POST, handleAppSet); // every app switch on these pages goes through here
    g_web.on("/language", handleLanguage);        // English or German (restarts)
    g_web.on("/legacy", handleLegacyConfig);   // the old configuration form, unadvertised
    g_web.on("/save", HTTP_POST, handleSave);
    g_web.on("/wifi", HTTP_POST, handleWifi);
    g_web.on("/bright", handleBright);
    g_web.on("/vol", handleVol);
    g_web.on("/alerts", handleAlerts);
    g_web.on("/idle", handleIdle);
    g_web.on("/livestream", handleLivestream);   // the Livestream app's camera URL
    g_web.on("/night", handleNight);             // night mode and its hours (2.43.0)
    g_web.on("/alarm", handleAlarm);             // the alarm clock (2.46.0)
    g_web.on("/strompreis", handleStrompreis);   // where the power price comes from (3.6.0)
    g_web.on("/drucker", handleDrucker);         // the 3D printer's address and access code (3.2.0)
    g_web.on("/aktien", handleAktien);           // the Aktien app's shares (3.1.0)
    g_web.on("/radio", handleRadio);             // the Radio app's stations (2.47.0)
    g_web.on("/network", HTTP_GET, handleNetworkPage);          // change WiFi from a browser
    g_web.on("/network/status", HTTP_GET, handleNetworkStatus);
    g_web.on("/network/scan", HTTP_GET, handleNetworkScan);
    g_web.on("/network/join", HTTP_POST, handleNetworkJoin);
    g_web.on("/meshcore", handleMeshcore);       // the MeshCore page's node
    g_web.on("/podcast", handlePodcast);         // the podcast notice's feed
    g_web.on("/updatecheck", handleUpdateCheck); // is there a newer firmware, and how to install it
    g_web.on("/sweep", handleSweep);
    g_web.on("/airports", handleAirports);
    g_web.on("/ground", handleGround);
    g_web.on("/altmin", handleAltMin);
    g_web.on("/milonly", handleMilOnly);
    g_web.on("/trail", handleTrail);
    g_web.on("/acclass", handleAcClass);   // aircraft symbols by size class
    g_web.on("/maxac", handleMaxAc);
    g_web.on("/bigtext", handleBigText);
    g_web.on("/rotate", handleRotate);
    g_web.on("/units", handleUnits);
#if ORB_OTA_ENABLED
    g_web.on("/update", HTTP_GET, handleUpdatePage);
    g_web.on("/update", HTTP_POST,
        []() {
            const bool ok = !Update.hasError();
            g_web.send(200, "text/plain", ok ? "OK" : "FAIL");
            delay(800);
            if (ok) ESP.restart();
        },
        handleUpdateUpload);
#endif
    g_web.begin();

    // Everything is up. Noted for the log only: the "Ready, turn the knob" card that used
    // to gate a first boot after a firmware update is gone. It answered "is it finished?"
    // by interrupting a clock that was already showing, which is the one thing the
    // update_ui contract says must never happen. The answer now is the clock itself,
    // arriving once, after the splash, with nothing behind it.
    bool freshFirmware = false;
    {
        Preferences p;
        if (p.begin("orb", false)) {
            freshFirmware = p.getString("fwseen", "") != FW_VERSION;
            if (freshFirmware) p.putString("fwseen", FW_VERSION);
            p.end();
        }
    }
    // The Flight Tracker's map, projected and etched now, behind the splash, instead of on the
    // first visit: there it froze the swipe from the clock for about 3 s with nothing new on
    // the glass (2.39.1, measured with "?orb swipe"). Later visits only redo it when home or
    // range change. No aircraft yet, so this draws the map and nothing else.
    {
        const uint32_t t0 = millis();
        radar::update(g_snap, g_settings);
        Serial.printf("[radar] map prepared at boot in %lu ms\n", (unsigned long)(millis() - t0));
    }
    update_ui::booted();

    // Now, and only now, the splash gets its three clean seconds and its fade. The clock
    // is already built underneath it (app_shell::begin() above, app index 0), seeded from
    // the RTC, so what the fade reveals is a live, correct clock and the boot is over.
    {
        const uint32_t pumpUntil = millis() + SPLASH_HOLD_MS + 600 + 150;   // hold + fade + margin
        while (millis() < pumpUntil) {
            lv_timer_handler();
            delay(5);
        }
    }

    Serial.printf("setup done (firmware %s, %s)\n", FW_VERSION,
                  freshFirmware ? "first boot after an update" : "already seen this build");

    // A watch on the UI loop that REPORTS and does not reboot. On 2026-11-14 the loop stopped
    // for good (no frames, no web page, no reply over USB) while the feed task on the other
    // core went on fetching aircraft, and nothing said where it had stopped. The task
    // watchdog now prints both cores' backtraces whenever loop() has not come round for 8 s.
    // No panic: a frozen face is not made better by a reboot loop, and long but healthy work
    // on this thread (the weather map's first build, ~2 s) stays well inside the limit.
    const esp_task_wdt_config_t twdt = { .timeout_ms = 8000, .idle_core_mask = 0, .trigger_panic = false };
    if (esp_task_wdt_reconfigure(&twdt) == ESP_OK) enableLoopWDT();
    else Serial.println("[wdt] could not set up the loop watch");
}

// Called every 15 s from loop(). Every pass of the network task sets a stage within a second
// or two unless a request is running, and no request here waits longer than a minute or so
// (the longest is MeshCore's, two tries of 20 s). Ten minutes in one stage is a task that has
// stopped: nothing it owns will move again, so the Orb restarts, and says first, in the log
// that survives the restart (/diag), where it had stopped.
static void net_watch() {
    const uint32_t stuckS = (millis() - g_netStageAt) / 1000UL;
    static bool s_warned = false;
    if (stuckS < 180) { s_warned = false; return; }
    if (!s_warned) {
        s_warned = true;
        Serial.printf("[net] the network task has been in '%s' for %lu s\n", (const char *)g_netStage, (unsigned long)stuckS);
        diag::log("net task in '%s' for %lus", (const char *)g_netStage, (unsigned long)stuckS);
    }
    if (stuckS >= 600) {
        Serial.printf("[net] stuck in '%s' for %lu s; restarting\n", (const char *)g_netStage, (unsigned long)stuckS);
        diag::log("net task stuck in '%s' %lus; restart", (const char *)g_netStage, (unsigned long)stuckS);
        Serial.flush();
        delay(200);
        ESP.restart();
    }
}

void loop() {
    // INPUT FIRST. The encoder is interrupt-driven, so no detent is ever lost — but this
    // used to run at the BOTTOM of the loop, after a full LVGL render and after the web
    // server. A detent arriving while the screen was drawing therefore waited for that
    // draw to finish, then the network work, then a SECOND full draw before anything
    // moved: two frames of latency on every turn, which is what made the knob feel
    // sluggish. Handling it first means a turn is acted on by the very next render.
    knob::poll();                   // drain detents/presses accumulated by the ISR
    app_shell::setAbsent(app_shell::APP_DRUCKER, !druckerview::present());   // swiped to only while it prints
    // Before the input is routed, so a clock that ran out one second ago is already asking
    // by the time the next detent arrives rather than one frame later. Cheap: it compares
    // two integers unless the answer has actually changed.
    wind_notice::tick();
    // And step the crank toward the knob, on the loop's clock rather than on a timer of its
    // own. Returns immediately unless the wind screen is up.
    wind_notice::animate();
    update_hold_warning();          // countdown while the button is held (see build_hold_warning)
    special_banner_tick();          // take the special-aircraft banner down when its time is up
    if (podcast::tick()) {          // a new episode went up: it has to be seen, so wake the screen
        display::noteActivity();
        if (g_idle) { g_idle = false; applyBrightness(); }
    }
    radio::tick();                  // the volume, written once it settles
    {   // The roads for this place: once the location is known, and again when it moves.
        static double s_la = 1e9, s_lo = 1e9;
        if (g_locationSet && millis() > 8000 && (s_la != g_settings.homeLat || s_lo != g_settings.homeLon) && !road_maps::busy()) {
            s_la = g_settings.homeLat; s_lo = g_settings.homeLon;
            road_maps::begin(s_la, s_lo, true);
        }
        if (road_maps::tick()) {                    // they have arrived: every map that was drawn without them
            wx_map_forget();
            radar::roadsChanged();
#if WEATHER_ENABLED
            if (app_shell::index() == app_shell::APP_WEATHER) {
                wx_map_prepare(g_settings.homeLat, g_settings.homeLon, g_wxZoomTier);
                g_wxZoomChanged = true;
            }
#endif
        }
    }
    radioview::tick();              // the stream's status and title, while the page is up
    if (alarm_clock::tick()) {      // the alarm went up: wake the screen, as for the podcast
        display::noteActivity();
        if (g_idle) { g_idle = false; applyBrightness(); }
    }
    {   // night mode follows the clock; a few seconds' lag at 22:00 is nobody's problem
        static uint32_t s_nightCheck = 0;
        if (millis() - s_nightCheck > 5000UL) { s_nightCheck = millis(); night_update(); }
    }
    if (knob::takeLongPress()) {    // held ~8 s -> manual recovery reboot
        Serial.println("[main] knob long-press -> reboot");
        diag::log("knob long-press -> reboot (app %s)", app_shell::name());
        delay(50);
        ESP.restart();
    }
    {
        int32_t kd = knob::takeDelta();
        bool pressed = knob::takePress();
        if (kd != 0 || pressed) {
            g_lastHandMs = millis();
            display::noteActivity();    // knob use keeps the screen awake
            // And brings it back NOW. The idle check below runs on the IMU's 400 ms tick,
            // and the first stranger to build one reported that a twist or a press did not
            // wake the dimmed screen while a rock did; whatever the panel was doing with the
            // deferred write, the knob is the one thing that must never fail to wake it, so
            // the brightness goes back on the same loop as the detent.
            if (g_idle) { g_idle = false; applyBrightness(); }
        }
        if (pressed) diag::log("push (app %s, browsing=%d, captured=%d)",
                               app_shell::name(), app_shell::browsing(), app_shell::captured());
        input_router::dispatch((int)kd, pressed);           // same 3-mode routing the sim uses
    }
    input_router::tick();                                    // a settling rock, resolved without new input
#if TOUCH_SWIPE_ENABLED
    {   // Face down, the glass is against the table: nothing it reports is a person.
        touch_swipe::Result t = touch_swipe::poll(millis());
        // A finger that is being followed until it lifts: along the price ring, in the quick menu,
        // or one that has already opened it and only has to go. The loop runs on meanwhile, so
        // the page redraws under it.
        static enum { FREE, ON_RING, ON_PANEL, SPENT } s_held = FREE;
        quick_menu::tick();
        if (s_held != FREE) {
            int x0, y0, x, y;
            const bool on = touch_swipe::finger(x0, y0, x, y) && !g_asleep;
            if (on) {
                g_lastHandMs = millis();
                display::noteActivity();
                if (s_held == ON_RING) preisview::touchAt(x, y);
                else if (s_held == ON_PANEL) quick_menu::move(x, y);
            } else {
                if (s_held == ON_PANEL) quick_menu::up();
                s_held = FREE;
            }
            t = touch_swipe::NONE;
        } else if (t == touch_swipe::TOUCH && quick_menu::showing() && !g_asleep) {
            int x0, y0, x, y;
            touch_swipe::finger(x0, y0, x, y);
            quick_menu::down(x, y);
            s_held = ON_PANEL;
        }
        if (t != touch_swipe::NONE && !g_asleep) {
            g_lastHandMs = millis();
            display::noteActivity();                   // like the knob: touch keeps it awake
            if (g_idle) { g_idle = false; applyBrightness(); }
            if (t == touch_swipe::TOUCH && s_held == FREE) {   // page_slide has the finger until it lifts
                t = page_slide::stroke();
                if (t == touch_swipe::RING) s_held = ON_RING;
                else if (t == touch_swipe::HOLD) { s_held = SPENT; input_router::hold(); }
                g_lastHandMs = millis();
                display::noteActivity();
            }
            if (t == touch_swipe::NEXT || t == touch_swipe::PREV) {
                diag::log("swipe %s (app %s)", t == touch_swipe::NEXT ? "next" : "prev", app_shell::name());
                input_router::swipe(t == touch_swipe::NEXT ? +1 : -1);
            } else if (t == touch_swipe::MENU) {
                diag::log("swipe menu (app %s)", app_shell::name());
                input_router::swipeMenu();
            } else if (t == touch_swipe::TAP) {
                int tx, ty;
                touch_swipe::lastTap(tx, ty);
                input_router::tap(tx, ty);
            }
        }
    }
#endif
    {   // Auto page. The interval runs from whichever came later: arriving on this app, or
        // the last knob or touch input. So a person using a screen is never moved off it,
        // and a screen nobody is watching moves on once per interval.
        //
        // Deliberately NOT display::inactiveMs(): the IMU counts a knock on the desk as
        // activity, which is right for keeping the screen lit and wrong here, where a desk
        // in use would hold the Orb on one app for ever.
        //
        // Not while face down (the screen is off; moving would only spend memory on apps
        // nobody sees) or mid-install. A move that input_router refuses because something is
        // in use restarts the interval rather than retrying every pass.
        static int      pageIdx   = -1;
        static uint32_t pageSince = 0;
        const uint32_t nowMs = millis();
        if (app_shell::index() != pageIdx) { pageIdx = app_shell::index(); pageSince = nowMs; }
        // Not while the radio plays: moving on would leave the Radio app, and that stops it.
        if (g_autoPageMin && !g_asleep && !orb_link::transferActive() && !radio::playing()) {
            const uint32_t quiet = min(nowMs - pageSince, nowMs - g_lastHandMs);
            if (quiet >= (uint32_t)g_autoPageMin * 60000UL) {
                if (input_router::autoAdvance())
                    diag::log("auto page -> %s after %u min", app_shell::name(), (unsigned)g_autoPageMin);
                pageIdx = app_shell::index();
                pageSince = nowMs;
            }
        }
    }

    display::loop();                // drive LVGL (render dirty areas + run timers)

    // Network and sensors last: they are throughput work, not interactive. handleClient()
    // in particular can spend real time on an /sdput chunk, and nothing about it should
    // sit between a knob turn and the frame that answers it.
    g_wm.process();                 // service the WiFi config portal (non-blocking)
    g_web.handleClient();           // serve the configuration web page
    orb_link::poll();               // answer Orb Studio over the USB cable (bounded, non-blocking)
    // Mid-install, lean into the port instead of the screen. Every chunk needs a round
    // trip through this loop, so at the radar's ~77 ms frame the transfer crawled at one
    // chunk per frame: 5 KB/s, against 18 KB/s with the loop free. The display is showing
    // the update overlay throughout, so the frames being skipped here are frames of a
    // screen nobody is looking at. Bounded so the knob and the watchdog still get their
    // turn even if the host stalls mid-file.
    if (orb_link::transferActive()) {
        const uint32_t until = millis() + 40;
        while (orb_link::transferActive() && (int32_t)(millis() - until) < 0) orb_link::poll();
    }

    // Themes arriving over WiFi: one file per pass, from here because the card is only
    // ever touched from this task. The update panel is up throughout, so the frames this
    // costs are frames of a screen nobody is looking at.
    if (theme_pull::active()) theme_pull::step();
    serial_wifi_join_tick();   // a join asked for over the cable; a no-op otherwise

    // scheduled reboot after a fresh WiFi config (see setSaveConfigCallback)
    if (g_rebootAtMs && (int32_t)(millis() - g_rebootAtMs) >= 0) { delay(50); ESP.restart(); }

    // deferred theme switch from /theme (set() persists to NVS and reboots by itself)
    if (g_applySlugAtMs && (int32_t)(millis() - g_applySlugAtMs) >= 0) {
        g_applySlugAtMs = 0;
        // Say so BEFORE going down. theme_select::set() holds a 700 ms delay for exactly
        // this notice ("hold the 'restarting...' notice on screen long enough to actually
        // read"), but nothing on this path ever put one up: an install over the cable
        // showed "receiving files", then the screen died mid-count with no explanation,
        // which reads as a crash rather than as the middle of an update. Both the cable
        // and the WiFi push land here, so one call covers both.
        update_ui::rebooting();
        theme_select::set(g_pendingSlug.c_str());
    }

    // mDNS (and OTA, when it is compiled in): set up once WiFi is up.
    // ArduinoOTA::setHostname() used to be what registered the .local name, because it
    // calls MDNS.begin() internally. Compiling OTA out therefore took the device's whole
    // .local name with it and broke Launch Kit's pushes, which address it by name.
    // MDNS.begin() is now called here explicitly and does not depend on OTA at all.
    static bool mdnsUp = false;
    if (!mdnsUp && WiFi.status() == WL_CONNECTED) {
        if (!MDNS.begin(ORB_MDNS_HOST)) Serial.println("[mdns] begin failed");
        MDNS.addService("http", "tcp", 80);            // advertise the config web page
#if ORB_OTA_ENABLED
        ArduinoOTA.setHostname(ORB_MDNS_HOST);
        ArduinoOTA.begin();
        Serial.println("[ota] ready: pio run -e esp32-s3-amoled-175-ota -t upload");
#endif
        mdnsUp = true;
        Serial.println("[mdns] http://" ORB_MDNS_ADDR "/");
    }
#if ORB_OTA_ENABLED
    if (mdnsUp) ArduinoOTA.handle();
#endif

    // Push a fresh ADS-B snapshot to the radar (copy under the mutex, render outside).
    //
    // The swap itself always runs: it costs a pointer exchange under a 5ms lock, nothing
    // more, and is what lets g_snap hold real data even while nobody is looking at it.
    // radar::update() is the expensive half (coastline reprojection, glyph rebuilding, the
    // LVGL compositing tonight's whole sweep-smoothness investigation was about), and it
    // has no reason to run against a screen that is not the one on the glass right now, so
    // it is gated on g_radarViewActive below. checkAudioEvents() stays unconditional on
    // purpose: an emergency squawk is worth a ping whichever screen someone is looking at.
    if (g_acDirty) {
        if (xSemaphoreTake(g_ac_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
            g_snap.swap(g_aircraft);   // O(1) handoff under the lock; render on g_snap outside it.
            g_acDirty = false;         // g_aircraft now holds the previous snapshot (overwritten next poll)
            xSemaphoreGive(g_ac_mutex);
            checkAudioEvents();                // ping new-in-range / emergency / military, any screen
            checkSpecialAircraft();            // the special-aircraft alert: banner + sound
            if (g_radarViewActive) {
                // Timed because this is the one chunk of per-poll work that lands on the
                // RENDER thread: everything else about a poll happens on core 0. If a poll
                // costs a visible stutter, this is where it is spent.
                const uint32_t upd0 = micros();
                radar::update(g_snap, g_settings); // rebuild the glyph/trail layer
                const uint32_t upd1 = micros();
                ui_on_data_updated();              // refresh card/list/stats
                const uint32_t upd2 = micros();
                // Only when it actually costs a frame. This ran on every poll while the
                // sweep stutter was being hunted, which is the right instrument but the
                // wrong volume once it is fixed: a healthy snapshot is ~25 ms and saying so
                // twice a second buries everything else on the console. 40 ms is half a
                // frame at the radar's ~13 fps, so anything printed here is a real regression.
                const uint32_t total = upd2 - upd0;
                if (total > 40000UL) {
                    Serial.printf("[perf] SLOW snapshot %u ac: update %lu us, ui %lu us, total %lu us\n",
                                  (unsigned)g_snap.size(),
                                  (unsigned long)(upd1 - upd0), (unsigned long)(upd2 - upd1),
                                  (unsigned long)total);
                }
            }
        }
    }
    // The catch-up render. A poll that landed while Flight Tracker was NOT on screen set
    // g_acDirty, which the block above deliberately ignored for the drawing half, so
    // g_snap can be sitting on real, current traffic the moment someone actually switches
    // over, with s_acs (radar_view's own render state) never told about any of it. This
    // fires exactly once, on the rising edge of g_radarViewActive, and draws from whatever
    // g_snap already holds, background-warmed data or not, so a scope that was already
    // being watched needs no catch-up (nothing to add) and a scope someone just switched
    // to shows what is actually out there instead of an empty dial waiting on the next
    // poll interval.
    {
        static bool s_wasRadarVisible = false;
        if (g_radarViewActive && !s_wasRadarVisible) {
            radar::update(g_snap, g_settings);
            ui_on_data_updated();
        }
        s_wasRadarVisible = g_radarViewActive;
    }
    if (g_weatherDirty) {
        g_weatherDirty = false;
        ui_on_data_updated();
#if FORECAST_ENABLED
        forecastview::onWeather();
#endif
    }
    // Headlines arrived on core 0; the labels are LVGL objects and may only be written
    // here. Cheap enough to do whether or not the screen is showing: it is five short
    // label writes, and doing it now means the screen is already right when someone
    // turns the knob to it rather than blank for a moment.
#if NEWS_ENABLED
    if (g_intelDirty) {
        g_intelDirty = false;
        intelview::onHeadlinesReady();
    }
#endif
    if (g_tickerDirty) {
        g_tickerDirty = false;
        tickerview::onQuotesReady();
    }
    // The curved strip is advanced from here rather than from a timer of its own, so it
    // moves on the same clock as everything else the display does and cannot drift against
    // it. tick() returns immediately unless the theme actually curves its strip.
    tickerview::tick();
    wx_relief::tick();
    if (g_wxRadarDirty) {
        g_wxRadarDirty = false;
        ui_on_data_updated();
    }
    if (g_cloudImageDirty) {
        g_cloudImageDirty = false;
        ui_on_data_updated();
    }

    // periodic: HUD clock + wifi/battery indicators
    static uint32_t lastStatus = 0;
    if (millis() - lastStatus > 5000) {
        lastStatus = millis();
        static int diagTick = 0;
        if (++diagTick >= 3) {   // every ~15s — a heap trend without flooding the ring buffer
            diagTick = 0;
            diag::log("heap %u min %u app %s", (unsigned)ESP.getFreeHeap(),
                      (unsigned)ESP.getMinFreeHeap(), app_shell::name());
            // Direct to Serial, not the diag ring buffer: this is instrumentation for the
            // 2026-08-22 memory investigation, wanted live over the cable rather than
            // competing for room in the compact RTC history. Fragmentation is the thing
            // "heap %u" above cannot show — a device can report 8 KB free and still be
            // unable to satisfy a 2 KB request if that 8 KB is forty scattered crumbs, which
            // is exactly the gap between free_bytes and largest_free_block below.
            {
                multi_heap_info_t hi;
                heap_caps_get_info(&hi, MALLOC_CAP_INTERNAL);
                // Frames since the previous [memdbg], i.e. a real fps over a known 15 s
                // window. host_fps() cannot serve this: it measures frames since ITS last
                // call and is only called by /health, so a single request always reads 0 —
                // which is exactly why this looked like a dead renderer earlier today.
                static uint32_t s_dbgFrames = 0, s_dbgMs = 0;
                const uint32_t nowFr = display_frames(), nowMsFr = millis();
                unsigned realFps = 0;
                if (s_dbgMs && nowMsFr > s_dbgMs)
                    realFps = (unsigned)((nowFr - s_dbgFrames) * 1000UL / (nowMsFr - s_dbgMs));
                s_dbgFrames = nowFr; s_dbgMs = nowMsFr;
                Serial.printf("[memdbg] internal free=%u largest=%u blocks(free/alloc)=%u/%u "
                              "stacks(adsb/audio/loop)=%u/%u/%u radar=%d fps=%u net=%s %lus\n",
                              (unsigned)hi.total_free_bytes, (unsigned)hi.largest_free_block,
                              (unsigned)hi.free_blocks, (unsigned)hi.allocated_blocks,
                              (unsigned)(g_adsbTaskHandle ? uxTaskGetStackHighWaterMark(g_adsbTaskHandle) : 0),
                              (unsigned)audio_stack_free_bytes(),
                              (unsigned)uxTaskGetStackHighWaterMark(nullptr),
                              (int)g_radarViewActive, realFps,
                              (const char *)g_netStage, (unsigned long)((millis() - g_netStageAt) / 1000UL));
                net_watch();
            }
        }
#if DEBUG_MEM
        static uint32_t lastFrames = 0;
        const uint32_t fr = display_frames();
        const unsigned fps = (fr - lastFrames) / 5;
        lastFrames = fr;
        Serial.printf("[mem] heap %u (min %u, biggest %u) | psram %u free | up %lus | aircraft %d | fps %u\n",
                      (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                      (unsigned)ESP.getFreePsram(), (unsigned long)(millis() / 1000),
                      (int)g_snap.size(), fps);
#endif
        char clk[8] = "--:--";
        struct tm ti;
        // orb_local_time, not getLocalTime(&ti, 0): that one can answer false without
        // reading the clock at all (orb_time.h). Here it made the header time blink to
        // --:-- and could hand the hourly chime a bogus hour.
        const bool haveTime = orb_local_time(&ti);
        if (haveTime) {
            snprintf(clk, sizeof(clk), "%02d:%02d", ti.tm_hour, ti.tm_min);
            char date[20];
            strftime(date, sizeof(date), "%d %b %Y", &ti);   // e.g. "08 Jun 2026"
            ui_set_date(date);
            // Top-of-hour clock chime (once per hour change; not at boot).
            static int lastChimeHour = -1;
            if (lastChimeHour < 0) lastChimeHour = ti.tm_hour;
            else if (ti.tm_hour != lastChimeHour) {
                lastChimeHour = ti.tm_hour;
                // Whatever is selected in Settings, from flash or from any theme on the
                // card. Not the worn theme's own chime: see the note on host_chime_count().
                //
                // ONLY ON THE CLOCK, which is Zion's call and a better rule than the one it
                // replaces. A chime is a clock's feature. Ringing it over the flight tracker
                // talks across the aircraft alerts that screen exists to give you, and over
                // the camera or the news it is an interruption from an app you are not in.
                //
                // It also shrinks the thing I was uneasy about. Chimes stream off the SD card,
                // and the card is only safe for one reader at a time; requiring the clock to
                // be on screen means the camera cannot be open and the map is not fetching
                // roads while a chime plays, which is most of the overlap that worried me.
                // A limitation, deliberately taken, rather than a lock hoping to be enough.
                const bool onClock = !app_shell::browsing()
                                  && app_shell::index() == app_shell::APP_CLOCK;
                if (g_soundChime && onClock && audio_present()) chime_library::playSelected();
            }
        }
        const bool wifiUp = (WiFi.status() == WL_CONNECTED);
        const int  rssi   = wifiUp ? (int)WiFi.RSSI() : -127;
        // "fresh" = we got aircraft data recently. Catches a stalled feed (weak WiFi dropping
        // polls intermittently) that never trips the consecutive-fail counter -> aircraft
        // freeze but the icon would otherwise stay white.
        const bool feedFresh = wifiUp && (millis() - g_lastFeedOkMs < 18000UL);
        ui_set_status(wifiUp, feedFresh, rssi, clk);
        // First time WiFi is seen up on a device with no location, ask the network where it
        // is. Here rather than in setup() because WiFi associates seconds after boot, and
        // once per boot rather than on a timer because a network that refuses the lookup
        // will keep refusing it and the owner can always pick a place in Settings instead.
        if (!g_locateTried && wifiUp && !g_locationSet) {
            g_locateTried = true;
            host_locate_if_unset();
        }
        // Same two facts, said in words on the scope itself. The HUD's amber bars already
        // encode this, but a colour change on a signal icon is not something anyone reads as
        // "somebody else's server is down" — which is what it almost always means.
        radar::setFeedStatus(wifiUp, (uint32_t)((millis() - g_lastFeedOkMs) / 1000UL),
                             g_locationSet);
        char net[112];
        if (WiFi.status() == WL_CONNECTED)
            // Two lines, and NO coordinates. UX-028 says what the splash must carry - the
            // firmware version, the theme's name, its author and the data credits - and the
            // config address is not on that list at all; it arrived here from the old
            // touch-only Stats screen and stayed. The centre point was diagnostic rather
            // than an address, it was the longest string on the screen, and it now lives on
            // Settings > Location where somebody checking their location will look for it.
            snprintf(net, sizeof(net), "Configure at " ORB_MDNS_ADDR "\n%s",
                     WiFi.localIP().toString().c_str());
        else if (g_wm.getConfigPortalActive())
            snprintf(net, sizeof(net), "WiFi setup:\njoin \"IronOrb Setup\"");
        else {
            // The portal is not up, so "join The Orb Setup" would send somebody looking for
            // an access point that does not exist. What is true instead: a network is
            // stored and the Orb is still trying to reach it (see the boot block).
            char ssid[33];
            host_wifi_saved_ssid(ssid, sizeof(ssid));
            if (ssid[0]) snprintf(net, sizeof(net), "Reconnecting to\n%s", ssid);
            else         snprintf(net, sizeof(net), tr("No WiFi:\nSettings > WiFi", "Kein WLAN:\nEinstellungen > WLAN"));
        }
        settingsview::setNetInfo(net);   // shown on Settings > About (was the Stats screen)
        // The centre point the scope is actually using, shown on Settings > Location. Same
        // contract as setNetInfo: safe every loop, only redraws while that page is open.
        settingsview::setHomeCoords(g_settings.homeLat, g_settings.homeLon, g_locationSet);
        const bool bpresent = battery_present();
        ui_set_battery(battery_percent(), battery_charging(), bpresent);
        g_onBattery = bpresent && !battery_charging();
        // once NTP has a real fix, persist it to the RTC (core 1 only)
        if (!g_rtcSynced && time(nullptr) > 1700000000L) {
            time_t now = time(nullptr);
            struct tm utc;
            gmtime_r(&now, &utc);
            if (rtc_write(&utc)) { g_rtcSynced = true; Serial.println("[rtc] saved NTP time"); }
        }
        // GPS used to re-centre the radar from here whenever a fix moved more than a
        // kilometre. It is gone. UX-025 gives the device two location inputs — the network
        // it joins, and a location the owner picks in Settings — and says the manual one
        // always wins; a third input that moved the centre on its own could not be
        // reconciled with that. UX-026 is blunter still: GPS is never read, on any board,
        // ever. The LC76G driver stays in the tree (src/gps.cpp) and nothing calls it.
        //
        // The live re-centre this block performed was worth keeping, and it did not go: it
        // is apply_location_live() below, which is what the boot-time lookup uses to move
        // the scope without a reboot.
    }

    // Movement wakes the screen. Read fast, because a knock is short; only while the
    // screen is up (face-down sleep is deliberate and flipping the Orb back is what ends
    // it). Motion also counts as activity while awake, so a desk that is being used does
    // not dim the Orb sitting on it.
    static uint32_t lastMotion = 0;
    if (!g_asleep && millis() - lastMotion > 50) {
        lastMotion = millis();
        if (imu_motion() > 0) {
            display::noteActivity();
            if (g_idle) {
                g_idle = false;
                applyBrightness();
                Serial.println("[imu] motion woke the screen");
            }
        }
    }

    // face-down -> screen off (IMU); flip face-up to wake
    static uint32_t lastImu = 0;
    static int fdCount = 0;
    if (millis() - lastImu > 400) {
        lastImu = millis();
        const int fd = imu_facedown();              // 1 down, 0 not, -1 read error
        if (fd > 0)       { if (fdCount < 8) fdCount++; }
        else if (fd == 0) fdCount = 0;              // -1 (I2C hiccup): leave the counter as-is
        const bool sleep = (fdCount >= 4);   // ~1.6 s face-down
        const bool idle  = g_idleDimMs > 0 && display::inactiveMs() > g_idleDimMs;
        if (sleep != g_asleep || idle != g_idle) {
            g_asleep = sleep;
            g_idle = idle;
            applyBrightness();
        }
    }

    delay(5);
}
