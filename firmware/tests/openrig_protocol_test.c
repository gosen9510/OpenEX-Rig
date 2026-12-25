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

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "openex/openrig_protocol.h"
#include "openex/openrig_caps.h"
#include "openex/openrig_catalog.h"

typedef struct
{
    OpenRigProtocolState state;
    uint32_t message_count;
} ParserContext;

static void parse_message(const uint8_t* message, size_t length, void* arg)
{
    ParserContext* context = arg;
    assert(openrig_protocol_parse(&context->state, message, length) == OPENRIG_PARSE_OK);
    context->message_count++;
}

static void test_frame_and_reassembly(void)
{
    static const uint8_t hello_payload[] =
    {
        1, 0, 0, 1, 3, 46, 16, 2, 14, 0x1F, 0, 1, 0x10
    };
    uint8_t sysex[64];
    uint8_t usb[128];
    size_t sysex_length;
    size_t usb_length;
    OpenRigSysexReassembler reassembler;
    ParserContext parser;

    openrig_reassembler_init(&reassembler);
    openrig_protocol_state_init(&parser.state);
    parser.message_count = 0;

    sysex_length = openrig_protocol_build_sysex(sysex, sizeof(sysex),
                                                 OPENRIG_CMD_HELLO_REPLY,
                                                 hello_payload, sizeof(hello_payload));
    assert(sysex_length == (sizeof(hello_payload) + 6));
    usb_length = openrig_protocol_encode_usb_midi(usb, sizeof(usb), sysex, sysex_length);
    assert((usb_length % 4) == 0);
    assert(openrig_reassembler_feed(&reassembler, usb, 8, parse_message, &parser) == 0);
    assert(openrig_reassembler_feed(&reassembler, &usb[8], usb_length - 8,
                                    parse_message, &parser) == 1);
    assert(parser.message_count == 1);
    assert(parser.state.hello_received);
    assert(parser.state.compatible);
    assert(parser.state.active_slot == 2);
    assert(parser.state.features == 0x1F);
}

static void test_state_messages(void)
{
    OpenRigProtocolState state;
    uint8_t message[360];
    size_t length;
    const uint8_t params[] = { 14, 5, 10, 20, 30, 40, 50, 0x7F };
    const uint8_t preset[] =
    {
        1, 2,
        1, 4, 'T', 'e', 's', 't',
        1, 3, 'N', 'e', 'w'
    };
    const uint8_t preset_change[] = { 2 };
    const uint8_t blocks[] =
    {
        1, 14,
        0, 3, 1, 0, 1, 2, 3, 4,
        1, 1, 2, 3, 5, 6, 7, 8,
        2, 1, 3, 0, 9, 10, 11, 12,
        3, 3, 32, 0, 13, 14, 15, 16,
        4, 3, 32, 1, 17, 18, 19, 20,
        5, 1, 4, 0, 21, 22, 23, 24,
        6, 1, 6, 0, 25, 26, 27, 28,
        7, 1, 9, 0, 29, 30, 31, 32,
        8, 1, 10, 0, 33, 34, 35, 36,
        9, 1, 8, 0, 37, 38, 39, 40,
        10, 1, 5, 0, 41, 42, 43, 44,
        11, 1, 7, 0, 45, 46, 47, 48,
        12, 3, 33, 0, 49, 50, 51, 52,
        13, 3, 33, 1, 53, 54, 55, 56
    };
    static const uint8_t tuner[] = { 1, 69, 70, 1 };

    openrig_protocol_state_init(&state);
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PARAMS,
                                          params, sizeof(params));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.parameters[14] == 10);
    assert(state.parameters[18] == 50);
    assert(state.parameters_known);

    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PRESET,
                                          preset_change, sizeof(preset_change));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(!state.parameters_known && !state.blocks_known);

    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PRESETS,
                                          preset, sizeof(preset));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(strcmp(state.preset[0].name, "Test") == 0);
    assert(strcmp(state.preset[1].name, "New") == 0);
    assert(state.active_slot == 1);
    assert(state.presets_known);

    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_BLOCKS,
                                          blocks, sizeof(blocks));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.block[13].category == 33);
    assert(state.block[13].parameter[3] == 56);
    assert(state.blocks_known);

    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_TUNER,
                                          tuner, sizeof(tuner));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.tuner_note == 69);
    assert(state.tuner_cents == 6);
    assert(state.tuner_locked == 1);

    /* Minor-version extension bytes are ignored. */
    message[length - 1] = 0x01;
    message[length] = 0xF7;
    assert(openrig_protocol_parse(&state, message, length + 1) == OPENRIG_PARSE_OK);
}

