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

#include "openrig_session.h"

#include <string.h>

static const uint8_t controller_name[] = "Polar Max V1";

static uint8_t openrig_session_copy_build(const OpenRigProtocolState* protocol, uint8_t target,
                                          uint8_t* out, size_t out_size);
static void openrig_session_swap_tick(OpenRigSession* session, uint32_t now_ms, OpenRigSendFn send,
                                      void* context);
static void openrig_session_restore_tick(OpenRigSession* session, uint32_t now_ms, OpenRigSendFn send,
                                         void* context);
static uint8_t openrig_session_snapshot_from_dump(const uint8_t* dump, size_t length,
                                                  OpenRigSnapshot* out);

static int openrig_session_send(OpenRigSession* session, uint32_t now_ms, OpenRigSendFn send,
                                void* context, uint8_t command, const uint8_t* payload, size_t length)
{
    if (send(command, payload, length, context) != 0)
        return -1;

    session->sent_count++;
    session->last_tx_ms = now_ms;
    return 0;
}

static uint8_t openrig_session_streams(const OpenRigSession* session)
{
    return session->tuner_on ? OPENRIG_STREAM_TUNER : 0;
}

static void openrig_session_clear_pending_edits(OpenRigSession* session)
{
    memset(session->parameter_pending, 0, sizeof(session->parameter_pending));
    memset(session->block_enable_pending, 0, sizeof(session->block_enable_pending));
    memset(session->block_parameter_pending, 0, sizeof(session->block_parameter_pending));
}

static uint8_t openrig_session_edit_ready(uint8_t valid, uint32_t last_tx_ms, uint32_t now_ms)
{
    return !valid || ((now_ms - last_tx_ms) >= OPENRIG_SESSION_EDIT_INTERVAL_MS);
}

static void openrig_session_send_pending_edit(OpenRigSession* session, uint32_t now_ms,
                                               OpenRigSendFn send, void* context)
{
    uint8_t payload[3];

    for (uint8_t attempt = 0; attempt < OPENRIG_SESSION_EDIT_COUNT; attempt++)
    {
        uint8_t slot = (uint8_t)((session->edit_cursor + attempt) % OPENRIG_SESSION_EDIT_COUNT);

        if (slot < OPENRIG_SESSION_EDIT_PARAMETER_COUNT)
        {
            uint8_t parameter = (uint8_t)(OPENRIG_FIRST_PARAMETER_ID + slot);
            if (!session->parameter_pending[parameter] ||
                !openrig_session_edit_ready(session->parameter_last_tx_valid[parameter],
                                            session->parameter_last_tx_ms[parameter], now_ms))
                continue;

            payload[0] = parameter;
            payload[1] = session->protocol.parameters[parameter];
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SET_PARAM,
                                     payload, 2) != 0)
                return;
            session->parameter_pending[parameter] = 0;
            session->parameter_last_tx_ms[parameter] = now_ms;
            session->parameter_last_tx_valid[parameter] = 1;
            session->edit_cursor = (uint8_t)((slot + 1) % OPENRIG_SESSION_EDIT_COUNT);
            return;
        }

        slot = (uint8_t)(slot - OPENRIG_SESSION_EDIT_PARAMETER_COUNT);
        if (slot < OPENRIG_BLOCK_COUNT)
        {
            uint8_t block = slot;
            if (!session->block_enable_pending[block] ||
                !openrig_session_edit_ready(session->block_enable_last_tx_valid[block],
                                            session->block_enable_last_tx_ms[block], now_ms))
                continue;

            payload[0] = block;
            payload[1] = session->block_enable_value[block];
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_BLOCK_SET_ENABLE,
                                     payload, 2) != 0)
                return;
            session->block_enable_pending[block] = 0;
            session->block_enable_last_tx_ms[block] = now_ms;
            session->block_enable_last_tx_valid[block] = 1;
            session->edit_cursor = (uint8_t)((OPENRIG_SESSION_EDIT_PARAMETER_COUNT + block + 1) %
                                             OPENRIG_SESSION_EDIT_COUNT);
            return;
        }

        slot = (uint8_t)(slot - OPENRIG_BLOCK_COUNT);
        {
            uint8_t block = (uint8_t)(slot / OPENRIG_BLOCK_PARAMETER_COUNT);
            uint8_t index = (uint8_t)(slot % OPENRIG_BLOCK_PARAMETER_COUNT);
            if (!session->block_parameter_pending[block][index] ||
                !openrig_session_edit_ready(session->block_parameter_last_tx_valid[block][index],
                                            session->block_parameter_last_tx_ms[block][index], now_ms))
                continue;

            payload[0] = block;
            payload[1] = index;
            payload[2] = session->block_parameter_value[block][index];
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_BLOCK_SET_PARAM,
                                     payload, 3) != 0)
                return;
            session->block_parameter_pending[block][index] = 0;
            session->block_parameter_last_tx_ms[block][index] = now_ms;
            session->block_parameter_last_tx_valid[block][index] = 1;
            session->edit_cursor = (uint8_t)((OPENRIG_SESSION_EDIT_PARAMETER_COUNT +
                                              OPENRIG_BLOCK_COUNT + slot + 1) %
                                             OPENRIG_SESSION_EDIT_COUNT);
            return;
        }
    }
}

void openrig_session_init(OpenRigSession* session)
{
    memset(session, 0, sizeof(*session));
    openrig_protocol_state_init(&session->protocol);
    session->hello_status = OPENRIG_HELLO_NOT_STARTED;
    session->spectrum_block = OPENRIG_SPECTRUM_OFF;
}

uint8_t openrig_session_ready(const OpenRigSession* session)
{
    return session->protocol.hello_received && session->protocol.compatible;
}

static void openrig_session_request_on_message(OpenRigSession* session, uint8_t command,
                                               const uint8_t* message, size_t length)
{
    OpenRigRequest* request = &session->request;

    if ((command == OPENRIG_CMD_TYPE_RESULT) && session->type_pending && session->type_sent &&
        (length >= 8) && (message[5] == session->type_block))
    {
        // The pedal answered the type switch: the block record follows, ask for it.
        session->type_pending = 0;
        if (session->protocol.features & OPENRIG_FEATURE_BLOCKS)
            session->blocks_get_pending = 1;
        if (session->protocol.features & OPENRIG_FEATURE_CHAIN)
            session->chain_get_pending = 1;
        return;
    }

    if (request->state != OPENRIG_REQUEST_SENT)
        return;

    if ((command == OPENRIG_CMD_ERROR) && (length >= 8) && (message[5] == request->command))
    {
        request->state = OPENRIG_REQUEST_REFUSED;
        request->error_code = message[6];
    }
    else if (command == request->reply_command)
    {
        if (length <= OPENRIG_MAX_SYSEX_LENGTH)
        {
            memcpy(request->reply, message, length);
            request->reply_length = length;
        }
        else
        {
            request->reply_length = 0;
        }
        request->state = OPENRIG_REQUEST_DONE;
    }
}

// An editor gets private dumps (0x41 + 0x73) after a preset change instead of the public blocks and
// parameters, so the session asks for them itself.
static void openrig_session_schedule_refresh(OpenRigSession* session, uint32_t at_ms)
{
    session->refresh_pending = 1;
    session->refresh_at_ms = at_ms;
}

