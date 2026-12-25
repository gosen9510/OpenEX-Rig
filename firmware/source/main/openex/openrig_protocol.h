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

#ifndef _OPENRIG_PROTOCOL_H
#define _OPENRIG_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENRIG_MANUFACTURER_NONCOMMERCIAL   0x7D
#define OPENRIG_MANUFACTURER_ID_1           0x4E
#define OPENRIG_MANUFACTURER_ID_2           0x32

#define OPENRIG_PROTOCOL_MAJOR               1
#define OPENRIG_PROTOCOL_MINOR               0
#define OPENRIG_CONTROLLER_ROLE             0
#define OPENRIG_EDITOR_ROLE                 1

#define OPENRIG_PRESET_COUNT                 16
#define OPENRIG_PRESET_NAME_LENGTH           20
#define OPENRIG_BLOCK_COUNT                 14
#define OPENRIG_BLOCK_PARAMETER_COUNT       4
#define OPENRIG_FIRST_PARAMETER_ID          14
#define OPENRIG_LAST_PARAMETER_ID           44
#define OPENRIG_PARAMETER_COUNT             (OPENRIG_LAST_PARAMETER_ID + 1)
#define OPENRIG_MAX_SYSEX_LENGTH            1280   // el volcado 0x73 del firmware 1.3.83 mide 997 bytes
#define OPENRIG_SPECTRUM_BANDS               64
#define OPENRIG_METERS_SLOTS                10    // los slots asignables (fx_slot_index de fw/fx.h)
#define OPENRIG_METERS_LOOPS                 3
#define OPENRIG_SPECTRUM_OFF                 0x7F
// Live 0x73 dump: <slot> <nam1> <nam2> <14> <order[14]> <14 x 6> <lanes[14]> <split[9]> <2>
// <mic[24]> <eq_ext[32]> <knob_map[12]> <3> <knob_main[4]> <fx_tone[5]> <mtap[45]> <div[14]> <bpm[2]>.
#define OPENRIG_STATE_DIVISION_OFFSET        252
#define OPENRIG_STATE_BPM_OFFSET             266
#define OPENRIG_STATE_PREFIX_LENGTH          268
// The live dump (0x73) layout, in payload bytes:
//   0 slot, 1..2 NAM ready, 3 block count, 4..17 chain order, 18..101 the block records
//   (6 bytes each, by block id), 102..115 lanes, 116..124 split, 125..126 cab IR ready,
//   127..150 the cab mic setups (2 x 12), 151..180 the EQ bands (10 x 3), 181 EQ level,
//   182 EQ flags, 183..194 the knob map (6 x {block, param}), 195..196 the EQ cuts,
//   197 cab 1 long IR, 198..201 the Main knob (2 x {block, param}), 202..206 the FX tone,
//   207..251 the multi-tap, 252..265 the beat division, 266..267 the BPM.
#define OPENRIG_STATE_CAB_MIC_OFFSET         127
#define OPENRIG_STATE_KNOB_MAP_OFFSET        183
#define OPENRIG_STATE_KNOB_MAIN_OFFSET       198
#define OPENRIG_STATE_FX_TONE_OFFSET        202
#define OPENRIG_STATE_FX_TONE_EXT_OFFSET    321
#define OPENRIG_STATE_EQ_EXT_OFFSET         151
#define OPENRIG_STATE_MTAP_OFFSET           207
#define OPENRIG_STATE_DYNEQ_OFFSET          268
#define OPENRIG_STATE_NAM_CAL_OFFSET        300
#define OPENRIG_STATE_EQ_CUT_OFFSET         195
#define OPENRIG_STATE_EQ_CUT_EXT_OFFSET     309
// The fixed part of the dump ends here. From this offset on come each block's own settings
// (fw 1.3.73 / 1.3.77): <n> n x (<block> <32 B>) for the Dynamic EQ blocks, then
// the same for the Multiband EQ blocks.
#define OPENRIG_STATE_FIXED_LENGTH          324
#define OPENRIG_BLOCK_SETTING_LENGTH         32
#define OPENRIG_CAB_MIC_LENGTH               12
#define OPENRIG_KNOB_MAP_LENGTH              16
#define OPENRIG_MIDI_MAP_MAX                 64

