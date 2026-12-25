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

#ifndef _OPENRIG_SESSION_H
#define _OPENRIG_SESSION_H

#include <stddef.h>
#include <stdint.h>

#include "openrig_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPENRIG_SESSION_HELLO_TIMEOUT_MS     500
#define OPENRIG_SESSION_HELLO_RETRY_MS       1000
#define OPENRIG_SESSION_KEEPALIVE_MS         1500
#define OPENRIG_SESSION_PING_INTERVAL_MS      1500
#define OPENRIG_SESSION_REQUEST_TIMEOUT_MS    1500
#define OPENRIG_SESSION_REQUEST_MAX           320
#define OPENRIG_SESSION_REFRESH_DELAY_MS      200
#define OPENRIG_SESSION_TAP_INTERVAL_MS       160
#define OPENRIG_SESSION_LOOPER_QUEUE           4
#define OPENRIG_SESSION_SPECTRUM_REFRESH_MS    1000
#define OPENRIG_SESSION_EDIT_INTERVAL_MS     10
#define OPENRIG_TUNER_PARAMETER_ID           30
#define OPENRIG_SESSION_EDIT_PARAMETER_COUNT (OPENRIG_LAST_PARAMETER_ID - OPENRIG_FIRST_PARAMETER_ID + 1)
#define OPENRIG_SESSION_EDIT_COUNT           (OPENRIG_SESSION_EDIT_PARAMETER_COUNT + OPENRIG_BLOCK_COUNT + \
                                               (OPENRIG_BLOCK_COUNT * OPENRIG_BLOCK_PARAMETER_COUNT))

enum OpenRigHelloStatus
{
    OPENRIG_HELLO_NOT_STARTED,
    OPENRIG_HELLO_WAITING,
    OPENRIG_HELLO_OK,
    OPENRIG_HELLO_TIMEOUT,
    OPENRIG_HELLO_INCOMPATIBLE
};

// One command that expects an answer: sent on the next tick, finished by the reply or by the timeout.
enum OpenRigRequestState
{
    OPENRIG_REQUEST_IDLE = 0,
    OPENRIG_REQUEST_PENDING,       // accepted, not sent yet
    OPENRIG_REQUEST_SENT,          // sent, waiting for its reply
    OPENRIG_REQUEST_DONE,          // the reply arrived
    OPENRIG_REQUEST_REFUSED,       // the pedal answered ERROR for this command
    OPENRIG_REQUEST_TIMEOUT,
    OPENRIG_REQUEST_FAILED         // the send failed
};

typedef struct
{
    uint8_t state;
    uint8_t command;
    uint8_t reply_command;
    uint8_t error_code;
    size_t length;
    uint32_t timeout_ms;
    uint32_t sent_ms;
    size_t reply_length;
    uint8_t payload[OPENRIG_SESSION_REQUEST_MAX];
    uint8_t reply[OPENRIG_MAX_SYSEX_LENGTH];
} OpenRigRequest;

// Returns 0 on success. Called for every command the session decides to send.
typedef int (*OpenRigSendFn)(uint8_t command, const uint8_t* payload, size_t length, void* context);