void openrig_session_on_message(OpenRigSession* session, const uint8_t* message, size_t length)
{
    uint8_t tuner_was_valid = session->protocol.parameter_valid[OPENRIG_TUNER_PARAMETER_ID];
    uint8_t tuner_before = session->protocol.parameters[OPENRIG_TUNER_PARAMETER_ID];
    uint8_t command;

    if ((message == NULL) || (length < 6) || (message[0] != 0xF0) || (message[length - 1] != 0xF7))
        return;

    command = message[4];
    session->received_count++;
    openrig_session_request_on_message(session, command, message, length);

    if (openrig_protocol_parse(&session->protocol, message, length) != OPENRIG_PARSE_OK)
        return;

    switch (command)
    {
        case OPENRIG_CMD_HELLO_REPLY:
            session->hello_status = session->protocol.compatible ?
                                    OPENRIG_HELLO_OK : OPENRIG_HELLO_INCOMPATIBLE;
            // Con el rol de editor llega el volcado privado del preset (0x73): sin pedirlo, la
            // pantalla no tiene el mapa de los knobs ni los ajustes propios de cada bloque.
            if (session->protocol.compatible && (session->role == OPENRIG_EDITOR_ROLE))
                session->state_pending = 1;
            break;

        case OPENRIG_CMD_PRESET:
            // The pedal changed preset itself; never override it with an older request.
            session->select_pending = 0;
            openrig_session_clear_pending_edits(session);
            if (session->role == OPENRIG_EDITOR_ROLE)
                openrig_session_schedule_refresh(session, session->now_ms);    // the switch is done
            break;

        case OPENRIG_CMD_FX_STATE:
            // The pedal changed something: the dump has the blocks and the tempo, but the split
            // and the lanes only come with the chain. Ask for it so the screen stays true.
            if (session->protocol.features & OPENRIG_FEATURE_CHAIN)
                session->chain_get_pending = 1;
            break;

        case OPENRIG_CMD_SLOT_STATE:
            // The stored preset arrived: write it into the target slot.
            if (session->copy_active)
            {
                const uint8_t length = openrig_session_copy_build(&session->protocol,
                                                                 session->copy_target,
                                                                 session->copy_payload,
                                                                 sizeof(session->copy_payload));

                if (length > 0)
                {
                    session->copy_payload_length = length;
                    session->copy_write_pending = 1;
                }
                else
                {
                    session->copy_active = 0;
                }
            }
            // O era la lectura del preset guardado, para comparar con lo que suena.
            if (session->saved_read_pending &&
                (session->protocol.slot_dump_slot == session->saved_read_slot))
            {
                session->saved_valid = (uint8_t)(openrig_session_snapshot_from_dump(session->protocol.slot_dump,
                                                                                   session->protocol.slot_dump_length,
                                                                                   &session->saved) != 0);
                session->saved_slot = session->saved_read_slot;
                session->saved_read_pending = 0;
            }
            break;

        case OPENRIG_CMD_PARAM:
        case OPENRIG_CMD_PARAMS:
        {
            uint8_t tuner_now = session->protocol.parameters[OPENRIG_TUNER_PARAMETER_ID];

            // Follow a tuner toggled on the pedal (its own 3-second hold) so the screen matches.
            if (session->protocol.parameter_valid[OPENRIG_TUNER_PARAMETER_ID] &&
                (!tuner_was_valid || (tuner_now != tuner_before)) &&
                !session->tuner_change_pending)
            {
                uint8_t on = tuner_now >= 64;
                if (on != session->tuner_on)
                {
                    session->tuner_on = on;
                    session->subscribe_pending = 1;
                }
            }
        } break;

        case OPENRIG_CMD_TUNER:
            if (!session->protocol.tuner_active && session->tuner_on && !session->tuner_change_pending)
            {
                session->tuner_on = 0;
                session->subscribe_pending = 1;
            }
            break;

        default:
            break;
    }
}

