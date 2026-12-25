/*
  Controles táctiles sobre un slider. Ver openrig_controls.h.
*/

#include "openrig_controls.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"

#define COLOR_PANEL    0x1A1F27
#define COLOR_OFF      0x2A313C
#define COLOR_ACCENT   0xF2C14E
#define STEP_WIDTH     52

struct OpenRigControl
{
    lv_obj_t* slider;
    lv_obj_t* minus;
    lv_obj_t* plus;
    lv_obj_t* matrix;
    lv_obj_t* open;          // abre la rejilla o el teclado
    lv_obj_t* open_label;
    const char** map;
    OpenRigUnit unit;
    OpenRigControlMode mode;
    lv_coord_t x, y, width, height;
    int32_t shown;
    uint8_t visible;
    int8_t offset;
    int16_t special;
    const char* special_text;
};

static lv_obj_t* popup;
static lv_obj_t* popup_value;
static OpenRigControl* popup_owner;
static char typed[8];

static void apply(OpenRigControl* c, int32_t value)
{
    lv_slider_set_value(c->slider, value, LV_ANIM_OFF);
    lv_event_send(c->slider, LV_EVENT_VALUE_CHANGED, NULL);
    lv_event_send(c->slider, LV_EVENT_RELEASED, NULL);
    openrig_control_sync(c);
}

static void show(lv_obj_t* obj, int on)
{
    if (obj == NULL)
        return;
    if (on)
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t* make_button(lv_obj_t* parent, const char* text, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                             lv_coord_t height, lv_event_cb_t cb, void* user)
{
    lv_obj_t* button = lv_obj_create(parent);
    lv_obj_t* label;

    lv_obj_remove_style_all(button);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_ACCENT), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 8, LV_PART_MAIN);
    lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, user);
    if (height < 44)
        lv_obj_set_ext_click_area(button, (44 - height + 1) / 2);
    label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_center(label);
    return button;
}

