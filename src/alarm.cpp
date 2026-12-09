#include "alarm.h"
// See alarm.h. Device only; the simulator's stubs are in sim_main.cpp.

#include <Arduino.h>
#include <Preferences.h>
#include <lvgl.h>
#include "orb_time.h"
#include "theme_style.h"
#include "lang.h"
#include "audio.h"
#include "diag_log.h"

namespace alarm_clock {
namespace {

const char *const  NS       = "capsuleradar";      // the namespace never changes; see main.cpp
constexpr int      DAY_MIN  = 24 * 60;
constexpr uint32_t RING_MS  = 60UL * 1000UL;       // the owner's choice: one minute of signal
constexpr uint32_t BURST_MS = 2000;                // one round of the marimba figure, then a breath
constexpr uint32_t SWELL_MS = 30UL * 1000UL;       // soft at first, full volume after half a minute

bool     s_on      = false;
int      s_min     = 7 * 60;                       // 07:00 until somebody sets it
int      s_lastDay = -1;                           // tm_yday it last rang (or was set to ring past)
lv_obj_t *s_panel  = nullptr;
uint32_t s_ringFrom = 0;
uint32_t s_lastBurst = 0;
bool     s_ringing = false;

int quarter(int m) {
    m = ((m % DAY_MIN) + DAY_MIN) % DAY_MIN;
    return (m + 7) / 15 * 15 % DAY_MIN;
}

void save() {
    Preferences p; p.begin(NS, false);
    p.putBool("alOn", s_on);
    p.putUShort("alMin", (uint16_t)s_min);
    p.end();
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t col) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, col, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}

// The podcast notice's layout, with the time where its picture would be.
void raise() {
    const lv_color_t gold = lv_color_hex(theme_style::settings().pageAccent);
    s_panel = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_panel, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_panel, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_panel, 0, 0);
    lv_obj_set_style_radius(s_panel, 0, 0);
    lv_obj_set_style_pad_all(s_panel, 0, 0);
    lv_obj_clear_flag(s_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *col = lv_obj_create(s_panel);
    lv_obj_remove_style_all(col);
    lv_obj_set_size(col, 380, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(col, 6, 0);
    lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *head = label(col, tr("ALARM", "WECKER"), &font_de_16, gold);
    lv_obj_set_style_text_letter_space(head, 2, 0);

    char t[8];
    snprintf(t, sizeof(t), "%02d:%02d", s_min / 60, s_min % 60);
    label(col, t, &font_de_48, lv_color_hex(0xF2F0EA));

    lv_obj_t *gap = lv_obj_create(col);
    lv_obj_remove_style_all(gap);
    lv_obj_set_size(gap, 1, 18);

    lv_obj_t *ok = lv_obj_create(col);
    lv_obj_remove_style_all(ok);
    lv_obj_set_size(ok, 120, 44);
    lv_obj_set_style_radius(ok, 22, 0);
    lv_obj_set_style_bg_color(ok, gold, 0);
    lv_obj_set_style_bg_opa(ok, LV_OPA_COVER, 0);
    lv_obj_clear_flag(ok, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(label(ok, "OK", &font_de_20, lv_color_hex(0x1A1206)));

    lv_obj_center(col);
    lv_obj_invalidate(lv_layer_top());
}

void ring() {
    if (!s_panel) raise();
    s_ringing = true;
    s_ringFrom = s_lastBurst = millis();
    audio_alarm(0.15f);
    diag::log("alarm up %02d:%02d", s_min / 60, s_min % 60);
    Serial.printf("[alarm] ringing (%02d:%02d)\n", s_min / 60, s_min % 60);
}

}  // namespace

void begin() {
    Preferences p; p.begin(NS, true);
    s_on  = p.getBool("alOn", false);
    s_min = quarter(p.getUShort("alMin", 7 * 60));
    p.end();
    Serial.printf("[alarm] %s, %02d:%02d\n", s_on ? "on" : "off", s_min / 60, s_min % 60);
}

bool enabled() { return s_on; }
int  minutes() { return s_min; }

void setEnabled(bool on) {
    if (on == s_on) return;
    s_on = on;
    // Switched on during the set minute: that is setting an alarm, not asking for one now.
    struct tm lt;
    if (on && orb_local_time(&lt) && lt.tm_hour * 60 + lt.tm_min == s_min) s_lastDay = lt.tm_yday;
    save();
}

void setMinutes(int m) {
    m = quarter(m);
    if (m == s_min) return;
    s_min = m;
    s_lastDay = -1;            // a new time may ring today
    struct tm lt;              // ...but not the minute it is set in, which is no surprise
    if (orb_local_time(&lt) && lt.tm_hour * 60 + lt.tm_min == s_min) s_lastDay = lt.tm_yday;
    save();
}

void step(int quarters) { setMinutes(s_min + quarters * 15); }

bool tick() {
    if (s_ringing) {
        const uint32_t now = millis();
        if (now - s_ringFrom >= RING_MS) {
            s_ringing = false;     // the signal ends; the notice stays until it is answered
            Serial.println("[alarm] signal ended, notice stays");
        } else if (now - s_lastBurst >= BURST_MS) {
            s_lastBurst = now;
            const uint32_t in = now - s_ringFrom;
            audio_alarm(in >= SWELL_MS ? 1.0f : 0.15f + 0.85f * (float)in / SWELL_MS);
        }
    }
    if (!s_on || s_panel) return false;
    static uint32_t s_check = 0;
    if (millis() - s_check < 1000) return false;
    s_check = millis();
    struct tm lt;
    if (!orb_local_time(&lt)) return false;
    if (lt.tm_hour * 60 + lt.tm_min != s_min || lt.tm_yday == s_lastDay) return false;
    s_lastDay = lt.tm_yday;
    ring();
    return true;
}

bool showing() { return s_panel != nullptr; }

void dismiss() {
    if (!s_panel) return;
    s_ringing = false;
    audio_alarm_stop();
    lv_obj_del(s_panel);
    s_panel = nullptr;
    if (lv_obj_t *scr = lv_scr_act()) lv_obj_invalidate(scr);
    lv_obj_invalidate(lv_layer_top());
    diag::log("alarm answered");
    Serial.println("[alarm] answered");
}

void test() { ring(); }

}  // namespace alarm_clock
