#pragma once
#include "config.h"   // APPS_LAUNCH_ONE — which apps this build carries
#include <lvgl.h>
// The app shell: the "channel changer". Holds an ordered list of full-screen
// apps (each is one LVGL screen) and flips between them when the knob turns.
// Turn right -> next app, turn left -> previous app; the list wraps around.
// Per-app knob handlers. onPress = a push; onTurn = a detent while the app has
// "captured" the knob (used by menus that scroll with the knob instead of switching
// apps). An app that captures the knob keeps it until it calls next()/prev() itself.
// onExit fires right before the shell switches away to a different app — the
// counterpart to onEnter — so an app can drop memory it only needs while shown
// (e.g. a custom clock face's decoded PSRAM sprites) and reclaim it for whichever
// app is coming to the front.
typedef void (*app_action_t)();
typedef void (*app_turn_t)(int delta);

namespace app_shell {
    // The menu's running order, written down once.
    //
    // These used to be numbers typed at each call site, and the numbers then dictated the
    // menu: the Intel screen had to be registered AFTER Settings, leaving Settings stranded
    // mid-list, because moving it would have turned selectApp(4) into the wrong screen on a
    // factory-reset boot. The running order of a menu should be a design decision, not a
    // consequence of which integers somebody already wrote down.
    //
    // Registration in main.cpp and sim_main.cpp follows this order, and every jump names a
    // slot. To move an app in the menu, move it here and move its add() call to match.
    // Settings stays last: it is the drawer everything else is not.
    //
    // APP_TICKER was missing from here for six weeks, and this is the second time this list
    // has gone out of step with the registration order. The Stock Ticker was added as a
    // seventh app in 1.58.0 and registered between News and Settings, but nobody added it
    // to this enum — so APP_SETTINGS stayed 5, which by then was the Ticker. Every
    // selectApp(APP_SETTINGS) in the tree quietly went to the wrong screen, including the
    // one at main.cpp's boot that is supposed to open WiFi setup on a device with no
    // network. The result was an Orb that came up after a factory reset showing the
    // Ticker's background plate with no quotes on it, no WiFi prompt anywhere, and a knob
    // captured by a screen nobody could see. Its owner concluded his own product was
    // frozen. See CUT-03 / UX-022.
    //
    // The comment above already warned that moving an app "would have turned selectApp(4)
    // into the wrong screen on a factory-reset boot", and sim_main.cpp records the same
    // fault happening once before with APP_INTEL. Two warnings in prose, two occurrences.
    // So this is now checked at boot rather than trusted: see app_shell::verifySlots().
    // APPS_LAUNCH_ONE (config.h) takes Weather, Surveillance and the Ticker off the
    // roster for launch one. The slots go with them rather than being left as holes:
    // a slot naming an app nobody registers is the fault verifySlots() exists to catch,
    // and leaving three of them deliberately would make the check cry wolf for ever.
    // Weather has its own switch (WEATHER_ENABLED) and comes back on its own.
    enum Slot {
        APP_CLOCK = 0,
        APP_FLIGHT,
#if WEATHER_ENABLED
        APP_WEATHER,
#endif
#if FORECAST_ENABLED
        APP_FORECAST,    // "Vorhersage" (config.h)
#endif
#if GLOBE_ENABLED
        APP_GLOBE,       // "Erde" (config.h, globe_view.cpp)
#endif
#if SAT_ENABLED
        APP_SATS,        // "Satelliten" (config.h, sat_view.cpp)
#endif
#if MESH_ENABLED
        APP_MESH,        // "MeshCore" (config.h, mesh_view.cpp)
#endif
#if !APPS_LAUNCH_ONE
        APP_SURVEILLANCE,
#endif
#if NEWS_ENABLED
        APP_INTEL,       // News (config.h)
#endif
#if !APPS_LAUNCH_ONE
        APP_TICKER,
#endif
#if LIVECAM_ENABLED
        APP_LIVECAM,     // only when src/secrets.h names a camera (config.h)
#endif
        APP_RADIO,       // internet radio (2.47.0, radio_view.cpp)
        APP_STROM,       // Germany's power grid (2.48.0, strom_view.cpp), shown as "Stromnetz"
        APP_PREIS,       // today's household power price where the Orb stands (2.48.0, preis_view.cpp)
        APP_AKTIEN,      // up to four shares, funds or indices (3.1.0, aktien_view.cpp)
        APP_DRUCKER,     // the 3D printer, only while it prints (3.2.0, drucker_view.cpp)
        // The alarm clock's page (2.46.0), beside Settings in the menu at the owner's wish. It
        // is a drawer like Settings, not an app to browse: the swipe and Auto page pass it by,
        // it is never the start app and it has no on/off switch. It shares Settings' screen.
        APP_ALARM,
        // Info (2.46.0): firmware, IP address, WiFi and theme at a glance. A drawer like the two
        // around it, on Settings' screen.
        APP_INFO,
        APP_SETTINGS,
        APP_COUNT,
    };