enum OpenRigHostCommand
{
    OPENRIG_CMD_PING = 0x01,          // editor keep-alive; reply 0x41
    OPENRIG_CMD_SET_BLOCK_TYPE = 0x18, // <block> <type>; reply 0x1C, then 0x73 and 0x1B
    OPENRIG_CMD_AUTOSAVE_GET = 0x22,  // reply 0x62
    OPENRIG_CMD_AUTOSAVE_SET = 0x23,  // <0 off | 1 on>; reply 0x62
    OPENRIG_CMD_SAVE_PARAMS = 0x20,     // <slot>; reply 0x60 (editor only)
    OPENRIG_CMD_FX_GET_STATE = 0x33,  // the live preset's dump; reply 0x73
    OPENRIG_CMD_CAB_MIC = 0x39,       // <unit 0|1> <12 mic bytes>; reply 0x79
    OPENRIG_CMD_KNOB_SET_MAP = 0x3C,  // <slot|0x7F> <16 map bytes>; reply 0x7C
    OPENRIG_CMD_SLOT_GET_STATE = 0x25, // <slot>; reply 0x63 (the stored preset)
    OPENRIG_CMD_SLOT_SET_STATE = 0x35, // <slot> <153 bytes>; reply 0x75
    OPENRIG_CMD_SLOT_CLEAR = 0x4D,     // <slot>; reply 0x5B
    OPENRIG_CMD_FX_SET_TONE = 0x3F,    // <slot|0x7F> <8 tone bytes>; reply 0x7F
    OPENRIG_CMD_FX_SET_EQ = 0x3B,       // <slot|0x7F> <32 EQ bytes>; reply 0x7B
    OPENRIG_CMD_MTAP_SET = 0x4B,        // <slot|0x7F> <unit> <22 unit bytes>; reply 0x64
    OPENRIG_CMD_DYNEQ_SET = 0x57,       // <slot|0x7F> <32 bytes>; reply 0x4C
    OPENRIG_CMD_EQ_CUT_SET = 0x5B,      // <slot|0x7F> <block> <lo> <hi> <slopes>; reply 0x4E
    OPENRIG_CMD_NAM_CAL_SET = 0x59,     // <slot|0x7F> <9 bytes>; reply 0x4D
    OPENRIG_CMD_LOOPER = 0x0B,
    OPENRIG_CMD_SET_PARAM = 0x26,
    OPENRIG_CMD_SELECT_PRESET = 0x27,
    OPENRIG_CMD_HELLO = 0x28,
    OPENRIG_CMD_SUBSCRIBE = 0x29,
    OPENRIG_CMD_PRESETS_GET = 0x2A,
    OPENRIG_CMD_PRESET_SET_NAME = 0x2B, // <slot> <name_len> <name>; reply 0x67 (editor only)
    OPENRIG_CMD_BLOCKS_GET = 0x2C,
    OPENRIG_CMD_PARAMS_GET = 0x2D,
    OPENRIG_CMD_BLOCK_SET_PARAM = 0x30,
    OPENRIG_CMD_BLOCK_SET_ENABLE = 0x31,
    OPENRIG_CMD_SPLIT = 0x38,         // 9 split bytes (+ 14 lane bytes); reply 0x78
    OPENRIG_CMD_SET_ORDER = 0x32,     // <order[14]>; reply 0x72 <ok>
    OPENRIG_CMD_TEMPO = 0x4F,         // op 0 BPM, op 1 tap, op 2/3 beat divisions (editor)
    OPENRIG_CMD_CHAIN_GET = 0x50,
    OPENRIG_CMD_SPECTRUM_GET = 0x53,  // <block 0..13 | 0x7F off>; reply 0x7A for 3 s
    OPENRIG_CMD_MIDI_MAP = 0x36,       // sub 0 clear, 1 add, 2 count, 3 save, 5 read an entry
    OPENRIG_CMD_SET_SLOT_DRAFT = 0x3E, // <slot> <0 saved | 1 unsaved edits in the pedal's RAM>
    OPENRIG_CMD_STOMP_SET_EXT_CFG = 0x34, // <count> <led_mode> <4 bank colours> <16 slots>; ack 0x74
};