/*
 Minimal controller-role session. The only traffic it generates is:
   - HELLO (streams 0) until HELLO_REPLY arrives
   - one PRESETS_GET after a compatible HELLO_REPLY (preset names)
   - BLOCKS_GET / PARAMS_GET only when the corresponding UI view is opened
   - SELECT_PRESET when a preset change is requested
   - controller edits, coalesced and rate-limited per value
   - SET_PARAM 30 + SUBSCRIBE when the tuner is toggled
   - SUBSCRIBE keep-alive, only while the tuner is open
 The only received messages that cause a send are pedal-side tuner on/off
 changes, which are followed by one SUBSCRIBE so the tuner stream matches.
*/
// Una foto del estado del preset que la placa sabe leer y reescribir: los 14 bloques, la cadena, los
// carriles, el split, los micros, el EQ, el 4-Tap, la Dynamic EQ, los cortes, la calibración NAM, el
// tono, la división de tempo y los siete escalares del preset.
typedef struct
{
    uint8_t blocks[OPENRIG_BLOCK_COUNT][6];                 // on/off, tipo, 4 parámetros
    uint8_t chain_order[OPENRIG_BLOCK_COUNT];
    uint8_t chain_lane[OPENRIG_BLOCK_COUNT];
    uint8_t split[9];
    uint8_t cab_mic[2][OPENRIG_CAB_MIC_LENGTH];
    uint8_t eq_ext[32];
    uint8_t eq_cut[14];
    uint8_t mtap[45];
    uint8_t dyneq[32];
    uint8_t block_dyneq[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t block_dyneq_valid[OPENRIG_BLOCK_COUNT];
    uint8_t block_eq[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_SETTING_LENGTH];
    uint8_t block_eq_valid[OPENRIG_BLOCK_COUNT];
    uint8_t nam_cal[9];
    uint8_t fx_tone[8];
    uint8_t tempo_div[OPENRIG_BLOCK_COUNT];
    uint8_t scalars[7];                                     // ganancia, graves, medios, agudos, volumen, color, ruta
} OpenRigSnapshot;

typedef struct
{
    OpenRigProtocolState protocol;
    uint8_t hello_status;
    uint32_t hello_sent_ms;
    uint8_t hello_sent;
    uint8_t presets_requested;
    uint8_t blocks_get_pending;
    uint8_t params_get_pending;

    uint8_t select_pending;
    uint8_t select_slot;

    uint8_t tuner_on;
    uint8_t tuner_change_pending;
    uint8_t subscribe_pending;
    uint32_t last_tx_ms;

    uint8_t parameter_pending[OPENRIG_PARAMETER_COUNT];
    uint32_t parameter_last_tx_ms[OPENRIG_PARAMETER_COUNT];
    uint8_t parameter_last_tx_valid[OPENRIG_PARAMETER_COUNT];
    uint8_t block_enable_pending[OPENRIG_BLOCK_COUNT];
    uint8_t block_enable_value[OPENRIG_BLOCK_COUNT];
    uint32_t block_enable_last_tx_ms[OPENRIG_BLOCK_COUNT];
    uint8_t block_enable_last_tx_valid[OPENRIG_BLOCK_COUNT];
    uint8_t block_parameter_pending[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_PARAMETER_COUNT];
    uint8_t block_parameter_value[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_PARAMETER_COUNT];
    uint32_t block_parameter_last_tx_ms[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_PARAMETER_COUNT];
    uint8_t block_parameter_last_tx_valid[OPENRIG_BLOCK_COUNT][OPENRIG_BLOCK_PARAMETER_COUNT];
    uint8_t edit_cursor;

    uint8_t role;
    uint8_t ping_sends;
    uint8_t refresh_pending;
    uint32_t last_ping_ms;
    uint32_t ping_count;
    uint32_t refresh_at_ms;
    uint32_t now_ms;
    uint8_t chain_get_pending;
    uint8_t split_pending;
    uint8_t split_length;
    uint8_t split_payload[9 + OPENRIG_BLOCK_COUNT];
    uint8_t looper_queue[OPENRIG_SESSION_LOOPER_QUEUE][3];
    uint8_t looper_queue_length[OPENRIG_SESSION_LOOPER_QUEUE];
    uint8_t looper_queue_head;
    uint8_t looper_queue_count;
    uint8_t tempo_pending;
    uint8_t tempo_length;
    uint8_t tempo_payload[4];
    uint8_t tap_pending;
    uint8_t tap_sent;
    uint32_t last_tap_ms;
    uint8_t spectrum_block;           // OPENRIG_SPECTRUM_OFF while nothing is analysed
    uint8_t spectrum_pending;
    uint8_t spectrum_sent;
    uint32_t spectrum_last_ms;
    uint8_t type_pending;
    uint8_t type_sent;
    uint8_t type_block;
    uint8_t type_value;
    uint32_t type_sent_ms;
    uint8_t order_pending;
    uint8_t name_pending;
    uint8_t name_slot;
    uint8_t name_length;
    char name_text[OPENRIG_PRESET_NAME_LENGTH];
    uint8_t save_pending;
    uint8_t save_slot;
    uint8_t cab_mic_pending;
    uint8_t cab_mic_unit;
    uint8_t cab_mic_bytes[OPENRIG_CAB_MIC_LENGTH];
    uint8_t autosave_pending;
    uint8_t autosave_value;
    uint8_t autosave_requested;
    uint8_t state_pending;
    uint8_t knob_map_pending;
    uint8_t knob_map_bytes[OPENRIG_KNOB_MAP_LENGTH];
    uint8_t copy_read_pending;
    uint8_t copy_write_pending;
    uint8_t copy_active;
    uint8_t copy_source;
    uint8_t copy_target;
    uint8_t copy_advanced_step;
    uint8_t copy_payload[153];
    uint8_t copy_payload_length;
    // Intercambio de dos slots: se guarda el volcado de uno, se copia el otro encima y luego se
    // escribe el volcado guardado. Los nombres se cambian cuando termina.
    uint8_t swap_active;
    uint8_t swap_step;                      // 1 = leyendo, 2 = copiando el segundo en el primero, 3 = al revés
    uint8_t swap_wait;
    uint8_t swap_a;
    uint8_t swap_b;
    uint32_t swap_started_ms;
    uint8_t swap_dump[768];
    uint16_t swap_dump_length;
    uint8_t swap_name_pending;              // 0..2 cambios de nombre por hacer
    uint8_t swap_name_slot[2];
    char swap_name_text[2][OPENRIG_PRESET_NAME_LENGTH];
    // Las instantáneas: la que se está reescribiendo en el pedal y la del preset guardado.
    OpenRigSnapshot restore;
    uint8_t restore_active;
    uint8_t restore_step;
    uint8_t restore_block;
    uint8_t restore_tries;
    OpenRigSnapshot saved;
    uint8_t saved_valid;
    uint8_t saved_slot;
    uint8_t saved_read_pending;
    uint8_t saved_read_slot;
    uint8_t clear_pending;
    uint8_t clear_slot;
    uint8_t tone_pending;
    uint8_t tone_bytes[8];
    uint8_t adv_pending;
    uint8_t adv_command;
    uint8_t adv_payload[64];
    uint8_t adv_length;
    uint8_t midi_map_read_active;
    uint8_t midi_map_read_index;
    uint8_t midi_map_write_active;
    uint8_t midi_map_write_index;
    uint8_t midi_map_write_count;
    uint8_t midi_map_write_entries[OPENRIG_MIDI_MAP_MAX][6];
    OpenRigRequest request;

    uint32_t sent_count;
    uint32_t received_count;
} OpenRigSession;

void openrig_session_init(OpenRigSession* session);
void openrig_session_on_message(OpenRigSession* session, const uint8_t* message, size_t length);
void openrig_session_tick(OpenRigSession* session, uint32_t now_ms, OpenRigSendFn send, void* context);

uint8_t openrig_session_ready(const OpenRigSession* session);
void openrig_session_step_preset(OpenRigSession* session, int delta);
void openrig_session_select_preset(OpenRigSession* session, uint8_t slot);
void openrig_session_request_blocks(OpenRigSession* session);
void openrig_session_request_parameters(OpenRigSession* session);
void openrig_session_set_parameter(OpenRigSession* session, uint8_t parameter, uint8_t value);
void openrig_session_set_block_enabled(OpenRigSession* session, uint8_t block, uint8_t enabled);
void openrig_session_toggle_block_enabled(OpenRigSession* session, uint8_t block);
void openrig_session_set_block_parameter(OpenRigSession* session, uint8_t block, uint8_t index,
                                          uint8_t value);
void openrig_session_set_tuner(OpenRigSession* session, uint8_t enabled);

// HELLO role: OPENRIG_CONTROLLER_ROLE (0) unless set to OPENRIG_EDITOR_ROLE (1) before the first HELLO.
void openrig_session_set_role(OpenRigSession* session, uint8_t role);

// Returns 1 when accepted. Only one request at a time; it is sent on the next tick.
uint8_t openrig_session_request(OpenRigSession* session, uint8_t command, const uint8_t* payload,
                                size_t length, uint8_t reply_command, uint32_t timeout_ms);
enum OpenRigRequestState openrig_session_request_state(const OpenRigSession* session);
// The finished request's reply (NULL unless DONE). Cleared by openrig_session_request_clear.
const uint8_t* openrig_session_request_reply(const OpenRigSession* session, size_t* length, uint8_t* error_code);
void openrig_session_request_clear(OpenRigSession* session);

// Chain topology (CHAIN_GET), parallel split (0x38), looper (0x0B) and tempo (0x4F).
void openrig_session_request_chain(OpenRigSession* session);
// split: 9 bytes (enabled, type, xover, level A, level B, pan A, pan B, flags, blend). lanes: one per block, or NULL.
void openrig_session_set_split(OpenRigSession* session, const uint8_t* split, const uint8_t* lanes);
// length: 1 to 3 payload bytes (op, a, b).
void openrig_session_looper(OpenRigSession* session, uint8_t op, uint8_t a, uint8_t b, uint8_t length);
void openrig_session_set_bpm(OpenRigSession* session, uint16_t bpm_x10);
void openrig_session_tap(OpenRigSession* session);
// The beat division one block follows (tempo.h: 0 Free, 1 1/4, 2 dotted 1/8, 3 1/8, 4 triplet 1/8, 5 1/2, 6 1/16).
void openrig_session_set_block_division(OpenRigSession* session, uint8_t block, uint8_t division);
// The pedal analyses one block for 3 s after each ask: block 0..13, or OPENRIG_SPECTRUM_OFF to stop.
void openrig_session_request_spectrum(OpenRigSession* session, uint8_t block);
// Type switch, with the pedal's rules: an effect is (category << 3) | model, amps and cabs are the model byte.
void openrig_session_set_block_type(OpenRigSession* session, uint8_t block, uint8_t type);
// Swaps the block with the previous (delta < 0) or next (delta > 0) block of its lane.
void openrig_session_move_block(OpenRigSession* session, uint8_t block, int delta);
// Renames a slot of the pedal: PRESET_SET_NAME (0x2B). The pedal answers with 0x67.
void openrig_session_set_preset_name(OpenRigSession* session, uint8_t slot, const char* name);
// Writes the live preset into a slot of the pedal's flash: SAVE_PARAMS (0x20). It answers 0x60.
void openrig_session_save_preset(OpenRigSession* session, uint8_t slot);
// The mic setup of a cab unit (12 bytes): CAB_SET_MIC_CFG (0x39). The pedal answers 0x79.
void openrig_session_set_cab_mic(OpenRigSession* session, uint8_t unit, const uint8_t* bytes);
// The pedal's own auto-save: AUTOSAVE_GET (0x22) and AUTOSAVE_SET (0x23).
void openrig_session_request_autosave(OpenRigSession* session);
void openrig_session_set_autosave(OpenRigSession* session, uint8_t enabled);
// Asks for the live preset's whole dump (0x33): the pedal answers 0x73.
void openrig_session_request_fx_state(OpenRigSession* session);
// The knob map of the live preset (16 bytes): KNOB_SET_MAP (0x3C). The pedal answers 0x7C.
void openrig_session_set_knob_map(OpenRigSession* session, const uint8_t* map);
// Copies the stored preset of one slot into another: read it (0x25), then write it (0x35).
void openrig_session_copy_slot(OpenRigSession* session, uint8_t source, uint8_t target);
// Intercambia dos slots: el estado de cada uno pasa al otro, y sus nombres también.
void openrig_session_swap_slots(OpenRigSession* session, uint8_t first, uint8_t second);
// La foto del estado que el pedal tiene ahora.
void openrig_session_capture(const OpenRigSession* session, OpenRigSnapshot* out);
// Empieza a reescribir el estado con esa foto: 1 si la aceptó (hay que esperar a que termine).
uint8_t openrig_session_restore(OpenRigSession* session, const OpenRigSnapshot* snapshot);
uint8_t openrig_session_restoring(const OpenRigSession* session);
// Pide el preset guardado de un slot (0x25); cuando llega, queda en session->saved.
void openrig_session_read_saved(OpenRigSession* session, uint8_t slot);
uint8_t openrig_session_saved(const OpenRigSession* session, uint8_t slot, OpenRigSnapshot* out);
// Empties a slot of the pedal: CLEAR_SLOT (0x4D). It answers 0x5B.
void openrig_session_clear_slot(OpenRigSession* session, uint8_t slot);
// The tone of the delay and the reverb of the live preset (8 bytes): FX_SET_TONE (0x3F).
void openrig_session_set_tone(OpenRigSession* session, const uint8_t* tone);
// One of the advanced settings (the EQ, the 4-Tap, the Dynamic EQ, the EQ cuts, the NAM
// calibration): the command and its payload, the target byte included.
void openrig_session_send_advanced(OpenRigSession* session, uint8_t command, const uint8_t* payload,
                                   size_t length);

// The pedal's own MIDI map (0x36): clear it, add an entry, save it to the flash or read it back.
void openrig_session_midi_map_clear(OpenRigSession* session);
void openrig_session_midi_map_add(OpenRigSession* session, uint8_t type, uint8_t channel, uint8_t number,
                                  uint8_t action, uint8_t arg0, uint8_t arg1);
void openrig_session_midi_map_save(OpenRigSession* session);
void openrig_session_midi_map_read(OpenRigSession* session);
// Writes the whole table to the pedal: clear it, add every entry and save it to the flash.
void openrig_session_midi_map_write(OpenRigSession* session, const uint8_t* entries, uint8_t count);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
