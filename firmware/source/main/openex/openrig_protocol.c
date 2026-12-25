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

#include "openrig_protocol.h"

#include <string.h>

static uint8_t cin_payload_length(uint8_t cin)
{
    static const uint8_t length[16] =
    {
        0, 0, 2, 3, 3, 1, 2, 3,
        3, 3, 3, 3, 2, 2, 3, 1
    };

    return length[cin & 0x0F];
}

void openrig_protocol_state_init(OpenRigProtocolState* state)
{
    if (state != NULL)
    {
        memset(state, 0, sizeof(*state));
        for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
            state->chain_order[index] = index;
    }
}

void openrig_reassembler_init(OpenRigSysexReassembler* reassembler)
{
    if (reassembler != NULL)
    {
        memset(reassembler, 0, sizeof(*reassembler));
    }
}

uint32_t openrig_reassembler_feed(OpenRigSysexReassembler* reassembler, const uint8_t* usb_data,
                                   size_t usb_length, OpenRigSysexCallback callback, void* context)
{
    uint32_t messages = 0;

    if ((reassembler == NULL) || (usb_data == NULL) || (callback == NULL))
        return 0;

    for (size_t offset = 0; (offset + 4) <= usb_length; offset += 4)
    {
        uint8_t cin = usb_data[offset] & 0x0F;
        uint8_t count = cin_payload_length(cin);

        if ((cin < 0x04) || (cin > 0x07))
            continue;

        for (uint8_t index = 0; index < count; index++)
        {
            uint8_t byte = usb_data[offset + 1 + index];

            if (byte == 0xF0)
            {
                reassembler->length = 1;
                reassembler->buffer[0] = byte;
                reassembler->receiving = 1;
                continue;
            }

            if (!reassembler->receiving)
                continue;

            if (reassembler->length >= OPENRIG_MAX_SYSEX_LENGTH)
            {
                reassembler->overflow_count++;
                reassembler->receiving = 0;
                reassembler->length = 0;
                continue;
            }

            reassembler->buffer[reassembler->length++] = byte;

            if (byte == 0xF7)
            {
                callback(reassembler->buffer, reassembler->length, context);
                messages++;
                reassembler->receiving = 0;
                reassembler->length = 0;
            }
        }
    }

    return messages;
}

static int check_openrig_frame(const uint8_t* message, size_t length)
{
    return (length >= 7) &&
           (message[0] == 0xF0) &&
           (message[1] == OPENRIG_MANUFACTURER_NONCOMMERCIAL) &&
           (message[2] == OPENRIG_MANUFACTURER_ID_1) &&
           (message[3] == OPENRIG_MANUFACTURER_ID_2) &&
           (message[length - 1] == 0xF7);
}

// A block without category bits in its model keeps the effect it was born with.
static uint8_t openrig_protocol_default_category(uint8_t id)
{
    switch (id)
    {
        case 0: return 1;      // Gate
        case 1: return 2;      // Compressor
        case 2: return 3;      // Drive
        case 5: return 4;      // EQ
        case 6: return 6;      // Mod 1
        case 7: return 9;      // Delay
        case 8: return 10;     // Reverb
        case 9: return 8;      // Pitch
        case 10: return 5;     // Filter
        case 11: return 7;     // Mod 2
        default: return 0;
    }
}

// The dump packs the model of a block: the effects carry (category << 3) | model, the amps and
// the cabs their own model number. A model byte with no category keeps the block's own effect.
static void openrig_protocol_model(uint8_t id, uint8_t packed, uint8_t* category, uint8_t* model)
{
    if ((id == 3) || (id == 4))
    {
        *category = 32;
        *model = (uint8_t)(packed & 0x7FU);
        return;
    }
    if ((id == 12) || (id == 13))
    {
        *category = 33;
        *model = (uint8_t)(packed & 0x7FU);
        return;
    }
    *category = (uint8_t)((packed >> 3) & 0x0FU);
    if (*category == 0)
        *category = openrig_protocol_default_category(id);
    *model = (uint8_t)(packed & 0x07U);
}