void openrig_session_tick(OpenRigSession* session, uint32_t now_ms, OpenRigSendFn send, void* context)
{
    uint8_t payload[5 + sizeof(controller_name) - 1];

    session->now_ms = now_ms;

    if (!session->protocol.hello_received)
    {
        if (!session->hello_sent || ((now_ms - session->hello_sent_ms) >= OPENRIG_SESSION_HELLO_RETRY_MS))
        {
            payload[0] = OPENRIG_PROTOCOL_MAJOR;
            payload[1] = OPENRIG_PROTOCOL_MINOR;
            payload[2] = session->role;
            payload[3] = 0;
            payload[4] = sizeof(controller_name) - 1;
            memcpy(&payload[5], controller_name, sizeof(controller_name) - 1);

            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_HELLO,
                                     payload, sizeof(payload)) == 0)
            {
                if (!session->hello_sent)
                    session->hello_status = OPENRIG_HELLO_WAITING;
                session->hello_sent = 1;
                session->hello_sent_ms = now_ms;
            }
        }
        else if ((now_ms - session->hello_sent_ms) >= OPENRIG_SESSION_HELLO_TIMEOUT_MS)
        {
            session->hello_status = OPENRIG_HELLO_TIMEOUT;
        }
        return;
    }

    if (!session->protocol.compatible)
        return;

    if (session->request.state == OPENRIG_REQUEST_PENDING)
    {
        if (openrig_session_send(session, now_ms, send, context, session->request.command,
                                 session->request.payload, session->request.length) == 0)
        {
            session->request.state = OPENRIG_REQUEST_SENT;
            session->request.sent_ms = now_ms;
        }
        else
        {
            session->request.state = OPENRIG_REQUEST_FAILED;
        }
    }
    else if (session->request.state == OPENRIG_REQUEST_SENT)
    {
        if ((now_ms - session->request.sent_ms) >= session->request.timeout_ms)
            session->request.state = OPENRIG_REQUEST_TIMEOUT;
    }

    if (!session->presets_requested)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_PRESETS_GET, NULL, 0) == 0)
            session->presets_requested = 1;
    }

    if (session->select_pending)
    {
        payload[0] = session->select_slot;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SELECT_PRESET, payload, 1) == 0)
        {
            session->select_pending = 0;
            if (session->role == OPENRIG_EDITOR_ROLE)
                openrig_session_schedule_refresh(session, now_ms + OPENRIG_SESSION_REFRESH_DELAY_MS);
        }
    }

    if (session->refresh_pending && ((int32_t)(now_ms - session->refresh_at_ms) >= 0))
    {
        session->refresh_pending = 0;
        if (session->protocol.features & OPENRIG_FEATURE_BLOCKS)
            session->blocks_get_pending = 1;
        session->params_get_pending = 1;
        if (session->protocol.features & OPENRIG_FEATURE_CHAIN)
            session->chain_get_pending = 1;
    }

    if (session->blocks_get_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_BLOCKS_GET, NULL, 0) == 0)
            session->blocks_get_pending = 0;
    }
    if (session->params_get_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_PARAMS_GET, NULL, 0) == 0)
            session->params_get_pending = 0;
    }

    if (session->chain_get_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_CHAIN_GET, NULL, 0) == 0)
            session->chain_get_pending = 0;
    }

    if (session->type_pending && !session->type_sent)
    {
        payload[0] = session->type_block;
        payload[1] = session->type_value;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SET_BLOCK_TYPE, payload, 2) == 0)
        {
            session->type_sent = 1;
            session->type_sent_ms = now_ms;
        }
    }
    else if (session->type_pending && ((now_ms - session->type_sent_ms) >= OPENRIG_SESSION_REQUEST_TIMEOUT_MS))
        session->type_pending = 0;       // no answer: the pedal refused it silently

    if (session->order_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SET_ORDER,
                                 session->protocol.chain_order, OPENRIG_BLOCK_COUNT) == 0)
        {
            session->order_pending = 0;
            if (session->protocol.features & OPENRIG_FEATURE_CHAIN)
                session->chain_get_pending = 1;
        }
    }

    if (session->split_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SPLIT,
                                 session->split_payload, session->split_length) == 0)
        {
            session->split_pending = 0;
            // The pedal does not report the split back to an editor: read it again.
            if (session->protocol.features & OPENRIG_FEATURE_CHAIN)
                session->chain_get_pending = 1;
        }
    }

    if (session->name_pending)
    {
        uint8_t name_payload[2 + OPENRIG_PRESET_NAME_LENGTH];

        name_payload[0] = session->name_slot;
        name_payload[1] = session->name_length;
        memcpy(&name_payload[2], session->name_text, session->name_length);
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_PRESET_SET_NAME,
                                 name_payload, (size_t)(2 + session->name_length)) == 0)
            session->name_pending = 0;
    }

    if (session->save_pending)
    {
        uint8_t save_payload[1];

        save_payload[0] = session->save_slot;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SAVE_PARAMS,
                                 save_payload, 1) == 0)
            session->save_pending = 0;
    }

    if (session->cab_mic_pending)
    {
        uint8_t mic_payload[1 + OPENRIG_CAB_MIC_LENGTH];

        mic_payload[0] = session->cab_mic_unit;
        memcpy(&mic_payload[1], session->cab_mic_bytes, OPENRIG_CAB_MIC_LENGTH);
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_CAB_MIC,
                                 mic_payload, 1 + OPENRIG_CAB_MIC_LENGTH) == 0)
            session->cab_mic_pending = 0;
    }

    if (session->autosave_pending)
    {
        uint8_t autosave_payload[1];

        autosave_payload[0] = session->autosave_value ? 1 : 0;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_AUTOSAVE_SET,
                                 autosave_payload, 1) == 0)
            session->autosave_pending = 0;
    }

    if (session->autosave_requested)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_AUTOSAVE_GET,
                                 NULL, 0) == 0)
            session->autosave_requested = 0;
    }

    // The knob map goes out before the dump request: the pedal's answer must show the new map.
    if (session->knob_map_pending)
    {
        uint8_t knob_payload[1 + OPENRIG_KNOB_MAP_LENGTH];

        knob_payload[0] = 0x7F;      // the live preset
        memcpy(&knob_payload[1], session->knob_map_bytes, OPENRIG_KNOB_MAP_LENGTH);
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_KNOB_SET_MAP,
                                 knob_payload, 1 + OPENRIG_KNOB_MAP_LENGTH) == 0)
            session->knob_map_pending = 0;
    }

    if (session->state_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_FX_GET_STATE,
                                 NULL, 0) == 0)
            session->state_pending = 0;
    }

    if (session->copy_read_pending)
    {
        payload[0] = session->copy_source;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SLOT_GET_STATE,
                                 payload, 1) == 0)
            session->copy_read_pending = 0;
    }

    if (session->copy_write_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SLOT_SET_STATE,
                                 session->copy_payload, session->copy_payload_length) == 0)
        {
            session->copy_write_pending = 0;
            session->copy_active = 0;
            session->presets_requested = 0;     // ask for the names again
            session->copy_advanced_step = 1;     // and the advanced settings of the slot
        }
    }

    if ((session->copy_advanced_step > 0) && (session->copy_advanced_step <= 8))
    {
        // The advanced settings of the copied slot, one command per tick.
        const uint8_t* dump = session->protocol.slot_dump;
        uint8_t payload[40];
        uint8_t command = 0;
        uint8_t length = 0;

        switch (session->copy_advanced_step)
        {
            case 1:     // the 10-band EQ, with the cuts of the preset
                command = OPENRIG_CMD_FX_SET_EQ;
                payload[0] = session->copy_target;
                memcpy(&payload[1], &dump[OPENRIG_STATE_EQ_EXT_OFFSET], 32);
                payload[33] = dump[OPENRIG_STATE_EQ_CUT_OFFSET];
                payload[34] = dump[OPENRIG_STATE_EQ_CUT_OFFSET + 1];
                length = 35;
                break;

            case 2:
            case 3:     // the two 4-Tap units
                command = OPENRIG_CMD_MTAP_SET;
                payload[0] = session->copy_target;
                payload[1] = (uint8_t)(session->copy_advanced_step - 2);
                memcpy(&payload[2], &dump[OPENRIG_STATE_MTAP_OFFSET + 1 +
                                      ((session->copy_advanced_step - 2) * 22)], 22);
                length = 24;
                break;

            case 4:     // the Dynamic EQ
                command = OPENRIG_CMD_DYNEQ_SET;
                payload[0] = session->copy_target;
                memcpy(&payload[1], &dump[OPENRIG_STATE_DYNEQ_OFFSET], 32);
                length = 33;
                break;

            case 5:
            case 6:
            case 7:     // the cuts of the three extra EQ blocks
            {
                const uint8_t index = (uint8_t)(session->copy_advanced_step - 5);
                const uint8_t base = OPENRIG_STATE_EQ_CUT_EXT_OFFSET + (index * 4);

                command = OPENRIG_CMD_EQ_CUT_SET;
                payload[0] = session->copy_target;
                payload[1] = dump[base];
                payload[2] = dump[base + 1];
                payload[3] = dump[base + 2];
                payload[4] = dump[base + 3];
                length = 5;
                break;
            }

            default:    // the NAM calibration
                command = OPENRIG_CMD_NAM_CAL_SET;
                payload[0] = session->copy_target;
                memcpy(&payload[1], &dump[OPENRIG_STATE_NAM_CAL_OFFSET], 9);
                length = 10;
                break;
        }

        if (openrig_session_send(session, now_ms, send, context, command, payload, length) == 0)
            session->copy_advanced_step++;
    }

    if (session->adv_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, session->adv_command,
                                 session->adv_payload, session->adv_length) == 0)
            session->adv_pending = 0;
    }

    if (session->swap_active || session->swap_name_pending)
        openrig_session_swap_tick(session, now_ms, send, context);

    if (session->restore_active)
        openrig_session_restore_tick(session, now_ms, send, context);

    if (session->saved_read_pending == 1)
    {
        payload[0] = session->saved_read_slot;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SLOT_GET_STATE,
                                 payload, 1) == 0)
            session->saved_read_pending = 2;        // pedido; la respuesta lo cierra
    }

    // The MIDI map: one entry per tick, until the pedal has answered with all of them.
    if (session->midi_map_read_active && !session->adv_pending)
    {
        if (session->midi_map_read_index < OPENRIG_MIDI_MAP_MAX)
        {
            const uint8_t payload[2] = { 5, session->midi_map_read_index };

            openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, payload, 2);
            session->midi_map_read_index++;
        }
        else
        {
            session->midi_map_read_active = 0;
        }
    }

    // The MIDI map write: clear, add every entry and save, one message per tick.
    if (session->midi_map_write_active && !session->adv_pending)
    {
        if (session->midi_map_write_index == 0)
        {
            const uint8_t payload = 0;

            openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, &payload, 1);
            session->midi_map_write_index = 1;
        }
        else if (session->midi_map_write_index <= session->midi_map_write_count)
        {
            uint8_t payload[7];

            payload[0] = 1;
            memcpy(&payload[1], session->midi_map_write_entries[session->midi_map_write_index - 1], 6);
            openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, payload, 7);
            session->midi_map_write_index++;
        }
        else
        {
            const uint8_t payload = 3;

            openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, &payload, 1);
            session->midi_map_write_active = 0;
        }
    }

    if (session->tone_pending)
    {
        uint8_t tone_payload[1 + 8];

        tone_payload[0] = 0x7F;      // the live preset
        memcpy(&tone_payload[1], session->tone_bytes, 8);
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_FX_SET_TONE,
                                 tone_payload, 1 + 8) == 0)
            session->tone_pending = 0;
    }

    if (session->clear_pending)
    {
        payload[0] = session->clear_slot;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SLOT_CLEAR,
                                 payload, 1) == 0)
            session->clear_pending = 0;
    }

    if (session->looper_queue_count > 0)
    {
        const uint8_t head = session->looper_queue_head;

        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_LOOPER,
                                 session->looper_queue[head], session->looper_queue_length[head]) == 0)
        {
            session->looper_queue_head = (uint8_t)((head + 1) % OPENRIG_SESSION_LOOPER_QUEUE);
            session->looper_queue_count--;
        }
    }

    if (session->tempo_pending)
    {
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_TEMPO,
                                 session->tempo_payload, session->tempo_length) == 0)
            session->tempo_pending = 0;
    }

    if (session->spectrum_pending ||
        ((session->spectrum_block != OPENRIG_SPECTRUM_OFF) && session->spectrum_sent &&
         ((now_ms - session->spectrum_last_ms) >= OPENRIG_SESSION_SPECTRUM_REFRESH_MS)))
    {
        payload[0] = session->spectrum_block;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SPECTRUM_GET, payload, 1) == 0)
        {
            session->spectrum_pending = 0;
            session->spectrum_sent = 1;
            session->spectrum_last_ms = now_ms;
            if (session->spectrum_block == OPENRIG_SPECTRUM_OFF)
                session->spectrum_sent = 0;
        }
    }

    if (session->tap_pending &&
        (!session->tap_sent || ((now_ms - session->last_tap_ms) >= OPENRIG_SESSION_TAP_INTERVAL_MS)))
    {
        // The pedal ignores taps closer than 0.15 s, so queued taps go out 160 ms apart.
        payload[0] = 1;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_TEMPO, payload, 1) == 0)
        {
            session->tap_pending--;
            session->tap_sent = 1;
            session->last_tap_ms = now_ms;
        }
    }

    if (session->tuner_change_pending)
    {
        payload[0] = OPENRIG_TUNER_PARAMETER_ID;
        payload[1] = session->tuner_on ? 127 : 0;
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SET_PARAM, payload, 2) == 0)
        {
            session->tuner_change_pending = 0;
            session->subscribe_pending = 1;
        }
    }

    if (session->subscribe_pending ||
        (session->tuner_on && ((now_ms - session->last_tx_ms) >= OPENRIG_SESSION_KEEPALIVE_MS)))
    {
        payload[0] = openrig_session_streams(session);
        if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SUBSCRIBE, payload, 1) == 0)
            session->subscribe_pending = 0;
    }

    // The pedal drops an editor that has not pinged for 4 s, and resumes its own auto-save then.
    if ((session->role == OPENRIG_EDITOR_ROLE) && openrig_session_ready(session))
    {
        if (!session->ping_sends || ((now_ms - session->last_ping_ms) >= OPENRIG_SESSION_PING_INTERVAL_MS))
        {
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_PING, NULL, 0) == 0)
            {
                session->ping_sends = 1;
                session->last_ping_ms = now_ms;
                session->ping_count++;
            }
        }
    }

    openrig_session_send_pending_edit(session, now_ms, send, context);
}

