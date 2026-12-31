#pragma once
// The short manual on the Orb itself (3.5.0): one gesture a page, each shown by a small moving
// picture. Opened from the quick menu's "Help", which also hands it the glass and the knob
// (quick_menu.cpp). Pages about apps that are switched off are left out.
#include <lvgl.h>

namespace quick_help {
void open(lv_color_t accent, const char *url);   // url: this Orb's web page for the QR code, "" without WiFi
void close();
bool showing();
void turn(int delta);              // a detent is a page
void down(int x, int y);
void move(int x, int y);           // the page hangs on the finger
bool up();                         // true = "Done" was tapped
void tick();                       // every loop: moves the pictures
}