static void test_extended_parameter_snapshot(void)
{
    OpenRigProtocolState state;
    uint8_t payload[2 + 32] = { 14, 32, 45, 50, 55, 60, 65, 127 };
    uint8_t message[OPENRIG_MAX_SYSEX_LENGTH];
    size_t length;

    /* v1.3.60 Output Limiter (42 / 43), then two ids beyond this controller's range. */
    payload[2 + 28] = 127;
    payload[2 + 29] = 117;
    payload[2 + 30] = 99;
    openrig_protocol_state_init(&state);
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PARAMS,
                                         payload, sizeof(payload) - 1);
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_TRUNCATED);
    assert(!state.parameters_known && !state.parameter_valid[14]);

    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PARAMS,
                                         payload, sizeof(payload));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.parameters_known);
    for (uint8_t index = 0; index < 6; index++)
    {
        assert(state.parameter_valid[14 + index]);
        assert(state.parameters[14 + index] == payload[2 + index]);
    }
    assert(state.parameter_valid[42] && state.parameters[42] == 127);
    assert(state.parameter_valid[43] && state.parameters[43] == 117);
}

static void test_chain_order(void)
{
    OpenRigProtocolState state;
    uint8_t payload[2 + (OPENRIG_BLOCK_COUNT * 8)] = { 0, OPENRIG_BLOCK_COUNT };
    uint8_t message[OPENRIG_MAX_SYSEX_LENGTH];
    size_t length;

    openrig_protocol_state_init(&state);
    assert(state.chain_order[0] == 0 && state.chain_order[13] == 13);

    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        uint8_t* record = &payload[2 + (index * 8)];
        record[0] = (uint8_t)(OPENRIG_BLOCK_COUNT - 1 - index);
        record[2] = 1;
    }
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_BLOCKS,
                                          payload, sizeof(payload));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.chain_order[0] == 13 && state.chain_order[13] == 0);

    /* A duplicated id is not a valid chain; the previous order is kept. */
    payload[2] = 0;
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_BLOCKS,
                                          payload, sizeof(payload));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.chain_order[0] == 13 && state.chain_order[13] == 0);
}

static void test_invalid_and_non_openrig_messages(void)
{
    OpenRigProtocolState state;
    static const uint8_t not_openrig[] = { 0xF0, 0x43, 0x10, 0x20, 0x00, 0xF7 };
    static const uint8_t truncated[] =
    {
        0xF0, 0x7D, 0x4E, 0x32, OPENRIG_CMD_HELLO_REPLY, 1, 0, 0xF7
    };

    openrig_protocol_state_init(&state);
    assert(openrig_protocol_parse(&state, not_openrig, sizeof(not_openrig)) == OPENRIG_PARSE_IGNORED);
    assert(openrig_protocol_parse(&state, truncated, sizeof(truncated)) == OPENRIG_PARSE_TRUNCATED);
    assert(state.parse_error_count == 1);
}

