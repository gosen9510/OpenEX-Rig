/*
 Copyright (C) 2026  buzzyc (fork of TonexOneController by Greg Smith)

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/

#include "sdkconfig.h"

#if CONFIG_TONEX_CONTROLLER_OPENRIG_CONTROLLER

#include "openrig_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "openrig_catalog.h"
#include "openrig_caps.h"
#include "openrig_units.h"
#include "openrig_controls.h"
#include "openrig_icons.h"
#include "openrig_usb.h"
#include "openrig_midi_learn.h"
#include "openrig_press.h"
#include "openrig_draft.h"
#include "openrig_fx_presets.h"
#include "openrig_router.h"
#include "openrig_trace.h"
#include "openrig_crash.h"
#include "net.h"
#include "openrig_mode.h"
#include "midi_control.h"

#define OPENRIG_UI_REFRESH_MS       40
#define OPENRIG_UI_COLOR_BG         0x0E1116
#define OPENRIG_UI_COLOR_PANEL      0x1A1F27
#define OPENRIG_UI_COLOR_ACCENT     0xF2C14E
#define OPENRIG_UI_COLOR_MUTED      0x8A96A3
#define OPENRIG_UI_COLOR_IN_TUNE    0x3DDC84
#define OPENRIG_UI_COLOR_ON         0x24352C
#define OPENRIG_UI_COLOR_OFF        0x20252C
#define OPENRIG_UI_COLOR_EMPTY      0x15191F
#define OPENRIG_UI_COLOR_ICON_OFF   0x4A5360
#define OPENRIG_UI_COLOR_LINE       0x2C333D
#define OPENRIG_UI_COLOR_NAV_ACTIVE 0x262C35
#define OPENRIG_UI_COLOR_REDUCTION  0x4DA3FF
#define OPENRIG_UI_COLOR_UNSAVED     0xFF6B6B
#define OPENRIG_UI_STAGE_NAME_WIDTH 350
#define OPENRIG_UI_BLOCK_NAME_WIDTH 96
#define OPENRIG_UI_CHAIN_CHIP_WIDTH 48
#define OPENRIG_UI_CHAIN_CHIP_STEP  53
#define OPENRIG_UI_CHAIN_WIDE_MAX   10
#define OPENRIG_UI_CHAIN_WIDE_WIDTH 64
#define OPENRIG_UI_CHAIN_WIDE_STEP  72
#define OPENRIG_UI_METER_X          100
#define OPENRIG_UI_METER_WIDTH      600
#define OPENRIG_UI_METER_Y          300
#define OPENRIG_UI_NEEDLE_WIDTH     10
#define OPENRIG_UI_CENTS_RANGE      50
#define OPENRIG_UI_IN_TUNE_CENTS    3
#define OPENRIG_UI_VIEW_COUNT       5
#define OPENRIG_UI_LOOP_COUNT       3
#define OPENRIG_UI_LOOP_SETTING_COUNT 5
#define OPENRIG_UI_TYPE_ROWS         128
#define OPENRIG_UI_NAME_MAX          19
#define OPENRIG_UI_KEY_BACKSPACE     0x100
#define OPENRIG_UI_KEY_CLEAR         0x101
#define OPENRIG_UI_KEY_CASE          0x102
// The 12 bytes of a cab's mic setup, in the order the pedal takes them.
#define OPENRIG_UI_MIC1_TYPE         0
#define OPENRIG_UI_MIC1_POS          1
#define OPENRIG_UI_MIC1_ANGLE        2
#define OPENRIG_UI_MIC1_DIST         3
#define OPENRIG_UI_MIC2_TYPE         4
#define OPENRIG_UI_MIC2_POS          5
#define OPENRIG_UI_MIC2_ANGLE        6
#define OPENRIG_UI_MIC2_DIST         7
#define OPENRIG_UI_MIC_BLEND         8
#define OPENRIG_UI_MIC2_PHASE        9
#define OPENRIG_UI_MIC_ROOM          10
#define OPENRIG_UI_MIC_FLAGS         11
#define OPENRIG_UI_MIC_SLIDER_COUNT  6
#define OPENRIG_UI_PEDAL_LOCK        44
#define OPENRIG_UI_PRESET_NAME_WIDTH 116
#define OPENRIG_UI_GLOBAL_SLIDER_COUNT 4
#define OPENRIG_UI_GLOBAL_TOGGLE_COUNT 6
#define OPENRIG_UI_PEDAL_CONTROL_COUNT 15
#define OPENRIG_UI_SPLIT_SLIDER_COUNT 6
#define OPENRIG_UI_LANE_COUNT 4
#define OPENRIG_UI_LANE_TOP 4
#define OPENRIG_UI_LANE_ROW_PITCH 82
#define OPENRIG_UI_LANE_CARD_HEIGHT 74
#define OPENRIG_UI_HEADER_HEIGHT 40
#define OPENRIG_UI_VIEW_HEIGHT 380
#define OPENRIG_UI_TOUCH_MIN 44
#define OPENRIG_UI_LANE_CARD_X 70
#define OPENRIG_UI_LANE_SPAN 716
#define OPENRIG_PARAM_VOLUME        18
#define OPENRIG_PARAM_BYPASS        19
#define OPENRIG_PARAM_VOL_FOLLOWS_KNOB 23
#define OPENRIG_PARAM_HP_BOOST      24
#define OPENRIG_PARAM_INPUT_TRIM    25
#define OPENRIG_PARAM_TRAILS        29
#define OPENRIG_PARAM_TUNER_MUTE    32
#define OPENRIG_PARAM_KILL_DRY      36
#define OPENRIG_PARAM_LIMITER       42
#define OPENRIG_PARAM_LIMITER_CEIL  43

enum OpenRigView
{
    OPENRIG_VIEW_STAGE,
    OPENRIG_VIEW_PRESETS,
    OPENRIG_VIEW_BLOCKS,
    OPENRIG_VIEW_GLOBAL,
    OPENRIG_VIEW_LOOPER
};

enum OpenRigSliderKind
{
    OPENRIG_SLIDER_BLOCK,
    OPENRIG_SLIDER_GLOBAL,
    OPENRIG_SLIDER_PEDAL
};

enum OpenRigGlobalFormat
{
    OPENRIG_FORMAT_PERCENT,
    OPENRIG_FORMAT_INPUT_TRIM,
    OPENRIG_FORMAT_LIMITER_CEILING
};

typedef struct
{
    uint8_t parameter;
    uint8_t format;
    const char* name;
} OpenRigGlobalSlider;

typedef struct
{
    uint8_t parameter;
    const char* name;
    const char* on_text;
    const char* off_text;
} OpenRigGlobalToggle;

// The pedal settings the app shows beyond the Global cards (sysex-protocol.md 4.3).
enum OpenRigPedalKind
{
    OPENRIG_PEDAL_TOGGLE,       // a tap switches between two values
    OPENRIG_PEDAL_CHOICE,       // a slider with one position per value
    OPENRIG_PEDAL_MOMENTARY     // 127 while pressed, 0 when released
};

typedef struct
{
    uint8_t parameter;
    uint8_t kind;
    const char* name;
    const uint8_t* values;      // wire value of each position
    const char* const* labels;  // what each position shows
    uint8_t positions;
} OpenRigPedalControl;

// One row of the type list: which list it is in and the type byte it sends.
typedef struct
{
    uint8_t kind;       // 0 effects, 1 amps, 2 cabs
    uint8_t value;
} OpenRigTypeContext;

typedef struct
{
    uint8_t id;
    uint8_t kind;
    uint8_t old_value;     // the value before the last gesture, for undo
} OpenRigSliderContext;

// Undo and redo: the last ten edits of the live preset.
#define OPENRIG_UNDO_STEPS 10

enum OpenRigUndoKind
{
    OPENRIG_UNDO_PARAM = 1,
    OPENRIG_UNDO_ENABLE,
    OPENRIG_UNDO_TYPE
};

typedef struct
{
    uint8_t kind;
    uint8_t block;
    uint8_t index;
    uint8_t old_value;
    uint8_t new_value;
} OpenRigUndoStep;

// Deshacer profundo: la historia de fotos del estado del preset. Cada vez que el pedal manda un
// volcado con cambios se apila una foto; deshacer y rehacer reescriben el estado entero.
#define OPENRIG_UI_HISTORY 6
static OpenRigSnapshot history[OPENRIG_UI_HISTORY];
static uint8_t history_count;
static uint8_t history_pos;
static uint8_t history_slot = 0xFF;
static uint8_t history_seen_count;
static OpenRigSnapshot snapshot_now;         // la foto de trabajo
// «Sin guardar» por ajuste: la foto del preset guardado.
static OpenRigSnapshot saved_snapshot;
static uint8_t saved_ready;
static uint8_t saved_requested_slot = 0xFF;
// El borrador del preset en la NVS de la placa: la última foto sin guardar, que sobrevive a un
// reinicio (el pedal pierde lo que no se ha guardado cuando se apaga).
static OpenRigSnapshot draft_snapshot;
static uint8_t draft_ready;                 // hay un borrador del preset que suena y no es lo que hay
static uint8_t draft_checked_slot = 0xFF;
static uint8_t draft_written;
static uint32_t draft_last_ms;
static lv_obj_t* draft_button;
// La foto de trabajo de los eventos de la pantalla: fuera de la pila, y una sola para todos.
static OpenRigSnapshot ui_snapshot;
// La copia del estado del pedal que usan los eventos y el refresco: mide unos 3 KB y todas las
// funciones que la necesitan corren en la tarea de la pantalla, así que vive fuera de la pila.
static OpenRigStatus ui_status;

// La marca que sobrevive a un reinicio por panic, y la que traia la placa al arrancar.
RTC_NOINIT_ATTR uint32_t openrig_trace_marks[OPENRIG_TRACE_TASKS];
static uint32_t trace_boot_marks[OPENRIG_TRACE_TASKS];
// Lo que le queda libre a la pila de la tarea de la pantalla, en bytes.
static uint32_t display_stack_free;
static uint8_t last_block_param[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_PARAMETER_COUNT];
// The presets with changes that are not in the pedal's flash yet.
static uint8_t preset_draft[OPENRIG_PRESET_COUNT];
static lv_obj_t* undo_button;
static lv_obj_t* redo_button;

// Tells the pedal that a slot has unsaved edits, like the app does (0x3E).
static void openrig_ui_mark_draft(uint8_t slot)
{
    uint8_t payload[2];

    if (slot >= OPENRIG_PRESET_COUNT)
        return;
    preset_draft[slot] = 1;
    payload[0] = (uint8_t)(slot & 0x0FU);
    payload[1] = 1;
    openrig_usb_send_advanced(OPENRIG_CMD_SET_SLOT_DRAFT, payload, 2);
}

typedef struct
{
    uint8_t id;
    uint8_t long_pressed;
} OpenRigBlockContext;

static const char* const note_name[12] =
{
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

static const char* const view_name[OPENRIG_UI_VIEW_COUNT] =
{
    LV_SYMBOL_HOME "  STAGE", LV_SYMBOL_LIST "  PRESETS", LV_SYMBOL_AUDIO "  BLOCKS",
    LV_SYMBOL_SETTINGS "  GLOBAL", LV_SYMBOL_REFRESH "  LOOPER"
};

typedef struct
{
    uint8_t category;
    uint8_t icon;
    uint32_t color;
    const char* short_name;
} OpenRigCategoryStyle;

// One colour per effect family, so a block reads the same on Stage, Blocks and in the editor.
static const OpenRigCategoryStyle category_style[] =
{
    { 1, OPENRIG_ICON_GATE, 0x9AA5B1, "Gate" },
    { 2, OPENRIG_ICON_COMP, 0x2EC4B6, "Comp" },
    { 3, OPENRIG_ICON_DRIVE, 0xF5A524, "Drive" },
    { 4, OPENRIG_ICON_EQ, 0x8B9DFF, "EQ" },
    { 5, OPENRIG_ICON_FILTER, 0x7ED957, "Filter" },
    { 6, OPENRIG_ICON_MOD1, 0xB46CFF, "Mod" },
    { 7, OPENRIG_ICON_MOD2, 0xD36CFF, "Mod" },
    { 8, OPENRIG_ICON_PITCH, 0xFF6FB5, "Pitch" },
    { 9, OPENRIG_ICON_DELAY, 0x2FA8FF, "Delay" },
    { 10, OPENRIG_ICON_REVERB, 0x5B7CFF, "Reverb" },
    { 11, OPENRIG_ICON_ACOUSTIC, 0xD8B26E, "Acous" },
    { 12, OPENRIG_ICON_FREEZE, 0x9EE7FF, "Freeze" },
    { 13, OPENRIG_ICON_BOOST, 0xFF7A45, "Boost" },
    { 14, OPENRIG_ICON_FEEDBACK, 0xFF5C8A, "Fdbk" },
    // La Dynamic EQ (categoría 15) no tenía ficha: el color es el de su tarjeta en la app.
    { 15, OPENRIG_ICON_EQ, 0x5FD2AF, "DynEQ" },
    { 32, OPENRIG_ICON_AMP, 0xFF4D4D, "Amp" },
    { 33, OPENRIG_ICON_CAB, 0xC08457, "Cab" },
};

static const OpenRigCategoryStyle unknown_category_style =
{
    0, OPENRIG_ICON_UNKNOWN, OPENRIG_UI_COLOR_MUTED, "?"
};

// Pedal-wide settings from the public OpenRig parameter table (sysex-protocol.md 4.3).
static const OpenRigGlobalSlider global_slider_def[OPENRIG_UI_GLOBAL_SLIDER_COUNT] =
{
    { OPENRIG_PARAM_VOLUME, OPENRIG_FORMAT_PERCENT, "Volume" },
    { OPENRIG_PARAM_INPUT_TRIM, OPENRIG_FORMAT_INPUT_TRIM, "Input Trim" },
    { OPENRIG_PARAM_HP_BOOST, OPENRIG_FORMAT_PERCENT, "Phones Boost" },
    { OPENRIG_PARAM_LIMITER_CEIL, OPENRIG_FORMAT_LIMITER_CEILING, "Limiter Ceiling" },
};

static const OpenRigGlobalToggle global_toggle_def[OPENRIG_UI_GLOBAL_TOGGLE_COUNT] =
{
    { OPENRIG_PARAM_BYPASS, "Bypass", "BYPASSED", "ACTIVE" },
    // Off: Volume is saved per preset. On: Volume follows the pedal knob for every preset.
    { OPENRIG_PARAM_VOL_FOLLOWS_KNOB, "Volume Source", "KNOB", "PRESET" },
    { OPENRIG_PARAM_TRAILS, "Trails", "ON", "OFF" },
    { OPENRIG_PARAM_TUNER_MUTE, "Tuner Mute", "ON", "OFF" },
    { OPENRIG_PARAM_KILL_DRY, "Delay Kill Dry", "ON", "OFF" },
    { OPENRIG_PARAM_LIMITER, "Limiter", "ON", "OFF" },
};

static const uint8_t pedal_on_off_value[2] = { 0, 127 };
static const char* const pedal_on_off_label[2] = { "OFF", "ON" };
static const uint8_t pedal_per_preset_value[2] = { 0, 127 };
static const char* const pedal_per_preset_label[2] = { "GLOBAL", "PER PRESET" };
static const uint8_t pedal_hold_value[2] = { 0, 127 };
static const char* const pedal_hold_label[2] = { "TUNER", "BYPASS" };
static const uint8_t pedal_lock_value[2] = { 0, 64 };
static const char* const pedal_lock_label[2] = { "FREE", "LOCKED" };
static const uint8_t pedal_color_value[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
static const char* const pedal_color_label[8] = { "1", "2", "3", "4", "5", "6", "7", "8" };
static const uint8_t pedal_mode_value[5] = { 0, 30, 60, 88, 114 };
static const char* const pedal_mode_label[5] = { "A/B", "Stomp", "Extended", "Looper", "Pedalboard" };
static const uint8_t pedal_slot_value[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
static const char* const pedal_slot_label[16] =
{
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"
};
static const uint8_t pedal_block_value[14] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
static const char* const pedal_block_label[14] =
{
    "General 1", "General 2", "General 3", "Amp 1", "Amp 2", "General 4", "General 5", "General 6",
    "General 7", "General 8", "General 9", "General 10", "Cab 1", "Cab 2"
};
static const uint8_t pedal_output_value[4] = { 0, 1, 2, 3 };
static const char* const pedal_output_label[4] = { "Stereo amp", "L amp R dry", "Stereo dry", "Off" };

// Left column first (8 rows), then the right one (7 rows).
static const OpenRigPedalControl pedal_control_def[OPENRIG_UI_PEDAL_CONTROL_COUNT] =
{
    { 26, OPENRIG_PEDAL_CHOICE, "Footswitch mode", pedal_mode_value, pedal_mode_label, 5 },
    { 27, OPENRIG_PEDAL_CHOICE, "A preset", pedal_slot_value, pedal_slot_label, 16 },
    { 28, OPENRIG_PEDAL_CHOICE, "B preset", pedal_slot_value, pedal_slot_label, 16 },
    { 34, OPENRIG_PEDAL_TOGGLE, "3 s hold does", pedal_hold_value, pedal_hold_label, 2 },
    { 31, OPENRIG_PEDAL_TOGGLE, "3 s hold", pedal_on_off_value, pedal_on_off_label, 2 },
    { 35, OPENRIG_PEDAL_CHOICE, "Pedalboard focus", pedal_block_value, pedal_block_label, 14 },
    { 33, OPENRIG_PEDAL_MOMENTARY, "Freeze", NULL, NULL, 0 },
    { 21, OPENRIG_PEDAL_CHOICE, "Preset colour", pedal_color_value, pedal_color_label, 8 },
    { 22, OPENRIG_PEDAL_TOGGLE, "USB re-amp", pedal_on_off_value, pedal_on_off_label, 2 },
    { 37, OPENRIG_PEDAL_CHOICE, "USB output", pedal_output_value, pedal_output_label, 4 },
    { 39, OPENRIG_PEDAL_TOGGLE, "USB per preset", pedal_per_preset_value, pedal_per_preset_label, 2 },
    { 38, OPENRIG_PEDAL_CHOICE, "Headphones out", pedal_output_value, pedal_output_label, 4 },
    { 40, OPENRIG_PEDAL_TOGGLE, "Phones per preset", pedal_per_preset_value, pedal_per_preset_label, 2 },
    { 41, OPENRIG_PEDAL_TOGGLE, "Computer mix", pedal_on_off_value, pedal_on_off_label, 2 },
    { 44, OPENRIG_PEDAL_TOGGLE, "Knob lock", pedal_lock_value, pedal_lock_label, 2 },
};

static const char* const lane_name[4] = { "PRE", "A", "B", "POST" };
static const char* const split_slider_name[OPENRIG_UI_SPLIT_SLIDER_COUNT] =
{ "Crossover", "Level A", "Level B", "Pan A", "Pan B", "Blend A/B" };
// Where each control lives in the 9 split bytes (enabled, type, xover, level A, level B, pan A, pan B, flags, blend).
static const uint8_t split_slider_field[OPENRIG_UI_SPLIT_SLIDER_COUNT] = { 2, 3, 4, 5, 6, 8 };
static const uint8_t split_toggle_field[3] = { 0, 1, 7 };
static const char* const split_toggle_name[3] = { "Split", "Type", "Phase B" };
static const char* const split_toggle_text[3][2] =
{ { "OFF", "ON" }, { "Y", "CROSSOVER" }, { "NORMAL", "INVERTED" } };

static const char* const loop_name[OPENRIG_UI_LOOP_COUNT] = { "LOOP 1", "LOOP 2", "LOOP 3" };
static const char* const loop_state_name[4] = { "EMPTY", "RECORDING", "PLAYING", "MUTED" };
static const uint32_t loop_state_color[4] =
{ OPENRIG_UI_COLOR_MUTED, 0xFF4D4D, OPENRIG_UI_COLOR_IN_TUNE, OPENRIG_UI_COLOR_ACCENT };
static const char* const loop_action_name[4] = { "REC", "PLAY", "MUTE", "UNMUTE" };
static const char* const loop_setting_name[OPENRIG_UI_LOOP_SETTING_COUNT] =
{ "Level", "Input", "Bass", "Mid", "Treble" };
static const uint8_t loop_setting_op[OPENRIG_UI_LOOP_SETTING_COUNT] = { 5, 8, 11, 12, 13 };
static const char* const division_name[7] = { "Free", "1/4", "dotted 1/8", "1/8", "triplet 1/8", "1/2", "1/16" };
static const char* const mic_name[8] = { "SM57", "R-121", "MD421", "U87", "e906", "C414", "SM7B", "M160" };
static const char* const mic_angle_name[3] = { "Straight", "45 deg", "90 deg" };
static const char* const knob_name_short[4] = { "BASS", "MID", "TREBLE", "MAIN" };
// The job a knob does when nothing is assigned to it: layer 0 = Main, layer 1 = ALT.
static const char* const knob_builtin_name[2][4] =
{
    { "Tone stack bass", "Tone stack mid", "Tone stack treble", "Master volume" },
    { "Gate threshold", "Compressor amount", "Reverb mix", "Amp gain" },
};
// The virtual block 14: the parameters that are not a block's own.
static const char* const knob_ext_name[33] =
{
    "Master volume", "Input trim", "Headphone boost",
    "Split blend", "Split crossover", "Split level A", "Split level B", "Split pan A", "Split pan B",
    "EQ low cut", "EQ high cut",
    "Cab 1 mic 1 position", "Cab 1 mic 1 distance", "Cab 1 mic 2 position", "Cab 1 mic 2 distance",
    "Cab 1 blend", "Cab 1 room",
    "Cab 2 mic 1 position", "Cab 2 mic 1 distance", "Cab 2 mic 2 position", "Cab 2 mic 2 distance",
    "Cab 2 blend", "Cab 2 room",
    "EQ band 1 gain", "EQ band 2 gain", "EQ band 3 gain", "EQ band 4 gain", "EQ band 5 gain",
    "EQ band 6 gain", "EQ band 7 gain", "EQ band 8 gain", "EQ band 9 gain", "EQ band 10 gain",
};
static const char* const type_result_text[5] =
{ "Type changed", "Already that type", "No room: the preset holds 2",
  "No room: 2 rotary speakers", "Not allowed here" };

static lv_obj_t* stage_panel;
static lv_obj_t* preset_panel;
static lv_obj_t* blocks_panel;
static lv_obj_t* global_panel;
static lv_obj_t* pedal_panel;
static uint8_t global_page;               // 0: the Global cards, 1: the pedal settings
static lv_obj_t* nav_button[OPENRIG_UI_VIEW_COUNT];
static lv_obj_t* nav_label[OPENRIG_UI_VIEW_COUNT];
static lv_obj_t* preset_number_label;
static lv_obj_t* preset_name_label;
static lv_obj_t* status_label;
static lv_obj_t* telemetry_label;
static lv_obj_t* crash_label;
static lv_obj_t* preset_card[OPENRIG_PRESET_COUNT];
static lv_obj_t* preset_grid_name_label[OPENRIG_PRESET_COUNT];
static lv_obj_t* block_card[OPENRIG_BLOCK_COUNT];
static lv_obj_t* block_icon[OPENRIG_BLOCK_COUNT];
static lv_obj_t* block_category_label[OPENRIG_BLOCK_COUNT];
static lv_obj_t* block_model_label[OPENRIG_BLOCK_COUNT];
static lv_obj_t* chain_panel;
static lv_obj_t* chain_line;
static lv_obj_t* chain_message_label;
static lv_obj_t* chain_caption_label;
static lv_obj_t* chain_chip[OPENRIG_BLOCK_COUNT];
static lv_obj_t* chain_icon[OPENRIG_BLOCK_COUNT];
static lv_obj_t* chain_label[OPENRIG_BLOCK_COUNT];
static lv_obj_t* chain_meter_bar[OPENRIG_BLOCK_COUNT];   // el pico de salida del bloque
static lv_obj_t* chain_gr_bar[OPENRIG_BLOCK_COUNT];      // la reducción de su compresor, si la hay
static uint8_t chain_shown_count = 0xFF;                 // lo que hay pintado, para los medidores
static uint8_t chain_shown_id[OPENRIG_BLOCK_COUNT];
static lv_coord_t chain_shown_width;
static lv_obj_t* block_editor_icon;
static lv_obj_t* block_loading_label;
static lv_obj_t* block_hint_label;
static lv_obj_t* global_slider[OPENRIG_UI_GLOBAL_SLIDER_COUNT];
static lv_obj_t* global_value_label[OPENRIG_UI_GLOBAL_SLIDER_COUNT];
static lv_obj_t* global_toggle[OPENRIG_UI_GLOBAL_TOGGLE_COUNT];
static lv_obj_t* global_toggle_state[OPENRIG_UI_GLOBAL_TOGGLE_COUNT];
static lv_obj_t* pedal_slider[OPENRIG_UI_PEDAL_CONTROL_COUNT];
static lv_obj_t* pedal_toggle[OPENRIG_UI_PEDAL_CONTROL_COUNT];
static lv_obj_t* pedal_value_label[OPENRIG_UI_PEDAL_CONTROL_COUNT];
static lv_obj_t* lane_line[OPENRIG_UI_LANE_COUNT];
static lv_obj_t* lane_label[OPENRIG_UI_LANE_COUNT];
static lv_obj_t* lane_bus_left;
static lv_obj_t* lane_bus_right;
static lv_coord_t lane_card_width;
static uint8_t lane_mode;                    // 0: two rows of seven, 1: one row per lane
static uint8_t lane_layout_valid;
static uint8_t lane_layout_order[OPENRIG_BLOCK_COUNT];
static uint8_t lane_layout_lane[OPENRIG_BLOCK_COUNT];
static lv_obj_t* editor_lane_slider;
static lv_obj_t* editor_lane_label;
static lv_obj_t* split_panel;
static lv_obj_t* split_button;
static lv_obj_t* chain_move_button;
static lv_obj_t* chain_move_label;
static lv_obj_t* chain_move_earlier;
static lv_obj_t* chain_move_later;
static uint8_t chain_move_mode;             // 0 normal, 1 choosing a block to move in the chain
static uint8_t chain_move_valid;
static uint8_t chain_move_block;
static lv_obj_t* split_message;
static lv_obj_t* split_toggle[3];
static lv_obj_t* split_toggle_label[3];
static lv_obj_t* split_slider[OPENRIG_UI_SPLIT_SLIDER_COUNT];
static lv_obj_t* split_slider_label[OPENRIG_UI_SPLIT_SLIDER_COUNT];
static lv_obj_t* bpm_label;
static lv_obj_t* header_preset_label;
static lv_obj_t* header_usb_label;
static lv_obj_t* header_bt_label;
static lv_obj_t* tap_button;
static lv_obj_t* meter_in_bar;
static lv_obj_t* meter_out_bar;
static lv_obj_t* meter_lim_bar;              // la reducción del limitador de salida (fw 1.3.60)
static lv_obj_t* bt_label;
static uint8_t tap_count;
static uint16_t bpm_x10;
static uint32_t tap_interval[4];
static uint32_t last_tap_ms;
static lv_obj_t* tempo_panel;               // el BPM a mano, como en la app
static lv_obj_t* tempo_value_label;
static lv_obj_t* tempo_slider;
static lv_obj_t* tempo_step_button[2];      // -1 y +1
static lv_obj_t* tempo_hint_label;
static lv_obj_t* looper_panel;
static lv_obj_t* loop_card[OPENRIG_UI_LOOP_COUNT];
static lv_obj_t* loop_title[OPENRIG_UI_LOOP_COUNT];
static lv_obj_t* loop_state[OPENRIG_UI_LOOP_COUNT];
static lv_obj_t* loop_length[OPENRIG_UI_LOOP_COUNT];
static lv_obj_t* loop_level_bar[OPENRIG_UI_LOOP_COUNT];
static lv_obj_t* loop_peak_mark[OPENRIG_UI_LOOP_COUNT];   // el pico del loop, encima de su nivel
static lv_obj_t* loop_action[OPENRIG_UI_LOOP_COUNT];
static lv_obj_t* loop_action_label[OPENRIG_UI_LOOP_COUNT];
static lv_obj_t* looper_setting_label;
static lv_obj_t* looper_setting_slider[OPENRIG_UI_LOOP_SETTING_COUNT];
static lv_obj_t* looper_setting_value[OPENRIG_UI_LOOP_SETTING_COUNT];
static lv_obj_t* looper_reverse_label;
static lv_obj_t* looper_half_label;
static lv_obj_t* looper_memory_label;
static uint8_t looper_loop;                  // the loop the settings below the cards apply to
static uint8_t looper_poll_valid;
static uint8_t looper_reverse[OPENRIG_UI_LOOP_COUNT];
static uint8_t looper_half[OPENRIG_UI_LOOP_COUNT];
static uint32_t looper_poll_ms;
static lv_obj_t* editor_tempo_label;
static lv_obj_t* editor_tempo_slider;
static lv_obj_t* editor_tempo_value;
static lv_obj_t* editor_meter_in_fill;
static lv_obj_t* editor_meter_out_fill;
static lv_obj_t* editor_comp_row;            // la entrada y la salida del compresor del bloque
static lv_obj_t* editor_comp_in_fill;
static lv_obj_t* editor_comp_out_fill;
static lv_obj_t* editor_dyneq_row;           // la ganancia viva de cada banda de la Dynamic EQ
static lv_obj_t* editor_dyneq_fill[4];

// El portapapeles de bloques, como el de la app: el tipo, el ON/OFF, los cuatro parámetros, el EQ
// y la Dynamic EQ propios del bloque, su división de tempo y su unidad 4-Tap. Las capturas NAM y
// los IR no se copian: subirlos al pedal es del grupo B.
typedef struct
{
    uint8_t valid;
    uint8_t src;
    uint8_t block[6];
    uint8_t eq[OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t eq_valid;
    uint8_t dyneq[OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t dyneq_valid;
    uint8_t tempo_div;
    uint8_t mtap[22];
    uint8_t mtap_valid;
} OpenRigBlockClipboard;

static OpenRigBlockClipboard block_clipboard;

// La línea de tiempo del 4-Tap: los cuatro taps sobre una franja, como en la app. Arrastrar uno
// hacia los lados mueve su tiempo y hacia arriba o abajo su nivel.
#define OPENRIG_MTAP_AREA_X      26
#define OPENRIG_MTAP_AREA_Y      70
#define OPENRIG_MTAP_AREA_W      700
#define OPENRIG_MTAP_AREA_H      190
#define OPENRIG_MTAP_MARKER      18

static lv_obj_t* mtap_panel;
static lv_obj_t* mtap_area;
static lv_obj_t* mtap_marker[4];
static lv_obj_t* mtap_info_label;
static lv_obj_t* mtap_mode_label;
static uint8_t mtap_drag = 0xFF;           // el tap que se está arrastrando
static uint8_t mtap_unit;
static lv_obj_t* editor_note_label;
static lv_obj_t* toast_panel;
static lv_obj_t* toast_label;
static uint32_t toast_until_ms;
static lv_obj_t* rename_panel;
static lv_obj_t* rename_title;
static lv_obj_t* rename_text;
static lv_obj_t* rename_count;
static lv_obj_t* rename_case_label;
static lv_obj_t* rename_key_label[26];
static uint8_t rename_slot;
static uint8_t rename_upper = 1;
static lv_obj_t* save_panel;
static lv_obj_t* save_text;
static uint8_t save_slot;
static uint8_t name_ack_seen;
static uint8_t save_ack_seen;
static lv_obj_t* mic_panel;
static lv_obj_t* mic_title;
static lv_obj_t* mic_type_label[2];
static lv_obj_t* mic_angle_label[2];
static lv_obj_t* mic_phase_label;
static lv_obj_t* mic_mute_label[2];
static lv_obj_t* mic_slider[OPENRIG_UI_MIC_SLIDER_COUNT];
static lv_obj_t* mic_value_label[OPENRIG_UI_MIC_SLIDER_COUNT];
static uint8_t mic_slider_field[OPENRIG_UI_MIC_SLIDER_COUNT];
static uint8_t mic_bytes[OPENRIG_CAB_MIC_LENGTH];
static uint8_t mic_unit;
static uint8_t mic_dump_seen;
static lv_obj_t* mic_button;
static lv_obj_t* autosave_card;
static lv_obj_t* autosave_state_label;
static uint8_t autosave_requested;
static lv_obj_t* knob_panel;
static lv_obj_t* knob_list_panel;
static lv_obj_t* knob_list;
static lv_obj_t* knob_target_label[8];
static uint8_t knob_map[OPENRIG_KNOB_MAP_LENGTH];
static uint8_t knob_pick_knob;
static uint8_t knob_pick_layer;
static uint8_t knob_pick_block[160];
static uint8_t knob_pick_pidx[160];
static uint8_t knob_pick_index[160];
static uint8_t knob_pick_count;
static uint8_t knob_dump_seen;
static uint8_t knob_ack_seen;
static uint8_t knob_map_sent_valid;
static uint8_t knob_map_sent[OPENRIG_KNOB_MAP_LENGTH];
static uint8_t knob_map_retry;
static lv_obj_t* knob_card;
static lv_obj_t* knob_card_state;
static lv_obj_t* knob_lock_label;
static lv_obj_t* knob_map_label;
static lv_obj_t* knob_pedal_label;
static lv_obj_t* slot_panel;
static lv_obj_t* slot_panel_title;
static lv_obj_t* slot_panel_name;
static lv_obj_t* copy_panel;
static lv_obj_t* copy_panel_title;
static lv_obj_t* copy_slot_button[OPENRIG_PRESET_COUNT];
static lv_obj_t* clear_panel;
static lv_obj_t* clear_panel_text;
static uint8_t slot_action_slot;
static uint8_t copy_source_slot;
static uint8_t swap_pick;                 // el selector de slots está eligiendo con cuál intercambiar
static uint8_t rename_request_slot = 0xFF;     // the slot to rename, 0xFF = the one that plays
static uint8_t tone_ack_seen;

// Los dos bytes del tono que la placa no editaba: los flags (byte 4) y las extensiones de la reverb
// (byte 7). Bits, nombres y versiones salen de TonexFxToneCfg (pod-midi) y del panel de la app, en
// la etiqueta fijada de OpenRig.
#define OPENRIG_TONE_FLAGS_INDEX      4
#define OPENRIG_TONE_REV_EXT_INDEX    7
#define OPENRIG_TONE_FLAG_KILL_DRY    0x01U   // el delay se queda con el 100 % de señal
#define OPENRIG_TONE_FLAG_GATE_SC     0x02U   // el gate se abre con la guitarra, no con el bloque
#define OPENRIG_TONE_EQ_LO_SLOPE_SH   2U      // bits 2..3: la pendiente del corte grave del EQ
#define OPENRIG_TONE_EQ_HI_SLOPE_SH   4U      // bits 4..5: la pendiente del corte agudo del EQ
#define OPENRIG_TONE_FLAG_NO_HISS     0x40U   // bit a cero = Hiss Guard en ON (fw 1.3.77+)

// The advanced settings of the preset, one group each.
enum
{
    OPENRIG_ADV_EQ = 0,        // the 10-band EQ
    OPENRIG_ADV_MTAP = 1,      // the 4-Tap of the delays
    OPENRIG_ADV_DYNEQ = 2,     // the Dynamic EQ
    OPENRIG_ADV_EQ_CUT = 3,    // the EQ cuts
    OPENRIG_ADV_NAM_CAL = 4,   // the NAM calibration
    OPENRIG_ADV_TONE = 5,      // the tone of the delay and the reverb
    OPENRIG_ADV_EXT_CFG = 6,   // el ciclo extendido del footswitch (0x34): 22 bytes
    OPENRIG_ADV_GROUP_COUNT = 7
};

// How a value is shown.
enum
{
    OPENRIG_ADV_RAW = 0,
    OPENRIG_ADV_FREQ,
    OPENRIG_ADV_DB,
    OPENRIG_ADV_DB24,
    OPENRIG_ADV_Q,
    OPENRIG_ADV_PCT,
    OPENRIG_ADV_PAN,
    OPENRIG_ADV_DB10,
    OPENRIG_ADV_TIME,
    OPENRIG_ADV_THR,
    OPENRIG_ADV_ATT,
    OPENRIG_ADV_REL,
    OPENRIG_ADV_TONE_LO,
    OPENRIG_ADV_TONE_HI,
    OPENRIG_ADV_EQ_LO,       // corte grave del EQ, en Hz
    OPENRIG_ADV_EQ_HI,       // corte agudo del EQ, en Hz
    OPENRIG_ADV_BAND_ON,     // un bit: la banda de la Dynamic EQ está en ON
    OPENRIG_ADV_KNEE,        // 0..63: la rodilla de la banda, 1,0 + 0,5 x valor dB
    OPENRIG_ADV_EXT_COUNT,   // 2..16: cuántos slots entran en el ciclo extendido
    OPENRIG_ADV_LED_MODE,    // 0..4: qué hacen los LEDs en el ciclo extendido
    OPENRIG_ADV_TAP_LEVEL,   // 0..127: el nivel de un tap del 4-Tap; 0 = silenciado
    OPENRIG_ADV_CHOICE,      // opciones de un ajuste del tono (bits de su byte)
    OPENRIG_ADV_MOTION       // el movimiento del Freeze: 0 = el de fábrica (25 %)
};

typedef struct
{
    uint8_t group;
    uint8_t offset;      // the byte in the group's buffer
    uint8_t width;       // 1 or 2 bytes
    uint8_t kind;
    uint16_t max;        // the slider's maximum
    uint8_t extra;       // the block (the EQ cuts) or the unit (the 4-Tap)
    char name[24];       // copia: quien la crea la escribe en un búfer local
    uint8_t shift;       // una fila puede tocar solo unos bits de su byte
    uint8_t mask;
} OpenRigAdvRow;

static uint8_t adv_buffer[OPENRIG_ADV_GROUP_COUNT][48];
// El ciclo extendido del footswitch que la placa tiene puesto (0x34 no se lee del pedal): los
// valores por defecto son los de la app: 4 slots, LEDs «1 de 4 + color de banco», verde/rojo/azul/
// amarillo y los 16 slots en orden.
static uint8_t ext_cfg[22] = { 4, 1, 0, 2, 1, 3, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
static OpenRigAdvRow adv_rows[64];
static uint8_t adv_row_count;
static uint8_t adv_block;
static uint8_t adv_ack_seen;
static uint8_t adv_only_cuts;
static lv_obj_t* adv_button;
static lv_obj_t* adv_dual_button;           // el preset «Dual Delay» de un delay 4-Tap
static lv_obj_t* adv_preset_button[3];      // los tres presets de arranque de la Dynamic EQ
static lv_obj_t* adv_timeline_button;       // la línea de tiempo de un delay 4-Tap
static lv_obj_t* adv_panel;

// The EQ panel: one fader per band, the length of the screen.
#define OPENRIG_EQ_FADERS       10
#define OPENRIG_EQ_AREA_X        20
#define OPENRIG_EQ_AREA_Y        64
#define OPENRIG_EQ_AREA_W        712
#define OPENRIG_EQ_AREA_H        214
#define OPENRIG_EQ_KNOB_W        34
#define OPENRIG_EQ_KNOB_H        20

static lv_obj_t* eq_panel;
static lv_obj_t* eq_panel_title;
static lv_obj_t* eq_curve_line;
static lv_obj_t* eq_track[OPENRIG_EQ_FADERS];
static lv_obj_t* eq_knob[OPENRIG_EQ_FADERS];
static lv_obj_t* eq_caption[OPENRIG_EQ_FADERS];
static lv_obj_t* eq_band_caption;
static lv_obj_t* eq_freq_slider;
static lv_obj_t* eq_q_slider;
static lv_obj_t* eq_gain_slider;
static lv_obj_t* eq_freq_value;
static lv_obj_t* eq_q_value;
static lv_obj_t* eq_gain_value;
static uint8_t eq_band_count;
static uint8_t eq_block;
static uint8_t eq_band;
static uint8_t eq_drag_band = 0xFF;      // el nodo que se está arrastrando

// El espectro vivo del bloque del EQ (0x53 → 0x7A): 64 bandas de 20 Hz a 20 kHz; cada byte va de
// -96 dBFS (0) a 0 dBFS (127). La entrada, tenue, y la salida, viva, detrás de la curva. La caída
// y el rango son los de la app.
#define OPENRIG_EQ_SPECTRUM_TOP_DB      0.0f
#define OPENRIG_EQ_SPECTRUM_BOTTOM_DB  -84.0f
#define OPENRIG_EQ_SPECTRUM_FALL_DB_S   36.0f
#define OPENRIG_EQ_SPECTRUM_RANGE_DB    96.0f

static lv_obj_t* eq_spectrum_in_line;
static lv_obj_t* eq_spectrum_out_line;
static lv_obj_t* eq_spectrum_button;
static lv_obj_t* eq_spectrum_label;
static uint8_t eq_spectrum_mode = 3;         // 0 off, 1 la entrada, 2 la salida, 3 las dos
static lv_point_t eq_spectrum_in_points[OPENRIG_SPECTRUM_BANDS];
static lv_point_t eq_spectrum_out_points[OPENRIG_SPECTRUM_BANDS];
static float eq_spectrum_in_db[OPENRIG_SPECTRUM_BANDS];
static float eq_spectrum_out_db[OPENRIG_SPECTRUM_BANDS];
static uint8_t eq_spectrum_count = 0xFF;
static uint8_t eq_spectrum_live;
static uint32_t eq_spectrum_last_ms;
static lv_obj_t* adv_panel_title;
static lv_obj_t* adv_list;
static lv_obj_t* adv_slider[64];
static lv_obj_t* adv_value[64];
static uint8_t slot_ack_seen;
static uint8_t slot_clear_seen;
static lv_obj_t* type_panel;
static lv_obj_t* type_title;
static lv_obj_t* type_list[3];
static lv_obj_t* type_row[3][OPENRIG_UI_TYPE_ROWS];
static OpenRigTypeContext type_context[3][OPENRIG_UI_TYPE_ROWS];
static uint8_t type_count[3];
static uint8_t type_result_seen;

static void openrig_ui_type_clear(void);
static void openrig_ui_type_build(void);
static char editor_note[40];
static uint32_t editor_note_ms;
static lv_obj_t* block_editor_panel;
static lv_obj_t* block_editor_title;
static lv_obj_t* block_editor_parameter_label[OPENRIG_BLOCK_PARAMETER_COUNT];
static lv_obj_t* block_editor_slider[OPENRIG_BLOCK_PARAMETER_COUNT];
static lv_obj_t* tuner_panel;
static lv_obj_t* tuner_note_label;
static lv_obj_t* tuner_cents_label;
static lv_obj_t* tuner_needle;
static uint32_t last_refresh_ms;
static uint8_t initialized;
static uint8_t current_view;
static uint8_t editor_block;
static uint8_t ui_updating;
static uint8_t blocks_request_sent;
static uint8_t parameters_request_sent;

static uint8_t preset_slot_context[OPENRIG_PRESET_COUNT];
static enum OpenRigView view_context[OPENRIG_UI_VIEW_COUNT];
static OpenRigBlockContext block_context[OPENRIG_BLOCK_COUNT];
static OpenRigSliderContext global_slider_context[OPENRIG_UI_GLOBAL_SLIDER_COUNT];
static uint8_t global_toggle_context[OPENRIG_UI_GLOBAL_TOGGLE_COUNT];
static OpenRigSliderContext pedal_slider_context[OPENRIG_UI_PEDAL_CONTROL_COUNT];
static uint8_t pedal_toggle_context[OPENRIG_UI_PEDAL_CONTROL_COUNT];
static OpenRigSliderContext split_slider_context[OPENRIG_UI_SPLIT_SLIDER_COUNT];
static uint8_t split_toggle_context[3];
static uint8_t loop_context[OPENRIG_UI_LOOP_COUNT];
static OpenRigSliderContext looper_slider_context[OPENRIG_UI_LOOP_SETTING_COUNT];
static OpenRigSliderContext editor_slider_context[OPENRIG_BLOCK_PARAMETER_COUNT];
static char editor_parameter_name[OPENRIG_BLOCK_PARAMETER_COUNT][32];
// Qué mide cada perilla del bloque abierto. En las de pocas posiciones el slider va por posición, no por byte.
static OpenRigUnit editor_unit[OPENRIG_BLOCK_PARAMETER_COUNT];
static OpenRigControl* editor_control[OPENRIG_BLOCK_PARAMETER_COUNT];
static OpenRigControl* editor_tempo_control;
static OpenRigControl* editor_lane_control;
static OpenRigControl* adv_control[64];
static OpenRigControl* pedal_control[OPENRIG_UI_PEDAL_CONTROL_COUNT];

static OpenRigStatus shown;
static uint8_t shown_valid;

static uint32_t openrig_ui_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000U);
}

static lv_obj_t* openrig_ui_label(lv_obj_t* parent, const lv_font_t* font, uint32_t color,
                                  lv_coord_t x, lv_coord_t y, lv_coord_t width, lv_text_align_t align)
{
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_align(label, align, LV_PART_MAIN);
    lv_label_set_text(label, "");
    return label;
}

static void openrig_ui_set_text_if_changed(lv_obj_t* label, const char* text)
{
    if (strcmp(lv_label_get_text(label), text) != 0)
        lv_label_set_text(label, text);
}

static lv_obj_t* openrig_ui_box(lv_obj_t* parent, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                                lv_coord_t height, uint32_t color, lv_coord_t radius)
{
    lv_obj_t* box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, width, height);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(box, radius, LV_PART_MAIN);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return box;
}

// Amplia el area de toque de lo que mida menos de 44 px, sin mover nada en pantalla. Se llama al
// terminar de crear la interfaz y al rehacer una lista.
static void openrig_ui_touch_pad(lv_obj_t* object)
{
    for (uint32_t index = 0; index < lv_obj_get_child_cnt(object); index++)
        openrig_ui_touch_pad(lv_obj_get_child(object, index));
    if (!lv_obj_has_flag(object, LV_OBJ_FLAG_CLICKABLE) || (object->spec_attr == NULL) ||
        (object->spec_attr->event_dsc_cnt == 0))
        return;
    lv_obj_update_layout(object);
    const lv_coord_t side = LV_MIN(lv_obj_get_width(object), lv_obj_get_height(object));
    const lv_coord_t pad = (OPENRIG_UI_TOUCH_MIN - side + 1) / 2;
    if (pad > object->spec_attr->ext_click_pad)
        lv_obj_set_ext_click_area(object, pad);
}

static void openrig_ui_set_card_style(lv_obj_t* card, uint8_t active, uint8_t empty)
{
    uint32_t color = empty ? OPENRIG_UI_COLOR_EMPTY :
                     (active ? OPENRIG_UI_COLOR_ON : OPENRIG_UI_COLOR_OFF);
    lv_obj_set_style_bg_color(card, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_border_width(card, active ? 2 : 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card,
                                  lv_color_hex(active ? OPENRIG_UI_COLOR_IN_TUNE : OPENRIG_UI_COLOR_PANEL),
                                  LV_PART_MAIN);
}

static void openrig_ui_refresh_tuner(const OpenRigStatus* status);
static void openrig_ui_show_view(enum OpenRigView view);
static void openrig_ui_tuner_tapped(lv_event_t* event);
static void openrig_ui_toast(const char* text);
static const char* openrig_ui_reset_reason(void);
static void openrig_ui_rename_event(lv_event_t* event);
static void openrig_ui_adv_menu_event(lv_event_t* event);
static void openrig_ui_adv_dyneq_preset_event(lv_event_t* event);
static void openrig_ui_block_copy_event(lv_event_t* event);
static void openrig_ui_block_paste_event(lv_event_t* event);
static void openrig_ui_mtap_open_event(lv_event_t* event);
static void openrig_ui_mtap_area_event(lv_event_t* event);
static void openrig_ui_mtap_close_event(lv_event_t* event);
static void openrig_ui_fav_row_event(lv_event_t* event);
static void openrig_ui_fav_open_event(lv_event_t* event);
static void openrig_ui_adv_rows(uint8_t block);
static void openrig_ui_eq_open(uint8_t block, const char* title);
static void openrig_ui_midi_open_event(lv_event_t* event);
static void openrig_ui_midi_slider_event(lv_event_t* event);
static void openrig_ui_midi_delete_event(lv_event_t* event);
static void openrig_ui_midi_mode_event(lv_event_t* event);
static uint8_t openrig_ui_midi_mode_mask(uint8_t action);
static uint8_t openrig_ui_midi_mode(uint8_t index, uint8_t action, uint8_t mask);
static const char* openrig_ui_midi_mode_text(uint8_t mode, uint8_t mask);
static void openrig_ui_midi_rows(void);
static void openrig_ui_history_update(const OpenRigStatus* status);
static void openrig_ui_saved_update(const OpenRigStatus* status);

static const OpenRigCategoryStyle* openrig_ui_category(uint8_t category)
{
    for (size_t index = 0; index < (sizeof(category_style) / sizeof(category_style[0])); index++)
    {
        if (category_style[index].category == category)
            return &category_style[index];
    }
    return &unknown_category_style;
}

static lv_obj_t* openrig_ui_icon(lv_obj_t* parent, const lv_img_dsc_t* image, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t* icon = lv_img_create(parent);
    lv_img_set_src(icon, image);
    lv_obj_set_pos(icon, x, y);
    lv_obj_set_style_img_recolor_opa(icon, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_img_recolor(icon, lv_color_hex(OPENRIG_UI_COLOR_ICON_OFF), LV_PART_MAIN);
    lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    return icon;
}

// On: tinted card, category-coloured border and icon. Off: neutral card and dimmed icon.
static void openrig_ui_style_block(lv_obj_t* card, lv_obj_t* icon, const OpenRigCategoryStyle* style,
                                   uint8_t on)
{
    lv_color_t accent = lv_color_hex(style->color);
    lv_color_t base = lv_color_hex(OPENRIG_UI_COLOR_OFF);

    lv_obj_set_style_bg_color(card, on ? lv_color_mix(accent, base, 56) : base, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, on ? 2 : 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, on ? accent : lv_color_hex(OPENRIG_UI_COLOR_LINE), LV_PART_MAIN);
    lv_obj_set_style_img_recolor(icon, on ? accent : lv_color_hex(OPENRIG_UI_COLOR_ICON_OFF),
                                 LV_PART_MAIN);
}

// Wraps text onto at most two lines of a fixed two-line label and centres a single line
// vertically. Padding is set before the text because LVGL places "..." using the content
// height at the moment the text is set.
static void openrig_ui_set_wrapped_text(lv_obj_t* label, const lv_font_t* font, lv_coord_t width,
                                        const char* text)
{
    lv_coord_t line_height = lv_font_get_line_height(font);
    lv_point_t size;

    if (strcmp(lv_label_get_text(label), text) == 0)
        return;
    lv_txt_get_size(&size, text, font, 0, 0, width, LV_TEXT_FLAG_NONE);
    lv_obj_set_style_pad_top(label, (size.y <= line_height) ? (line_height / 2) : 0, LV_PART_MAIN);
    lv_label_set_text(label, text);
}

static lv_obj_t* openrig_ui_wrapped_label(lv_obj_t* parent, const lv_font_t* font, uint32_t color,
                                          lv_coord_t x, lv_coord_t y, lv_coord_t width,
                                          lv_text_align_t align)
{
    lv_obj_t* label = openrig_ui_label(parent, font, color, x, y, width, align);
    lv_obj_set_height(label, 2 * lv_font_get_line_height(font));
    return label;
}

// El panel del Wi-Fi: estado, red, clave y dirección.
static lv_obj_t* wifi_panel;
static lv_obj_t* wifi_info_label;
static lv_obj_t* wifi_toggle_label;
static uint32_t wifi_refresh_ms;

static void openrig_ui_refresh_wifi(uint32_t now)
{
    net_info_t info;
    char text[220];

    if (lv_obj_has_flag(wifi_panel, LV_OBJ_FLAG_HIDDEN) || ((now - wifi_refresh_ms) < 500))
        return;
    wifi_refresh_ms = now;
    net_get(&info);
    if (info.state == NET_HOTSPOT)
        snprintf(text, sizeof(text), "Join this network from your phone\n\nNetwork:  %s\nPassword:  %s\n"
                 "Page:  http://%s", info.name, info.pass, info.ip);
    else if (info.state == NET_HOME)
        snprintf(text, sizeof(text), "Connected to %s\n\nPage:  http://%s  or  http://tonex.local",
                 info.name, info.ip);
    else
        snprintf(text, sizeof(text), "%s", info.state == NET_STARTING ? "Starting..." : "WiFi is off");
    lv_label_set_text(wifi_info_label, text);
    lv_label_set_text(wifi_toggle_label, net_wanted() ? "TURN OFF" : "TURN ON");
}

static void openrig_ui_wifi_show_event(lv_event_t* event)
{
    if (lv_event_get_user_data(event) != NULL)
        lv_obj_clear_flag(wifi_panel, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(wifi_panel, LV_OBJ_FLAG_HIDDEN);
    wifi_refresh_ms = 0;
}

static void openrig_ui_wifi_toggle_event(lv_event_t* event)
{
    (void)event;
    net_on(!net_wanted());
    wifi_refresh_ms = 0;
}

// Mantener pulsado: un toque suelto en mitad de un concierto no debe reiniciar la placa.
static void openrig_ui_songs_event(lv_event_t* event)
{
    (void)event;
    openrig_mode_switch(OPENRIG_MODE_SONGS);
}

static void openrig_ui_create_wifi(lv_obj_t* screen)
{
    lv_obj_t* button;

    wifi_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(wifi_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(wifi_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(wifi_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(wifi_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 400,
                                       LV_TEXT_ALIGN_LEFT), "WIFI");
    button = openrig_ui_box(wifi_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_wifi_show_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");
    wifi_info_label = openrig_ui_label(wifi_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 84, 704,
                                       LV_TEXT_ALIGN_LEFT);
    lv_label_set_long_mode(wifi_info_label, LV_LABEL_LONG_WRAP);
    button = openrig_ui_box(wifi_panel, 24, 296, 200, 56, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_wifi_toggle_event, LV_EVENT_CLICKED, NULL);
    wifi_toggle_label = openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 16, 200,
                                         LV_TEXT_ALIGN_CENTER);
    lv_obj_add_flag(wifi_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_show_global_page(void)
{
    if (global_page)
    {
        lv_obj_add_flag(global_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(pedal_panel, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_clear_flag(global_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(pedal_panel, LV_OBJ_FLAG_HIDDEN);
    }
}

static void openrig_ui_show_view(enum OpenRigView view)
{
    lv_obj_t* panels[OPENRIG_UI_VIEW_COUNT] =
    {
        stage_panel, preset_panel, blocks_panel, global_panel, looper_panel
    };

    if ((view >= OPENRIG_UI_VIEW_COUNT) || (current_view == view))
        return;

    current_view = view;
    openrig_control_close_popup();
    // The block editor is a modal overlay on Blocks; leaving the view closes it.
    lv_obj_add_flag(block_editor_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(split_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(type_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(knob_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(knob_list_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(copy_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(clear_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(adv_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(wifi_panel, LV_OBJ_FLAG_HIDDEN);
    openrig_usb_request_spectrum(OPENRIG_SPECTRUM_OFF);
    chain_move_mode = 0;
    chain_move_valid = 0;
    for (uint8_t index = 0; index < OPENRIG_UI_VIEW_COUNT; index++)
    {
        if (index == OPENRIG_VIEW_GLOBAL)
        {
            // Global has two pages; its panels are shown by openrig_ui_show_global_page.
            if (view != OPENRIG_VIEW_GLOBAL)
            {
                lv_obj_add_flag(global_panel, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(pedal_panel, LV_OBJ_FLAG_HIDDEN);
            }
        }
        else if (index == (uint8_t)view)
            lv_obj_clear_flag(panels[index], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(panels[index], LV_OBJ_FLAG_HIDDEN);

        lv_obj_set_style_bg_color(nav_button[index],
                                  lv_color_hex(index == (uint8_t)view ?
                                               OPENRIG_UI_COLOR_NAV_ACTIVE : OPENRIG_UI_COLOR_PANEL),
                                  LV_PART_MAIN);
        lv_obj_set_style_border_width(nav_button[index], index == (uint8_t)view ? 3 : 0, LV_PART_MAIN);
        lv_obj_set_style_text_color(nav_label[index],
                                    lv_color_hex(index == (uint8_t)view ?
                                                 OPENRIG_UI_COLOR_ACCENT : OPENRIG_UI_COLOR_MUTED),
                                    LV_PART_MAIN);
    }

    if (view == OPENRIG_VIEW_BLOCKS)
        blocks_request_sent = 0;
    else if (view == OPENRIG_VIEW_GLOBAL)
    {
        parameters_request_sent = 0;
        openrig_ui_show_global_page();
    }
    else if (view == OPENRIG_VIEW_LOOPER)
        looper_poll_valid = 0;     // ask for the state at once
}

static void openrig_ui_nav_event(lv_event_t* event)
{
    enum OpenRigView* view = lv_event_get_user_data(event);
    openrig_ui_show_view(*view);
}

static void openrig_ui_preset_event(lv_event_t* event)
{
    uint8_t* slot = lv_event_get_user_data(event);
    uint8_t preset_slot = *slot;

    if (shown_valid && shown.presets_known &&
        ((shown.preset[preset_slot].flags & 1U) != 0))
        openrig_usb_select_preset(preset_slot);
}

// Holding a preset opens what can be done with it.
static void openrig_ui_preset_long_event(lv_event_t* event)
{
    uint8_t* slot = lv_event_get_user_data(event);
    char title[48];

    slot_action_slot = *slot;
    snprintf(title, sizeof(title), "PRESET %02u", (unsigned)slot_action_slot + 1);
    lv_label_set_text(slot_panel_title, title);
    lv_label_set_text(slot_panel_name, (shown_valid && shown.presets_known &&
                                        (shown.preset[slot_action_slot].name[0] != 0)) ?
                                       shown.preset[slot_action_slot].name : "(unnamed)");
    lv_obj_clear_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(slot_panel);
}

static void openrig_ui_slot_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_slot_rename_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);
    rename_request_slot = slot_action_slot;
    openrig_ui_rename_event(event);
}

static void openrig_ui_slot_copy_event(lv_event_t* event)
{
    char title[48];

    (void)event;
    copy_source_slot = slot_action_slot;
    swap_pick = 0;
    snprintf(title, sizeof(title), "COPY PRESET %02u TO", (unsigned)copy_source_slot + 1);
    lv_label_set_text(copy_panel_title, title);
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(copy_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(copy_panel);
}

static void openrig_ui_slot_swap_event(lv_event_t* event)
{
    char title[48];

    (void)event;
    copy_source_slot = slot_action_slot;
    swap_pick = 1;
    snprintf(title, sizeof(title), "SWAP PRESET %02u WITH", (unsigned)copy_source_slot + 1);
    lv_label_set_text(copy_panel_title, title);
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(copy_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(copy_panel);
}

static void openrig_ui_copy_slot_event(lv_event_t* event)
{
    uint8_t* slot = lv_event_get_user_data(event);

    lv_obj_add_flag(copy_panel, LV_OBJ_FLAG_HIDDEN);
    if (swap_pick)
    {
        swap_pick = 0;
        if (*slot != copy_source_slot)
            openrig_usb_swap_slots(copy_source_slot, *slot);
        openrig_ui_toast("Swapping the presets...");
        return;
    }
    openrig_usb_copy_slot(copy_source_slot, *slot);
    openrig_ui_toast("Copying the preset...");
}

static void openrig_ui_copy_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(copy_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_slot_clear_event(lv_event_t* event)
{
    char text[96];

    (void)event;
    snprintf(text, sizeof(text), "Empty preset %02u? It cannot be undone.",
             (unsigned)slot_action_slot + 1);
    lv_label_set_text(clear_panel_text, text);
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(clear_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(clear_panel);
}

static void openrig_ui_clear_confirm_event(lv_event_t* event)
{
    (void)event;
    openrig_usb_clear_slot(slot_action_slot);
    lv_obj_add_flag(clear_panel, LV_OBJ_FLAG_HIDDEN);
    openrig_ui_toast("Emptying the preset...");
}

static void openrig_ui_clear_cancel_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(clear_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_block_event(lv_event_t* event)
{
    OpenRigBlockContext* context = lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);
    uint8_t block;

    if (!shown_valid || !shown.blocks_known)
        return;
    // Cards are laid out in signal-chain order; resolve the card position to its block id.
    block = shown.chain_order[context->id];

    if (code == LV_EVENT_PRESSED)
    {
        context->long_pressed = 0;
    }
    else if (code == LV_EVENT_LONG_PRESSED)
    {
        if (chain_move_mode)
            return;     // move mode only selects; nothing opens
        context->long_pressed = 1;
        editor_block = block;
        // Remember what the block has now, to undo the changes the user makes.
        for (uint8_t index = 0; index < OPENRIG_BLOCK_PARAMETER_COUNT; index++)
            last_block_param[editor_block][index] = shown.block[editor_block].parameter[index];
        // Ask the pedal for the live state: the editor must show what is playing now, saved or not.
        openrig_usb_request_state();
        type_result_seen = shown.type_result_count;      // only answers from now on
        editor_note[0] = 0;
        lv_obj_clear_flag(block_editor_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(block_editor_panel);
    }
    else if ((code == LV_EVENT_CLICKED) && !context->long_pressed)
    {
        if (chain_move_mode)
        {
            chain_move_block = block;
            chain_move_valid = 1;
            return;
        }
        if (shown_valid && (block < OPENRIG_BLOCK_COUNT))
        // El deshacer ya no guarda el cambio: lo guarda la historia de fotos del estado.
        openrig_usb_toggle_block_enabled(block);
    }
}

// Cuál de los dos lados del A/B suena, al tocar el botón: la primera vez se toma la referencia, y
// después cada toque cambia de lado y guarda lo que había en el otro. El estado vive en la capa
// USB, para que un control MIDI también lo pueda disparar.
static void openrig_ui_ab_event(lv_event_t* event)
{
    const uint8_t result = openrig_usb_ab_toggle();

    (void)event;
    if (result == 0)
        openrig_ui_toast("A/B: reference taken. Change the tone and press again to compare.");
    else
        openrig_ui_toast((result == 1) ? "A/B: listening to reference B" : "A/B: listening to live A");
}

static void openrig_ui_undo_event(lv_event_t* event)
{
    (void)event;
    if ((history_pos == 0) || openrig_usb_restoring())
    {
        openrig_ui_toast("Nothing to undo");
        return;
    }
    history_pos--;
    openrig_usb_restore(&history[history_pos]);
    openrig_ui_toast("Undo");
}

static void openrig_ui_redo_event(lv_event_t* event)
{
    (void)event;
    if ((history_pos + 1 >= history_count) || openrig_usb_restoring())
    {
        openrig_ui_toast("Nothing to redo");
        return;
    }
    history_pos++;
    openrig_usb_restore(&history[history_pos]);
    openrig_ui_toast("Redo");
}

// La historia del estado: cada volcado con cambios apila una foto. Lo que llega mientras se reescribe
// no se apila, y lo que coincide con la foto en la que está la historia tampoco (así el rehacer sigue).
static void openrig_ui_history_update(const OpenRigStatus* status)
{
    if (!status->connected || (status->hello_status != OPENRIG_HELLO_OK) || !status->state_known)
        return;
    if (openrig_usb_restoring())
    {
        history_seen_count = status->state_count;
        return;
    }
    if (status->active_slot != history_slot)
    {
        // Otro preset: la historia empieza de cero con lo que suena, y el A/B se olvida.
        openrig_usb_capture(&history[0]);
        history_slot = status->active_slot;
        history_count = 1;
        history_pos = 0;
        history_seen_count = status->state_count;
        openrig_usb_ab_reset();
        return;
    }
    if (status->state_count == history_seen_count)
        return;
    history_seen_count = status->state_count;
    openrig_usb_capture(&snapshot_now);
    if ((history_count > 0) && (memcmp(&snapshot_now, &history[history_pos], sizeof(snapshot_now)) == 0))
        return;
    if (history_pos + 1 >= OPENRIG_UI_HISTORY)
    {
        memmove(&history[0], &history[1], sizeof(history[0]) * (OPENRIG_UI_HISTORY - 1));
        history_pos = OPENRIG_UI_HISTORY - 1;
    }
    history_pos++;
    history[history_pos] = snapshot_now;
    history_count = history_pos + 1;
    openrig_ui_mark_draft(status->active_slot);
    // El borrador de la placa: solo cuando el preset tiene cambios sin guardar, y no más de una
    // vez cada 10 s (escribir en la NVS frena la pantalla, y la sesión ya va cargada).
    if (preset_draft[status->active_slot] &&
        (!draft_written || (memcmp(&snapshot_now, &draft_snapshot, sizeof(snapshot_now)) != 0)))
    {
        const uint32_t now = openrig_ui_now_ms();

        if ((now - draft_last_ms) > 10000U)
        {
            draft_last_ms = now;
            draft_snapshot = snapshot_now;
            draft_written = 1;
            openrig_draft_save(status->active_slot, &draft_snapshot);
        }
    }
}

// La foto del preset guardado, para marcar lo que no está guardado.
static void openrig_ui_saved_update(const OpenRigStatus* status)
{
    if (!status->connected || (status->hello_status != OPENRIG_HELLO_OK))
        return;
    // Al cambiar de preset: ¿hay un borrador de la placa que no sea lo que suena?
    if (status->state_known && (status->active_slot != draft_checked_slot))
    {
        draft_checked_slot = status->active_slot;
        draft_ready = 0;
        draft_written = 0;
        if (openrig_draft_load(status->active_slot, &draft_snapshot))
        {
            draft_written = 1;
            openrig_usb_capture(&ui_snapshot);
            draft_ready = (uint8_t)(memcmp(&ui_snapshot, &draft_snapshot, sizeof(ui_snapshot)) != 0);
            if (!draft_ready)
                openrig_draft_clear(status->active_slot);   // el borrador es lo mismo que suena
        }
        if (draft_button != NULL)
        {
            if (draft_ready)
                lv_obj_clear_flag(draft_button, LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(draft_button, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (status->active_slot != saved_requested_slot)
    {
        saved_requested_slot = status->active_slot;
        saved_ready = 0;
        openrig_usb_read_saved(status->active_slot);
        return;
    }
    if (!saved_ready && openrig_usb_saved(status->active_slot, &saved_snapshot))
        saved_ready = 1;
}

// Los bytes guardados de un grupo de ajustes, o NULL si no hay foto del preset guardado o el
// grupo no va en el preset (el ciclo extendido del footswitch).
static const uint8_t* openrig_ui_saved_adv_bytes(uint8_t group)
{
    if (!saved_ready)
        return NULL;
    switch (group)
    {
        case OPENRIG_ADV_EQ:      return saved_snapshot.eq_ext;
        case OPENRIG_ADV_MTAP:    return saved_snapshot.mtap;
        case OPENRIG_ADV_DYNEQ:   return saved_snapshot.dyneq;
        case OPENRIG_ADV_EQ_CUT:  return saved_snapshot.eq_cut;
        case OPENRIG_ADV_NAM_CAL: return saved_snapshot.nam_cal;
        case OPENRIG_ADV_TONE:    return saved_snapshot.fx_tone;
        default:                  return NULL;
    }
}

// ¿Difiere de lo guardado este ajuste de un panel de ajustes?
static uint8_t openrig_ui_unsaved_adv(uint8_t group, uint8_t offset, uint8_t width)
{
    const uint8_t* saved = openrig_ui_saved_adv_bytes(group);

    if (saved == NULL)
        return 0;
    return (uint8_t)(memcmp(&adv_buffer[group][offset], &saved[offset], width) != 0);
}

// El tipo de un bloque, como lo guarda la foto (la misma regla que la sesión).
static uint8_t openrig_ui_block_type(uint8_t block)
{
    const uint8_t category = shown.block[block].category;

    return (uint8_t)((category < 16U) ? (((category & 0x0FU) << 3) | (shown.block[block].model & 7U)) :
                                       (shown.block[block].model & 0x7FU));
}

static uint8_t openrig_ui_unsaved_block_param(uint8_t block, uint8_t index)
{
    if (!saved_ready || (block >= OPENRIG_BLOCK_COUNT))
        return 0;
    return (uint8_t)(shown.block[block].parameter[index] != saved_snapshot.blocks[block][2 + index]);
}

static uint8_t openrig_ui_unsaved_block(uint8_t block)
{
    if (!saved_ready || (block >= OPENRIG_BLOCK_COUNT))
        return 0;
    return (uint8_t)(((shown.block[block].flags & 1U) != saved_snapshot.blocks[block][0]) ||
                     (openrig_ui_block_type(block) != saved_snapshot.blocks[block][1]) ||
                     openrig_ui_unsaved_block_param(block, 0) || openrig_ui_unsaved_block_param(block, 1) ||
                     openrig_ui_unsaved_block_param(block, 2) || openrig_ui_unsaved_block_param(block, 3));
}

static uint8_t openrig_ui_unsaved_eq_band(uint8_t band)
{
    if (!saved_ready || (band >= OPENRIG_EQ_FADERS))
        return 0;
    return (uint8_t)(memcmp(&adv_buffer[OPENRIG_ADV_EQ][band * 3], &saved_snapshot.eq_ext[band * 3], 3) != 0);
}

static unsigned openrig_ui_percent(uint8_t value)
{
    return ((unsigned)value * 100U) / 127U;
}

static void openrig_ui_format_global(char* text, size_t size, uint8_t index, uint8_t value)
{
    int tenths;

    switch (global_slider_def[index].format)
    {
        case OPENRIG_FORMAT_INPUT_TRIM:
            // OpenRig maps 0..64..127 to -15..0..+15 dB.
            tenths = (value <= 64) ? (((int)value - 64) * 150) / 64 : (((int)value - 64) * 150) / 63;
            snprintf(text, size, "%c%d.%d dB", tenths < 0 ? '-' : '+', abs(tenths) / 10, abs(tenths) % 10);
            break;

        case OPENRIG_FORMAT_LIMITER_CEILING:
            // 0..127 maps to -12.7..0.0 dBFS in 0.1 dB steps.
            tenths = 127 - (int)value;
            snprintf(text, size, "%s%d.%d dBFS", tenths ? "-" : "", tenths / 10, tenths % 10);
            break;

        default:
            snprintf(text, size, "%u%%", openrig_ui_percent(value));
            break;
    }
}

static void openrig_ui_midi_learn_start(uint8_t action, uint8_t arg0, uint8_t arg1, const char* what);
static void openrig_ui_bt_open_event(lv_event_t* event);

// Long press on a Global card: the next control played will move that pedal parameter.
static void openrig_ui_global_learn_event(lv_event_t* event)
{
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    if (index < OPENRIG_UI_GLOBAL_SLIDER_COUNT)
        openrig_ui_midi_learn_start(7, global_slider_def[index].parameter, 0,
                                    global_slider_def[index].name);
}

// The LEARN button of a preset: the next control played will select it.
static void openrig_ui_slot_learn_event(lv_event_t* event)
{
    char text[24];

    (void)event;
    snprintf(text, sizeof(text), "preset %u", (unsigned)slot_action_slot + 1);
    openrig_ui_midi_learn_start(1, slot_action_slot, 0, text);
}

// Long press on a parameter card: the next control played will move that parameter.
static void openrig_ui_param_learn_event(lv_event_t* event)
{
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    if (index < OPENRIG_BLOCK_PARAMETER_COUNT)
        openrig_ui_midi_learn_start(6, editor_block, index, editor_parameter_name[index]);
}

static void openrig_ui_slider_event(lv_event_t* event)
{
    OpenRigSliderContext* context = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t* slider = lv_event_get_target(event);
    uint8_t value;
    char text[64];

    if (ui_updating)
        return;

    if (context->kind == OPENRIG_SLIDER_BLOCK)
    {
        if (code == LV_EVENT_PRESSED)
        {
            // The value before the gesture, to undo it later.
            context->old_value = last_block_param[editor_block][context->id];
            return;
        }
        if (code == LV_EVENT_RELEASED)
        {
            value = openrig_units_step_byte(editor_unit[context->id], (uint8_t)lv_slider_get_value(slider));
            if (value != context->old_value)
            {
                last_block_param[editor_block][context->id] = value;
            }
            return;
        }
        if (code != LV_EVENT_VALUE_CHANGED)
            return;
    }

    value = (uint8_t)lv_slider_get_value(slider);
    if (context->kind == OPENRIG_SLIDER_PEDAL)
    {
        const OpenRigPedalControl* def = &pedal_control_def[context->id];

        if (value >= def->positions)
            value = (uint8_t)(def->positions - 1);
        openrig_usb_set_parameter(def->parameter, def->values[value]);
        lv_label_set_text(pedal_value_label[context->id], def->labels[value]);
    }
    else if (context->kind == OPENRIG_SLIDER_GLOBAL)
    {
        uint8_t index = context->id;
        openrig_usb_set_parameter(global_slider_def[index].parameter, value);
        openrig_ui_format_global(text, sizeof(text), index, value);
        lv_label_set_text(global_value_label[index], text);
    }
    else
    {
        uint8_t index = context->id;
        char shown_value[OPENRIG_UNITS_TEXT];

        value = openrig_units_step_byte(editor_unit[index], value);
        openrig_usb_set_block_parameter(editor_block, index, value);
        last_block_param[editor_block][index] = value;
        openrig_units_format(editor_unit[index], value, shown_value, sizeof(shown_value));
        snprintf(text, sizeof(text), "%s  %s", editor_parameter_name[index], shown_value);
        lv_label_set_text(block_editor_parameter_label[index], text);
    }
}

static void openrig_ui_toggle_event(lv_event_t* event)
{
    uint8_t* index = lv_event_get_user_data(event);
    uint8_t parameter = global_toggle_def[*index].parameter;

    if (!openrig_usb_get_status(&ui_status) || !ui_status.parameters_known ||
        !ui_status.parameter_valid[parameter])
        return;

    openrig_usb_set_parameter(parameter, ui_status.parameters[parameter] >= 64 ? 0 : 127);
}

static void openrig_ui_pedal_event(lv_event_t* event)
{
    uint8_t* index = lv_event_get_user_data(event);
    const OpenRigPedalControl* def = &pedal_control_def[*index];
    uint8_t position;

    if (def->kind == OPENRIG_PEDAL_MOMENTARY)
    {
        // Freeze follows the finger: 127 while held, 0 when let go.
        const lv_event_code_t code = lv_event_get_code(event);

        if (code == LV_EVENT_PRESSED)
            openrig_usb_set_parameter(def->parameter, 127);
        else if ((code == LV_EVENT_RELEASED) || (code == LV_EVENT_PRESS_LOST))
            openrig_usb_set_parameter(def->parameter, 0);
        return;
    }

    if (!openrig_usb_get_status(&ui_status) || !ui_status.parameters_known ||
        !ui_status.parameter_valid[def->parameter])
        return;

    position = (ui_status.parameters[def->parameter] >= 64) ? 1 : 0;
    openrig_usb_set_parameter(def->parameter, def->values[1 - position]);
}

static void openrig_ui_autosave_event(lv_event_t* event)
{
    (void)event;
    if (!openrig_usb_get_status(&ui_status) || !ui_status.autosave_known)
    {
        openrig_ui_toast("The pedal did not answer yet");
        return;
    }

    openrig_usb_set_autosave(ui_status.autosave_enabled ? 0 : 1);
    // The pedal writes by itself only when no editor is connected.
    openrig_ui_toast(ui_status.autosave_enabled ? "Pedal auto-save off" :
                                                "Pedal auto-save on (only without this board)");
}

static void openrig_ui_global_page_event(lv_event_t* event)
{
    global_page = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    openrig_ui_show_global_page();
}

static void openrig_ui_split_load(const OpenRigStatus* status, uint8_t* split)
{
    split[0] = status->split_enabled;
    split[1] = status->split_type;
    split[2] = status->split_xover;
    split[3] = status->split_level_a;
    split[4] = status->split_level_b;
    split[5] = status->split_pan_a;
    split[6] = status->split_pan_b;
    split[7] = status->split_flags;
    split[8] = status->split_blend;
}

static void openrig_ui_split_slider_event(lv_event_t* event)
{
    OpenRigSliderContext* context = lv_event_get_user_data(event);
    uint8_t split[9];

    if (ui_updating || !shown_valid || !shown.chain_known)
        return;
    openrig_ui_split_load(&shown, split);
    split[split_slider_field[context->id]] = (uint8_t)lv_slider_get_value(lv_event_get_target(event));
    openrig_usb_set_split(split, NULL);

    {
        char text[48];
        size_t used = 0;

        for (uint8_t index = 0; index < 9; index++)
            used += (size_t)snprintf(&text[used], sizeof(text) - used, "%02X ", split[index]);
        openrig_ui_toast(text);
    }
}

static void openrig_ui_split_toggle_event(lv_event_t* event)
{
    uint8_t* index = lv_event_get_user_data(event);
    uint8_t split[9];

    if (!shown_valid || !shown.chain_known)
        return;
    openrig_ui_split_load(&shown, split);
    split[split_toggle_field[*index]] ^= 1U;
    openrig_usb_set_split(split, NULL);
}

static void openrig_ui_editor_lane_event(lv_event_t* event)
{
    uint8_t split[9];
    uint8_t lanes[OPENRIG_BLOCK_COUNT];

    if (ui_updating || !shown_valid || !shown.chain_known)
        return;
    openrig_ui_split_load(&shown, split);
    memcpy(lanes, shown.chain_lane, sizeof(lanes));
    lanes[editor_block] = (uint8_t)lv_slider_get_value(lv_event_get_target(event)) & 3U;
    openrig_usb_set_split(split, lanes);
}

static void openrig_ui_editor_division_event(lv_event_t* event)
{
    const uint8_t division = (uint8_t)lv_slider_get_value(lv_event_get_target(event));

    if (ui_updating || (division > 6))
        return;
    openrig_usb_set_block_division(editor_block, division);
    lv_label_set_text(editor_tempo_value, division_name[division]);
}

// Move mode on the chain screen: pick a block, then EARLIER or LATER moves it within its lane.
static void openrig_ui_chain_move_toggle_event(lv_event_t* event)
{
    (void)event;
    chain_move_mode = chain_move_mode ? 0 : 1;
    chain_move_valid = 0;
}

static void openrig_ui_chain_move_event(lv_event_t* event)
{
    if (!chain_move_mode || !chain_move_valid)
        return;
    openrig_usb_move_block(chain_move_block, (int)(intptr_t)lv_event_get_user_data(event));
}

// The model each kind was left with, so turning a block back to a kind brings its model along.
static uint8_t type_last_model[16];

static void openrig_ui_type_event(lv_event_t* event)
{
    OpenRigTypeContext* context = lv_event_get_user_data(event);
    uint8_t type = context->value;

    if (context->kind == 0)
    {
        // Un efecto: la categoría elegida, con el modelo que se dejó en ella.
        if (type >= 16)
            return;
        type = (uint8_t)((type << 3) | (type_last_model[type] & 7U));
    }
    // Los amplis y las cajas usan su propio byte de modelo. Antes solo se mandaba el tipo cuando
    // la categoría elegida era la que ya tenía el bloque, así que cambiar de efecto no hacía nada.
    if (shown_valid && (editor_block < OPENRIG_BLOCK_COUNT))
        openrig_usb_set_block_type(editor_block, type);
    lv_obj_add_flag(type_panel, LV_OBJ_FLAG_HIDDEN);
    // La cuadrícula se tira al cerrar el panel o al volver a abrirlo, no aquí: esta casilla es la
    // que está atendiendo el toque.
}

static void openrig_ui_type_open_event(lv_event_t* event)
{
    const OpenRigBlock* block;
    uint8_t kind;
    uint8_t current;

    (void)event;
    if (!shown_valid || !shown.blocks_known)
        return;

    // General slots take any effect; amp and cab slots take their own models.
    block = &shown.block[editor_block];
    if ((editor_block == 3) || (editor_block == 4))
        kind = 1;
    else if ((editor_block == 12) || (editor_block == 13))
        kind = 2;
    else
        kind = 0;
    current = (kind == 0) ? (uint8_t)(block->category & 0x1FU) : block->model;

    if (type_count[kind] == 0)
        openrig_ui_type_build();

    for (uint8_t list = 0; list < 3; list++)
    {
        if (list == kind)
            lv_obj_clear_flag(type_list[list], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(type_list[list], LV_OBJ_FLAG_HIDDEN);
    }
    for (uint8_t row = 0; row < type_count[kind]; row++)
    {
        const uint8_t playing = (type_context[kind][row].value == current);

        lv_obj_set_style_text_color(type_row[kind][row],
                                    lv_color_hex(playing ? OPENRIG_UI_COLOR_ACCENT : 0xFFFFFF),
                                    LV_PART_MAIN);
        if (playing)
            lv_obj_scroll_to_view(type_row[kind][row], LV_ANIM_OFF);
    }
    lv_label_set_text(type_title, kind == 0 ? "TYPE: choose an effect" :
                      (kind == 1 ? "TYPE: choose an amp" : "TYPE: choose a cab"));
    lv_obj_clear_flag(type_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(type_panel);
}

static void openrig_ui_type_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(type_panel, LV_OBJ_FLAG_HIDDEN);
    openrig_ui_type_clear();
}

// The model of the block's kind: what the app shows as chips under the card's header.
static lv_obj_t* model_panel;
static lv_obj_t* model_list;
static lv_obj_t* model_title;
static lv_obj_t* model_button;
static uint8_t model_category;

static void openrig_ui_model_event(lv_event_t* event)
{
    const uint8_t model = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    if (model_category < 16)
        type_last_model[model_category] = model;
    openrig_usb_set_block_type(editor_block, (uint8_t)((model_category << 3) | (model & 7U)));
    lv_obj_add_flag(model_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_model_open_event(lv_event_t* event)
{
    char title[64];

    (void)event;
    if (!shown_valid || !shown.blocks_known || (editor_block >= OPENRIG_BLOCK_COUNT))
        return;
    // The amp and cab slots take a model of their own: the TYPE list is their model list.
    if ((editor_block == 3) || (editor_block == 4) || (editor_block == 12) || (editor_block == 13))
        return;
    model_category = (uint8_t)(shown.block[editor_block].category & 0x1FU);
    if (model_category >= 16)
        return;
    lv_obj_clean(model_list);
    snprintf(title, sizeof(title), "MODEL: %s", openrig_catalog_category_name(model_category));
    lv_label_set_text(model_title, title);
    for (uint8_t model = 0; model < 8; model++)
    {
        const OpenRigCatalogModel* entry = openrig_catalog_find_model(model_category, model);
        lv_obj_t* tile;

        if (entry == NULL)
            continue;
        tile = openrig_ui_box(model_list, (model % 2) * 356U, (model / 2) * 60U, 348, 52,
                              OPENRIG_UI_COLOR_PANEL, 8);
        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(tile, openrig_ui_model_event, LV_EVENT_CLICKED, (void*)(intptr_t)model);
        lv_label_set_text(openrig_ui_label(tile, &lv_font_montserrat_20,
                                           (model == (shown.block[editor_block].model & 7U)) ?
                                           OPENRIG_UI_COLOR_ACCENT : 0xFFFFFF,
                                           0, 14, 348, LV_TEXT_ALIGN_CENTER), entry->name);
    }
    lv_obj_clear_flag(model_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(model_panel);
}

static void openrig_ui_model_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(model_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_model(lv_obj_t* screen)
{
    lv_obj_t* close;

    model_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_set_style_border_width(model_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(model_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    model_title = openrig_ui_label(model_panel, &lv_font_montserrat_20, 0xFFFFFF, 24, 16, 560,
                                   LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(model_title, "MODEL");
    close = openrig_ui_box(model_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(close, openrig_ui_model_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(close, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");
    model_list = lv_obj_create(model_panel);
    lv_obj_set_size(model_list, 712, 296);
    lv_obj_set_pos(model_list, 20, 66);
    lv_obj_set_scroll_dir(model_list, LV_DIR_VER);
    lv_obj_set_style_bg_color(model_list, lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(model_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(model_list, 0, LV_PART_MAIN);
    lv_obj_add_flag(model_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_split_open_event(lv_event_t* event)
{
    (void)event;
    openrig_usb_request_chain();
    lv_obj_clear_flag(split_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(split_panel);
}

static void openrig_ui_split_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(split_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_tap_event(lv_event_t* event)
{
    const uint32_t now = openrig_ui_now_ms();
    uint32_t interval;
    uint32_t total = 0;
    uint8_t used;

    (void)event;
    openrig_usb_tap();

    if (tap_count > 0)
    {
        interval = now - last_tap_ms;
        if (interval < 150)                       // closer than 0.15 s: not a tap
            return;
        if (interval > 2000)                      // a pause starts a new count
            tap_count = 0;
        else
            tap_interval[(tap_count - 1) & 3U] = interval;
    }
    last_tap_ms = now;
    if (tap_count < 5)
        tap_count++;
    if (tap_count < 2)
        return;

    used = (uint8_t)(tap_count - 1);
    for (uint8_t index = 0; index < used; index++)
        total += tap_interval[index];
    bpm_x10 = (uint16_t)(600000U / (total / used));
    if (bpm_x10 < 400)
        bpm_x10 = 400;
    if (bpm_x10 > 2400)
        bpm_x10 = 2400;
}

// El BPM a mano, como en la app: el pedal guarda su propio tempo desde el firmware 1.3.52
// (0x4F, op 0) y recoloca los bloques que siguen el compás. Los límites son los de la app.
#define OPENRIG_UI_BPM_MIN      40U
#define OPENRIG_UI_BPM_MAX      240U
#define OPENRIG_UI_BPM_DEFAULT  120U

static uint8_t openrig_ui_tempo_supported(void)
{
    return openrig_caps_at_least(&shown.caps, 1, 3, 52);
}

static void openrig_ui_tempo_update(void)
{
    char text[16];
    const uint16_t bpm = (uint16_t)(((unsigned)bpm_x10 + 5U) / 10U);

    snprintf(text, sizeof(text), "%u", (unsigned)bpm);
    openrig_ui_set_text_if_changed(tempo_value_label, text);
    ui_updating = 1;
    lv_slider_set_value(tempo_slider, (int32_t)bpm, LV_ANIM_OFF);
    ui_updating = 0;
}

static void openrig_ui_tempo_set(uint16_t bpm)
{
    if (bpm < OPENRIG_UI_BPM_MIN)
        bpm = OPENRIG_UI_BPM_MIN;
    if (bpm > OPENRIG_UI_BPM_MAX)
        bpm = OPENRIG_UI_BPM_MAX;
    bpm_x10 = (uint16_t)(bpm * 10U);
    openrig_ui_tempo_update();
    if (openrig_ui_tempo_supported())
        openrig_usb_set_bpm(bpm_x10);
}

static void openrig_ui_tempo_step_event(lv_event_t* event)
{
    const int8_t step = (int8_t)(intptr_t)lv_event_get_user_data(event);
    uint16_t bpm = (uint16_t)(((unsigned)bpm_x10 + 5U) / 10U);

    if (!openrig_ui_tempo_supported())
        return;
    if (step < 0)
        bpm = (uint16_t)((bpm > OPENRIG_UI_BPM_MIN) ? (bpm - 1U) : OPENRIG_UI_BPM_MIN);
    else
        bpm = (uint16_t)((bpm < OPENRIG_UI_BPM_MAX) ? (bpm + 1U) : OPENRIG_UI_BPM_MAX);
    openrig_ui_tempo_set(bpm);
}

static void openrig_ui_tempo_slider_event(lv_event_t* event)
{
    const lv_event_code_t code = lv_event_get_code(event);

    if (ui_updating || !openrig_ui_tempo_supported())
        return;
    if (code == LV_EVENT_VALUE_CHANGED)
    {
        // El número sigue al dedo; el pedal lo recibe al soltar.
        bpm_x10 = (uint16_t)(lv_slider_get_value(tempo_slider) * 10);
        openrig_ui_tempo_update();
    }
    else if (code == LV_EVENT_RELEASED)
    {
        openrig_ui_tempo_set((uint16_t)lv_slider_get_value(tempo_slider));
    }
}

static void openrig_ui_tempo_open_event(lv_event_t* event)
{
    const uint8_t supported = openrig_ui_tempo_supported();

    (void)event;
    // El pedal cuenta sus propios taps: su valor manda cuando lo manda.
    if (supported && shown_valid && (shown.pedal_bpm_x10 >= 400U) && (shown.pedal_bpm_x10 <= 2400U))
        bpm_x10 = shown.pedal_bpm_x10;
    if (bpm_x10 == 0)
        bpm_x10 = (uint16_t)(OPENRIG_UI_BPM_DEFAULT * 10U);

    for (uint8_t index = 0; index < 2; index++)
    {
        if (supported)
            lv_obj_clear_flag(tempo_step_button[index], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(tempo_step_button[index], LV_OBJ_FLAG_HIDDEN);
    }
    if (supported)
        lv_obj_clear_flag(tempo_slider, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(tempo_slider, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(tempo_hint_label, supported ?
                         "The pedal retimes the blocks that follow the beat" :
                         "Firmware 1.3.52 or later: the pedal follows the BPM");

    openrig_ui_tempo_update();
    lv_obj_clear_flag(tempo_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(tempo_panel);
}

static void openrig_ui_tempo_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(tempo_panel, LV_OBJ_FLAG_HIDDEN);
}

// Looper (sysex-protocol.md 4.7). The pedal answers every command but op 6 with LOOPER_STATE.
static void openrig_ui_create_tempo(lv_obj_t* screen)
{
    lv_obj_t* button;

    tempo_panel = openrig_ui_box(screen, 190, 120, 420, 230, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(tempo_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(tempo_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(tempo_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(tempo_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 260,
                                       LV_TEXT_ALIGN_LEFT), "TEMPO");
    button = openrig_ui_box(tempo_panel, 300, 12, 96, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_tempo_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 10, 96,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");
    tempo_value_label = openrig_ui_label(tempo_panel, &lv_font_montserrat_48, 0xFFFFFF, 24, 70, 150,
                                         LV_TEXT_ALIGN_RIGHT);
    lv_label_set_text(tempo_value_label, "120");
    for (uint8_t index = 0; index < 2; index++)
    {
        button = openrig_ui_box(tempo_panel, 190 + ((lv_coord_t)index * 108), 72, 96, 56,
                                OPENRIG_UI_COLOR_PANEL, 10);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, openrig_ui_tempo_step_event, LV_EVENT_CLICKED,
                            (void*)(intptr_t)((index == 0) ? -1 : 1));
        lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_24, OPENRIG_UI_COLOR_ACCENT, 0, 14,
                                           96, LV_TEXT_ALIGN_CENTER), (index == 0) ? "-1" : "+1");
        tempo_step_button[index] = button;
    }
    tempo_slider = lv_slider_create(tempo_panel);
    lv_obj_set_pos(tempo_slider, 24, 150);
    lv_obj_set_size(tempo_slider, 372, 18);
    lv_slider_set_range(tempo_slider, OPENRIG_UI_BPM_MIN, OPENRIG_UI_BPM_MAX);
    lv_obj_set_style_bg_color(tempo_slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(tempo_slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(tempo_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(tempo_slider, openrig_ui_tempo_slider_event, LV_EVENT_ALL, NULL);
    tempo_hint_label = openrig_ui_label(tempo_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 24, 186,
                                        372, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(tempo_hint_label, "");
    lv_obj_add_flag(tempo_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_loop_select_event(lv_event_t* event)
{
    const uint8_t loop = *(uint8_t*)lv_event_get_user_data(event);

    looper_loop = loop;
    openrig_usb_looper(1, loop, 0, 2);         // select it: its settings show below
}

static void openrig_ui_loop_action_event(lv_event_t* event)
{
    const uint8_t loop = *(uint8_t*)lv_event_get_user_data(event);

    looper_loop = loop;
    openrig_usb_looper(9, loop, 0, 2);         // one footswitch tap on this loop
}

static void openrig_ui_loop_stop_event(lv_event_t* event)
{
    openrig_usb_looper(7, *(uint8_t*)lv_event_get_user_data(event), 0, 2);
}

static void openrig_ui_loop_clear_event(lv_event_t* event)
{
    openrig_usb_looper(10, *(uint8_t*)lv_event_get_user_data(event), 0, 2);
}

static void openrig_ui_loop_setting_event(lv_event_t* event)
{
    OpenRigSliderContext* context = lv_event_get_user_data(event);
    lv_obj_t* slider = lv_event_get_target(event);
    uint8_t value;
    char text[16];

    if (ui_updating)
        return;
    value = (uint8_t)lv_slider_get_value(slider);
    openrig_usb_looper(loop_setting_op[context->id], looper_loop, value, 3);
    snprintf(text, sizeof(text), "%u%%", openrig_ui_percent(value));
    lv_label_set_text(looper_setting_value[context->id], text);
}

static void openrig_ui_loop_reverse_event(lv_event_t* event)
{
    (void)event;
    looper_reverse[looper_loop] ^= 1U;
    openrig_usb_looper(14, looper_loop, 2, 3);  // flip
}

static void openrig_ui_loop_half_event(lv_event_t* event)
{
    (void)event;
    looper_half[looper_loop] ^= 1U;
    openrig_usb_looper(15, looper_loop, 2, 3);  // flip
}

static void openrig_ui_loop_stop_all_event(lv_event_t* event)
{
    (void)event;
    openrig_usb_looper(4, 0, 0, 1);
}

static void openrig_ui_editor_back_event(lv_event_t* event)
{
    (void)event;
    openrig_usb_request_spectrum(OPENRIG_SPECTRUM_OFF);
    openrig_control_close_popup();
    lv_obj_add_flag(block_editor_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_tuner(lv_obj_t* screen)
{
    lv_obj_t* label;

    tuner_panel = openrig_ui_box(screen, 0, 0, 800, 480, OPENRIG_UI_COLOR_BG, 0);
    lv_obj_add_flag(tuner_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tuner_panel, openrig_ui_tuner_tapped, LV_EVENT_CLICKED, NULL);

    label = openrig_ui_label(tuner_panel, &lv_font_montserrat_24, OPENRIG_UI_COLOR_MUTED, 0, 40, 800,
                             LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(label, "TUNER");

    tuner_note_label = openrig_ui_label(tuner_panel, &lv_font_montserrat_48, 0xFFFFFF, 0, 140, 800,
                                        LV_TEXT_ALIGN_CENTER);
    tuner_cents_label = openrig_ui_label(tuner_panel, &lv_font_montserrat_30, OPENRIG_UI_COLOR_MUTED,
                                         0, 220, 800, LV_TEXT_ALIGN_CENTER);

    openrig_ui_box(tuner_panel, OPENRIG_UI_METER_X, OPENRIG_UI_METER_Y + 20, OPENRIG_UI_METER_WIDTH, 8,
                   OPENRIG_UI_COLOR_PANEL, 4);
    openrig_ui_box(tuner_panel, OPENRIG_UI_METER_X + (OPENRIG_UI_METER_WIDTH / 2) - 2, OPENRIG_UI_METER_Y,
                   4, 48, OPENRIG_UI_COLOR_MUTED, 2);
    tuner_needle = openrig_ui_box(tuner_panel, 0, OPENRIG_UI_METER_Y - 6, OPENRIG_UI_NEEDLE_WIDTH, 60,
                                  OPENRIG_UI_COLOR_ACCENT, 4);

    label = openrig_ui_label(tuner_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 0, 420, 800,
                             LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(label, "Press either footswitch or tap the screen to exit");

    lv_obj_add_flag(tuner_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_tuner_tapped(lv_event_t* event)
{
    (void)event;
    openrig_usb_set_tuner(0);
}

static lv_obj_t* openrig_ui_meter(lv_obj_t* parent, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t* background = openrig_ui_box(parent, x, y, 166, 12, OPENRIG_UI_COLOR_OFF, 3);

    return openrig_ui_box(background, 0, 0, 1, 12, OPENRIG_UI_COLOR_ACCENT, 3);
}

static void openrig_ui_meter_set(lv_obj_t* bar, uint8_t value, lv_coord_t width)
{
    lv_obj_set_width(bar, (((uint32_t)value * (uint32_t)width) / 127U) + 1);
    lv_obj_set_style_bg_color(bar, lv_color_hex(value > 118 ? 0xFF4D4D : OPENRIG_UI_COLOR_ACCENT),
                              LV_PART_MAIN);
}

// A short message over the current view.
static void openrig_ui_toast(const char* text)
{
    if (toast_panel == NULL)
        return;

    lv_label_set_text(toast_label, text);
    lv_obj_clear_flag(toast_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(toast_panel);
    toast_until_ms = openrig_ui_now_ms() + 3000;
}

static void openrig_ui_toast_tick(void)
{
    if ((toast_panel == NULL) || lv_obj_has_flag(toast_panel, LV_OBJ_FLAG_HIDDEN))
        return;
    if ((int32_t)(openrig_ui_now_ms() - toast_until_ms) >= 0)
        lv_obj_add_flag(toast_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_name_count(void)
{
    char text[16];

    snprintf(text, sizeof(text), "%u/%u", (unsigned)strlen(lv_textarea_get_text(rename_text)),
             (unsigned)OPENRIG_UI_NAME_MAX);
    openrig_ui_set_text_if_changed(rename_count, text);
}

static void openrig_ui_name_keys_case(void)
{
    for (uint8_t index = 0; index < 26; index++)
    {
        char letter[2] = { (char)('A' + index), 0 };

        if (!rename_upper)
            letter[0] = (char)('a' + index);
        lv_label_set_text(rename_key_label[index], letter);
    }
    lv_label_set_text(rename_case_label, rename_upper ? "A" : "a");
}

static void openrig_ui_key_event(lv_event_t* event)
{
    const intptr_t code = (intptr_t)lv_event_get_user_data(event);

    switch (code)
    {
        case OPENRIG_UI_KEY_BACKSPACE:
            lv_textarea_del_char(rename_text);
            break;

        case OPENRIG_UI_KEY_CLEAR:
            lv_textarea_set_text(rename_text, "");
            break;

        case OPENRIG_UI_KEY_CASE:
            rename_upper = rename_upper ? 0 : 1;
            openrig_ui_name_keys_case();
            break;

        default:
            if (rename_upper && (code >= 'a') && (code <= 'z'))
                lv_textarea_add_char(rename_text, (uint32_t)(code - 32));
            else
                lv_textarea_add_char(rename_text, (uint32_t)code);
            break;
    }
    openrig_ui_name_count();
}

static void openrig_ui_rename_event(lv_event_t* event)
{
    char text[48];

    (void)event;
    if (!shown_valid || !shown.presets_known)
    {
        openrig_ui_toast("Preset list not loaded yet");
        return;
    }

    rename_slot = (rename_request_slot == 0xFF) ? shown.active_slot : rename_request_slot;
    rename_request_slot = 0xFF;
    name_ack_seen = shown.name_ack_count;
    snprintf(text, sizeof(text), "RENAME PRESET %02u", (unsigned)rename_slot + 1);
    lv_label_set_text(rename_title, text);
    lv_textarea_set_text(rename_text, shown.preset[rename_slot].name);
    lv_textarea_set_cursor_pos(rename_text, (int32_t)strlen(lv_textarea_get_text(rename_text)));
    openrig_ui_name_count();
    lv_obj_clear_flag(rename_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(rename_panel);
}

static void openrig_ui_rename_send_event(lv_event_t* event)
{
    const char* text;

    (void)event;
    text = lv_textarea_get_text(rename_text);
    if (text[0] == 0)
    {
        openrig_ui_toast("The name cannot be empty");
        return;
    }

    openrig_usb_set_preset_name(rename_slot, text);
    lv_obj_add_flag(rename_panel, LV_OBJ_FLAG_HIDDEN);
    openrig_ui_toast("Sending the name...");
}

static void openrig_ui_rename_cancel_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(rename_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_save_event(lv_event_t* event)
{
    char text[96];

    (void)event;
    if (!shown_valid || !shown.presets_known)
    {
        openrig_ui_toast("Preset list not loaded yet");
        return;
    }

    save_slot = shown.active_slot;
    save_ack_seen = shown.save_ack_count;
    snprintf(text, sizeof(text), "Write preset %02u to the pedal's flash?",
             (unsigned)save_slot + 1);
    lv_label_set_text(save_text, text);
    lv_obj_clear_flag(save_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(save_panel);
}

static void openrig_ui_save_confirm_event(lv_event_t* event)
{
    uint8_t payload[2];

    (void)event;
    openrig_usb_save_preset(save_slot);
    // The preset is in the flash now: it is not a draft any more.
    preset_draft[save_slot] = 0;
    openrig_draft_clear(save_slot);
    payload[0] = (uint8_t)(save_slot & 0x0FU);
    payload[1] = 0;
    openrig_usb_send_advanced(OPENRIG_CMD_SET_SLOT_DRAFT, payload, 2);
    lv_obj_add_flag(save_panel, LV_OBJ_FLAG_HIDDEN);
    openrig_ui_toast("Saving to flash...");
}

static void openrig_ui_save_cancel_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(save_panel, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t* openrig_ui_key_add(lv_obj_t* parent, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                                    const char* text, intptr_t code)
{
    lv_obj_t* key = openrig_ui_box(parent, x, y, width, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_t* label;

    lv_obj_add_flag(key, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(key, openrig_ui_key_event, LV_EVENT_CLICKED, (void*)code);
    label = openrig_ui_label(key, &lv_font_montserrat_20, 0xFFFFFF, 0, 11, width, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(label, text);
    return label;
}

static void openrig_ui_create_rename(lv_obj_t* screen)
{
    static const char* const letters[3] = { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" };
    static const uint8_t letter_count[3] = { 10, 9, 7 };
    static const char* const digits = "1234567890";
    lv_obj_t* button;
    uint8_t index = 0;

    rename_panel = openrig_ui_box(screen, 0, 0, 800, 480, OPENRIG_UI_COLOR_BG, 0);
    lv_obj_add_flag(rename_panel, LV_OBJ_FLAG_CLICKABLE);     // it covers the whole screen
    lv_obj_set_style_border_width(rename_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(rename_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    rename_title = openrig_ui_label(rename_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 460,
                                    LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(rename_title, "RENAME");
    rename_count = openrig_ui_label(rename_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                    600, 20, 176, LV_TEXT_ALIGN_RIGHT);

    rename_text = lv_textarea_create(rename_panel);
    lv_obj_set_pos(rename_text, 24, 52);
    lv_obj_set_size(rename_text, 752, 56);
    lv_obj_set_style_text_font(rename_text, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_textarea_set_max_length(rename_text, OPENRIG_UI_NAME_MAX);
    lv_textarea_set_one_line(rename_text, 1);
    lv_textarea_set_placeholder_text(rename_text, "Preset name");

    // Letters: three rows, then the two extra marks of the bottom letter row.
    for (uint8_t row = 0; row < 3; row++)
    {
        const lv_coord_t y = 120 + (row * 54);
        const lv_coord_t x0 = (row == 0) ? 24 : 60;

        for (uint8_t key = 0; key < letter_count[row]; key++)
        {
            char text[2] = { letters[row][key], 0 };

            rename_key_label[index] = openrig_ui_key_add(rename_panel, x0 + (key * 76), y, 72, text,
                                                         (intptr_t)letters[row][key]);
            index++;
        }
    }
    openrig_ui_key_add(rename_panel, 60 + (7 * 76), 228, 72, "-", 45);
    openrig_ui_key_add(rename_panel, 60 + (8 * 76), 228, 72, "'", 39);
    for (uint8_t key = 0; key < 10; key++)
    {
        char text[2] = { digits[key], 0 };

        openrig_ui_key_add(rename_panel, 24 + (key * 76), 282, 72, text, (intptr_t)digits[key]);
    }
    rename_case_label = openrig_ui_key_add(rename_panel, 24, 344, 72, "A", OPENRIG_UI_KEY_CASE);
    openrig_ui_key_add(rename_panel, 100, 344, 72, "SPC", 32);
    openrig_ui_key_add(rename_panel, 176, 344, 72, "BKSP", OPENRIG_UI_KEY_BACKSPACE);
    openrig_ui_key_add(rename_panel, 252, 344, 72, "CLR", OPENRIG_UI_KEY_CLEAR);

    button = openrig_ui_box(rename_panel, 400, 344, 160, 52, OPENRIG_UI_COLOR_PANEL, 10);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_rename_cancel_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 0, 14,
                                       160, LV_TEXT_ALIGN_CENTER), "CANCEL");
    button = openrig_ui_box(rename_panel, 576, 344, 200, 52, OPENRIG_UI_COLOR_PANEL, 10);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_rename_send_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 14,
                                       200, LV_TEXT_ALIGN_CENTER), "SAVE NAME");
    lv_obj_add_flag(rename_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_save(lv_obj_t* screen)
{
    lv_obj_t* button;

    save_panel = openrig_ui_box(screen, 140, 170, 520, 160, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(save_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(save_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(save_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(save_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 16, 472,
                                       LV_TEXT_ALIGN_LEFT), "SAVE TO FLASH");
    save_text = openrig_ui_label(save_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 24, 58,
                                 472, LV_TEXT_ALIGN_LEFT);
    button = openrig_ui_box(save_panel, 24, 100, 140, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_save_cancel_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 0, 10,
                                       140, LV_TEXT_ALIGN_CENTER), "CANCEL");
    button = openrig_ui_box(save_panel, 356, 100, 140, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_save_confirm_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 10,
                                       140, LV_TEXT_ALIGN_CENTER), "SAVE");
    lv_obj_add_flag(save_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_toast(lv_obj_t* screen)
{
    toast_panel = openrig_ui_box(screen, 80, 200, 640, 64, OPENRIG_UI_COLOR_PANEL, 12);
    lv_obj_set_style_border_width(toast_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(toast_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    toast_label = openrig_ui_label(toast_panel, &lv_font_montserrat_20, 0xFFFFFF, 12, 18, 616,
                                   LV_TEXT_ALIGN_CENTER);
    lv_obj_add_flag(toast_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_mic_value_text(uint8_t field, uint8_t value, char* text, size_t size)
{
    if ((field == OPENRIG_UI_MIC1_DIST) || (field == OPENRIG_UI_MIC2_DIST))
    {
        // The pedal's scale: 48 is 3 inches from the grille.
        const int tenths = (value * 5) / 8;

        snprintf(text, size, "%d.%d\"", tenths / 10, tenths % 10);
        return;
    }
    snprintf(text, size, "%u%%", (unsigned)((value * 100U) / 127U));
}

static void openrig_ui_mic_update(void)
{
    char text[32];

    lv_label_set_text(mic_type_label[0], mic_name[mic_bytes[OPENRIG_UI_MIC1_TYPE] & 7U]);
    lv_label_set_text(mic_type_label[1], (mic_bytes[OPENRIG_UI_MIC2_TYPE] == 0) ? "Off" :
                                  mic_name[(mic_bytes[OPENRIG_UI_MIC2_TYPE] - 1) & 7U]);
    lv_label_set_text(mic_angle_label[0], mic_angle_name[mic_bytes[OPENRIG_UI_MIC1_ANGLE] % 3U]);
    lv_label_set_text(mic_angle_label[1], mic_angle_name[mic_bytes[OPENRIG_UI_MIC2_ANGLE] % 3U]);
    lv_label_set_text(mic_phase_label, (mic_bytes[OPENRIG_UI_MIC2_PHASE] & 1U) ? "INVERT" : "NORMAL");
    lv_label_set_text(mic_mute_label[0], (mic_bytes[OPENRIG_UI_MIC_FLAGS] & 1U) ? "MUTED" : "MUTE 1");
    lv_label_set_text(mic_mute_label[1], (mic_bytes[OPENRIG_UI_MIC_FLAGS] & 2U) ? "MUTED" : "MUTE 2");

    ui_updating = 1;
    for (uint8_t index = 0; index < OPENRIG_UI_MIC_SLIDER_COUNT; index++)
    {
        const uint8_t field = mic_slider_field[index];

        lv_slider_set_value(mic_slider[index], mic_bytes[field], LV_ANIM_OFF);
        openrig_ui_mic_value_text(field, mic_bytes[field], text, sizeof(text));
        lv_label_set_text(mic_value_label[index], text);
    }
    ui_updating = 0;
}

static void openrig_ui_mic_slider_event(lv_event_t* event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    const uint8_t field = *(const uint8_t*)lv_event_get_user_data(event);
    lv_obj_t* slider = lv_event_get_target(event);

    if (ui_updating)
        return;
    if ((code != LV_EVENT_VALUE_CHANGED) && (code != LV_EVENT_RELEASED))
        return;

    mic_bytes[field] = (uint8_t)lv_slider_get_value(slider);
    openrig_ui_mic_update();
    if (code == LV_EVENT_RELEASED)
        openrig_usb_set_cab_mic(mic_unit, mic_bytes);
}

static void openrig_ui_mic_type_event(lv_event_t* event)
{
    const uint8_t mic = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    if (mic == 0)
        mic_bytes[OPENRIG_UI_MIC1_TYPE] = (uint8_t)((mic_bytes[OPENRIG_UI_MIC1_TYPE] + 1) % 8);
    else
        mic_bytes[OPENRIG_UI_MIC2_TYPE] = (uint8_t)((mic_bytes[OPENRIG_UI_MIC2_TYPE] + 1) % 9);
    openrig_ui_mic_update();
    openrig_usb_set_cab_mic(mic_unit, mic_bytes);
}

static void openrig_ui_mic_angle_event(lv_event_t* event)
{
    const uint8_t mic = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    if (mic == 0)
        mic_bytes[OPENRIG_UI_MIC1_ANGLE] = (uint8_t)((mic_bytes[OPENRIG_UI_MIC1_ANGLE] + 1) % 3);
    else
        mic_bytes[OPENRIG_UI_MIC2_ANGLE] = (uint8_t)((mic_bytes[OPENRIG_UI_MIC2_ANGLE] + 1) % 3);
    openrig_ui_mic_update();
    openrig_usb_set_cab_mic(mic_unit, mic_bytes);
}

static void openrig_ui_mic_phase_event(lv_event_t* event)
{
    (void)event;
    mic_bytes[OPENRIG_UI_MIC2_PHASE] ^= 1;
    openrig_ui_mic_update();
    openrig_usb_set_cab_mic(mic_unit, mic_bytes);
}

static void openrig_ui_mic_mute_event(lv_event_t* event)
{
    const uint8_t bit = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    mic_bytes[OPENRIG_UI_MIC_FLAGS] ^= bit;
    openrig_ui_mic_update();
    openrig_usb_set_cab_mic(mic_unit, mic_bytes);
}

static void openrig_ui_mic_open_event(lv_event_t* event)
{
    char title[40];

    (void)event;
    mic_unit = (editor_block == 13) ? 1 : 0;
    snprintf(title, sizeof(title), "CAB %u MICROPHONES", (unsigned)mic_unit + 1);
    lv_label_set_text(mic_title, title);
    if (shown_valid)
    {
        memcpy(mic_bytes, shown.cab_mic[mic_unit], OPENRIG_CAB_MIC_LENGTH);
        mic_dump_seen = shown.state_count;
    }
    openrig_ui_mic_update();
    lv_obj_clear_flag(mic_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(mic_panel);
    // The pedal keeps the mic setup in the preset: ask for its dump to read it.
    openrig_usb_request_state();
}

static void openrig_ui_mic_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(mic_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_mic_slider_row(lv_obj_t* parent, lv_coord_t x, lv_coord_t y, uint8_t index,
                                      uint8_t field, const char* name)
{
    lv_obj_t* slider;

    lv_label_set_text(openrig_ui_label(parent, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, x, y + 2,
                                       100, LV_TEXT_ALIGN_LEFT), name);
    slider = lv_slider_create(parent);
    lv_obj_set_pos(slider, x + 106, y);
    lv_obj_set_size(slider, 150, 16);
    lv_slider_set_range(slider, 0, 127);
    lv_obj_set_style_bg_color(slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    mic_slider_field[index] = field;
    lv_obj_add_event_cb(slider, openrig_ui_mic_slider_event, LV_EVENT_ALL, &mic_slider_field[index]);
    mic_slider[index] = slider;
    mic_value_label[index] = openrig_ui_label(parent, &lv_font_montserrat_14, 0xFFFFFF, x + 266, y + 2,
                                              64, LV_TEXT_ALIGN_RIGHT);
    lv_label_set_text(mic_value_label[index], "--");
}

static void openrig_ui_create_mic(lv_obj_t* screen)
{
    lv_obj_t* button;

    mic_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(mic_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(mic_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(mic_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    mic_title = openrig_ui_label(mic_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 480,
                                 LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(mic_title, "CAB MICROPHONES");
    button = openrig_ui_box(mic_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_mic_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12,
                                       108, LV_TEXT_ALIGN_CENTER), "CLOSE");

    for (uint8_t mic = 0; mic < 2; mic++)
    {
        const lv_coord_t x = 20 + (mic * 370);

        lv_label_set_text(openrig_ui_label(mic_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED,
                                           x, 56, 330, LV_TEXT_ALIGN_LEFT),
                          (mic == 0) ? "MIC 1" : "MIC 2");
        button = openrig_ui_box(mic_panel, x, 84, 330, 34, OPENRIG_UI_COLOR_PANEL, 8);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, openrig_ui_mic_type_event, LV_EVENT_CLICKED, (void*)(intptr_t)mic);
        mic_type_label[mic] = openrig_ui_label(button, &lv_font_montserrat_20, 0xFFFFFF, 0, 6, 330,
                                                LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(mic_type_label[mic], "--");
        openrig_ui_mic_slider_row(mic_panel, x, 126, (uint8_t)(mic * 2),
                                   (mic == 0) ? OPENRIG_UI_MIC1_POS : OPENRIG_UI_MIC2_POS, "Position");
        lv_label_set_text(openrig_ui_label(mic_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, x,
                                           168, 100, LV_TEXT_ALIGN_LEFT), "Angle");
        button = openrig_ui_box(mic_panel, x + 106, 162, 150, 30, OPENRIG_UI_COLOR_PANEL, 6);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, openrig_ui_mic_angle_event, LV_EVENT_CLICKED, (void*)(intptr_t)mic);
        mic_angle_label[mic] = openrig_ui_label(button, &lv_font_montserrat_14, 0xFFFFFF, 0, 7, 150,
                                                LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(mic_angle_label[mic], "--");
        openrig_ui_mic_slider_row(mic_panel, x, 202, (uint8_t)(mic * 2 + 1),
                                   (mic == 0) ? OPENRIG_UI_MIC1_DIST : OPENRIG_UI_MIC2_DIST, "Distance");
    }

    openrig_ui_mic_slider_row(mic_panel, 20, 246, 4, OPENRIG_UI_MIC_BLEND, "Blend");
    openrig_ui_mic_slider_row(mic_panel, 390, 246, 5, OPENRIG_UI_MIC_ROOM, "Room");

    button = openrig_ui_box(mic_panel, 20, 286, 140, 34, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_mic_phase_event, LV_EVENT_CLICKED, NULL);
    mic_phase_label = openrig_ui_label(button, &lv_font_montserrat_14, 0xFFFFFF, 0, 9, 140,
                                       LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(mic_phase_label, "NORMAL");
    button = openrig_ui_box(mic_panel, 170, 286, 120, 34, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_mic_mute_event, LV_EVENT_CLICKED, (void*)(intptr_t)1);
    mic_mute_label[0] = openrig_ui_label(button, &lv_font_montserrat_14, 0xFFFFFF, 0, 9, 120,
                                         LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(mic_mute_label[0], "MUTE 1");
    button = openrig_ui_box(mic_panel, 300, 286, 120, 34, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_mic_mute_event, LV_EVENT_CLICKED, (void*)(intptr_t)2);
    mic_mute_label[1] = openrig_ui_label(button, &lv_font_montserrat_14, 0xFFFFFF, 0, 9, 120,
                                         LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(mic_mute_label[1], "MUTE 2");
    lv_label_set_text(openrig_ui_label(mic_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 440,
                                       292, 290, LV_TEXT_ALIGN_LEFT),
                      "Mic 2 Off = one mic only");
    lv_obj_add_flag(mic_panel, LV_OBJ_FLAG_HIDDEN);
}

// Where a knob's target sits in the 16-byte map: Bass/Mid/Treble first, then the Main knob.
static uint8_t openrig_ui_knob_offset(uint8_t layer, uint8_t knob)
{
    if (knob < 3)
        return (uint8_t)((layer * 3 + knob) * 2);
    return (uint8_t)(12 + (layer * 2));
}

static const char* openrig_ui_block_param_name(uint8_t block, uint8_t pidx)
{
    const OpenRigCatalogModel* model;

    if (block >= OPENRIG_BLOCK_COUNT)
        return NULL;
    model = openrig_catalog_find_model(shown.block[block].category, shown.block[block].model);
    if ((model == NULL) || (model->parameter[pidx] == NULL))
        return NULL;
    return model->parameter[pidx];
}

static void openrig_ui_knob_target_text(uint8_t layer, uint8_t knob, char* text, size_t size)
{
    const uint8_t offset = openrig_ui_knob_offset(layer, knob);
    const uint8_t block = knob_map[offset];
    const uint8_t pidx = knob_map[offset + 1];

    if (block == 0x7F)
    {
        snprintf(text, size, "%s", knob_builtin_name[layer][knob]);
        return;
    }
    if (block == 14)
    {
        snprintf(text, size, "%s", knob_ext_name[pidx < 33 ? pidx : 0]);
        return;
    }
    if (block < OPENRIG_BLOCK_COUNT)
    {
        const char* name = openrig_ui_block_param_name(block, pidx);

        if (name == NULL)
            snprintf(text, size, "%s  Parameter %u", openrig_catalog_block_slot(block), (unsigned)pidx + 1);
        else
            snprintf(text, size, "%s  %s", openrig_catalog_block_slot(block), name);
        return;
    }
    snprintf(text, size, "%s", knob_builtin_name[layer][knob]);
}

static void openrig_ui_knob_update(void)
{
    char text[64];
    char hex[96];
    size_t used = 0;

    for (uint8_t layer = 0; layer < 2; layer++)
    {
        for (uint8_t knob = 0; knob < 4; knob++)
        {
            openrig_ui_knob_target_text(layer, knob, text, sizeof(text));
            openrig_ui_set_text_if_changed(knob_target_label[(layer * 4) + knob], text);
        }
    }

    // The raw map the board sends, to see what is really going out.
    for (uint8_t index = 0; index < OPENRIG_KNOB_MAP_LENGTH; index++)
        used += (size_t)snprintf(&hex[used], sizeof(hex) - used, "%02X ", knob_map[index]);
    openrig_ui_set_text_if_changed(knob_map_label, hex);
}

static void openrig_ui_knob_list_event(lv_event_t* event)
{
    const uint8_t index = *(const uint8_t*)lv_event_get_user_data(event);
    const uint8_t offset = openrig_ui_knob_offset(knob_pick_layer, knob_pick_knob);

    if (index >= knob_pick_count)
        return;

    knob_map[offset] = knob_pick_block[index];
    knob_map[offset + 1] = knob_pick_pidx[index];
    openrig_ui_knob_update();
    // Remember what we send: a dump that was already on its way must not undo it.
    memcpy(knob_map_sent, knob_map, OPENRIG_KNOB_MAP_LENGTH);
    knob_map_sent_valid = 1;
    knob_map_retry = 0;
    openrig_usb_set_knob_map(knob_map);
    // Ask the pedal for its map back: it is the one that counts.
    openrig_usb_request_state();
    lv_obj_add_flag(knob_list_panel, LV_OBJ_FLAG_HIDDEN);

    // Say exactly what was sent: the knob, the block and the parameter.
    {
        char text[64];

        snprintf(text, sizeof(text), "%s %s -> block %u param %u",
                 (knob_pick_layer == 0) ? "MAIN" : "ALT",
                 knob_name_short[knob_pick_knob], (unsigned)knob_map[offset],
                 (unsigned)knob_map[offset + 1]);
        openrig_ui_toast(text);
    }
}

static void openrig_ui_knob_list_add(uint8_t index, uint8_t block, uint8_t pidx, const char* text,
                                     uint8_t selected)
{
    lv_obj_t* row;

    if (index >= 160)
        return;
    knob_pick_block[index] = block;
    knob_pick_pidx[index] = pidx;
    knob_pick_index[index] = index;
    row = openrig_ui_label(knob_list, &lv_font_montserrat_20,
                           selected ? OPENRIG_UI_COLOR_ACCENT : 0xFFFFFF, 6, 4 + (index * 34), 690,
                           LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(row, text);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, openrig_ui_knob_list_event, LV_EVENT_CLICKED, &knob_pick_index[index]);
}

static void openrig_ui_knob_list_build(void)
{
    char text[80];
    uint8_t count = 0;
    const uint8_t offset = openrig_ui_knob_offset(knob_pick_layer, knob_pick_knob);
    const uint8_t current_block = knob_map[offset];
    const uint8_t current_pidx = knob_map[offset + 1];

    lv_obj_clean(knob_list);
    openrig_ui_knob_list_add(count, 0x7F, 0, knob_builtin_name[knob_pick_layer][knob_pick_knob],
                             (current_block == 0x7F));
    count++;

    for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
    {
        const OpenRigCatalogModel* model = openrig_catalog_find_model(shown.block[block].category,
                                                                     shown.block[block].model);

        for (uint8_t pidx = 0; pidx < OPENRIG_BLOCK_PARAMETER_COUNT; pidx++)
        {
            const char* name;

            if ((model != NULL) && ((model->parameter_used_mask & (1U << pidx)) == 0))
                continue;
            name = openrig_ui_block_param_name(block, pidx);
            if (name == NULL)
                snprintf(text, sizeof(text), "%s  Parameter %u", openrig_catalog_block_slot(block),
                         (unsigned)pidx + 1);
            else
                snprintf(text, sizeof(text), "%s  %s", openrig_catalog_block_slot(block), name);
            // A block that is off still takes the value, but nothing is heard: say so.
            if ((shown.block[block].flags & 1U) == 0)
            {
                const size_t used = strlen(text);

                snprintf(&text[used], sizeof(text) - used, "  (off)");
            }
            openrig_ui_knob_list_add(count, block, pidx, text,
                                     (current_block == block) && (current_pidx == pidx));
            count++;
        }
    }

    for (uint8_t pidx = 0; pidx < 33; pidx++)
    {
        openrig_ui_knob_list_add(count, 14, pidx, knob_ext_name[pidx],
                                 (current_block == 14) && (current_pidx == pidx));
        count++;
    }
    knob_pick_count = count;
}

static void openrig_ui_knob_pick_event(lv_event_t* event)
{
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    knob_pick_layer = (uint8_t)(index / 4);
    knob_pick_knob = (uint8_t)(index % 4);
    openrig_ui_knob_list_build();
    lv_obj_clear_flag(knob_list_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(knob_list_panel);
}

static void openrig_ui_knob_open_event(lv_event_t* event)
{
    (void)event;
    // The map we keep is the one we last sent or read: the pedal's dump corrects it when it
    // arrives. Copying the status here would show an old map until the new dump came.
    openrig_ui_knob_update();
    lv_obj_clear_flag(knob_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(knob_panel);
    openrig_usb_request_state();
}

static void openrig_ui_knob_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(knob_panel, LV_OBJ_FLAG_HIDDEN);
}

// The pedal's knob lock: while it is on the four knobs do nothing.
static void openrig_ui_knob_lock_event(lv_event_t* event)
{
    (void)event;
    if (!openrig_usb_get_status(&ui_status) || !ui_status.parameter_valid[OPENRIG_UI_PEDAL_LOCK])
    {
        openrig_ui_toast("The pedal did not report the knob lock");
        return;
    }

    if (ui_status.parameters[OPENRIG_UI_PEDAL_LOCK] >= 43)
    {
        openrig_usb_set_parameter(OPENRIG_UI_PEDAL_LOCK, 0);
        openrig_ui_toast("Knobs unlocked");
    }
    else
    {
        openrig_usb_set_parameter(OPENRIG_UI_PEDAL_LOCK, 64);
        openrig_ui_toast("Knobs locked: they do nothing");
    }
}

static void openrig_ui_knob_list_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(knob_list_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_knob(lv_obj_t* screen)
{
    static const char* const knob_name[4] = { "BASS", "MID", "TREBLE", "MAIN" };
    lv_obj_t* button;

    knob_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(knob_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(knob_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(knob_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(knob_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 400,
                                       LV_TEXT_ALIGN_LEFT), "KNOBS");
    button = openrig_ui_box(knob_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_knob_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12,
                                       108, LV_TEXT_ALIGN_CENTER), "CLOSE");
    // The pedal's knob lock: while it is on the four knobs do nothing.
    button = openrig_ui_box(knob_panel, 430, 12, 170, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_knob_lock_event, LV_EVENT_CLICKED, NULL);
    knob_lock_label = openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 0, 12, 170,
                                       LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(knob_lock_label, "KNOB LOCK ?");
    lv_label_set_text(openrig_ui_label(knob_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 20, 56,
                                       330, LV_TEXT_ALIGN_LEFT), "MAIN LAYER");
    lv_label_set_text(openrig_ui_label(knob_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 390, 56,
                                       330, LV_TEXT_ALIGN_LEFT), "ALT LAYER");
    for (uint8_t layer = 0; layer < 2; layer++)
    {
        for (uint8_t knob = 0; knob < 4; knob++)
        {
            const lv_coord_t x = 20 + (layer * 370);
            const lv_coord_t y = 84 + (knob * 52);

            lv_label_set_text(openrig_ui_label(knob_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                               x, y + 9, 70, LV_TEXT_ALIGN_LEFT), knob_name[knob]);
            button = openrig_ui_box(knob_panel, x + 74, y, 260, 34, OPENRIG_UI_COLOR_PANEL, 6);
            lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(button, openrig_ui_knob_pick_event, LV_EVENT_CLICKED,
                                (void*)(intptr_t)((layer * 4) + knob));
            knob_target_label[(layer * 4) + knob] = openrig_ui_label(button, &lv_font_montserrat_14,
                                                                     0xFFFFFF, 6, 9, 248,
                                                                     LV_TEXT_ALIGN_LEFT);
            lv_label_set_text(knob_target_label[(layer * 4) + knob], "--");
        }
    }
    lv_label_set_text(openrig_ui_label(knob_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 20, 280,
                                       712, LV_TEXT_ALIGN_LEFT), "board:");
    knob_map_label = openrig_ui_label(knob_panel, &lv_font_montserrat_14, 0xFFFFFF, 90, 280, 620,
                                       LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(knob_map_label, "");
    lv_label_set_text(openrig_ui_label(knob_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 20, 302,
                                       712, LV_TEXT_ALIGN_LEFT), "pedal:");
    knob_pedal_label = openrig_ui_label(knob_panel, &lv_font_montserrat_14, 0xFFFFFF, 90, 302, 620,
                                         LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(knob_pedal_label, "");
    lv_label_set_text(openrig_ui_label(knob_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 20, 330,
                                       712, LV_TEXT_ALIGN_LEFT),
                      "Tap a knob to change what it controls. The map belongs to the preset: SAVE to keep it.");
    lv_obj_add_flag(knob_panel, LV_OBJ_FLAG_HIDDEN);

    // The list of targets.
    knob_list_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(knob_list_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(knob_list_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(knob_list_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(knob_list_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 480,
                                       LV_TEXT_ALIGN_LEFT), "CHOOSE A TARGET");
    button = openrig_ui_box(knob_list_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_knob_list_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12,
                                       108, LV_TEXT_ALIGN_CENTER), "CLOSE");
    knob_list = lv_obj_create(knob_list_panel);
    lv_obj_set_size(knob_list, 712, 292);
    lv_obj_set_pos(knob_list, 20, 66);
    lv_obj_set_scroll_dir(knob_list, LV_DIR_VER);
    lv_obj_set_style_bg_color(knob_list, lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(knob_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(knob_list, 0, LV_PART_MAIN);
    lv_obj_add_flag(knob_list_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_slot(lv_obj_t* screen)
{
    lv_obj_t* button;
    char text[8];

    // What can be done with a preset: rename it, copy it, empty it.
    slot_panel = openrig_ui_box(screen, 100, 100, 600, 240, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(slot_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(slot_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    slot_panel_title = openrig_ui_label(slot_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 400,
                                        LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(slot_panel_title, "PRESET");
    slot_panel_name = openrig_ui_label(slot_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 24,
                                      52, 550, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(slot_panel_name, "");
    // Learn: the next control played on the Bluetooth controller will select this preset.
    button = openrig_ui_box(slot_panel, 24, 166, 170, 52, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_slot_learn_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 14, 170,
                                       LV_TEXT_ALIGN_CENTER), "MIDI LEARN");
    button = openrig_ui_box(slot_panel, 470, 8, 106, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_slot_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 11,
                                       106, LV_TEXT_ALIGN_CENTER), "CLOSE");
    button = openrig_ui_box(slot_panel, 24, 104, 170, 52, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_slot_rename_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 14,
                                       170, LV_TEXT_ALIGN_CENTER), "RENAME");
    button = openrig_ui_box(slot_panel, 214, 104, 170, 52, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_slot_copy_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 14,
                                       170, LV_TEXT_ALIGN_CENTER), "COPY TO");
    button = openrig_ui_box(slot_panel, 404, 104, 170, 52, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_slot_clear_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 14,
                                       170, LV_TEXT_ALIGN_CENTER), "EMPTY");
    button = openrig_ui_box(slot_panel, 214, 166, 170, 52, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_slot_swap_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 14,
                                       170, LV_TEXT_ALIGN_CENTER), "SWAP WITH");
    button = openrig_ui_box(slot_panel, 404, 166, 170, 52, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_ab_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 14,
                                       170, LV_TEXT_ALIGN_CENTER), "A/B COMPARE");
    lv_obj_add_flag(slot_panel, LV_OBJ_FLAG_HIDDEN);

    // The grid of slots a copy can go to.
    copy_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(copy_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(copy_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(copy_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    copy_panel_title = openrig_ui_label(copy_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 480,
                                        LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(copy_panel_title, "COPY TO WHICH SLOT?");
    button = openrig_ui_box(copy_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_copy_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12,
                                       108, LV_TEXT_ALIGN_CENTER), "CLOSE");
    for (uint8_t slot = 0; slot < OPENRIG_PRESET_COUNT; slot++)
    {
        const lv_coord_t x = 40 + ((slot % 4) * 180);
        const lv_coord_t y = 70 + ((slot / 4) * 70);

        copy_slot_button[slot] = openrig_ui_box(copy_panel, x, y, 160, 58, OPENRIG_UI_COLOR_PANEL, 8);
        lv_obj_add_flag(copy_slot_button[slot], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(copy_slot_button[slot], openrig_ui_copy_slot_event, LV_EVENT_CLICKED,
                            &preset_slot_context[slot]);
        snprintf(text, sizeof(text), "%02u", (unsigned)slot + 1);
        lv_label_set_text(openrig_ui_label(copy_slot_button[slot], &lv_font_montserrat_24, 0xFFFFFF, 0,
                                           16, 160, LV_TEXT_ALIGN_CENTER), text);
    }
    lv_obj_add_flag(copy_panel, LV_OBJ_FLAG_HIDDEN);

    // The confirmation to empty a preset.
    clear_panel = openrig_ui_box(screen, 140, 170, 520, 150, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(clear_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(clear_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(clear_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(clear_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 14, 400,
                                       LV_TEXT_ALIGN_LEFT), "EMPTY THE PRESET");
    clear_panel_text = openrig_ui_label(clear_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 24,
                                        52, 472, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(clear_panel_text, "");
    button = openrig_ui_box(clear_panel, 24, 94, 140, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_clear_cancel_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 0, 10,
                                       140, LV_TEXT_ALIGN_CENTER), "CANCEL");
    button = openrig_ui_box(clear_panel, 356, 94, 140, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_clear_confirm_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 10,
                                       140, LV_TEXT_ALIGN_CENTER), "EMPTY");
    lv_obj_add_flag(clear_panel, LV_OBJ_FLAG_HIDDEN);
}

// The tone of the delay and the reverb: 0 = off, the rest are frequencies or percentages.
static uint16_t openrig_ui_adv_get(const OpenRigAdvRow* row)
{
    const uint8_t* buffer = adv_buffer[row->group];
    uint16_t value = buffer[row->offset];

    if (row->width == 2)
    {
        value = (uint16_t)((value << 7) | buffer[row->offset + 1]);
        if (row->kind == OPENRIG_ADV_TIME)
            value = (uint16_t)(((uint32_t)value * 100U) / 16383U);
    }
    else
    {
        value = (uint16_t)((value >> row->shift) & row->mask);
    }
    if (row->kind == OPENRIG_ADV_EXT_COUNT)          // la app lo deja entre 2 y 16
        value = (uint16_t)((value < 2U) ? 2U : ((value > 16U) ? 16U : value));
    return value;
}

static void openrig_ui_adv_set(OpenRigAdvRow* row, uint16_t value)
{
    uint8_t* buffer = adv_buffer[row->group];

    if (row->width == 2)
    {
        uint16_t raw = value;

        if (row->kind == OPENRIG_ADV_TIME)
            raw = (uint16_t)(((uint32_t)value * 16383U) / 100U);
        buffer[row->offset] = (uint8_t)((raw >> 7) & 0x7FU);
        buffer[row->offset + 1] = (uint8_t)(raw & 0x7FU);
    }
    else
    {
        // Solo se tocan los bits de la fila: dos filas pueden compartir byte.
        if (row->kind == OPENRIG_ADV_EXT_COUNT)
            value = (uint16_t)((value < 2U) ? 2U : ((value > 16U) ? 16U : value));
        buffer[row->offset] = (uint8_t)((buffer[row->offset] & ~(uint8_t)(row->mask << row->shift)) |
                                        (uint8_t)(((uint8_t)value & row->mask) << row->shift));
    }
}

// Las opciones de los ajustes del tono, en el orden de sus bits.
static const char** openrig_ui_tone_map(uint8_t offset, uint8_t shift)
{
    static const char* kill_dry[] = { "NORMAL", "100% WET", "" };
    static const char* key_source[] = { "BLOCK IN", "GUITAR IN", "" };
    static const char* hiss_guard[] = { "ON", "OFF", "" };
    static const char* slope[] = { "12 dB", "6 dB", "18 dB", "24 dB", "" };
    static const char* shimmer[] = { "+1 Oct", "+5th", "Oct+5th", "-1 Oct", "" };

    if (offset == OPENRIG_TONE_REV_EXT_INDEX)
        return shimmer;
    return (shift == 0) ? kill_dry : (shift == 1) ? key_source : (shift == 6) ? hiss_guard : slope;
}

static void openrig_ui_adv_value(const OpenRigAdvRow* row, uint16_t value, char* text, size_t size)
{
    if (row->kind == OPENRIG_ADV_CHOICE)
    {
        snprintf(text, size, "%s", openrig_ui_tone_map(row->offset, row->shift)[value]);
        return;
    }
    if (row->kind == OPENRIG_ADV_MOTION)
    {
        snprintf(text, size, "%u%%", value ? (((unsigned)value - 1U) * 100U) / 126U : 25U);
        return;
    }
    switch (row->kind)
    {
        case OPENRIG_ADV_FREQ:
            snprintf(text, size, "%u Hz",
                     (unsigned)(20.0 * pow(2.0, ((double)value * 9.9657843) / 127.0)));
            break;

        case OPENRIG_ADV_DB:
        {
            const int db10 = ((int)value - 64) * 120 / 63;
            snprintf(text, size, "%+d.%d dB", db10 / 10, abs(db10) % 10);
            break;
        }

        case OPENRIG_ADV_DB24:
        {
            const int db10 = ((int)value - 64) * 240 / 63;
            snprintf(text, size, "%+d.%d dB", db10 / 10, abs(db10) % 10);
            break;
        }

        case OPENRIG_ADV_Q:
            snprintf(text, size, "%.2f", 0.4 * pow(2.0, ((double)value * 4.6438562) / 127.0));
            break;

        case OPENRIG_ADV_PCT:
            snprintf(text, size, "%u%%", (unsigned)(((uint32_t)value * 100U) / 127U));
            break;

        case OPENRIG_ADV_PAN:
        {
            const int pan = ((int)value - 64) * 100 / 63;
            snprintf(text, size, "%+d%%", pan);
            break;
        }

        case OPENRIG_ADV_DB10:
        {
            const int db10 = (int)value - 240;
            snprintf(text, size, "%+d.%d dB", db10 / 10, abs(db10) % 10);
            break;
        }

        case OPENRIG_ADV_THR:
        {
            const int db10 = ((int)value - 127) * 600 / 127;
            snprintf(text, size, "%+d.%d dB", db10 / 10, abs(db10) % 10);
            break;
        }

        case OPENRIG_ADV_ATT:
            snprintf(text, size, "%.1f ms", 0.5 * pow(2.0, ((double)value * 7.6438562) / 127.0));
            break;

        case OPENRIG_ADV_REL:
            snprintf(text, size, "%.0f ms", 10.0 * pow(2.0, ((double)value * 6.6438562) / 127.0));
            break;

        case OPENRIG_ADV_TIME:
            snprintf(text, size, "%u%%", (unsigned)value);
            break;

        case OPENRIG_ADV_EQ_LO:
        case OPENRIG_ADV_EQ_HI:
            openrig_units_format((row->kind == OPENRIG_ADV_EQ_LO) ? OPENRIG_UNIT_EQ_LO_HZ : OPENRIG_UNIT_EQ_HI_HZ,
                                 (uint8_t)value, text, size);
            break;
        case OPENRIG_ADV_TONE_LO:
            openrig_units_format(OPENRIG_UNIT_TONE_LO_HZ, (uint8_t)value, text, size);
            break;

        case OPENRIG_ADV_TONE_HI:
            openrig_units_format(OPENRIG_UNIT_TONE_HI_HZ, (uint8_t)value, text, size);
            break;

        case OPENRIG_ADV_BAND_ON:
            snprintf(text, size, value ? "ON" : "OFF");
            break;

        case OPENRIG_ADV_KNEE:
            snprintf(text, size, "%.1f dB", 1.0 + (0.5 * (double)value));
            break;

        case OPENRIG_ADV_EXT_COUNT:
            snprintf(text, size, "%u slots", (unsigned)value);
            break;

        case OPENRIG_ADV_TAP_LEVEL:
            // Como en la app: 0 es «Off» (el tap está silenciado) y el resto, dB sobre el nivel
            // máximo del tap (fw/fx.h: MTAP_LEVEL_MAX = 0,6).
            if (value == 0)
            {
                snprintf(text, size, "Off");
            }
            else
            {
                const double db = 20.0 * log10(((double)value / 127.0) * 0.6);

                snprintf(text, size, "%.1f dB", db);
            }
            break;

        case OPENRIG_ADV_LED_MODE:
        {
            // Los modos de fw/ext_cfg.h, en corto.
            static const char* const led_mode_name[5] = { "meter", "1/4 + bank", "1/4 + all", "binary", "3 + ALT" };

            snprintf(text, size, "%s", (value <= 4U) ? led_mode_name[value] : led_mode_name[1]);
            break;
        }

        default:
            snprintf(text, size, "%u", (unsigned)value);
            break;
    }
}

// El valor que la fila tiene en el preset guardado, con la misma decodificación que el actual.
// Devuelve 0 cuando no hay foto del guardado o el grupo no va en el preset.
static uint8_t openrig_ui_adv_saved_value(const OpenRigAdvRow* row, uint16_t* out)
{
    const uint8_t* saved = openrig_ui_saved_adv_bytes(row->group);
    uint16_t value;

    if (saved == NULL)
        return 0;
    value = saved[row->offset];
    if (row->width == 2)
    {
        value = (uint16_t)((value << 7) | saved[row->offset + 1]);
        if (row->kind == OPENRIG_ADV_TIME)
            value = (uint16_t)(((uint32_t)value * 100U) / 16383U);
    }
    else
    {
        value = (uint16_t)((value >> row->shift) & row->mask);
    }
    if (row->kind == OPENRIG_ADV_EXT_COUNT)
        value = (uint16_t)((value < 2U) ? 2U : ((value > 16U) ? 16U : value));
    *out = value;
    return 1;
}

static void openrig_ui_adv_add_row(uint8_t group, uint8_t offset, uint8_t width, uint8_t kind, uint16_t max,
                                   uint8_t extra, const char* name, uint8_t shift, uint8_t mask)
{
    if (adv_row_count >= 64)
        return;
    adv_rows[adv_row_count].group = group;
    adv_rows[adv_row_count].offset = offset;
    adv_rows[adv_row_count].width = width;
    adv_rows[adv_row_count].kind = kind;
    adv_rows[adv_row_count].max = max;
    adv_rows[adv_row_count].extra = extra;
    snprintf(adv_rows[adv_row_count].name, sizeof(adv_rows[adv_row_count].name), "%s", name);
    adv_rows[adv_row_count].shift = shift;
    adv_rows[adv_row_count].mask = mask;
    adv_row_count++;
}

static void openrig_ui_adv_add(uint8_t group, uint8_t offset, uint8_t width, uint8_t kind, uint16_t max,
                                uint8_t extra, const char* name)
{
    openrig_ui_adv_add_row(group, offset, width, kind, max, extra, name, 0, 0x7FU);
}

// Una fila que solo toca unos bits de su byte: el ON de una banda (bit 0) o su rodilla (bits 1..6).
static void openrig_ui_adv_add_bits(uint8_t group, uint8_t offset, uint8_t kind, uint16_t max, uint8_t extra,
                                    const char* name, uint8_t shift, uint8_t mask)
{
    openrig_ui_adv_add_row(group, offset, 1, kind, max, extra, name, shift, mask);
}

// The rows of a group: what the pedal calls each setting.
static void openrig_ui_adv_update_row(uint8_t index)
{
    char text[24];
    char saved_text[24];
    char line[64];
    uint16_t saved_value = 0;

    if ((index >= adv_row_count) || (adv_slider[index] == NULL))
        return;
    OPENRIG_TRACE(OPENRIG_TRACE_DISPLAY, 66);
    ui_updating = 1;
    lv_slider_set_value(adv_slider[index], openrig_ui_adv_get(&adv_rows[index]), LV_ANIM_OFF);
    ui_updating = 0;
    openrig_control_sync(adv_control[index]);
    openrig_ui_adv_value(&adv_rows[index], openrig_ui_adv_get(&adv_rows[index]), text, sizeof(text));
    // Lo que no está guardado, en rojo y con el valor que tiene en el preset.
    if (openrig_ui_unsaved_adv(adv_rows[index].group, adv_rows[index].offset, adv_rows[index].width) &&
        openrig_ui_adv_saved_value(&adv_rows[index], &saved_value))
    {
        openrig_ui_adv_value(&adv_rows[index], saved_value, saved_text, sizeof(saved_text));
        snprintf(line, sizeof(line), "%s (was %s)", text, saved_text);
        openrig_ui_set_text_if_changed(adv_value[index], line);
    }
    else
    {
        openrig_ui_set_text_if_changed(adv_value[index], text);
    }
    lv_obj_set_style_text_color(adv_value[index],
                                lv_color_hex(openrig_ui_unsaved_adv(adv_rows[index].group, adv_rows[index].offset,
                                                                    adv_rows[index].width) ?
                                             OPENRIG_UI_COLOR_UNSAVED : 0xFFFFFF),
                                LV_PART_MAIN);
}

static void openrig_ui_adv_send(uint8_t index)
{
    uint8_t payload[40];
    const OpenRigAdvRow* row = &adv_rows[index];

    switch (row->group)
    {
        case OPENRIG_ADV_EQ:
            // The bands of this block: the firmware 1.3.77+ takes the trailing block byte.
            payload[0] = 0x7F;
            memcpy(&payload[1], adv_buffer[OPENRIG_ADV_EQ], 32);
            payload[33] = adv_buffer[OPENRIG_ADV_EQ_CUT][0];
            payload[34] = adv_buffer[OPENRIG_ADV_EQ_CUT][1];
            payload[35] = adv_block;
            openrig_usb_send_advanced(OPENRIG_CMD_FX_SET_EQ, payload, 36);
            break;

        case OPENRIG_ADV_MTAP:
            payload[0] = 0x7F;
            payload[1] = row->extra;
            memcpy(&payload[2], &adv_buffer[OPENRIG_ADV_MTAP][1 + (row->extra * 22)], 22);
            openrig_usb_send_advanced(OPENRIG_CMD_MTAP_SET, payload, 24);
            break;

        case OPENRIG_ADV_DYNEQ:
            // The Dynamic EQ of this block (the firmware 1.3.73+ takes the block byte).
            payload[0] = 0x7F;
            memcpy(&payload[1], adv_buffer[OPENRIG_ADV_DYNEQ], 32);
            payload[33] = adv_block;
            openrig_usb_send_advanced(OPENRIG_CMD_DYNEQ_SET, payload, 34);
            break;

        case OPENRIG_ADV_EXT_CFG:
            // El ciclo extendido del footswitch, con los límites que aplica la app (pod-midi).
            memcpy(payload, adv_buffer[OPENRIG_ADV_EXT_CFG], 22);
            payload[0] = (uint8_t)((payload[0] < 2U) ? 2U : ((payload[0] > 16U) ? 16U : payload[0]));
            payload[1] = (uint8_t)((payload[1] > 4U) ? 4U : payload[1]);
            for (uint8_t index = 0; index < 4; index++)
                payload[2 + index] &= 7U;
            for (uint8_t index = 0; index < 16; index++)
                payload[6 + index] &= 0x0FU;
            memcpy(ext_cfg, payload, 22);
            openrig_usb_send_advanced(OPENRIG_CMD_STOMP_SET_EXT_CFG, payload, 22);
            break;

        case OPENRIG_ADV_EQ_CUT:
            if (row->extra == 0xFF)
            {
                // The preset's own cuts travel with the EQ.
                payload[0] = 0x7F;
                memcpy(&payload[1], adv_buffer[OPENRIG_ADV_EQ], 32);
                payload[33] = adv_buffer[OPENRIG_ADV_EQ_CUT][0];
                payload[34] = adv_buffer[OPENRIG_ADV_EQ_CUT][1];
                openrig_usb_send_advanced(OPENRIG_CMD_FX_SET_EQ, payload, 35);
            }
            else
            {
                const uint8_t base = 2 + (((row->offset - 1) / 4) * 4);

                payload[0] = 0x7F;
                payload[1] = row->extra;
                payload[2] = adv_buffer[OPENRIG_ADV_EQ_CUT][base + 1];
                payload[3] = adv_buffer[OPENRIG_ADV_EQ_CUT][base + 2];
                payload[4] = adv_buffer[OPENRIG_ADV_EQ_CUT][base + 3];
                openrig_usb_send_advanced(OPENRIG_CMD_EQ_CUT_SET, payload, 5);
            }
            break;

        case OPENRIG_ADV_NAM_CAL:
            payload[0] = 0x7F;
            memcpy(&payload[1], adv_buffer[OPENRIG_ADV_NAM_CAL], 9);
            openrig_usb_send_advanced(OPENRIG_CMD_NAM_CAL_SET, payload, 10);
            break;

        case OPENRIG_ADV_TONE:
            // The tone of the delay and the reverb: one per preset on the pedal.
            openrig_usb_set_tone(adv_buffer[OPENRIG_ADV_TONE]);
            break;
    }
}

static void openrig_ui_adv_slider_event(lv_event_t* event)
{
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t* slider = lv_event_get_target(event);

    if (ui_updating || (index >= adv_row_count))
        return;
    if ((code != LV_EVENT_VALUE_CHANGED) && (code != LV_EVENT_RELEASED))
        return;

    openrig_ui_adv_set(&adv_rows[index], (uint16_t)lv_slider_get_value(slider));
    openrig_ui_adv_update_row(index);
    if (code == LV_EVENT_RELEASED)
        openrig_ui_adv_send(index);
}

// El preset «Dual Delay» de la app: dos taps estéreo activos (75 % a la izquierda y 100 % a la
// derecha) y los otros dos apagados, para que el DSP no los cuente.
static void openrig_ui_adv_dual_delay_event(lv_event_t* event)
{
    static const uint8_t dual_delay_taps[4][5] =
    {
        { 48, 0, 127, 12, 120 },     // 75 % de Time: 8192 x 0,75 = 6144
        { 64, 0, 127, 115, 120 },    // 100 % de Time
        { 0, 0, 0, 64, 0 },
        { 0, 0, 0, 64, 0 }
    };
    uint8_t payload[24];
    uint8_t* unit_bytes;
    uint8_t unit = 0xFF;

    (void)event;
    // La unidad de este bloque; si no tiene ninguna, la primera libre.
    for (uint8_t index = 0; index < 2; index++)
    {
        if (adv_buffer[OPENRIG_ADV_MTAP][1 + (index * 22)] == adv_block)
            unit = index;
    }
    if (unit == 0xFF)
    {
        for (uint8_t index = 0; index < 2; index++)
        {
            if (adv_buffer[OPENRIG_ADV_MTAP][1 + (index * 22)] == 0x7F)
                unit = index;
        }
    }
    if (unit == 0xFF)
        unit = 0;

    unit_bytes = &adv_buffer[OPENRIG_ADV_MTAP][1 + (unit * 22)];
    unit_bytes[0] = adv_block;
    unit_bytes[1] = 0;                    // Sync: los taps son partes de Time
    memcpy(&unit_bytes[2], dual_delay_taps, sizeof(dual_delay_taps));
    for (uint8_t index = 0; index < adv_row_count; index++)
        openrig_ui_adv_update_row(index);

    payload[0] = 0x7F;                    // el preset que suena
    payload[1] = unit;
    memcpy(&payload[2], unit_bytes, 22);
    openrig_usb_send_advanced(OPENRIG_CMD_MTAP_SET, payload, sizeof(payload));
    openrig_ui_toast("Dual Delay preset");
}

// Las fichas de la lista de ajustes, una por fila. Si la memoria de LVGL se acaba, el panel se
// queda a medias y se dice en pantalla: antes la placa se reiniciaba con un LoadProhibited dentro
// de get_prop_core, porque un objeto sin sitio para sus estilos deja styles a NULL.
// Una fila de EXTRA: interruptores y pocas opciones en botones, listas en rejilla, enteros con
// -10 / -1 / +1 / +10 y lo continuo con slider.
static OpenRigControl* openrig_ui_adv_control(const OpenRigAdvRow* row, lv_obj_t* slider)
{
    static const char* on_off[] = { "OFF", "ON", "" };
    static const char* led[] = { "meter", "1/4\nbank", "1/4\nall", "binary", "3+ALT", "" };
    static const char* colour[] = { "1", "2", "3", "4", "5", "6", "7", "8", "" };
    static const char* preset[] = { "1", "2", "3", "4", "\n", "5", "6", "7", "8", "\n",
                                    "9", "10", "11", "12", "\n", "13", "14", "15", "16", "" };
    const char** map = NULL;
    OpenRigControlMode mode = OPENRIG_CONTROL_SLIDER;

    if (row->kind == OPENRIG_ADV_BAND_ON)
        map = on_off, mode = OPENRIG_CONTROL_BUTTONS;
    else if (row->kind == OPENRIG_ADV_LED_MODE)
        map = led, mode = OPENRIG_CONTROL_BUTTONS;
    else if ((row->group == OPENRIG_ADV_EXT_CFG) && (row->max == 7))
        map = colour, mode = OPENRIG_CONTROL_BUTTONS;
    else if ((row->group == OPENRIG_ADV_EXT_CFG) && (row->max == 15))
        map = preset, mode = OPENRIG_CONTROL_GRID;
    else if (((row->kind == OPENRIG_ADV_RAW) && (row->group == OPENRIG_ADV_EXT_CFG)) ||
             (row->kind == OPENRIG_ADV_EXT_COUNT))
        mode = OPENRIG_CONTROL_NUMBER;
    if (row->kind == OPENRIG_ADV_CHOICE)
        map = openrig_ui_tone_map(row->offset, row->shift), mode = OPENRIG_CONTROL_BUTTONS;
    OpenRigUnit unit = OPENRIG_UNIT_PCT;

    if ((row->kind == OPENRIG_ADV_EQ_LO) || (row->kind == OPENRIG_ADV_EQ_HI))
    {
        mode = OPENRIG_CONTROL_KEYPAD;
        unit = (row->kind == OPENRIG_ADV_EQ_LO) ? OPENRIG_UNIT_EQ_LO_HZ : OPENRIG_UNIT_EQ_HI_HZ;
    }
    if (mode == OPENRIG_CONTROL_SLIDER)
        return NULL;

    OpenRigControl* control = openrig_control_create(slider, 214, 2, 290, 38);

    openrig_control_set(control, mode, map, unit);
    return control;
}

static void openrig_ui_adv_build_cards(void)
{
    uint8_t built = 0;

    lv_obj_clean(adv_list);
    memset(adv_control, 0, sizeof(adv_control));
    for (uint8_t index = 0; index < adv_row_count; index++)
    {
        const lv_coord_t y = index * 46;
        lv_obj_t* card = openrig_ui_box(adv_list, 4, y, 700, 42, OPENRIG_UI_COLOR_PANEL, 6);
        lv_obj_t* name_label;
        lv_obj_t* slider;
        lv_obj_t* value_label;

        if (card == NULL)
            break;
        OPENRIG_TRACE(OPENRIG_TRACE_DISPLAY, 64);
        name_label = openrig_ui_label(card, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 8, 13, 200,
                                      LV_TEXT_ALIGN_LEFT);
        slider = lv_slider_create(card);
        if ((name_label == NULL) || (slider == NULL))
            break;
        lv_label_set_text(name_label, adv_rows[index].name);
        lv_obj_set_pos(slider, 214, 13);
        lv_obj_set_size(slider, 290, 16);
        lv_slider_set_range(slider, 0, adv_rows[index].max);
        lv_obj_set_style_bg_color(slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
        lv_obj_set_style_bg_color(slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
        lv_obj_add_event_cb(slider, openrig_ui_adv_slider_event, LV_EVENT_ALL, (void*)(intptr_t)index);
        adv_slider[index] = slider;
        value_label = openrig_ui_label(card, &lv_font_montserrat_14, 0xFFFFFF, 512, 13, 180, LV_TEXT_ALIGN_RIGHT);
        if (value_label == NULL)
            break;
        adv_value[index] = value_label;
        lv_label_set_text(adv_value[index], "--");
        openrig_ui_adv_update_row(index);
        adv_control[index] = openrig_ui_adv_control(&adv_rows[index], slider);
        // Color y paso del ciclo: el botón ya dice 1..8 o 1..16; el byte crudo (desde 0) confunde.
        if ((adv_rows[index].group == OPENRIG_ADV_EXT_CFG) && (adv_rows[index].kind == OPENRIG_ADV_RAW))
            lv_obj_add_flag(value_label, LV_OBJ_FLAG_HIDDEN);
        built = (uint8_t)(index + 1);
    }
    if (built < adv_row_count)
    {
        adv_row_count = built;
        openrig_ui_toast("EXTRA: out of memory");
    }
    OPENRIG_TRACE(OPENRIG_TRACE_DISPLAY, 65);
    openrig_ui_touch_pad(adv_list);
}

// Las filas del ciclo extendido del footswitch (0x34): cuántos slots entran, qué hacen los LEDs, el
// color de cada banco y qué slot ocupa cada paso.
static void openrig_ui_ext_cycle_rows(void)
{
    char name[32];

    adv_row_count = 0;
    openrig_ui_adv_add(OPENRIG_ADV_EXT_CFG, 0, 1, OPENRIG_ADV_EXT_COUNT, 16, 0, "Slots in the cycle");
    openrig_ui_adv_add(OPENRIG_ADV_EXT_CFG, 1, 1, OPENRIG_ADV_LED_MODE, 4, 0, "LED mode");
    for (uint8_t bank = 0; bank < 4; bank++)
    {
        snprintf(name, sizeof(name), "Bank %u colour", (unsigned)bank + 1);
        openrig_ui_adv_add(OPENRIG_ADV_EXT_CFG, 2 + bank, 1, OPENRIG_ADV_RAW, 7, 0, name);
    }
    for (uint8_t slot = 0; slot < 16; slot++)
    {
        snprintf(name, sizeof(name), "Cycle step %u", (unsigned)slot + 1);
        openrig_ui_adv_add(OPENRIG_ADV_EXT_CFG, 6 + slot, 1, OPENRIG_ADV_RAW, 15, 0, name);
    }
}

static void openrig_ui_ext_cycle_open_event(lv_event_t* event)
{
    (void)event;
    memcpy(adv_buffer[OPENRIG_ADV_EXT_CFG], ext_cfg, sizeof(ext_cfg));
    lv_obj_add_flag(adv_dual_button, LV_OBJ_FLAG_HIDDEN);
    openrig_ui_ext_cycle_rows();
    openrig_ui_adv_build_cards();
    lv_label_set_text(adv_panel_title, "EXTENDED CYCLE");
    lv_obj_clear_flag(adv_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(adv_panel);
}

static void openrig_ui_adv_group_event(lv_event_t* event)
{
    const OpenRigCatalogModel* model;

    (void)event;
    OPENRIG_TRACE(OPENRIG_TRACE_DISPLAY, 61);
    adv_block = editor_block;
    openrig_ui_adv_menu_event(event);       // takes the values the pedal has now
    OPENRIG_TRACE(OPENRIG_TRACE_DISPLAY, 62);
    model = openrig_catalog_find_model(shown.block[adv_block].category, shown.block[adv_block].model);
    if ((shown.block[adv_block].category == 4) && (shown.block[adv_block].model >= 4))
    {
        // The multiband EQ has its own panel: one fader per band.
        char title[64];

        snprintf(title, sizeof(title), "EQ: %s", (model != NULL) ? model->name : "GRAPHIC");
        openrig_ui_eq_open(adv_block, title);
        return;
    }
    adv_only_cuts = 0;
    openrig_ui_adv_rows(adv_block);
    OPENRIG_TRACE(OPENRIG_TRACE_DISPLAY, 63);
    // El preset «Dual Delay» solo tiene sentido en un delay 4-Tap; los de arranque, en la Dynamic EQ.
    if ((shown.block[adv_block].category == 9) && (shown.block[adv_block].model == 6))
    {
        lv_obj_clear_flag(adv_dual_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(adv_timeline_button, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(adv_dual_button, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(adv_timeline_button, LV_OBJ_FLAG_HIDDEN);
    }
    for (uint8_t which = 0; which < 3; which++)
    {
        if (shown.block[adv_block].category == 15)
            lv_obj_clear_flag(adv_preset_button[which], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(adv_preset_button[which], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_clean(adv_list);
    {
        const OpenRigCatalogModel* model = openrig_catalog_find_model(shown.block[adv_block].category,
                                                                     shown.block[adv_block].model);
        char title[64];

        snprintf(title, sizeof(title), "EXTRA: %s",
                 (model != NULL) ? model->name : openrig_catalog_block_slot(adv_block));
        lv_label_set_text(adv_panel_title, title);
    }
    openrig_ui_adv_build_cards();
    lv_obj_clear_flag(adv_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(adv_panel);
    openrig_usb_request_state();
}

static void openrig_ui_adv_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(adv_panel, LV_OBJ_FLAG_HIDDEN);
}

// Los tres presets de arranque de la Dynamic EQ (fw/dyneq_presets.h y DYNEQ_STARTER_PRESETS de la
// app): 4 bandas x 8 bytes (frecuencia, Q, ganancia, rango, umbral, ataque, relajación, flags).
static const uint8_t dyneq_preset_bands[3][32] =
{
    { 31, 36, 64, 48, 97, 50, 61, 29,  44, 43, 64, 56, 93, 55, 57, 21,
      65, 91, 64, 53, 70, 60, 49, 20,  98, 52, 64, 51, 78, 33, 44, 12 },
    { 106, 36, 64, 48, 74, 26, 38, 13,  97, 52, 64, 53, 80, 33, 44, 13,
      31, 36, 64, 48, 97, 50, 61, 28,   65, 91, 64, 53, 70, 60, 49, 20 },
    { 65, 91, 64, 53, 70, 60, 49, 21,   77, 91, 64, 56, 68, 60, 49, 12,
      31, 36, 64, 48, 97, 50, 61, 28,   98, 52, 64, 51, 78, 33, 44, 12 }
};
// Los tres macros del bloque que trae cada preset (Amount, Level, Threshold): iguales en los tres.
static const uint8_t dyneq_preset_macros[3] = { 127, 64, 64 };

// Un preset de arranque: las cuatro bandas del preset y los tres macros del bloque.
static void openrig_ui_adv_dyneq_preset_event(lv_event_t* event)
{
    const uint8_t which = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    uint8_t payload[34];

    if (which >= 3)
        return;
    memcpy(adv_buffer[OPENRIG_ADV_DYNEQ], dyneq_preset_bands[which], sizeof(dyneq_preset_bands[which]));
    for (uint8_t index = 0; index < adv_row_count; index++)
        openrig_ui_adv_update_row(index);
    for (uint8_t param = 0; param < 3; param++)
        openrig_usb_set_block_parameter(adv_block, param, dyneq_preset_macros[param]);
    payload[0] = 0x7F;
    memcpy(&payload[1], adv_buffer[OPENRIG_ADV_DYNEQ], 32);
    payload[33] = adv_block;
    openrig_usb_send_advanced(OPENRIG_CMD_DYNEQ_SET, payload, sizeof(payload));
    openrig_ui_toast("Dynamic EQ starter preset");
}

static void openrig_ui_create_adv(lv_obj_t* screen)
{
    lv_obj_t* button;

    // The list of settings of the block that is open.
    adv_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(adv_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(adv_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(adv_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    adv_panel_title = openrig_ui_label(adv_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 480,
                                       LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(adv_panel_title, "ADVANCED");
    // Los tres presets de arranque de la Dynamic EQ: solo se ven en un bloque de esa categoría.
    for (uint8_t which = 0; which < 3; which++)
    {
        static const char* const name[3] = { "PALM MUTE", "CAB FIZZ", "MID RES" };

        button = openrig_ui_box(adv_panel, 240 + (which * 84), 12, 80, 48, OPENRIG_UI_COLOR_PANEL, 8);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, openrig_ui_adv_dyneq_preset_event, LV_EVENT_CLICKED,
                            (void*)(intptr_t)which);
        lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 16, 80,
                                           LV_TEXT_ALIGN_CENTER), name[which]);
        adv_preset_button[which] = button;
        lv_obj_add_flag(button, LV_OBJ_FLAG_HIDDEN);
    }
    button = openrig_ui_box(adv_panel, 500, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_adv_dual_delay_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 16, 108,
                                       LV_TEXT_ALIGN_CENTER), "DUAL DELAY");
    adv_dual_button = button;
    lv_obj_add_flag(adv_dual_button, LV_OBJ_FLAG_HIDDEN);
    // La línea de tiempo de los cuatro taps, en el hueco de la cabecera.
    button = openrig_ui_box(adv_panel, 380, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_mtap_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 16, 108,
                                       LV_TEXT_ALIGN_CENTER), "TIMELINE");
    adv_timeline_button = button;
    lv_obj_add_flag(adv_timeline_button, LV_OBJ_FLAG_HIDDEN);
    button = openrig_ui_box(adv_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_adv_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12,
                                       108, LV_TEXT_ALIGN_CENTER), "CLOSE");
    adv_list = lv_obj_create(adv_panel);
    lv_obj_set_size(adv_list, 712, 292);
    lv_obj_set_pos(adv_list, 20, 66);
    lv_obj_set_scroll_dir(adv_list, LV_DIR_VER);
    lv_obj_set_style_bg_color(adv_list, lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(adv_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(adv_list, 0, LV_PART_MAIN);
    lv_obj_add_flag(adv_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_adv_menu_event(lv_event_t* event)
{
    (void)event;
    if (shown_valid)
    {
        // Cada búfer se llena con lo que mide su campo en el estado, no con lo que mide la fila: los
        // campos son más cortos que los 48 bytes de la fila y se leía lo que venía detrás.
        memcpy(adv_buffer[OPENRIG_ADV_EQ], shown.eq_ext, sizeof(shown.eq_ext));
        memcpy(adv_buffer[OPENRIG_ADV_MTAP], shown.mtap, sizeof(shown.mtap));
        memcpy(adv_buffer[OPENRIG_ADV_DYNEQ], shown.dyneq, sizeof(shown.dyneq));
        memcpy(adv_buffer[OPENRIG_ADV_EQ_CUT], shown.eq_cut, sizeof(shown.eq_cut));
        memcpy(adv_buffer[OPENRIG_ADV_NAM_CAL], shown.nam_cal, sizeof(shown.nam_cal));
        memcpy(adv_buffer[OPENRIG_ADV_TONE], shown.fx_tone, sizeof(shown.fx_tone));
    }
    // A block that has its own setting shows that one: the pedal sends them since 1.3.73 (Dynamic
    // EQ) and 1.3.77 (Multiband EQ), and the preset's is the fallback for the rest.
    if (shown.block_eq_valid[adv_block])
        memcpy(adv_buffer[OPENRIG_ADV_EQ], shown.block_eq[adv_block], 32);
    if (shown.block_dyneq_valid[adv_block])
        memcpy(adv_buffer[OPENRIG_ADV_DYNEQ], shown.block_dyneq[adv_block], 32);
    openrig_usb_request_state();
}

// How many bands the model of the EQ has.
static uint8_t openrig_ui_eq_bands(uint8_t model)
{
    switch (model)
    {
        case 4:     // 3-band parametric
            return 3;
        case 5:     // 10-band graphic
            return 10;
        case 6:     // 5 / 10-band parametric
        case 7:     // 5-band Mesa Mark
            return 5;
        default:
            return 0;
    }
}

// The answer of an EQ with 10 bands, drawn as a curve of 64 points.
// The bands are the ones the pedal stores: 20 Hz..20 kHz, -12..+12 dB, Q 0.4..10.
static void openrig_ui_eq_curve(lv_obj_t* line, const uint8_t* eq, lv_coord_t width, lv_coord_t height)
{
    static lv_point_t points[64];   // lv_line guarda el puntero, no copia los puntos

    for (uint8_t x = 0; x < 64; x++)
    {
        const float freq = 20.0f * powf(2.0f, ((float)x * 10.0f) / 63.0f);
        const float w = 2.0f * 3.14159265f * freq / 48000.0f;
        const float cw = cosf(w);
        const float sw = sinf(w);
        float db = 0.0f;

        for (uint8_t band = 0; band < 10; band++)
        {
            const float f0 = 20.0f * powf(2.0f, ((float)eq[band * 3] * 9.9657843f) / 127.0f);
            const float gain = ((float)eq[(band * 3) + 1] - 64.0f) * 12.0f / 63.0f;
            const float q = 0.4f * powf(2.0f, ((float)eq[(band * 3) + 2] * 4.6438562f) / 127.0f);
            float a;
            float w0;
            float alpha;
            float b0;
            float b1;
            float b2;
            float d0;
            float d1;
            float d2;
            float nr;
            float ni;
            float dr;
            float di;

            if ((gain == 0.0f) || (f0 < 1.0f))
                continue;
            a = powf(10.0f, gain / 40.0f);
            w0 = 2.0f * 3.14159265f * f0 / 48000.0f;
            alpha = sinf(w0) / (2.0f * q);
            b0 = 1.0f + (alpha * a);
            b1 = -2.0f * cosf(w0);
            b2 = 1.0f - (alpha * a);
            d0 = 1.0f + (alpha / a);
            d1 = -2.0f * cosf(w0);
            d2 = 1.0f - (alpha / a);
            nr = b0 + (b1 * cw) + (b2 * cosf(2.0f * w));
            ni = (b1 * sw) + (b2 * sinf(2.0f * w));
            dr = d0 + (d1 * cw) + (d2 * cosf(2.0f * w));
            di = (d1 * sw) + (d2 * sinf(2.0f * w));
            db += 10.0f * log10f(((nr * nr) + (ni * ni)) / ((dr * dr) + (di * di)));
        }
        if (db > 12.0f)
            db = 12.0f;
        if (db < -12.0f)
            db = -12.0f;
        points[x].x = (lv_coord_t)(((uint32_t)x * (uint32_t)(width - 1)) / 63U);
        points[x].y = (lv_coord_t)((uint32_t)(height - 1) -
                                   (uint32_t)(((db + 12.0f) * (float)(height - 1)) / 24.0f));
    }
    lv_line_set_points(line, points, 64);
}

// El centro de la banda k del espectro, en el mismo eje logarítmico que la curva.
static lv_coord_t openrig_ui_eq_spectrum_x(uint8_t band)
{
    return (lv_coord_t)(((uint32_t)(2U * band + 1U) * (uint32_t)(OPENRIG_EQ_AREA_W - 1)) / 128U);
}

// La altura de un nivel: la escala del espectro va de -84 dBFS (abajo) a 0 dBFS (arriba), aparte de
// los ±12 dB del EQ.
static lv_coord_t openrig_ui_eq_spectrum_y(float db)
{
    float scale = (db - OPENRIG_EQ_SPECTRUM_BOTTOM_DB) / (OPENRIG_EQ_SPECTRUM_TOP_DB - OPENRIG_EQ_SPECTRUM_BOTTOM_DB);

    if (scale < 0.0f)
        scale = 0.0f;
    if (scale > 1.0f)
        scale = 1.0f;

    return (lv_coord_t)((float)(OPENRIG_EQ_AREA_H - 1) * (1.0f - scale));
}

static float openrig_ui_eq_spectrum_db(uint8_t band_byte)
{
    return (((float)(band_byte & 0x7FU) * OPENRIG_EQ_SPECTRUM_RANGE_DB) / 127.0f) - OPENRIG_EQ_SPECTRUM_RANGE_DB;
}

// Al abrir el panel, o al cambiar de bloque: todo al fondo y las líneas ocultas.
static void openrig_ui_eq_spectrum_reset(void)
{
    for (uint8_t band = 0; band < OPENRIG_SPECTRUM_BANDS; band++)
    {
        eq_spectrum_in_db[band] = OPENRIG_EQ_SPECTRUM_BOTTOM_DB;
        eq_spectrum_out_db[band] = OPENRIG_EQ_SPECTRUM_BOTTOM_DB;
        eq_spectrum_in_points[band].x = eq_spectrum_out_points[band].x = openrig_ui_eq_spectrum_x(band);
        eq_spectrum_in_points[band].y = eq_spectrum_out_points[band].y = OPENRIG_EQ_AREA_H - 1;
    }
    eq_spectrum_live = 0;
    if (eq_spectrum_in_line != NULL)
    {
        lv_line_set_points(eq_spectrum_in_line, eq_spectrum_in_points, OPENRIG_SPECTRUM_BANDS);
        lv_line_set_points(eq_spectrum_out_line, eq_spectrum_out_points, OPENRIG_SPECTRUM_BANDS);
        lv_obj_add_flag(eq_spectrum_in_line, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(eq_spectrum_out_line, LV_OBJ_FLAG_HIDDEN);
    }
}

// Qué se ve del espectro: la entrada, la salida, las dos o nada (como el selector de la app).
static void openrig_ui_eq_spectrum_lines(uint8_t live)
{
    const uint8_t show_in = (uint8_t)((eq_spectrum_mode == 1) || (eq_spectrum_mode == 3));
    const uint8_t show_out = (uint8_t)((eq_spectrum_mode == 2) || (eq_spectrum_mode == 3));

    if (live && show_in)
        lv_obj_clear_flag(eq_spectrum_in_line, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(eq_spectrum_in_line, LV_OBJ_FLAG_HIDDEN);
    if (live && show_out)
        lv_obj_clear_flag(eq_spectrum_out_line, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(eq_spectrum_out_line, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_eq_spectrum_mode_event(lv_event_t* event)
{
    static const char* const name[4] = { "SPEC: OFF", "SPEC: IN", "SPEC: OUT", "SPEC: IN+OUT" };

    (void)event;
    eq_spectrum_mode = (uint8_t)((eq_spectrum_mode + 1) & 3);
    lv_label_set_text(eq_spectrum_label, name[eq_spectrum_mode]);
    openrig_ui_eq_spectrum_lines(eq_spectrum_live);
}

// El espectro del bloque del EQ, 25 veces por segundo mientras el panel está abierto: sube de golpe
// y cae a 36 dB/s, como en la app. Sin tramas nuevas, sigue cayendo hasta el fondo.
static void openrig_ui_eq_spectrum_refresh(void)
{
    uint8_t block = 0;
    uint8_t count = 0;
    uint8_t bands_in[OPENRIG_SPECTRUM_BANDS];
    uint8_t bands_out[OPENRIG_SPECTRUM_BANDS];
    const uint32_t now = openrig_ui_now_ms();
    const float fall = ((float)(now - eq_spectrum_last_ms) / 1000.0f) * OPENRIG_EQ_SPECTRUM_FALL_DB_S;
    uint8_t fresh;

    eq_spectrum_last_ms = now;
    if (!openrig_usb_get_spectrum(&block, &count, bands_in, bands_out))
        return;
    fresh = (uint8_t)((count != eq_spectrum_count) && (block == eq_block));
    if (fresh)
        eq_spectrum_live = 1;
    eq_spectrum_count = count;

    for (uint8_t band = 0; band < OPENRIG_SPECTRUM_BANDS; band++)
    {
        float in_db = eq_spectrum_in_db[band] - fall;
        float out_db = eq_spectrum_out_db[band] - fall;

        if (fresh)
        {
            const float frame_in = openrig_ui_eq_spectrum_db(bands_in[band]);
            const float frame_out = openrig_ui_eq_spectrum_db(bands_out[band]);

            if (frame_in > in_db)
                in_db = frame_in;
            if (frame_out > out_db)
                out_db = frame_out;
        }
        eq_spectrum_in_db[band] = in_db;
        eq_spectrum_out_db[band] = out_db;
        eq_spectrum_in_points[band].y = openrig_ui_eq_spectrum_y(in_db);
        eq_spectrum_out_points[band].y = openrig_ui_eq_spectrum_y(out_db);
    }

    if (eq_spectrum_live)
    {
        lv_line_set_points(eq_spectrum_in_line, eq_spectrum_in_points, OPENRIG_SPECTRUM_BANDS);
        lv_line_set_points(eq_spectrum_out_line, eq_spectrum_out_points, OPENRIG_SPECTRUM_BANDS);
    }
    openrig_ui_eq_spectrum_lines(eq_spectrum_live);
}
static uint8_t openrig_ui_block_has_extras(uint8_t block)
{
    const uint8_t category = shown.block[block].category;

    if (category == 4)          // the EQ: the cuts, and the bands in the multi-band models
        return 1;
    if ((category == 9) || (category == 10))   // the delay and the reverb: the tone
        return 1;
    if (category == 15)         // the Dynamic EQ
        return 1;
    if (category == 12)         // the Freeze: its motion
        return 1;
    if ((category == 1) && openrig_caps_at_least(&shown.caps, 1, 3, 28))   // the gate: key source
        return 1;
    if ((category == 2) && shown.caps.no_hiss_compressor)                  // the compressor: hiss guard
        return 1;
    if ((block == 3) || (block == 4))   // the NAM captures: their calibration
        return 1;
    return 0;
}

// The rows of a block: what the app shows in its card.
static void openrig_ui_adv_rows(uint8_t block)
{
    const uint8_t category = shown.block[block].category;
    const uint8_t model = shown.block[block].model;
    char name[32];

    adv_row_count = 0;
    if (category == 4)
    {
        // The bands live in the EQ panel, with their faders. Here only the cuts.
        openrig_ui_adv_add(OPENRIG_ADV_EQ_CUT, 0, 1, OPENRIG_ADV_EQ_LO, 127, 0xFF, "Low cut");
        openrig_ui_adv_add(OPENRIG_ADV_EQ_CUT, 1, 1, OPENRIG_ADV_EQ_HI, 127, 0xFF, "High cut");
        for (uint8_t index = 0; index < 3; index++)
        {
            const uint8_t base = 2 + (index * 4);

            if (adv_buffer[OPENRIG_ADV_EQ_CUT][base] != block)
                continue;
            snprintf(name, sizeof(name), "Low cut %u", (unsigned)index + 2);
            openrig_ui_adv_add(OPENRIG_ADV_EQ_CUT, base + 1, 1, OPENRIG_ADV_EQ_LO, 127, block, name);
            snprintf(name, sizeof(name), "High cut %u", (unsigned)index + 2);
            openrig_ui_adv_add(OPENRIG_ADV_EQ_CUT, base + 2, 1, OPENRIG_ADV_EQ_HI, 127, block, name);
        }
    }
    else if ((category == 9) || (category == 10))
    {
        // The tone of the delay and the reverb: the cuts of the wet signal.
        const uint8_t first = (category == 9) ? 0 : 2;

        openrig_ui_adv_add(OPENRIG_ADV_TONE, first, 1, OPENRIG_ADV_TONE_LO, 127, 0, "Wet low cut");
        openrig_ui_adv_add(OPENRIG_ADV_TONE, first + 1, 1, OPENRIG_ADV_TONE_HI, 127, 0, "Wet high cut");
        if (category == 9)
        {
            openrig_ui_adv_add(OPENRIG_ADV_TONE, 5, 1, OPENRIG_ADV_PCT, 127, 0, "Duck");
            openrig_ui_adv_add(OPENRIG_ADV_TONE, 6, 1, OPENRIG_ADV_MOTION, 127, 0, "Freeze motion");
        }
        if ((category == 9) && (model == 6))
        {
            for (uint8_t unit = 0; unit < 2; unit++)
            {
                for (uint8_t tap = 0; tap < 4; tap++)
                {
                    const uint8_t base = 1 + (unit * 22) + 2 + (tap * 5);

                    snprintf(name, sizeof(name), "T%u tap %u time", (unsigned)unit + 1, (unsigned)tap + 1);
                    openrig_ui_adv_add(OPENRIG_ADV_MTAP, base, 2, OPENRIG_ADV_TIME, 100, unit, name);
                    snprintf(name, sizeof(name), "T%u tap %u feedback", (unsigned)unit + 1, (unsigned)tap + 1);
                    openrig_ui_adv_add(OPENRIG_ADV_MTAP, base + 2, 1, OPENRIG_ADV_PCT, 127, unit, name);
                    snprintf(name, sizeof(name), "T%u tap %u pan", (unsigned)unit + 1, (unsigned)tap + 1);
                    openrig_ui_adv_add(OPENRIG_ADV_MTAP, base + 3, 1, OPENRIG_ADV_PAN, 127, unit, name);
                    snprintf(name, sizeof(name), "T%u tap %u level", (unsigned)unit + 1, (unsigned)tap + 1);
                    openrig_ui_adv_add(OPENRIG_ADV_MTAP, base + 4, 1, OPENRIG_ADV_TAP_LEVEL, 127, unit, name);
                }
            }
        }
    }
    else if (category == 15)
    {
        for (uint8_t band = 0; band < 4; band++)
        {
            const uint8_t base = band * 8;

            snprintf(name, sizeof(name), "Band %u freq", (unsigned)band + 1);
            openrig_ui_adv_add(OPENRIG_ADV_DYNEQ, base, 1, OPENRIG_ADV_FREQ, 127, 0, name);
            snprintf(name, sizeof(name), "Band %u Q", (unsigned)band + 1);
            openrig_ui_adv_add(OPENRIG_ADV_DYNEQ, base + 1, 1, OPENRIG_ADV_Q, 127, 0, name);
            snprintf(name, sizeof(name), "Band %u gain", (unsigned)band + 1);
            openrig_ui_adv_add(OPENRIG_ADV_DYNEQ, base + 2, 1, OPENRIG_ADV_DB, 127, 0, name);
            snprintf(name, sizeof(name), "Band %u range", (unsigned)band + 1);
            openrig_ui_adv_add(OPENRIG_ADV_DYNEQ, base + 3, 1, OPENRIG_ADV_DB24, 127, 0, name);
            snprintf(name, sizeof(name), "Band %u threshold", (unsigned)band + 1);
            openrig_ui_adv_add(OPENRIG_ADV_DYNEQ, base + 4, 1, OPENRIG_ADV_THR, 127, 0, name);
            snprintf(name, sizeof(name), "Band %u attack", (unsigned)band + 1);
            openrig_ui_adv_add(OPENRIG_ADV_DYNEQ, base + 5, 1, OPENRIG_ADV_ATT, 127, 0, name);
            snprintf(name, sizeof(name), "Band %u release", (unsigned)band + 1);
            openrig_ui_adv_add(OPENRIG_ADV_DYNEQ, base + 6, 1, OPENRIG_ADV_REL, 127, 0, name);
            // El byte de flags de la banda (fw/dyneq.h): bit 0 = ON, bits 1..6 = la rodilla.
            snprintf(name, sizeof(name), "Band %u on", (unsigned)band + 1);
            openrig_ui_adv_add_bits(OPENRIG_ADV_DYNEQ, base + 7, OPENRIG_ADV_BAND_ON, 1, 0, name, 0, 0x01U);
            snprintf(name, sizeof(name), "Band %u knee", (unsigned)band + 1);
            openrig_ui_adv_add_bits(OPENRIG_ADV_DYNEQ, base + 7, OPENRIG_ADV_KNEE, 63, 0, name, 1, 0x3FU);
        }
    }
    else if ((block == 3) || (block == 4))
    {
        // La calibración de las dos unidades NAM. El byte de flags lleva el «calibración de entrada»
        // de cada una (bit 0 y bit 1); el modo de salida no viaja: lo elige la app según los datos
        // de la captura, que la placa no tiene.
        openrig_ui_adv_add_bits(OPENRIG_ADV_NAM_CAL, 0, OPENRIG_ADV_BAND_ON, 1, 0, "NAM 1 in cal", 0, 0x01U);
        openrig_ui_adv_add_bits(OPENRIG_ADV_NAM_CAL, 0, OPENRIG_ADV_BAND_ON, 1, 0, "NAM 2 in cal", 1, 0x02U);
        openrig_ui_adv_add(OPENRIG_ADV_NAM_CAL, 1, 2, OPENRIG_ADV_DB10, 480, 0, "NAM 1 input");
        openrig_ui_adv_add(OPENRIG_ADV_NAM_CAL, 3, 2, OPENRIG_ADV_DB10, 480, 0, "NAM 1 output");
        openrig_ui_adv_add(OPENRIG_ADV_NAM_CAL, 5, 2, OPENRIG_ADV_DB10, 480, 0, "NAM 2 input");
        openrig_ui_adv_add(OPENRIG_ADV_NAM_CAL, 7, 2, OPENRIG_ADV_DB10, 480, 0, "NAM 2 output");
    }

    // Los ajustes del tono que son de este bloque (byte 4: flags; byte 7: el Shimmer).
    if ((category == 1) && openrig_caps_at_least(&shown.caps, 1, 3, 28))
        openrig_ui_adv_add_bits(OPENRIG_ADV_TONE, OPENRIG_TONE_FLAGS_INDEX, OPENRIG_ADV_CHOICE, 1, 0,
                                "Key source", 1, 0x01U);
    if ((category == 2) && shown.caps.no_hiss_compressor)
        openrig_ui_adv_add_bits(OPENRIG_ADV_TONE, OPENRIG_TONE_FLAGS_INDEX, OPENRIG_ADV_CHOICE, 1, 0,
                                "Hiss guard", 6, 0x01U);
    if ((category == 4) && openrig_caps_at_least(&shown.caps, 1, 3, 32))
    {
        openrig_ui_adv_add_bits(OPENRIG_ADV_TONE, OPENRIG_TONE_FLAGS_INDEX, OPENRIG_ADV_CHOICE, 3, 0,
                                "Low cut slope", OPENRIG_TONE_EQ_LO_SLOPE_SH, 0x03U);
        openrig_ui_adv_add_bits(OPENRIG_ADV_TONE, OPENRIG_TONE_FLAGS_INDEX, OPENRIG_ADV_CHOICE, 3, 0,
                                "High cut slope", OPENRIG_TONE_EQ_HI_SLOPE_SH, 0x03U);
    }
    if ((category == 9) && openrig_caps_at_least(&shown.caps, 1, 3, 28))
        openrig_ui_adv_add_bits(OPENRIG_ADV_TONE, OPENRIG_TONE_FLAGS_INDEX, OPENRIG_ADV_CHOICE, 1, 0,
                                "Kill dry", 0, 0x01U);
    if ((category == 10) && shown.caps.shimmer)
        openrig_ui_adv_add_bits(OPENRIG_ADV_TONE, OPENRIG_TONE_REV_EXT_INDEX, OPENRIG_ADV_CHOICE, 3, 0,
                                "Shimmer interval", 0, 0x03U);
    if (category == 12)
        openrig_ui_adv_add(OPENRIG_ADV_TONE, 6, 1, OPENRIG_ADV_MOTION, 127, 0, "Freeze motion");
}

static uint8_t telemetry_full;

static void openrig_ui_telemetry_event(lv_event_t* event)
{
    (void)event;
    telemetry_full ^= 1U;
}

static void openrig_ui_create_stage(lv_obj_t* screen)
{
    lv_obj_t* badge;
    lv_obj_t* label;
    lv_obj_t* button;
    lv_coord_t name_height = 2 * lv_font_get_line_height(&lv_font_montserrat_48);
    lv_coord_t chain_x = (800 - ((OPENRIG_BLOCK_COUNT - 1) * OPENRIG_UI_CHAIN_CHIP_STEP) -
                          OPENRIG_UI_CHAIN_CHIP_WIDTH) / 2;

    stage_panel = openrig_ui_box(screen, 0, OPENRIG_UI_HEADER_HEIGHT, 800, OPENRIG_UI_VIEW_HEIGHT, OPENRIG_UI_COLOR_BG, 0);
    badge = openrig_ui_box(stage_panel, 34, 8, 170, 158, OPENRIG_UI_COLOR_PANEL, 24);
    lv_obj_set_style_border_width(badge, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(badge, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    label = openrig_ui_label(badge, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 0, 20, 170,
                             LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(label, "PRESET");
    preset_number_label = openrig_ui_label(badge, &lv_font_montserrat_48, OPENRIG_UI_COLOR_ACCENT, 0, 62,
                                           170, LV_TEXT_ALIGN_CENTER);
    preset_name_label = openrig_ui_wrapped_label(stage_panel, &lv_font_montserrat_48, 0xFFFFFF, 236,
                                                 8 + ((110 - name_height) / 2),
                                                 OPENRIG_UI_STAGE_NAME_WIDTH, LV_TEXT_ALIGN_LEFT);

    // Rename the preset that plays; SAVE, UNDO and REDO are in the header.
    button = openrig_ui_box(stage_panel, 236, 122, 110, 44, OPENRIG_UI_COLOR_PANEL, 10);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_rename_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 10,
                                       110, LV_TEXT_ALIGN_CENTER), "RENAME");

    // Read-only signal chain: no tap targets on the chain itself.
    chain_caption_label = openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 0, 172,
                                           800, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(chain_caption_label, "ACTIVE SIGNAL CHAIN");
    lv_obj_add_flag(chain_caption_label, LV_OBJ_FLAG_HIDDEN);
    chain_panel = openrig_ui_box(stage_panel, 0, 190, 800, 92, OPENRIG_UI_COLOR_BG, 0);
    chain_line = openrig_ui_box(chain_panel, chain_x, 45, (OPENRIG_BLOCK_COUNT - 1) * OPENRIG_UI_CHAIN_CHIP_STEP +
                                OPENRIG_UI_CHAIN_CHIP_WIDTH, 2, OPENRIG_UI_COLOR_LINE, 1);
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        chain_chip[index] = openrig_ui_box(chain_panel, chain_x + (index * OPENRIG_UI_CHAIN_CHIP_STEP), 4,
                                           OPENRIG_UI_CHAIN_CHIP_WIDTH, 84, OPENRIG_UI_COLOR_OFF, 10);
        chain_icon[index] = openrig_ui_icon(chain_chip[index], openrig_icon_small[OPENRIG_ICON_UNKNOWN],
                                            (OPENRIG_UI_CHAIN_CHIP_WIDTH - 32) / 2, 10);
        chain_label[index] = openrig_ui_label(chain_chip[index], &lv_font_montserrat_14,
                                              OPENRIG_UI_COLOR_MUTED, 0, 54, OPENRIG_UI_CHAIN_CHIP_WIDTH,
                                              LV_TEXT_ALIGN_CENTER);
        // Los medidores, en la franja libre del chip: pico de salida y reducción del compresor.
        chain_meter_bar[index] = openrig_ui_box(chain_chip[index], 4, 73, 1, 4, OPENRIG_UI_COLOR_ACCENT, 2);
        chain_gr_bar[index] = openrig_ui_box(chain_chip[index], 4, 78, 1, 3, OPENRIG_UI_COLOR_REDUCTION, 1);
        lv_obj_add_flag(chain_meter_bar[index], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(chain_gr_bar[index], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(chain_panel, LV_OBJ_FLAG_HIDDEN);
    chain_message_label = openrig_ui_label(stage_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 0,
                                           224, 800, LV_TEXT_ALIGN_CENTER);

    status_label = openrig_ui_label(stage_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 34, 322,
                                     520, LV_TEXT_ALIGN_LEFT);
    // El primer texto, antes de que la placa sepa nada del pedal: la pantalla nunca se queda muda.
    lv_label_set_text(status_label, "Waiting for ToneX One (USB)");
    label = openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 34, 354, 260,
                             LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(label, "FS1 prev | FS2 next | hold FS2 tuner");
    bt_label = openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 300, 354, 260,
                                LV_TEXT_ALIGN_LEFT);
    lv_obj_add_flag(bt_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(bt_label, openrig_ui_bt_open_event, LV_EVENT_CLICKED, NULL);
    lv_obj_set_ext_click_area(bt_label, 14);
    lv_label_set_text(bt_label, "BT: looking for a controller");

    // Tempo and levels, in the column right of the preset name.
    tap_button = openrig_ui_box(stage_panel, 600, 8, 166, 56, OPENRIG_UI_COLOR_PANEL, 10);
    lv_obj_add_flag(tap_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tap_button, openrig_ui_tap_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(tap_button, &lv_font_montserrat_24, OPENRIG_UI_COLOR_ACCENT,
                                       0, 14, 166, LV_TEXT_ALIGN_CENTER), "TAP");
    lv_label_set_text(openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                       600, 68, 166, LV_TEXT_ALIGN_LEFT), "IN");
    meter_in_bar = openrig_ui_meter(stage_panel, 600, 86);
    lv_label_set_text(openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                       600, 102, 166, LV_TEXT_ALIGN_LEFT), "OUT");
    meter_out_bar = openrig_ui_meter(stage_panel, 600, 120);
    // La reducción del limitador de salida, debajo de los niveles.
    lv_label_set_text(openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                       600, 136, 166, LV_TEXT_ALIGN_LEFT), "LIMITER");
    meter_lim_bar = openrig_ui_meter(stage_panel, 600, 154);
    lv_obj_set_style_bg_color(meter_lim_bar, lv_color_hex(OPENRIG_UI_COLOR_REDUCTION), LV_PART_MAIN);
    lv_obj_add_flag(meter_lim_bar, LV_OBJ_FLAG_HIDDEN);

    // La telemetría del pedal, en la franja libre entre la cadena y la línea de estado.
    telemetry_label = openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 34, 300,
                                       520, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(telemetry_label, "");
    // Un toque cambia entre lo del músico (CPU y temperatura) y todo el diagnóstico.
    lv_obj_add_flag(telemetry_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(telemetry_label, 12);
    lv_obj_add_event_cb(telemetry_label, openrig_ui_telemetry_event, LV_EVENT_CLICKED, NULL);

    // El panic del arranque anterior, si lo hubo: la tarea y la dirección, para buscar la línea.
    crash_label = openrig_ui_label(stage_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_REDUCTION, 34, 283,
                                   540, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(crash_label, "");
    lv_obj_add_flag(crash_label, LV_OBJ_FLAG_HIDDEN);
}

// Recupera el borrador que la placa guardó del preset que suena.
static void openrig_ui_draft_event(lv_event_t* event)
{
    (void)event;
    if (!draft_ready || openrig_usb_restoring())
        return;
    if (!openrig_usb_restore(&draft_snapshot))
    {
        openrig_ui_toast("The pedal did not take it");
        return;
    }
    draft_ready = 0;
    if (draft_button != NULL)
        lv_obj_add_flag(draft_button, LV_OBJ_FLAG_HIDDEN);
    openrig_ui_toast("Draft restored");
}

// Los presets de estudio del bloque (los de la app) y los favoritos propios de la placa.
static lv_obj_t* fav_panel;
static lv_obj_t* fav_list;
static lv_obj_t* fav_save_button;

static void openrig_ui_fav_apply(uint8_t category, uint8_t model, const uint8_t* p)
{
    // El tipo del bloque: la categoría y el modelo, como en el selector de tipo.
    const uint8_t type = (category < 16U) ? (uint8_t)((category << 3) | (model & 7U)) :
                                            (uint8_t)(model & 0x7FU);

    openrig_usb_set_block_type(editor_block, type);
    for (uint8_t index = 0; index < OPENRIG_BLOCK_PARAMETER_COUNT; index++)
        openrig_usb_set_block_parameter(editor_block, index, p[index]);
    openrig_ui_toast("Preset applied");
}

static void openrig_ui_fav_rows(void)
{
    const uint8_t category = shown.block[editor_block].category;
    lv_coord_t y = 0;

    lv_obj_clean(fav_list);
    for (uint16_t index = 0; index < openrig_factory_preset_count; index++)
    {
        const OpenRigFactoryPreset* preset = &openrig_factory_presets[index];
        lv_obj_t* row;

        if (openrig_factory_category(preset->block) != category)
            continue;
        row = openrig_ui_box(fav_list, 4, y, 700, 42, OPENRIG_UI_COLOR_PANEL, 6);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, openrig_ui_fav_row_event, LV_EVENT_CLICKED, (void*)(intptr_t)index);
        lv_label_set_text(openrig_ui_label(row, &lv_font_montserrat_14, 0xFFFFFF, 12, 13, 676,
                                           LV_TEXT_ALIGN_LEFT), preset->name);
        y += 46;
    }
    for (uint8_t index = 0; index < openrig_favorite_count(); index++)
    {
        const OpenRigFavorite* favorite = openrig_favorite(index);
        lv_obj_t* row;

        if ((favorite == NULL) || (favorite->category != category))
            continue;
        row = openrig_ui_box(fav_list, 4, y, 700, 42, OPENRIG_UI_COLOR_OFF, 6);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, openrig_ui_fav_row_event, LV_EVENT_CLICKED,
                            (void*)(intptr_t)(1000 + index));
        lv_label_set_text(openrig_ui_label(row, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 12, 13, 676,
                                           LV_TEXT_ALIGN_LEFT), favorite->name);
        y += 46;
    }
}

static void openrig_ui_fav_row_event(lv_event_t* event)
{
    const uint32_t which = (uint32_t)(intptr_t)lv_event_get_user_data(event);

    if (which < 1000U)
    {
        const OpenRigFactoryPreset* preset = &openrig_factory_presets[which];

        openrig_ui_fav_apply(openrig_factory_category(preset->block), preset->model, preset->p);
        return;
    }
    {
        const OpenRigFavorite* favorite = openrig_favorite((uint8_t)(which - 1000U));

        if (favorite != NULL)
            openrig_ui_fav_apply(favorite->category, favorite->model, favorite->p);
    }
}

static void openrig_ui_fav_open_event(lv_event_t* event)
{
    (void)event;
    openrig_ui_fav_rows();
    lv_obj_clear_flag(fav_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(fav_panel);
}

static void openrig_ui_fav_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(fav_panel, LV_OBJ_FLAG_HIDDEN);
}

// Guarda el bloque que está abierto como favorito de la placa.
static void openrig_ui_fav_save_event(lv_event_t* event)
{
    const OpenRigBlock* block = &shown.block[editor_block];
    char name[OPENRIG_FAVORITE_NAME];

    (void)event;
    snprintf(name, sizeof(name), "%s %u", openrig_catalog_category_name(block->category),
             (unsigned)block->model + 1);
    openrig_favorite_add(block->category, block->model, block->parameter, name);
    openrig_ui_fav_rows();
    openrig_ui_toast("Saved as a favorite of this board");
}

static void openrig_ui_create_fav(lv_obj_t* screen)
{
    lv_obj_t* button;

    fav_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(fav_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(fav_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(fav_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(fav_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 400,
                                       LV_TEXT_ALIGN_LEFT), "PRESETS");
    button = openrig_ui_box(fav_panel, 500, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_fav_save_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 16, 108,
                                       LV_TEXT_ALIGN_CENTER), "SAVE FAV");
    fav_save_button = button;
    button = openrig_ui_box(fav_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_fav_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");
    fav_list = lv_obj_create(fav_panel);
    lv_obj_set_size(fav_list, 712, 292);
    lv_obj_set_pos(fav_list, 20, 66);
    lv_obj_set_scroll_dir(fav_list, LV_DIR_VER);
    lv_obj_set_style_bg_color(fav_list, lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(fav_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fav_list, 0, LV_PART_MAIN);
    lv_obj_add_flag(fav_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_presets(lv_obj_t* screen)
{
    lv_obj_t* label;
    preset_panel = openrig_ui_box(screen, 0, OPENRIG_UI_HEADER_HEIGHT, 800, OPENRIG_UI_VIEW_HEIGHT, OPENRIG_UI_COLOR_BG, 0);
    for (uint8_t slot = 0; slot < OPENRIG_PRESET_COUNT; slot++)
    {
        uint8_t row = slot / 4;
        uint8_t column = slot % 4;
        lv_coord_t x = 20 + (column * 190);
        lv_coord_t y = 4 + (row * 84);
        char number[8];

        preset_card[slot] = openrig_ui_box(preset_panel, x, y, 180, 78,
                                            OPENRIG_UI_COLOR_EMPTY, 12);
        lv_obj_add_flag(preset_card[slot], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(preset_card[slot], openrig_ui_preset_event, LV_EVENT_CLICKED,
                            &preset_slot_context[slot]);
        lv_obj_add_event_cb(preset_card[slot], openrig_ui_preset_long_event, LV_EVENT_LONG_PRESSED,
                            &preset_slot_context[slot]);
        snprintf(number, sizeof(number), "%02u", (unsigned)slot + 1);
        label = openrig_ui_label(preset_card[slot], &lv_font_montserrat_20,
                                 OPENRIG_UI_COLOR_MUTED, 0, 0, 38, LV_TEXT_ALIGN_LEFT);
        lv_label_set_text(label, number);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 12, 0);
        preset_grid_name_label[slot] = openrig_ui_wrapped_label(preset_card[slot], &lv_font_montserrat_20,
                                                                 0xFFFFFF, 0, 0,
                                                                 OPENRIG_UI_PRESET_NAME_WIDTH,
                                                                 LV_TEXT_ALIGN_LEFT);
        lv_obj_align(preset_grid_name_label[slot], LV_ALIGN_LEFT_MID, 52, 0);
        lv_label_set_text(preset_grid_name_label[slot], "");
        preset_slot_context[slot] = slot;
    }
    // El borrador que la placa guardó de este preset, si no es lo que suena.
    draft_button = openrig_ui_box(preset_panel, 280, 338, 240, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(draft_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(draft_button, openrig_ui_draft_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(draft_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 12, 240,
                                       LV_TEXT_ALIGN_CENTER), "RESTORE DRAFT");
    lv_obj_add_flag(draft_button, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_blocks(lv_obj_t* screen)
{
    blocks_panel = openrig_ui_box(screen, 0, OPENRIG_UI_HEADER_HEIGHT, 800, OPENRIG_UI_VIEW_HEIGHT, OPENRIG_UI_COLOR_BG, 0);
    block_loading_label = openrig_ui_label(blocks_panel, &lv_font_montserrat_24, OPENRIG_UI_COLOR_MUTED,
                                           0, 150, 800, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(block_loading_label, "Open Blocks to load the current preset");

    // Lanes behind the cards: four rows, a bus from PRE down to B on the left, and one from A
    // down to POST on the right, so the parallel paths meet before the post chain.
    for (uint8_t lane = 0; lane < OPENRIG_UI_LANE_COUNT; lane++)
    {
        const lv_coord_t centre = OPENRIG_UI_LANE_TOP + (lane * OPENRIG_UI_LANE_ROW_PITCH) +
                                  (OPENRIG_UI_LANE_CARD_HEIGHT / 2);

        lane_line[lane] = openrig_ui_box(blocks_panel, 58, centre, 726, 2, OPENRIG_UI_COLOR_LINE, 1);
        lane_label[lane] = openrig_ui_label(blocks_panel, &lv_font_montserrat_14,
                                            OPENRIG_UI_COLOR_MUTED, 8, centre - 9, 46,
                                            LV_TEXT_ALIGN_LEFT);
        lv_label_set_text(lane_label[lane], lane_name[lane]);
        lv_obj_add_flag(lane_line[lane], LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lane_label[lane], LV_OBJ_FLAG_HIDDEN);
    }
    lane_bus_left = openrig_ui_box(blocks_panel, 58,
                                  OPENRIG_UI_LANE_TOP + (OPENRIG_UI_LANE_CARD_HEIGHT / 2), 2,
                                  (2 * OPENRIG_UI_LANE_ROW_PITCH) + 2, OPENRIG_UI_COLOR_LINE, 1);
    lane_bus_right = openrig_ui_box(blocks_panel, 782,
                                   OPENRIG_UI_LANE_TOP + OPENRIG_UI_LANE_ROW_PITCH +
                                   (OPENRIG_UI_LANE_CARD_HEIGHT / 2), 2,
                                   (2 * OPENRIG_UI_LANE_ROW_PITCH) + 2, OPENRIG_UI_COLOR_LINE, 1);
    lv_obj_add_flag(lane_bus_left, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(lane_bus_right, LV_OBJ_FLAG_HIDDEN);
    for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
    {
        uint8_t row = block / 7;
        uint8_t column = block % 7;
        lv_coord_t x = 18 + (column * 110);
        lv_coord_t y = 8 + (row * 162);

        block_card[block] = openrig_ui_box(blocks_panel, x, y, 104, 154,
                                            OPENRIG_UI_COLOR_OFF, 12);
        lv_obj_add_flag(block_card[block], LV_OBJ_FLAG_CLICKABLE);
        block_context[block].id = block;
        block_context[block].long_pressed = 0;
        lv_obj_add_event_cb(block_card[block], openrig_ui_block_event, LV_EVENT_PRESSED,
                            &block_context[block]);
        lv_obj_add_event_cb(block_card[block], openrig_ui_block_event, LV_EVENT_LONG_PRESSED,
                            &block_context[block]);
        lv_obj_add_event_cb(block_card[block], openrig_ui_block_event, LV_EVENT_CLICKED,
                            &block_context[block]);
        block_icon[block] = openrig_ui_icon(block_card[block], openrig_icon_large[OPENRIG_ICON_UNKNOWN],
                                            (104 - 48) / 2, 12);
        block_model_label[block] = openrig_ui_wrapped_label(block_card[block], &lv_font_montserrat_20,
                                                            0xFFFFFF, 4, 66, OPENRIG_UI_BLOCK_NAME_WIDTH,
                                                            LV_TEXT_ALIGN_CENTER);
        block_category_label[block] = openrig_ui_label(block_card[block], &lv_font_montserrat_14,
                                                        OPENRIG_UI_COLOR_MUTED, 4, 124, 96,
                                                        LV_TEXT_ALIGN_CENTER);
    }
    block_hint_label = openrig_ui_label(blocks_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                        256, 346, 272, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(block_hint_label, "Tap: toggle  |  Hold: settings");
    lv_obj_add_flag(block_hint_label, LV_OBJ_FLAG_HIDDEN);

    split_button = openrig_ui_box(blocks_panel, 664, 334, 120, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(split_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(split_button, openrig_ui_split_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(split_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT,
                                       0, 11, 120, LV_TEXT_ALIGN_CENTER), "SPLIT");

    // Move mode: MOVE turns it on and DONE turns it off; EARLIER and LATER act on the chosen block.
    chain_move_button = openrig_ui_box(blocks_panel, 536, 334, 120, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(chain_move_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(chain_move_button, openrig_ui_chain_move_toggle_event, LV_EVENT_CLICKED, NULL);
    chain_move_label = openrig_ui_label(chain_move_button, &lv_font_montserrat_14,
                                        OPENRIG_UI_COLOR_ACCENT, 0, 11, 120, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(chain_move_label, "MOVE");
    chain_move_earlier = openrig_ui_box(blocks_panel, 20, 334, 110, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(chain_move_earlier, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(chain_move_earlier, openrig_ui_chain_move_event, LV_EVENT_CLICKED,
                        (void*)(intptr_t)-1);
    lv_label_set_text(openrig_ui_label(chain_move_earlier, &lv_font_montserrat_14,
                                       OPENRIG_UI_COLOR_ACCENT, 0, 11, 110, LV_TEXT_ALIGN_CENTER),
                      LV_SYMBOL_LEFT " EARLIER");
    chain_move_later = openrig_ui_box(blocks_panel, 138, 334, 110, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(chain_move_later, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(chain_move_later, openrig_ui_chain_move_event, LV_EVENT_CLICKED,
                        (void*)(intptr_t)1);
    lv_label_set_text(openrig_ui_label(chain_move_later, &lv_font_montserrat_14,
                                       OPENRIG_UI_COLOR_ACCENT, 0, 11, 110, LV_TEXT_ALIGN_CENTER),
                      "LATER " LV_SYMBOL_RIGHT);
    lv_obj_add_flag(chain_move_earlier, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(chain_move_later, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_global(lv_obj_t* screen)
{
    global_panel = openrig_ui_box(screen, 0, OPENRIG_UI_HEADER_HEIGHT, 800, OPENRIG_UI_VIEW_HEIGHT, OPENRIG_UI_COLOR_BG, 0);
    for (uint8_t index = 0; index < OPENRIG_UI_GLOBAL_SLIDER_COUNT; index++)
    {
        lv_obj_t* card = openrig_ui_box(global_panel, 20 + (index * 192), 8, 176, 150,
                                        OPENRIG_UI_COLOR_PANEL, 12);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, openrig_ui_global_learn_event, LV_EVENT_LONG_PRESSED,
                            (void*)(intptr_t)index);
        lv_obj_t* name = openrig_ui_label(card, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED,
                                          8, 10, 160, LV_TEXT_ALIGN_CENTER);

        lv_label_set_text(name, global_slider_def[index].name);
        global_value_label[index] = openrig_ui_label(card, &lv_font_montserrat_30, 0xFFFFFF,
                                                     8, 44, 160, LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(global_value_label[index], "--");
        global_slider[index] = lv_slider_create(card);
        lv_obj_set_pos(global_slider[index], 18, 112);
        lv_obj_set_size(global_slider[index], 140, 20);
        lv_slider_set_range(global_slider[index], 0, 127);
        lv_obj_set_style_bg_color(global_slider[index], lv_color_hex(OPENRIG_UI_COLOR_OFF),
                                  LV_PART_MAIN);
        lv_obj_set_style_bg_color(global_slider[index], lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                                  LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(global_slider[index], lv_color_hex(0xFFFFFF), LV_PART_KNOB);
        global_slider_context[index].id = index;
        global_slider_context[index].kind = OPENRIG_SLIDER_GLOBAL;
        lv_obj_add_event_cb(global_slider[index], openrig_ui_slider_event, LV_EVENT_VALUE_CHANGED,
                            &global_slider_context[index]);
    }

    for (uint8_t index = 0; index < OPENRIG_UI_GLOBAL_TOGGLE_COUNT; index++)
    {
        lv_obj_t* name;

        global_toggle[index] = openrig_ui_box(global_panel, 20 + ((index % 4) * 192), 168 + ((index / 4) * 82), 176, 76,
                                              OPENRIG_UI_COLOR_OFF, 12);
        lv_obj_add_flag(global_toggle[index], LV_OBJ_FLAG_CLICKABLE);
        global_toggle_context[index] = index;
        lv_obj_add_event_cb(global_toggle[index], openrig_ui_toggle_event, LV_EVENT_CLICKED,
                            &global_toggle_context[index]);
        name = openrig_ui_label(global_toggle[index], &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED,
                                4, 8, 168, LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(name, global_toggle_def[index].name);
        global_toggle_state[index] = openrig_ui_label(global_toggle[index], &lv_font_montserrat_20,
                                                      0xFFFFFF, 4, 42, 168, LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(global_toggle_state[index], "--");
    }

    // The pedal's own auto-save: it is paused while this board is connected.
    {
        lv_obj_t* card_name;

        autosave_card = openrig_ui_box(global_panel, 404, 250, 176, 76, OPENRIG_UI_COLOR_OFF, 12);
        lv_obj_add_flag(autosave_card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(autosave_card, openrig_ui_autosave_event, LV_EVENT_CLICKED, NULL);
        card_name = openrig_ui_label(autosave_card, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 4, 8,
                                     168, LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(card_name, "PEDAL SAVE");
        autosave_state_label = openrig_ui_label(autosave_card, &lv_font_montserrat_20, 0xFFFFFF, 4, 42,
                                                168, LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(autosave_state_label, "--");
    }

    // The four knobs of the pedal: what each one controls.
    {
        lv_obj_t* card_name;

        knob_card = openrig_ui_box(global_panel, 596, 250, 176, 76, OPENRIG_UI_COLOR_OFF, 12);
        lv_obj_add_flag(knob_card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(knob_card, openrig_ui_knob_open_event, LV_EVENT_CLICKED, NULL);
        card_name = openrig_ui_label(knob_card, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 4, 8, 168,
                                     LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(card_name, "KNOBS");
        knob_card_state = openrig_ui_label(knob_card, &lv_font_montserrat_20, 0xFFFFFF, 4, 42, 168,
                                           LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(knob_card_state, "--");
    }

    lv_obj_t* wifi_button = openrig_ui_box(global_panel, 20, 334, 164, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(wifi_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(wifi_button, openrig_ui_wifi_show_event, LV_EVENT_CLICKED, (void*)(intptr_t)1);
    lv_label_set_text(openrig_ui_label(wifi_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT,
                                       0, 12, 164, LV_TEXT_ALIGN_CENTER), "WIFI");

    lv_obj_t* songs_button = openrig_ui_box(global_panel, 196, 334, 196, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(songs_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(songs_button, openrig_ui_songs_event, LV_EVENT_LONG_PRESSED, NULL);
    lv_label_set_text(openrig_ui_label(songs_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT,
                                       0, 12, 196, LV_TEXT_ALIGN_CENTER), "HOLD: SONGS MODE");

    // Second Global page: the pedal settings the cards have no room for.
    lv_obj_t* pedal_button = openrig_ui_box(global_panel, 620, 334, 164, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(pedal_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pedal_button, openrig_ui_global_page_event, LV_EVENT_CLICKED, (void*)(intptr_t)1);
    lv_label_set_text(openrig_ui_label(pedal_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT,
                                       0, 12, 164, LV_TEXT_ALIGN_CENTER),
                      "PEDAL  " LV_SYMBOL_RIGHT);
}

// El mapa de la rejilla de una opción del pedal: sus etiquetas en filas de cuatro. Vive siempre.
static const char** openrig_ui_pedal_map(uint8_t index)
{
    static const char* maps[OPENRIG_UI_PEDAL_CONTROL_COUNT][24];
    const OpenRigPedalControl* def = &pedal_control_def[index];
    uint8_t at = 0;

    for (uint8_t option = 0; (option < def->positions) && (at < 22); option++)
    {
        if ((option != 0) && ((option % 4) == 0))
            maps[index][at++] = "\n";
        maps[index][at++] = def->labels[option];
    }
    maps[index][at] = "";
    return maps[index];
}

static void openrig_ui_create_pedal(lv_obj_t* screen)
{
    lv_obj_t* button;

    pedal_panel = openrig_ui_box(screen, 0, OPENRIG_UI_HEADER_HEIGHT, 800, OPENRIG_UI_VIEW_HEIGHT, OPENRIG_UI_COLOR_BG, 0);
    lv_obj_add_flag(pedal_panel, LV_OBJ_FLAG_HIDDEN);

    for (uint8_t index = 0; index < OPENRIG_UI_PEDAL_CONTROL_COUNT; index++)
    {
        const OpenRigPedalControl* def = &pedal_control_def[index];
        const uint8_t row = (index < 8) ? index : (uint8_t)(index - 8);
        lv_obj_t* card = openrig_ui_box(pedal_panel, (index < 8) ? 16 : 408, 4 + (row * 42), 376, 40,
                                        OPENRIG_UI_COLOR_PANEL, 8);
        lv_obj_t* name = openrig_ui_label(card, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                          10, 11, 152, LV_TEXT_ALIGN_LEFT);

        lv_label_set_text(name, def->name);
        if (def->kind == OPENRIG_PEDAL_CHOICE)
        {
            pedal_slider[index] = lv_slider_create(card);
            lv_obj_set_pos(pedal_slider[index], 168, 11);
            lv_obj_set_size(pedal_slider[index], 124, 18);
            lv_slider_set_range(pedal_slider[index], 0, def->positions - 1);
            lv_obj_set_style_bg_color(pedal_slider[index], lv_color_hex(OPENRIG_UI_COLOR_OFF),
                                      LV_PART_MAIN);
            lv_obj_set_style_bg_color(pedal_slider[index], lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                                      LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(pedal_slider[index], lv_color_hex(0xFFFFFF), LV_PART_KNOB);
            pedal_slider_context[index].id = index;
            pedal_slider_context[index].kind = OPENRIG_SLIDER_PEDAL;
            lv_obj_add_event_cb(pedal_slider[index], openrig_ui_slider_event, LV_EVENT_VALUE_CHANGED,
                                &pedal_slider_context[index]);
            // La opción se elige en una rejilla: un slider de 16 presets no se acierta con el dedo.
            pedal_control[index] = openrig_control_create(pedal_slider[index], 168, 0, 200, 40);
            openrig_control_set(pedal_control[index], OPENRIG_CONTROL_GRID, openrig_ui_pedal_map(index),
                                OPENRIG_UNIT_PCT);
            pedal_value_label[index] = openrig_ui_label(card, &lv_font_montserrat_14, 0xFFFFFF,
                                                        296, 11, 72, LV_TEXT_ALIGN_RIGHT);
            lv_obj_add_flag(pedal_value_label[index], LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            pedal_toggle[index] = openrig_ui_box(card, 168, 3, 198, 34, OPENRIG_UI_COLOR_OFF, 6);
            lv_obj_add_flag(pedal_toggle[index], LV_OBJ_FLAG_CLICKABLE);
            pedal_toggle_context[index] = index;
            if (def->kind == OPENRIG_PEDAL_MOMENTARY)
                lv_obj_add_event_cb(pedal_toggle[index], openrig_ui_pedal_event, LV_EVENT_ALL,
                                    &pedal_toggle_context[index]);
            else
                lv_obj_add_event_cb(pedal_toggle[index], openrig_ui_pedal_event, LV_EVENT_CLICKED,
                                    &pedal_toggle_context[index]);
            pedal_value_label[index] = openrig_ui_label(pedal_toggle[index], &lv_font_montserrat_14,
                                                        0xFFFFFF, 0, 9, 198, LV_TEXT_ALIGN_CENTER);
        }
        lv_label_set_text(pedal_value_label[index], "--");
    }

    // The pedal's own MIDI map.
    button = openrig_ui_box(pedal_panel, 536, 298, 120, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 12, 120,
                                       LV_TEXT_ALIGN_CENTER), "MIDI MAP");

    // El ciclo extendido del footswitch: qué slots entran, los colores de banco y el modo de LED.
    button = openrig_ui_box(pedal_panel, 408, 298, 120, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_ext_cycle_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 12, 120,
                                       LV_TEXT_ALIGN_CENTER), "EXT CYCLE");

    // Back to the Global cards; the right column leaves this corner free.
    button = openrig_ui_box(pedal_panel, 664, 298, 120, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_global_page_event, LV_EVENT_CLICKED, (void*)(intptr_t)0);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT,
                                       0, 12, 120, LV_TEXT_ALIGN_CENTER),
                      LV_SYMBOL_LEFT "  GLOBAL");
}





// Los bloques que se pueden pegar entre sí, como en la app (fx_is_assignable de pod-midi): NAM
// con NAM, Cab con Cab y los asignables entre sí.
static uint8_t openrig_ui_block_compatible(uint8_t src, uint8_t dst)
{
    const uint8_t src_fixed = (uint8_t)((src == 3) || (src == 4) || (src == 12) || (src == 13));
    const uint8_t dst_fixed = (uint8_t)((dst == 3) || (dst == 4) || (dst == 12) || (dst == 13));

    if ((src >= OPENRIG_BLOCK_COUNT) || (dst >= OPENRIG_BLOCK_COUNT))
        return 0;
    if (src_fixed != dst_fixed)
        return 0;
    if (!src_fixed)
        return 1;
    return (uint8_t)(((src == 3) || (src == 4)) == ((dst == 3) || (dst == 4)));
}

// Copia el bloque que está abierto al portapapeles de la placa.
static void openrig_ui_block_copy_event(lv_event_t* event)
{
    (void)event;
    openrig_usb_capture(&ui_snapshot);
    memcpy(block_clipboard.block, ui_snapshot.blocks[editor_block], sizeof(block_clipboard.block));
    memcpy(block_clipboard.eq, ui_snapshot.block_eq[editor_block], sizeof(block_clipboard.eq));
    block_clipboard.eq_valid = ui_snapshot.block_eq_valid[editor_block];
    memcpy(block_clipboard.dyneq, ui_snapshot.block_dyneq[editor_block], sizeof(block_clipboard.dyneq));
    block_clipboard.dyneq_valid = ui_snapshot.block_dyneq_valid[editor_block];
    block_clipboard.tempo_div = ui_snapshot.tempo_div[editor_block];
    block_clipboard.mtap_valid = 0;
    for (uint8_t unit = 0; unit < 2; unit++)
    {
        const uint8_t* bytes = &ui_snapshot.mtap[1 + (unit * 22)];

        if (bytes[0] == editor_block)
        {
            memcpy(block_clipboard.mtap, bytes, sizeof(block_clipboard.mtap));
            block_clipboard.mtap_valid = 1;
        }
    }
    block_clipboard.src = editor_block;
    block_clipboard.valid = 1;
    openrig_ui_toast("Block copied. Open another block or preset and paste it.");
}

// Pega el portapapeles en el bloque que está abierto: se reescribe el estado entero con la foto
// modificada, que es lo que ya sabe hacer la sesión.
static void openrig_ui_block_paste_event(lv_event_t* event)
{
    (void)event;
    if (!block_clipboard.valid)
    {
        openrig_ui_toast("Copy a block first");
        return;
    }
    if (!openrig_ui_block_compatible(block_clipboard.src, editor_block))
    {
        openrig_ui_toast("That block cannot take the copied one");
        return;
    }
    if (openrig_usb_restoring())
        return;
    openrig_usb_capture(&ui_snapshot);
    memcpy(ui_snapshot.blocks[editor_block], block_clipboard.block, sizeof(block_clipboard.block));
    memcpy(ui_snapshot.block_eq[editor_block], block_clipboard.eq, sizeof(block_clipboard.eq));
    ui_snapshot.block_eq_valid[editor_block] = block_clipboard.eq_valid;
    memcpy(ui_snapshot.block_dyneq[editor_block], block_clipboard.dyneq, sizeof(block_clipboard.dyneq));
    ui_snapshot.block_dyneq_valid[editor_block] = block_clipboard.dyneq_valid;
    ui_snapshot.tempo_div[editor_block] = block_clipboard.tempo_div;
    if (block_clipboard.mtap_valid)
    {
        // La unidad 4-Tap del bloque de destino, o la primera libre.
        uint8_t* unit_bytes = NULL;

        for (uint8_t unit = 0; (unit < 2) && (unit_bytes == NULL); unit++)
            if (ui_snapshot.mtap[1 + (unit * 22)] == editor_block)
                unit_bytes = &ui_snapshot.mtap[1 + (unit * 22)];
        for (uint8_t unit = 0; (unit < 2) && (unit_bytes == NULL); unit++)
            if (ui_snapshot.mtap[1 + (unit * 22)] == 0x7F)
                unit_bytes = &ui_snapshot.mtap[1 + (unit * 22)];
        if (unit_bytes != NULL)
        {
            memcpy(unit_bytes, block_clipboard.mtap, sizeof(block_clipboard.mtap));
            unit_bytes[0] = editor_block;
        }
    }
    openrig_ui_toast(openrig_usb_restore(&ui_snapshot) ? "Block pasted" : "The pedal did not take it");
}

static void openrig_ui_create_block_editor(lv_obj_t* screen)
{
    lv_obj_t* back;
    lv_obj_t* back_label;
    lv_obj_t* button;

    block_editor_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_set_style_border_width(block_editor_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(block_editor_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    block_editor_icon = openrig_ui_icon(block_editor_panel, openrig_icon_large[OPENRIG_ICON_UNKNOWN], 12, 2);
    block_editor_title = openrig_ui_label(block_editor_panel, &lv_font_montserrat_24, 0xFFFFFF,
                                          68, 6, 540, LV_TEXT_ALIGN_LEFT);
    // Where this block sits when the split is on: before it, path A, path B or after the merge.
    editor_lane_label = openrig_ui_label(block_editor_panel, &lv_font_montserrat_14,
                                         OPENRIG_UI_COLOR_MUTED, 0, 0, 1, LV_TEXT_ALIGN_LEFT);
    editor_lane_slider = lv_slider_create(block_editor_panel);
    lv_obj_set_pos(editor_lane_slider, 636, 60);
    lv_obj_set_size(editor_lane_slider, 100, 16);
    lv_slider_set_range(editor_lane_slider, 0, 3);
    lv_obj_set_style_bg_color(editor_lane_slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(editor_lane_slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                              LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(editor_lane_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(editor_lane_slider, openrig_ui_editor_lane_event, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_flag(editor_lane_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(editor_lane_slider, LV_OBJ_FLAG_HIDDEN);
    back = openrig_ui_box(block_editor_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back, openrig_ui_editor_back_event, LV_EVENT_CLICKED, NULL);
    back_label = openrig_ui_label(back, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT,
                                  0, 10, 108, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(back_label, "CLOSE");
    // Copiar y pegar un bloque entero, como en la app.
    button = openrig_ui_box(block_editor_panel, 456, 54, 72, 44, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_block_copy_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 14, 72,
                                       LV_TEXT_ALIGN_CENTER), "COPY");
    button = openrig_ui_box(block_editor_panel, 534, 54, 72, 44, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_block_paste_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 14, 72,
                                       LV_TEXT_ALIGN_CENTER), "PASTE");

    for (uint8_t index = 0; index < OPENRIG_BLOCK_PARAMETER_COUNT; index++)
    {
        const uint8_t column = index % 2;
        const uint8_t row = index / 2;
        lv_obj_t* card = openrig_ui_box(block_editor_panel, 12 + (column * 370), 102 + (row * 97), 356, 92,
                                        OPENRIG_UI_COLOR_PANEL, 10);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, openrig_ui_param_learn_event, LV_EVENT_LONG_PRESSED,
                            (void*)(intptr_t)index);

        block_editor_parameter_label[index] =
            openrig_ui_label(card, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                             6, 8, 338, LV_TEXT_ALIGN_CENTER);
        block_editor_slider[index] = lv_slider_create(card);
        lv_obj_set_pos(block_editor_slider[index], 16, 58);
        lv_obj_set_size(block_editor_slider[index], 320, 16);
        lv_slider_set_range(block_editor_slider[index], 0, 127);
        lv_obj_set_style_bg_color(block_editor_slider[index], lv_color_hex(OPENRIG_UI_COLOR_OFF),
                                  LV_PART_MAIN);
        lv_obj_set_style_bg_color(block_editor_slider[index], lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                                  LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(block_editor_slider[index], lv_color_hex(0xFFFFFF), LV_PART_KNOB);
        editor_slider_context[index].id = index;
        editor_slider_context[index].kind = OPENRIG_SLIDER_BLOCK;
        lv_obj_add_event_cb(block_editor_slider[index], openrig_ui_slider_event,
                            LV_EVENT_ALL, &editor_slider_context[index]);
        editor_control[index] = openrig_control_create(block_editor_slider[index], 8, 40, 340, 48);
    }

    // Tempo sync: Delay, Mod 1 and Mod 2 blocks can follow a beat division.
    editor_tempo_label = openrig_ui_label(block_editor_panel, &lv_font_montserrat_14,
                                          OPENRIG_UI_COLOR_MUTED, 12, 310, 120, LV_TEXT_ALIGN_LEFT);
    editor_tempo_slider = lv_slider_create(block_editor_panel);
    lv_obj_set_pos(editor_tempo_slider, 140, 310);
    lv_obj_set_size(editor_tempo_slider, 260, 16);
    lv_slider_set_range(editor_tempo_slider, 0, 6);
    lv_obj_set_style_bg_color(editor_tempo_slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(editor_tempo_slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                              LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(editor_tempo_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(editor_tempo_slider, openrig_ui_editor_division_event, LV_EVENT_VALUE_CHANGED,
                        NULL);
    editor_tempo_control = openrig_control_create(editor_tempo_slider, 140, 294, 600, 40);
    editor_lane_control = openrig_control_create(editor_lane_slider, 612, 54, 128, 44);
    editor_tempo_value = openrig_ui_label(block_editor_panel, &lv_font_montserrat_14, 0xFFFFFF,
                                          560, 310, 180, LV_TEXT_ALIGN_LEFT);
    lv_obj_add_flag(editor_tempo_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(editor_tempo_slider, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(editor_tempo_value, LV_OBJ_FLAG_HIDDEN);

    // Type button: the row between the header and the parameters.
    button = openrig_ui_box(block_editor_panel, 8, 54, 76, 44, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_type_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT,
                                       0, 14, 76, LV_TEXT_ALIGN_CENTER),
                      "TYPE");
    // Microphones: only the cab blocks have them.
    mic_button = openrig_ui_box(block_editor_panel, 184, 54, 70, 44, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(mic_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(mic_button, openrig_ui_mic_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(mic_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT,
                                       0, 14, 70, LV_TEXT_ALIGN_CENTER),
                      "MIC");
    lv_obj_add_flag(mic_button, LV_OBJ_FLAG_HIDDEN);
    // The advanced settings of the preset.
    adv_button = openrig_ui_box(block_editor_panel, 260, 54, 84, 44, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(adv_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(adv_button, openrig_ui_adv_group_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(adv_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 14, 84,
                                       LV_TEXT_ALIGN_CENTER),
                      "EXTRA");
    lv_obj_add_flag(adv_button, LV_OBJ_FLAG_HIDDEN);
    // The model of the block's kind. The amp and cab slots take theirs from TYPE.
    model_button = openrig_ui_box(block_editor_panel, 90, 54, 88, 44, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(model_button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(model_button, openrig_ui_model_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(model_button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 14, 88,
                                       LV_TEXT_ALIGN_CENTER), "MODEL");
    editor_note_label = openrig_ui_label(block_editor_panel, &lv_font_montserrat_14,
                                         OPENRIG_UI_COLOR_ACCENT, 68, 36, 540, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(editor_note_label, "");
    // Los presets de estudio del bloque y los favoritos de la placa.
    button = openrig_ui_box(block_editor_panel, 350, 54, 100, 44, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_fav_open_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 14, 100,
                                       LV_TEXT_ALIGN_CENTER), "PRESETS");

    // The levels of the pedal: the input and the output, like in the Stage.
    lv_label_set_text(openrig_ui_label(block_editor_panel, &lv_font_montserrat_14,
                                       OPENRIG_UI_COLOR_MUTED, 12, 334, 40, LV_TEXT_ALIGN_LEFT), "IN");
    editor_meter_in_fill = openrig_ui_box(openrig_ui_box(block_editor_panel, 40, 340, 330, 8,
                                                         OPENRIG_UI_COLOR_OFF, 3), 0, 0, 1, 12,
                                          OPENRIG_UI_COLOR_ACCENT, 3);
    lv_label_set_text(openrig_ui_label(block_editor_panel, &lv_font_montserrat_14,
                                       OPENRIG_UI_COLOR_MUTED, 386, 334, 40, LV_TEXT_ALIGN_LEFT), "OUT");
    editor_meter_out_fill = openrig_ui_box(openrig_ui_box(block_editor_panel, 422, 340, 320, 8,
                                                          OPENRIG_UI_COLOR_OFF, 3), 0, 0, 1, 12,
                                           OPENRIG_UI_COLOR_IN_TUNE, 3);
    // La entrada y la salida del compresor del bloque, en la franja libre de debajo.
    editor_comp_row = openrig_ui_box(block_editor_panel, 0, 352, 752, 18, OPENRIG_UI_COLOR_BG, 0);
    lv_label_set_text(openrig_ui_label(editor_comp_row, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                       24, 2, 40, LV_TEXT_ALIGN_LEFT), "C IN");
    editor_comp_in_fill = openrig_ui_box(openrig_ui_box(editor_comp_row, 70, 4, 320, 10,
                                                       OPENRIG_UI_COLOR_OFF, 3), 0, 0, 1, 10,
                                        OPENRIG_UI_COLOR_ACCENT, 3);
    lv_label_set_text(openrig_ui_label(editor_comp_row, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                       410, 2, 44, LV_TEXT_ALIGN_LEFT), "C OUT");
    editor_comp_out_fill = openrig_ui_box(openrig_ui_box(editor_comp_row, 458, 4, 292, 10,
                                                        OPENRIG_UI_COLOR_OFF, 3), 0, 0, 1, 10,
                                         OPENRIG_UI_COLOR_IN_TUNE, 3);
    lv_obj_add_flag(editor_comp_row, LV_OBJ_FLAG_HIDDEN);
    // La Dynamic EQ del bloque: la ganancia que el pedal mide en cada banda (fw 1.3.73). Comparte
    // franja con la del compresor: un bloque no puede ser las dos cosas.
    editor_dyneq_row = openrig_ui_box(block_editor_panel, 0, 352, 752, 18, OPENRIG_UI_COLOR_BG, 0);
    for (uint8_t band = 0; band < 4; band++)
    {
        char name[8];

        snprintf(name, sizeof(name), "B%u", (unsigned)band + 1);
        lv_label_set_text(openrig_ui_label(editor_dyneq_row, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                           24 + (band * 184), 2, 28, LV_TEXT_ALIGN_LEFT), name);
        editor_dyneq_fill[band] = openrig_ui_box(openrig_ui_box(editor_dyneq_row, 54 + (band * 184), 4, 150, 10,
                                                               OPENRIG_UI_COLOR_OFF, 3), 0, 0, 1, 10,
                                                OPENRIG_UI_COLOR_ACCENT, 3);
    }
    lv_obj_add_flag(editor_dyneq_row, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(block_editor_panel, LV_OBJ_FLAG_HIDDEN);
}

// Where the fader of a band is: its frequency on the logarithmic scale.
static lv_coord_t openrig_ui_eq_x(uint8_t band)
{
    const uint8_t cc = adv_buffer[OPENRIG_ADV_EQ][band * 3];
    const float freq = 20.0f * powf(2.0f, ((float)cc * 9.9657843f) / 127.0f);
    const float octave = logf(freq / 20.0f) / logf(2.0f);

    return OPENRIG_EQ_AREA_X + (lv_coord_t)((octave * (float)(OPENRIG_EQ_AREA_W - 40)) / 10.0f);
}

// The same, but counted from the left of the area where the faders live.
static lv_coord_t openrig_ui_eq_rx(uint8_t band)
{
    return openrig_ui_eq_x(band) - OPENRIG_EQ_AREA_X;
}

// Puts every fader where its band is and draws the curve.
static void openrig_ui_eq_draw(void)
{
    char text[24];

    for (uint8_t band = 0; band < OPENRIG_EQ_FADERS; band++)
    {
        const uint8_t gain = adv_buffer[OPENRIG_ADV_EQ][(band * 3) + 1];
        const uint8_t freq = adv_buffer[OPENRIG_ADV_EQ][band * 3];
        const lv_coord_t y = OPENRIG_EQ_AREA_Y +
                             (((127U - gain) * (uint32_t)(OPENRIG_EQ_AREA_H - OPENRIG_EQ_KNOB_H)) / 127U);

        if (band >= eq_band_count)
        {
            lv_obj_add_flag(eq_track[band], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(eq_knob[band], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(eq_caption[band], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(eq_track[band], LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(eq_knob[band], LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(eq_caption[band], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(eq_track[band], openrig_ui_eq_rx(band) - 3, 0);
        lv_obj_set_size(eq_track[band], 6, OPENRIG_EQ_AREA_H - OPENRIG_EQ_KNOB_H);
        lv_obj_set_pos(eq_knob[band], openrig_ui_eq_rx(band) - (OPENRIG_EQ_KNOB_W / 2),
                       y - OPENRIG_EQ_AREA_Y);
        lv_obj_set_pos(eq_caption[band], openrig_ui_eq_rx(band) - 40, 218);
        lv_obj_set_style_bg_color(eq_knob[band],
                                  lv_color_hex(openrig_ui_unsaved_eq_band(band) ? OPENRIG_UI_COLOR_UNSAVED :
                                               ((band == eq_band) ? 0xFFFFFF : OPENRIG_UI_COLOR_ACCENT)),
                                  LV_PART_MAIN);
        snprintf(text, sizeof(text), "%u Hz",
                 (unsigned)(20.0 * pow(2.0, ((double)freq * 9.9657843) / 127.0)));
        lv_label_set_text(eq_caption[band], text);
    }
    openrig_ui_eq_curve(eq_curve_line, adv_buffer[OPENRIG_ADV_EQ], OPENRIG_EQ_AREA_W, OPENRIG_EQ_AREA_H);
}

// The three boxes below: what the selected fader has.
static void openrig_ui_eq_boxes(void)
{
    char text[40];
    char saved_text[24];
    const uint8_t* band = &adv_buffer[OPENRIG_ADV_EQ][eq_band * 3];
    // Lo que la banda tiene en el preset guardado: se enseña detrás cuando no coincide.
    const uint8_t* saved = (saved_ready && (eq_band < OPENRIG_EQ_FADERS)) ?
                           &saved_snapshot.eq_ext[eq_band * 3] : NULL;
    int db10;

    ui_updating = 1;
    lv_slider_set_value(eq_freq_slider, band[0], LV_ANIM_OFF);
    lv_slider_set_value(eq_q_slider, band[2], LV_ANIM_OFF);
    lv_slider_set_value(eq_gain_slider, band[1], LV_ANIM_OFF);
    ui_updating = 0;
    snprintf(text, sizeof(text), "%u Hz",
             (unsigned)(20.0 * pow(2.0, ((double)band[0] * 9.9657843) / 127.0)));
    if ((saved != NULL) && (saved[0] != band[0]))
    {
        snprintf(saved_text, sizeof(saved_text), "%u Hz",
                 (unsigned)(20.0 * pow(2.0, ((double)saved[0] * 9.9657843) / 127.0)));
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " (was %s)", saved_text);
    }
    lv_label_set_text(eq_freq_value, text);
    snprintf(text, sizeof(text), "%.2f", 0.4 * pow(2.0, ((double)band[2] * 4.6438562) / 127.0));
    if ((saved != NULL) && (saved[2] != band[2]))
    {
        snprintf(saved_text, sizeof(saved_text), "%.2f",
                 0.4 * pow(2.0, ((double)saved[2] * 4.6438562) / 127.0));
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " (was %s)", saved_text);
    }
    lv_label_set_text(eq_q_value, text);
    db10 = ((int)band[1] - 64) * 120 / 63;
    snprintf(text, sizeof(text), "%+d.%d dB", db10 / 10, abs(db10) % 10);
    if ((saved != NULL) && (saved[1] != band[1]))
    {
        db10 = ((int)saved[1] - 64) * 120 / 63;
        snprintf(saved_text, sizeof(saved_text), "%+d.%d dB", db10 / 10, abs(db10) % 10);
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " (was %s)", saved_text);
    }
    lv_label_set_text(eq_gain_value, text);
    snprintf(text, sizeof(text), "BAND %u", (unsigned)eq_band + 1);
    lv_label_set_text(eq_band_caption, text);
}

// Writes the EQ of this block: the firmware 1.3.77+ takes the trailing block byte.
static void openrig_ui_eq_send(void)
{
    uint8_t payload[40];

    payload[0] = 0x7F;
    memcpy(&payload[1], adv_buffer[OPENRIG_ADV_EQ], 32);
    payload[33] = adv_buffer[OPENRIG_ADV_EQ_CUT][0];
    payload[34] = adv_buffer[OPENRIG_ADV_EQ_CUT][1];
    payload[35] = eq_block;
    openrig_usb_send_advanced(OPENRIG_CMD_FX_SET_EQ, payload, 36);
}

// Where an object is on the screen: the sum of the position of its parents.
static lv_coord_t openrig_ui_abs_x(lv_obj_t* object)
{
    lv_coord_t total = 0;

    while (object != NULL)
    {
        total += lv_obj_get_x(object);
        object = lv_obj_get_parent(object);
    }
    return total;
}

static lv_coord_t openrig_ui_abs_y(lv_obj_t* object)
{
    lv_coord_t total = 0;

    while (object != NULL)
    {
        total += lv_obj_get_y(object);
        object = lv_obj_get_parent(object);
    }
    return total;
}

// La unidad 4-Tap del bloque que está abierto, o 0xFF si no tiene ninguna.
static uint8_t openrig_ui_mtap_unit_of(uint8_t block)
{
    for (uint8_t unit = 0; unit < 2; unit++)
        if (adv_buffer[OPENRIG_ADV_MTAP][1 + (unit * 22)] == block)
            return unit;
    return 0xFF;
}

static uint8_t* openrig_ui_mtap_bytes(void)
{
    return &adv_buffer[OPENRIG_ADV_MTAP][1 + (mtap_unit * 22)];
}

// El tiempo de un tap (14 bits) y su nivel.
static uint16_t openrig_ui_mtap_time(uint8_t tap)
{
    const uint8_t* bytes = openrig_ui_mtap_bytes();

    return (uint16_t)(((bytes[2 + (tap * 5)] & 0x7FU) << 7) | (bytes[3 + (tap * 5)] & 0x7FU));
}

static uint8_t openrig_ui_mtap_level(uint8_t tap)
{
    return (uint8_t)(openrig_ui_mtap_bytes()[6 + (tap * 5)] & 0x7FU);
}

static void openrig_ui_mtap_set(uint8_t tap, uint16_t time, uint8_t level)
{
    uint8_t* bytes = openrig_ui_mtap_bytes();

    bytes[2 + (tap * 5)] = (uint8_t)((time >> 7) & 0x7FU);
    bytes[3 + (tap * 5)] = (uint8_t)(time & 0x7FU);
    bytes[6 + (tap * 5)] = (uint8_t)(level & 0x7FU);
}

// Dónde va un tap en la franja. En Sync la franja son dos veces Time (como en la app) y en Free
// los 2000 ms que cabe la línea de retardo.
static void openrig_ui_mtap_place(uint8_t tap)
{
    const uint8_t free_mode = (uint8_t)(openrig_ui_mtap_bytes()[1] & 1U);
    const uint32_t span = free_mode ? 16383U : (2U * 8192U);
    const lv_coord_t x = (lv_coord_t)(((uint32_t)openrig_ui_mtap_time(tap) *
                                       (OPENRIG_MTAP_AREA_W - OPENRIG_MTAP_MARKER)) / span);
    const lv_coord_t y = (lv_coord_t)(((uint32_t)(127U - openrig_ui_mtap_level(tap)) *
                                       (OPENRIG_MTAP_AREA_H - OPENRIG_MTAP_MARKER)) / 127U);

    lv_obj_set_pos(mtap_marker[tap], x, y);
}

static void openrig_ui_mtap_draw(void)
{
    char text[64];
    char level[16];

    for (uint8_t tap = 0; tap < 4; tap++)
        openrig_ui_mtap_place(tap);
    if (mtap_drag < 4)
    {
        const uint8_t free_mode = (uint8_t)(openrig_ui_mtap_bytes()[1] & 1U);
        const uint16_t time = openrig_ui_mtap_time(mtap_drag);
        const uint8_t lvl = openrig_ui_mtap_level(mtap_drag);

        if (lvl == 0)
            snprintf(level, sizeof(level), "Off");
        else
            snprintf(level, sizeof(level), "%.1f dB", 20.0 * log10(((double)lvl / 127.0) * 0.6));
        if (free_mode)
            snprintf(text, sizeof(text), "TAP %u: %.0f ms, %s", (unsigned)mtap_drag + 1,
                     (double)time * 2000.0 / 16383.0, level);
        else
            snprintf(text, sizeof(text), "TAP %u: %u%% of Time, %s", (unsigned)mtap_drag + 1,
                     (unsigned)(((uint32_t)time * 100U) / 8192U), level);
    }
    else
    {
        snprintf(text, sizeof(text), "Drag a tap: sideways for its time, up or down for its level");
    }
    openrig_ui_set_text_if_changed(mtap_info_label, text);
    lv_label_set_text(mtap_mode_label, (openrig_ui_mtap_bytes()[1] & 1U) ? "FREE (ms)" : "SYNC (share of Time)");
}

static void openrig_ui_mtap_send(void)
{
    uint8_t payload[24];

    payload[0] = 0x7F;
    payload[1] = mtap_unit;
    memcpy(&payload[2], openrig_ui_mtap_bytes(), 22);
    openrig_usb_send_advanced(OPENRIG_CMD_MTAP_SET, payload, sizeof(payload));
}

// El toque en la franja: al pulsar se coge el tap más cercano, al arrastrar se mueve y al soltar
// se manda la unidad al pedal.
static void openrig_ui_mtap_area_event(lv_event_t* event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    lv_indev_t* indev = lv_event_get_indev(event);
    lv_point_t point;
    lv_coord_t local_x;
    lv_coord_t local_y;
    const uint32_t span_w = (uint32_t)(OPENRIG_MTAP_AREA_W - OPENRIG_MTAP_MARKER);
    const uint32_t span_h = (uint32_t)(OPENRIG_MTAP_AREA_H - OPENRIG_MTAP_MARKER);
    uint32_t x;
    uint32_t y;

    if (indev == NULL)
        return;
    lv_indev_get_point(indev, &point);
    local_x = point.x - openrig_ui_abs_x(mtap_area);
    local_y = point.y - openrig_ui_abs_y(mtap_area);

    if (code == LV_EVENT_PRESSED)
    {
        uint8_t best = 0xFF;
        lv_coord_t best_distance = 0;

        for (uint8_t tap = 0; tap < 4; tap++)
        {
            const lv_coord_t dx = (lv_coord_t)(local_x - (lv_obj_get_x(mtap_marker[tap]) + (OPENRIG_MTAP_MARKER / 2)));
            const lv_coord_t dy = (lv_coord_t)(local_y - (lv_obj_get_y(mtap_marker[tap]) + (OPENRIG_MTAP_MARKER / 2)));
            const lv_coord_t distance = (lv_coord_t)((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy));

            if ((distance <= 40) && ((best == 0xFF) || (distance < best_distance)))
            {
                best = tap;
                best_distance = distance;
            }
        }
        mtap_drag = best;
        openrig_ui_mtap_draw();
        return;
    }
    if (mtap_drag >= 4)
        return;
    if (code == LV_EVENT_PRESSING)
    {
        uint32_t time;
        uint8_t level;

        x = (local_x > (OPENRIG_MTAP_MARKER / 2)) ? (uint32_t)(local_x - (OPENRIG_MTAP_MARKER / 2)) : 0U;
        if (x > span_w)
            x = span_w;
        y = (local_y > (OPENRIG_MTAP_MARKER / 2)) ? (uint32_t)(local_y - (OPENRIG_MTAP_MARKER / 2)) : 0U;
        if (y > span_h)
            y = span_h;
        time = (openrig_ui_mtap_bytes()[1] & 1U) ? ((x * 16383U) / span_w) : ((x * 2U * 8192U) / span_w);
        if (time > 16383U)
            time = 16383U;
        level = (uint8_t)(127U - ((y * 127U) / span_h));
        openrig_ui_mtap_set(mtap_drag, (uint16_t)time, level);
        openrig_ui_mtap_draw();
    }
    else if ((code == LV_EVENT_RELEASED) || (code == LV_EVENT_PRESS_LOST))
    {
        openrig_ui_mtap_send();
        mtap_drag = 0xFF;
        openrig_ui_mtap_draw();
    }
}

static void openrig_ui_mtap_open_event(lv_event_t* event)
{
    (void)event;
    mtap_unit = openrig_ui_mtap_unit_of(adv_block);
    if (mtap_unit == 0xFF)
    {
        openrig_ui_toast("This delay has no 4-Tap unit yet");
        return;
    }
    mtap_drag = 0xFF;
    openrig_ui_mtap_draw();
    lv_obj_clear_flag(mtap_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(mtap_panel);
}

static void openrig_ui_mtap_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(mtap_panel, LV_OBJ_FLAG_HIDDEN);
    for (uint8_t index = 0; index < adv_row_count; index++)
        openrig_ui_adv_update_row(index);
}

static void openrig_ui_create_mtap(lv_obj_t* screen)
{
    lv_obj_t* button;

    mtap_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(mtap_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(mtap_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(mtap_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(mtap_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 14, 400,
                                       LV_TEXT_ALIGN_LEFT), "4-TAP TIMELINE");
    // El modo de la unidad, solo lectura: cambiarlo necesita el Time en milisegundos, que la placa
    // no tiene (lo hace la app).
    mtap_mode_label = openrig_ui_label(mtap_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 24, 46, 400,
                                       LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(mtap_mode_label, "SYNC");
    button = openrig_ui_box(mtap_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_mtap_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");

    mtap_area = openrig_ui_box(mtap_panel, OPENRIG_MTAP_AREA_X, OPENRIG_MTAP_AREA_Y, OPENRIG_MTAP_AREA_W,
                               OPENRIG_MTAP_AREA_H, OPENRIG_UI_COLOR_OFF, 6);
    lv_obj_add_flag(mtap_area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(mtap_area, openrig_ui_mtap_area_event, LV_EVENT_ALL, NULL);
    for (uint8_t tap = 0; tap < 4; tap++)
    {
        char name[8];

        snprintf(name, sizeof(name), "%u", (unsigned)tap + 1);
        mtap_marker[tap] = openrig_ui_box(mtap_area, 0, 0, OPENRIG_MTAP_MARKER, OPENRIG_MTAP_MARKER,
                                          OPENRIG_UI_COLOR_ACCENT, 9);
        lv_obj_clear_flag(mtap_marker[tap], LV_OBJ_FLAG_CLICKABLE);
        lv_label_set_text(openrig_ui_label(mtap_marker[tap], &lv_font_montserrat_14, 0x0E1116, 0, 1,
                                           OPENRIG_MTAP_MARKER, LV_TEXT_ALIGN_CENTER), name);
    }
    mtap_info_label = openrig_ui_label(mtap_panel, &lv_font_montserrat_14, 0xFFFFFF, 24, 276, 700,
                                       LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(mtap_info_label, "");
    lv_obj_add_flag(mtap_panel, LV_OBJ_FLAG_HIDDEN);
}

// The touch on the area: it picks the fader and moves its gain.
static void openrig_ui_eq_touch_event(lv_event_t* event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    lv_indev_t* indev = lv_event_get_indev(event);
    lv_obj_t* area = lv_event_get_target(event);
    lv_point_t point;
    uint8_t band = 0xFF;
    lv_coord_t travel = OPENRIG_EQ_AREA_H - OPENRIG_EQ_KNOB_H;
    lv_coord_t local_x;
    lv_coord_t local_y;

    if ((code != LV_EVENT_PRESSED) && (code != LV_EVENT_PRESSING) && (code != LV_EVENT_RELEASED))
        return;
    if (indev == NULL)
        return;
    lv_indev_get_point(indev, &point);
    local_x = point.x - openrig_ui_abs_x(area);
    local_y = point.y - openrig_ui_abs_y(area);
    if (code == LV_EVENT_PRESSED)
    {
        // El nodo que se toca: el más cercano, a 20 px.
        for (uint8_t index = 0; index < eq_band_count; index++)
        {
            const lv_coord_t x = openrig_ui_eq_rx(index);

            if ((local_x >= (x - 20)) && (local_x <= (x + 20)))
            {
                band = index;
                break;
            }
        }
        if (band == 0xFF)
            return;
        eq_drag_band = band;
    }
    else
    {
        // El que se está arrastrando: el nodo sigue al dedo, así que no se vuelve a buscar.
        band = eq_drag_band;
        if (band == 0xFF)
            return;
    }
    eq_band = band;
    if (code == LV_EVENT_RELEASED)
    {
        eq_drag_band = 0xFF;
        openrig_ui_eq_send();
        return;
    }
    {
        int value;
        int freq;
        float octave;

        if (local_y < 0)
            value = 127;
        else if (local_y > travel)
            value = 0;
        else
            value = 127 - ((local_y * 127) / travel);
        adv_buffer[OPENRIG_ADV_EQ][(eq_band * 3) + 1] = (uint8_t)value;

        // Un solo gesto mueve las dos cosas, como en la app: la y es la ganancia y la x la
        // frecuencia, en el mismo eje logarítmico que la curva.
        octave = ((float)local_x * 10.0f) / (float)(OPENRIG_EQ_AREA_W - 40);
        freq = (int)((octave * 127.0f) / 9.9657843f);
        if (freq < 0)
            freq = 0;
        if (freq > 127)
            freq = 127;
        adv_buffer[OPENRIG_ADV_EQ][eq_band * 3] = (uint8_t)freq;
    }
    openrig_ui_eq_draw();
    openrig_ui_eq_boxes();
}

// The three boxes below the faders edit the selected band.
static void openrig_ui_eq_slider_event(lv_event_t* event)
{
    const uint8_t which = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t* slider = lv_event_get_target(event);
    uint8_t* band;

    if (ui_updating)
        return;
    if ((code != LV_EVENT_VALUE_CHANGED) && (code != LV_EVENT_RELEASED))
        return;
    band = &adv_buffer[OPENRIG_ADV_EQ][eq_band * 3];
    if (which == 0)
        band[0] = (uint8_t)lv_slider_get_value(slider);
    else if (which == 1)
        band[2] = (uint8_t)lv_slider_get_value(slider);
    else
        band[1] = (uint8_t)lv_slider_get_value(slider);
    openrig_ui_eq_draw();
    openrig_ui_eq_boxes();
    if (code == LV_EVENT_RELEASED)
        openrig_ui_eq_send();
}

static void openrig_ui_eq_close_event(lv_event_t* event)
{
    (void)event;
    openrig_usb_request_spectrum(OPENRIG_SPECTRUM_OFF);
    lv_obj_add_flag(eq_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_eq_open(uint8_t block, const char* title)
{
    eq_block = block;
    adv_block = block;                  // the EQ panel loads this block's own setting
    eq_band_count = openrig_ui_eq_bands(shown.block[block].model);
    eq_band = 0;
    eq_drag_band = 0xFF;
    openrig_ui_eq_spectrum_reset();
    eq_spectrum_last_ms = openrig_ui_now_ms();
    if (shown.caps.spectrum && (eq_spectrum_mode != 0))
        openrig_usb_request_spectrum(block);
    openrig_ui_adv_menu_event(NULL);       // takes the values the pedal has now
    lv_label_set_text(eq_panel_title, title);
    openrig_ui_eq_draw();
    openrig_ui_eq_boxes();
    lv_obj_clear_flag(eq_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(eq_panel);
    openrig_usb_request_state();
}

static void openrig_ui_eq_cuts_event(lv_event_t* event)
{
    (void)event;
    adv_only_cuts = 1;
    adv_block = eq_block;
    lv_obj_add_flag(adv_dual_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(adv_timeline_button, LV_OBJ_FLAG_HIDDEN);
    for (uint8_t which = 0; which < 3; which++)
        lv_obj_add_flag(adv_preset_button[which], LV_OBJ_FLAG_HIDDEN);
    openrig_ui_adv_menu_event(NULL);
    openrig_ui_adv_rows(adv_block);
    openrig_ui_adv_build_cards();
    lv_label_set_text(adv_panel_title, "EQ CUTS");
    lv_obj_clear_flag(adv_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(adv_panel);
}

static void openrig_ui_create_eq_panel(lv_obj_t* screen)
{
    lv_obj_t* button;
    lv_obj_t* area;

    eq_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(eq_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(eq_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(eq_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    eq_panel_title = openrig_ui_label(eq_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 336,
                                      LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(eq_panel_title, "EQ");
    // Qué parte del espectro se ve: la entrada, la salida, las dos o nada.
    button = openrig_ui_box(eq_panel, 372, 12, 120, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_eq_spectrum_mode_event, LV_EVENT_CLICKED, NULL);
    eq_spectrum_button = button;
    eq_spectrum_label = openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 15, 120,
                                         LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(eq_spectrum_label, "SPEC: IN+OUT");
    button = openrig_ui_box(eq_panel, 500, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_eq_cuts_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "CUTS");
    button = openrig_ui_box(eq_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_eq_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");

    // The area with the faders: the touch picks one and moves it.
    area = lv_obj_create(eq_panel);
    lv_obj_set_pos(area, OPENRIG_EQ_AREA_X, OPENRIG_EQ_AREA_Y);
    lv_obj_set_size(area, OPENRIG_EQ_AREA_W, OPENRIG_EQ_AREA_H + 22);
    lv_obj_set_style_bg_opa(area, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(area, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(area, 0, LV_PART_MAIN);
    lv_obj_clear_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(area, openrig_ui_eq_touch_event, LV_EVENT_ALL, NULL);
    // El espectro, detrás de la curva: la entrada tenue y la salida viva.
    eq_spectrum_in_line = lv_line_create(area);
    lv_obj_set_pos(eq_spectrum_in_line, 0, 0);
    lv_obj_set_size(eq_spectrum_in_line, OPENRIG_EQ_AREA_W, OPENRIG_EQ_AREA_H);
    lv_obj_set_style_line_color(eq_spectrum_in_line, lv_color_hex(OPENRIG_UI_COLOR_ICON_OFF), LV_PART_MAIN);
    lv_obj_set_style_line_width(eq_spectrum_in_line, 1, LV_PART_MAIN);
    eq_spectrum_out_line = lv_line_create(area);
    lv_obj_set_pos(eq_spectrum_out_line, 0, 0);
    lv_obj_set_size(eq_spectrum_out_line, OPENRIG_EQ_AREA_W, OPENRIG_EQ_AREA_H);
    lv_obj_set_style_line_color(eq_spectrum_out_line, lv_color_hex(OPENRIG_UI_COLOR_IN_TUNE), LV_PART_MAIN);
    lv_obj_set_style_line_width(eq_spectrum_out_line, 2, LV_PART_MAIN);
    openrig_ui_eq_spectrum_reset();
    eq_curve_line = lv_line_create(area);
    lv_obj_set_pos(eq_curve_line, 0, 0);
    lv_obj_set_size(eq_curve_line, OPENRIG_EQ_AREA_W, OPENRIG_EQ_AREA_H);
    lv_obj_set_style_line_color(eq_curve_line, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_line_width(eq_curve_line, 2, LV_PART_MAIN);
    for (uint8_t band = 0; band < OPENRIG_EQ_FADERS; band++)
    {
        eq_track[band] = openrig_ui_box(area, 0, 0, 6, OPENRIG_EQ_AREA_H - OPENRIG_EQ_KNOB_H,
                                        OPENRIG_UI_COLOR_OFF, 2);
        eq_knob[band] = openrig_ui_box(area, 0, 0, OPENRIG_EQ_KNOB_W, OPENRIG_EQ_KNOB_H,
                                       OPENRIG_UI_COLOR_ACCENT, 4);
        eq_caption[band] = openrig_ui_label(area, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 0, 218, 80,
                                            LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(eq_caption[band], "");
    }

    // The three boxes below: the frequency, the Q and the gain of the selected band.
    eq_band_caption = openrig_ui_label(eq_panel, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 24, 300, 120,
                                       LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(eq_band_caption, "BAND 1");
    lv_label_set_text(openrig_ui_label(eq_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 160, 300, 180,
                                       LV_TEXT_ALIGN_LEFT), "FREQ");
    lv_label_set_text(openrig_ui_label(eq_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 370, 300, 120,
                                       LV_TEXT_ALIGN_LEFT), "Q");
    lv_label_set_text(openrig_ui_label(eq_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 530, 300, 180,
                                       LV_TEXT_ALIGN_LEFT), "GAIN");
    eq_freq_slider = lv_slider_create(eq_panel);
    lv_obj_set_pos(eq_freq_slider, 160, 326);
    lv_obj_set_size(eq_freq_slider, 180, 14);
    lv_slider_set_range(eq_freq_slider, 0, 127);
    lv_obj_set_style_bg_color(eq_freq_slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(eq_freq_slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(eq_freq_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(eq_freq_slider, openrig_ui_eq_slider_event, LV_EVENT_ALL, (void*)(intptr_t)0);
    eq_q_slider = lv_slider_create(eq_panel);
    lv_obj_set_pos(eq_q_slider, 370, 326);
    lv_obj_set_size(eq_q_slider, 140, 14);
    lv_slider_set_range(eq_q_slider, 0, 127);
    lv_obj_set_style_bg_color(eq_q_slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(eq_q_slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(eq_q_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(eq_q_slider, openrig_ui_eq_slider_event, LV_EVENT_ALL, (void*)(intptr_t)1);
    eq_gain_slider = lv_slider_create(eq_panel);
    lv_obj_set_pos(eq_gain_slider, 530, 326);
    lv_obj_set_size(eq_gain_slider, 180, 14);
    lv_slider_set_range(eq_gain_slider, 0, 127);
    lv_obj_set_style_bg_color(eq_gain_slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(eq_gain_slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(eq_gain_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(eq_gain_slider, openrig_ui_eq_slider_event, LV_EVENT_ALL, (void*)(intptr_t)2);
    eq_freq_value = openrig_ui_label(eq_panel, &lv_font_montserrat_14, 0xFFFFFF, 160, 344, 180,
                                      LV_TEXT_ALIGN_LEFT);
    eq_q_value = openrig_ui_label(eq_panel, &lv_font_montserrat_14, 0xFFFFFF, 370, 344, 140, LV_TEXT_ALIGN_LEFT);
    eq_gain_value = openrig_ui_label(eq_panel, &lv_font_montserrat_14, 0xFFFFFF, 530, 344, 180,
                                      LV_TEXT_ALIGN_LEFT);
    lv_obj_add_flag(eq_panel, LV_OBJ_FLAG_HIDDEN);
}

// The pedal's MIDI map: the rows the user edits and the panel that shows them.
typedef struct
{
    uint8_t type;
    uint8_t channel;
    uint8_t number;
    uint8_t action;
    uint8_t arg0;
    uint8_t arg1;
} OpenRigUiMidiEntry;

static const char* const midi_action_name[28] =
{
    "-", "Select preset", "Bypass", "Tuner", "Trails", "Block on/off", "Block param", "Knob", "Stomp mode",
    "Next preset", "Prev preset", "Save preset", "Split blend", "Split on/off", "Freeze", "Kill dry",
    "Looper tap", "Looper stop", "Looper clear", "Looper level", "Autosave", "Looper tone",
    "Looper reverse", "Looper half", "Tap tempo", "Block type", "Knob lock",
    // La 27 solo existe en el mapa de la placa: el pedal no tiene comando para comparar A/B.
    "A/B compare"
};

static lv_obj_t* midi_panel;
static lv_obj_t* midi_panel_title;
static lv_obj_t* midi_list;
static lv_obj_t* midi_text[OPENRIG_MIDI_MAP_MAX];
static lv_obj_t* midi_mode_button[OPENRIG_MIDI_MAP_MAX];
static lv_obj_t* midi_mode_label[OPENRIG_MIDI_MAP_MAX];
static uint8_t midi_count;
static uint8_t midi_read_count;
static uint32_t midi_rebuild_ms;
static uint32_t midi_learn_seen;
static OpenRigUiMidiEntry midi_entry[OPENRIG_MIDI_MAP_MAX];

// The MIDI learn: the control the user plays while the learn waits for it.
static volatile uint8_t learn_armed;
static volatile uint32_t learn_captured_count;
static uint8_t learn_type = 2;
static uint8_t learn_channel;
static uint8_t learn_number;
static uint8_t learn_action = 1;
static uint8_t learn_press;      // 0 pulsa, 1 tap, 2 hold, 3 por valor (el bit 0 y los bits 1..2 de arg1)
static uint8_t learn_arg0;
static uint8_t learn_arg1;
static lv_obj_t* learn_button;
static lv_obj_t* learn_label;
static lv_obj_t* learn_slider_action;
static lv_obj_t* learn_slider_arg0;
static lv_obj_t* learn_slider_arg1;
static lv_obj_t* learn_slider_press;

// A learn started from a preset or a parameter: what the control it captures will do.
static volatile uint8_t learn_target_armed;
static uint8_t learn_target_action;
static uint8_t learn_target_arg0;
static uint8_t learn_target_arg1;

// Starts a learn for something the screen already knows (a preset, one of a block's parameters).
static void openrig_ui_midi_learn_start(uint8_t action, uint8_t arg0, uint8_t arg1, const char* what)
{
    char text[96];

    learn_target_action = action;
    learn_target_arg0 = arg0;
    learn_target_arg1 = arg1;
    learn_target_armed = 1;
    learn_armed = 0;
    snprintf(text, sizeof(text), "MIDI learn: play a control for %s", what);
    openrig_ui_toast(text);
}

// The MIDI arrives from the Bluetooth controller or the MIDI port; the editor listens to it.
static void openrig_ui_midi_learn_callback(uint8_t type, uint8_t channel, uint8_t number, uint8_t value)
{
    // The board's own map runs what it knows, exactly as the app does for its Bluetooth
    // controllers: the message becomes an action sent to the pedal as SysEx. The time it arrived
    // is what makes the tap and the hold.
    openrig_router_on_midi(type, channel, number, value, openrig_ui_now_ms());
    if (!learn_armed && !learn_target_armed)
        return;
    learn_type = type;
    learn_channel = channel;
    learn_number = number;
    learn_captured_count++;      // the editor sees the new values when this changes
}

enum OpenRigUiMidiField
{
    OPENRIG_MIDI_TYPE = 0,
    OPENRIG_MIDI_CHANNEL,
    OPENRIG_MIDI_NUMBER,
    OPENRIG_MIDI_ACTION,
    OPENRIG_MIDI_ARG0,
    OPENRIG_MIDI_ARG1
};

// Which map the panel shows: 0 the pedal's table (a controller plugged into the pedal), 1 the
// board's own map, which is what its Bluetooth controller uses (as the app keeps its own).
static uint8_t midi_mode = 1;

// Lo que la tabla del pedal guarda en arg1: el argumento propio de la acción, el bit de «por
// valor» (bit 0) y el tap/hold (bits 1..2). Desde el firmware 1.4.0 el bit 0 de la acción 1 es
// la parte alta del slot, así que ahí tiene que ir a cero.
static uint8_t openrig_ui_midi_pedal_arg1(uint8_t action, uint8_t arg1, uint8_t press, uint8_t by_value)
{
    uint8_t value = openrig_press_pedal_arg1(action, arg1, press, by_value);

    if ((action == 1) && shown.caps.select_slot_high)
        value = (uint8_t)(value & ~0x01U);

    return value;
}

static uint8_t openrig_ui_midi_count(void)
{
    return (midi_mode == 0) ? midi_count : openrig_router_count();
}

static void openrig_ui_midi_get(uint8_t index, OpenRigUiMidiEntry* out)
{
    if (midi_mode == 0)
    {
        *out = midi_entry[index];
        return;
    }
    {
        const OpenRigRouterEntry* entry = openrig_router_entry(index);

        out->type = entry->type;
        out->channel = entry->channel;
        out->number = entry->number;
        out->action = entry->action;
        out->arg0 = entry->arg0;
        out->arg1 = entry->arg1;
    }
}

static void openrig_ui_midi_set(uint8_t index, const OpenRigUiMidiEntry* value)
{
    if (midi_mode == 0)
    {
        OpenRigUiMidiEntry local = *value;

        local.arg1 = openrig_ui_midi_pedal_arg1(local.action, local.arg1,
                                                (uint8_t)((local.arg1 >> 1) & 0x03U),
                                                (uint8_t)(local.arg1 & 0x01U));
        midi_entry[index] = local;
        return;
    }
    {
        OpenRigRouterEntry entry = { value->type, value->channel, value->number, value->action,
                                     value->arg0, value->arg1 };

        openrig_router_replace(index, &entry);
    }
}

static uint8_t openrig_ui_midi_put(const OpenRigUiMidiEntry* value)
{
    OpenRigRouterEntry entry = { value->type, value->channel, value->number, value->action, value->arg0,
                                 value->arg1 };

    if (midi_mode == 0)
    {
        OpenRigUiMidiEntry local = *value;

        if (midi_count >= OPENRIG_MIDI_MAP_MAX)
            return 0;
        local.arg1 = openrig_ui_midi_pedal_arg1(local.action, local.arg1,
                                                (uint8_t)((local.arg1 >> 1) & 0x03U),
                                                (uint8_t)(local.arg1 & 0x01U));
        midi_entry[midi_count] = local;
        midi_count++;
        return 1;
    }
    return openrig_router_append(&entry);
}

static void openrig_ui_midi_drop(uint8_t index)
{
    if (midi_mode != 0)
    {
        openrig_router_remove(index);
        return;
    }
    for (uint8_t row = index; (row + 1) < midi_count; row++)
        midi_entry[row] = midi_entry[row + 1];
    if (midi_count > 0)
        midi_count--;
}

static void openrig_ui_midi_wipe(void)
{
    if (midi_mode == 0)
        midi_count = 0;
    else
        openrig_router_clear();
}

// Máscara de modos que admite una entrada: bit 0 al pulsar, bit 1 tap, bit 2 hold, bit 3 por valor.
// En la tabla del pedal el «por valor» solo lo admite su firmware para las acciones que cambian
// siguiendo el valor (fw/midi_map.h: mm_by_value); en el mapa de la placa, solo las que la placa
// puede forzar (los loops en reverso o a media velocidad se quedan fuera).
static uint8_t openrig_ui_midi_mode_mask(uint8_t action)
{
    uint8_t mask = 0x01U;

    if (openrig_press_allows_mode(action))
        mask |= 0x06U;
    if (midi_mode == 0)
    {
        if (openrig_press_pedal_switch(action) && (action != 1))
            mask |= 0x08U;
    }
    else if (openrig_press_is_switch(action))
    {
        mask |= 0x08U;
    }
    return mask;
}

// Estado actual de una entrada (0 al pulsar, 1 tap, 2 hold, 3 por valor) limitado a la máscara.
// En la tabla del pedal sale de arg1 (bits 1..2 y bit 0); en el mapa de la placa, de los flags
// del router.
static uint8_t openrig_ui_midi_mode(uint8_t index, uint8_t action, uint8_t mask)
{
    uint8_t press;
    uint8_t by_value;

    if (midi_mode == 0)
    {
        OpenRigUiMidiEntry local;

        openrig_ui_midi_get(index, &local);
        press = (uint8_t)((local.arg1 >> 1) & 0x03U);
        by_value = (uint8_t)(local.arg1 & 0x01U);
    }
    else
    {
        press = openrig_router_press(index);
        by_value = openrig_router_by_value(index);
    }
    if ((by_value != 0) && ((mask & 0x08U) != 0))
        return 3;
    if ((press == 1) && ((mask & 0x02U) != 0))
        return 1;
    if ((press == 2) && ((mask & 0x04U) != 0))
        return 2;
    return 0;
}

// El texto del modo que se ve en la fila: «-» cuando la entrada no admite ningún modo aparte
// del de siempre.
static const char* openrig_ui_midi_mode_text(uint8_t mode, uint8_t mask)
{
    if (mask == 0x01U)
        return "-";
    switch (mode)
    {
        case 1: return "TAP";
        case 2: return "HOLD";
        case 3: return "VALUE";
        default: return "PRESS";
    }
}

// Cambia el modo de una entrada. En la tabla del pedal el modo va en arg1 (bits 1..2 y bit 0) y
// el argumento propio de la acción en los bits altos; en el mapa de la placa va aparte, en los
// flags del router.
static void openrig_ui_midi_set_mode(uint8_t index, uint8_t mode)
{
    if (index >= openrig_ui_midi_count())
        return;
    if (midi_mode == 0)
    {
        OpenRigUiMidiEntry local;

        openrig_ui_midi_get(index, &local);
        local.arg1 = (uint8_t)(local.arg1 & 0xF8U);
        if (mode == 3)
            local.arg1 |= 0x01U;
        else if (mode == 1)
            local.arg1 |= 0x02U;
        else if (mode == 2)
            local.arg1 |= 0x04U;
        openrig_ui_midi_set(index, &local);
    }
    else
    {
        openrig_router_set_flags(index, (mode == 3) ? 0 : mode, (mode == 3) ? 1 : 0);
    }
}

// Al tocar el botón del modo, pasa al siguiente que admita la acción.
static void openrig_ui_midi_mode_event(lv_event_t* event)
{
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    uint8_t allowed[4];
    uint8_t count = 0;
    uint8_t action;
    uint8_t mask;
    uint8_t current;
    uint8_t pos = 0;

    if (index >= openrig_ui_midi_count())
        return;
    action = (midi_mode == 0) ? midi_entry[index].action : openrig_router_entry(index)->action;
    mask = openrig_ui_midi_mode_mask(action);
    if (mask == 0x01U)              // solo al pulsar: no hay por dónde ciclar
        return;
    for (uint8_t mode = 0; mode < 4; mode++)
        if ((mask & (1U << mode)) != 0)
            allowed[count++] = mode;
    current = openrig_ui_midi_mode(index, action, mask);
    while ((pos < count) && (allowed[pos] != current))
        pos++;
    openrig_ui_midi_set_mode(index, allowed[(pos + 1U) % count]);
    lv_obj_clean(midi_list);
    openrig_ui_midi_rows();
}

// Campo de una fila del mapa: tipo y acción por nombre, los números con -10 / -1 / +1 / +10.
static void openrig_ui_midi_control(uint8_t field, lv_obj_t* slider, lv_coord_t x, lv_coord_t y,
                                    lv_coord_t width, lv_coord_t height)
{
    static const char* type[] = { "Note", "CC", "PC", "" };
    static const char* press[] = { "Press", "Tap", "Hold", "Value", "" };
    static const char* action[36];
    const uint8_t actions = (midi_mode == 0) ? 26 : 27;
    const char** map = NULL;
    OpenRigControlMode mode = OPENRIG_CONTROL_NUMBER;

    if (field == OPENRIG_MIDI_TYPE)
        map = type, mode = OPENRIG_CONTROL_GRID;
    else if (field == OPENRIG_MIDI_ACTION)
    {
        uint8_t at = 0;

        for (uint8_t which = 0; which < actions; which++)
        {
            if ((which != 0) && ((which % 4) == 0))
                action[at++] = "\n";
            action[at++] = midi_action_name[which + 1];
        }
        action[at] = "";
        map = action;
        mode = OPENRIG_CONTROL_GRID;
    }
    else if (field > OPENRIG_MIDI_ARG1)
        map = press, mode = OPENRIG_CONTROL_GRID;
    OpenRigControl* control = openrig_control_create(slider, x, y, width, height);

    openrig_control_set(control, mode, map, OPENRIG_UNIT_PCT);
    // El canal se ve como 1..16; el último del slider es "cualquiera".
    if (field == OPENRIG_MIDI_CHANNEL)
        openrig_control_number_format(control, 1, 16, "Any");
}

static void openrig_ui_midi_rows(void)
{
    lv_obj_clean(midi_list);
    for (uint8_t index = 0; index < openrig_ui_midi_count(); index++)
    {
        OpenRigUiMidiEntry local;
        const OpenRigUiMidiEntry* entry = &local;
        const lv_coord_t y = index * 46;
        lv_obj_t* card = openrig_ui_box(midi_list, 4, y, 700, 42, OPENRIG_UI_COLOR_PANEL, 6);
        static const lv_coord_t slider_x[6] = { 6, 70, 134, 196, 418, 492 };
        static const lv_coord_t slider_w[6] = { 60, 60, 58, 218, 70, 70 };
        static const uint8_t slider_max[6] = { 2, 16, 127, 25, 127, 127 };
        // La acción 27 (A/B) solo cabe en el mapa de la placa: la tabla del pedal llega a la 26.
        const uint8_t action_max = (midi_mode == 0) ? 25 : 26;

        openrig_ui_midi_get(index, &local);

        for (uint8_t field = 0; field < 6; field++)
        {
            lv_obj_t* slider = lv_slider_create(card);
            uint8_t value;

            lv_obj_set_pos(slider, slider_x[field], 13);
            lv_obj_set_size(slider, slider_w[field], 16);
            lv_slider_set_range(slider, 0, (field == OPENRIG_MIDI_ACTION) ? action_max : slider_max[field]);
            lv_obj_set_style_bg_color(slider, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
            lv_obj_set_style_bg_color(slider, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
            value = (field == OPENRIG_MIDI_TYPE) ? (uint8_t)(entry->type - 1) :
                    (field == OPENRIG_MIDI_CHANNEL) ? (uint8_t)((entry->channel == 127) ? 16 : entry->channel) :
                    (field == OPENRIG_MIDI_NUMBER) ? entry->number :
                    (field == OPENRIG_MIDI_ACTION) ? (uint8_t)(entry->action - 1) :
                    (field == OPENRIG_MIDI_ARG0) ? entry->arg0 : entry->arg1;
            lv_slider_set_value(slider, value, LV_ANIM_OFF);
            lv_obj_add_event_cb(slider, openrig_ui_midi_slider_event, LV_EVENT_VALUE_CHANGED,
                                (void*)(intptr_t)((index * 8) + field));
            openrig_ui_midi_control(field, slider, slider_x[field], 3, slider_w[field], 36);
        }
        {
            lv_obj_t* remove = openrig_ui_box(card, 652, 3, 44, 36, OPENRIG_UI_COLOR_OFF, 6);

            lv_obj_add_flag(remove, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(remove, openrig_ui_midi_delete_event, LV_EVENT_CLICKED,
                                (void*)(intptr_t)index);
            lv_label_set_text(openrig_ui_label(remove, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 10, 44,
                                               LV_TEXT_ALIGN_CENTER), "X");
        }
        // El modo de la entrada: al pulsar, tap, hold o por valor. Al tocarlo pasa al siguiente.
        {
            const uint8_t mask = openrig_ui_midi_mode_mask(entry->action);
            const uint8_t mode = openrig_ui_midi_mode(index, entry->action, mask);

            midi_mode_button[index] = openrig_ui_box(card, 568, 3, 78, 36, OPENRIG_UI_COLOR_OFF, 6);
            lv_obj_add_flag(midi_mode_button[index], LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(midi_mode_button[index], openrig_ui_midi_mode_event, LV_EVENT_CLICKED,
                                (void*)(intptr_t)index);
            midi_mode_label[index] = openrig_ui_label(midi_mode_button[index], &lv_font_montserrat_14,
                                                     OPENRIG_UI_COLOR_ACCENT, 0, 10, 78,
                                                     LV_TEXT_ALIGN_CENTER);
            lv_label_set_text(midi_mode_label[index], openrig_ui_midi_mode_text(mode, mask));
        }
        midi_text[index] = openrig_ui_label(card, &lv_font_montserrat_14, 0xFFFFFF, 574, 13, 120,
                                            LV_TEXT_ALIGN_LEFT);
        lv_label_set_text(midi_text[index], midi_action_name[entry->action]);
        lv_obj_add_flag(midi_text[index], LV_OBJ_FLAG_HIDDEN);
    }
    openrig_ui_touch_pad(midi_list);
}

static void openrig_ui_midi_slider_event(lv_event_t* event)
{
    const uint32_t code = (uint32_t)(intptr_t)lv_event_get_user_data(event);
    const uint8_t index = (uint8_t)(code / 8);
    const uint8_t field = (uint8_t)(code % 8);
    lv_obj_t* slider = lv_event_get_target(event);
    OpenRigUiMidiEntry local;
    uint8_t value;

    if (ui_updating || (index >= openrig_ui_midi_count()) || (field > OPENRIG_MIDI_ARG1))
        return;
    openrig_ui_midi_get(index, &local);
    value = (uint8_t)lv_slider_get_value(slider);
    if (field == OPENRIG_MIDI_TYPE)
        local.type = (uint8_t)(value + 1);
    else if (field == OPENRIG_MIDI_CHANNEL)
        local.channel = (value == 16) ? 127 : value;
    else if (field == OPENRIG_MIDI_NUMBER)
        local.number = value;
    else if (field == OPENRIG_MIDI_ACTION)
        local.action = (uint8_t)(value + 1);
    else if (field == OPENRIG_MIDI_ARG0)
        local.arg0 = value;
    else
        local.arg1 = value;
    openrig_ui_midi_set(index, &local);
    if (field == OPENRIG_MIDI_ACTION)
    {
        // Al cambiar la acción, la máscara del modo cambia y hay que refrescarlo.
        const uint8_t mask = openrig_ui_midi_mode_mask(local.action);
        lv_label_set_text(midi_text[index], midi_action_name[local.action]);
        lv_label_set_text(midi_mode_label[index],
                          openrig_ui_midi_mode_text(openrig_ui_midi_mode(index, local.action, mask), mask));
    }
}

static void openrig_ui_midi_add_event(lv_event_t* event)
{
    OpenRigUiMidiEntry value;

    (void)event;
    value.type = 2;              // a control change
    value.channel = 0;
    value.number = 0;
    value.action = 2;            // bypass
    value.arg0 = 0;
    value.arg1 = 0;
    if (!openrig_ui_midi_put(&value))
    {
        openrig_ui_toast("The map is full (64 entries)");
        return;
    }
    openrig_ui_midi_rows();
}

static void openrig_ui_midi_delete_event(lv_event_t* event)
{
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    if (index >= openrig_ui_midi_count())
        return;
    openrig_ui_midi_drop(index);
    openrig_ui_midi_rows();
}

static void openrig_ui_midi_clear_event(lv_event_t* event)
{
    (void)event;
    openrig_ui_midi_wipe();
    openrig_ui_midi_rows();
}

static void openrig_ui_midi_save_event(lv_event_t* event)
{
    uint8_t entries[OPENRIG_MIDI_MAP_MAX * 6];
    const uint8_t count = openrig_ui_midi_count();

    (void)event;
    if (midi_mode != 0)
    {
        // The board's own map lives in the board; the pedal's table is the other mode.
        openrig_router_save();
        openrig_ui_toast("The controller map is kept in the board");
        return;
    }
    for (uint8_t index = 0; index < count; index++)
    {
        OpenRigUiMidiEntry local;
        uint8_t* out = &entries[index * 6];

        openrig_ui_midi_get(index, &local);
        out[0] = local.type;
        out[1] = local.channel;
        out[2] = local.number;
        out[3] = local.action;
        out[4] = local.arg0;
        out[5] = local.arg1;
    }
    openrig_usb_midi_map_write(entries, count);
    openrig_ui_toast("MIDI map sent to the pedal");
}

static void openrig_ui_midi_read_event(lv_event_t* event)
{
    (void)event;
    if (midi_mode != 0)
    {
        openrig_ui_toast("READ reads the pedal's table: switch to PEDAL MAP");
        return;
    }
    midi_read_count = 0;
    openrig_usb_midi_map_read();
    openrig_ui_toast("Reading the pedal's MIDI map");
}

// Adds a mapping to the quick setup unless the same control already has one.
static void openrig_ui_midi_quick_add(uint8_t* wire, uint8_t* count, uint8_t type, uint8_t channel,
                                     uint8_t number, uint8_t action, uint8_t arg0, uint8_t arg1)
{
    if (*count >= OPENRIG_MIDI_MAP_MAX)
        return;
    for (uint8_t index = 0; index < *count; index++)
    {
        const uint8_t* entry = &wire[index * 6];

        if ((entry[0] == type) && (entry[1] == channel) && (entry[2] == number))
            return;         // the user already mapped this control: keep it
    }
    {
        uint8_t* out = &wire[(*count) * 6];

        out[0] = type;
        out[1] = channel;
        out[2] = number;
        out[3] = action;
        out[4] = arg0;
        out[5] = arg1;
        (*count)++;
    }
}

// The two quick setups of the app: what the pedal did before v1.3.46, as ordinary mappings.
static void openrig_ui_midi_quick_setup_event(lv_event_t* event)
{
    const uint8_t which = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    uint8_t wire[OPENRIG_MIDI_MAP_MAX * 6];
    uint8_t count = 0;

    (void)event;
    if (midi_mode != 0)
    {
        openrig_ui_toast("The quick setups belong to the pedal's table: switch to PEDAL MAP");
        return;
    }
    for (uint8_t index = 0; index < midi_count; index++)
    {
        uint8_t* out = &wire[count * 6];

        out[0] = midi_entry[index].type;
        out[1] = midi_entry[index].channel;
        out[2] = midi_entry[index].number;
        out[3] = midi_entry[index].action;
        out[4] = midi_entry[index].arg0;
        out[5] = midi_entry[index].arg1;
        count++;
    }
    if (which == 0)
    {
        for (uint8_t number = 0; number < 16; number++)
            openrig_ui_midi_quick_add(wire, &count, 3, 0, number, 1, number, 0);
        openrig_ui_toast("Program Change 0-15 now select the presets 1-16");
    }
    else
    {
        for (uint8_t number = 14; number <= 36; number++)
            openrig_ui_midi_quick_add(wire, &count, 2, 0, number, 7, number, 0);
        openrig_ui_toast("The classic CC 14-36 chart is mapped again");
    }
    midi_count = count;
    for (uint8_t index = 0; index < count; index++)
    {
        const uint8_t* in = &wire[index * 6];

        midi_entry[index].type = in[0];
        midi_entry[index].channel = in[1];
        midi_entry[index].number = in[2];
        midi_entry[index].action = in[3];
        midi_entry[index].arg0 = in[4];
        midi_entry[index].arg1 = in[5];
    }
    lv_obj_clean(midi_list);
    openrig_ui_midi_rows();
    openrig_usb_midi_map_write(wire, count);
}

static void openrig_ui_midi_learn_slider_event(lv_event_t* event)
{
    const uint8_t which = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    lv_obj_t* slider = lv_event_get_target(event);
    char text[64];

    if (ui_updating)
        return;
    if (which == 0)
        learn_action = (uint8_t)(lv_slider_get_value(slider) + 1);
    else if (which == 1)
        learn_arg0 = (uint8_t)lv_slider_get_value(slider);
    else if (which == 2)
        learn_arg1 = (uint8_t)lv_slider_get_value(slider);
    else
        learn_press = (uint8_t)lv_slider_get_value(slider);
    snprintf(text, sizeof(text), "%s%s   A0 %u   A1 %u", midi_action_name[learn_action],
             learn_press == 1 ? " tap" : (learn_press == 2 ? " hold" : (learn_press == 3 ? " by value" : "")),
             learn_arg0, learn_arg1);
    lv_label_set_text(learn_label, text);
}

static void openrig_ui_midi_learn_event(lv_event_t* event)
{
    (void)event;
    if (learn_armed)
    {
        learn_armed = 0;
        lv_label_set_text(learn_label, "Learn cancelled");
        return;
    }
    learn_armed = 1;
    learn_captured_count = 0;
    lv_label_set_text(learn_label, "Play a control on your controller...");
}

// The editor listens to the MIDI that arrives, so a mapping can be learned.
static void openrig_ui_midi_open_event(lv_event_t* event)
{
    (void)event;
    lv_slider_set_range(learn_slider_action, 0, (midi_mode == 0) ? 25 : 26);
    lv_obj_clean(midi_list);
    openrig_ui_midi_rows();
    lv_obj_clear_flag(midi_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(midi_panel);
}

static void openrig_ui_midi_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(midi_panel, LV_OBJ_FLAG_HIDDEN);
}

// El botón grande de arriba alterna entre el mapa del pedal y el de la placa.
static void openrig_ui_midi_map_event(lv_event_t* event)
{
    (void)event;
    midi_mode = midi_mode ? 0 : 1;
    midi_read_count = 0;              // the pedal's table is read again when its map is shown
    if ((midi_mode == 0) && (learn_action > 26))
        learn_action = 26;            // la 27 (A/B) no cabe en la tabla del pedal
    lv_slider_set_range(learn_slider_action, 0, (midi_mode == 0) ? 25 : 26);
    lv_label_set_text(midi_panel_title, midi_mode ? "CONTROLLER MAP" : "PEDAL MAP");
    lv_obj_clean(midi_list);
    openrig_ui_midi_rows();
}

static void openrig_ui_create_midi_panel(lv_obj_t* screen)
{
    lv_obj_t* button;

    midi_panel = openrig_ui_box(screen, 24, 2, 752, 418, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(midi_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(midi_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(midi_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    button = openrig_ui_box(midi_panel, 24, 12, 250, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_map_event, LV_EVENT_CLICKED, NULL);
    midi_panel_title = openrig_ui_label(button, &lv_font_montserrat_20, 0xFFFFFF, 0, 10, 250,
                                        LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(midi_panel_title, "CONTROLLER MAP");
    button = openrig_ui_box(midi_panel, 396, 12, 92, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_add_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 14, 92,
                                       LV_TEXT_ALIGN_CENTER), "ADD");
    button = openrig_ui_box(midi_panel, 494, 12, 92, 44, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_clear_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 14, 92,
                                       LV_TEXT_ALIGN_CENTER), "CLEAR");
    button = openrig_ui_box(midi_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 10, 108,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");
    button = openrig_ui_box(midi_panel, 24, 60, 120, 28, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_learn_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 7, 120,
                                       LV_TEXT_ALIGN_CENTER), "LEARN");
    learn_button = button;
    learn_slider_action = lv_slider_create(midi_panel);
    lv_obj_set_pos(learn_slider_action, 152, 56);
    lv_obj_set_size(learn_slider_action, 120, 14);
    lv_slider_set_range(learn_slider_action, 0, (midi_mode == 0) ? 25 : 26);
    lv_obj_set_style_bg_color(learn_slider_action, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(learn_slider_action, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(learn_slider_action, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(learn_slider_action, openrig_ui_midi_learn_slider_event, LV_EVENT_VALUE_CHANGED,
                        (void*)(intptr_t)0);
    learn_slider_arg0 = lv_slider_create(midi_panel);
    lv_obj_set_pos(learn_slider_arg0, 280, 64);
    lv_obj_set_size(learn_slider_arg0, 70, 14);
    lv_slider_set_range(learn_slider_arg0, 0, 127);
    lv_obj_set_style_bg_color(learn_slider_arg0, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(learn_slider_arg0, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(learn_slider_arg0, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(learn_slider_arg0, openrig_ui_midi_learn_slider_event, LV_EVENT_VALUE_CHANGED,
                        (void*)(intptr_t)1);
    learn_slider_arg1 = lv_slider_create(midi_panel);
    lv_obj_set_pos(learn_slider_arg1, 358, 64);
    lv_obj_set_size(learn_slider_arg1, 70, 14);
    lv_slider_set_range(learn_slider_arg1, 0, 127);
    lv_obj_set_style_bg_color(learn_slider_arg1, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(learn_slider_arg1, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(learn_slider_arg1, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(learn_slider_arg1, openrig_ui_midi_learn_slider_event, LV_EVENT_VALUE_CHANGED,
                        (void*)(intptr_t)2);
    learn_slider_press = lv_slider_create(midi_panel);
    lv_obj_set_pos(learn_slider_press, 438, 64);
    lv_obj_set_size(learn_slider_press, 60, 14);
    lv_slider_set_range(learn_slider_press, 0, 3);
    lv_obj_set_style_bg_color(learn_slider_press, lv_color_hex(OPENRIG_UI_COLOR_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(learn_slider_press, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(learn_slider_press, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(learn_slider_press, openrig_ui_midi_learn_slider_event, LV_EVENT_VALUE_CHANGED,
                        (void*)(intptr_t)3);
    openrig_ui_midi_control(OPENRIG_MIDI_ACTION, learn_slider_action, 152, 56, 200, 34);
    openrig_ui_midi_control(OPENRIG_MIDI_ARG0, learn_slider_arg0, 358, 56, 60, 34);
    openrig_ui_midi_control(OPENRIG_MIDI_ARG1, learn_slider_arg1, 424, 56, 60, 34);
    openrig_ui_midi_control(OPENRIG_MIDI_ARG1 + 1, learn_slider_press, 490, 56, 70, 34);
    learn_label = openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 568, 56, 164,
                                   LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(learn_label, "LEARN, then press your control");

    button = openrig_ui_box(midi_panel, 24, 356, 120, 40, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_read_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 12, 120,
                                       LV_TEXT_ALIGN_CENTER), "READ");
    button = openrig_ui_box(midi_panel, 150, 356, 120, 40, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_save_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 12, 120,
                                       LV_TEXT_ALIGN_CENTER), "SAVE");
    lv_label_set_text(openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 30, 92, 50,
                                       LV_TEXT_ALIGN_LEFT), "TYPE");
    lv_label_set_text(openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 98, 92, 40,
                                       LV_TEXT_ALIGN_LEFT), "CH");
    lv_label_set_text(openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 158, 92, 60,
                                       LV_TEXT_ALIGN_LEFT), "NUM");
    lv_label_set_text(openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 222, 92, 130,
                                       LV_TEXT_ALIGN_LEFT), "ACTION");
    lv_label_set_text(openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 442, 92, 50,
                                       LV_TEXT_ALIGN_LEFT), "A0");
    lv_label_set_text(openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 516, 92, 50,
                                       LV_TEXT_ALIGN_LEFT), "A1");
    lv_label_set_text(openrig_ui_label(midi_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED, 594, 92, 76,
                                       LV_TEXT_ALIGN_LEFT), "MODE");
    button = openrig_ui_box(midi_panel, 278, 356, 220, 40, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_quick_setup_event, LV_EVENT_CLICKED, (void*)(intptr_t)0);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 12, 220,
                                       LV_TEXT_ALIGN_CENTER), "PC 0-15 = presets");
    button = openrig_ui_box(midi_panel, 506, 356, 222, 40, OPENRIG_UI_COLOR_PANEL, 6);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_midi_quick_setup_event, LV_EVENT_CLICKED, (void*)(intptr_t)1);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 12, 222,
                                       LV_TEXT_ALIGN_CENTER), "CC 14-36 chart");

    midi_list = lv_obj_create(midi_panel);
    lv_obj_set_pos(midi_list, 20, 112);
    lv_obj_set_size(midi_list, 712, 238);
    lv_obj_set_scroll_dir(midi_list, LV_DIR_VER);
    lv_obj_set_style_bg_color(midi_list, lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(midi_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(midi_list, 0, LV_PART_MAIN);
    lv_obj_add_flag(midi_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_split(lv_obj_t* screen)
{
    lv_obj_t* close;

    split_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_set_style_border_width(split_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(split_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_label_set_text(openrig_ui_label(split_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 14, 400,
                                       LV_TEXT_ALIGN_LEFT), "PARALLEL SPLIT");
    split_message = openrig_ui_label(split_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                     24, 52, 500, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(split_message, "");
    close = openrig_ui_box(split_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(close, openrig_ui_split_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(close, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT,
                                       0, 12, 108, LV_TEXT_ALIGN_CENTER), "CLOSE");

    for (uint8_t index = 0; index < 3; index++)
    {
        split_toggle[index] = openrig_ui_box(split_panel, 30 + (index * 240), 78, 220, 52,
                                             OPENRIG_UI_COLOR_OFF, 8);
        lv_obj_add_flag(split_toggle[index], LV_OBJ_FLAG_CLICKABLE);
        split_toggle_context[index] = index;
        lv_obj_add_event_cb(split_toggle[index], openrig_ui_split_toggle_event, LV_EVENT_CLICKED,
                            &split_toggle_context[index]);
        lv_label_set_text(openrig_ui_label(split_toggle[index], &lv_font_montserrat_14,
                                           OPENRIG_UI_COLOR_MUTED, 10, 6, 200, LV_TEXT_ALIGN_LEFT),
                          split_toggle_name[index]);
        split_toggle_label[index] = openrig_ui_label(split_toggle[index], &lv_font_montserrat_20,
                                                     0xFFFFFF, 10, 24, 200, LV_TEXT_ALIGN_LEFT);
        lv_label_set_text(split_toggle_label[index], "--");
    }

    for (uint8_t index = 0; index < OPENRIG_UI_SPLIT_SLIDER_COUNT; index++)
    {
        const lv_coord_t x = (index < 3) ? 30 : 392;
        const lv_coord_t y = 146 + ((index < 3) ? index : (index - 3)) * 72;
        lv_obj_t* card = openrig_ui_box(split_panel, x, y, 330, 62, OPENRIG_UI_COLOR_PANEL, 8);

        lv_label_set_text(openrig_ui_label(card, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                           10, 6, 300, LV_TEXT_ALIGN_LEFT),
                          split_slider_name[index]);
        split_slider[index] = lv_slider_create(card);
        lv_obj_set_pos(split_slider[index], 10, 34);
        lv_obj_set_size(split_slider[index], 220, 16);
        lv_slider_set_range(split_slider[index], 0, 127);
        lv_obj_set_style_bg_color(split_slider[index], lv_color_hex(OPENRIG_UI_COLOR_OFF),
                                  LV_PART_MAIN);
        lv_obj_set_style_bg_color(split_slider[index], lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                                  LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(split_slider[index], lv_color_hex(0xFFFFFF), LV_PART_KNOB);
        split_slider_context[index].id = index;
        split_slider_context[index].kind = OPENRIG_SLIDER_PEDAL;
        lv_obj_add_event_cb(split_slider[index], openrig_ui_split_slider_event,
                            LV_EVENT_VALUE_CHANGED, &split_slider_context[index]);
        split_slider_label[index] = openrig_ui_label(card, &lv_font_montserrat_14, 0xFFFFFF,
                                                     240, 32, 80, LV_TEXT_ALIGN_RIGHT);
        lv_label_set_text(split_slider_label[index], "--");
    }
    lv_obj_add_flag(split_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_looper(lv_obj_t* screen)
{
    lv_obj_t* button;

    looper_panel = openrig_ui_box(screen, 0, OPENRIG_UI_HEADER_HEIGHT, 800, OPENRIG_UI_VIEW_HEIGHT, OPENRIG_UI_COLOR_BG, 0);
    lv_obj_add_flag(looper_panel, LV_OBJ_FLAG_HIDDEN);

    for (uint8_t loop = 0; loop < OPENRIG_UI_LOOP_COUNT; loop++)
    {
        lv_obj_t* card = openrig_ui_box(looper_panel, 20 + (loop * 256), 4, 244, 150,
                                        OPENRIG_UI_COLOR_PANEL, 10);
        lv_obj_t* background;

        loop_card[loop] = card;
        loop_context[loop] = loop;
        // Tapping the name selects the loop; the settings below then apply to it.
        loop_title[loop] = openrig_ui_label(card, &lv_font_montserrat_20, 0xFFFFFF, 12, 8, 220,
                                            LV_TEXT_ALIGN_LEFT);
        lv_label_set_text(loop_title[loop], loop_name[loop]);
        lv_obj_add_flag(loop_title[loop], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(loop_title[loop], openrig_ui_loop_select_event, LV_EVENT_CLICKED,
                            &loop_context[loop]);
        loop_state[loop] = openrig_ui_label(card, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                           12, 38, 220, LV_TEXT_ALIGN_LEFT);
        lv_label_set_text(loop_state[loop], "--");
        loop_length[loop] = openrig_ui_label(card, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                            12, 58, 220, LV_TEXT_ALIGN_LEFT);
        lv_label_set_text(loop_length[loop], "--");
        background = openrig_ui_box(card, 12, 84, 220, 10, OPENRIG_UI_COLOR_OFF, 3);
        loop_level_bar[loop] = openrig_ui_box(background, 0, 0, 1, 10, OPENRIG_UI_COLOR_ACCENT, 3);
        loop_peak_mark[loop] = openrig_ui_box(background, 0, 0, 2, 10, OPENRIG_UI_COLOR_IN_TUNE, 1);
        lv_obj_add_flag(loop_peak_mark[loop], LV_OBJ_FLAG_HIDDEN);

        loop_action[loop] = openrig_ui_box(card, 12, 98, 120, 44, OPENRIG_UI_COLOR_OFF, 8);
        lv_obj_add_flag(loop_action[loop], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(loop_action[loop], openrig_ui_loop_action_event, LV_EVENT_CLICKED,
                            &loop_context[loop]);
        loop_action_label[loop] = openrig_ui_label(loop_action[loop], &lv_font_montserrat_20, 0xFFFFFF,
                                                   0, 10, 120, LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(loop_action_label[loop], "--");

        button = openrig_ui_box(card, 142, 98, 42, 44, OPENRIG_UI_COLOR_OFF, 8);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, openrig_ui_loop_stop_event, LV_EVENT_CLICKED, &loop_context[loop]);
        lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                           0, 13, 42, LV_TEXT_ALIGN_CENTER),
                          "STOP");
        button = openrig_ui_box(card, 190, 98, 42, 44, OPENRIG_UI_COLOR_OFF, 8);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, openrig_ui_loop_clear_event, LV_EVENT_CLICKED, &loop_context[loop]);
        lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                           0, 13, 42, LV_TEXT_ALIGN_CENTER),
                          "CLR");
    }

    looper_setting_label = openrig_ui_label(looper_panel, &lv_font_montserrat_20, 0xFFFFFF, 20, 160, 400,
                                            LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(looper_setting_label, "LOOP 1 settings");
    for (uint8_t index = 0; index < OPENRIG_UI_LOOP_SETTING_COUNT; index++)
    {
        const lv_coord_t x = (index < 3) ? 20 : 410;
        const lv_coord_t y = 188 + (((index < 3) ? index : (index - 3)) * 48);
        lv_obj_t* card = openrig_ui_box(looper_panel, x, y, 370, 44, OPENRIG_UI_COLOR_PANEL, 8);

        lv_label_set_text(openrig_ui_label(card, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                           10, 13, 110, LV_TEXT_ALIGN_LEFT),
                          loop_setting_name[index]);
        looper_setting_slider[index] = lv_slider_create(card);
        lv_obj_set_pos(looper_setting_slider[index], 120, 15);
        lv_obj_set_size(looper_setting_slider[index], 180, 16);
        lv_slider_set_range(looper_setting_slider[index], 0, 127);
        lv_obj_set_style_bg_color(looper_setting_slider[index], lv_color_hex(OPENRIG_UI_COLOR_OFF),
                                  LV_PART_MAIN);
        lv_obj_set_style_bg_color(looper_setting_slider[index], lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                                  LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(looper_setting_slider[index], lv_color_hex(0xFFFFFF), LV_PART_KNOB);
        // Only the level comes back from the pedal: the others start flat and keep what is sent.
        lv_slider_set_value(looper_setting_slider[index], 64, LV_ANIM_OFF);
        looper_slider_context[index].id = index;
        looper_slider_context[index].kind = OPENRIG_SLIDER_PEDAL;
        lv_obj_add_event_cb(looper_setting_slider[index], openrig_ui_loop_setting_event,
                            LV_EVENT_VALUE_CHANGED, &looper_slider_context[index]);
        looper_setting_value[index] = openrig_ui_label(card, &lv_font_montserrat_14, 0xFFFFFF,
                                                       306, 13, 54, LV_TEXT_ALIGN_RIGHT);
        lv_label_set_text(looper_setting_value[index], (index == 0) ? "--" : "50%");
    }

    button = openrig_ui_box(looper_panel, 410, 284, 120, 44, OPENRIG_UI_COLOR_OFF, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_loop_reverse_event, LV_EVENT_CLICKED, NULL);
    looper_reverse_label = openrig_ui_label(button, &lv_font_montserrat_14, 0xFFFFFF, 0, 13, 120,
                                            LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(looper_reverse_label, "REVERSE OFF");
    button = openrig_ui_box(looper_panel, 538, 284, 120, 44, OPENRIG_UI_COLOR_OFF, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_loop_half_event, LV_EVENT_CLICKED, NULL);
    looper_half_label = openrig_ui_label(button, &lv_font_montserrat_14, 0xFFFFFF, 0, 13, 120,
                                         LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(looper_half_label, "HALF OFF");
    button = openrig_ui_box(looper_panel, 666, 284, 110, 44, OPENRIG_UI_COLOR_OFF, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_loop_stop_all_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                       0, 13, 110, LV_TEXT_ALIGN_CENTER),
                      "STOP ALL");

    lv_label_set_text(openrig_ui_label(looper_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                       20, 346, 380, LV_TEXT_ALIGN_LEFT),
                      "Loops 2 and 3 follow the length of loop 1");
    looper_memory_label = openrig_ui_label(looper_panel, &lv_font_montserrat_14, OPENRIG_UI_COLOR_MUTED,
                                           410, 346, 366, LV_TEXT_ALIGN_RIGHT);
    lv_label_set_text(looper_memory_label, "Memory --");
}

// Una casilla de la cuadrícula de tipos: el icono de la categoría y su nombre.
#define OPENRIG_UI_TYPE_COLUMNS 4
#define OPENRIG_UI_TYPE_TILE_W   168
#define OPENRIG_UI_TYPE_TILE_H   84
#define OPENRIG_UI_TYPE_TILE_X   176
#define OPENRIG_UI_TYPE_TILE_Y   92

static void openrig_ui_type_add_row(uint8_t kind, uint8_t value, const char* text)
{
    const uint8_t row = type_count[kind];
    const uint8_t category = (kind == 0) ? value : ((kind == 1) ? 32 : 33);
    const OpenRigCategoryStyle* style;
    lv_obj_t* tile;
    lv_obj_t* icon;

    if (row >= OPENRIG_UI_TYPE_ROWS)
        return;
    type_context[kind][row].kind = kind;
    type_context[kind][row].value = value;
    tile = openrig_ui_box(type_list[kind], 6 + ((row % OPENRIG_UI_TYPE_COLUMNS) * OPENRIG_UI_TYPE_TILE_X),
                          6 + ((row / OPENRIG_UI_TYPE_COLUMNS) * OPENRIG_UI_TYPE_TILE_Y),
                          OPENRIG_UI_TYPE_TILE_W, OPENRIG_UI_TYPE_TILE_H, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tile, openrig_ui_type_event, LV_EVENT_CLICKED, &type_context[kind][row]);
    style = openrig_ui_category(category);
    icon = openrig_ui_icon(tile, openrig_icon_small[style->icon], (OPENRIG_UI_TYPE_TILE_W - 32) / 2, 10);
    lv_obj_set_style_img_recolor(icon, lv_color_hex(style->color), LV_PART_MAIN);
    type_row[kind][row] = openrig_ui_label(tile, &lv_font_montserrat_14, 0xFFFFFF, 4, 52,
                                           OPENRIG_UI_TYPE_TILE_W - 8, LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(type_row[kind][row], text);
    type_count[kind] = (uint8_t)(row + 1);
}

// The Bluetooth panel: the devices the scan has found, and connect / disconnect / forget.
static lv_obj_t* bt_panel;
static lv_obj_t* bt_list;
static lv_obj_t* bt_panel_title;
static uint8_t bt_shown_count = 0xFF;
static uint32_t bt_rebuild_ms;

static void openrig_ui_bt_open_event(lv_event_t* event)
{
    (void)event;
    bt_shown_count = 0xFF;              // the list is rebuilt at once
    midi_bluetooth_scan_restart();
    lv_obj_clear_flag(bt_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(bt_panel);
}

static void openrig_ui_bt_close_event(lv_event_t* event)
{
    (void)event;
    lv_obj_add_flag(bt_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_bt_scan_event(lv_event_t* event)
{
    (void)event;
    bt_shown_count = 0xFF;
    midi_bluetooth_scan_restart();
    openrig_ui_toast("Looking for Bluetooth MIDI controllers");
}

static void openrig_ui_bt_connect_event(lv_event_t* event)
{
    const uint8_t index = (uint8_t)(intptr_t)lv_event_get_user_data(event);

    midi_bluetooth_connect(index);
    openrig_ui_toast("Connecting...");
}

static void openrig_ui_bt_disconnect_event(lv_event_t* event)
{
    (void)event;
    midi_bluetooth_disconnect();
    bt_shown_count = 0xFF;
    openrig_ui_toast("Disconnected");
}

static void openrig_ui_bt_forget_event(lv_event_t* event)
{
    (void)event;
    midi_delete_bluetooth_bonds();
    bt_shown_count = 0xFF;
    openrig_ui_toast("The remembered controllers are forgotten");
}

static void openrig_ui_create_bt_panel(lv_obj_t* screen)
{
    lv_obj_t* button;

    bt_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_add_flag(bt_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(bt_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(bt_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    bt_panel_title = openrig_ui_label(bt_panel, &lv_font_montserrat_24, 0xFFFFFF, 24, 12, 400,
                                      LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(bt_panel_title, "BLUETOOTH");
    button = openrig_ui_box(bt_panel, 500, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_bt_scan_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "SCAN");
    button = openrig_ui_box(bt_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_bt_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT, 0, 12, 108,
                                       LV_TEXT_ALIGN_CENTER), "CLOSE");
    bt_list = lv_obj_create(bt_panel);
    lv_obj_set_size(bt_list, 712, 250);
    lv_obj_set_pos(bt_list, 20, 66);
    lv_obj_set_scroll_dir(bt_list, LV_DIR_VER);
    lv_obj_set_style_bg_color(bt_list, lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_border_width(bt_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(bt_list, 0, LV_PART_MAIN);
    button = openrig_ui_box(bt_panel, 24, 324, 180, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_bt_disconnect_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 13, 180,
                                       LV_TEXT_ALIGN_CENTER), "DISCONNECT");
    button = openrig_ui_box(bt_panel, 216, 324, 180, 40, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, openrig_ui_bt_forget_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 13, 180,
                                       LV_TEXT_ALIGN_CENTER), "FORGET ALL");
    lv_obj_add_flag(bt_panel, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_create_type(lv_obj_t* screen)
{
    lv_obj_t* close;

    type_panel = openrig_ui_box(screen, 24, 44, 752, 370, OPENRIG_UI_COLOR_BG, 16);
    lv_obj_set_style_border_width(type_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(type_panel, lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
    type_title = openrig_ui_label(type_panel, &lv_font_montserrat_20, 0xFFFFFF, 24, 16, 560,
                                  LV_TEXT_ALIGN_LEFT);
    lv_label_set_text(type_title, "TYPE");
    close = openrig_ui_box(type_panel, 620, 12, 108, 48, OPENRIG_UI_COLOR_PANEL, 8);
    lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(close, openrig_ui_type_close_event, LV_EVENT_CLICKED, NULL);
    lv_label_set_text(openrig_ui_label(close, &lv_font_montserrat_20, OPENRIG_UI_COLOR_ACCENT,
                                       0, 12, 108, LV_TEXT_ALIGN_CENTER),
                      "CLOSE");

    for (uint8_t kind = 0; kind < 3; kind++)
    {
        type_list[kind] = lv_obj_create(type_panel);
        lv_obj_set_size(type_list[kind], 712, 296);
        lv_obj_set_pos(type_list[kind], 20, 66);
        lv_obj_set_scroll_dir(type_list[kind], LV_DIR_VER);
        lv_obj_set_style_bg_color(type_list[kind], lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
        lv_obj_set_style_border_width(type_list[kind], 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(type_list[kind], 0, LV_PART_MAIN);
        lv_obj_add_flag(type_list[kind], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(type_panel, LV_OBJ_FLAG_HIDDEN);
}

// La cuadrícula se crea al abrir el panel y se tira al cerrarlo: son unas 50 casillas con su icono y
// su nombre, y no tiene sentido tenerlas en memoria todo el tiempo.
static void openrig_ui_type_clear(void)
{
    for (uint8_t kind = 0; kind < 3; kind++)
    {
        lv_obj_clean(type_list[kind]);
        type_count[kind] = 0;
    }
}

static void openrig_ui_type_build(void)
{
    char text[96];

    openrig_ui_type_clear();
    // Effects: the kind first, like the app's card header. The model comes after, in its own list.
    for (uint8_t category = 1; category <= 15; category++)
    {
        if (openrig_catalog_find_model(category, 0) == NULL)
            continue;
        openrig_ui_type_add_row(0, category, openrig_catalog_category_name(category));
    }
    for (uint8_t model = 0; model <= 16; model++)
    {
        const OpenRigCatalogModel* amp = openrig_catalog_find_model(32, model);
        const OpenRigCatalogModel* cab = openrig_catalog_find_model(33, model);

        if (amp != NULL)
        {
            snprintf(text, sizeof(text), "Amp:  %s", amp->name);
            openrig_ui_type_add_row(1, model, text);
        }
        if (cab != NULL)
        {
            snprintf(text, sizeof(text), "Cab:  %s", cab->name);
            openrig_ui_type_add_row(2, model, text);
        }
    }
}

// UNDO y REDO cambian el preset por debajo: los paneles que editan una copia se cierran antes,
// para que el siguiente toque no vuelva a escribir lo deshecho.
static void openrig_ui_header_history_event(lv_event_t* event)
{
    lv_obj_t* const copies[] = { adv_panel, eq_panel, mtap_panel, mic_panel, knob_panel, knob_list_panel };

    openrig_control_close_popup();
    for (size_t index = 0; index < (sizeof(copies) / sizeof(copies[0])); index++)
        lv_obj_add_flag(copies[index], LV_OBJ_FLAG_HIDDEN);
    openrig_usb_request_spectrum(OPENRIG_SPECTRUM_OFF);
    if (lv_event_get_user_data(event) != NULL)
        openrig_ui_redo_event(event);
    else
        openrig_ui_undo_event(event);
}

static lv_obj_t* openrig_ui_header_button(lv_obj_t* header, lv_coord_t x, const char* text,
                                          lv_event_cb_t callback, void* user)
{
    lv_obj_t* button = openrig_ui_box(header, x, 2, 80, 36, OPENRIG_UI_COLOR_PANEL, 8);

    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, user);
    lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 10, 80,
                                       LV_TEXT_ALIGN_CENTER), text);
    return button;
}

// La franja fija de las cinco vistas.
static void openrig_ui_create_header(lv_obj_t* screen)
{
    lv_obj_t* header = openrig_ui_box(screen, 0, 0, 800, OPENRIG_UI_HEADER_HEIGHT, OPENRIG_UI_COLOR_BG, 0);

    header_preset_label = openrig_ui_label(header, &lv_font_montserrat_20, 0xFFFFFF, 14, 9, 310,
                                           LV_TEXT_ALIGN_LEFT);
    lv_label_set_long_mode(header_preset_label, LV_LABEL_LONG_DOT);
    lv_obj_set_height(header_preset_label, lv_font_get_line_height(&lv_font_montserrat_20));
    lv_label_set_text(header_preset_label, "--");

    bpm_label = openrig_ui_label(header, &lv_font_montserrat_20, 0xFFFFFF, 332, 9, 110, LV_TEXT_ALIGN_RIGHT);
    lv_label_set_text(bpm_label, "-- BPM");
    lv_obj_add_flag(bpm_label, LV_OBJ_FLAG_CLICKABLE);      // el BPM a mano
    lv_obj_set_ext_click_area(bpm_label, 10);
    lv_obj_add_event_cb(bpm_label, openrig_ui_tempo_open_event, LV_EVENT_CLICKED, NULL);

    header_usb_label = openrig_ui_label(header, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 456, 9, 32,
                                        LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(header_usb_label, LV_SYMBOL_USB);
    header_bt_label = openrig_ui_label(header, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 492, 9, 28,
                                       LV_TEXT_ALIGN_CENTER);
    lv_label_set_text(header_bt_label, LV_SYMBOL_BLUETOOTH);

    undo_button = openrig_ui_header_button(header, 532, "UNDO", openrig_ui_header_history_event, NULL);
    redo_button = openrig_ui_header_button(header, 620, "REDO", openrig_ui_header_history_event, header);
    openrig_ui_header_button(header, 708, "SAVE", openrig_ui_save_event, NULL);
}

static void openrig_ui_create_navigation(lv_obj_t* screen)
{
    for (uint8_t index = 0; index < OPENRIG_UI_VIEW_COUNT; index++)
    {
        lv_coord_t x = 14 + (index * 156);
        nav_button[index] = openrig_ui_box(screen, x, 422, 146, 54, OPENRIG_UI_COLOR_PANEL, 10);
        lv_obj_set_style_border_side(nav_button[index], LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN);
        lv_obj_set_style_border_color(nav_button[index], lv_color_hex(OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
        lv_obj_add_flag(nav_button[index], LV_OBJ_FLAG_CLICKABLE);
        view_context[index] = (enum OpenRigView)index;
        lv_obj_add_event_cb(nav_button[index], openrig_ui_nav_event, LV_EVENT_CLICKED,
                            &view_context[index]);
        nav_label[index] = openrig_ui_label(nav_button[index], &lv_font_montserrat_14,
                                             OPENRIG_UI_COLOR_MUTED, 0, 19, 146,
                                             LV_TEXT_ALIGN_CENTER);
        lv_label_set_text(nav_label[index], view_name[index]);
    }
}

void openrig_ui_init(void)
{
    lv_obj_t* screen = lv_obj_create(NULL);

    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(OPENRIG_UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);

    openrig_ui_create_header(screen);
    openrig_ui_create_stage(screen);
    openrig_ui_create_presets(screen);
    openrig_ui_create_blocks(screen);
    openrig_ui_create_global(screen);
    openrig_ui_create_pedal(screen);
    openrig_ui_create_block_editor(screen);
    openrig_ui_create_split(screen);
    openrig_ui_create_looper(screen);
    openrig_ui_create_type(screen);
    openrig_ui_create_model(screen);
    openrig_ui_create_bt_panel(screen);
    openrig_ui_create_wifi(screen);
    openrig_ui_create_rename(screen);
    openrig_ui_create_save(screen);
    openrig_ui_create_mic(screen);
    openrig_ui_create_knob(screen);
    openrig_ui_create_slot(screen);
    openrig_ui_create_tempo(screen);
    openrig_ui_create_adv(screen);
    openrig_ui_create_mtap(screen);
    openrig_ui_create_fav(screen);
    openrig_ui_create_eq_panel(screen);
    openrig_ui_create_midi_panel(screen);
    openrig_midi_set_learn_callback(openrig_ui_midi_learn_callback);
    openrig_router_init();
    openrig_ui_create_toast(screen);
    openrig_ui_create_navigation(screen);
    openrig_ui_create_tuner(screen);

    openrig_ui_touch_pad(screen);
    lv_scr_load(screen);
    memset(&shown, 0, sizeof(shown));
    memset(knob_map, 0x7F, sizeof(knob_map));     // every knob does its own job
    shown_valid = 0;
    current_view = 0xFF;
    openrig_ui_show_view(OPENRIG_VIEW_STAGE);
    initialized = 1;

    // Si la placa arranca después de un panic o de un watchdog, se dice en pantalla: con las marcas
    // del último paso que dio cada tarea y, si lo hubo, con la tarea y la dirección del panic.
    memcpy(trace_boot_marks, openrig_trace_marks, sizeof(trace_boot_marks));
    for (uint8_t index = 0; index < OPENRIG_TRACE_TASKS; index++)
    {
        if (trace_boot_marks[index] > 1000)
            trace_boot_marks[index] = 0;
        openrig_trace_marks[index] = 0;
    }
    if ((esp_reset_reason() != ESP_RST_POWERON) && (esp_reset_reason() != ESP_RST_SW))
    {
        char text[64];
        char crash_text[96];
        const OpenRigCrashInfo* crash = openrig_crash_info();

        if (crash->known)
        {
            snprintf(text, sizeof(text), "Crash: %s  pc %08X", crash->reason, (unsigned)crash->pc[0]);
            if (crash_label != NULL)
            {
                // Las marcas del arranque que murió: el último paso de cada tarea.
                snprintf(crash_text, sizeof(crash_text), "CRASH x%u core %u: %s  pc %08X  marks %u/%u/%u/%u/%u",
                         (unsigned)crash->count, (unsigned)crash->core, crash->reason, (unsigned)crash->pc[0],
                         (unsigned)trace_boot_marks[OPENRIG_TRACE_DISPLAY],
                         (unsigned)trace_boot_marks[OPENRIG_TRACE_CLASS],
                         (unsigned)trace_boot_marks[OPENRIG_TRACE_MIDI],
                         (unsigned)trace_boot_marks[OPENRIG_TRACE_USBMIDI],
                         (unsigned)trace_boot_marks[OPENRIG_TRACE_ROUTER]);
                lv_label_set_text(crash_label, crash_text);
                lv_obj_clear_flag(crash_label, LV_OBJ_FLAG_HIDDEN);
            }
        }
        else
        {
            snprintf(text, sizeof(text), "Reset: %s   marks %u %u %u %u %u", openrig_ui_reset_reason(),
                     (unsigned)trace_boot_marks[OPENRIG_TRACE_DISPLAY], (unsigned)trace_boot_marks[OPENRIG_TRACE_CLASS],
                     (unsigned)trace_boot_marks[OPENRIG_TRACE_MIDI], (unsigned)trace_boot_marks[OPENRIG_TRACE_USBMIDI],
                     (unsigned)trace_boot_marks[OPENRIG_TRACE_ROUTER]);
        }
        openrig_ui_toast(text);
    }
}

// El motivo por el que arranco la placa, en corto.
static const char* openrig_ui_reset_reason(void)
{
    switch (esp_reset_reason())
    {
        case ESP_RST_POWERON:   return "power";
        case ESP_RST_EXT:       return "ext";
        case ESP_RST_SW:        return "sw";
        case ESP_RST_PANIC:     return "PANIC";
        case ESP_RST_INT_WDT:   return "intwdt";
        case ESP_RST_TASK_WDT:  return "taskwdt";
        case ESP_RST_WDT:       return "wdt";
        case ESP_RST_BROWNOUT:  return "brownout";
        case ESP_RST_DEEPSLEEP: return "deep";
        default:                return "other";
    }
}

static void openrig_ui_status_text(const OpenRigStatus* status, char* text, size_t size)
{
    if (!status->connected)
    {
        // Sin conexión, se dice por qué: la placa no tiene puerto serie con el pedal conectado.
        switch (status->usb_error_stage)
        {
            case 1: snprintf(text, size, "USB: no memory"); break;
            case 2: snprintf(text, size, "USB: no RX memory"); break;
            case 3: snprintf(text, size, "USB: no TX memory"); break;
            case 4: snprintf(text, size, "USB: driver install %d", (int)status->usb_error_code); break;
            case 5: snprintf(text, size, "USB: MIDI open %d", (int)status->usb_error_code); break;
            default:
                if (status->usb_state == 2)
                    snprintf(text, size, "USB: no MIDI interface");
                else if (status->usb_state == 1)
                    snprintf(text, size, "Pedal seen, opening MIDI");
                else if (status->usb_state == 3)
                    snprintf(text, size, "USB: other device, no pedal");
                else
                    snprintf(text, size, "Waiting for ToneX One (USB)");
                break;
        }
    }
    else if (status->hello_status == OPENRIG_HELLO_OK)
        snprintf(text, size, "OpenRig %u.%u.%u connected%s", status->firmware_major,
                 status->firmware_minor, status->firmware_patch,
                 (status->role_granted == OPENRIG_EDITOR_ROLE) ? " - editor" : "");
    else if (status->hello_status == OPENRIG_HELLO_INCOMPATIBLE)
        snprintf(text, size, "Incompatible OpenRig protocol");
    else if (status->hello_status == OPENRIG_HELLO_TIMEOUT)
        snprintf(text, size, "No reply - update OpenRig firmware");
    else
        snprintf(text, size, "Connecting...");
}

static void openrig_ui_refresh_chain(const OpenRigStatus* status, uint8_t ready)
{
    static uint8_t chain_shown_category[OPENRIG_BLOCK_COUNT];
    uint8_t active_id[OPENRIG_BLOCK_COUNT];
    uint8_t count = 0;
    uint8_t changed;
    lv_coord_t width;
    lv_coord_t step;
    lv_coord_t x;

    if (!(ready && status->blocks_known))
    {
        chain_shown_count = 0xFF;
        if (!lv_obj_has_flag(chain_panel, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(chain_panel, LV_OBJ_FLAG_HIDDEN);
        if (ready)
            lv_obj_clear_flag(chain_caption_label, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(chain_caption_label, LV_OBJ_FLAG_HIDDEN);
        openrig_ui_set_text_if_changed(chain_message_label, ready ? "Loading signal chain..." : "");
        return;
    }
    lv_obj_clear_flag(chain_caption_label, LV_OBJ_FLAG_HIDDEN);

    // Stage shows only enabled blocks, in signal-chain order.
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        uint8_t id = status->chain_order[index];
        if (status->block[id].flags & 1U)
            active_id[count++] = id;
    }

    changed = (count != chain_shown_count);
    for (uint8_t index = 0; !changed && (index < count); index++)
        changed = (active_id[index] != chain_shown_id[index]) ||
                  (status->block[active_id[index]].category != chain_shown_category[index]);
    if (!changed)
        return;

    chain_shown_count = count;
    if (count == 0)
    {
        if (!lv_obj_has_flag(chain_panel, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(chain_panel, LV_OBJ_FLAG_HIDDEN);
        openrig_ui_set_text_if_changed(chain_message_label, "All blocks bypassed");
        return;
    }
    if (lv_obj_has_flag(chain_panel, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(chain_panel, LV_OBJ_FLAG_HIDDEN);
    openrig_ui_set_text_if_changed(chain_message_label, "");

    // Fixed chip sizes keep the strip stable; fewer blocks get wider chips so labels fit.
    width = (count <= OPENRIG_UI_CHAIN_WIDE_MAX) ? OPENRIG_UI_CHAIN_WIDE_WIDTH : OPENRIG_UI_CHAIN_CHIP_WIDTH;
    step = (count <= OPENRIG_UI_CHAIN_WIDE_MAX) ? OPENRIG_UI_CHAIN_WIDE_STEP : OPENRIG_UI_CHAIN_CHIP_STEP;
    x = (800 - ((count - 1) * step) - width) / 2;
    chain_shown_width = width;
    lv_obj_set_pos(chain_line, x, 45);
    lv_obj_set_width(chain_line, ((count - 1) * step) + width);

    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        const OpenRigCategoryStyle* style;

        if (index >= count)
        {
            lv_obj_add_flag(chain_chip[index], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        chain_shown_id[index] = active_id[index];
        chain_shown_category[index] = status->block[active_id[index]].category;
        style = openrig_ui_category(chain_shown_category[index]);
        lv_obj_clear_flag(chain_chip[index], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(chain_chip[index], x + (index * step), 4);
        lv_obj_set_width(chain_chip[index], width);
        lv_obj_set_x(chain_icon[index], (width - 32) / 2);
        lv_obj_set_width(chain_label[index], width);
        lv_img_set_src(chain_icon[index], openrig_icon_small[style->icon]);
        openrig_ui_style_block(chain_chip[index], chain_icon[index], style, 1);
        lv_label_set_text(chain_label[index], style->short_name);
        lv_obj_set_style_text_color(chain_label[index], lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    }
}

// El índice denso de un slot asignable (fx_slot_index de fw/fx.h): el orden de los medidores del
// compresor. 0xFF = el bloque no es asignable (NAM o cabina).
static uint8_t openrig_ui_slot_of_block(uint8_t block)
{
    static const uint8_t block_slot[OPENRIG_BLOCK_COUNT] = { 0, 1, 2, 0xFF, 0xFF, 3, 4, 5, 6, 7, 8, 9,
                                                             0xFF, 0xFF };

    return (block < OPENRIG_BLOCK_COUNT) ? block_slot[block] : 0xFF;
}

// Los medidores de cada chip de la cadena: el pico de salida del bloque (fw 1.3.59) y, cuando el slot
// comprime, su reducción (fw 1.3.8). El pedal los manda 25 veces por segundo, así que se pintan en
// cada refresco, no solo cuando cambia la cadena.
static void openrig_ui_refresh_chain_meters(const OpenRigStatus* status, uint8_t ready)
{
    const lv_coord_t span = (lv_coord_t)(chain_shown_width - 8);    // de x = 4 al borde del chip

    if (!ready || (chain_shown_count == 0xFF) || (chain_shown_count == 0) || (span <= 0))
        return;

    for (uint8_t index = 0; index < chain_shown_count; index++)
    {
        const uint8_t id = chain_shown_id[index];
        const uint8_t slot = openrig_ui_slot_of_block(id);
        uint8_t reduction = 0;
        lv_coord_t width;

        if (status->meter_block_known && (id < OPENRIG_BLOCK_COUNT))
        {
            const uint8_t peak = status->meter_block[id];

            lv_obj_clear_flag(chain_meter_bar[index], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_width(chain_meter_bar[index],
                             (lv_coord_t)(((uint32_t)peak * (uint32_t)span) / 127U) + 1);
            lv_obj_set_style_bg_color(chain_meter_bar[index],
                                      lv_color_hex(peak > 118 ? 0xFF4D4D : OPENRIG_UI_COLOR_ACCENT),
                                      LV_PART_MAIN);
        }
        else if (!lv_obj_has_flag(chain_meter_bar[index], LV_OBJ_FLAG_HIDDEN))
        {
            lv_obj_add_flag(chain_meter_bar[index], LV_OBJ_FLAG_HIDDEN);
        }

        if (status->meter_comp_known && (slot < OPENRIG_METERS_SLOTS) && (status->meter_comp_gain[slot] < 64))
            reduction = (uint8_t)(64U - status->meter_comp_gain[slot]);       // pasos de 0,5 dB
        width = (lv_coord_t)(((uint32_t)reduction * (uint32_t)span) / 64U);
        if (width > 0)
        {
            lv_obj_clear_flag(chain_gr_bar[index], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_width(chain_gr_bar[index], width);
            lv_obj_set_x(chain_gr_bar[index], (lv_coord_t)(4 + span - width));   // crece hacia la izquierda
        }
        else if (!lv_obj_has_flag(chain_gr_bar[index], LV_OBJ_FLAG_HIDDEN))
        {
            lv_obj_add_flag(chain_gr_bar[index], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

// El chip UID de la respuesta a PING: un dígito hexadecimal por byte, como en el serie USB. Lo
// que no sea un dígito hexadecimal se pinta con guiones; si no llega ninguno, «--».
static void openrig_ui_telemetry_uid(const uint8_t* uid, char* out)
{
    uint8_t any = 0;

    for (uint8_t index = 0; index < 16; index++)
    {
        const uint8_t byte = uid[index];
        const uint8_t is_hex = (uint8_t)(((byte >= '0') && (byte <= '9')) ||
                                         ((byte >= 'A') && (byte <= 'F')) ||
                                         ((byte >= 'a') && (byte <= 'f')));

        out[index] = is_hex ? (char)byte : '-';
        if (is_hex)
            any = 1;
    }
    out[16] = '\0';
    if (!any)
    {
        out[0] = '-';
        out[1] = '-';
        out[2] = '\0';
    }
}

// La telemetría que el pedal manda con cada respuesta a PING (0x41): CPU, temperatura del DIE, de
// dónde arrancó y el chip UID. La versión del firmware ya sale en la línea de estado.
static void openrig_ui_refresh_telemetry(const OpenRigStatus* status)
{
    char text[112];
    char uid[17];
    char die[12];

    if (!status->connected || (status->hello_status != OPENRIG_HELLO_OK) || !status->ping_known)
    {
        // Sin pedal, la línea de telemetría cuenta lo que sí importa de la placa: la memoria que le
        // queda, el último paso de cada tarea y lo que le queda libre a cada pila. Si el pedal no se
        // detecta, aquí se ve si es por falta de RAM.
        char board[128];

        snprintf(board, sizeof(board), "BOARD iram %uK psram %uK pblk %uK dma %uK  marks %u/%u/%u/%u/%u  stack %u/%u/%u/%u",
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024U),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024U),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) / 1024U),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024U),
                 (unsigned)openrig_trace_marks[OPENRIG_TRACE_DISPLAY], (unsigned)openrig_trace_marks[OPENRIG_TRACE_CLASS],
                 (unsigned)openrig_trace_marks[OPENRIG_TRACE_MIDI], (unsigned)openrig_trace_marks[OPENRIG_TRACE_USBMIDI],
                 (unsigned)openrig_trace_marks[OPENRIG_TRACE_ROUTER],
                 (unsigned)display_stack_free, (unsigned)openrig_midi_stack_free(),
                 (unsigned)openrig_usb_class_stack_free(), (unsigned)openrig_usb_midi_stack_free());
        openrig_ui_set_text_if_changed(telemetry_label, board);
        return;
    }

    openrig_ui_telemetry_uid(status->chip_uid, uid);
    if (!telemetry_full)
    {
        if (status->temp_c == 127)
            snprintf(text, sizeof(text), "PEDAL   CPU %u %%", (unsigned)status->cpu_pct);
        else
            snprintf(text, sizeof(text), "PEDAL   CPU %u %%   %u C", (unsigned)status->cpu_pct,
                     (unsigned)status->temp_c);
        openrig_ui_set_text_if_changed(telemetry_label, text);
        return;
    }
    if (status->temp_c == 127)      // 127 = el firmware no la manda
        snprintf(die, sizeof(die), "--");
    else
        snprintf(die, sizeof(die), "%u C", (unsigned)status->temp_c);
    snprintf(text, sizeof(text), "PEDAL   CPU %u %%   DIE %s   boot %s   UID %s   stack %u/%u",
             (unsigned)status->cpu_pct, die, status->booted_from_flash ? "flash" : "RAM", uid,
             (unsigned)display_stack_free, (unsigned)openrig_midi_stack_free());
    openrig_ui_set_text_if_changed(telemetry_label, text);
}

static void openrig_ui_set_color_if_changed(lv_obj_t* obj, uint32_t color)
{
    if (lv_obj_get_style_text_color(obj, LV_PART_MAIN).full != lv_color_hex(color).full)
        lv_obj_set_style_text_color(obj, lv_color_hex(color), LV_PART_MAIN);
}

static void openrig_ui_refresh_stage(const OpenRigStatus* status)
{
    char text[64];
    uint8_t ready = status->connected && (status->hello_status == OPENRIG_HELLO_OK);

    openrig_ui_refresh_telemetry(status);

    if (!shown_valid || (status->connected != shown.connected) ||
        (status->hello_status != shown.hello_status) ||
        (status->firmware_patch != shown.firmware_patch))
    {
        char status_text[56];
        openrig_ui_status_text(status, status_text, sizeof(status_text));
        snprintf(text, sizeof(text), LV_SYMBOL_USB "  %s", status_text);
        lv_label_set_text(status_label, text);
        lv_obj_set_style_text_color(status_label,
                                    lv_color_hex(ready ? OPENRIG_UI_COLOR_IN_TUNE : OPENRIG_UI_COLOR_MUTED),
                                    LV_PART_MAIN);
    }

    if (!shown_valid || (ready != (shown.connected && (shown.hello_status == OPENRIG_HELLO_OK))) ||
        (status->active_slot != shown.active_slot))
    {
        if (ready)
            snprintf(text, sizeof(text), "%u", (unsigned)status->active_slot + 1);
        else
            snprintf(text, sizeof(text), "--");
        lv_label_set_text(preset_number_label, text);
    }

    if (!shown_valid || (ready != (shown.connected && (shown.hello_status == OPENRIG_HELLO_OK))) ||
        (status->presets_known != shown.presets_known) ||
        (strncmp(status->preset_name, shown.preset_name, sizeof(shown.preset_name)) != 0))
    {
        const char* name = "";
        if (ready && (status->preset_name[0] != 0))
            name = status->preset_name;
        else if (ready && status->presets_known)
            name = "(unnamed)";
        openrig_ui_set_wrapped_text(preset_name_label, &lv_font_montserrat_48,
                                    OPENRIG_UI_STAGE_NAME_WIDTH, name);
    }

    if (ready)
        snprintf(text, sizeof(text), "%02u  %.*s", (unsigned)status->active_slot + 1,
                 (int)sizeof(status->preset_name), status->preset_name);
    else
        snprintf(text, sizeof(text), "--");
    openrig_ui_set_text_if_changed(header_preset_label, text);
    openrig_ui_set_color_if_changed(header_usb_label,
                                        ready ? OPENRIG_UI_COLOR_IN_TUNE : OPENRIG_UI_COLOR_MUTED);

    openrig_ui_refresh_chain(status, ready);
    openrig_ui_refresh_chain_meters(status, ready);

    if (bpm_x10)
        snprintf(text, sizeof(text), "%u BPM", ((unsigned)bpm_x10 + 5U) / 10U);
    else
        snprintf(text, sizeof(text), "-- BPM");
    openrig_ui_set_text_if_changed(bpm_label, text);
    openrig_ui_meter_set(meter_in_bar, status->meters_known ? status->meter_in : 0, 166);
    openrig_ui_meter_set(meter_out_bar, status->meters_known ? status->meter_out : 0, 166);
    // El limitador de salida: la barra crece con la reducción (0 = sin reducir).
    if (status->meter_out_lim_known && (status->meter_out_lim_gr > 0))
    {
        lv_obj_clear_flag(meter_lim_bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_width(meter_lim_bar, (lv_coord_t)(((uint32_t)status->meter_out_lim_gr * 166U) / 127U) + 1);
    }
    else if (!lv_obj_has_flag(meter_lim_bar, LV_OBJ_FLAG_HIDDEN))
    {
        lv_obj_add_flag(meter_lim_bar, LV_OBJ_FLAG_HIDDEN);
    }
    {
        // What the Bluetooth radio is doing with the MIDI controllers.
        midi_bluetooth_status_t bt;
        char text[64];

        midi_bluetooth_get_status(&bt);
        openrig_ui_set_color_if_changed(header_bt_label,
                                        bt.connected ? OPENRIG_UI_COLOR_IN_TUNE : OPENRIG_UI_COLOR_MUTED);
        if (bt.connected)
            snprintf(text, sizeof(text), "BT: %s", bt.device_name);
        else if (bt.remembered)
            snprintf(text, sizeof(text), "BT: looking for a controller (%u remembered)",
                     (unsigned)bt.remembered);
        else
            snprintf(text, sizeof(text), "BT: looking for a controller");
        lv_label_set_text(bt_label, text);
    }
}

static void openrig_ui_refresh_presets(const OpenRigStatus* status)
{
    for (uint8_t slot = 0; slot < OPENRIG_PRESET_COUNT; slot++)
    {
        uint8_t filled = status->presets_known && ((status->preset[slot].flags & 1U) != 0);
        uint8_t active = slot == status->active_slot;
        uint8_t was_filled = shown_valid && shown.presets_known &&
                             ((shown.preset[slot].flags & 1U) != 0);
        uint8_t was_active = shown_valid && (slot == shown.active_slot);

        if (!shown_valid || (filled != was_filled) || (active != was_active))
            openrig_ui_set_card_style(preset_card[slot], active && filled, !filled);

        // The presets with changes that are not in the flash yet show their name in red.
        lv_obj_set_style_text_color(preset_grid_name_label[slot],
                                    lv_color_hex(preset_draft[slot] ? 0xFF6B6B : 0xFFFFFF), LV_PART_MAIN);

        if (!shown_valid || (filled != was_filled) ||
            (strncmp(status->preset[slot].name, shown.preset[slot].name,
                      OPENRIG_PRESET_NAME_LENGTH) != 0))
        {
            if (!filled)
                openrig_ui_set_wrapped_text(preset_grid_name_label[slot], &lv_font_montserrat_20,
                                            OPENRIG_UI_PRESET_NAME_WIDTH, "--");
            else if (status->preset[slot].name[0] != 0)
                openrig_ui_set_wrapped_text(preset_grid_name_label[slot], &lv_font_montserrat_20,
                                            OPENRIG_UI_PRESET_NAME_WIDTH, status->preset[slot].name);
            else
                openrig_ui_set_wrapped_text(preset_grid_name_label[slot], &lv_font_montserrat_20,
                                            OPENRIG_UI_PRESET_NAME_WIDTH, "(unnamed)");
        }
    }
}

// Serial: two rows of seven. Split on: one row per lane (PRE, A, B, POST) in chain order.
static void openrig_ui_layout_blocks(const OpenRigStatus* status)
{
    uint8_t count[OPENRIG_UI_LANE_COUNT] = { 0 };
    uint8_t placed[OPENRIG_UI_LANE_COUNT] = { 0 };
    lv_coord_t step = 108;

    if (!status->split_enabled || !status->chain_known)
    {
        for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
        {
            lv_obj_set_pos(block_card[index], 18 + ((index % 7) * 110), 8 + ((index / 7) * 162));
            lv_obj_set_size(block_card[index], 104, 154);
            lv_obj_set_pos(block_icon[index], (104 - 48) / 2, 12);
            lv_img_set_src(block_icon[index], openrig_icon_large[OPENRIG_ICON_UNKNOWN]);
            lv_obj_clear_flag(block_model_label[index], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_text_font(block_model_label[index], &lv_font_montserrat_20, LV_PART_MAIN);
            lv_obj_set_height(block_model_label[index], 2 * lv_font_get_line_height(&lv_font_montserrat_20));
            lv_obj_set_pos(block_model_label[index], 4, 66);
            lv_obj_set_width(block_model_label[index], OPENRIG_UI_BLOCK_NAME_WIDTH);
            lv_obj_clear_flag(block_category_label[index], LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(block_model_label[index], "");     // laid out again by the next refresh
        }
        for (uint8_t lane = 0; lane < OPENRIG_UI_LANE_COUNT; lane++)
        {
            lv_obj_add_flag(lane_line[lane], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(lane_label[lane], LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_add_flag(lane_bus_left, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lane_bus_right, LV_OBJ_FLAG_HIDDEN);
        lane_card_width = 100;
        return;
    }

    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
        count[status->chain_lane[status->chain_order[index]] & 3U]++;
    for (uint8_t lane = 0; lane < OPENRIG_UI_LANE_COUNT; lane++)
    {
        if ((count[lane] > 1) && ((OPENRIG_UI_LANE_SPAN / (count[lane] - 1)) < step))
            step = OPENRIG_UI_LANE_SPAN / (count[lane] - 1);
    }
    if (step < 40)
        step = 40;
    lane_card_width = (step - 6 < 100) ? (lv_coord_t)(step - 6) : 100;

    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        const uint8_t lane = status->chain_lane[status->chain_order[index]] & 3U;
        const lv_coord_t x = OPENRIG_UI_LANE_CARD_X + (placed[lane] * step);
        const lv_coord_t y = OPENRIG_UI_LANE_TOP + (lane * OPENRIG_UI_LANE_ROW_PITCH);

        placed[lane]++;
        lv_obj_set_pos(block_card[index], x, y);
        lv_obj_set_size(block_card[index], lane_card_width, OPENRIG_UI_LANE_CARD_HEIGHT);
        if (lane_card_width < 70)
        {
            lv_obj_set_pos(block_icon[index], (lane_card_width - 32) / 2, 24);
            lv_obj_add_flag(block_model_label[index], LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_set_pos(block_icon[index], (lane_card_width - 32) / 2, 6);
            lv_obj_clear_flag(block_model_label[index], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_text_font(block_model_label[index], &lv_font_montserrat_14, LV_PART_MAIN);
            lv_obj_set_height(block_model_label[index], 2 * lv_font_get_line_height(&lv_font_montserrat_14));
            lv_obj_set_pos(block_model_label[index], 2, 39);
            lv_obj_set_width(block_model_label[index], lane_card_width - 4);
        }
        lv_img_set_src(block_icon[index], openrig_icon_small[OPENRIG_ICON_UNKNOWN]);
        lv_obj_add_flag(block_category_label[index], LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(block_model_label[index], "");
    }
    for (uint8_t lane = 0; lane < OPENRIG_UI_LANE_COUNT; lane++)
    {
        lv_obj_clear_flag(lane_line[lane], LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(lane_label[lane], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_clear_flag(lane_bus_left, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(lane_bus_right, LV_OBJ_FLAG_HIDDEN);
}

static void openrig_ui_refresh_blocks(const OpenRigStatus* status)
{
    if (!status->blocks_known)
    {
        const char* message = status->connected ? "Loading blocks..." :
                              "Connect ToneX One to load blocks";
        if (lv_obj_has_flag(block_loading_label, LV_OBJ_FLAG_HIDDEN))
            lv_obj_clear_flag(block_loading_label, LV_OBJ_FLAG_HIDDEN);
        openrig_ui_set_text_if_changed(block_loading_label, message);
        lv_obj_add_flag(block_hint_label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(chain_move_earlier, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(chain_move_later, LV_OBJ_FLAG_HIDDEN);
        for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
            lv_obj_add_flag(block_card[index], LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (!lv_obj_has_flag(block_loading_label, LV_OBJ_FLAG_HIDDEN))
        lv_obj_add_flag(block_loading_label, LV_OBJ_FLAG_HIDDEN);
    if (lv_obj_has_flag(block_hint_label, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(block_hint_label, LV_OBJ_FLAG_HIDDEN);

    openrig_ui_set_text_if_changed(chain_move_label, chain_move_mode ? "DONE" : "MOVE");
    openrig_ui_set_text_if_changed(block_hint_label,
                                   chain_move_mode ? "Tap a block, then EARLIER / LATER" :
                                                     "Tap: toggle  |  Hold: settings");
    if (chain_move_mode && chain_move_valid)
    {
        lv_obj_clear_flag(chain_move_earlier, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(chain_move_later, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_obj_add_flag(chain_move_earlier, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(chain_move_later, LV_OBJ_FLAG_HIDDEN);
    }

    uint8_t layout_changed = 0;
    {
        const uint8_t lanes_now = (status->split_enabled && status->chain_known) ? 1 : 0;

        layout_changed = !lane_layout_valid || (lanes_now != lane_mode) ||
                         (memcmp(lane_layout_order, status->chain_order, OPENRIG_BLOCK_COUNT) != 0) ||
                         (memcmp(lane_layout_lane, status->chain_lane, OPENRIG_BLOCK_COUNT) != 0);
        if (layout_changed)
        {
            openrig_ui_layout_blocks(status);
            lane_layout_valid = 1;
            lane_mode = lanes_now;
            memcpy(lane_layout_order, status->chain_order, OPENRIG_BLOCK_COUNT);
            memcpy(lane_layout_lane, status->chain_lane, OPENRIG_BLOCK_COUNT);
        }
    }

    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        uint8_t id = status->chain_order[index];
        const OpenRigBlock* block = &status->block[id];
        uint8_t was_known = shown_valid && shown.blocks_known;
        const OpenRigBlock* old = &shown.block[shown.chain_order[index]];
        uint8_t changed = !was_known || (id != shown.chain_order[index]) ||
                          (block->category != old->category) || (block->model != old->model);
        uint8_t active = (block->flags & 1U) != 0;
        uint8_t was_active = !changed && ((old->flags & 1U) != 0);
        const OpenRigCategoryStyle* style = openrig_ui_category(block->category);

        if (lv_obj_has_flag(block_card[index], LV_OBJ_FLAG_HIDDEN))
            lv_obj_clear_flag(block_card[index], LV_OBJ_FLAG_HIDDEN);

        if (layout_changed)
            changed = 1;

        // Move mode: the chosen block is outlined.
        lv_obj_set_style_outline_width(block_card[index],
                                       (chain_move_mode && chain_move_valid && (id == chain_move_block)) ? 3 : 0,
                                       LV_PART_MAIN);
        lv_obj_set_style_outline_color(block_card[index], lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_outline_pad(block_card[index], 2, LV_PART_MAIN);

        if (changed)
        {
            const OpenRigCatalogModel* model = openrig_catalog_find_model(block->category, block->model);
            char text[32];

            if (model != NULL)
                snprintf(text, sizeof(text), "%s", model->name);
            else
                snprintf(text, sizeof(text), "Model %u", block->model);
            lv_img_set_src(block_icon[index], lane_mode ? openrig_icon_small[style->icon] :
                                                         openrig_icon_large[style->icon]);
            openrig_ui_set_wrapped_text(block_model_label[index],
                                        lane_mode ? &lv_font_montserrat_14 : &lv_font_montserrat_20,
                                        lane_mode ? (lane_card_width - 4) : OPENRIG_UI_BLOCK_NAME_WIDTH,
                                        text);
            lv_label_set_text(block_category_label[index], openrig_catalog_category_name(block->category));
        }
        if (changed || (active != was_active))
        {
            openrig_ui_style_block(block_card[index], block_icon[index], style, active);
            lv_obj_set_style_text_color(block_model_label[index],
                                        lv_color_hex(active ? 0xFFFFFF : OPENRIG_UI_COLOR_MUTED),
                                        LV_PART_MAIN);
        }
    }
}

static void openrig_ui_refresh_global(const OpenRigStatus* status)
{
    char text[40];

    for (uint8_t index = 0; index < OPENRIG_UI_GLOBAL_SLIDER_COUNT; index++)
    {
        uint8_t parameter = global_slider_def[index].parameter;
        uint8_t value = status->parameters[parameter];

        if (status->parameters_known && status->parameter_valid[parameter])
        {
            lv_obj_clear_state(global_slider[index], LV_STATE_DISABLED);
            if (!lv_obj_has_state(global_slider[index], LV_STATE_PRESSED) &&
                (lv_slider_get_value(global_slider[index]) != value))
            {
                ui_updating = 1;
                lv_slider_set_value(global_slider[index], value, LV_ANIM_OFF);
                ui_updating = 0;
            }
            openrig_ui_format_global(text, sizeof(text), index, value);
        }
        else
        {
            lv_obj_add_state(global_slider[index], LV_STATE_DISABLED);
            // Older OpenRig firmware omits newer settings such as the limiter.
            snprintf(text, sizeof(text), "%s", status->parameters_known ? "N/A" : "--");
        }
        openrig_ui_set_text_if_changed(global_value_label[index], text);
    }

    for (uint8_t index = 0; index < OPENRIG_UI_GLOBAL_TOGGLE_COUNT; index++)
    {
        const OpenRigGlobalToggle* def = &global_toggle_def[index];
        uint8_t known = status->parameters_known && status->parameter_valid[def->parameter];
        uint8_t on = known && (status->parameters[def->parameter] >= 64);
        uint8_t was_known = shown_valid && shown.parameters_known &&
                            shown.parameter_valid[def->parameter];
        uint8_t was_on = was_known && (shown.parameters[def->parameter] >= 64);

        if (known)
        {
            lv_obj_clear_state(global_toggle[index], LV_STATE_DISABLED);
            openrig_ui_set_text_if_changed(global_toggle_state[index], on ? def->on_text : def->off_text);
        }
        else
        {
            lv_obj_add_state(global_toggle[index], LV_STATE_DISABLED);
            openrig_ui_set_text_if_changed(global_toggle_state[index],
                                           status->parameters_known ? "N/A" : "--");
        }
        if (!shown_valid || (on != was_on) || (known != was_known))
            openrig_ui_set_card_style(global_toggle[index], on, !known);
    }
}

static uint8_t openrig_ui_pedal_position(const OpenRigPedalControl* def, uint8_t value)
{
    uint8_t position = 0;

    if (def->kind != OPENRIG_PEDAL_CHOICE)
        return (value >= 64) ? 1 : 0;
    for (uint8_t index = 0; index < def->positions; index++)
    {
        if (def->values[index] <= value)
            position = index;
    }
    return position;
}

static void openrig_ui_refresh_pedal(const OpenRigStatus* status)
{
    for (uint8_t index = 0; index < OPENRIG_UI_PEDAL_CONTROL_COUNT; index++)
    {
        const OpenRigPedalControl* def = &pedal_control_def[index];
        const char* text = status->parameters_known ? "N/A" : "--";
        uint8_t position = 0;
        uint8_t known;

        if (def->kind == OPENRIG_PEDAL_MOMENTARY)
        {
            lv_obj_clear_state(pedal_toggle[index], LV_STATE_DISABLED);
            openrig_ui_set_text_if_changed(pedal_value_label[index], "HOLD");
            continue;
        }

        known = status->parameters_known && status->parameter_valid[def->parameter];
        if (known)
        {
            position = openrig_ui_pedal_position(def, status->parameters[def->parameter]);
            text = def->labels[position];
        }

        if (def->kind == OPENRIG_PEDAL_CHOICE)
        {
            if (!known)
                lv_obj_add_state(pedal_slider[index], LV_STATE_DISABLED);
            else
            {
                lv_obj_clear_state(pedal_slider[index], LV_STATE_DISABLED);
                if (!lv_obj_has_state(pedal_slider[index], LV_STATE_PRESSED) &&
                    (lv_slider_get_value(pedal_slider[index]) != position))
                {
                    ui_updating = 1;
                    lv_slider_set_value(pedal_slider[index], position, LV_ANIM_OFF);
                    ui_updating = 0;
                }
                openrig_control_sync(pedal_control[index]);
            }
        }
        else
        {
            if (known)
                lv_obj_clear_state(pedal_toggle[index], LV_STATE_DISABLED);
            else
                lv_obj_add_state(pedal_toggle[index], LV_STATE_DISABLED);
            openrig_ui_set_card_style(pedal_toggle[index], known && position, !known);
        }
        openrig_ui_set_text_if_changed(pedal_value_label[index], text);
    }
}

static void openrig_ui_refresh_split(const OpenRigStatus* status)
{
    uint8_t split[9];
    char text[96];

    if (lv_obj_has_flag(split_panel, LV_OBJ_FLAG_HIDDEN))
        return;
    if (!status->chain_known)
    {
        openrig_ui_set_text_if_changed(split_message, "Loading the chain...");
        return;
    }
    {
        char bytes[48];
        size_t used = 0;

        for (uint8_t index = 0; index < 9; index++)
            used += (size_t)snprintf(&bytes[used], sizeof(bytes) - used, "%02X ", split[index]);
        snprintf(text, sizeof(text), "%s  |  %s",
                 status->split_enabled ? "On: PRE > A // B > POST" : "Off: in series", bytes);
    }
    openrig_ui_set_text_if_changed(split_message, text);

    openrig_ui_split_load(status, split);
    for (uint8_t index = 0; index < 3; index++)
    {
        const uint8_t on = split[split_toggle_field[index]] & 1U;

        openrig_ui_set_card_style(split_toggle[index], on, 0);
        openrig_ui_set_text_if_changed(split_toggle_label[index], split_toggle_text[index][on]);
    }
    for (uint8_t index = 0; index < OPENRIG_UI_SPLIT_SLIDER_COUNT; index++)
    {
        const uint8_t value = split[split_slider_field[index]];

        // The crossover frequency only applies to a crossover split.
        if ((index == 0) && !(split[1] & 1U))
            lv_obj_add_state(split_slider[index], LV_STATE_DISABLED);
        else
            lv_obj_clear_state(split_slider[index], LV_STATE_DISABLED);
        if (!lv_obj_has_state(split_slider[index], LV_STATE_PRESSED) &&
            (lv_slider_get_value(split_slider[index]) != value))
        {
            ui_updating = 1;
            lv_slider_set_value(split_slider[index], value, LV_ANIM_OFF);
            ui_updating = 0;
        }
        // The label follows the slider: while the finger is on it the pedal's answer is old.
        snprintf(text, sizeof(text), "%u%%",
                 openrig_ui_percent((uint8_t)lv_slider_get_value(split_slider[index])));
        openrig_ui_set_text_if_changed(split_slider_label[index], text);
    }
}

// El control de una perilla según lo que mide: botones para las opciones, - / + para los semitonos,
// teclado además del slider para Hz y tiempos, y el slider para lo demás.
static void openrig_ui_editor_control(uint8_t index)
{
    const OpenRigUnit unit = editor_unit[index];
    const char** map = openrig_control_unit_map(unit);
    OpenRigControlMode mode = OPENRIG_CONTROL_SLIDER;

    if (unit == OPENRIG_UNIT_KEY)
        mode = OPENRIG_CONTROL_GRID;
    else if (map != NULL)
        mode = OPENRIG_CONTROL_BUTTONS;
    else if (openrig_units_steps(unit) != 0U)
        mode = OPENRIG_CONTROL_STEPPER;
    else
    {
        char text[OPENRIG_UNITS_TEXT];

        openrig_units_format(unit, 64, text, sizeof(text));
        if ((strstr(text, "Hz") != NULL) || (strstr(text, "ms") != NULL) || (strstr(text, " s") != NULL))
            mode = OPENRIG_CONTROL_KEYPAD;
    }
    if (mode == OPENRIG_CONTROL_STEPPER)
    {
        // El slider queda oculto y los botones van a los lados del hueco.
        openrig_control_set(editor_control[index], mode, NULL, unit);
        return;
    }
    openrig_control_set(editor_control[index], mode, map, unit);
}

static void openrig_ui_refresh_block_editor(const OpenRigStatus* status)
{
    const OpenRigBlock* block;
    const OpenRigCatalogModel* model;
    char text[96];

    if (!status->blocks_known)
    {
        openrig_usb_request_spectrum(OPENRIG_SPECTRUM_OFF);
        lv_obj_add_flag(block_editor_panel, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (lv_obj_has_flag(block_editor_panel, LV_OBJ_FLAG_HIDDEN))
        return;

    // Only the two cab blocks have microphones.
    if ((editor_block == 12) || (editor_block == 13))
        lv_obj_clear_flag(mic_button, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(mic_button, LV_OBJ_FLAG_HIDDEN);

    // The extra settings appear only in the blocks that have them.
    if (openrig_ui_block_has_extras(editor_block))
        lv_obj_clear_flag(adv_button, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(adv_button, LV_OBJ_FLAG_HIDDEN);

    // The model list belongs to the effects: the amp and cab slots pick theirs in TYPE.
    if ((editor_block == 3) || (editor_block == 4) || (editor_block == 12) || (editor_block == 13))
        lv_obj_add_flag(model_button, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_clear_flag(model_button, LV_OBJ_FLAG_HIDDEN);

    // The answer to a type switch of this block, shown for a few seconds.
    if (status->type_result_count != type_result_seen)
    {
        type_result_seen = status->type_result_count;
        if ((status->type_result_block == editor_block) && (status->type_result_status <= 4))
        {
            snprintf(editor_note, sizeof(editor_note), "%s", type_result_text[status->type_result_status]);
            editor_note_ms = openrig_ui_now_ms();
        }
    }
    if ((editor_note[0] != 0) && ((openrig_ui_now_ms() - editor_note_ms) > 3000))
        editor_note[0] = 0;
    openrig_ui_set_text_if_changed(editor_note_label, editor_note);

    block = &status->block[editor_block];
    model = openrig_catalog_find_model(block->category, block->model);
    if (model != NULL)
        snprintf(text, sizeof(text), "%s  -  %s", openrig_catalog_block_slot(editor_block), model->name);
    else
        snprintf(text, sizeof(text), "%s  -  %s %u",
                 openrig_catalog_block_slot(editor_block),
                 openrig_catalog_category_name(block->category), block->model);
    openrig_ui_set_text_if_changed(block_editor_title, text);

    {
        const OpenRigCategoryStyle* style = openrig_ui_category(block->category);
        lv_color_t accent = lv_color_hex(style->color);

        if (lv_img_get_src(block_editor_icon) != openrig_icon_large[style->icon])
            lv_img_set_src(block_editor_icon, openrig_icon_large[style->icon]);
        if (lv_color_to32(lv_obj_get_style_img_recolor(block_editor_icon, LV_PART_MAIN)) !=
            lv_color_to32(accent))
        {
            lv_obj_set_style_img_recolor(block_editor_icon, accent, LV_PART_MAIN);
            lv_obj_set_style_border_color(block_editor_panel, accent, LV_PART_MAIN);
            for (uint8_t index = 0; index < OPENRIG_BLOCK_PARAMETER_COUNT; index++)
                lv_obj_set_style_bg_color(block_editor_slider[index], accent, LV_PART_INDICATOR);
        }
    }

    // Lo que no está guardado, en rojo: el título si el bloque difiere, y cada deslizador su parámetro.
    lv_obj_set_style_text_color(block_editor_title,
                                lv_color_hex(openrig_ui_unsaved_block(editor_block) ? OPENRIG_UI_COLOR_UNSAVED :
                                             0xFFFFFF), LV_PART_MAIN);
    for (uint8_t index = 0; index < OPENRIG_BLOCK_PARAMETER_COUNT; index++)
    {
        if (openrig_ui_unsaved_block_param(editor_block, index))
            lv_obj_set_style_bg_color(block_editor_slider[index], lv_color_hex(OPENRIG_UI_COLOR_UNSAVED),
                                      LV_PART_INDICATOR);
    }

    if (status->split_enabled && status->chain_known)
    {
        const uint8_t lane = status->chain_lane[editor_block] & 3U;

        if (lv_obj_has_flag(editor_lane_label, LV_OBJ_FLAG_HIDDEN))
        {
            lv_obj_clear_flag(editor_lane_slider, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(editor_lane_label, LV_OBJ_FLAG_HIDDEN);
        }
        if (!lv_obj_has_state(editor_lane_slider, LV_STATE_PRESSED) &&
            (lv_slider_get_value(editor_lane_slider) != lane))
        {
            ui_updating = 1;
            lv_slider_set_value(editor_lane_slider, lane, LV_ANIM_OFF);
            ui_updating = 0;
        }
        static const char* lane_map[] = { "Lane PRE", "Lane A", "\n", "Lane B", "Lane POST", "" };

        openrig_control_set(editor_lane_control, OPENRIG_CONTROL_GRID, lane_map, OPENRIG_UNIT_PCT);
    }
    else if (!lv_obj_has_flag(editor_lane_label, LV_OBJ_FLAG_HIDDEN))
    {
        openrig_control_hide(editor_lane_control);
        lv_obj_add_flag(editor_lane_label, LV_OBJ_FLAG_HIDDEN);
    }

    // Tempo sync (Delay, Mod 1, Mod 2): the division and the pedal's own BPM.
    if ((block->category == 6) || (block->category == 7) || (block->category == 9))
    {
        uint8_t division = status->state_known ? status->tempo_div[editor_block] : 0;

        if (division > 6)
            division = 0;
        if (lv_obj_has_flag(editor_tempo_label, LV_OBJ_FLAG_HIDDEN))
        {
            lv_obj_clear_flag(editor_tempo_label, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(editor_tempo_slider, LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(editor_tempo_value, LV_OBJ_FLAG_HIDDEN);
        }
        if (!lv_obj_has_state(editor_tempo_slider, LV_STATE_PRESSED) &&
            (lv_slider_get_value(editor_tempo_slider) != division))
        {
            ui_updating = 1;
            lv_slider_set_value(editor_tempo_slider, division, LV_ANIM_OFF);
            ui_updating = 0;
        }
        if (status->state_known)
            snprintf(text, sizeof(text), "TEMPO %u BPM", ((unsigned)status->pedal_bpm_x10 + 5U) / 10U);
        else
            snprintf(text, sizeof(text), "TEMPO -- BPM");
        openrig_ui_set_text_if_changed(editor_tempo_label, text);
        openrig_ui_set_text_if_changed(editor_tempo_value, "");
        {
            static const char* division_map[8];

            for (uint8_t which = 0; which < 7; which++)
                division_map[which] = (which == 2) ? "dotted\n1/8" : (which == 4) ? "triplet\n1/8" : division_name[which];
            division_map[7] = "";
            openrig_control_set(editor_tempo_control, OPENRIG_CONTROL_BUTTONS, division_map, OPENRIG_UNIT_PCT);
        }
    }
    else if (!lv_obj_has_flag(editor_tempo_label, LV_OBJ_FLAG_HIDDEN))
    {
        lv_obj_add_flag(editor_tempo_label, LV_OBJ_FLAG_HIDDEN);
        openrig_control_hide(editor_tempo_control);
        lv_obj_add_flag(editor_tempo_value, LV_OBJ_FLAG_HIDDEN);
    }

    // The levels of the pedal: the input and the output.
    openrig_ui_meter_set(editor_meter_in_fill, shown.meters_known ? shown.meter_in : 0, 330);
    openrig_ui_meter_set(editor_meter_out_fill, shown.meters_known ? shown.meter_out : 0, 320);

    // El compresor del bloque: su entrada y su salida (fw 1.3.8), solo en los bloques de compresor.
    {
        const uint8_t slot = openrig_ui_slot_of_block(editor_block);
        const uint8_t is_compressor = (uint8_t)((block->category == 2) && status->meter_comp_known &&
                                                (slot < OPENRIG_METERS_SLOTS));

        if (is_compressor)
        {
            lv_obj_clear_flag(editor_comp_row, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_width(editor_comp_in_fill,
                             (lv_coord_t)(((uint32_t)status->meter_comp_in[slot] * 320U) / 127U) + 1);
            lv_obj_set_width(editor_comp_out_fill,
                             (lv_coord_t)(((uint32_t)status->meter_comp_out[slot] * 292U) / 127U) + 1);
        }
        else if (!lv_obj_has_flag(editor_comp_row, LV_OBJ_FLAG_HIDDEN))
        {
            lv_obj_add_flag(editor_comp_row, LV_OBJ_FLAG_HIDDEN);
        }
    }

    // La Dynamic EQ del bloque: la ganancia viva de cada banda (fw 1.3.73, 64 = 0 dB).
    {
        const uint8_t slot = openrig_ui_slot_of_block(editor_block);
        const uint8_t is_dyneq = (uint8_t)((block->category == 15) && status->meter_dyneq_per_slot_known &&
                                            (slot < OPENRIG_METERS_SLOTS));

        if (is_dyneq)
        {
            lv_obj_clear_flag(editor_dyneq_row, LV_OBJ_FLAG_HIDDEN);
            for (uint8_t band = 0; band < 4; band++)
                lv_obj_set_width(editor_dyneq_fill[band],
                                 (lv_coord_t)(((uint32_t)status->meter_dyneq_per_slot[slot][band] * 150U) / 127U) + 1);
        }
        else if (!lv_obj_has_flag(editor_dyneq_row, LV_OBJ_FLAG_HIDDEN))
        {
            lv_obj_add_flag(editor_dyneq_row, LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (uint8_t index = 0; index < OPENRIG_BLOCK_PARAMETER_COUNT; index++)
    {
        const char* name;
        uint8_t used = model == NULL || ((model->parameter_used_mask & (1U << index)) != 0);
        if (model != NULL)
            name = model->parameter[index];
        else
        {
            snprintf(editor_parameter_name[index], sizeof(editor_parameter_name[index]),
                     "Param %u", (unsigned)index + 1);
            name = editor_parameter_name[index];
        }
        if (model != NULL)
            snprintf(editor_parameter_name[index], sizeof(editor_parameter_name[index]), "%s", name);

        if (!used)
        {
            openrig_control_hide(editor_control[index]);
            lv_label_set_text(block_editor_parameter_label[index], "");
            continue;
        }

        editor_unit[index] = (model != NULL) ? openrig_units_of(block->category, block->model, index)
                                             : OPENRIG_UNIT_PCT;
        const uint8_t steps = openrig_units_steps(editor_unit[index]);
        const int32_t top = steps ? (steps - 1) : 127;
        const uint8_t position = openrig_units_step(editor_unit[index], block->parameter[index]);
        char now[OPENRIG_UNITS_TEXT];

        if (lv_slider_get_max_value(block_editor_slider[index]) != top)
            lv_slider_set_range(block_editor_slider[index], 0, top);
        if (!lv_obj_has_state(block_editor_slider[index], LV_STATE_PRESSED) &&
            (lv_slider_get_value(block_editor_slider[index]) != position))
        {
            ui_updating = 1;
            lv_slider_set_value(block_editor_slider[index], position, LV_ANIM_OFF);
            ui_updating = 0;
        }
        openrig_ui_editor_control(index);
        openrig_units_format(editor_unit[index], block->parameter[index], now, sizeof(now));
        if (openrig_ui_unsaved_block_param(editor_block, index))
        {
            char was[OPENRIG_UNITS_TEXT];

            openrig_units_format(editor_unit[index], saved_snapshot.blocks[editor_block][2 + index],
                                 was, sizeof(was));
            snprintf(text, sizeof(text), "%.28s  %s (was %s)", name, now, was);
        }
        else
            snprintf(text, sizeof(text), "%.40s  %s", name, now);
        openrig_ui_set_text_if_changed(block_editor_parameter_label[index], text);
    }
}

static void openrig_ui_refresh_tuner(const OpenRigStatus* status)
{
    char text[32];
    uint8_t has_note = status->tuner_active && (status->tuner_note > 0);

    if (!status->tuner_on)
    {
        if (!lv_obj_has_flag(tuner_panel, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(tuner_panel, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (lv_obj_has_flag(tuner_panel, LV_OBJ_FLAG_HIDDEN))
    {
        lv_obj_clear_flag(tuner_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(tuner_panel);
        shown_valid = 0;
    }

    if (shown_valid && shown.tuner_on &&
        (has_note == (shown.tuner_active && (shown.tuner_note > 0))) &&
        (status->tuner_note == shown.tuner_note) && (status->tuner_cents == shown.tuner_cents))
        return;

    if (has_note)
    {
        int cents = status->tuner_cents;
        int clamped = cents;
        uint8_t in_tune = abs(cents) <= OPENRIG_UI_IN_TUNE_CENTS;

        if (clamped > OPENRIG_UI_CENTS_RANGE)
            clamped = OPENRIG_UI_CENTS_RANGE;
        if (clamped < -OPENRIG_UI_CENTS_RANGE)
            clamped = -OPENRIG_UI_CENTS_RANGE;

        snprintf(text, sizeof(text), "%s%d", note_name[status->tuner_note % 12],
                 (status->tuner_note / 12) - 1);
        lv_label_set_text(tuner_note_label, text);
        snprintf(text, sizeof(text), "%+d cents", cents);
        lv_label_set_text(tuner_cents_label, text);

        lv_obj_set_x(tuner_needle, OPENRIG_UI_METER_X + (OPENRIG_UI_METER_WIDTH / 2) -
                     (OPENRIG_UI_NEEDLE_WIDTH / 2) +
                     ((clamped * (OPENRIG_UI_METER_WIDTH / 2)) / OPENRIG_UI_CENTS_RANGE));
        lv_obj_set_style_bg_color(tuner_needle,
                                  lv_color_hex(in_tune ? OPENRIG_UI_COLOR_IN_TUNE :
                                               OPENRIG_UI_COLOR_ACCENT), LV_PART_MAIN);
        lv_obj_clear_flag(tuner_needle, LV_OBJ_FLAG_HIDDEN);
    }
    else
    {
        lv_label_set_text(tuner_note_label, "--");
        lv_label_set_text(tuner_cents_label, "Play a string");
        lv_obj_add_flag(tuner_needle, LV_OBJ_FLAG_HIDDEN);
    }
}

static void openrig_ui_refresh_looper(const OpenRigStatus* status)
{
    char text[32];
    uint32_t now;

    if (lv_obj_has_flag(looper_panel, LV_OBJ_FLAG_HIDDEN))
        return;

    // The pedal sends the looper state on its own only in its Looper footswitch mode, so ask.
    now = openrig_ui_now_ms();
    if (!looper_poll_valid || ((now - looper_poll_ms) >= 1000))
    {
        openrig_usb_looper(6, 0, 0, 1);
        looper_poll_ms = now;
        looper_poll_valid = 1;
    }

    for (uint8_t loop = 0; loop < OPENRIG_UI_LOOP_COUNT; loop++)
    {
        const uint8_t state = status->looper_known ? (status->looper_state[loop] & 3U) : 0;
        const uint8_t level = status->looper_known ? status->looper_level[loop] : 0;

        openrig_ui_set_text_if_changed(loop_state[loop],
                                       status->looper_known ? loop_state_name[state] : "--");
        lv_obj_set_style_text_color(loop_state[loop],
                                    lv_color_hex(status->looper_known ? loop_state_color[state] :
                                                  OPENRIG_UI_COLOR_MUTED), LV_PART_MAIN);
        if (status->looper_known)
            snprintf(text, sizeof(text), "Length %u.%u s", status->looper_length[loop] / 10U,
                     status->looper_length[loop] % 10U);
        else
            snprintf(text, sizeof(text), "Length --");
        openrig_ui_set_text_if_changed(loop_length[loop], text);
        lv_obj_set_width(loop_level_bar[loop], ((level * 220) / 127) + 1);
        // El pico que mide el pedal (fw 1.3.36), como una marca sobre la barra del nivel.
        if (status->meter_looper_known)
        {
            lv_obj_clear_flag(loop_peak_mark[loop], LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_x(loop_peak_mark[loop],
                         (lv_coord_t)(((uint32_t)status->meter_looper[loop] * 218U) / 127U));
        }
        else if (!lv_obj_has_flag(loop_peak_mark[loop], LV_OBJ_FLAG_HIDDEN))
        {
            lv_obj_add_flag(loop_peak_mark[loop], LV_OBJ_FLAG_HIDDEN);
        }
        openrig_ui_set_text_if_changed(loop_action_label[loop],
                                       status->looper_known ? loop_action_name[state] : "--");
        openrig_ui_set_card_style(loop_action[loop], status->looper_known && (state != 0), 0);
        lv_obj_set_style_border_width(loop_card[loop], (loop == looper_loop) ? 2 : 0, LV_PART_MAIN);
        lv_obj_set_style_border_color(loop_card[loop], lv_color_hex(OPENRIG_UI_COLOR_ACCENT),
                                      LV_PART_MAIN);
    }

    snprintf(text, sizeof(text), "LOOP %u settings", (unsigned)looper_loop + 1);
    openrig_ui_set_text_if_changed(looper_setting_label, text);

    // The level comes back from the pedal; input, bass, mid and treble are only sent.
    if (!status->looper_known)
        openrig_ui_set_text_if_changed(looper_setting_value[0], "--");
    else if (!lv_obj_has_state(looper_setting_slider[0], LV_STATE_PRESSED))
    {
        const uint8_t level = status->looper_level[looper_loop];

        if (lv_slider_get_value(looper_setting_slider[0]) != level)
        {
            ui_updating = 1;
            lv_slider_set_value(looper_setting_slider[0], level, LV_ANIM_OFF);
            ui_updating = 0;
        }
        snprintf(text, sizeof(text), "%u%%", openrig_ui_percent(level));
        openrig_ui_set_text_if_changed(looper_setting_value[0], text);
    }

    openrig_ui_set_text_if_changed(looper_reverse_label,
                                   looper_reverse[looper_loop] ? "REVERSE ON" : "REVERSE OFF");
    openrig_ui_set_text_if_changed(looper_half_label, looper_half[looper_loop] ? "HALF ON" : "HALF OFF");
    if (status->looper_known)
        snprintf(text, sizeof(text), "Memory %u%%", (unsigned)status->looper_memory);
    else
        snprintf(text, sizeof(text), "Memory --");
    openrig_ui_set_text_if_changed(looper_memory_label, text);
}

static void openrig_ui_refresh_acks(const OpenRigStatus* status)
{
    static const char* const name_text[4] =
    { "Name stored in the pedal", "That slot is empty", "The flash write failed",
      "Not installed: RAM boot" };

    if (status->name_ack_count != name_ack_seen)
    {
        name_ack_seen = status->name_ack_count;
        if (status->name_ack_status < 4)
            openrig_ui_toast(name_text[status->name_ack_status]);
        else
            openrig_ui_toast("The pedal refused the name");
    }

    if (status->save_ack_count != save_ack_seen)
    {
        save_ack_seen = status->save_ack_count;
        if (status->save_ack_status == 0)
            openrig_ui_toast("Preset saved to the pedal's flash");
        else
            openrig_ui_toast("The pedal refused the save");
    }

    if (status->slot_ack_count != slot_ack_seen)
    {
        slot_ack_seen = status->slot_ack_count;
        if (status->slot_ack_status == 0)
            openrig_ui_toast("Preset copied");
        else
            openrig_ui_toast("The pedal refused the copy");
    }

    if (status->slot_clear_count != slot_clear_seen)
    {
        static const char* const clear_text[4] =
        { "Preset emptied", "The pedal refused", "Emptied until power off", "The flash write failed" };

        slot_clear_seen = status->slot_clear_count;
        openrig_ui_toast(clear_text[status->slot_clear_status < 4 ? status->slot_clear_status : 1]);
    }

    if (status->tone_ack_count != tone_ack_seen)
    {
        tone_ack_seen = status->tone_ack_count;
        openrig_ui_toast(status->tone_ack_status == 0 ? "Tone sent to the pedal" :
                                                     "The pedal refused the tone");
    }

    if (status->adv_ack_count != adv_ack_seen)
    {
        adv_ack_seen = status->adv_ack_count;
        openrig_ui_toast(status->adv_ack_status == 0 ? "Sent to the pedal" :
                                                     "The pedal refused the change");
    }
}

static void openrig_ui_refresh_mic(const OpenRigStatus* status)
{
    if (lv_obj_has_flag(mic_panel, LV_OBJ_FLAG_HIDDEN))
        return;
    if (status->state_count == mic_dump_seen)
        return;         // no new dump from the pedal

    mic_dump_seen = status->state_count;
    memcpy(mic_bytes, status->cab_mic[mic_unit], OPENRIG_CAB_MIC_LENGTH);
    openrig_ui_mic_update();
}

static void openrig_ui_refresh_knob(const OpenRigStatus* status)
{
    char text[8];
    uint8_t custom = 0;

    if (!lv_obj_has_flag(knob_panel, LV_OBJ_FLAG_HIDDEN) &&
        (status->state_count != knob_dump_seen))
    {
        char hex[96];
        size_t used = 0;

        knob_dump_seen = status->state_count;
        for (uint8_t index = 0; index < OPENRIG_KNOB_MAP_LENGTH; index++)
            used += (size_t)snprintf(&hex[used], sizeof(hex) - used, "%02X ", status->knob_map[index]);
        openrig_ui_set_text_if_changed(knob_pedal_label, hex);

        // The pedal is the truth: take its map, whatever ours says.
        if (knob_map_sent_valid)
        {
            // A write is on its way: an answer that is not ours is an older dump, not the pedal.
            if (memcmp(status->knob_map, knob_map_sent, OPENRIG_KNOB_MAP_LENGTH) == 0)
            {
                knob_map_sent_valid = 0;       // the pedal has our map
            }
            else if (knob_map_retry < 3)
            {
                knob_map_retry++;
                openrig_usb_request_state();    // ask again, with a fresh answer
                return;
            }
            else
            {
                knob_map_sent_valid = 0;
                memcpy(knob_map, status->knob_map, OPENRIG_KNOB_MAP_LENGTH);
                openrig_ui_knob_update();
                openrig_ui_toast("The pedal has another knob map");
            }
            return;
        }
        if (memcmp(knob_map, status->knob_map, OPENRIG_KNOB_MAP_LENGTH) != 0)
            openrig_ui_toast("Knob map taken from the pedal");
        memcpy(knob_map, status->knob_map, OPENRIG_KNOB_MAP_LENGTH);
        openrig_ui_knob_update();
    }

    for (uint8_t layer = 0; layer < 2; layer++)
    {
        for (uint8_t knob = 0; knob < 4; knob++)
        {
            const uint8_t offset = openrig_ui_knob_offset(layer, knob);

            if (knob_map[offset] != 0x7F)
                custom++;
        }
    }
    snprintf(text, sizeof(text), "%u/8", (unsigned)custom);
    openrig_ui_set_text_if_changed(knob_card_state, text);

    if (status->knob_ack_count != knob_ack_seen)
    {
        knob_ack_seen = status->knob_ack_count;
        openrig_ui_toast(status->knob_ack_status == 0 ? "Knob map sent to the pedal" :
                                                     "The pedal refused the knob map");
    }

    if (status->parameter_valid[OPENRIG_UI_PEDAL_LOCK])
    {
        const uint8_t locked = (status->parameters[OPENRIG_UI_PEDAL_LOCK] >= 43);

        openrig_ui_set_text_if_changed(knob_lock_label, locked ? "LOCKED" : "FREE");
        lv_obj_set_style_text_color(knob_lock_label,
                                    lv_color_hex(locked ? 0xFF4D4D : OPENRIG_UI_COLOR_IN_TUNE), LV_PART_MAIN);
    }
}

static void openrig_ui_refresh_autosave(const OpenRigStatus* status)
{
    if (!status->autosave_known)
        return;

    if (!status->autosave_enabled)
        openrig_ui_set_text_if_changed(autosave_state_label, "OFF");
    else if (status->connected)
        openrig_ui_set_text_if_changed(autosave_state_label, "PAUSED");
    else
        openrig_ui_set_text_if_changed(autosave_state_label, "ON");
    lv_obj_set_style_text_color(autosave_state_label,
                                lv_color_hex(status->autosave_enabled ? OPENRIG_UI_COLOR_IN_TUNE :
                                             OPENRIG_UI_COLOR_MUTED), LV_PART_MAIN);
}

void openrig_ui_refresh(void)
{
    uint32_t now = openrig_ui_now_ms();

    if (!initialized || ((now - last_refresh_ms) < OPENRIG_UI_REFRESH_MS))
        return;
    last_refresh_ms = now;

    display_stack_free = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
    OPENRIG_TRACE(OPENRIG_TRACE_DISPLAY, 60);

    // Los hold del mapa propio que llevan 0,6 s abajo. Va antes de mirar el pedal: un controlador
    // puede estar pulsado aunque el pedal no responda.
    openrig_router_tick(now);
    openrig_ui_refresh_wifi(now);

    if (!openrig_usb_get_status(&ui_status))
    {
        // La sesión está ocupada y no ha dado el estado: se actualiza al menos la telemetría de la
        // placa, que no depende del pedal. El resto de la pantalla se queda con lo que tenía.
        openrig_ui_refresh_telemetry(&ui_status);
        return;
    }

    // The Bluetooth panel: the devices the scan has found, rebuilt when they change.
    if ((bt_panel != NULL) && !lv_obj_has_flag(bt_panel, LV_OBJ_FLAG_HIDDEN) &&
        ((midi_bluetooth_scan_count() != bt_shown_count) || ((now - bt_rebuild_ms) > 1500)))
    {
        midi_bluetooth_status_t bt;
        const uint8_t count = midi_bluetooth_scan_count();

        bt_rebuild_ms = now;
        bt_shown_count = count;
        midi_bluetooth_get_status(&bt);
        lv_obj_clean(bt_list);
        for (uint8_t index = 0; index < count; index++)
        {
            midi_bluetooth_device_t device;
            lv_obj_t* row;
            lv_obj_t* button;
            char text[64];

            if (!midi_bluetooth_scan_get(index, &device))
                continue;
            row = openrig_ui_box(bt_list, 4, index * 50, 700, 44, OPENRIG_UI_COLOR_PANEL, 6);
            snprintf(text, sizeof(text), "%s   %d dBm", device.name, (int)device.rssi);
            lv_label_set_text(openrig_ui_label(row, &lv_font_montserrat_20, 0xFFFFFF, 10, 10, 520,
                                               LV_TEXT_ALIGN_LEFT), text);
            button = openrig_ui_box(row, 540, 5, 150, 34, OPENRIG_UI_COLOR_OFF, 6);
            lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
            if (bt.connected && (strcmp(bt.device_name, device.name) == 0))
            {
                lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_IN_TUNE, 0, 10,
                                                   150, LV_TEXT_ALIGN_CENTER), "CONNECTED");
            }
            else
            {
                lv_obj_add_event_cb(button, openrig_ui_bt_connect_event, LV_EVENT_CLICKED,
                                    (void*)(intptr_t)index);
                lv_label_set_text(openrig_ui_label(button, &lv_font_montserrat_14, OPENRIG_UI_COLOR_ACCENT, 0, 10,
                                                   150, LV_TEXT_ALIGN_CENTER), "CONNECT");
            }
        }
        if (count == 0)
        {
            lv_label_set_text(openrig_ui_label(bt_list, &lv_font_montserrat_20, OPENRIG_UI_COLOR_MUTED, 10, 12,
                                               690, LV_TEXT_ALIGN_LEFT), "Looking for controllers...");
        }
        openrig_ui_touch_pad(bt_list);
    }

    // The MIDI map: the entries arrive one by one, so the list is rebuilt when they change.
    if ((midi_panel != NULL) && !lv_obj_has_flag(midi_panel, LV_OBJ_FLAG_HIDDEN) &&
        (ui_status.midi_map_entries_read != midi_read_count) && ((now - midi_rebuild_ms) > 500))
    {
        midi_rebuild_ms = now;
        midi_read_count = ui_status.midi_map_entries_read;
        midi_count = 0;
        for (uint8_t index = 0; index < OPENRIG_MIDI_MAP_MAX; index++)
        {
            const OpenRigMidiMapEntry* entry = &ui_status.midi_map_entry[index];

            if (!entry->valid || (midi_count >= OPENRIG_MIDI_MAP_MAX))
                continue;
            midi_entry[midi_count].type = entry->type;
            midi_entry[midi_count].channel = entry->channel;
            midi_entry[midi_count].number = entry->number;
            midi_entry[midi_count].action = entry->action;
            midi_entry[midi_count].arg0 = entry->arg0;
            midi_entry[midi_count].arg1 = entry->arg1;
            midi_count++;
        }
        lv_obj_clean(midi_list);
        openrig_ui_midi_rows();
    }

    // A learn started on a preset or a parameter: the captured control gets exactly that target.
    if (learn_target_armed && (learn_captured_count != midi_learn_seen))
    {
        midi_learn_seen = learn_captured_count;
        learn_target_armed = 0;
        {
            const OpenRigRouterEntry entry = { learn_type, learn_channel, learn_number,
                                               learn_target_action, learn_target_arg0, learn_target_arg1 };

            if (openrig_router_append(&entry))
            {
                openrig_router_save();
                if (midi_mode != 0)
                {
                    lv_obj_clean(midi_list);
                    openrig_ui_midi_rows();
                }
                openrig_ui_toast("Learned and kept in the controller map");
            }
            else
            {
                openrig_ui_toast("The controller map is full (64 entries)");
            }
        }
    }

    // The MIDI learn: when the user plays a control, the mapping joins the list.
    if (learn_armed && (learn_captured_count != midi_learn_seen))
    {
        midi_learn_seen = learn_captured_count;
        learn_armed = 0;
        if (midi_count >= OPENRIG_MIDI_MAP_MAX)
        {
            openrig_ui_toast("The pedal's MIDI memory is full (64 entries)");
            lv_label_set_text(learn_label, "The pedal's MIDI memory is full");
        }
        else
        {
            OpenRigUiMidiEntry learned;

            learned.type = learn_type;
            learned.channel = learn_channel;
            learned.number = learn_number;
            learned.action = learn_action;
            learned.arg0 = learn_arg0;
            learned.arg1 = (midi_mode == 0) ?
                               openrig_ui_midi_pedal_arg1(learn_action, learn_arg1,
                                                          (uint8_t)((learn_press == 3) ? 0 : learn_press),
                                                          (uint8_t)(learn_press == 3)) :
                               learn_arg1;
            if (openrig_ui_midi_put(&learned))
            {
                // En el mapa de la placa los flags van aparte de arg1 (ver openrig_router.h).
                if (midi_mode != 0)
                    openrig_router_set_flags((uint8_t)(openrig_router_count() - 1),
                                             (uint8_t)((learn_press == 3) ? 0 : learn_press),
                                             (uint8_t)(learn_press == 3));
                lv_obj_clean(midi_list);
                openrig_ui_midi_rows();
                openrig_ui_toast("Learned. Press SAVE to keep it.");
                lv_label_set_text(learn_label, "Learned. Press SAVE to keep it.");
            }
        }
    }

    if (!ui_status.connected || (ui_status.hello_status != OPENRIG_HELLO_OK))
    {
        blocks_request_sent = 0;
        parameters_request_sent = 0;
        autosave_requested = 0;
    }
    else if ((current_view == OPENRIG_VIEW_BLOCKS) && !blocks_request_sent)
    {
        openrig_usb_request_blocks();
        blocks_request_sent = 1;
        // The whole live state: the blocks, the knob map, the cab mics.
        openrig_usb_request_state();
    }
    else if ((current_view == OPENRIG_VIEW_STAGE) && !ui_status.blocks_known && !blocks_request_sent)
    {
        // One read per connection for the Stage signal chain; later preset changes are pushed
        // by the pedal with BLOCKS, so Stage never polls.
        openrig_usb_request_blocks();
        blocks_request_sent = 1;
    }
    else if ((current_view == OPENRIG_VIEW_GLOBAL) && !parameters_request_sent)
    {
        openrig_usb_request_parameters();
        parameters_request_sent = 1;
    }
    else if ((current_view == OPENRIG_VIEW_GLOBAL) && !autosave_requested)
    {
        openrig_usb_request_autosave();
        autosave_requested = 1;
    }

    openrig_ui_toast_tick();
    openrig_ui_refresh_acks(&ui_status);
    openrig_ui_refresh_mic(&ui_status);
    openrig_ui_refresh_knob(&ui_status);
    openrig_ui_refresh_autosave(&ui_status);
    openrig_ui_refresh_tuner(&ui_status);
    openrig_ui_refresh_stage(&ui_status);
    // El espectro del bloque del EQ, mientras el panel esté abierto.
    if ((eq_panel != NULL) && !lv_obj_has_flag(eq_panel, LV_OBJ_FLAG_HIDDEN))
        openrig_ui_eq_spectrum_refresh();
    // La historia del estado (deshacer profundo) y la foto del preset guardado.
    openrig_ui_history_update(&ui_status);
    openrig_ui_saved_update(&ui_status);
    openrig_ui_refresh_presets(&ui_status);
    openrig_ui_refresh_blocks(&ui_status);
    openrig_ui_refresh_global(&ui_status);
    openrig_ui_refresh_pedal(&ui_status);
    openrig_ui_refresh_split(&ui_status);
    openrig_ui_refresh_looper(&ui_status);
    openrig_ui_refresh_block_editor(&ui_status);
    shown = ui_status;
    shown_valid = 1;
}

#else

void openrig_ui_init(void)
{
}

void openrig_ui_refresh(void)
{
}

#endif
