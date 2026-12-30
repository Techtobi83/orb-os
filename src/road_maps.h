#pragma once
// The road map comes to the Orb by itself (3.4.0). Until then roads_sd.cpp drew what somebody had
// put on the card, and on nearly every Orb nobody had.
//
// The world's main roads lie on the install page in packets of 10 x 10 degrees
// (tools/gen_world_roads.py). When the card has none for this location yet, the network task
// fetches the packets around it, one to six and some 50 KB each, and the UI thread, which owns the
// card, writes the 1-degree tiles out of them to /roads, one file a pass. /roads/source says for
// which place that has been done, so afterwards nothing is asked again until the Orb moves.
namespace road_maps {
void begin(double lat, double lon, bool located);   // UI, once the card and the location are known
bool busy();            // still on the way for an earlier place
bool tick();            // UI, every loop; true = the roads are there now, draw the maps anew
bool fetchWanted();     // network task
void fetch();
}
