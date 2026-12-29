#pragma once
// The Radio app's screen. Stopped: turning chooses the station, pushing plays it. Playing:
// turning sets the volume, pushing stops. Leaving the app stops the stream (radio.h says why).
#include <lvgl.h>

namespace radioview {
    void init();
    lv_obj_t *screen();
    void onEnter();
    void onExit();
    void onPress();
    void onTurn(int delta);
    bool showing();     // this page is the one on the glass
    void tick();        // loop(): redraws when the stream's status or title changed
}
