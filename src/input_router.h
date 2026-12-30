#pragma once
// Shared encoder routing: turns one poll's worth of knob input (a signed detent
// delta + a push flag) into app-shell actions. This is the SINGLE source of truth
// for "what the knob does", used identically by the device (main.cpp, real KY-040)
// and the desktop simulator (sim_main.cpp, virtual knob). Keeping it in one place
// is what makes "it behaved right in the sim" mean "it behaves right on the Orb".
//
// Deliberately depends only on app_shell (portable LVGL), so it compiles for both
// the Arduino and the native PlatformIO environments. Screen-wake and diagnostic
// logging stay in the device loop around this call, since they're hardware-only.
namespace input_router {
    // delta: net detents since last poll (>0 = turned right/CW, <0 = left/CCW).
    // pressed: true if the knob was pushed since last poll.
    void dispatch(int delta, bool pressed);
    // Every loop pass. Handles reversals even when their net detent delta is zero.
    void tick();
    // A sideways swipe on the glass: +1 = next app, -1 = previous. Here rather than at the
    // touch driver so it passes the same modal checks a knob turn does.
    bool swipeFree();             // a swipe would change the page: no notice, menu, wind or Settings in the way
    void swipe(int dir);
    // A pull down on the glass: the app menu, exactly as the rock opens it.
    void swipeMenu();
    // A tap on the glass at screen (x, y). The Flight Tracker selects the aircraft under it;
    // elsewhere it only counts as activity.
    void tap(int x, int y);
    bool ringAt(int x, int y);    // the page on the glass has a ring there that a finger can follow
    void hold();                  // a finger resting on the glass: the quick menu
    // The Auto page interval ran out: step to the next browsable app, unless something on
    // screen is mid-use. Returns whether it moved.
    bool autoAdvance();
}
