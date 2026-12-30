#pragma once
#include <lvgl.h>

// "3D-Drucker" / "3D printer" (3.2.0): the running print of a Bambu Lab printer. The strand round
// the glass is the progress, in Bambu Lab's green; inside, the time left, the
// spools of the AMS with the one in use turning, temperatures, fans and layer.
//
// The swipe and Auto page pass it by unless the printer prints (app_shell::setAbsent); opened
// from the menu it then says how things stand. drucker.cpp talks
// to the printer, drucker_draw.h paints spools and strand; set up at http://theorb.local/drucker.
namespace druckerview {
void init();
lv_obj_t *screen();
void onEnter();
void onExit();
bool present();                                              // is there something to show? The loop asks
}