static void test_ping_reply(void)
{
    OpenRigProtocolState state;
    uint8_t payload[39] = { 0 };
    uint8_t message[OPENRIG_MAX_SYSEX_LENGTH];
    size_t length;

    openrig_protocol_state_init(&state);

    // La del firmware 1.3.83 (44 bytes de mensaje, 38 de payload): CPU en 4, patch en 16,
    // bit de flash en 17, id de placa en 18, chip UID en 21..36 y temperatura en 37.
    payload[0] = 1;
    payload[1] = 3;
    payload[2] = 16;
    payload[3] = 2;
    payload[4] = 42;
    payload[16] = 83;
    payload[17] = 1;
    payload[18] = 0;
    for (uint8_t index = 0; index < 16; index++)
        payload[21 + index] = (uint8_t)(index % 16);
    payload[37] = 48;
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PING_REPLY,
                                          payload, sizeof(payload) - 1);
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.ping_known && (state.ping_count == 1));
    assert(state.cpu_pct == 42);
    assert(state.temp_c == 48);
    assert((state.booted_from_flash == 1) && (state.board_id == 0));
    assert(state.active_slot_hi == 0);
    assert((state.chip_uid[0] == 0) && (state.chip_uid[15] == 15));

    // La del 1.4.x (45 bytes): un byte más con la parte alta del slot.
    payload[38] = 1;
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PING_REPLY,
                                          payload, sizeof(payload));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.ping_count == 2);
    assert(state.active_slot_hi == 1);
    assert(state.cpu_pct == 42);

    // Una respuesta a PING más corta que el campo de CPU no se acepta.
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_PING_REPLY,
                                          payload, 4);
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_TRUNCATED);
}

static void test_meters(void)
{
    OpenRigProtocolState state;
    uint8_t payload[94];            // el mensaje entero: 2 + 30 + 3 + 14 + 1 + 4 + 40
    uint8_t message[OPENRIG_MAX_SYSEX_LENGTH];
    size_t length;

    openrig_protocol_state_init(&state);

    // Un firmware antiguo: solo la entrada y la salida, ningún tramo más.
    payload[0] = 40;
    payload[1] = 90;
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_METERS, payload, 2);
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.meters_known && (state.meter_in == 40) && (state.meter_out == 90));
    assert(!state.meter_comp_known && !state.meter_block_known);

    // El mensaje completo de un firmware actual.
    for (uint8_t index = 0; index < sizeof(payload); index++)
        payload[index] = (uint8_t)(index & 0x7FU);
    payload[2] = 50;         // ganancia del slot 0: 7 dB de reducción
    payload[12] = 60;        // entrada del compresor del slot 0
    payload[22] = 70;        // su salida
    payload[35] = 100;       // pico de salida del bloque 0
    payload[48] = 120;       // el del bloque 13
    payload[49] = 6;         // limitador de salida
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_METERS,
                                          payload, sizeof(payload));
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.meter_comp_known && state.meter_block_known);
    assert(state.meter_comp_gain[0] == 50);
    assert(state.meter_comp_in[0] == 60);
    assert(state.meter_comp_out[0] == 70);
    assert(state.meter_comp_gain[9] == payload[11]);
    assert(state.meter_looper[0] == payload[32]);
    assert(state.meter_looper[2] == payload[34]);
    assert(state.meter_block[0] == 100);
    assert(state.meter_block[13] == 120);
    assert(state.meter_out_lim_gr == 6);

    // Un mensaje a medias: hay compresor y loops, pero no picos por bloque ni limitador.
    openrig_protocol_state_init(&state);
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_METERS, payload, 40);
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.meter_comp_known && !state.meter_block_known);
    assert(state.meter_looper[2] == payload[34]);

    // El mensaje entero: el limitador, la Dynamic EQ del preset y la de cada slot.
    memset(payload, 0, sizeof(payload));
    payload[0] = 11;
    payload[1] = 22;
    for (uint8_t slot = 0; slot < 10; slot++)
    {
        payload[2 + slot] = (uint8_t)(40 + slot);       // ganancias del compresor
        payload[12 + slot] = (uint8_t)(50 + slot);      // entradas
        payload[22 + slot] = (uint8_t)(60 + slot);      // salidas
        payload[32 + slot] = (uint8_t)(70 + slot);      // picos de los loops
    }
    for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
        payload[35 + block] = (uint8_t)(80 + block);
    payload[49] = 9;                                    // limitador
    for (uint8_t band = 0; band < 4; band++)
        payload[50 + band] = (uint8_t)(90 + band);      // Dynamic EQ del preset
    for (uint8_t slot = 0; slot < 10; slot++)
    {
        for (uint8_t band = 0; band < 4; band++)
        {
            // Valores < 128 (el payload del 0x42 es a 7 bits).
            payload[54 + (slot * 4) + band] = (uint8_t)(20 + (slot * 4) + band);
        }
    }
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_METERS, payload,
                                          sizeof(payload));
    openrig_protocol_state_init(&state);
    assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
    assert(state.meter_in == 11 && state.meter_out == 22);
    assert(state.meter_out_lim_gr == 9);
    for (uint8_t band = 0; band < 4; band++)
        assert(state.meter_dyneq[band] == (90 + band));
    assert(state.meter_dyneq_known);
    for (uint8_t slot = 0; slot < 10; slot++)
        for (uint8_t band = 0; band < 4; band++)
            assert(state.meter_dyneq_per_slot[slot][band] == (uint8_t)(20 + (slot * 4) + band));
    assert(state.meter_dyneq_per_slot_known);
}

