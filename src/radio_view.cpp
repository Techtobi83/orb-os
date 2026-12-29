#include "radio_view.h"
#include "radio.h"
#include "lang.h"
#include "plate_sprite.h"
#include "theme_style.h"
#include <stdio.h>

// The Radio app. Drawn in the theme's page palette (settings_style pageAccent / pageInk /
// pageMuted, the colours the firmware's own pages share), over the theme's radio_plate.png
// when it ships one. The volume is the ring around the edge, because the knob is a ring too.
namespace {

constexpr int SCR = 466;

lv_obj_t *s_scr, *s_plate, *s_arc, *s_head, *s_station, *s_btn, *s_sym, *s_status, *s_title, *s_hint;
lv_obj_t *s_dot[radio::MAX_STATIONS];
plate_sprite::Plate s_plateArt { "radio_plate.png", "radio_plate" };
uint32_t s_seen = 0xFFFFFFFF;
bool s_inside = false;

lv_color_t C_ACC, C_INK, C_MUTED;

void load_palette() {
    const theme_style::Settings &s = theme_style::settings();
    C_ACC = lv_color_hex(s.pageAccent); C_INK = lv_color_hex(s.pageInk); C_MUTED = lv_color_hex(s.pageMuted);
}

lv_obj_t *label(const lv_font_t *f, int y, int w) {
    lv_obj_t *l = lv_label_create(s_scr);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_align(l, LV_ALIGN_CENTER, 0, y);
    lv_label_set_text(l, "");
    return l;
}

void refresh() {
    const bool on = radio::playing();
    const int n = radio::stationCount();
    const int sel = radio::selected();

    lv_obj_set_style_arc_color(s_arc, C_MUTED, LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_arc, on ? C_ACC : C_MUTED, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(s_arc, on ? LV_OPA_COVER : LV_OPA_50, LV_PART_INDICATOR);
    lv_arc_set_value(s_arc, radio::volume());

    lv_obj_set_style_text_color(s_head, C_MUTED, 0);
    lv_obj_set_style_text_color(s_station, C_INK, 0);
    lv_obj_set_style_text_color(s_status, C_MUTED, 0);
    lv_obj_set_style_text_color(s_title, C_INK, 0);
    lv_obj_set_style_text_color(s_hint, C_MUTED, 0);
    lv_obj_set_style_border_color(s_btn, C_ACC, 0);
    lv_obj_set_style_bg_color(s_btn, C_ACC, 0);
    lv_obj_set_style_bg_opa(s_btn, on ? LV_OPA_20 : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(s_sym, C_ACC, 0);

    if (n == 0) {
        lv_label_set_text(s_station, tr("No station", "Kein Sender"));
        lv_label_set_text(s_status, tr("Add up to three on", "Bis zu drei eintragen auf"));
        lv_label_set_text(s_title, "theorb.local/radio");
        lv_label_set_text(s_hint, "");
        lv_label_set_text(s_sym, LV_SYMBOL_PLAY);
        for (int i = 0; i < radio::MAX_STATIONS; ++i) lv_obj_add_flag(s_dot[i], LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const char *nm = radio::name(sel);
    char fallback[24];
    if (!nm[0]) { snprintf(fallback, sizeof(fallback), tr("Station %d", "Sender %d"), sel + 1); nm = fallback; }
    lv_label_set_text(s_station, nm);
    lv_label_set_text(s_sym, on ? LV_SYMBOL_STOP : LV_SYMBOL_PLAY);
    lv_label_set_text(s_status, radio::status());
    lv_label_set_text(s_title, on ? radio::title() : "");
    // Says which control does what, in the words of the hardware: the knob is turned and
    // pushed, the button on the glass is tapped. "push: play" alone read as "touch Play".
    if (on) lv_label_set_text_fmt(s_hint, tr("Volume %d %%  (turn the knob)\nStop: push the knob or tap",
                                             "Lautstärke %d %%  (Knopf drehen)\nStop: Knopf drücken oder tippen"), radio::volume());
    else    lv_label_set_text(s_hint, n > 1 ? tr("Turn the knob: station\nPlay: push the knob or tap",
                                                 "Knopf drehen: Sender\nPlay: Knopf drücken oder tippen")
                                            : tr("Play: push the knob or tap", "Play: Knopf drücken oder tippen"));

    // One dot per station that has an address, the chosen one filled.
    int shown = 0;
    for (int i = 0; i < radio::MAX_STATIONS; ++i) if (radio::url(i)[0]) ++shown;
    int k = 0;
    for (int i = 0; i < radio::MAX_STATIONS; ++i) {
        lv_obj_t *d = s_dot[i];
        if (!radio::url(i)[0] || shown < 2) { lv_obj_add_flag(d, LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_clear_flag(d, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(d, LV_ALIGN_CENTER, (k - (shown - 1) / 2.0f) * 22, -62);
        lv_obj_set_style_border_color(d, C_INK, 0);
        lv_obj_set_style_bg_color(d, C_INK, 0);
        lv_obj_set_style_bg_opa(d, i == sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        ++k;
    }
}

}  // namespace

void radioview::init() {
    load_palette();
    s_scr = lv_obj_create(nullptr);
    lv_obj_remove_style_all(s_scr);
    lv_obj_set_size(s_scr, SCR, SCR);
    lv_obj_set_style_bg_color(s_scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);

    s_plate = lv_img_create(s_scr);
    lv_obj_add_flag(s_plate, LV_OBJ_FLAG_HIDDEN);

    // The volume ring: 270 degrees, open at the bottom.
    s_arc = lv_arc_create(s_scr);
    lv_obj_set_size(s_arc, SCR - 24, SCR - 24);
    lv_obj_center(s_arc);
    lv_arc_set_rotation(s_arc, 135);
    lv_arc_set_bg_angles(s_arc, 0, 270);
    lv_arc_set_range(s_arc, 0, 100);
    lv_obj_remove_style(s_arc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_width(s_arc, 8, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arc, 8, LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(s_arc, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(s_arc, true, LV_PART_INDICATOR);

    s_head    = label(&font_de_18, -150, 200);
    lv_label_set_text(s_head, "RADIO");
    lv_obj_set_style_text_letter_space(s_head, 4, 0);
    s_station = label(&font_de_32, -104, 340);
    for (int i = 0; i < radio::MAX_STATIONS; ++i) {
        lv_obj_t *d = lv_obj_create(s_scr);
        lv_obj_remove_style_all(d);
        lv_obj_set_size(d, 10, 10);
        lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(d, 2, 0);
        lv_obj_add_flag(d, LV_OBJ_FLAG_HIDDEN);
        s_dot[i] = d;
    }

    s_btn = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_btn);
    lv_obj_set_size(s_btn, 112, 112);
    lv_obj_set_style_radius(s_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_btn, 3, 0);
    lv_obj_align(s_btn, LV_ALIGN_CENTER, 0, 14);   // input_router::tap() hit-tests this spot
    lv_obj_clear_flag(s_btn, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    s_sym = lv_label_create(s_btn);
    lv_obj_set_style_text_font(s_sym, &lv_font_montserrat_48, 0);
    lv_obj_center(s_sym);

    s_status = label(&font_de_18, 96, 320);
    s_title  = label(&font_de_20, 124, 330);
    lv_label_set_long_mode(s_title, LV_LABEL_LONG_SCROLL_CIRCULAR);
    s_hint   = label(&font_de_16, 166, 300);
    lv_label_set_long_mode(s_hint, LV_LABEL_LONG_WRAP);   // two lines: what turning and pushing do
    refresh();
}

lv_obj_t *radioview::screen() { return s_scr; }

void radioview::onEnter() {
    s_inside = true;
    load_palette();
    if (const lv_img_dsc_t *p = plate_sprite::get(s_plateArt)) {
        lv_img_set_src(s_plate, p);
        lv_obj_set_pos(s_plate, 0, 0);
        lv_obj_clear_flag(s_plate, LV_OBJ_FLAG_HIDDEN);
    }
    s_seen = 0xFFFFFFFF;
    refresh();
}

void radioview::onExit() {
    s_inside = false;
    radio::stop();   // see radio.h: nothing stays paused behind a page nobody is on
    lv_obj_add_flag(s_plate, LV_OBJ_FLAG_HIDDEN);
    lv_img_set_src(s_plate, nullptr);
    plate_sprite::release(s_plateArt);
}

bool radioview::showing() { return s_inside && lv_scr_act() == s_scr; }

void radioview::onPress() {
    if (radio::playing()) radio::stop();
    else                  radio::play();
    refresh();
}

void radioview::onTurn(int delta) {
    if (radio::playing()) radio::setVolume(radio::volume() + (delta > 0 ? 4 : -4));
    else                  radio::step(delta > 0 ? 1 : -1);
    refresh();
}

void radioview::tick() {
    if (!s_inside) return;
    const uint32_t c = radio::changes();
    if (c == s_seen) return;
    s_seen = c;
    refresh();
}
