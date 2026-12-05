#pragma once
// The podcast notice: a picture and a line on the glass when a chosen podcast has a new
// episode, which stays until somebody presses the knob or taps OK.
//
// THE FEED IS NEVER READ WHOLE. A long-running podcast's RSS carries every episode it ever
// made with its show notes: Apfelfunk's is 2 MB for 500 episodes, and the newest one is
// complete after the first 7 KB. The request goes out as HTTP/1.0, so no server can answer
// in chunks, and the read stops at the first </item>. What the Orb holds is never more than
// a few tens of KB of PSRAM, however big the feed grows.
//
// THE PICTURE IS FETCHED ONCE. The podcast's own artwork (an episode picture is used when an
// episode has one) is downloaded when the feed is set or its artwork changes, decoded and
// scaled down on the network task, and kept on the SD card as raw pixels (/podcast/cover.bin,
// about 80 KB). The popup reads it from the card when it goes up and gives the memory back
// when it comes down. A picture the decoder cannot read (progressive JPEG, PNG, very large)
// goes through the same image proxy the flight photos use.
//
// ONCE PER EPISODE. The episode last acknowledged is remembered in NVS, so the notice comes
// back after a restart until it has been answered, and not again afterwards. The very first
// read after a feed is set only takes note of the newest episode: setting a feed is not news.
//
// Threads: fetchWanted()/fetch() run on the network task (core 0) and never touch the SD
// card or LVGL. Everything else runs on core 1 (setup, loop, the web server).
#include <stddef.h>
#include <stdint.h>

namespace podcast {
    // core 1, once at boot after the SD card is mounted
    void begin();

    // The feed's address, as set on http://theorb.local/podcast. Empty switches the notice off.
    void setFeed(const char *url);
    void feed(char *out, size_t n);

    // Settings > Podcast notice > Notice ON/OFF, on the Orb. Off reads nothing and shows
    // nothing, and keeps the feed and what was last seen, so on again carries on from there.
    bool enabled();
    void setEnabled(bool on);

    // What the web page and Settings show.
    struct Status {
        char     show[64];       // the podcast's name, once a read has succeeded
        char     title[120];     // newest episode
        uint32_t when;           // its publication time (UTC epoch), 0 if unknown
        char     dur[12];        // "1:51 h", "52 min", or empty
        bool     haveEpisode;    // a read has succeeded since boot (or one is remembered)
        bool     pending;        // a notice is waiting to be answered
        bool     lastOk;         // the last read worked
        uint32_t lastCheckS;     // seconds since the last read, UINT32_MAX if none yet
        bool     haveCover;      // the picture is on the card
        bool     enabled;        // Settings > Podcast notice is ON
    };
    void status(Status &s);

    // The web page's test button: put the newest episode up again as if it were new.
    void showAgain();

    // network task (core 0)
    bool fetchWanted();
    void fetch();

    // core 1, every pass of loop(). Stores a picture the network task handed over, and puts
    // the notice up when one is waiting and nothing else is on the glass. Returns true on the
    // pass it went up, so the caller can wake the screen.
    bool tick();

    // The notice (core 1). The input router answers it like the other notices.
    bool showing();
    void dismiss();
}