// El volcado 0x73 del firmware 1.3.83 mide 997 bytes, y con los ajustes propios de cada bloque pasa
// de 1024: el reensamblador tiene que aguantarlo entero. Y un volcado corto (entre el prefijo y los
// 324 bytes) no puede hacer que el parser lea más allá de lo que llega.
static void test_long_state_dump(void)
{
    static uint8_t payload[1200];
    static uint8_t message[1300];
    static uint8_t usb[1700];
    OpenRigSysexReassembler reassembler;
    ParserContext parser;
    size_t length;
    size_t usb_length;

    memset(payload, 0, sizeof(payload));
    payload[3] = OPENRIG_BLOCK_COUNT;
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
        payload[4 + index] = index;                           // el orden de la cadena
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
    {
        uint8_t* record = &payload[4 + OPENRIG_BLOCK_COUNT + ((size_t)index * 6U)];

        record[0] = 1;                                        // el bloque está activo
        record[1] = (uint8_t)(index & 0x07U);                // el modelo
    }

    // El volcado real, en trozos de 512 como las transferencias del driver.
    openrig_reassembler_init(&reassembler);
    openrig_protocol_state_init(&parser.state);
    parser.message_count = 0;
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_FX_STATE, payload, 997);
    assert(length == (997 + 6));
    usb_length = openrig_protocol_encode_usb_midi(usb, sizeof(usb), message, length);
    assert(usb_length > 0);
    for (size_t offset = 0; offset < usb_length; offset += 512)
    {
        const size_t chunk = ((usb_length - offset) < 512) ? (usb_length - offset) : 512;

        openrig_reassembler_feed(&reassembler, &usb[offset], chunk, parse_message, &parser);
    }
    assert(parser.message_count == 1);
    assert(parser.state.state_known);
    assert(reassembler.overflow_count == 0);
    assert(parser.state.chain_order[0] == 0);
    assert(parser.state.block[13].flags == 1);

    // Con los ajustes propios de dos bloques: 1206 bytes de mensaje, más de lo que cabía antes.
    {
        size_t at = OPENRIG_STATE_FIXED_LENGTH;

        payload[at++] = 2;                                   // dos bloques con Dynamic EQ propia
        for (uint8_t index = 0; index < 2; index++)
        {
            payload[at++] = (uint8_t)(5 + index);
            memset(&payload[at], (int)(20 + index), OPENRIG_BLOCK_SETTING_LENGTH);
            at += OPENRIG_BLOCK_SETTING_LENGTH;
        }
        payload[at++] = 0;                                   // sin EQ multibanda propia
    }
    openrig_reassembler_init(&reassembler);
    openrig_protocol_state_init(&parser.state);
    parser.message_count = 0;
    length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_FX_STATE, payload, 1200);
    assert(length == 1206);
    usb_length = openrig_protocol_encode_usb_midi(usb, sizeof(usb), message, length);
    assert(usb_length > 0);
    for (size_t offset = 0; offset < usb_length; offset += 512)
    {
        const size_t chunk = ((usb_length - offset) < 512) ? (usb_length - offset) : 512;

        openrig_reassembler_feed(&reassembler, &usb[offset], chunk, parse_message, &parser);
    }
    assert(parser.message_count == 1);
    assert(reassembler.overflow_count == 0);
    assert(parser.state.block_settings_known);
    assert(parser.state.block_dyneq_valid[5] && parser.state.block_dyneq_valid[6]);
    assert(parser.state.block_dyneq[5][0] == 20);
    assert(parser.state.block_dyneq[6][0] == 21);

    // Un volcado corto: se lee lo que hay y los campos del final se quedan como estaban.
    {
        OpenRigProtocolState state;

        openrig_protocol_state_init(&state);
        state.dyneq[0] = 99;
        state.nam_cal[0] = 98;
        state.eq_cut[2] = 97;
        state.fx_tone[5] = 96;
        length = openrig_protocol_build_sysex(message, sizeof(message), OPENRIG_CMD_FX_STATE, payload, 300);
        assert(openrig_protocol_parse(&state, message, length) == OPENRIG_PARSE_OK);
        assert(state.state_known);
        assert(state.dyneq[0] == 99);
        assert(state.nam_cal[0] == 98);
        assert(state.eq_cut[2] == 97);
        assert(state.fx_tone[5] == 96);
        assert(!state.block_settings_known);
    }
}

