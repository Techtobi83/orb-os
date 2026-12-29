#pragma once
// M0 bring-up: CO5300 AMOLED (Arduino_GFX over QSPI) + LVGL.
// Owns the panel + LVGL display driver so main.cpp stays glue-only.
// Touch (CST9217 indev) and the radar UI come in later milestones.
#include <stdint.h>
#include <lvgl.h>   // orb_screen_covered() below is inline and uses it

namespace display {

// Init the panel and LVGL (draw buffers in PSRAM) and show the M0 hello screen.
// Returns false if the panel failed to initialize.
bool begin();

// Pump LVGL: render dirty areas + run LVGL timers. Call every loop() iteration.
void loop();

// 0..255 panel brightness (CO5300 command 0x51).
// Stamp an input so the next COMPLETED frame reports how long it took to reach the glass.
//
// The detent handler was measured at 1 ms and the menu still felt slow, which means the
// gap is not the handler, it is everything between the handler and the pixels: LVGL's
// refresh tick, and whatever else is still drawing on that frame. Timing the handler
// answered the wrong question. This answers the one that was asked.
void markInput(uint32_t ms);
// For the next `ms`, log every finished frame: its time since the input and how much of the
// screen it repainted. Driven by "?orb swipe", to see what a swipe actually puts on the glass.
void traceFrames(uint32_t ms);

void setBrightness(uint8_t v);

// ms since the last touch (LVGL inactivity timer) — for idle auto-dim.
uint32_t inactiveMs();

// Count as user activity (resets the inactivity timer) — call on knob use so the
// screen doesn't auto-dim while turning/pressing the encoder.
void noteActivity();

// Rotate the whole UI clockwise by an arbitrary number of degrees (normalized to
// 0..359), e.g. to compensate for any enclosure/mounting angle. Cardinal rotations
// keep their optimized flush paths; other angles use a PSRAM framebuffer. Touch input
// is transformed back into the same logical coordinate space.
void setRotation(uint16_t degrees);
uint16_t rotation();

// ---- the direct path to the glass (radar_fx, the page slide) ----
// The page as LVGL last drew it, 466x466 RGB565. Kept current at rotation 0 only.
uint16_t *frame();
// While on, LVGL draws into frame() and marks bands dirty, and nothing reaches the panel.
void absorb(bool on);
constexpr int BAND_ROWS = 16;
bool takeDirty(int band, int16_t *x1, int16_t *x2);   // and clears it
// Two buffers taking turns: fill one while the other is on its way to the panel. x and w
// must be even, pixels byte-swapped. Loop task only, never from inside an LVGL draw.
uint16_t *bandBuffer();
void bandPush(int x, int y, int w, int h);
void bandEnd();
void pushFrame();                                     // all of frame(), as it is
// Another pair of band buffers, for drawing from a second task while LVGL needs its own.
// nullptr = back to the usual ones. Only one task may push at a time.
void bandBuffers(uint16_t *a, uint16_t *b);
// One more picture's worth of PSRAM (434 KB), taken once at the start and never given back.
// The radar beam keeps its table in it, the page slide the incoming page; never both at once
// (radar_fx::freeze() lets go of it). Taking it afresh each time broke the memory into pieces
// too small for the weather radar's own buffers.
uint16_t *scratch();
bool direct();                 // drawing straight to the panel is possible now
// A box of a full-screen picture straight to the glass, and into frame() so the two agree.
// x1,y1 even and x2,y2 odd. False = not possible now (turned, or somebody else has the panel).
bool pushBox(const uint16_t *pic, int x1, int y1, int x2, int y2);
// The same memory as four slots of half a band, for computing on both cores at once.
uint16_t *slot(int i);
void slotPush(uint16_t *buf, int x, int y, int w, int h);

} // namespace display

uint32_t display_frames();   // total rendered frames (for FPS measurement)
uint32_t display_lvgl_us();  // cumulative microseconds inside lv_timer_handler()
uint32_t display_flush_us(); // cumulative microseconds pushing pixels to the panel
uint32_t display_flushed_px(); // cumulative pixels flushed (how much screen is repainted)

// Silence the per-event console chatter, for a screen where the chatter is a cost rather
// than a diagnostic.
//
// Serial is not free on this chip. HWCDC::write pushes into a ring buffer with a 100 ms
// timeout, and a FULL buffer blocks the caller for up to that long — so with a monitor
// attached, printing is a real part of the frame. The Orb writes two lines per detent, one
// from the knob and one from the flush, and a brisk wind is five or six detents a second.
// The winding investigation was therefore measuring itself: attach a recorder to find out
// why winding is slow, and the recorder is part of the answer.
//
// Lives here rather than in knob.h or wind_notice.h because it has two readers in different
// layers and one writer, and a flag with two copies is a flag that will disagree with
// itself. Set it in ONE place (loop(), on the wind screen appearing) and both honour it.
void orb_log_set_quiet(bool quiet);
bool orb_log_quiet();

// Is the active screen covered by something drawn over it?
//
// True while a full-screen panel on the top layer has hidden the screen beneath, which is
// how the wind screen works. LVGL keeps running every timer regardless, and drops the
// invalidations those timers produce for sitting on a hidden object, so a view that redraws
// on a tick does the whole job and throws it away. On the Steam Punk clock that is 655 ms
// of canvas work, once a second, for nothing: the single largest cost on the wind screen and
// the freeze Zion could feel.
//
// A per-tick REDRAW should check this. State that must keep advancing should not.
//
// Inline, and deliberately: it is two LVGL calls with no state and no hardware in it, and
// its one caller (clock_view) is compiled for the simulator as well, where display.cpp is
// not. A device-only definition would link on the Orb and fail on the desktop for a function
// that has nothing device-specific in it at all.
static inline bool orb_screen_covered() {
    lv_obj_t *scr = lv_scr_act();
    return scr && lv_obj_has_flag(scr, LV_OBJ_FLAG_HIDDEN);
}