// One entry of the pedal's MIDI map: the control that triggers it and what it does.
typedef struct
{
    uint8_t type;       // 1 note, 2 control change, 3 program change
    uint8_t channel;    // 0..15, or 127 (any channel)
    uint8_t number;     // the note, the CC or the program
    uint8_t action;     // what the control does (midi_map.h MM_ACT_*)
    uint8_t arg0;
    uint8_t arg1;
    uint8_t valid;
} OpenRigMidiMapEntry;

enum OpenRigPedalCommand
{
    // La respuesta a PING: el pedal la manda con 0x41 (el 0x41 que envía el host es otra cosa).
    OPENRIG_CMD_PING_REPLY = 0x41,
    OPENRIG_CMD_TUNER = 0x49,
    OPENRIG_CMD_TYPE_RESULT = 0x1C,   // <block> <type now> <status: 0 ok, 1 same, 2 limit, 3 rotary, 4 bad>
    OPENRIG_CMD_ORDER_ACK = 0x72,
    OPENRIG_CMD_SAVE_ACK = 0x60,       // <slot> <status: 0 saved, 1 refused>
    OPENRIG_CMD_AUTOSAVE_STATE = 0x62, // <enabled> <mask lo> <mask mid> <mask hi2> <booted>
    OPENRIG_CMD_NAME_ACK = 0x67,       // <slot> <status: 0 stored, 1 empty slot, 2 flash failed, 3 not installed>
    OPENRIG_CMD_CAB_MIC_ACK = 0x79,    // <unit> <status>
    OPENRIG_CMD_SLOT_STATE = 0x63,     // the stored preset of a slot, like the live dump
    OPENRIG_CMD_SLOT_SET_ACK = 0x75,   // <slot> <status: 0 written, 1 refused>
    OPENRIG_CMD_SLOT_CLEAR_ACK = 0x5B, // <slot> <status: 0 cleared, 1 refused, 2 RAM only, 3 flash failed>
    OPENRIG_CMD_FX_TONE_ACK = 0x7F,    // <target> <status>
    OPENRIG_CMD_FX_EQ_ACK = 0x7B,      // <target> <status>
    OPENRIG_CMD_MTAP_STATE = 0x64,     // <target> <45 bytes>
    OPENRIG_CMD_DYNEQ_STATE = 0x4C,    // <target> <32 bytes>
    OPENRIG_CMD_EQ_CUT_STATE = 0x4E,   // <target> <bytes>
    OPENRIG_CMD_NAM_CAL_STATE = 0x4D,  // <target> <9 bytes>
    OPENRIG_CMD_KNOB_MAP_ACK = 0x7C,   // <target> <status>
    OPENRIG_CMD_CHAIN = 0x4F,         // reply to CHAIN_GET (the host's 0x4F is TEMPO)
    OPENRIG_CMD_METERS = 0x42,
    OPENRIG_CMD_PARAM = 0x5D,
    OPENRIG_CMD_PRESET = 0x5E,
    OPENRIG_CMD_ERROR = 0x5F,
    OPENRIG_CMD_HELLO_REPLY = 0x65,
    OPENRIG_CMD_PRESETS = 0x66,
    OPENRIG_CMD_BLOCKS = 0x70,
    OPENRIG_CMD_BLOCK = 0x71,
    OPENRIG_CMD_PARAMS = 0x77,
    OPENRIG_CMD_LOOPER_STATE = 0x5C,
    OPENRIG_CMD_FX_STATE = 0x73,    // the live preset's full dump (editor)
    OPENRIG_CMD_MIDI_MAP_ENTRY = 0x76,  // <sub> <index> <count> [<type> <ch> <num> <action> <arg0> <arg1> ...]
    OPENRIG_CMD_SPECTRUM = 0x7A,    // <block> <in[64]> <out[64]>
};