    // `hidden` apps stay registered (so app indices and selectApp(n) never shift)
    // but are skipped when the knob cycles the menu — a Launch Kit theme flash uses
    // this to ship only the apps that theme includes, without renumbering the rest.
    void add(lv_obj_t *screen, const char *name,
             app_action_t onPress = nullptr, app_turn_t onTurn = nullptr, bool capture = false,
             app_action_t onEnter = nullptr, app_action_t onExit = nullptr, bool hidden = false);
    void add_active(const char *name,
                    app_action_t onPress = nullptr, app_turn_t onTurn = nullptr, bool capture = false,
                    app_action_t onEnter = nullptr, app_action_t onExit = nullptr, bool hidden = false);
    void begin();                                  // show the first app (no animation)

    // Check that the Slot enum above still describes the roster that actually registered,
    // and shout if it does not. Call once after the last add(), before anything jumps to a
    // slot. Returns true when the two agree.
    //
    // This exists because the enum has drifted from the registration order twice, both
    // times silently, and both times the prose comment that warned about it was already
    // there. A wrong slot number does not crash and does not log: it just quietly shows the
    // wrong screen, which is indistinguishable from a broken device to the person holding
    // it. `settingsScreen` is checked by POINTER rather than by name, because a theme may
    // relabel Settings to anything it likes and the label is therefore worthless as proof.
    bool verifySlots(lv_obj_t *settingsScreen);

    void next();          // advance to the next app (knob right), slides left
    void prev();          // go to the previous app (knob left), slides right
    // Like next()/prev(), but only among the apps a person browses: Settings is skipped, as
    // are hidden apps. Settings is reached from the knob's menu only; the swipe and the
    // automatic advance both step with this, so neither can land there.
    void stepBrowsable(int dir);
    // Is the current app one of the drawers: Settings, the Alarm page or Info? They hold the
    // knob for their lists and are reached from the menu only, so everything that leaves
    // Settings alone (the swipe, Auto page, a podcast notice going up) leaves them alone too.
    bool onSettings();
    int  neighbour(int dir, int from = -1);  // where stepBrowsable(dir) would go, -1 = nowhere
    void open(int idx);       // go there without any transition (page_slide has already shown one)
    bool isDrawer(int idx);   // the same question about any slot
    // Knob pushed: run the current app's press handler. Returns whether there WAS one,
    // so the caller can tell a press that did something from a press that vanished. The
    // clock registers none, which is the dead end knob_help exists to answer.
    bool pressCurrent();
    void selectApp(int idx);  // jump straight to an app by index, no slide (e.g. forced setup at boot)

    // App-switcher overlay: turning shows a big app-name label over a live preview;
    // the first turn opens the switcher on the current app, further turns cycle apps,
    // and a push commits (hides the overlay) into the shown app.
    void browseTurn(int delta);
    void browsePress();
    bool browsing();       // is the switcher overlay currently up?
    void openSwitcher();   // reopen the switcher on the current app (e.g. from a menu's Back)
    // The same, with a longer first wait before it settles on the app shown: for a menu opened
    // from the glass, where the hand still has to travel to the knob. The first turn brings
    // the ordinary settle back.
    void openSwitcher(uint32_t firstWaitMs);

    bool captured();               // does the current app own the knob (menu mode)?
    void setCaptured(bool on);     // an app grabs (true) / releases (false) the knob at runtime
    void turnCurrent(int delta);   // deliver a detent to the captured app

    int         count();
    int         index();
    const char *name();
    // By index, for anything enumerating the shell from outside it (orb_link's `apps`).
    // Returns "" for an index that does not exist, so a caller cannot walk off the end.
    const char *nameAt(int idx);
    bool        hiddenAt(int idx);
    // Hide or show an app while running (Settings > Livestream > Show app). It stays
    // registered, so no index moves; the menu, the swipe and Auto page simply pass it by.
    void        setHidden(int idx, bool hidden);
    // The owner's switch, Settings > Apps and theorb.local (2.45.0). Separate from
    // setHidden(), which is the theme's say: an app is skipped when either is set, and
    // switching it back on cannot show an app the theme leaves out. Switching off the app
    // on screen moves to home() at once.
    void        setOff(int idx, bool off);
    bool        offAt(int idx);
    // The app's own say (3.2.0): nothing to show right now, so the swipe and Auto page
    // pass it by until there is, and it is not the start app. The menu keeps it: somebody who
    // picks it there wants to know, and the page says how things stand.
    void        setAbsent(int idx, bool absent);
    bool        leftOutAt(int idx);                         // the theme's say alone
    // Where the Orb starts: the first app neither hidden nor off, in menu order. The clock
    // as long as it is on; Settings only if nothing else is left.
    int         home();
}
