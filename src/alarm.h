#pragma once
// The alarm clock (2.46.0): once a day at a time set to the quarter hour, a notice goes up over
// whatever is on the glass, in the style of the podcast notice, and an alarm signal sounds for
// 60 seconds or until somebody answers it. Only OK answers it: a press of the knob, a tap, or a
// swipe, all of which the input router hands here first. There is no snooze; the owner asked
// for a plain alarm.
//
// THE ALARM IS THE ONE SOUND THAT IGNORES MUTE AND NIGHT MODE. Night mode silences every
// automatic sound, and its default hours (22 to 07) cover most alarm times, so an alarm that
// obeyed it would ring silently. The exception is made in one place, audio_alarm(), not by a
// caller remembering to switch night mode off.
//
// Daily, at most once a day: the day it last rang is kept in RAM, so setting a later time the
// same morning lets it ring again. It rings in the set minute only, and only once the clock is
// really set (NTP or the RTC); an Orb that was off at the time does not ring late.
//
// Threads: everything here runs on core 1 (setup, loop, the web server, Settings).
#include <stdbool.h>

namespace alarm_clock {
    void begin();                      // core 1, once at boot: reads NVS

    bool enabled();
    void setEnabled(bool on);          // saved at once
    int  minutes();                    // minutes after midnight, a multiple of 15 (0..1425)
    void setMinutes(int m);            // rounded to the quarter hour, wrapped into the day; saved at once
    void step(int quarters);           // Settings: one knob detent is one quarter hour, wrapping

    // Loop: true when the alarm has just gone up (the caller wakes the screen).
    bool tick();
    bool showing();
    void dismiss();                    // OK: the notice comes down and the signal stops

    void test();                       // the web page's button: ring now, as at the set time
}