void openrig_session_step_preset(OpenRigSession* session, int delta)
{
    uint8_t current;
    uint8_t known = session->protocol.preset_count > 0;

    if (!openrig_session_ready(session) || (delta == 0))
        return;

    current = session->select_pending ? session->select_slot : session->protocol.active_slot;
    if (current >= OPENRIG_PRESET_COUNT)
        current = 0;

    for (uint8_t attempts = 0; attempts < OPENRIG_PRESET_COUNT; attempts++)
    {
        int next = (int)current + ((delta > 0) ? 1 : -1);
        if (next < 0)
            next += OPENRIG_PRESET_COUNT;
        else if (next >= OPENRIG_PRESET_COUNT)
            next -= OPENRIG_PRESET_COUNT;
        current = (uint8_t)next;

        if (!known || ((session->protocol.preset[current].flags & 1U) != 0))
        {
            if (current == session->protocol.active_slot && !session->select_pending)
                return;

            // Controller actions are not echoed, so reflect the selection locally.
            openrig_session_clear_pending_edits(session);
            session->protocol.blocks_known = 0;
            session->protocol.parameters_known = 0;
            session->protocol.active_slot = current;
            session->select_slot = current;
            session->select_pending = 1;
            return;
        }
    }
}

void openrig_session_select_preset(OpenRigSession* session, uint8_t slot)
{
    if (!openrig_session_ready(session) || (slot >= OPENRIG_PRESET_COUNT))
        return;
    if (session->protocol.preset_count > 0 &&
        ((session->protocol.preset[slot].flags & 1U) == 0))
        return;
    if ((slot == session->protocol.active_slot) && !session->select_pending)
        return;

    openrig_session_clear_pending_edits(session);
    session->protocol.blocks_known = 0;
    session->protocol.parameters_known = 0;
    session->protocol.active_slot = slot;
    session->select_slot = slot;
    session->select_pending = 1;
}

void openrig_session_request_blocks(OpenRigSession* session)
{
    if (openrig_session_ready(session) && (session->protocol.features & OPENRIG_FEATURE_BLOCKS))
    {
        session->blocks_get_pending = 1;
        if (session->protocol.features & OPENRIG_FEATURE_CHAIN)
            session->chain_get_pending = 1;
    }
}

void openrig_session_request_parameters(OpenRigSession* session)
{
    if (openrig_session_ready(session))
        session->params_get_pending = 1;
}

void openrig_session_set_parameter(OpenRigSession* session, uint8_t parameter, uint8_t value)
{
    if (!openrig_session_ready(session) || (parameter < OPENRIG_FIRST_PARAMETER_ID) ||
        (parameter > OPENRIG_LAST_PARAMETER_ID) || (value > 127))
        return;

    session->protocol.parameters[parameter] = value;
    session->protocol.parameter_valid[parameter] = 1;
    session->parameter_pending[parameter] = 1;
}

void openrig_session_set_block_enabled(OpenRigSession* session, uint8_t block, uint8_t enabled)
{
    if (!openrig_session_ready(session) || (block >= OPENRIG_BLOCK_COUNT) ||
        !session->protocol.blocks_known)
        return;

    enabled = enabled ? 1 : 0;
    if (enabled)
        session->protocol.block[block].flags |= 1U;
    else
        session->protocol.block[block].flags &= (uint8_t)~1U;
    session->block_enable_value[block] = enabled;
    session->block_enable_pending[block] = 1;
}

void openrig_session_toggle_block_enabled(OpenRigSession* session, uint8_t block)
{
    uint8_t enabled;

    if (!openrig_session_ready(session) || (block >= OPENRIG_BLOCK_COUNT) ||
        !session->protocol.blocks_known)
        return;

    enabled = ((session->protocol.block[block].flags & 1U) == 0);
    openrig_session_set_block_enabled(session, block, enabled);
}

void openrig_session_set_block_parameter(OpenRigSession* session, uint8_t block, uint8_t index,
                                          uint8_t value)
{
    if (!openrig_session_ready(session) || (block >= OPENRIG_BLOCK_COUNT) ||
        (index >= OPENRIG_BLOCK_PARAMETER_COUNT) || (value > 127) ||
        !session->protocol.blocks_known)
        return;

    session->protocol.block[block].parameter[index] = value;
    session->block_parameter_value[block][index] = value;
    session->block_parameter_pending[block][index] = 1;
}

void openrig_session_set_tuner(OpenRigSession* session, uint8_t enabled)
{
    if (!openrig_session_ready(session))
        return;

    enabled = enabled ? 1 : 0;
    if (enabled == session->tuner_on && !session->tuner_change_pending)
        return;

    session->tuner_on = enabled;
    session->tuner_change_pending = 1;
    if (!enabled)
        session->protocol.tuner_active = 0;
}

void openrig_session_set_role(OpenRigSession* session, uint8_t role)
{
    if (session == NULL)
        return;

    session->role = (role == OPENRIG_EDITOR_ROLE) ? OPENRIG_EDITOR_ROLE : OPENRIG_CONTROLLER_ROLE;
}

uint8_t openrig_session_request(OpenRigSession* session, uint8_t command, const uint8_t* payload,
                                size_t length, uint8_t reply_command, uint32_t timeout_ms)
{
    OpenRigRequest* request;

    if ((session == NULL) || !openrig_session_ready(session))
        return 0;
    if (((command & 0x80) != 0) || ((reply_command & 0x80) != 0) ||
        (length > OPENRIG_SESSION_REQUEST_MAX))
        return 0;
    if ((length > 0) && (payload == NULL))
        return 0;
    for (size_t index = 0; index < length; index++)
    {
        if ((payload[index] & 0x80) != 0)
            return 0;
    }

    request = &session->request;
    if (request->state != OPENRIG_REQUEST_IDLE)
        return 0;

    memset(request, 0, sizeof(*request));
    request->command = command;
    request->reply_command = reply_command;
    request->length = length;
    request->timeout_ms = (timeout_ms == 0) ? OPENRIG_SESSION_REQUEST_TIMEOUT_MS : timeout_ms;
    if (length > 0)
        memcpy(request->payload, payload, length);
    request->state = OPENRIG_REQUEST_PENDING;
    return 1;
}

enum OpenRigRequestState openrig_session_request_state(const OpenRigSession* session)
{
    return (session != NULL) ? (enum OpenRigRequestState)session->request.state : OPENRIG_REQUEST_IDLE;
}

const uint8_t* openrig_session_request_reply(const OpenRigSession* session, size_t* length, uint8_t* error_code)
{
    if (length != NULL)
        *length = 0;
    if (error_code != NULL)
        *error_code = 0;
    if (session == NULL)
        return NULL;
    if ((session->request.state == OPENRIG_REQUEST_IDLE) ||
        (session->request.state == OPENRIG_REQUEST_PENDING) ||
        (session->request.state == OPENRIG_REQUEST_SENT))
        return NULL;

    if (length != NULL)
        *length = session->request.reply_length;
    if (error_code != NULL)
        *error_code = session->request.error_code;
    return (session->request.state == OPENRIG_REQUEST_DONE) ? session->request.reply : NULL;
}

void openrig_session_request_clear(OpenRigSession* session)
{
    if (session != NULL)
        session->request.state = OPENRIG_REQUEST_IDLE;
}

void openrig_session_request_chain(OpenRigSession* session)
{
    if (openrig_session_ready(session) && (session->protocol.features & OPENRIG_FEATURE_CHAIN))
        session->chain_get_pending = 1;
}