static void test_caps(void)
{
    OpenRigCaps caps;

    openrig_caps_init(&caps);
    assert(caps.known == 0);
    assert(openrig_caps_at_least(&caps, 1, 3, 46) == 0);     // sin versión, no se promete nada

    // El firmware del pedal de la mesa.
    openrig_caps_from_hello(&caps, 1, 3, 83, OPENRIG_FEATURE_LOOPER | OPENRIG_FEATURE_CHAIN, 16);
    assert(caps.known && (caps.major == 1) && (caps.minor == 3) && (caps.patch == 83));
    assert(caps.feature_looper && caps.feature_chain && !caps.feature_slots_150);
    assert(caps.spectrum && caps.block_type && caps.shimmer && caps.eq_per_block);
    assert(!caps.select_slot_high);
    assert(openrig_caps_at_least(&caps, 1, 3, 83) && !openrig_caps_at_least(&caps, 1, 3, 84));

    // El 1.4.1: 150 slots y el bit alto del slot en arg1.
    openrig_caps_from_hello(&caps, 1, 4, 1, OPENRIG_FEATURE_SLOTS_150, 16);
    assert(caps.select_slot_high && caps.feature_slots_150 && !caps.feature_looper);
}

static void test_catalog_labels(void)
{
    const OpenRigCatalogModel* model = openrig_catalog_find_model(4, 0);
    assert(model != NULL);
    assert(strcmp(model->name, "3-Band Amp Stack") == 0);
    assert(strcmp(model->parameter[0], "Bass") == 0);
    assert(strcmp(model->parameter[3], "Presence") == 0);
    assert(strcmp(openrig_catalog_block_slot(3), "Amp 1") == 0);
    assert(strcmp(openrig_catalog_category_name(32), "Amp") == 0);
}

int main(void)
{
    test_frame_and_reassembly();
    test_state_messages();
    test_extended_parameter_snapshot();
    test_chain_order();
    test_invalid_and_non_openrig_messages();
    test_ping_reply();
    test_meters();
    test_long_state_dump();
    test_caps();
    test_catalog_labels();
    puts("openrig_protocol_test: ok");
    return 0;
}