enum OpenRigParseResult openrig_protocol_parse(OpenRigProtocolState* state, const uint8_t* message,
                                               size_t length)
{
    uint8_t command;
    const uint8_t* payload;
    size_t payload_length;

    if ((state == NULL) || (message == NULL))
        return OPENRIG_PARSE_INVALID;

    if (!check_openrig_frame(message, length))
        return OPENRIG_PARSE_IGNORED;

    command = message[4];
    payload = &message[5];
    payload_length = length - 6;

    state->sysex_count++;

    switch (command)
    {
        case OPENRIG_CMD_HELLO_REPLY:
        {
            if (payload_length < 12)
                goto truncated;

            state->protocol_major = payload[0];
            state->protocol_minor = payload[1];
            state->role = payload[2];
            state->firmware_major = payload[3];
            state->firmware_minor = payload[4];
            state->firmware_patch = payload[5];
            state->slots = payload[6];
            state->active_slot = payload[7];
            state->block_count = payload[8];
            state->features = (uint16_t)payload[9] | ((uint16_t)payload[10] << 7);
            state->installed = payload[11];
            state->hello_received = 1;
            state->compatible = (state->protocol_major == OPENRIG_PROTOCOL_MAJOR) ? 1 : 0;
        } break;

        case OPENRIG_CMD_PING_REPLY:
        {
            // El largo cambia entre firmware (44 bytes en 1.3.83, 45 en 1.4.x): se lee por
            // longitud, cada campo solo si el mensaje llega hasta él.
            if (payload_length < 5)
                goto truncated;

            state->ping_known = 1;
            state->ping_count++;
            state->cpu_pct = (uint8_t)(payload[4] & 0x7FU);
            state->temp_c = 127;                      // hasta que conste que este firmware la manda
            state->active_slot_hi = 0;
            if (payload_length >= 18)
                state->booted_from_flash = (uint8_t)(payload[17] & 0x01U);
            if (payload_length >= 19)
                state->board_id = (uint8_t)(payload[18] & 0x7FU);
            if (payload_length >= 37U)
                memcpy(state->chip_uid, &payload[21], sizeof(state->chip_uid));
            if (payload_length >= 38U)
                state->temp_c = (uint8_t)(payload[37] & 0x7FU);
            if (payload_length >= 39U)
                state->active_slot_hi = (uint8_t)(payload[38] & 0x7FU);
        } break;

        case OPENRIG_CMD_PRESET:
        {
            if (payload_length < 1)
                goto truncated;
            if (payload[0] >= OPENRIG_PRESET_COUNT)
                goto invalid;
            state->active_slot = payload[0];
            state->blocks_known = 0;
            state->chain_known = 0;
            state->state_known = 0;
            state->parameters_known = 0;
        } break;

        case OPENRIG_CMD_PRESETS:
        {
            size_t offset;
            uint8_t count;

            if (payload_length < 2)
                goto truncated;
            if (payload[0] >= OPENRIG_PRESET_COUNT)
                goto invalid;

            state->active_slot = payload[0];
            count = payload[1];
            offset = 2;
            if (count > OPENRIG_PRESET_COUNT)
                count = OPENRIG_PRESET_COUNT;

            for (uint8_t index = 0; index < count; index++)
            {
                uint8_t name_length;
                uint8_t stored_name_length;

                if ((offset + 2) > payload_length)
                    goto truncated;

                state->preset[index].flags = payload[offset++];
                name_length = payload[offset++];
                if ((offset + name_length) > payload_length)
                    goto truncated;
                stored_name_length = name_length;
                if (stored_name_length > (OPENRIG_PRESET_NAME_LENGTH - 1))
                    stored_name_length = OPENRIG_PRESET_NAME_LENGTH - 1;

                memset(state->preset[index].name, 0, sizeof(state->preset[index].name));
                if (stored_name_length > 0)
                    memcpy(state->preset[index].name, &payload[offset], stored_name_length);
                offset += name_length;
            }
            state->preset_count = count;
            state->presets_known = 1;
        } break;

        case OPENRIG_CMD_PARAM:
        {
            if (payload_length < 2)
                goto truncated;
            if ((payload[0] >= OPENRIG_PARAMETER_COUNT) || (payload[1] > 127))
                goto invalid;
            state->parameters[payload[0]] = payload[1];
            state->parameter_valid[payload[0]] = 1;
        } break;

        case OPENRIG_CMD_PARAMS:
        {
            uint8_t first;
            uint8_t count;

            if (payload_length < 2)
                goto truncated;
            first = payload[0];
            count = payload[1];
            if ((first > 127) || (count == 0) || (count > 127) || ((first + count) > 128))
                goto invalid;
            if (((size_t)count + 2U) > payload_length)
                goto truncated;

            for (uint8_t index = 0; index < count; index++)
            {
                if (payload[index + 2] > 127)
                    goto invalid;
            }

            // New firmware appends parameters to the snapshot. Keep the supported range.
            for (uint8_t index = 0; index < count && (first + index) < OPENRIG_PARAMETER_COUNT; index++)
            {
                state->parameters[first + index] = payload[index + 2];
                state->parameter_valid[first + index] = 1;
            }
            if (first < OPENRIG_PARAMETER_COUNT)
                state->parameters_known = 1;
        } break;

        case OPENRIG_CMD_BLOCK:
        case OPENRIG_CMD_BLOCKS:
        {
            size_t offset = 0;
            uint8_t count = 1;
            uint8_t order[OPENRIG_BLOCK_COUNT] = { 0 };

            if (command == OPENRIG_CMD_BLOCKS)
            {
                if (payload_length < 2)
                    goto truncated;
                if (payload[0] >= OPENRIG_PRESET_COUNT)
                    goto invalid;
                state->active_slot = payload[0];
                count = payload[1];
                offset = 2;
                if (count > OPENRIG_BLOCK_COUNT)
                    count = OPENRIG_BLOCK_COUNT;
            }

            for (uint8_t index = 0; index < count; index++)
            {
                const uint8_t* record;
                uint8_t block_id;

                if ((offset + 8) > payload_length)
                    goto truncated;
                record = &payload[offset];
                block_id = record[0];
                if (block_id >= OPENRIG_BLOCK_COUNT)
                    goto invalid;

                state->block[block_id].id = block_id;
                state->block[block_id].flags = record[1];
                state->block[block_id].category = record[2];
                state->block[block_id].model = record[3];
                memcpy(state->block[block_id].parameter, &record[4], 4);
                if (command == OPENRIG_CMD_BLOCKS)
                    order[index] = block_id;
                offset += 8;
            }
            if (command == OPENRIG_CMD_BLOCKS)
            {
                // BLOCKS lists records in signal-chain order; keep it only when it is a full,
                // duplicate-free permutation of the block ids.
                uint16_t seen = 0;
                for (uint8_t index = 0; index < count; index++)
                    seen |= (uint16_t)(1U << order[index]);
                if ((count == OPENRIG_BLOCK_COUNT) && (seen == ((1U << OPENRIG_BLOCK_COUNT) - 1U)))
                    memcpy(state->chain_order, order, sizeof(state->chain_order));
                state->blocks_known = 1;
            }
        } break;

        case OPENRIG_CMD_TUNER:
        {
            if (payload_length < 4)
                goto truncated;
            state->tuner_active = payload[0] != 0;
            state->tuner_note = payload[1];
            state->tuner_cents = (int8_t)((int)payload[2] - 64);
            state->tuner_locked = payload[3] != 0;
        } break;

        case OPENRIG_CMD_ERROR:
        {
            if (payload_length < 2)
                goto truncated;
            state->error_command = payload[0];
            state->error_code = payload[1];
            state->parse_error_count++;
        } break;

        case OPENRIG_CMD_TYPE_RESULT:
        {
            if (payload_length < 3)
                goto truncated;
            state->type_result_block = payload[0];
            state->type_result_type = payload[1];
            state->type_result_status = payload[2];
            state->type_result_count++;
        } break;

        case OPENRIG_CMD_NAME_ACK:
        {
            if (payload_length < 2)
                goto truncated;
            state->name_ack_slot = payload[0];
            state->name_ack_status = payload[1];
            state->name_ack_count++;
        } break;

        case OPENRIG_CMD_SAVE_ACK:
        {
            if (payload_length < 2)
                goto truncated;
            state->save_ack_slot = payload[0];
            state->save_ack_status = payload[1];
            state->save_ack_count++;
        } break;

        case OPENRIG_CMD_CHAIN:
        {
            const uint8_t* split;
            uint8_t order[OPENRIG_BLOCK_COUNT] = { 0 };
            uint8_t count;
            uint16_t seen = 0;

            if (payload_length < 2)
                goto truncated;
            if (payload[0] >= OPENRIG_PRESET_COUNT)
                goto invalid;
            count = payload[1];
            if (count > OPENRIG_BLOCK_COUNT)
                count = OPENRIG_BLOCK_COUNT;
            if (((size_t)count * 2U + 11U) > payload_length)
                goto truncated;

            for (uint8_t index = 0; index < count; index++)
            {
                order[index] = payload[2 + index];
                if (order[index] >= OPENRIG_BLOCK_COUNT)
                    goto invalid;
                seen |= (uint16_t)(1U << order[index]);
            }
            // Keep the order only when it is a full, duplicate-free permutation of the block ids.
            if ((count == OPENRIG_BLOCK_COUNT) && (seen == ((1U << OPENRIG_BLOCK_COUNT) - 1U)))
            {
                memcpy(state->chain_order, order, sizeof(state->chain_order));
                // lanes[] is indexed by block id, not by position in the chain.
                for (uint8_t id = 0; id < count; id++)
                    state->chain_lane[id] = payload[2 + count + id] & 3U;
            }

            split = &payload[2 + ((size_t)count * 2U)];
            state->split_enabled = split[0] & 1U;
            state->split_type = split[1] & 1U;
            state->split_xover = split[2] & 0x7FU;
            state->split_level_a = split[3] & 0x7FU;
            state->split_level_b = split[4] & 0x7FU;
            state->split_pan_a = split[5] & 0x7FU;
            state->split_pan_b = split[6] & 0x7FU;
            state->split_flags = split[7] & 0x7FU;
            state->split_blend = split[8] & 0x7FU;
            state->chain_known = 1;
        } break;

        case OPENRIG_CMD_METERS:
        {
            if (payload_length < 2)
                goto truncated;
            state->meter_in = payload[0] & 0x7FU;
            state->meter_out = payload[1] & 0x7FU;
            state->meters_known = 1;
            // Los tramos que el firmware añada: la placa solo lee los que el mensaje trae.
            if (payload_length >= 32U)
            {
                for (uint8_t slot = 0; slot < OPENRIG_METERS_SLOTS; slot++)
                {
                    state->meter_comp_gain[slot] = payload[2U + slot] & 0x7FU;
                    state->meter_comp_in[slot] = payload[12U + slot] & 0x7FU;
                    state->meter_comp_out[slot] = payload[22U + slot] & 0x7FU;
                }
                state->meter_comp_known = 1;
            }
            if (payload_length >= 35U)
            {
                for (uint8_t loop = 0; loop < OPENRIG_METERS_LOOPS; loop++)
                    state->meter_looper[loop] = payload[32U + loop] & 0x7FU;
                state->meter_looper_known = 1;
            }
            if (payload_length >= 49U)
            {
                for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
                    state->meter_block[block] = payload[35U + block] & 0x7FU;
                state->meter_block_known = 1;
            }
            if (payload_length >= 50U)
            {
                state->meter_out_lim_gr = payload[49] & 0x7FU;
                state->meter_out_lim_known = 1;
            }
            if (payload_length >= 54U)
            {
                for (uint8_t band = 0; band < 4; band++)
                    state->meter_dyneq[band] = payload[50 + band] & 0x7FU;
                state->meter_dyneq_known = 1;
            }
            if (payload_length >= (54U + (OPENRIG_METERS_SLOTS * 4U)))
            {
                for (uint8_t slot = 0; slot < OPENRIG_METERS_SLOTS; slot++)
                {
                    for (uint8_t band = 0; band < 4; band++)
                        state->meter_dyneq_per_slot[slot][band] =
                            payload[54 + (slot * 4U) + band] & 0x7FU;
                }
                state->meter_dyneq_per_slot_known = 1;
            }
        } break;

        case OPENRIG_CMD_LOOPER_STATE:
        {
            if (payload_length < 15)
                goto truncated;
            state->looper_selected = payload[0] & 3U;
            state->looper_memory = payload[1] & 0x7FU;
            state->looper_restart = payload[2] & 0x7FU;
            for (uint8_t loop = 0; loop < 3; loop++)
            {
                const uint8_t* record = &payload[3 + (loop * 4)];

                state->looper_state[loop] = record[0] & 3U;
                state->looper_level[loop] = record[1] & 0x7FU;
                state->looper_length[loop] = (uint16_t)(record[2] | (record[3] << 7));
            }
            state->looper_known = 1;
        } break;

        case OPENRIG_CMD_SLOT_STATE:
        {
            // The stored preset of a slot: keep it whole, it is what a copy writes. The live
            // state of the pedal is not touched by it.
            if (payload_length > sizeof(state->slot_dump))
                goto truncated;
            memcpy(state->slot_dump, payload, payload_length);
            state->slot_dump_length = (uint16_t)payload_length;
            state->slot_dump_slot = payload[0];
            state->slot_dump_valid = 1;
        } break;

        case OPENRIG_CMD_FX_STATE:
        {
            // Only the fixed part up to the tempo is read; the lists after it vary with the preset.
            if (payload_length < OPENRIG_STATE_PREFIX_LENGTH)
                goto truncated;
            for (size_t index = 0; index < OPENRIG_STATE_PREFIX_LENGTH; index++)
            {
                if (payload[index] > 127)
                    goto invalid;
            }
            memcpy(state->tempo_div, &payload[OPENRIG_STATE_DIVISION_OFFSET], OPENRIG_BLOCK_COUNT);
            state->pedal_bpm_x10 = (uint16_t)((payload[OPENRIG_STATE_BPM_OFFSET] << 7) |
                                              payload[OPENRIG_STATE_BPM_OFFSET + 1]);
            // The dump starts with the chain order and the records of the blocks: the knob and the
            // pedal's own edits arrive here, so they have to be read too.
            {
                uint8_t order[OPENRIG_BLOCK_COUNT] = { 0 };
                uint8_t count = payload[3];
                uint16_t seen = 0;

                if (count > OPENRIG_BLOCK_COUNT)
                    count = OPENRIG_BLOCK_COUNT;
                if ((4U + ((size_t)count * 7U)) > payload_length)
                    goto truncated;

                for (uint8_t index = 0; index < count; index++)
                {
                    const uint8_t id = payload[4 + index];

                    if (id >= OPENRIG_BLOCK_COUNT)
                        goto invalid;
                    order[index] = id;
                    seen |= (uint16_t)(1U << id);
                }
                if ((count == OPENRIG_BLOCK_COUNT) && (seen == ((1U << OPENRIG_BLOCK_COUNT) - 1U)))
                    memcpy(state->chain_order, order, sizeof(state->chain_order));

                for (uint8_t index = 0; index < count; index++)
                {
                    const uint8_t* record = &payload[4 + count + ((size_t)index * 6U)];
                    const uint8_t id = index;      // the records follow the block ids, not the order
                    uint8_t category;
                    uint8_t model;

                    openrig_protocol_model(id, record[1], &category, &model);
                    state->block[id].id = id;
                    state->block[id].flags = (uint8_t)((state->block[id].flags & 0xFEU) | (record[0] & 1U));
                    state->block[id].category = category;
                    state->block[id].model = model;
                    memcpy(state->block[id].parameter, &record[2], OPENRIG_BLOCK_PARAMETER_COUNT);
                }
                state->blocks_known = 1;
            }
            memcpy(state->cab_mic[0], &payload[OPENRIG_STATE_CAB_MIC_OFFSET], OPENRIG_CAB_MIC_LENGTH);
            memcpy(state->cab_mic[1], &payload[OPENRIG_STATE_CAB_MIC_OFFSET + OPENRIG_CAB_MIC_LENGTH],
                   OPENRIG_CAB_MIC_LENGTH);
            memcpy(state->knob_map, &payload[OPENRIG_STATE_KNOB_MAP_OFFSET], 12);
            memcpy(&state->knob_map[12], &payload[OPENRIG_STATE_KNOB_MAIN_OFFSET], 4);
            // The tone of the delay and the reverb: five bytes here and three more at the end.
            memcpy(state->fx_tone, &payload[OPENRIG_STATE_FX_TONE_OFFSET], 5);
            // From here on every read needs the whole fixed part of the dump (324 bytes). A shorter
            // one (older firmware) ends before, and those fields keep what they had.
            if (payload_length >= OPENRIG_STATE_FIXED_LENGTH)
            {
                state->fx_tone[5] = payload[OPENRIG_STATE_FX_TONE_EXT_OFFSET];
                state->fx_tone[6] = payload[OPENRIG_STATE_FX_TONE_EXT_OFFSET + 1];
                state->fx_tone[7] = payload[OPENRIG_STATE_FX_TONE_EXT_OFFSET + 2];
            }
            // The advanced settings of the preset.
            memcpy(state->eq_ext, &payload[OPENRIG_STATE_EQ_EXT_OFFSET], 32);
            memcpy(state->mtap, &payload[OPENRIG_STATE_MTAP_OFFSET], 45);
            state->eq_cut[0] = payload[OPENRIG_STATE_EQ_CUT_OFFSET];
            state->eq_cut[1] = payload[OPENRIG_STATE_EQ_CUT_OFFSET + 1];
            if (payload_length >= OPENRIG_STATE_FIXED_LENGTH)
            {
                memcpy(state->dyneq, &payload[OPENRIG_STATE_DYNEQ_OFFSET], 32);
                memcpy(state->nam_cal, &payload[OPENRIG_STATE_NAM_CAL_OFFSET], 9);
                memcpy(&state->eq_cut[2], &payload[OPENRIG_STATE_EQ_CUT_EXT_OFFSET], 12);
            }
            // Each block's own setting, then the other: <n> n x (<block> <32 B>). The first is the
            // Dynamic EQ blocks' (fw 1.3.73), the second the Multiband EQ blocks' (fw 1.3.77).
            {
                size_t at = OPENRIG_STATE_FIXED_LENGTH;
                uint8_t complete = 1;

                memset(state->block_dyneq_valid, 0, sizeof(state->block_dyneq_valid));
                memset(state->block_eq_valid, 0, sizeof(state->block_eq_valid));
                state->block_settings_known = 0;
                for (uint8_t section = 0; (section < 2) && complete; section++)
                {
                    uint8_t (*target)[OPENRIG_BLOCK_SETTING_LENGTH] =
                        (section == 0) ? state->block_dyneq : state->block_eq;
                    uint8_t* valid = (section == 0) ? state->block_dyneq_valid : state->block_eq_valid;
                    uint8_t count;

                    if ((at + 1U) > payload_length)
                    {
                        complete = 0;
                        break;
                    }
                    count = payload[at++];
                    if (count > OPENRIG_BLOCK_COUNT)
                    {
                        complete = 0;
                        break;
                    }
                    for (uint8_t index = 0; index < count; index++)
                    {
                        uint8_t block;

                        if ((at + 1U + OPENRIG_BLOCK_SETTING_LENGTH) > payload_length)
                        {
                            complete = 0;
                            break;
                        }
                        block = payload[at++];
                        if (block < OPENRIG_BLOCK_COUNT)
                        {
                            memcpy(target[block], &payload[at], OPENRIG_BLOCK_SETTING_LENGTH);
                            valid[block] = 1;
                        }
                        at += OPENRIG_BLOCK_SETTING_LENGTH;
                    }
                }
                state->block_settings_known = complete;
            }
            state->state_known = 1;
            state->state_count++;
        } break;

        case OPENRIG_CMD_AUTOSAVE_STATE:
        {
            if (payload_length < 5)
                goto truncated;
            state->autosave_enabled = payload[0] & 1U;
            state->autosave_mask[0] = payload[1] & 0x7FU;
            state->autosave_mask[1] = payload[2] & 0x7FU;
            state->autosave_mask[2] = payload[3] & 0x03U;
            state->autosave_known = 1;
        } break;

        case OPENRIG_CMD_CAB_MIC_ACK:
        {
            if (payload_length < 1)
                goto truncated;
            state->cab_mic_ack_count++;
        } break;

        case OPENRIG_CMD_KNOB_MAP_ACK:
        {
            if (payload_length < 2)
                goto truncated;
            state->knob_ack_status = payload[1];
            state->knob_ack_count++;
        } break;

        case OPENRIG_CMD_MIDI_MAP_ENTRY:
        {
            // 0x76 <sub> <index> <count> [<type> <ch> <num> <action> <arg0> <arg1> <flags> <on> <off>]
            if (payload_length < 3)
                goto truncated;
            {
                const uint8_t sub = payload[0];
                const uint8_t index = payload[1] & 0x7Fu;
                const uint8_t count = payload[2] & 0x7Fu;

                state->midi_map_count = count;
                state->midi_map_count_known = 1;
                if ((sub == 5) && (index < OPENRIG_MIDI_MAP_MAX) && (payload_length >= 9))
                {
                    OpenRigMidiMapEntry* entry = &state->midi_map_entry[index];

                    entry->type = payload[3] & 0x7Fu;
                    entry->channel = payload[4] & 0x7Fu;
                    entry->number = payload[5] & 0x7Fu;
                    entry->action = payload[6] & 0x7Fu;
                    entry->arg0 = payload[7] & 0x7Fu;
                    entry->arg1 = payload[8] & 0x7Fu;
                    entry->valid = 1;
                    state->midi_map_entries_read++;
                }
            }
        } break;

        case OPENRIG_CMD_FX_EQ_ACK:
        {
            if (payload_length < 2)
                goto truncated;
            state->adv_ack_status = payload[1];
            state->adv_ack_count++;
        } break;

        case OPENRIG_CMD_DYNEQ_STATE:
        {
            if (payload_length < 33)
                goto truncated;
            memcpy(state->dyneq, &payload[1], 32);
            state->adv_ack_count++;
        } break;

        case OPENRIG_CMD_NAM_CAL_STATE:
        {
            if (payload_length < 10)
                goto truncated;
            memcpy(state->nam_cal, &payload[1], 9);
            state->adv_ack_count++;
        } break;

        case OPENRIG_CMD_MTAP_STATE:
        {
            if (payload_length < 46)
                goto truncated;
            memcpy(state->mtap, &payload[1], 45);
            state->adv_ack_count++;
        } break;

        case OPENRIG_CMD_EQ_CUT_STATE:
        {
            if (payload_length < 2)
                goto truncated;
            state->adv_ack_count++;
        } break;

        case OPENRIG_CMD_FX_TONE_ACK:
        {
            if (payload_length < 2)
                goto truncated;
            state->tone_ack_status = payload[1];
            state->tone_ack_count++;
        } break;

        case OPENRIG_CMD_SLOT_SET_ACK:
        {
            if (payload_length < 2)
                goto truncated;
            state->slot_ack_status = payload[1];
            state->slot_ack_count++;
        } break;

        case OPENRIG_CMD_SLOT_CLEAR_ACK:
        {
            if (payload_length < 2)
                goto truncated;
            state->slot_clear_status = payload[1];
            state->slot_clear_count++;
        } break;

        case OPENRIG_CMD_SPECTRUM:
        {
            // 0x7A is also the answer to USB_HOST_INFO (0x3A), which the controller never sends.
            if (payload_length != (1U + (2U * OPENRIG_SPECTRUM_BANDS)))
                return OPENRIG_PARSE_IGNORED;
            if (payload[0] >= OPENRIG_BLOCK_COUNT)
                goto invalid;
            for (size_t index = 1; index < payload_length; index++)
            {
                if (payload[index] > 127)
                    goto invalid;
            }
            state->spectrum_block = payload[0];
            memcpy(state->spectrum_in, &payload[1], OPENRIG_SPECTRUM_BANDS);
            memcpy(state->spectrum_out, &payload[1 + OPENRIG_SPECTRUM_BANDS], OPENRIG_SPECTRUM_BANDS);
            state->spectrum_count++;
        } break;

        default:
            return OPENRIG_PARSE_IGNORED;
    }

    return OPENRIG_PARSE_OK;

truncated:
    state->parse_error_count++;
    return OPENRIG_PARSE_TRUNCATED;

invalid:
    state->parse_error_count++;
    return OPENRIG_PARSE_INVALID;
}

