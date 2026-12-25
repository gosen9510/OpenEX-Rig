#include "openrig_select.h"

#include <stdint.h>

#include "board.h"
#include "esp_log.h"
#include "lvgl.h"
#include "openrig_logos.h"
#include "openrig_mode.h"

#define SELECT_SECONDS  5

// Fondo azul muy oscuro, texto cálido, naranja OpenEX y azul acero de Tonex Rig.
#define COLOR_BG         0x0B0F14
#define COLOR_CARD       0x151B23
#define COLOR_CARD_LAST  0x1D2631
#define COLOR_LINE       0x2A3340
#define COLOR_TEXT       0xF1EEE8
#define COLOR_MUTED      0x8A96A3
#define COLOR_OPENEX     0xF28A1E
#define COLOR_REMOTE     0x5B8DB8

#define CARD_W           340
#define CARD_H           220
#define CARD_Y           172
#define CARD_LEFT_X      40
#define CARD_RIGHT_X     420

static const char* TAG = "select";

static openrig_mode_t last_mode;
static lv_obj_t* countdown_label;
static uint8_t seconds_left = SELECT_SECONDS;

static const char* mode_name(openrig_mode_t mode)
{
    return (mode == OPENRIG_MODE_SONGS) ? "Songs" : "Controller";
}

static void show_countdown(void)
{
    lv_label_set_text_fmt(countdown_label, "%s starts in %u s", mode_name(last_mode), (unsigned)seconds_left);
}

static void choose_event(lv_event_t* event)
{
    openrig_mode_switch((openrig_mode_t)(uintptr_t)lv_event_get_user_data(event));
}

static void countdown_timer(lv_timer_t* timer)
{
    (void)timer;
    if (--seconds_left == 0)
        openrig_mode_switch(last_mode);
    show_countdown();
}

// Tarjeta seleccionable: franja de color arriba, logo o título, descripción y acción.
static void create_card(const lv_img_dsc_t* logo, const char* title, const char* text,
                        uint32_t accent, openrig_mode_t mode, lv_coord_t x)
{
    bool selected = (mode == last_mode);
    lv_obj_t* card = lv_btn_create(lv_scr_act());
    lv_obj_t* band;
    lv_obj_t* label;

    lv_obj_set_size(card, CARD_W, CARD_H);
    lv_obj_set_pos(card, x, CARD_Y);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_clip_corner(card, true, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(selected ? COLOR_CARD_LAST : COLOR_CARD), 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(COLOR_CARD_LAST), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(card, selected ? 2 : 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(selected ? accent : COLOR_LINE), 0);
    lv_obj_add_event_cb(card, choose_event, LV_EVENT_CLICKED, (void*)(uintptr_t)mode);

    band = lv_obj_create(card);
    lv_obj_remove_style_all(band);
    lv_obj_set_size(band, CARD_W, 6);
    lv_obj_set_style_bg_color(band, lv_color_hex(accent), 0);
    lv_obj_set_style_bg_opa(band, LV_OPA_COVER, 0);
    lv_obj_align(band, LV_ALIGN_TOP_MID, 0, 0);

    if (logo)
    {
        lv_obj_t* image = lv_img_create(card);
        lv_img_set_src(image, logo);
        lv_obj_align(image, LV_ALIGN_TOP_MID, 0, 26);
    }
    else
    {
        label = lv_label_create(card);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_36, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(COLOR_TEXT), 0);
        lv_label_set_text(label, title);
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 36);
    }

    label = lv_label_create(card);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(COLOR_MUTED), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(label, 300);
    lv_label_set_text(label, text);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 110);

    label = lv_label_create(card);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(accent), 0);
    lv_label_set_text(label, "TAP TO OPEN");
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -16);
}

void openrig_select_run(bool upside_down)
{
    last_mode = openrig_mode_get();
    board_set_upside_down(upside_down);
    if (board_init() != ESP_OK)
    {
        // Sin pantalla no se puede preguntar: se entra en el último modo.
        ESP_LOGE(TAG, "Screen not available");
        openrig_mode_switch(last_mode);
        return;
    }

    board_lvgl_lock();
    lv_obj_t* screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    // Arriba: el proyecto completo, OpenEX | RIG, y debajo qué es el aparato.
    lv_obj_t* logo = lv_img_create(screen);
    lv_img_set_src(logo, &openex_logo_full);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 22);

    lv_obj_t* tagline = lv_label_create(screen);
    lv_obj_set_style_text_font(tagline, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(tagline, lv_color_hex(COLOR_MUTED), 0);
    lv_label_set_text(tagline, "Controller for OpenRig FW on TONEX ONE");
    lv_obj_align(tagline, LV_ALIGN_TOP_MID, 0, 118);

    lv_obj_t* divider = lv_obj_create(screen);
    lv_obj_remove_style_all(divider);
    lv_obj_set_size(divider, 680, 1);
    lv_obj_set_style_bg_color(divider, lv_color_hex(COLOR_LINE), 0);
    lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, 0);
    lv_obj_align(divider, LV_ALIGN_TOP_MID, 0, 154);

    create_card(&openex_logo, NULL,
                "Edit OpenRig on the pedal over USB.",
                COLOR_OPENEX, OPENRIG_MODE_CONTROLLER, CARD_LEFT_X);
    create_card(NULL, "Tonex Rig",
                "Prepare songs, setlists and live changes.",
                COLOR_REMOTE, OPENRIG_MODE_SONGS, CARD_RIGHT_X);

    countdown_label = lv_label_create(screen);
    lv_obj_set_style_text_font(countdown_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(countdown_label, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_align(countdown_label, LV_ALIGN_BOTTOM_MID, 0, -26);
    show_countdown();

    lv_obj_t* credit = lv_label_create(screen);
    lv_obj_set_style_text_font(credit, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(credit, lv_color_hex(COLOR_MUTED), 0);
    lv_label_set_text(credit, "by gosen9510");
    lv_obj_align(credit, LV_ALIGN_BOTTOM_LEFT, CARD_LEFT_X, -28);

    lv_timer_create(countdown_timer, 1000, NULL);
    board_lvgl_unlock();
}

