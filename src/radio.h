#pragma once
// Internet radio: up to three MP3 streams, set on theorb.local/radio, played through the
// speaker from the Radio app. See radio.cpp for how the stream gets from the network to I2S.
//
// While a stream plays the network task fetches nothing else (main.cpp asks busy()): an HTTPS
// stream keeps a TLS session open for as long as it plays, and the internal RAM it needs is
// the same RAM every other fetch needs. The Radio app stops the stream when it is left, so
// "something else is paused" never outlasts the page that explains why.
#include <stdint.h>
#include <stddef.h>

namespace radio {
    constexpr int MAX_STATIONS = 3;

    void begin();                          // after audio_begin(): settings + the two tasks

    const char *name(int i);               // "" when the slot is empty
    const char *url(int i);
    bool setStation(int i, const char *name, const char *url);   // persists; false if invalid
    int  stationCount();                   // slots with a URL

    int  selected();                       // 0..MAX_STATIONS-1, always a slot with a URL if any
    void select(int i);                    // while playing: switches the stream
    void step(int dir);                    // to the next slot with a URL

    void play();
    void stop();
    bool playing();                        // asked to play: connecting, buffering or sounding
    bool busy();                           // the same, for the network task

    bool sounding();                       // music is coming out right now, not merely asked for
    // The last n samples of what plays: mono, about 11 kHz, before the volume. For the light on
    // the Radio page; a copy, so nothing done with it can reach the sound. false = nothing yet.
    bool tap(int16_t *out, int n);

    int  volume();                         // 0..100
    void setVolume(int pct);               // persisted a few seconds after the last change

    const char *status();                  // a short line for the screen, in the Orb's language
    const char *title();                   // what the station says is on (ICY), or ""
    uint32_t    changes();                 // bumps when status/title change: redraw cue

    void tick();                           // loop(): persists the volume when it settles
    // The network task calls this instead of its fetches while busy(): one go at the station,
    // returning when it ends, fails or is stopped. `alive` is called about once a second, for
    // the network task's stuck-stage watchdog.
    void serviceNet(void (*alive)());
}