enum OpenRigFeature
{
    OPENRIG_FEATURE_LOOPER = 1U << 0,
    OPENRIG_FEATURE_TUNER = 1U << 1,
    OPENRIG_FEATURE_METERS = 1U << 2,
    OPENRIG_FEATURE_PRESET_NAMES = 1U << 3,
    OPENRIG_FEATURE_BLOCKS = 1U << 4,
    OPENRIG_FEATURE_CHAIN = 1U << 5,
    OPENRIG_FEATURE_SLOTS_150 = 1U << 6,   // fw 1.4.0+
};

enum OpenRigStream
{
    OPENRIG_STREAM_TUNER = 1U << 0,
    OPENRIG_STREAM_METERS = 1U << 1,
    OPENRIG_STREAM_LOOPER = 1U << 2,
};

enum OpenRigParseResult
{
    OPENRIG_PARSE_OK,
    OPENRIG_PARSE_IGNORED,
    OPENRIG_PARSE_TRUNCATED,
    OPENRIG_PARSE_INVALID,
};

typedef struct
{
    uint8_t flags;
    char name[OPENRIG_PRESET_NAME_LENGTH];
} OpenRigPreset;

typedef struct
{
    uint8_t id;
    uint8_t flags;
    uint8_t category;
    uint8_t model;
    uint8_t parameter[OPENRIG_BLOCK_PARAMETER_COUNT];
} OpenRigBlock;

