#include "quick_menu.h"
#ifdef ARDUINO
#include "alarm.h"
#include "config.h"
#include "lang.h"
#include "podcast.h"
#include "radio.h"
#include "theme_style.h"
#include "update_ui.h"
#include <Arduino.h>
#include <lvgl.h>

int  host_get_brightness();
void host_set_brightness(int v, bool save);
int  host_get_volume();
void host_set_volume(int v, bool save);
void host_sound_preview_beep();
int  host_get_night_mode();
void host_set_night_mode(int mode);
int  host_get_night_from();
int  host_get_night_to();

namespace quick_menu {
namespace {

constexpr int W = 320, H = 66, X0 = (SCREEN_W - W) / 2;     // the two sliders and the row of buttons
constexpr int Y[3] = { 122, 206, 312 };                     // their upper edges
constexpr int SLACK = 9;                                    // a finger is wider than it looks
constexpr int BRIGHT_MIN = 8, BRIGHT_MAX = 255;             // host_set_brightness()'s own limits

lv_obj_t *s_panel = nullptr, *s_fill[2], *s_text[2], *s_seg[3], *s_segText[3];
int       s_pct[2];
int       s_grab = -1, s_last = 0;                          // the slider under the finger; the one the knob turns
bool      s_outside = false, s_dirty = false;
uint32_t  s_at = 0, s_saveAt = 0;
lv_color_t s_accent;

bool radioVolume() { return radio::playing(); }

int read(int i) {
    if (i == 0) return (int)lroundf((host_get_brightness() - BRIGHT_MIN) * 100.0f / (BRIGHT_MAX - BRIGHT_MIN));
    return radioVolume() ? radio::volume() : host_get_volume();
}

void apply(int i, bool save) {
    if (i == 0) host_set_brightness(BRIGHT_MIN + (int)lroundf(s_pct[0] * (BRIGHT_MAX - BRIGHT_MIN) / 100.0f), save);
    else if (radioVolume()) radio::setVolume(s_pct[1]);      // it saves itself once it settles
    else { host_set_volume(s_pct[1], save); if (save) host_sound_preview_beep(); }
}

void paint(int i) {
    lv_obj_set_width(s_fill[i], max(H, W * s_pct[i] / 100));
    lv_label_set_text_fmt(s_text[i], "%s   %d %%", i == 0 ? tr("Brightness", "Helligkeit")
                          : radioVolume() ? tr("Radio", "Radio") : tr("Volume", "Lautst\xC3\xA4rke"), s_pct[i]);
}

void paintNight() {
    const int m = host_get_night_mode();
    for (int i = 0; i < 3; ++i) {
        const int mode = i == 0 ? 0 : i == 1 ? 1 : 2;
        lv_obj_set_style_bg_color(s_seg[i], mode == m ? lv_color_mix(s_accent, lv_color_black(), 150) : lv_color_hex(0x23262B), 0);
        lv_obj_set_style_text_color(s_segText[i], mode == m ? lv_color_white() : lv_color_hex(0xA9B0B8), 0);
    }
}

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, lv_color_t c) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_radius(o, H / 2, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *text(lv_obj_t *parent, const char *t, const lv_font_t *f, uint32_t c) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, t);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    return l;
}

void slide(int x) {
    const int p = constrain((x - X0) * 100 / W, 0, 100);
    if (p == s_pct[s_grab]) return;
    s_pct[s_grab] = p;
    paint(s_grab);
    apply(s_grab, false);
}

}   // namespace

bool showing() { return s_panel != nullptr; }

