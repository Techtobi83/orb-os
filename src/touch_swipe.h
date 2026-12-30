#pragma once
// Swipes on the touch glass, reduced to one result per stroke: sideways changes app, a pull
// down from the upper half opens the app menu. Device only: the
// CST9217 is polled over the shared I2C bus from loop(), the same task every other I2C user
// runs on. What a swipe then DOES is input_router::swipe(), beside what the knob does, so
// both inputs obey the same modal rules.
#include <stdint.h>

namespace touch_swipe {
    enum Result {
        NONE,        // nothing new this poll
        TOUCH,       // a finger just went down (wakes the screen, does nothing else)
        NEXT,        // finger moved right to left: the next app, as a phone would
        PREV,        // finger moved left to right: the previous app
        MENU,        // finger pulled down from the upper half: the app menu, as the rock opens it
        TAP,         // a short touch that barely moved: where, from lastTap()
        HOLD,        // a finger resting where it landed, still down (page_slide says so, not poll)
        RING,        // a finger following the page's own ring, still down (likewise)
    };
    void   begin();                 // after imu_begin(), which brings the I2C bus up
    Result poll(uint32_t nowMs);    // every loop pass; reads the chip every TOUCH_POLL_MS
    bool   finger(int &x0, int &y0, int &x, int &y);   // where it landed and is now; false = lifted
    void   lastTap(int &x, int &y);
    void   play(int x0, int y0, int x1, int y1, uint32_t ms, int times = 1, uint32_t gap = 0);   // ?orb touch: a finger that is not there   // screen position of the last TAP
}
