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

#ifndef _OPENRIG_USB_H
#define _OPENRIG_USB_H

#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "usb_comms.h"
#include "openrig_protocol.h"
#include "openrig_caps.h"
#include "openrig_session.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    uint8_t connected;
    // Por qué no hay conexión, para que la pantalla lo diga: 0 = nada que contar, 1 = sin memoria
    // para el mutex, 2 = sin memoria para la cola de recepción, 3 = sin memoria para la de envío,
    // 4 = el driver MIDI no se instala, 5 = el MIDI del pedal no abre.
    uint8_t usb_error_stage;
    int32_t usb_error_code;
    // 0 = el pedal no está en el bus, 1 = está, 2 = está pero sin interfaz MIDIStreaming, 3 = hay
    // otro dispositivo.
    uint8_t usb_state;
    uint8_t hello_status;
    uint8_t role_granted;
    uint8_t request_state;
    uint8_t firmware_major;
    uint8_t firmware_minor;
    uint8_t firmware_patch;
    uint8_t active_slot;
    uint8_t presets_known;
    uint8_t blocks_known;
    uint8_t parameters_known;
    char preset_name[OPENRIG_PRESET_NAME_LENGTH];
    OpenRigPreset preset[OPENRIG_PRESET_COUNT];
    OpenRigBlock block[OPENRIG_BLOCK_COUNT];
    uint8_t chain_order[OPENRIG_BLOCK_COUNT];
    uint8_t parameters[OPENRIG_PARAMETER_COUNT];
    uint8_t parameter_valid[OPENRIG_PARAMETER_COUNT];
    uint8_t tuner_on;
    uint8_t tuner_active;
    uint8_t tuner_note;
    int8_t tuner_cents;
    uint8_t tuner_locked;
    uint8_t chain_known;
    uint8_t chain_lane[OPENRIG_BLOCK_COUNT];
    uint8_t split_enabled;
    uint8_t split_type;
    uint8_t split_xover;
    uint8_t split_level_a;
    uint8_t split_level_b;
    uint8_t split_pan_a;
    uint8_t split_pan_b;
    uint8_t split_flags;
    uint8_t split_blend;
    uint8_t meters_known;
    uint8_t meter_in;
    uint8_t meter_out;
    // Los tramos del 0x42 que la placa usa (ver openrig_protocol.h).
    uint8_t meter_comp_known;
    uint8_t meter_comp_gain[OPENRIG_METERS_SLOTS];
    uint8_t meter_comp_in[OPENRIG_METERS_SLOTS];
    uint8_t meter_comp_out[OPENRIG_METERS_SLOTS];
    uint8_t meter_looper_known;                                  // 1.3.36: el pico de cada loop
    uint8_t meter_looper[OPENRIG_METERS_LOOPS];
    uint8_t meter_block_known;
    uint8_t meter_block[OPENRIG_BLOCK_COUNT];
    uint8_t meter_out_lim_known;                                 // 1.3.60: limitador, 0,5 dB por paso
    uint8_t meter_out_lim_gr;
    uint8_t meter_dyneq_known;                                    // 1.3.61: la Dynamic EQ del preset (4 bandas)
    uint8_t meter_dyneq[4];
    uint8_t meter_dyneq_per_slot_known;                            // 1.3.73: la Dynamic EQ propia de cada slot (4 x 10)
    uint8_t meter_dyneq_per_slot[OPENRIG_METERS_SLOTS][4];

    // The pedal's own MIDI map (0x36).
    uint8_t midi_map_count;
    uint8_t midi_map_entries_read;
    OpenRigMidiMapEntry midi_map_entry[OPENRIG_MIDI_MAP_MAX];

    // From offset 324 of the 0x73 dump: each block's own Dynamic EQ and Multiband EQ setting.
    uint8_t block_settings_known;
    uint8_t block_dyneq[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t block_dyneq_valid[OPENRIG_BLOCK_COUNT];
    uint8_t block_eq[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t block_eq_valid[OPENRIG_BLOCK_COUNT];
    uint8_t looper_known;
    uint8_t looper_selected;
    uint8_t looper_memory;
    uint8_t looper_state[3];
    uint8_t looper_level[3];
    uint16_t looper_length[3];
    uint8_t state_known;
    uint8_t tempo_div[OPENRIG_BLOCK_COUNT];
    uint16_t pedal_bpm_x10;
    uint8_t type_result_block;
    uint8_t type_result_status;
    uint8_t type_result_count;
    uint8_t name_ack_slot;
    uint8_t name_ack_status;
    uint8_t name_ack_count;
    uint8_t save_ack_slot;
    uint8_t save_ack_status;
    uint8_t save_ack_count;
    uint8_t cab_mic[2][OPENRIG_CAB_MIC_LENGTH];
    uint8_t knob_map[OPENRIG_KNOB_MAP_LENGTH];
    uint8_t knob_ack_count;
    uint8_t knob_ack_status;
    uint8_t slot_ack_count;
    uint8_t slot_ack_status;
    uint8_t slot_clear_count;
    uint8_t slot_clear_status;
    uint8_t fx_tone[8];
    uint8_t tone_ack_count;
    uint8_t tone_ack_status;
    uint8_t eq_ext[32];
    uint8_t mtap[45];
    uint8_t dyneq[32];
    uint8_t eq_cut[14];
    uint8_t nam_cal[9];
    uint8_t adv_ack_count;
    uint8_t adv_ack_status;
    uint8_t autosave_known;
    uint8_t autosave_enabled;
    uint8_t state_count;
    uint32_t sent_count;
    uint32_t received_count;
    uint32_t transport_error_count;

    // Lo que el pedal puede hacer según su firmware (vacío hasta que llega el HELLO_REPLY).
    OpenRigCaps caps;

    // La telemetría de la respuesta a PING (0x41).
    uint8_t ping_known;
    uint32_t ping_count;
    uint8_t cpu_pct;
    uint8_t temp_c;
    uint8_t booted_from_flash;
    uint8_t board_id;
    uint8_t chip_uid[16];
} OpenRigStatus;

// Devuelve ESP_OK solo si el MIDI del pedal quedó abierto: sin eso, la placa no debe dar el pedal
// por conectado (la tarea de clase reintenta cada 2 s).
esp_err_t openrig_usb_init(class_driver_t* driver_obj, uint16_t vendor_id, uint16_t product_id,
                          uint16_t interface_index, QueueHandle_t comms_queue);
void openrig_usb_deinit(void);
void openrig_usb_handle(class_driver_t* driver_obj);
// Lo que le queda libre a la pila de la tarea USB-MIDI, en bytes (0 si aún no ha corrido).
uint32_t openrig_usb_midi_stack_free(void);

void openrig_usb_step_preset(int delta);
void openrig_usb_select_preset(uint8_t slot);
void openrig_usb_request_blocks(void);
void openrig_usb_request_parameters(void);
void openrig_usb_set_parameter(uint8_t parameter, uint8_t value);
void openrig_usb_set_block_enabled(uint8_t block, uint8_t enabled);
void openrig_usb_toggle_block_enabled(uint8_t block);
void openrig_usb_set_block_parameter(uint8_t block, uint8_t index, uint8_t value);
void openrig_usb_set_tuner(uint8_t enabled);
void openrig_usb_toggle_tuner(void);
void openrig_usb_request_chain(void);
void openrig_usb_set_split(const uint8_t* split, const uint8_t* lanes);
void openrig_usb_looper(uint8_t op, uint8_t a, uint8_t b, uint8_t length);
void openrig_usb_set_bpm(uint16_t bpm_x10);
void openrig_usb_tap(void);
void openrig_usb_set_block_division(uint8_t block, uint8_t division);
void openrig_usb_request_spectrum(uint8_t block);
void openrig_usb_set_block_type(uint8_t block, uint8_t type);
void openrig_usb_move_block(uint8_t block, int delta);
void openrig_usb_set_preset_name(uint8_t slot, const char* name);
void openrig_usb_save_preset(uint8_t slot);
void openrig_usb_set_cab_mic(uint8_t unit, const uint8_t* bytes);
void openrig_usb_set_knob_map(const uint8_t* map);
void openrig_usb_copy_slot(uint8_t source, uint8_t target);
// Intercambia dos slots: el estado de cada uno pasa al otro, y sus nombres también.
void openrig_usb_swap_slots(uint8_t first, uint8_t second);
// Las instantáneas del estado del preset: la foto de lo que suena, la de lo guardado y reescribirlas.
// Lo que el enrutado de la placa necesita del estado del pedal. La copia entera (OpenRigStatus)
// mide unos 3 KB y no cabe en la pila de las tareas que lo llaman.
typedef struct
{
    uint8_t parameters[OPENRIG_PARAMETER_COUNT];
    uint8_t block_flags[OPENRIG_BLOCK_COUNT];     // el byte de flags de cada bloque
    uint8_t split[9];                             // enabled, type, xover, level A/B, pan A/B, flags, blend
    uint8_t active_slot;
    uint8_t chain_known;
    uint8_t autosave_known;
    uint8_t autosave_enabled;
} OpenRigRouterView;

uint8_t openrig_usb_get_router_view(OpenRigRouterView* out);

void openrig_usb_capture(OpenRigSnapshot* out);
uint8_t openrig_usb_restore(const OpenRigSnapshot* snapshot);
uint8_t openrig_usb_restoring(void);
// El A/B de la placa: la primera vez toma la referencia, y después cada toque cambia de lado y
// guarda lo que había en el otro. Devuelve 0 = referencia tomada, 1 = suena la referencia (B),
// 2 = suena lo vivo (A). Vive aquí, y no en la pantalla, para que también lo pueda mapear a un
// control MIDI.
uint8_t openrig_usb_ab_toggle(void);
uint8_t openrig_usb_ab_active(void);
void openrig_usb_ab_reset(void);
void openrig_usb_read_saved(uint8_t slot);
uint8_t openrig_usb_saved(uint8_t slot, OpenRigSnapshot* out);
void openrig_usb_clear_slot(uint8_t slot);
void openrig_usb_set_tone(const uint8_t* tone);
void openrig_usb_send_advanced(uint8_t command, const uint8_t* payload, size_t length);
// The pedal's own MIDI map (0x36): clear it, add an entry, save it to the flash or read it back.
void openrig_usb_midi_map_clear(void);
void openrig_usb_midi_map_add(uint8_t type, uint8_t channel, uint8_t number, uint8_t action, uint8_t arg0,
                              uint8_t arg1);
void openrig_usb_midi_map_save(void);
void openrig_usb_midi_map_read(void);
void openrig_usb_midi_map_write(const uint8_t* entries, uint8_t count);
void openrig_usb_set_autosave(uint8_t enabled);
void openrig_usb_request_autosave(void);
void openrig_usb_request_state(void);
// Copies the last spectrum frame; the bands belong to the block returned in *block.
uint8_t openrig_usb_get_spectrum(uint8_t* block, uint8_t* count, uint8_t* bands_in, uint8_t* bands_out);
uint8_t openrig_usb_tuner_on(void);
uint8_t openrig_usb_get_status(OpenRigStatus* status);

// One command that expects an answer (editor commands, reads). Only one at a time.
uint8_t openrig_usb_request(uint8_t command, const uint8_t* payload, size_t length, uint8_t reply_command,
                            uint32_t timeout_ms);
// Copies a finished request's reply out and frees the slot. Returns its final state.
enum OpenRigRequestState openrig_usb_request_take(uint8_t* reply, size_t capacity, size_t* length,
                                                  uint8_t* error_code);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