void openrig_session_set_split(OpenRigSession* session, const uint8_t* split, const uint8_t* lanes)
{
    uint8_t length = 9;

    if (!openrig_session_ready(session) || (split == NULL))
        return;

    memcpy(session->split_payload, split, 9);
    if (lanes != NULL)
    {
        memcpy(&session->split_payload[9], lanes, OPENRIG_BLOCK_COUNT);
        length = (uint8_t)(9 + OPENRIG_BLOCK_COUNT);
    }
    for (uint8_t index = 0; index < length; index++)
    {
        if ((session->split_payload[index] & 0x80) != 0)
            return;
    }
    session->split_length = length;
    session->split_pending = 1;

    // Show the change at once; the pedal does not report the split back to an editor.
    session->protocol.split_enabled = split[0] & 1U;
    session->protocol.split_type = split[1] & 1U;
    session->protocol.split_xover = split[2] & 0x7FU;
    session->protocol.split_level_a = split[3] & 0x7FU;
    session->protocol.split_level_b = split[4] & 0x7FU;
    session->protocol.split_pan_a = split[5] & 0x7FU;
    session->protocol.split_pan_b = split[6] & 0x7FU;
    session->protocol.split_flags = split[7] & 0x7FU;
    session->protocol.split_blend = split[8] & 0x7FU;
    if (lanes != NULL)
        memcpy(session->protocol.chain_lane, lanes, OPENRIG_BLOCK_COUNT);
}

void openrig_session_looper(OpenRigSession* session, uint8_t op, uint8_t a, uint8_t b, uint8_t length)
{
    uint8_t slot;

    if (!openrig_session_ready(session) || (length < 1) || (length > 3) || (op > 127))
        return;
    if (session->looper_queue_count >= OPENRIG_SESSION_LOOPER_QUEUE)
        return;     // a full queue of slider moves; the next press sends its own

    // Presses must not be lost: they wait here and go out in order, one per tick.
    slot = (uint8_t)((session->looper_queue_head + session->looper_queue_count) %
                     OPENRIG_SESSION_LOOPER_QUEUE);
    session->looper_queue[slot][0] = op;
    session->looper_queue[slot][1] = a & 0x7FU;
    session->looper_queue[slot][2] = b & 0x7FU;
    session->looper_queue_length[slot] = length;
    session->looper_queue_count++;
}

void openrig_session_set_bpm(OpenRigSession* session, uint16_t bpm_x10)
{
    if (!openrig_session_ready(session))
        return;

    bpm_x10 &= 0x3FFFU;
    session->tempo_payload[0] = 0;
    session->tempo_payload[1] = (uint8_t)((bpm_x10 >> 7) & 0x7FU);
    session->tempo_payload[2] = (uint8_t)(bpm_x10 & 0x7FU);
    session->tempo_length = 3;
    session->tempo_pending = 1;
}

void openrig_session_tap(OpenRigSession* session)
{
    if (openrig_session_ready(session) && (session->tap_pending < 4))
        session->tap_pending++;
}

void openrig_session_set_block_division(OpenRigSession* session, uint8_t block, uint8_t division)
{
    if (!openrig_session_ready(session) || (block >= OPENRIG_BLOCK_COUNT) || (division > 6))
        return;

    // TEMPO op 2 on the live preset; the pedal answers with its 0x73 dump.
    session->tempo_payload[0] = 2;
    session->tempo_payload[1] = 0x7F;
    session->tempo_payload[2] = block;
    session->tempo_payload[3] = division;
    session->tempo_length = 4;
    session->tempo_pending = 1;
    session->protocol.tempo_div[block] = division;
}

void openrig_session_request_spectrum(OpenRigSession* session, uint8_t block)
{
    if (session == NULL)
        return;
    if ((block != OPENRIG_SPECTRUM_OFF) && (block >= OPENRIG_BLOCK_COUNT))
        return;
    if (block == session->spectrum_block)
        return;

    session->spectrum_block = block;
    session->spectrum_pending = 1;
}

void openrig_session_set_block_type(OpenRigSession* session, uint8_t block, uint8_t type)
{
    if (!openrig_session_ready(session) || (block >= OPENRIG_BLOCK_COUNT) || (type > 127))
        return;
    if (session->type_pending)
        return;         // one at a time: the pedal answers each switch before the next

    session->type_block = block;
    session->type_value = type;
    session->type_sent = 0;
    session->type_pending = 1;
}

void openrig_session_set_preset_name(OpenRigSession* session, uint8_t slot, const char* name)
{
    size_t length;

    if (!openrig_session_ready(session) || (slot >= OPENRIG_PRESET_COUNT) || (name == NULL))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;         // the pedal refuses a rename outside an editor session
    if (session->name_pending)
        return;         // one at a time: the flash write must finish before the next

    length = strnlen(name, OPENRIG_PRESET_NAME_LENGTH - 1);
    for (size_t index = 0; index < length; index++)
    {
        if ((name[index] < 0x20) || (name[index] > 0x7E))
            return;     // the pedal only takes printable ASCII
    }

    session->name_slot = slot;
    session->name_length = (uint8_t)length;
    memcpy(session->name_text, name, length);
    session->name_text[length] = 0;
    session->name_pending = 1;
}

void openrig_session_save_preset(OpenRigSession* session, uint8_t slot)
{
    if (!openrig_session_ready(session) || (slot >= OPENRIG_PRESET_COUNT))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;         // the pedal refuses a save outside an editor session
    if (session->save_pending)
        return;

    session->save_slot = slot;
    session->save_pending = 1;
}

void openrig_session_set_cab_mic(OpenRigSession* session, uint8_t unit, const uint8_t* bytes)
{
    if (!openrig_session_ready(session) || (bytes == NULL) || (unit > 1))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;         // the pedal refuses it outside an editor session

    memcpy(session->cab_mic_bytes, bytes, OPENRIG_CAB_MIC_LENGTH);
    session->cab_mic_unit = unit;
    session->cab_mic_pending = 1;
}

void openrig_session_request_autosave(OpenRigSession* session)
{
    if (!openrig_session_ready(session))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;

    session->autosave_requested = 1;
}

void openrig_session_set_autosave(OpenRigSession* session, uint8_t enabled)
{
    if (!openrig_session_ready(session))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;
    if (session->autosave_pending)
        return;

    session->autosave_value = enabled ? 1 : 0;
    session->autosave_pending = 1;
}

// Builds the payload that writes a stored preset into a slot (SLOT_SET_STATE, 0x35): the target
// slot, the seven scalars, the chain order, the blocks, the lanes, the split and the cab mics.
static uint8_t openrig_session_copy_build(const OpenRigProtocolState* protocol, uint8_t target,
                                          uint8_t* out, size_t out_size)
{
    const uint8_t* dump = protocol->slot_dump;
    const size_t length = protocol->slot_dump_length;
    size_t scalars;
    uint8_t n;
    uint8_t n_eq;

    if (!protocol->slot_dump_valid || (length < 330U) || (out_size < 153U))
        return 0;

    // The scalars sit at the end, after the per-block sections of the dump: the count of the
    // Dynamic EQ blocks, their sections, the count of the multiband ones and their sections.
    n = dump[324];
    if ((325U + ((size_t)n * 33U)) > length)
        return 0;
    n_eq = dump[325U + ((size_t)n * 33U)];
    scalars = 326U + ((size_t)n * 33U) + ((size_t)n_eq * 33U);
    if ((scalars + 7U) > length)
        return 0;

    out[0] = target;
    memcpy(&out[1], &dump[scalars], 7);       // gain, bass, mid, treble, volume, colour, route
    memcpy(&out[8], &dump[4], 14);            // the chain order
    memcpy(&out[22], &dump[18], 14 * 6);      // the blocks
    memcpy(&out[106], &dump[102], 14);        // the lanes
    memcpy(&out[120], &dump[116], 9);         // the split
    memcpy(&out[129], &dump[127], 24);        // the cab mics
    return 153;
}

void openrig_session_copy_slot(OpenRigSession* session, uint8_t source, uint8_t target)
{
    if (!openrig_session_ready(session) || (source >= OPENRIG_PRESET_COUNT) ||
        (target >= OPENRIG_PRESET_COUNT))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;
    if (source == target)
        return;
    if (session->copy_read_pending || session->copy_write_pending)
        return;

    session->copy_source = source;
    session->copy_target = target;
    session->copy_read_pending = 1;
    session->copy_active = 1;
    session->protocol.slot_dump_valid = 0;
}