typedef struct
{
    uint8_t hello_received;
    uint8_t compatible;
    uint8_t protocol_major;
    uint8_t protocol_minor;
    uint8_t role;
    uint8_t firmware_major;
    uint8_t firmware_minor;
    uint8_t firmware_patch;
    uint8_t slots;
    uint8_t active_slot;
    uint8_t block_count;
    uint16_t features;
    uint8_t installed;

    // La respuesta a PING (0x41), la telemetría del pedal. Mide 44 bytes en el firmware 1.3.83 y
    // 45 en el 1.4.x, así que cada campo se lee solo cuando el mensaje llega hasta él.
    uint8_t ping_known;
    uint32_t ping_count;             // crece con cada respuesta; la interfaz se refresca con él
    uint8_t cpu_pct;                 // 0..127
    uint8_t temp_c;                  // temperatura del DIE en °C; 127 = no disponible
    uint8_t booted_from_flash;       // 1 = arrancó de la flash, 0 = de la RAM
    uint8_t board_id;                // 0 = ToneX One
    uint8_t active_slot_hi;          // parte alta del slot, solo en 1.4.x
    uint8_t chip_uid[16];            // un dígito hexadecimal por byte, como en el serie USB

    OpenRigPreset preset[OPENRIG_PRESET_COUNT];
    uint8_t preset_count;
    uint8_t presets_known;
    OpenRigBlock block[OPENRIG_BLOCK_COUNT];
    uint8_t chain_order[OPENRIG_BLOCK_COUNT];
    uint8_t blocks_known;
    uint8_t parameters[OPENRIG_PARAMETER_COUNT];
    uint8_t parameter_valid[OPENRIG_PARAMETER_COUNT];
    uint8_t parameters_known;

    uint8_t tuner_active;
    uint8_t tuner_note;
    int8_t tuner_cents;
    uint8_t tuner_locked;

    // CHAIN_GET: the real chain order, the lane of each block and the parallel split.
    uint8_t chain_lane[OPENRIG_BLOCK_COUNT];
    uint8_t chain_known;
    uint8_t split_enabled;
    uint8_t split_type;
    uint8_t split_xover;
    uint8_t split_level_a;
    uint8_t split_level_b;
    uint8_t split_pan_a;
    uint8_t split_pan_b;
    uint8_t split_flags;
    uint8_t split_blend;

    // METERS (stream 0x42): picos en pasos de 0,5 dB, 127 = 0 dBFS. El mensaje crece con el firmware
    // (send_meters_sysex en fw/main.c), así que cada tramo se lee solo si el mensaje llega hasta él.
    uint8_t meters_known;
    uint8_t meter_in;
    uint8_t meter_out;
    uint8_t meter_comp_known;                                     // 1.3.8: el compresor de cada slot
    uint8_t meter_comp_gain[OPENRIG_METERS_SLOTS];                // 64 + 2 dB; 64 = sin reducción
    uint8_t meter_comp_in[OPENRIG_METERS_SLOTS];
    uint8_t meter_comp_out[OPENRIG_METERS_SLOTS];
    uint8_t meter_looper_known;                                  // 1.3.36: el pico de cada loop
    uint8_t meter_looper[OPENRIG_METERS_LOOPS];
    uint8_t meter_block_known;                                    // 1.3.59: la salida de cada bloque
    uint8_t meter_block[OPENRIG_BLOCK_COUNT];
    uint8_t meter_out_lim_known;                                 // 1.3.60: limitador, 0,5 dB por paso
    uint8_t meter_out_lim_gr;
    uint8_t meter_dyneq_known;                                    // 1.3.61: la Dynamic EQ del preset (4 bandas)
    uint8_t meter_dyneq[4];
    uint8_t meter_dyneq_per_slot_known;                            // 1.3.73: la Dynamic EQ propia de cada slot (4 x 10)
    uint8_t meter_dyneq_per_slot[OPENRIG_METERS_SLOTS][4];

    // LOOPER_STATE: the three loops.
    uint8_t looper_known;
    uint8_t looper_selected;
    uint8_t looper_memory;
    uint8_t looper_restart;
    uint8_t looper_state[3];
    uint8_t looper_level[3];
    uint16_t looper_length[3];

    // Live 0x73 dump: the beat division of each block and the pedal's BPM.
    uint8_t state_known;
    uint8_t state_count;             // grows with every dump; wraps
    uint8_t tempo_div[OPENRIG_BLOCK_COUNT];
    uint16_t pedal_bpm_x10;

    // 0x73: the mic setup of the two cab units (12 bytes each).
    uint8_t cab_mic[2][OPENRIG_CAB_MIC_LENGTH];

    // 0x73: the knob map (16 bytes): Bass/Mid/Treble x 2 layers, then the Main knob x 2 layers.
    uint8_t knob_map[OPENRIG_KNOB_MAP_LENGTH];

    // 0x62: the pedal's own auto-save.
    uint8_t autosave_known;
    uint8_t autosave_enabled;
    uint8_t autosave_mask[3];        // the slots the pedal saved since the host took them

    // 0x79: the answer to a cab mic change.
    uint8_t cab_mic_ack_count;

    // 0x7C: the answer to a knob map change.
    uint8_t knob_ack_count;
    uint8_t knob_ack_status;

    // 0x63: the stored preset of a slot, kept whole so it can be copied to another slot.
    uint8_t slot_dump[768];
    uint16_t slot_dump_length;
    uint8_t slot_dump_slot;
    uint8_t slot_dump_valid;

    // 0x75 and 0x5B: the answers to a slot write and to a slot clear.
    uint8_t slot_ack_count;
    uint8_t slot_ack_status;
    uint8_t slot_clear_count;
    uint8_t slot_clear_status;

    // The tone of the delay and the reverb: 5 bytes in the dump and 3 more at the end.
    uint8_t fx_tone[8];

    // 0x7F: the answer to a tone change.
    uint8_t tone_ack_count;
    uint8_t tone_ack_status;

    // The advanced settings of the preset, as they come in the dump.
    uint8_t eq_ext[32];       // the 10-band EQ: 10 x {freq, gain, Q} + level + flags
    uint8_t mtap[45];         // the 4-Tap: 1 + 2 x 22
    uint8_t dyneq[32];        // the Dynamic EQ: 4 bands x 8
    uint8_t eq_cut[14];       // the preset's cuts (2) and the three extra EQ blocks (12)
    uint8_t nam_cal[9];       // the NAM calibration: the flags and 4 x 2 bytes

    // From offset 324 of the dump: each block's own Dynamic EQ and Multiband EQ setting.
    uint8_t block_settings_known;
    uint8_t block_dyneq[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t block_dyneq_valid[OPENRIG_BLOCK_COUNT];
    uint8_t block_eq[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t block_eq_valid[OPENRIG_BLOCK_COUNT];

    // The answers to the advanced settings.
    uint8_t adv_ack_count;
    uint8_t adv_ack_status;

    // 0x7A: the spectrum of one block's input and output, 64 bands of 20 Hz to 20 kHz.
    uint8_t spectrum_block;
    uint8_t spectrum_count;         // frames received for spectrum_block; wraps
    uint8_t spectrum_in[OPENRIG_SPECTRUM_BANDS];
    uint8_t spectrum_out[OPENRIG_SPECTRUM_BANDS];

    // 0x36 and 0x76: the pedal's own MIDI map, up to 64 entries.
    uint8_t midi_map_count;              // how many entries the pedal has
    uint8_t midi_map_count_known;
    uint8_t midi_map_entries_read;       // how many we have received
    uint8_t midi_map_read_complete;
    OpenRigMidiMapEntry midi_map_entry[OPENRIG_MIDI_MAP_MAX];

    // 0x1C: the answer to a type switch.
    uint8_t type_result_block;
    uint8_t type_result_type;
    uint8_t type_result_status;       // 0 ok, 1 already that type, 2/3 the preset is full, 4 no such type
    uint8_t type_result_count;        // grows with every answer; wraps

    // 0x67: the answer to a preset rename.
    uint8_t name_ack_slot;
    uint8_t name_ack_status;
    uint8_t name_ack_count;            // grows with every answer; wraps

    // 0x60: the answer to a preset save.
    uint8_t save_ack_slot;
    uint8_t save_ack_status;
    uint8_t save_ack_count;            // grows with every answer; wraps

    uint8_t error_command;
    uint8_t error_code;
    uint32_t parse_error_count;
    uint32_t sysex_count;
} OpenRigProtocolState;

typedef struct
{
    uint8_t buffer[OPENRIG_MAX_SYSEX_LENGTH];
    size_t length;
    uint8_t receiving;
    uint32_t overflow_count;
} OpenRigSysexReassembler;

typedef void (*OpenRigSysexCallback)(const uint8_t* message, size_t length, void* context);

void openrig_protocol_state_init(OpenRigProtocolState* state);
void openrig_reassembler_init(OpenRigSysexReassembler* reassembler);
uint32_t openrig_reassembler_feed(OpenRigSysexReassembler* reassembler, const uint8_t* usb_data,
                                   size_t usb_length, OpenRigSysexCallback callback, void* context);
enum OpenRigParseResult openrig_protocol_parse(OpenRigProtocolState* state, const uint8_t* message,
                                               size_t length);

size_t openrig_protocol_build_sysex(uint8_t* output, size_t output_size, uint8_t command,
                                    const uint8_t* payload, size_t payload_length);
size_t openrig_protocol_encode_usb_midi(uint8_t* output, size_t output_size,
                                        const uint8_t* sysex, size_t sysex_length);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
