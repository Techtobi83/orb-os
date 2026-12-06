#include "earth_images.h"
#include <string.h>
// Written by tools/embed_bytes.py from assets/earth/ (NASA Blue Marble and Black Marble, public
// domain, prepared by tools/gen_earth_textures.py). Regenerate, do not edit.
#include "earth_day_jpg.h"
#include "earth_night_jpg.h"

namespace earth_images {
const uint8_t *builtin(const char *path, size_t &len) {
    if (!path) return nullptr;
    if (!strcmp(path, "/earth/day.jpg"))   { len = EARTH_DAY_JPG_LEN;   return EARTH_DAY_JPG; }
    if (!strcmp(path, "/earth/night.jpg")) { len = EARTH_NIGHT_JPG_LEN; return EARTH_NIGHT_JPG; }
    return nullptr;
}
}
