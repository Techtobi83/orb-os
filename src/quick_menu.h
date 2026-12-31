#pragma once
// The quick menu (3.4.0): a finger resting on the glass brings up brightness, volume and night
// mode over any page. Device only, UI thread only.
//
// It owns the glass while it is up: main.cpp's loop hands it the finger (down, move, up), and
// input_router gives it the knob. Nothing is saved while a finger slides, only when it lifts.
namespace quick_menu {
void show();
void close();
bool showing();
void down(int x, int y);
void move(int x, int y);
void up();
void turn(int delta);      // the knob: the slider touched last, brightness at first; in the help, the pages
bool reading();            // the help is open (quick_help.cpp): turning back and forth is leafing, not the rock
void tick();               // every loop: closes by itself, and steps aside for alarm and notices
}