// La copia ha terminado, o no llegó a empezar.
static uint8_t openrig_session_copy_idle(const OpenRigSession* session)
{
    return (uint8_t)(!session->copy_active && !session->copy_read_pending && !session->copy_write_pending &&
                     ((session->copy_advanced_step == 0) || (session->copy_advanced_step > 8)));
}

static void openrig_session_swap_tick(OpenRigSession* session, uint32_t now_ms, OpenRigSendFn send,
                                      void* context)
{
    uint8_t payload[1];

    if (!session->swap_active)
    {
        // Los nombres, uno a uno: el pedal escribe en la flash y no admite dos a la vez.
        if (session->swap_name_pending && !session->name_pending)
        {
            const uint8_t index = (uint8_t)(2 - session->swap_name_pending);

            openrig_session_set_preset_name(session, session->swap_name_slot[index],
                                            session->swap_name_text[index]);
            session->swap_name_pending--;
        }
        return;
    }

    if (session->swap_started_ms == 0)
        session->swap_started_ms = now_ms;
    if ((now_ms - session->swap_started_ms) > 10000U)     // el pedal no respondió: se queda como estaba
    {
        session->swap_active = 0;
        return;
    }

    switch (session->swap_step)
    {
        case 1:     // el volcado del segundo slot, que se guarda
            if (!session->swap_wait)
            {
                session->protocol.slot_dump_valid = 0;
                payload[0] = session->swap_b;
                if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SLOT_GET_STATE,
                                         payload, 1) == 0)
                    session->swap_wait = 1;
            }
            else if (session->protocol.slot_dump_valid &&
                     (session->protocol.slot_dump_slot == session->swap_b))
            {
                memcpy(session->swap_dump, session->protocol.slot_dump, session->protocol.slot_dump_length);
                session->swap_dump_length = session->protocol.slot_dump_length;
                session->swap_step = 2;
                session->swap_wait = 0;
                openrig_session_copy_slot(session, session->swap_a, session->swap_b);    // el primero, en el segundo
                session->swap_wait = session->copy_active;      // 1 si la copia empezó
                if (!session->swap_wait)
                    session->swap_active = 0;
            }
            break;

        case 2:     // esperando a que el primero esté en el segundo
            if (session->swap_wait && openrig_session_copy_idle(session))
            {
                // El volcado guardado, ahora en el primero.
                memcpy(session->protocol.slot_dump, session->swap_dump, session->swap_dump_length);
                session->protocol.slot_dump_length = session->swap_dump_length;
                session->protocol.slot_dump_valid = 1;
                session->copy_target = session->swap_a;
                session->copy_payload_length = openrig_session_copy_build(&session->protocol, session->swap_a,
                                                                          session->copy_payload,
                                                                          sizeof(session->copy_payload));
                if (session->copy_payload_length == 0)
                {
                    session->swap_active = 0;      // el volcado guardado no vale: el primero se queda a medias
                    return;
                }
                session->copy_active = 1;
                session->copy_write_pending = 1;
                session->copy_advanced_step = 1;
                session->swap_step = 3;
            }
            break;

        default:    // esperando a que el segundo esté en el primero
            if (openrig_session_copy_idle(session))
            {
                session->swap_active = 0;
                session->presets_requested = 0;     // los nombres, de nuevo
            }
            break;
    }
}

void openrig_session_swap_slots(OpenRigSession* session, uint8_t first, uint8_t second)
{
    if (!openrig_session_ready(session) || (session->role != OPENRIG_EDITOR_ROLE))
        return;
    if ((first >= OPENRIG_PRESET_COUNT) || (second >= OPENRIG_PRESET_COUNT) || (first == second))
        return;
    if (session->swap_active || !openrig_session_copy_idle(session) || session->name_pending)
        return;

    session->swap_a = first;
    session->swap_b = second;
    session->swap_step = 1;
    session->swap_wait = 0;
    session->swap_started_ms = 0;
    session->swap_active = 1;
    session->swap_name_pending = 0;
    if (session->protocol.presets_known)
    {
        // El nombre de cada uno pasa al otro. Sin los nombres leídos, no se tocan.
        for (uint8_t index = 0; index < 2; index++)
        {
            const uint8_t from = (index == 0) ? first : second;

            session->swap_name_slot[index] = (index == 0) ? second : first;
            strncpy(session->swap_name_text[index], session->protocol.preset[from].name,
                    OPENRIG_PRESET_NAME_LENGTH - 1);
            session->swap_name_text[index][OPENRIG_PRESET_NAME_LENGTH - 1] = '\0';
        }
        session->swap_name_pending = 2;
    }
}

// Los siete escalares del preset, en el orden del volcado: ganancia, graves, medios, agudos, volumen,
// color y ruta (fw/param_sysex.h).
static const uint8_t openrig_session_scalar_id[7] = { 14, 15, 16, 17, 18, 21, 20 };
// El bloque del EQ del preset (FX_EQ): el eq_ext del volcado es suyo.
#define OPENRIG_SESSION_EQ_BLOCK 5

// El tipo de un bloque, como lo entiende el pedal al cambiárselo: un efecto es (categoría << 3) |
// modelo; un amplificador o una cabina son el modelo.
static uint8_t openrig_session_block_type(const OpenRigBlock* block)
{
    return (uint8_t)((block->category < 16U) ? (((block->category & 0x0FU) << 3) | (block->model & 7U)) :
                                               (block->model & 0x7FU));
}

void openrig_session_capture(const OpenRigSession* session, OpenRigSnapshot* out)
{
    const OpenRigProtocolState* state;

    if ((session == NULL) || (out == NULL))
        return;
    state = &session->protocol;
    memset(out, 0, sizeof(*out));
    for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
    {
        out->blocks[block][0] = (uint8_t)(state->block[block].flags & 1U);
        out->blocks[block][1] = openrig_session_block_type(&state->block[block]);
        memcpy(&out->blocks[block][2], state->block[block].parameter, OPENRIG_BLOCK_PARAMETER_COUNT);
        out->chain_order[block] = state->chain_order[block];
        out->chain_lane[block] = state->chain_lane[block];
        out->tempo_div[block] = state->tempo_div[block];
        memcpy(out->block_dyneq[block], state->block_dyneq[block], OPENRIG_BLOCK_SETTING_LENGTH);
        out->block_dyneq_valid[block] = state->block_dyneq_valid[block];
        memcpy(out->block_eq[block], state->block_eq[block], OPENRIG_BLOCK_SETTING_LENGTH);
        out->block_eq_valid[block] = state->block_eq_valid[block];
    }
    out->split[0] = state->split_enabled;
    out->split[1] = state->split_type;
    out->split[2] = state->split_xover;
    out->split[3] = state->split_level_a;
    out->split[4] = state->split_level_b;
    out->split[5] = state->split_pan_a;
    out->split[6] = state->split_pan_b;
    out->split[7] = state->split_flags;
    out->split[8] = state->split_blend;
    memcpy(out->cab_mic, state->cab_mic, sizeof(out->cab_mic));
    memcpy(out->eq_ext, state->eq_ext, sizeof(out->eq_ext));
    memcpy(out->eq_cut, state->eq_cut, sizeof(out->eq_cut));
    memcpy(out->mtap, state->mtap, sizeof(out->mtap));
    memcpy(out->dyneq, state->dyneq, sizeof(out->dyneq));
    memcpy(out->nam_cal, state->nam_cal, sizeof(out->nam_cal));
    memcpy(out->fx_tone, state->fx_tone, sizeof(out->fx_tone));
    for (uint8_t index = 0; index < 7; index++)
    {
        const uint8_t id = openrig_session_scalar_id[index];

        out->scalars[index] = state->parameter_valid[id] ? state->parameters[id] : 0;
    }
}

