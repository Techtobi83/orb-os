#pragma once
// The land under the weather map, as contour lines (3.3.0).
//
// Heights come once per location from the open Terrain Tiles on AWS (Mapzen/Tilezen,
// "terrarium" PNGs), are turned into lines on the Orb and kept on the card as /relief.map (the wide view: /relief2.map),
// so every later opening reads one 108 KB file and asks nobody. Four bits a pixel: how much
// of a line lies there. At rest the lines are a faint grey under the roads (blend); the beam
// lights them up as it passes (radar_fx reads levels()).
//
// Who does what: the UI thread owns the card and the finished lines (open, close, tick); the
// network task downloads and computes (step) and lays them into a frame (blend).
#include <stdint.h>

namespace wx_relief {
constexpr uint32_t TINT = 0xDBEDFF;      // the lines' grey
void open(double lat, double lon, double rangeKm);   // UI: from the card, or ask step() for it
void close();                            // UI
void tick();                             // UI, every loop: puts a new map on the card
bool step();                             // network task: one tile a call; true = new lines are ready
void blend(uint16_t *frame);             // network task: the lines at rest, into a 466x466 RGB565 frame
void engrave(uint16_t *frame, const uint8_t *rain);  // network task: the lines again, darker, where it rains
const uint8_t *levels();                 // UI: 466x466 nibbles, low one first; nullptr = none
}
