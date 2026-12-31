#include "quick_menu.h"
#ifdef ARDUINO
#include "alarm.h"
#include "app_shell.h"
#include "config.h"
#include "lang.h"
#include "podcast.h"
#include "quick_help.h"
#include "radio.h"
#include "theme_style.h"
#include "update_ui.h"
#include <Arduino.h>
#include <WiFi.h>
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
constexpr int Y[3] = { 78, 154, 256 };                      // their upper edges
constexpr int HELP_Y = 334, HELP_W = 150, HELP_H = 50;
constexpr int ALARM_Y = 22, ALARM_W = 156, ALARM_H = 44;       // the glass is narrow up there
constexpr int SLACK = 9;                                    // a finger is wider than it looks
constexpr int BRIGHT_MIN = 8, BRIGHT_MAX = 255;             // host_set_brightness()'s own limits

lv_obj_t *s_panel = nullptr, *s_fill[2], *s_text[2], *s_seg[3], *s_segText[3];
int       s_pct[2];
int       s_grab = -1, s_last = 0;                          // the slider under the finger; the one the knob turns
bool      s_outside = false, s_help = false, s_alarm = false, s_dirty = false;
uint32_t  s_at = 0, s_saveAt = 0;
lv_color_t s_accent;

// LVGL draws the page and then whatever lies over it, however well it covers, and draws again for
// every second hand that moves below. So the page steps aside for an empty screen meanwhile.
lv_obj_t *s_empty = nullptr, *s_page = nullptr;
void stepAside() {
    if (!s_empty) {
        s_empty = lv_obj_create(nullptr);
        lv_obj_remove_style_all(s_empty);
        lv_obj_set_style_bg_color(s_empty, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(s_empty, LV_OPA_COVER, 0);
    }
    if (lv_scr_act() == s_empty) return;
    s_page = lv_scr_act();
    lv_scr_load(s_empty);
}
// Not if another app has taken the glass meanwhile (over USB, say): then the old page may be gone.
void comeBack() {
    if (s_page && lv_scr_act() == s_empty) lv_scr_load(s_page);
    s_page = nullptr;
}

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

bool showing() { return s_panel != nullptr || quick_help::showing(); }
bool reading() { return quick_help::showing(); }

void show() {
    if (showing()) return;
    s_accent = lv_color_hex(theme_style::settings().pageAccent);
    stepAside();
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
    // The alarm, and when it rings: a tap goes to its page.
    const bool on = alarm_clock::enabled();
    lv_obj_t *alarm = box(s_panel, (SCREEN_W - ALARM_W) / 2, ALARM_Y, ALARM_W, ALARM_H, lv_color_hex(0x23262B));
    lv_obj_set_style_radius(alarm, ALARM_H / 2, 0);
    char when[24];
    if (on) snprintf(when, sizeof when, "%02d:%02d", alarm_clock::minutes() / 60, alarm_clock::minutes() % 60);
    else    snprintf(when, sizeof when, "%s", tr("Alarm off", "Wecker aus"));
    lv_obj_t *bell = text(alarm, LV_SYMBOL_BELL, &font_de_16, 0x8A929B);
    if (on) lv_obj_set_style_text_color(bell, s_accent, 0);
    lv_obj_t *time = text(alarm, when, on ? &font_de_20 : &font_de_16, on ? 0xFFFFFF : 0xA9B0B8);
    lv_obj_align(time, LV_ALIGN_CENTER, 11, 0);
    lv_obj_align_to(bell, time, LV_ALIGN_OUT_LEFT_MID, -8, 0);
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
    lv_obj_t *help = box(s_panel, (SCREEN_W - HELP_W) / 2, HELP_Y, HELP_W, HELP_H, lv_color_hex(0x23262B));
    lv_obj_set_style_radius(help, HELP_H / 2, 0);
    lv_obj_t *mark = box(help, 12, 11, 28, 28, lv_color_mix(s_accent, lv_color_black(), 150));
    lv_obj_center(text(mark, "?", &font_de_18, 0xFFFFFF));
    lv_obj_align(text(help, tr("Help", "Hilfe"), &font_de_20, 0xFFFFFF), LV_ALIGN_CENTER, 16, 0);
    lv_obj_t *foot = text(s_panel, tr("Tap beside it to close", "Daneben tippen schlie\xC3\x9Ft"), &font_de_14, 0x6B737D);
    lv_obj_align(foot, LV_ALIGN_TOP_MID, 0, 400);
    s_grab = -1; s_last = 0; s_outside = s_help = s_alarm = s_dirty = false;
    s_at = millis();
    Serial.println("[quick] open");
}

void close() {
    if (!showing()) return;
    if (s_dirty) { s_dirty = false; apply(s_last, true); }
    if (s_panel) { lv_obj_del(s_panel); s_panel = nullptr; }
    quick_help::close();
    comeBack();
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
    s_at = millis();
    if (reading()) { quick_help::down(x, y); return; }
    if (!s_panel) return;
    s_grab = -1; s_outside = s_help = s_alarm = false;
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
    s_help = y >= HELP_Y - 6 && y <= HELP_Y + HELP_H + 8 && abs(x - SCREEN_W / 2) <= HELP_W / 2 + 14;
    s_alarm = y <= ALARM_Y + ALARM_H + 3 && abs(x - SCREEN_W / 2) <= ALARM_W / 2 + 12;
    if (s_help || s_alarm) return;
    s_outside = y < Y[0] - SLACK || y > HELP_Y + HELP_H + 8 || x < X0 - 24 || x > X0 + W + 24;   // between two rows is a miss, not "close"
}

void move(int x, int y) {
    s_at = millis();
    if (reading()) { quick_help::move(x, y); return; }
    if (!s_panel) return;
    if (s_grab >= 0) slide(x);
}

// The menu makes way for the help. The page underneath stays covered throughout.
static void help() {
    if (s_dirty) { s_dirty = false; apply(s_last, true); }
    char url[40] = "";
    if (WiFi.status() == WL_CONNECTED) snprintf(url, sizeof url, "http://%s", WiFi.localIP().toString().c_str());
    quick_help::open(s_accent, url);
    lv_obj_del(s_panel);
    s_panel = nullptr;
    Serial.println("[quick] help");
}

void up() {
    s_at = millis();
    if (reading()) { if (quick_help::up()) close(); return; }
    if (!s_panel) return;
    if (s_help) { help(); return; }
    if (s_alarm) { close(); app_shell::selectApp(app_shell::APP_ALARM); return; }
    if (s_grab >= 0) { apply(s_grab, true); s_grab = -1; s_dirty = false; }
    else if (s_outside) close();
}

void turn(int delta) {
    s_at = millis();
    if (reading()) { quick_help::turn(delta); return; }
    if (!s_panel || !delta) return;
    s_pct[s_last] = constrain(s_pct[s_last] + delta * 4, 0, 100);
    paint(s_last);
    apply(s_last, false);
    s_dirty = true; s_saveAt = millis() + 700;              // one write once the knob rests
}

void tick() {
    if (!showing()) return;
    quick_help::tick();
    if (s_dirty && (int32_t)(millis() - s_saveAt) >= 0) { s_dirty = false; apply(s_last, true); }
    if (millis() - s_at >= (reading() ? QUICK_HELP_MS : QUICK_MENU_MS) || alarm_clock::showing() || podcast::showing() || update_ui::awaitingAck()) close();
}

}   // namespace quick_menu
#endif