// La misma foto, sacada de un volcado 0x63 (el preset guardado de un slot): el mismo reparto que el
// 0x73 y, al final, los siete escalares.
static uint8_t openrig_session_snapshot_from_dump(const uint8_t* dump, size_t length,
                                                  OpenRigSnapshot* out)
{
    size_t at = OPENRIG_STATE_FIXED_LENGTH;
    uint8_t count;

    if ((dump == NULL) || (out == NULL) || (length < OPENRIG_STATE_FIXED_LENGTH))
        return 0;
    memset(out, 0, sizeof(*out));
    count = dump[3];
    if ((count > OPENRIG_BLOCK_COUNT) || ((4U + ((size_t)count * 7U)) > length))
        return 0;
    for (uint8_t block = 0; block < count; block++)
    {
        const uint8_t* record = &dump[4 + count + ((size_t)block * 6U)];

        out->blocks[block][0] = (uint8_t)(record[0] & 1U);
        out->blocks[block][1] = (uint8_t)(record[1] & 0x7FU);
        memcpy(&out->blocks[block][2], &record[2], OPENRIG_BLOCK_PARAMETER_COUNT);
        out->chain_order[block] = dump[4 + block];
    }
    memcpy(out->chain_lane, &dump[102], OPENRIG_BLOCK_COUNT);
    memcpy(out->split, &dump[116], 9);
    memcpy(out->cab_mic[0], &dump[OPENRIG_STATE_CAB_MIC_OFFSET], OPENRIG_CAB_MIC_LENGTH);
    memcpy(out->cab_mic[1], &dump[OPENRIG_STATE_CAB_MIC_OFFSET + OPENRIG_CAB_MIC_LENGTH],
           OPENRIG_CAB_MIC_LENGTH);
    memcpy(out->eq_ext, &dump[OPENRIG_STATE_EQ_EXT_OFFSET], 32);
    out->eq_cut[0] = dump[OPENRIG_STATE_EQ_CUT_OFFSET];
    out->eq_cut[1] = dump[OPENRIG_STATE_EQ_CUT_OFFSET + 1];
    memcpy(&out->eq_cut[2], &dump[OPENRIG_STATE_EQ_CUT_EXT_OFFSET], 12);
    memcpy(out->mtap, &dump[OPENRIG_STATE_MTAP_OFFSET], 45);
    memcpy(out->dyneq, &dump[OPENRIG_STATE_DYNEQ_OFFSET], 32);
    memcpy(out->nam_cal, &dump[OPENRIG_STATE_NAM_CAL_OFFSET], 9);
    memcpy(out->fx_tone, &dump[OPENRIG_STATE_FX_TONE_OFFSET], 5);
    memcpy(&out->fx_tone[5], &dump[OPENRIG_STATE_FX_TONE_EXT_OFFSET], 3);
    memcpy(out->tempo_div, &dump[OPENRIG_STATE_DIVISION_OFFSET], OPENRIG_BLOCK_COUNT);
    for (uint8_t section = 0; section < 2; section++)
    {
        uint8_t (*target)[OPENRIG_BLOCK_SETTING_LENGTH] =
            (section == 0) ? out->block_dyneq : out->block_eq;
        uint8_t* valid = (section == 0) ? out->block_dyneq_valid : out->block_eq_valid;

        if ((at + 1U) > length)
            return 0;
        count = dump[at++];
        if (count > OPENRIG_BLOCK_COUNT)
            return 0;
        for (uint8_t index = 0; index < count; index++)
        {
            uint8_t block;

            if ((at + 1U + OPENRIG_BLOCK_SETTING_LENGTH) > length)
                return 0;
            block = dump[at++];
            if (block < OPENRIG_BLOCK_COUNT)
            {
                memcpy(target[block], &dump[at], OPENRIG_BLOCK_SETTING_LENGTH);
                valid[block] = 1;
            }
            at += OPENRIG_BLOCK_SETTING_LENGTH;
        }
    }
    if ((at + 7U) > length)
        return 0;
    memcpy(out->scalars, &dump[at], 7);
    return 1;
}

void openrig_session_read_saved(OpenRigSession* session, uint8_t slot)
{
    if ((session == NULL) || (slot >= OPENRIG_PRESET_COUNT))
        return;
    if (!openrig_session_ready(session) || (session->role != OPENRIG_EDITOR_ROLE))
        return;
    if (session->copy_active || session->copy_read_pending || session->copy_write_pending ||
        session->swap_active || session->restore_active)
        return;
    session->saved_read_pending = 1;
    session->saved_read_slot = slot;
}

uint8_t openrig_session_saved(const OpenRigSession* session, uint8_t slot, OpenRigSnapshot* out)
{
    if ((session == NULL) || (out == NULL) || !session->saved_valid || (session->saved_slot != slot))
        return 0;
    *out = session->saved;
    return 1;
}

uint8_t openrig_session_restore(OpenRigSession* session, const OpenRigSnapshot* snapshot)
{
    if ((session == NULL) || (snapshot == NULL))
        return 0;
    if (!openrig_session_ready(session) || (session->role != OPENRIG_EDITOR_ROLE))
        return 0;
    if (session->restore_active || session->swap_active || session->copy_active ||
        session->copy_read_pending || session->copy_write_pending)
        return 0;

    // Los siete escalares se mandan ya: el pedal los admite en cola.
    for (uint8_t index = 0; index < 7; index++)
        openrig_session_set_parameter(session, openrig_session_scalar_id[index], snapshot->scalars[index]);

    session->restore = *snapshot;
    session->restore_active = 1;
    session->restore_step = 0;
    session->restore_block = 0;
    session->restore_tries = 0;
    return 1;
}

uint8_t openrig_session_restoring(const OpenRigSession* session)
{
    return (session != NULL) ? session->restore_active : 0;
}

// La reescritura del estado, paso a paso: los tipos de bloque uno a uno (el pedal contesta a cada
// cambio), luego los on/off y los parámetros, y después los comandos de ajustes, uno por tic.
static void openrig_session_restore_tick(OpenRigSession* session, uint32_t now_ms, OpenRigSendFn send,
                                         void* context)
{
    uint8_t payload[40];

    if (!session->restore_active)
        return;

    while (session->restore_step == 0)
    {
        if (session->restore_block >= OPENRIG_BLOCK_COUNT)
        {
            session->restore_step = 1;
            break;
        }
        if (session->restore.blocks[session->restore_block][1] ==
            openrig_session_block_type(&session->protocol.block[session->restore_block]))
        {
            session->restore_block++;
            session->restore_tries = 0;
            continue;
        }
        if (session->type_pending)
            return;                 // el pedal todavía no ha contestado
        if (session->restore_tries >= 2U)
        {
            session->restore_block++;       // el pedal no lo admite: se deja como está
            session->restore_tries = 0;
            continue;
        }
        openrig_session_set_block_type(session, session->restore_block,
                                       session->restore.blocks[session->restore_block][1]);
        session->restore_tries++;
        return;
    }

    if (session->restore_step == 1)
    {
        for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
        {
            openrig_session_set_block_enabled(session, block, session->restore.blocks[block][0]);
            for (uint8_t index = 0; index < OPENRIG_BLOCK_PARAMETER_COUNT; index++)
                openrig_session_set_block_parameter(session, block, index,
                                                    session->restore.blocks[block][2 + index]);
        }
        session->restore_step = 2;
        session->restore_block = 0;
    }

    if (session->adv_pending)
        return;
    switch (session->restore_step)
    {
        case 2:     // el orden de la cadena
            memcpy(payload, session->restore.chain_order, OPENRIG_BLOCK_COUNT);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SET_ORDER, payload,
                                     OPENRIG_BLOCK_COUNT) == 0)
                session->restore_step = 3;
            break;

        case 3:     // el split, con el carril de cada bloque
            memcpy(payload, session->restore.split, 9);
            memcpy(&payload[9], session->restore.chain_lane, OPENRIG_BLOCK_COUNT);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_SPLIT, payload,
                                     9 + OPENRIG_BLOCK_COUNT) == 0)
                session->restore_step = 4;
            break;

        case 4:     // los micros de las dos cabinas
        case 5:
            payload[0] = (uint8_t)(session->restore_step - 4);
            memcpy(&payload[1], session->restore.cab_mic[session->restore_step - 4],
                   OPENRIG_CAB_MIC_LENGTH);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_CAB_MIC, payload,
                                     1 + OPENRIG_CAB_MIC_LENGTH) == 0)
                session->restore_step++;
            break;

        case 6:     // el EQ del preset, con sus cortes
            payload[0] = 0x7F;
            memcpy(&payload[1], session->restore.eq_ext, 32);
            payload[33] = session->restore.eq_cut[0];
            payload[34] = session->restore.eq_cut[1];
            payload[35] = OPENRIG_SESSION_EQ_BLOCK;
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_FX_SET_EQ, payload,
                                     36) == 0)
                session->restore_step = 7;
            break;

        case 7:     // las dos unidades del 4-Tap
        case 8:
            payload[0] = 0x7F;
            payload[1] = (uint8_t)(session->restore_step - 7);
            memcpy(&payload[2], &session->restore.mtap[1 + ((session->restore_step - 7) * 22)], 22);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_MTAP_SET, payload,
                                     24) == 0)
                session->restore_step++;
            break;

        case 9:     // la Dynamic EQ del preset
            payload[0] = 0x7F;
            memcpy(&payload[1], session->restore.dyneq, 32);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_DYNEQ_SET, payload,
                                     33) == 0)
            {
                session->restore_step = 10;
                session->restore_block = 0;
            }
            break;

        case 10:    // la Dynamic EQ propia de cada bloque que la tenga
        case 11:    // y el EQ multibanda de cada bloque que lo tenga
        {
            const uint8_t dyneq = (session->restore_step == 10);
            const uint8_t* valid = dyneq ? session->restore.block_dyneq_valid :
                                          session->restore.block_eq_valid;

            while ((session->restore_block < OPENRIG_BLOCK_COUNT) && !valid[session->restore_block])
                session->restore_block++;
            if (session->restore_block >= OPENRIG_BLOCK_COUNT)
            {
                session->restore_step++;
                session->restore_block = 0;
                break;
            }
            payload[0] = 0x7F;
            if (dyneq)
            {
                memcpy(&payload[1], session->restore.block_dyneq[session->restore_block], 32);
                payload[33] = session->restore_block;
                if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_DYNEQ_SET,
                                         payload, 34) == 0)
                    session->restore_block++;
            }
            else
            {
                uint8_t lo = session->restore.eq_cut[0];
                uint8_t hi = session->restore.eq_cut[1];

                for (uint8_t index = 0; index < 3; index++)
                {
                    const uint8_t* cut = &session->restore.eq_cut[2 + (index * 4)];

                    if (cut[0] == session->restore_block)
                    {
                        lo = cut[1];
                        hi = cut[2];
                    }
                }
                memcpy(&payload[1], session->restore.block_eq[session->restore_block], 32);
                payload[33] = lo;
                payload[34] = hi;
                payload[35] = session->restore_block;
                if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_FX_SET_EQ,
                                         payload, 36) == 0)
                    session->restore_block++;
            }
            break;
        }

        case 12:
        case 13:
        case 14:    // los cortes de los tres EQ extra
        {
            const uint8_t* cut = &session->restore.eq_cut[2 + ((session->restore_step - 12) * 4)];

            payload[0] = 0x7F;
            memcpy(&payload[1], cut, 4);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_EQ_CUT_SET, payload,
                                     5) == 0)
                session->restore_step++;
            break;
        }

        case 15:    // la calibración NAM
            payload[0] = 0x7F;
            memcpy(&payload[1], session->restore.nam_cal, 9);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_NAM_CAL_SET, payload,
                                     10) == 0)
                session->restore_step = 16;
            break;

        case 16:    // el tono del delay y la reverb
            payload[0] = 0x7F;
            memcpy(&payload[1], session->restore.fx_tone, 8);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_FX_SET_TONE, payload,
                                     9) == 0)
                session->restore_step = 17;
            break;

        case 17:    // la división de tempo de cada bloque
            payload[0] = 3;
            payload[1] = 0x7F;
            memcpy(&payload[2], session->restore.tempo_div, OPENRIG_BLOCK_COUNT);
            if (openrig_session_send(session, now_ms, send, context, OPENRIG_CMD_TEMPO, payload,
                                     2 + OPENRIG_BLOCK_COUNT) == 0)
                session->restore_step = 18;
            break;

        default:    // hecho: se pide el estado, para que la pantalla lo refleje
            session->restore_active = 0;
            session->state_pending = 1;
            break;
    }
}

