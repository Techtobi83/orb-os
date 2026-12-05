#pragma once
// "Is there a newer firmware?" The Orb asks GitHub for this repository's latest release once
// a day, and at once when somebody chooses Settings > Check for update or presses the button
// on the web page. It only TELLS: installing is done in a browser on a PC, over USB, at
// ORB_UPDATE_PAGE (an ESP Web Tools page on GitHub Pages, see tools/publish-pages.py).
//
// Why not over the air: this Orb has one app slot, not two. The second slot was handed to
// the pre-baked theme art on 2026-08-16 (partitions_16MB_themeart.csv), and the firmware
// fills nearly all of the one that is left.
//
// Threads: fetchWanted()/fetch() on the network task (core 0); everything else on core 1.
// The shared state is guarded by a spinlock; nothing here touches LVGL or the SD card.
#include <stddef.h>
#include <stdint.h>

namespace update_check {
    struct Status {
        char     latest[16];     // "2.38.0", empty until a check has succeeded
        bool     newer;          // latest is newer than FW_VERSION
        bool     checking;       // a check is asked for or running
        bool     lastOk;         // the last check worked
        uint32_t lastCheckS;     // seconds since the last check, UINT32_MAX if none yet
    };
    void status(Status &s);
    void checkNow();             // core 1: ask for a check on the network task's next pass

    // network task (core 0)
    bool fetchWanted();
    void fetch();

    // "2.37.2" vs "2.38.0": <0, 0, >0. A leading 'v' is ignored, missing parts count as 0.
    int compare(const char *a, const char *b);
}