static void style_matrix(lv_obj_t* matrix)
{
    lv_obj_set_style_bg_opa(matrix, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(matrix, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(matrix, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(matrix, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(matrix, lv_color_hex(COLOR_OFF), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(matrix, lv_color_hex(COLOR_ACCENT), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(matrix, lv_color_hex(0xFFFFFF), LV_PART_ITEMS);
    lv_obj_set_style_text_color(matrix, lv_color_hex(0x000000), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_font(matrix, &lv_font_montserrat_14, LV_PART_ITEMS);
    lv_obj_set_style_radius(matrix, 6, LV_PART_ITEMS);
}

static void step_event(lv_event_t* event)
{
    OpenRigControl* c = lv_event_get_user_data(event);
    const int32_t by = (lv_event_get_target(event) == c->plus) ? 1 : -1;
    const int32_t value = lv_slider_get_value(c->slider) + by;

    if (!lv_obj_has_state(c->slider, LV_STATE_DISABLED) && (value >= lv_slider_get_min_value(c->slider)) &&
        (value <= lv_slider_get_max_value(c->slider)))
        apply(c, value);
}

static void matrix_event(lv_event_t* event)
{
    OpenRigControl* c = lv_event_get_user_data(event);
    const uint16_t id = lv_btnmatrix_get_selected_btn(lv_event_get_target(event));

    if ((id != LV_BTNMATRIX_BTN_NONE) && !lv_obj_has_state(c->slider, LV_STATE_DISABLED))
        apply(c, id);
}

void openrig_control_close_popup(void)
{
    if (popup != NULL)
        lv_obj_del_async(popup);
    popup = NULL;
    popup_owner = NULL;
}

static void close_event(lv_event_t* event)
{
    (void)event;
    openrig_control_close_popup();
}

// La opción número `id` de un mapa de lv_btnmatrix, sin contar los saltos de línea.
static const char* map_text(const char** map, int32_t id)
{
    for (; (map != NULL) && ((*map)[0] != 0); map++)
        if ((strcmp(*map, "\n") != 0) && (id-- == 0))
            return *map;
    return "-";
}

static void number_text(const OpenRigControl* c, lv_obj_t* label, int32_t value)
{
    if ((c->special_text != NULL) && (value == c->special))
        lv_label_set_text(label, c->special_text);
    else
        lv_label_set_text_fmt(label, "%d", (int)(value + c->offset));
}

static void number_event(lv_event_t* event)
{
    static const int8_t steps[4] = { -10, -1, 1, 10 };
    const uint16_t id = lv_btnmatrix_get_selected_btn(lv_event_get_target(event));
    OpenRigControl* c = popup_owner;
    int32_t value;

    if ((c == NULL) || (id >= 4))
        return;
    value = lv_slider_get_value(c->slider) + steps[id];
    if (value < lv_slider_get_min_value(c->slider))
        value = lv_slider_get_min_value(c->slider);
    if (value > lv_slider_get_max_value(c->slider))
        value = lv_slider_get_max_value(c->slider);
    number_text(c, popup_value, value);
    apply(c, value);
}

static void grid_event(lv_event_t* event)
{
    OpenRigControl* c = popup_owner;
    const uint16_t id = lv_btnmatrix_get_selected_btn(lv_event_get_target(event));

    if ((c == NULL) || (id == LV_BTNMATRIX_BTN_NONE))
        return;
    openrig_control_close_popup();
    apply(c, id);
}

static int is_frequency(OpenRigUnit unit)
{
    char text[OPENRIG_UNITS_TEXT];

    openrig_units_format(unit, 64, text, sizeof(text));
    return strstr(text, "Hz") != NULL;
}

// Las dos teclas de la derecha dicen en qué unidad se ha escrito: así no hay que adivinarlo.
static void keypad_event(lv_event_t* event)
{
    lv_obj_t* matrix = lv_event_get_target(event);
    const uint16_t id = lv_btnmatrix_get_selected_btn(matrix);
    const char* key;
    size_t length = strlen(typed);

    if ((popup_owner == NULL) || (id == LV_BTNMATRIX_BTN_NONE))
        return;
    key = lv_btnmatrix_get_btn_text(matrix, id);
    if ((strcmp(key, "Hz") == 0) || (strcmp(key, "kHz") == 0) || (strcmp(key, "ms") == 0) ||
        (strcmp(key, "s") == 0))
    {
        OpenRigControl* c = popup_owner;
        float target = strtof(typed, NULL);

        if (length == 0)
            return;
        if ((strcmp(key, "kHz") == 0) || (strcmp(key, "s") == 0))
            target *= 1000.0f;
        openrig_control_close_popup();
        apply(c, openrig_units_nearest(c->unit, target));
        return;
    }
    if (strcmp(key, LV_SYMBOL_BACKSPACE) == 0)
    {
        if (length > 0)
            typed[length - 1] = 0;
    }
    else if (length + 1 < sizeof(typed))
    {
        typed[length] = key[0];
        typed[length + 1] = 0;
    }
    lv_label_set_text(popup_value, typed[0] ? typed : "-");
}

static void open_event(lv_event_t* event)
{
    static const char* frequency_keys[] =
        { "1", "2", "3", "Hz", "\n", "4", "5", "6", "kHz", "\n", "7", "8", "9", "\n",
          ".", "0", LV_SYMBOL_BACKSPACE, "" };
    static const char* time_keys[] =
        { "1", "2", "3", "ms", "\n", "4", "5", "6", "s", "\n", "7", "8", "9", "\n",
          ".", "0", LV_SYMBOL_BACKSPACE, "" };
    OpenRigControl* c = lv_event_get_user_data(event);
    lv_obj_t* matrix;

    if (lv_obj_has_state(c->slider, LV_STATE_DISABLED))
        return;
    openrig_control_close_popup();
    popup_owner = c;
    typed[0] = 0;
    popup = lv_obj_create(lv_scr_act());
    // Con muchas opciones la rejilla ocupa toda la pantalla para que cada una se pueda tocar.
    const int big = (c->mode == OPENRIG_CONTROL_GRID) && (lv_slider_get_max_value(c->slider) >= 12);
    const lv_coord_t wide = big ? 784 : 480;
    const lv_coord_t tall = big ? 410 : 380;

    lv_obj_set_pos(popup, (800 - wide) / 2, (480 - tall) / 2);
    lv_obj_set_size(popup, wide, tall);
    lv_obj_set_style_bg_color(popup, lv_color_hex(COLOR_PANEL), LV_PART_MAIN);
    lv_obj_set_style_border_color(popup, lv_color_hex(COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_border_width(popup, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_all(popup, 0, LV_PART_MAIN);
    lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    make_button(popup, "CLOSE", wide - 124, 10, 110, 48, close_event, NULL);
    popup_value = lv_label_create(popup);
    lv_obj_set_pos(popup_value, 20, 20);
    lv_obj_set_width(popup_value, 320);
    lv_obj_set_style_text_font(popup_value, &lv_font_montserrat_30, LV_PART_MAIN);
    lv_obj_set_style_text_color(popup_value, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_label_set_text(popup_value, "-");

    matrix = lv_btnmatrix_create(popup);
    lv_obj_set_pos(matrix, 10, 70);
    lv_obj_set_size(matrix, wide - 24, tall - 84);
    style_matrix(matrix);
    lv_obj_set_style_text_font(matrix, big ? &lv_font_montserrat_14 : &lv_font_montserrat_24, LV_PART_ITEMS);
    if (c->mode == OPENRIG_CONTROL_GRID)
    {
        lv_label_set_text(popup_value, "");
        lv_btnmatrix_set_map(matrix, c->map);
        lv_obj_add_event_cb(matrix, grid_event, LV_EVENT_VALUE_CHANGED, NULL);
    }
    else if (c->mode == OPENRIG_CONTROL_NUMBER)
    {
        static const char* number_keys[] = { "-10", "-1", "+1", "+10", "" };

        number_text(c, popup_value, lv_slider_get_value(c->slider));
        lv_btnmatrix_set_map(matrix, number_keys);
        lv_obj_add_event_cb(matrix, number_event, LV_EVENT_VALUE_CHANGED, NULL);
    }
    else
    {
        lv_btnmatrix_set_map(matrix, is_frequency(c->unit) ? frequency_keys : time_keys);
        lv_obj_add_event_cb(matrix, keypad_event, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

static void deleted_event(lv_event_t* event)
{
    OpenRigControl* c = lv_event_get_user_data(event);

    if (popup_owner == c)
        openrig_control_close_popup();
    free(c);
}

OpenRigControl* openrig_control_create(lv_obj_t* slider, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                                       lv_coord_t height)
{
    OpenRigControl* c = heap_caps_calloc(1, sizeof(*c), MALLOC_CAP_SPIRAM);

    if (c == NULL)
        return NULL;            // queda el slider, que sigue funcionando
    c->slider = slider;
    c->x = x;
    c->y = y;
    c->width = width;
    c->height = height;
    c->shown = -1;
    c->special = -1;
    lv_obj_add_event_cb(slider, deleted_event, LV_EVENT_DELETE, c);
    return c;
}

void openrig_control_set(OpenRigControl* c, OpenRigControlMode mode, const char** map, OpenRigUnit unit)
{
    lv_obj_t* parent;

    if (c == NULL)
        return;
    if (c->visible && (c->mode == mode) && (c->map == map) && (c->unit == unit))
    {
        openrig_control_sync(c);
        return;
    }
    c->visible = 1;
    parent = lv_obj_get_parent(c->slider);
    c->unit = unit;
    if ((mode == OPENRIG_CONTROL_STEPPER) && (c->minus == NULL))
    {
        c->minus = make_button(parent, "-", c->x, c->y, STEP_WIDTH, c->height, step_event, c);
        c->plus = make_button(parent, "+", c->x + c->width - STEP_WIDTH, c->y, STEP_WIDTH, c->height,
                              step_event, c);
    }
    if ((mode == OPENRIG_CONTROL_BUTTONS) && (c->matrix == NULL))
    {
        c->matrix = lv_btnmatrix_create(parent);
        lv_obj_set_pos(c->matrix, c->x, c->y);
        lv_obj_set_size(c->matrix, c->width, c->height);
        style_matrix(c->matrix);
        lv_obj_add_event_cb(c->matrix, matrix_event, LV_EVENT_VALUE_CHANGED, c);
    }
    const int whole = (mode == OPENRIG_CONTROL_GRID) || (mode == OPENRIG_CONTROL_NUMBER);

    if ((whole || (mode == OPENRIG_CONTROL_KEYPAD)) && (c->open == NULL))
    {
        const lv_coord_t open_width = whole ? c->width : STEP_WIDTH + 8;

        c->open = make_button(parent, "", c->x + c->width - open_width, c->y, open_width, c->height,
                              open_event, c);
        c->open_label = lv_obj_get_child(c->open, 0);
        lv_obj_set_style_text_font(c->open_label, &lv_font_montserrat_14, LV_PART_MAIN);
    }
    if (c->open != NULL)
    {
        const lv_coord_t open_width = whole ? c->width : STEP_WIDTH + 8;

        lv_obj_set_pos(c->open, c->x + c->width - open_width, c->y);
        lv_obj_set_width(c->open, open_width);
    }
    if ((mode == OPENRIG_CONTROL_BUTTONS) && (map != c->map))
    {
        lv_btnmatrix_set_map(c->matrix, map);
        lv_btnmatrix_set_btn_ctrl_all(c->matrix, LV_BTNMATRIX_CTRL_CHECKABLE);
        lv_btnmatrix_set_one_checked(c->matrix, true);
        c->shown = -1;
    }
    if ((mode == OPENRIG_CONTROL_KEYPAD) && (c->mode != mode))
        lv_label_set_text(c->open_label, "123");
    c->map = map;
    c->mode = mode;
    c->shown = -1;
    show(c->minus, mode == OPENRIG_CONTROL_STEPPER);
    show(c->plus, mode == OPENRIG_CONTROL_STEPPER);
    show(c->matrix, mode == OPENRIG_CONTROL_BUTTONS);
    show(c->open, whole || (mode == OPENRIG_CONTROL_KEYPAD));
    show(c->slider, (mode == OPENRIG_CONTROL_SLIDER) || (mode == OPENRIG_CONTROL_KEYPAD));
    if (mode == OPENRIG_CONTROL_KEYPAD)
        lv_obj_set_width(c->slider, c->width - STEP_WIDTH - 8 - 24);
    else if (mode == OPENRIG_CONTROL_SLIDER)
        lv_obj_set_width(c->slider, c->width - 12);
    openrig_control_sync(c);
}

void openrig_control_hide(OpenRigControl* c)
{
    if ((c == NULL) || (!c->visible && lv_obj_has_flag(c->slider, LV_OBJ_FLAG_HIDDEN)))
        return;
    c->visible = 0;
    show(c->slider, 0);
    show(c->minus, 0);
    show(c->plus, 0);
    show(c->matrix, 0);
    show(c->open, 0);
}

void openrig_control_sync(OpenRigControl* c)
{
    int32_t value;

    if (c == NULL)
        return;
    value = lv_slider_get_value(c->slider);
    if (value == c->shown)
        return;
    c->shown = value;
    if (c->mode == OPENRIG_CONTROL_BUTTONS)
        lv_btnmatrix_set_btn_ctrl(c->matrix, (uint16_t)value, LV_BTNMATRIX_CTRL_CHECKED);
    else if (c->mode == OPENRIG_CONTROL_GRID)
        lv_label_set_text(c->open_label, map_text(c->map, value));
    else if (c->mode == OPENRIG_CONTROL_NUMBER)
        number_text(c, c->open_label, value);
}

void openrig_control_number_format(OpenRigControl* c, int8_t offset, int16_t special, const char* text)
{
    if (c == NULL)
        return;
    c->offset = offset;
    c->special = special;
    c->special_text = text;
    c->shown = -1;
    openrig_control_sync(c);
}

const char** openrig_control_unit_map(OpenRigUnit unit)
{
    static const char* ratio[] = { "4:1", "8:1", "12:1", "20:1", "All", "" };
    static const char* scale[] = { "Maj", "Min", "Harm", "Dor", "Mixo", "Pent", "" };
    static const char* interval[] = { "-6", "-5", "-4", "-3", "+3", "+4", "+5", "+6", "" };
    static const char* key[] =
        { "C", "C#", "D", "Eb", "E", "F", "\n", "F#", "G", "Ab", "A", "Bb", "B", "" };

    switch (unit)
    {
        case OPENRIG_UNIT_FET_RATIO:     return ratio;
        case OPENRIG_UNIT_SCALE:         return scale;
        case OPENRIG_UNIT_HARM_INTERVAL: return interval;
        case OPENRIG_UNIT_KEY:           return key;
        default:                         return NULL;
    }
}