void show() {
    if (s_panel) return;
    s_accent = lv_color_hex(theme_style::settings().pageAccent);
    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_panel);
    lv_obj_set_size(s_panel, SCREEN_W, SCREEN_H);
    lv_obj_set_style_bg_color(s_panel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);       // nothing below is drawn while it is up
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 0; i < 2; ++i) {
        s_pct[i] = constrain(read(i), 0, 100);
        lv_obj_t *track = box(s_panel, X0, Y[i], W, H, lv_color_hex(0x23262B));
        lv_obj_set_style_clip_corner(track, true, 0);
        s_fill[i] = box(track, 0, 0, H, H, lv_color_mix(s_accent, lv_color_black(), 150));
        s_text[i] = text(track, "", &font_de_20, 0xFFFFFF);
        lv_obj_center(s_text[i]);
        paint(i);
    }
    lv_obj_t *head = text(s_panel, tr("Night mode", "Nachtmodus"), &font_de_16, 0xA9B0B8);
    lv_obj_align(head, LV_ALIGN_TOP_MID, 0, Y[2] - 26);
    char hours[16];
    snprintf(hours, sizeof hours, tr("%d-%d h", "%d-%d Uhr"), host_get_night_from(), host_get_night_to());
    const char *name[3] = { tr("Off", "Aus"), hours, tr("On", "An") };
    for (int i = 0; i < 3; ++i) {
        s_seg[i] = box(s_panel, X0 + i * (W + 8) / 3, Y[2], (W - 16) / 3, H - 8, lv_color_hex(0x23262B));
        lv_obj_set_style_radius(s_seg[i], (H - 8) / 2, 0);
        s_segText[i] = text(s_seg[i], name[i], &font_de_16, 0xA9B0B8);
        lv_obj_center(s_segText[i]);
    }
    paintNight();
    lv_obj_t *foot = text(s_panel, tr("Tap beside it to close", "Daneben tippen schlie\xC3\x9Ft"), &font_de_14, 0x6B737D);
    lv_obj_align(foot, LV_ALIGN_TOP_MID, 0, 392);
    s_grab = -1; s_last = 0; s_outside = s_dirty = false;
    s_at = millis();
    Serial.println("[quick] open");
}

void close() {
    if (!s_panel) return;
    if (s_dirty) { s_dirty = false; apply(s_last, true); }
    lv_obj_del(s_panel);
    s_panel = nullptr;
    // As the other panels: the page under it whole again, now and once more a moment later.
    if (lv_obj_t *scr = lv_scr_act()) lv_obj_invalidate(scr);
    lv_obj_invalidate(lv_layer_top());
    lv_timer_t *again = lv_timer_create([](lv_timer_t *) {
        if (lv_obj_t *scr = lv_scr_act()) lv_obj_invalidate(scr);
    }, 150, nullptr);
    if (again) lv_timer_set_repeat_count(again, 1);
    Serial.println("[quick] closed");
}

void down(int x, int y) {
    if (!s_panel) return;
    s_at = millis();
    s_grab = -1; s_outside = false;
    if (x >= X0 - 20 && x <= X0 + W + 20) {
        for (int i = 0; i < 2; ++i)
            if (y >= Y[i] - SLACK && y <= Y[i] + H + SLACK) {
                if (s_dirty && s_last != i) { s_dirty = false; apply(s_last, true); }
                s_grab = s_last = i;
                slide(x);
                return;
            }
        if (y >= Y[2] - SLACK && y <= Y[2] + H + SLACK) {
            const int mode = constrain((x - X0) * 3 / W, 0, 2);
            if (mode != host_get_night_mode()) { host_set_night_mode(mode); paintNight(); }
            return;
        }
    }
    s_outside = y < Y[0] - 24 || y > Y[2] + H + 8 || x < X0 - 24 || x > X0 + W + 24;   // between two rows is a miss, not "close"
}

void move(int x, int) {
    if (!s_panel) return;
    s_at = millis();
    if (s_grab >= 0) slide(x);
}

void up() {
    if (!s_panel) return;
    s_at = millis();
    if (s_grab >= 0) { apply(s_grab, true); s_grab = -1; s_dirty = false; }
    else if (s_outside) close();
}

void turn(int delta) {
    if (!s_panel || !delta) return;
    s_at = millis();
    s_pct[s_last] = constrain(s_pct[s_last] + delta * 4, 0, 100);
    paint(s_last);
    apply(s_last, false);
    s_dirty = true; s_saveAt = millis() + 700;              // one write once the knob rests
}

void tick() {
    if (!s_panel) return;
    if (s_dirty && (int32_t)(millis() - s_saveAt) >= 0) { s_dirty = false; apply(s_last, true); }
    if (millis() - s_at >= QUICK_MENU_MS || alarm_clock::showing() || podcast::showing() || update_ui::awaitingAck()) close();
}

}   // namespace quick_menu
#endif
