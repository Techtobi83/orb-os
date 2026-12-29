#pragma once
// Light in time with the music on the Radio page (3.0): rays along the inside of the volume ring
// that follow the spectrum of what is playing, a glow at the glass edge for its loudness, and a
// wave from the button on a strong beat. While the station is being reached a light circles.
//
// It listens to a copy of the decoded sound (radio::tap) and never touches the sound itself. It
// draws like radar_fx: LVGL paints the page into display::frame(), the light is added on the
// way to the glass. Loop task only, core 1; the decoder has core 0 to itself.
namespace radio_fx {
void tick();          // once per loop(), after LVGL
}