void openrig_session_send_advanced(OpenRigSession* session, uint8_t command, const uint8_t* payload,
                                   size_t length)
{
    if (!openrig_session_ready(session) || (payload == NULL))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;
    if ((length == 0) || (length > sizeof(session->adv_payload)))
        return;
    if (session->adv_pending)
        return;

    memcpy(session->adv_payload, payload, length);
    session->adv_command = command;
    session->adv_length = (uint8_t)length;
    session->adv_pending = 1;
}

void openrig_session_midi_map_clear(OpenRigSession* session)
{
    const uint8_t payload = 0;

    openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, &payload, 1);
}

void openrig_session_midi_map_add(OpenRigSession* session, uint8_t type, uint8_t channel, uint8_t number,
                                  uint8_t action, uint8_t arg0, uint8_t arg1)
{
    uint8_t payload[7];

    payload[0] = 1;
    payload[1] = type & 0x7Fu;
    payload[2] = channel & 0x7Fu;
    payload[3] = number & 0x7Fu;
    payload[4] = action & 0x7Fu;
    payload[5] = arg0 & 0x7Fu;
    payload[6] = arg1 & 0x7Fu;
    openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, payload, sizeof(payload));
}

void openrig_session_midi_map_save(OpenRigSession* session)
{
    const uint8_t payload = 3;

    openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, &payload, 1);
}

void openrig_session_midi_map_read(OpenRigSession* session)
{
    const uint8_t payload = 2;

    session->protocol.midi_map_entries_read = 0;
    session->protocol.midi_map_count_known = 0;
    session->midi_map_read_index = 0;
    session->midi_map_read_active = 1;
    openrig_session_send_advanced(session, OPENRIG_CMD_MIDI_MAP, &payload, 1);
}

void openrig_session_midi_map_write(OpenRigSession* session, const uint8_t* entries, uint8_t count)
{
    if ((entries == NULL) || (count > OPENRIG_MIDI_MAP_MAX))
        return;
    memcpy(session->midi_map_write_entries, entries, (size_t)count * 6U);
    session->midi_map_write_count = count;
    session->midi_map_write_index = 0;
    session->midi_map_write_active = 1;
}

void openrig_session_set_tone(OpenRigSession* session, const uint8_t* tone)
{
    if (!openrig_session_ready(session) || (tone == NULL))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;
    if (session->tone_pending)
        return;

    memcpy(session->tone_bytes, tone, 8);
    session->tone_pending = 1;
    session->protocol.fx_tone[0] = tone[0];
    session->protocol.fx_tone[1] = tone[1];
    session->protocol.fx_tone[2] = tone[2];
    session->protocol.fx_tone[3] = tone[3];
    session->protocol.fx_tone[4] = tone[4];
    session->protocol.fx_tone[5] = tone[5];
    session->protocol.fx_tone[6] = tone[6];
    session->protocol.fx_tone[7] = tone[7];
}

void openrig_session_clear_slot(OpenRigSession* session, uint8_t slot)
{
    if (!openrig_session_ready(session) || (slot >= OPENRIG_PRESET_COUNT))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;
    if (session->clear_pending)
        return;

    session->clear_slot = slot;
    session->clear_pending = 1;
}

void openrig_session_set_knob_map(OpenRigSession* session, const uint8_t* map)
{
    if (!openrig_session_ready(session) || (map == NULL))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;

    memcpy(session->knob_map_bytes, map, OPENRIG_KNOB_MAP_LENGTH);
    session->knob_map_pending = 1;
}

void openrig_session_request_fx_state(OpenRigSession* session)
{
    if (!openrig_session_ready(session))
        return;
    if (session->role != OPENRIG_EDITOR_ROLE)
        return;         // only an editor gets the private dump

    session->state_pending = 1;
}

void openrig_session_move_block(OpenRigSession* session, uint8_t block, int delta)
{
    int position = -1;
    int other = -1;
    uint8_t lane;

    if (!openrig_session_ready(session) || (block >= OPENRIG_BLOCK_COUNT) || (delta == 0))
        return;
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        if (session->protocol.chain_order[index] == block)
        {
            position = index;
            break;
        }
    }
    if (position < 0)
        return;

    // The order only matters within a lane: look for the nearest neighbour that shares it.
    lane = session->protocol.chain_known ? (session->protocol.chain_lane[block] & 3U) : 0xFFU;
    for (int step = 0; step < OPENRIG_BLOCK_COUNT; step++)
    {
        const int candidate = position + ((delta > 0) ? (step + 1) : -(step + 1));

        if ((candidate < 0) || (candidate >= OPENRIG_BLOCK_COUNT))
            break;
        if ((lane == 0xFFU) ||
            ((session->protocol.chain_lane[session->protocol.chain_order[candidate]] & 3U) == lane))
        {
            other = candidate;
            break;
        }
    }
    if (other < 0)
        return;

    session->protocol.chain_order[position] = session->protocol.chain_order[other];
    session->protocol.chain_order[other] = block;
    session->order_pending = 1;
}
