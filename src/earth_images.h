// The Earth and Satellites apps' two pictures, built into the firmware (2.40.1).
//
// They used to exist only on the SD card (/earth/day.jpg, /earth/night.jpg, from the release's
// earth-images.zip), so an Orb flashed from GitHub showed "Earth pictures missing" until somebody
// took the card out and copied them over. They are 78 KB together, so they now ship inside the
// firmware. A copy on the card still wins: that is how a different picture is used.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace earth_images {
// The built-in bytes for "/earth/day.jpg" or "/earth/night.jpg", else nullptr.
const uint8_t *builtin(const char *path, size_t &len);
}