size_t openrig_protocol_build_sysex(uint8_t* output, size_t output_size, uint8_t command,
                                    const uint8_t* payload, size_t payload_length)
{
    size_t length = 6 + payload_length;

    if ((output == NULL) || (output_size < length) || (payload_length > 0 && payload == NULL) ||
        ((command & 0x80) != 0))
        return 0;

    for (size_t index = 0; index < payload_length; index++)
    {
        if ((payload[index] & 0x80) != 0)
            return 0;
    }

    output[0] = 0xF0;
    output[1] = OPENRIG_MANUFACTURER_NONCOMMERCIAL;
    output[2] = OPENRIG_MANUFACTURER_ID_1;
    output[3] = OPENRIG_MANUFACTURER_ID_2;
    output[4] = command;
    if (payload_length > 0)
        memcpy(&output[5], payload, payload_length);
    output[5 + payload_length] = 0xF7;
    return length;
}

size_t openrig_protocol_encode_usb_midi(uint8_t* output, size_t output_size,
                                        const uint8_t* sysex, size_t sysex_length)
{
    size_t read = 0;
    size_t written = 0;

    if ((output == NULL) || (sysex == NULL) || (sysex_length == 0))
        return 0;

    while (read < sysex_length)
    {
        size_t remaining = sysex_length - read;
        size_t count = (remaining > 3) ? 3 : remaining;
        uint8_t cin = (remaining > 3) ? 0x04 : (uint8_t)(0x04 + count);

        if (count == 0)
            break;
        if ((written + 4) > output_size)
            return 0;

        output[written++] = cin;
        for (size_t index = 0; index < count; index++)
            output[written++] = sysex[read++];
        while ((written % 4) != 0)
            output[written++] = 0;
    }

    return written;
}
