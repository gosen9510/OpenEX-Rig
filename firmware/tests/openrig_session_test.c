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

#include "openex/openrig_session.h"

typedef struct
{
    uint8_t command;
    uint8_t payload[256];
    size_t length;
} SentFrame;

static SentFrame sent[64];
static size_t sent_count;
static int fail_sends;

static int capture_send(uint8_t command, const uint8_t* payload, size_t length, void* context)
{
    (void)context;
    if (fail_sends)
        return -1;
    assert(sent_count < (sizeof(sent) / sizeof(sent[0])));
    sent[sent_count].command = command;
    sent[sent_count].length = length;
    if (length > 0)
        memcpy(sent[sent_count].payload, payload, length);
    sent_count++;
    return 0;
}

static void feed(OpenRigSession* session, uint8_t command, const uint8_t* payload, size_t length)
{
    uint8_t frame[OPENRIG_MAX_SYSEX_LENGTH];
    size_t frame_length = openrig_protocol_build_sysex(frame, sizeof(frame), command, payload, length);
    assert(frame_length > 0);
    openrig_session_on_message(session, frame, frame_length);
}

static void tick_range(OpenRigSession* session, uint32_t start_ms, uint32_t end_ms, uint32_t step_ms)
{
    for (uint32_t now = start_ms; now < end_ms; now += step_ms)
        openrig_session_tick(session, now, capture_send, NULL);
}

static void connect(OpenRigSession* session)
{
    static const uint8_t hello_reply[] = { 1, 0, 0, 1, 3, 51, 16, 3, 14, 0x1F, 0, 1 };
    uint8_t presets[2 + 16 * 2 + 8];
    size_t offset = 0;

    openrig_session_init(session);
    sent_count = 0;
    openrig_session_tick(session, 0, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_HELLO);
    assert(sent[0].payload[2] == OPENRIG_CONTROLLER_ROLE);
    assert(sent[0].payload[3] == 0);

    feed(session, OPENRIG_CMD_HELLO_REPLY, hello_reply, sizeof(hello_reply));
    assert(session->hello_status == OPENRIG_HELLO_OK);
    assert(session->protocol.active_slot == 3);

    sent_count = 0;
    openrig_session_tick(session, 100, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_PRESETS_GET);

    // Slots 0, 1 and 3 hold captures; slot 3 is named "Lead".
    presets[offset++] = 3;
    presets[offset++] = 16;
    for (uint8_t slot = 0; slot < 16; slot++)
    {
        uint8_t filled = (slot == 0) || (slot == 1) || (slot == 3);
        presets[offset++] = filled ? 1 : 0;
        if (slot == 3)
        {
            presets[offset++] = 4;
            memcpy(&presets[offset], "Lead", 4);
            offset += 4;
        }
        else
        {
            presets[offset++] = 0;
        }
    }
    feed(session, OPENRIG_CMD_PRESETS, presets, offset);
    assert(strcmp(session->protocol.preset[3].name, "Lead") == 0);
    sent_count = 0;
}

static void feed_blocks(OpenRigSession* session)
{
    uint8_t blocks[2 + (OPENRIG_BLOCK_COUNT * 8)] = { 3, OPENRIG_BLOCK_COUNT };
    size_t offset = 2;

    for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
    {
        blocks[offset++] = block;
        blocks[offset++] = 1;
        blocks[offset++] = 9;
        blocks[offset++] = 0;
        blocks[offset++] = 10;
        blocks[offset++] = 20;
        blocks[offset++] = 30;
        blocks[offset++] = 40;
    }
    feed(session, OPENRIG_CMD_BLOCKS, blocks, sizeof(blocks));
    assert(session->protocol.blocks_known);
}

static void test_wire_is_quiet_when_idle(void)
{
    OpenRigSession session;
    uint8_t params[2 + 28] = { 14, 28 };
    uint8_t blocks[2 + 14 * 8] = { 3, 14 };
    uint8_t tuner[4] = { 1, 69, 64, 1 };
    uint8_t preset = 1;

    connect(&session);

    // Pedal-originated traffic must never trigger requests from the controller.
    for (int repeat = 0; repeat < 200; repeat++)
    {
        feed(&session, OPENRIG_CMD_PARAMS, params, sizeof(params));
        feed(&session, OPENRIG_CMD_BLOCKS, blocks, sizeof(blocks));
        feed(&session, OPENRIG_CMD_TUNER, tuner, sizeof(tuner));
        feed(&session, OPENRIG_CMD_PRESET, &preset, 1);
        openrig_session_tick(&session, 200 + (uint32_t)repeat * 10, capture_send, NULL);
    }
    tick_range(&session, 2200, 62200, 10);
    assert(sent_count == 0);
    assert(session.protocol.active_slot == 1);
}

static void test_hello_retries_only_until_reply(void)
{
    OpenRigSession session;

    openrig_session_init(&session);
    sent_count = 0;
    tick_range(&session, 0, 3000, 10);
    assert(sent_count == 3);
    assert(session.hello_status == OPENRIG_HELLO_TIMEOUT);
}

static void test_footswitch_steps_skip_empty_slots(void)
{
    OpenRigSession session;

    connect(&session);

    openrig_session_step_preset(&session, 1);
    assert(session.protocol.active_slot == 0);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_SELECT_PRESET);
    assert(sent[0].payload[0] == 0);

    // Two quick presses before the USB task runs still advance twice.
    sent_count = 0;
    openrig_session_step_preset(&session, 1);
    openrig_session_step_preset(&session, 1);
    openrig_session_tick(&session, 1010, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].payload[0] == 3);

    sent_count = 0;
    openrig_session_step_preset(&session, -1);
    openrig_session_tick(&session, 1020, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].payload[0] == 1);

    sent_count = 0;
    tick_range(&session, 1030, 30000, 10);
    assert(sent_count == 0);
}

static void test_pedal_preset_change_cancels_pending_select(void)
{
    OpenRigSession session;
    uint8_t pedal_slot = 1;

    connect(&session);
    openrig_session_step_preset(&session, 1);
    feed(&session, OPENRIG_CMD_PRESET, &pedal_slot, 1);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 0);
    assert(session.protocol.active_slot == 1);
}

static void test_failed_send_is_retried(void)
{
    OpenRigSession session;

    connect(&session);
    openrig_session_step_preset(&session, 1);
    fail_sends = 1;
    openrig_session_tick(&session, 1000, capture_send, NULL);
    fail_sends = 0;
    openrig_session_tick(&session, 1010, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_SELECT_PRESET);
}

static void test_tuner_keepalive_only_while_open(void)
{
    OpenRigSession session;

    connect(&session);
    openrig_session_set_tuner(&session, 1);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 2);
    assert(sent[0].command == OPENRIG_CMD_SET_PARAM);
    assert(sent[0].payload[0] == 30 && sent[0].payload[1] == 127);
    assert(sent[1].command == OPENRIG_CMD_SUBSCRIBE);
    assert(sent[1].payload[0] == OPENRIG_STREAM_TUNER);

    // Keep-alive at least every 2 s while open.
    sent_count = 0;
    tick_range(&session, 1010, 7000, 10);
    assert(sent_count >= 3);
    for (size_t index = 0; index < sent_count; index++)
        assert(sent[index].command == OPENRIG_CMD_SUBSCRIBE);

    sent_count = 0;
    openrig_session_set_tuner(&session, 0);
    openrig_session_tick(&session, 7000, capture_send, NULL);
    assert(sent_count == 2);
    assert(sent[0].command == OPENRIG_CMD_SET_PARAM);
    assert(sent[0].payload[1] == 0);
    assert(sent[1].command == OPENRIG_CMD_SUBSCRIBE);
    assert(sent[1].payload[0] == 0);

    sent_count = 0;
    tick_range(&session, 7010, 60000, 10);
    assert(sent_count == 0);
}

static void test_pedal_side_tuner_is_followed(void)
{
    OpenRigSession session;
    uint8_t tuner_on[2] = { 30, 127 };
    uint8_t tuner_stream_off[4] = { 0, 0, 64, 0 };

    connect(&session);
    feed(&session, OPENRIG_CMD_PARAM, tuner_on, sizeof(tuner_on));
    assert(session.tuner_on);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_SUBSCRIBE);
    assert(sent[0].payload[0] == OPENRIG_STREAM_TUNER);

    sent_count = 0;
    feed(&session, OPENRIG_CMD_TUNER, tuner_stream_off, sizeof(tuner_stream_off));
    assert(!session.tuner_on);
    openrig_session_tick(&session, 1010, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].payload[0] == 0);
}

static void test_view_requests_are_on_demand(void)
{
    OpenRigSession session;

    connect(&session);
    openrig_session_request_blocks(&session);
    openrig_session_request_parameters(&session);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 2);
    assert(sent[0].command == OPENRIG_CMD_BLOCKS_GET);
    assert(sent[1].command == OPENRIG_CMD_PARAMS_GET);

    sent_count = 0;
    tick_range(&session, 1010, 60000, 10);
    assert(sent_count == 0);
}

static void test_parameter_edits_coalesce_and_rate_limit(void)
{
    OpenRigSession session;

    connect(&session);
    openrig_session_set_parameter(&session, 14, 20);
    openrig_session_set_parameter(&session, 14, 30);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_SET_PARAM);
    assert(sent[0].payload[0] == 14 && sent[0].payload[1] == 30);

    sent_count = 0;
    openrig_session_set_parameter(&session, 14, 50);
    openrig_session_tick(&session, 1005, capture_send, NULL);
    assert(sent_count == 0);
    openrig_session_tick(&session, 1010, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].payload[1] == 50);
}

static void test_block_edits_use_current_state_and_final_value(void)
{
    OpenRigSession session;

    connect(&session);
    feed_blocks(&session);
    openrig_session_toggle_block_enabled(&session, 0);
    openrig_session_toggle_block_enabled(&session, 0);
    openrig_session_set_block_parameter(&session, 0, 1, 25);
    openrig_session_set_block_parameter(&session, 0, 1, 55);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_BLOCK_SET_ENABLE);
    assert(sent[0].payload[0] == 0 && sent[0].payload[1] == 1);
    assert((session.protocol.block[0].flags & 1U) != 0);

    openrig_session_tick(&session, 1010, capture_send, NULL);
    assert(sent_count == 2);
    assert(sent[1].command == OPENRIG_CMD_BLOCK_SET_PARAM);
    assert(sent[1].payload[0] == 0 && sent[1].payload[1] == 1 &&
           sent[1].payload[2] == 55);
}

static void test_preset_switch_cancels_pending_edits(void)
{
    OpenRigSession session;

    connect(&session);
    openrig_session_set_parameter(&session, 14, 95);
    openrig_session_select_preset(&session, 1);
    openrig_session_tick(&session, 1000, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_SELECT_PRESET);
    assert(sent[0].payload[0] == 1);
    assert(!session.parameter_pending[14]);
}

static void connect_editor(OpenRigSession* session)
{
    static const uint8_t hello_reply[] = { 1, 0, 1, 1, 3, 83, 16, 3, 14, 0x3F, 0, 1 };

    openrig_session_init(session);
    openrig_session_set_role(session, OPENRIG_EDITOR_ROLE);
    sent_count = 0;
    openrig_session_tick(session, 0, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_HELLO);
    assert(sent[0].payload[2] == OPENRIG_EDITOR_ROLE);

    feed(session, OPENRIG_CMD_HELLO_REPLY, hello_reply, sizeof(hello_reply));
    assert(session->hello_status == OPENRIG_HELLO_OK);
    assert(session->protocol.role == OPENRIG_EDITOR_ROLE);
    assert(session->protocol.firmware_patch == 83);

    // The first tick after the reply asks for the presets, for the private dump of the preset
    // (0x73, only an editor gets it) and starts the editor keep-alive.
    sent_count = 0;
    openrig_session_tick(session, 100, capture_send, NULL);
    assert(sent_count == 3);
    assert(sent[0].command == OPENRIG_CMD_PRESETS_GET);
    assert(sent[1].command == OPENRIG_CMD_FX_GET_STATE);
    assert(sent[2].command == OPENRIG_CMD_PING);
    sent_count = 0;
}

static void test_editor_role_announces_and_pings(void)
{
    OpenRigSession session;
    size_t pings = 0;

    connect_editor(&session);

    // The pedal drops an editor that has not pinged for 4 s.
    tick_range(&session, 100, 6100, 10);
    for (size_t index = 0; index < sent_count; index++)
    {
        assert(sent[index].command == OPENRIG_CMD_PING);
        pings++;
    }
    assert(pings == 3);                // 1600, 3100, 4600
    assert(session.ping_count == 4);   // and the one at 100
}

static void test_request_is_sent_and_matched(void)
{
    OpenRigSession session;
    uint8_t reply_payload[600];
    size_t reply_length = 0;
    uint8_t error_code = 0;
    const uint8_t* data;

    memset(reply_payload, 7, sizeof(reply_payload));
    connect_editor(&session);

    assert(openrig_session_request(&session, 0x33, NULL, 0, 0x73, 1000) == 1);
    assert(openrig_session_request(&session, 0x33, NULL, 0, 0x73, 1000) == 0);    // one at a time
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_PENDING);

    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == 0x33);
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_SENT);

    // 0x73 is a private dump the protocol parser ignores: the request still has to see it.
    feed(&session, 0x73, reply_payload, sizeof(reply_payload));
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_DONE);
    data = openrig_session_request_reply(&session, &reply_length, &error_code);
    assert(data != NULL);
    assert(reply_length == sizeof(reply_payload) + 6);
    assert(data[0] == 0xF0 && data[4] == 0x73 && data[7] == 7);
    assert(error_code == 0);

    openrig_session_request_clear(&session);
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_IDLE);
}

static void test_request_refusal_and_timeout(void)
{
    OpenRigSession session;
    uint8_t refusal[2] = { 0x54, 2 };
    size_t reply_length = 1;
    uint8_t error_code = 0;

    connect_editor(&session);

    assert(openrig_session_request(&session, 0x54, NULL, 0, 0x76, 1000) == 1);
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    feed(&session, OPENRIG_CMD_ERROR, refusal, sizeof(refusal));
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_REFUSED);
    assert(openrig_session_request_reply(&session, &reply_length, &error_code) == NULL);
    assert(reply_length == 0);
    assert(error_code == 2);
    openrig_session_request_clear(&session);

    assert(openrig_session_request(&session, 0x33, NULL, 0, 0x73, 500) == 1);
    sent_count = 0;
    openrig_session_tick(&session, 300, capture_send, NULL);
    assert(sent_count == 1);
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_SENT);
    openrig_session_tick(&session, 799, capture_send, NULL);
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_SENT);
    openrig_session_tick(&session, 800, capture_send, NULL);
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_TIMEOUT);
    openrig_session_request_clear(&session);
}

static void test_request_rejects_bad_input(void)
{
    OpenRigSession session;
    OpenRigSession idle;
    uint8_t too_long[OPENRIG_SESSION_REQUEST_MAX + 1] = { 0 };
    uint8_t not_seven_bit[2] = { 3, 0x80 };

    connect_editor(&session);
    assert(openrig_session_request(&session, 0x35, too_long, sizeof(too_long), 0x75, 1000) == 0);
    assert(openrig_session_request(&session, 0x35, not_seven_bit, sizeof(not_seven_bit), 0x75, 1000) == 0);
    assert(openrig_session_request(&session, 0x80, NULL, 0, 0x75, 1000) == 0);
    assert(openrig_session_request(&session, 0x35, NULL, 1, 0x75, 1000) == 0);
    assert(openrig_session_request_state(&session) == OPENRIG_REQUEST_IDLE);

    openrig_session_init(&idle);
    assert(openrig_session_request(&idle, 0x33, NULL, 0, 0x73, 1000) == 0);    // not connected
}

static void test_editor_refreshes_after_a_preset_change(void)
{
    OpenRigSession session;
    uint8_t pedal_slot = 2;

    connect_editor(&session);

    openrig_session_select_preset(&session, 1);
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert(sent_count == 1);
    assert(sent[0].command == OPENRIG_CMD_SELECT_PRESET);
    assert(!session.protocol.blocks_known);

    // Nothing until the pedal has finished switching (~75-140 ms).
    openrig_session_tick(&session, 390, capture_send, NULL);
    assert(sent_count == 1);
    openrig_session_tick(&session, 400, capture_send, NULL);
    assert(sent_count == 4);
    assert(sent[1].command == OPENRIG_CMD_BLOCKS_GET);
    assert(sent[2].command == OPENRIG_CMD_PARAMS_GET);
    assert(sent[3].command == OPENRIG_CMD_CHAIN_GET);

    // A preset chosen on the pedal refreshes at once.
    sent_count = 0;
    feed(&session, OPENRIG_CMD_PRESET, &pedal_slot, 1);
    assert(session.protocol.active_slot == 2);
    openrig_session_tick(&session, 407, capture_send, NULL);
    assert(sent_count == 3);
    assert(sent[0].command == OPENRIG_CMD_BLOCKS_GET);
    assert(sent[1].command == OPENRIG_CMD_PARAMS_GET);
    assert(sent[2].command == OPENRIG_CMD_CHAIN_GET);
}

static void feed_chain(OpenRigSession* session)
{
    uint8_t chain[2 + (OPENRIG_BLOCK_COUNT * 2) + 9];
    size_t offset = 0;

    chain[offset++] = 3;
    chain[offset++] = OPENRIG_BLOCK_COUNT;
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
        chain[offset++] = (uint8_t)((index + 1) % OPENRIG_BLOCK_COUNT);      // order: 1, 2, ... 13, 0
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
        chain[offset++] = (index < 7) ? 0 : 1;                               // lanes by block id
    chain[offset++] = 1;    // split enabled
    chain[offset++] = 1;    // crossover
    chain[offset++] = 40;   // crossover frequency
    chain[offset++] = 96;   // level A (0 dB)
    chain[offset++] = 80;   // level B
    chain[offset++] = 64;   // pan A (centre)
    chain[offset++] = 20;   // pan B
    chain[offset++] = 1;    // invert the phase of path B
    chain[offset++] = 70;   // blend
    feed(session, OPENRIG_CMD_CHAIN, chain, offset);
}

static void test_chain_split_looper_and_tempo(void)
{
    OpenRigSession session;
    uint8_t split[9] = { 0, 0, 40, 96, 96, 64, 64, 0, 64 };
    uint8_t lanes[OPENRIG_BLOCK_COUNT] = { 0 };
    uint8_t looper[15] = { 1, 30, 0, 0, 100, 0, 4, 1, 90, 0, 20, 2, 70, 0, 15 };
    uint8_t meters[2] = { 100, 110 };

    connect_editor(&session);
    assert(!session.protocol.chain_known);
    feed_chain(&session);
    assert(session.protocol.chain_known);
    assert(session.protocol.chain_order[0] == 1);
    assert(session.protocol.chain_order[13] == 0);
    assert(session.protocol.chain_lane[6] == 0 && session.protocol.chain_lane[7] == 1);
    assert(session.protocol.split_enabled && (session.protocol.split_type == 1));
    assert((session.protocol.split_flags == 1) && (session.protocol.split_blend == 70));

    feed(&session, OPENRIG_CMD_METERS, meters, sizeof(meters));
    assert(session.protocol.meters_known && (session.protocol.meter_in == 100));

    feed(&session, OPENRIG_CMD_LOOPER_STATE, looper, sizeof(looper));
    assert(session.protocol.looper_known && (session.protocol.looper_selected == 1));
    assert(session.protocol.looper_memory == 30);
    assert((session.protocol.looper_state[0] == 0) && (session.protocol.looper_level[0] == 100));
    assert(session.protocol.looper_length[0] == 512);
    assert((session.protocol.looper_state[2] == 2) && (session.protocol.looper_length[2] == 1920));

    // The split and the lanes go out together, and the chain is read again afterwards.
    memcpy(lanes, session.protocol.chain_lane, sizeof(lanes));
    lanes[7] = 2;
    openrig_session_set_split(&session, split, lanes);
    assert(!session.protocol.split_enabled && (session.protocol.chain_lane[7] == 2));
    sent_count = 0;
    openrig_session_tick(&session, 500, capture_send, NULL);
    assert(sent_count == 1);
    assert((sent[0].command == OPENRIG_CMD_SPLIT) && (sent[0].length == (9 + OPENRIG_BLOCK_COUNT)));
    assert((sent[0].payload[0] == 0) && (sent[0].payload[9 + 7] == 2));
    sent_count = 0;
    openrig_session_tick(&session, 501, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_CHAIN_GET));

    // Looper: op 2 without arguments, op 5 with the loop and its level.
    sent_count = 0;
    openrig_session_looper(&session, 2, 0, 0, 1);
    openrig_session_tick(&session, 510, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_LOOPER));
    assert((sent[0].length == 1) && (sent[0].payload[0] == 2));
    sent_count = 0;
    openrig_session_looper(&session, 5, 1, 64, 3);
    openrig_session_tick(&session, 520, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].length == 3));
    assert((sent[0].payload[0] == 5) && (sent[0].payload[1] == 1) && (sent[0].payload[2] == 64));

    // BPM 120.0, then two taps at least 160 ms apart.
    sent_count = 0;
    openrig_session_set_bpm(&session, 1200);
    openrig_session_tap(&session);
    openrig_session_tap(&session);
    openrig_session_tick(&session, 600, capture_send, NULL);
    assert(sent_count == 2);
    assert((sent[0].command == OPENRIG_CMD_TEMPO) && (sent[0].length == 3));
    assert((sent[0].payload[0] == 0) && (sent[0].payload[1] == 9) && (sent[0].payload[2] == 48));
    assert((sent[1].command == OPENRIG_CMD_TEMPO) && (sent[1].length == 1) && (sent[1].payload[0] == 1));
    sent_count = 0;
    openrig_session_tick(&session, 759, capture_send, NULL);
    assert(sent_count == 0);
    openrig_session_tick(&session, 760, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].payload[0] == 1));
}

static void test_state_dump_spectrum_and_division(void)
{
    OpenRigSession session;
    uint8_t dump[OPENRIG_STATE_PREFIX_LENGTH + 10];
    uint8_t spectrum[1 + (2 * OPENRIG_SPECTRUM_BANDS)];

    memset(dump, 0, sizeof(dump));
    dump[OPENRIG_STATE_DIVISION_OFFSET + 1] = 3;      // block 1 follows an eighth
    dump[OPENRIG_STATE_BPM_OFFSET] = 9;                // 120.0 BPM
    dump[OPENRIG_STATE_BPM_OFFSET + 1] = 48;
    connect_editor(&session);
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert(session.protocol.state_known);
    assert(session.protocol.tempo_div[1] == 3);
    assert(session.protocol.pedal_bpm_x10 == 1200);

    // The beat division of block 5 on the live preset: TEMPO op 2.
    sent_count = 0;
    openrig_session_set_block_division(&session, 5, 1);
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert(sent_count == 2);        // the chain (the dump asked for it) and the tempo
    assert(sent[0].command == OPENRIG_CMD_CHAIN_GET);
    assert((sent[1].command == OPENRIG_CMD_TEMPO) && (sent[1].length == 4));
    assert((sent[1].payload[0] == 2) && (sent[1].payload[1] == 0x7F));
    assert((sent[1].payload[2] == 5) && (sent[1].payload[3] == 1));
    assert(session.protocol.tempo_div[5] == 1);

    // Spectrum: asked once, kept alive every second, stopped with 0x7F.
    spectrum[0] = 5;
    for (uint8_t index = 0; index < OPENRIG_SPECTRUM_BANDS; index++)
    {
        spectrum[1 + index] = index;
        spectrum[1 + OPENRIG_SPECTRUM_BANDS + index] = (uint8_t)(127 - index);
    }
    feed(&session, OPENRIG_CMD_SPECTRUM, spectrum, sizeof(spectrum));
    assert((session.protocol.spectrum_block == 5) && (session.protocol.spectrum_count == 1));
    assert((session.protocol.spectrum_in[10] == 10) && (session.protocol.spectrum_out[10] == 117));

    sent_count = 0;
    openrig_session_request_spectrum(&session, 5);
    openrig_session_tick(&session, 210, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_SPECTRUM_GET));
    assert(sent[0].payload[0] == 5);
    sent_count = 0;
    openrig_session_tick(&session, 1209, capture_send, NULL);
    assert(sent_count == 0);
    openrig_session_tick(&session, 1210, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].payload[0] == 5));
    sent_count = 0;
    openrig_session_request_spectrum(&session, OPENRIG_SPECTRUM_OFF);
    openrig_session_tick(&session, 1220, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].payload[0] == 0x7F));
    sent_count = 0;
    openrig_session_tick(&session, 1599, capture_send, NULL);     // before the next keep-alive ping
    assert(sent_count == 0);
}

static void test_type_switch_and_reorder(void)
{
    OpenRigSession session;
    uint8_t answer[3] = { 1, 25, 0 };

    connect_editor(&session);
    feed_chain(&session);      // order 1, 2, ... 13, 0; block ids 0-6 are PRE, 7-13 are path A

    // Block 1 sits first: moving it later swaps it with block 2, the next block of its lane.
    assert(session.protocol.chain_order[0] == 1);
    openrig_session_move_block(&session, 1, 1);
    assert((session.protocol.chain_order[0] == 2) && (session.protocol.chain_order[1] == 1));
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert(sent_count == 1);      // the new order; the chain is read again on the next tick
    assert((sent[0].command == OPENRIG_CMD_SET_ORDER) && (sent[0].length == OPENRIG_BLOCK_COUNT));
    assert((sent[0].payload[0] == 2) && (sent[0].payload[1] == 1) && (sent[0].payload[13] == 0));
    sent_count = 0;
    openrig_session_tick(&session, 201, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_CHAIN_GET));

    // Block 13 is the last of path A: nothing later shares its lane.
    openrig_session_move_block(&session, 13, 1);
    assert(session.protocol.chain_order[12] == 13);
    sent_count = 0;
    openrig_session_tick(&session, 205, capture_send, NULL);
    assert(sent_count == 0);

    // Type switch of block 1 to Drive: Klon ((3 << 3) | 1); the pedal answers 0x1C.
    openrig_session_set_block_type(&session, 1, (3 << 3) | 1);
    sent_count = 0;
    openrig_session_tick(&session, 210, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_SET_BLOCK_TYPE) && (sent[0].length == 2));
    assert((sent[0].payload[0] == 1) && (sent[0].payload[1] == 25));
    feed(&session, OPENRIG_CMD_TYPE_RESULT, answer, sizeof(answer));
    assert((session.protocol.type_result_status == 0) && (session.protocol.type_result_block == 1));
    sent_count = 0;
    openrig_session_tick(&session, 220, capture_send, NULL);
    assert(sent_count == 2);      // the block record and the chain again
    assert(sent[0].command == OPENRIG_CMD_BLOCKS_GET);
    assert(sent[1].command == OPENRIG_CMD_CHAIN_GET);
}

static void test_preset_rename_and_save(void)
{
    OpenRigSession session;
    uint8_t name_ack[2] = { 3, 0 };
    uint8_t save_ack[2] = { 3, 0 };

    connect_editor(&session);

    // Rename: the slot, the length of the name and the name itself.
    openrig_session_set_preset_name(&session, 3, "Cream Lead");
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_PRESET_SET_NAME));
    assert((sent[0].length == 12) && (sent[0].payload[0] == 3) && (sent[0].payload[1] == 10));
    assert(memcmp(&sent[0].payload[2], "Cream Lead", 10) == 0);

    // The pedal answers with the name ack.
    feed(&session, OPENRIG_CMD_NAME_ACK, name_ack, sizeof(name_ack));
    assert((session.protocol.name_ack_slot == 3) && (session.protocol.name_ack_status == 0));
    assert(session.protocol.name_ack_count == 1);

    // A name with characters the pedal does not take never leaves the board.
    openrig_session_set_preset_name(&session, 3, "Bad\tName");
    sent_count = 0;
    openrig_session_tick(&session, 210, capture_send, NULL);
    assert(sent_count == 0);

    // Save: the slot of the pedal that takes the live preset.
    openrig_session_save_preset(&session, 3);
    sent_count = 0;
    openrig_session_tick(&session, 220, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_SAVE_PARAMS) && (sent[0].length == 1));
    assert(sent[0].payload[0] == 3);
    feed(&session, OPENRIG_CMD_SAVE_ACK, save_ack, sizeof(save_ack));
    assert((session.protocol.save_ack_slot == 3) && (session.protocol.save_ack_status == 0));
    assert(session.protocol.save_ack_count == 1);
}

static void test_cab_mic_autosave_and_state(void)
{
    OpenRigSession session;
    uint8_t mic[OPENRIG_CAB_MIC_LENGTH] = { 1, 64, 1, 48, 2, 32, 0, 96, 64, 1, 20, 3 };
    uint8_t autosave[5] = { 1, 0x03, 0x00, 0x00, 1 };
    uint8_t dump[OPENRIG_STATE_PREFIX_LENGTH];

    connect_editor(&session);

    // The mic setup of a cab unit: the unit and its 12 bytes.
    openrig_session_set_cab_mic(&session, 1, mic);
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_CAB_MIC) && (sent[0].length == 13));
    assert((sent[0].payload[0] == 1) && (sent[0].payload[1] == 1) && (sent[0].payload[12] == 3));

    // The pedal's own auto-save: read it, then turn it off.
    openrig_session_request_autosave(&session);
    sent_count = 0;
    openrig_session_tick(&session, 210, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_AUTOSAVE_GET));
    openrig_session_set_autosave(&session, 0);
    sent_count = 0;
    openrig_session_tick(&session, 220, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_AUTOSAVE_SET) &&
           (sent[0].payload[0] == 0));
    feed(&session, OPENRIG_CMD_AUTOSAVE_STATE, autosave, sizeof(autosave));
    assert(session.protocol.autosave_known && session.protocol.autosave_enabled);
    assert(session.protocol.autosave_mask[0] == 3);

    // The live preset's dump carries the mic setup of the two cab units.
    memset(dump, 0, sizeof(dump));
    dump[OPENRIG_STATE_CAB_MIC_OFFSET] = 7;
    dump[OPENRIG_STATE_CAB_MIC_OFFSET + OPENRIG_CAB_MIC_LENGTH] = 5;
    openrig_session_request_fx_state(&session);
    sent_count = 0;
    openrig_session_tick(&session, 230, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_FX_GET_STATE));
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert(session.protocol.state_known && (session.protocol.state_count == 1));
    assert((session.protocol.cab_mic[0][0] == 7) && (session.protocol.cab_mic[1][0] == 5));
}

static void test_knob_map(void)
{
    OpenRigSession session;
    uint8_t map[OPENRIG_KNOB_MAP_LENGTH];
    uint8_t dump[OPENRIG_STATE_PREFIX_LENGTH];

    connect_editor(&session);

    // The knob map of the live preset: the target byte and the 16 bytes of the map.
    for (uint8_t index = 0; index < OPENRIG_KNOB_MAP_LENGTH; index++)
        map[index] = (uint8_t)(index + 1);
    openrig_session_set_knob_map(&session, map);
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_KNOB_SET_MAP));
    assert((sent[0].length == 17) && (sent[0].payload[0] == 0x7F));
    assert((sent[0].payload[1] == 1) && (sent[0].payload[16] == 16));

    // The dump carries the map: 12 bytes for Bass/Mid/Treble and 4 for the Main knob.
    memset(dump, 0, sizeof(dump));
    dump[OPENRIG_STATE_KNOB_MAP_OFFSET] = 7;
    dump[OPENRIG_STATE_KNOB_MAIN_OFFSET] = 9;
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert((session.protocol.knob_map[0] == 7) && (session.protocol.knob_map[12] == 9));
    // The bytes around the map are the EQ level and flags: they must not leak into it.
    dump[OPENRIG_STATE_KNOB_MAP_OFFSET - 1] = 0x55;
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert(session.protocol.knob_map[0] == 7);
    // A dump means the pedal changed something: the chain (which carries the split) is asked for.
    assert(session.chain_get_pending == 1);
    session.chain_get_pending = 0;

    // The dump also carries the blocks: the pedal's own edits arrive this way.
    dump[3] = OPENRIG_BLOCK_COUNT;                        // the number of blocks
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
        dump[4 + index] = (uint8_t)(OPENRIG_BLOCK_COUNT - 1 - index);   // the chain order
    dump[4 + OPENRIG_BLOCK_COUNT + (5 * 6)] = 1;       // block 5 is on
    dump[4 + OPENRIG_BLOCK_COUNT + (5 * 6) + 1] = 0x19;// (category 3 << 3) | model 1
    dump[4 + OPENRIG_BLOCK_COUNT + (5 * 6) + 2] = 42;  // and its first parameter
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert(session.protocol.blocks_known);
    assert((session.protocol.block[5].flags & 1U) == 1);
    assert((session.protocol.block[5].category == 3) && (session.protocol.block[5].model == 1));
    assert(session.protocol.block[5].parameter[0] == 42);
    // The records belong to the block ids, not to the chain order.
    assert(session.protocol.chain_order[0] == OPENRIG_BLOCK_COUNT - 1);
    assert((session.protocol.block[0].flags & 1U) == 0);
    assert(session.protocol.block[0].parameter[0] == 0);

    // A classic block (no category in its model byte) keeps the effect it was born with.
    dump[4 + OPENRIG_BLOCK_COUNT + (2 * 6) + 1] = 2;   // block 2 with the model byte 2 (RAT)
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert((session.protocol.block[2].category == 3) && (session.protocol.block[2].model == 2));
}

static void test_copy_and_clear_slot(void)
{
    OpenRigSession session;
    uint8_t dump[339];            // the real size of a stored preset (333 bytes of payload)

    connect_editor(&session);

    // A copy: read the stored preset of a slot, then write it into the other one.
    openrig_session_copy_slot(&session, 2, 5);
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert((sent_count == 1) && (sent[0].command == OPENRIG_CMD_SLOT_GET_STATE));
    assert((sent[0].length == 1) && (sent[0].payload[0] == 2));

    memset(dump, 0, sizeof(dump));
    dump[0] = 2;                              // the slot that was read
    dump[3] = OPENRIG_BLOCK_COUNT;
    dump[326] = 64;                           // the gain of the stored preset
    feed(&session, OPENRIG_CMD_SLOT_STATE, dump, sizeof(dump));
    sent_count = 0;
    openrig_session_tick(&session, 210, capture_send, NULL);
    assert(sent_count == 2);        // the slot write and the first advanced command
    assert((sent[0].command == OPENRIG_CMD_SLOT_SET_STATE) && (sent[0].length == 153));
    assert((sent[0].payload[0] == 5) && (sent[0].payload[1] == 64));   // the gain came from the right place
    assert((sent[1].command == OPENRIG_CMD_FX_SET_EQ) && (sent[1].length == 35));

    // Empty a slot.
    openrig_session_clear_slot(&session, 7);
    sent_count = 0;
    openrig_session_tick(&session, 220, capture_send, NULL);
    assert(sent_count == 3);        // the names, the next advanced command and the clear
    assert((sent[0].command == OPENRIG_CMD_PRESETS_GET) &&
           (sent[1].command == OPENRIG_CMD_MTAP_SET) &&
           (sent[2].command == OPENRIG_CMD_SLOT_CLEAR));
    assert((sent[2].length == 1) && (sent[2].payload[0] == 7));
}

static void test_swap_slots(void)
{
    OpenRigSession session;
    uint8_t dump[339];            // el tamaño real de un preset guardado
    uint8_t presets[2 + 16 * 2 + 12];
    size_t offset = 0;
    uint32_t now = 300;
    uint8_t writes = 0;
    uint8_t names = 0;

    connect_editor(&session);

    // Los nombres de los dos slots, para que el intercambio también los cambie.
    presets[offset++] = 3;
    presets[offset++] = 16;
    for (uint8_t slot = 0; slot < 16; slot++)
    {
        presets[offset++] = 1;
        if (slot == 2)
        {
            presets[offset++] = 5;
            memcpy(&presets[offset], "Clean", 5);
            offset += 5;
        }
        else if (slot == 5)
        {
            presets[offset++] = 5;
            memcpy(&presets[offset], "Dirty", 5);
            offset += 5;
        }
        else
        {
            presets[offset++] = 0;
        }
    }
    feed(&session, OPENRIG_CMD_PRESETS, presets, offset);
    assert(session.protocol.presets_known);

    openrig_session_swap_slots(&session, 2, 5);

    // Se contesta a cada lectura con el volcado del slot pedido: cada uno guarda su ganancia.
    for (uint8_t step = 0; (step < 80) && !((writes == 2) && (names == 2)); step++)
    {
        sent_count = 0;
        openrig_session_tick(&session, ++now, capture_send, NULL);
        for (size_t index = 0; index < sent_count; index++)
        {
            if (sent[index].command == OPENRIG_CMD_SLOT_GET_STATE)
            {
                const uint8_t slot = sent[index].payload[0];

                memset(dump, 0, sizeof(dump));
                dump[0] = slot;
                dump[3] = OPENRIG_BLOCK_COUNT;
                dump[326] = (slot == 2) ? 40 : 90;
                feed(&session, OPENRIG_CMD_SLOT_STATE, dump, sizeof(dump));
            }
            else if (sent[index].command == OPENRIG_CMD_SLOT_SET_STATE)
            {
                assert(sent[index].length == 153);
                if (writes == 0)
                {
                    assert((sent[index].payload[0] == 5) && (sent[index].payload[1] == 40));   // el 2, en el 5
                }
                else
                {
                    assert(sent[index].payload[0] == 2);                                       // el 5, en el 2
                    assert(sent[index].payload[1] == 90);
                }
                writes++;
            }
            else if (sent[index].command == OPENRIG_CMD_PRESET_SET_NAME)
            {
                if (names == 0)
                {
                    assert((sent[index].payload[0] == 5) && (sent[index].payload[1] == 5));
                    assert(memcmp(&sent[index].payload[2], "Clean", 5) == 0);
                }
                else
                {
                    assert((sent[index].payload[0] == 2) && (sent[index].payload[1] == 5));
                    assert(memcmp(&sent[index].payload[2], "Dirty", 5) == 0);
                }
                names++;
            }
        }
    }

    assert(writes == 2);
    assert(names == 2);
}

static void test_snapshot_restore_and_saved(void)
{
    static OpenRigSnapshot shot;
    static OpenRigSnapshot saved;
    OpenRigSession session;
    uint8_t dump[OPENRIG_STATE_FIXED_LENGTH + 2 + 7];
    uint32_t now = 400;
    uint8_t got_order = 0, got_split = 0, got_mic = 0, got_eq = 0, got_mtap = 0;
    uint8_t got_dyneq = 0, got_cut = 0, got_nam = 0, got_tone = 0, got_tempo = 0;

    connect_editor(&session);

    // Un volcado vivo con valores reconocibles.
    memset(dump, 0, sizeof(dump));
    dump[3] = OPENRIG_BLOCK_COUNT;
    for (uint8_t index = 0; index < OPENRIG_BLOCK_COUNT; index++)
        dump[4 + index] = (uint8_t)(OPENRIG_BLOCK_COUNT - 1 - index);
    dump[18 + (5 * 6)] = 1;                             // el bloque 5, en ON
    dump[18 + (5 * 6) + 1] = (uint8_t)((3 << 3) | 1);   // Drive, modelo 1
    dump[18 + (5 * 6) + 2] = 42;
    dump[OPENRIG_STATE_EQ_EXT_OFFSET] = 7;
    dump[OPENRIG_STATE_FX_TONE_OFFSET] = 11;
    dump[OPENRIG_STATE_DIVISION_OFFSET] = 3;
    feed(&session, OPENRIG_CMD_FX_STATE, dump, OPENRIG_STATE_FIXED_LENGTH + 2);
    assert(session.protocol.state_known);

    openrig_session_capture(&session, &shot);
    assert(shot.blocks[5][0] == 1);
    assert(shot.blocks[5][1] == 0x19);
    assert(shot.blocks[5][2] == 42);
    assert(shot.chain_order[0] == (OPENRIG_BLOCK_COUNT - 1));
    assert((shot.eq_ext[0] == 7) && (shot.fx_tone[0] == 11) && (shot.tempo_div[0] == 3));

    // Se cambia la foto y se reescribe el estado con ella.
    shot.eq_ext[0] = 33;
    shot.fx_tone[0] = 77;
    shot.tempo_div[0] = 5;
    shot.split[8] = 90;
    assert(openrig_session_restore(&session, &shot) == 1);
    assert(openrig_session_restoring(&session) == 1);

    for (uint8_t step = 0; (step < 80) && openrig_session_restoring(&session); step++)
    {
        sent_count = 0;
        openrig_session_tick(&session, ++now, capture_send, NULL);
        for (size_t index = 0; index < sent_count; index++)
        {
            switch (sent[index].command)
            {
                case OPENRIG_CMD_SET_ORDER:
                    assert((sent[index].length == OPENRIG_BLOCK_COUNT) &&
                           (sent[index].payload[0] == shot.chain_order[0]));
                    got_order = 1;
                    break;

                case OPENRIG_CMD_SPLIT:
                    assert((sent[index].length == 9 + OPENRIG_BLOCK_COUNT) && (sent[index].payload[8] == 90));
                    got_split = 1;
                    break;

                case OPENRIG_CMD_CAB_MIC:
                    assert(sent[index].length == (1 + OPENRIG_CAB_MIC_LENGTH));
                    got_mic++;
                    break;

                case OPENRIG_CMD_FX_SET_EQ:
                    assert((sent[index].length == 36) && (sent[index].payload[1] == 33));
                    got_eq = 1;
                    break;

                case OPENRIG_CMD_MTAP_SET:
                    assert(sent[index].length == 24);
                    got_mtap++;
                    break;

                case OPENRIG_CMD_DYNEQ_SET:
                    assert(sent[index].length == 33);
                    got_dyneq = 1;
                    break;

                case OPENRIG_CMD_EQ_CUT_SET:
                    assert(sent[index].length == 5);
                    got_cut++;
                    break;

                case OPENRIG_CMD_NAM_CAL_SET:
                    got_nam = 1;
                    break;

                case OPENRIG_CMD_FX_SET_TONE:
                    assert((sent[index].length == 9) && (sent[index].payload[1] == 77));
                    got_tone = 1;
                    break;

                case OPENRIG_CMD_TEMPO:
                    assert((sent[index].length == 16) && (sent[index].payload[0] == 3) &&
                           (sent[index].payload[2] == 5));
                    got_tempo = 1;
                    break;

                default:
                    break;
            }
        }
    }
    assert(!openrig_session_restoring(&session));
    assert(got_order && got_split && (got_mic == 2) && got_eq && (got_mtap == 2) && got_dyneq &&
           (got_cut == 3) && got_nam && got_tone && got_tempo);

    // El preset guardado: se pide y se saca del volcado 0x63, con sus siete escalares al final.
    openrig_session_read_saved(&session, 3);
    sent_count = 0;
    openrig_session_tick(&session, ++now, capture_send, NULL);
    {
        uint8_t asked = 0;

        // Puede haber más tráfico en el mismo tic (la reescritura pide el estado al terminar).
        for (size_t index = 0; index < sent_count; index++)
        {
            if ((sent[index].command == OPENRIG_CMD_SLOT_GET_STATE) && (sent[index].payload[0] == 3))
                asked = 1;
        }
        assert(asked);
    }
    dump[0] = 3;
    for (uint8_t index = 0; index < 7; index++)
        dump[OPENRIG_STATE_FIXED_LENGTH + 2 + index] = (uint8_t)(60 + index);
    feed(&session, OPENRIG_CMD_SLOT_STATE, dump, sizeof(dump));
    assert(openrig_session_saved(&session, 3, &saved) == 1);
    assert(saved.scalars[0] == 60);
    assert(saved.blocks[5][1] == 0x19);
    assert(openrig_session_saved(&session, 4, &saved) == 0);
}

static void test_fx_tone(void)
{
    OpenRigSession session;
    uint8_t tone[8] = { 10, 120, 0, 127, 0, 5, 0, 0 };
    uint8_t dump[340];

    connect_editor(&session);

    // The tone comes with the dump: five bytes there and three more at the end.
    memset(dump, 0, sizeof(dump));
    dump[OPENRIG_STATE_FX_TONE_OFFSET] = 10;
    dump[OPENRIG_STATE_FX_TONE_OFFSET + 1] = 120;
    dump[OPENRIG_STATE_FX_TONE_EXT_OFFSET] = 5;
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert((session.protocol.fx_tone[0] == 10) && (session.protocol.fx_tone[1] == 120));
    assert(session.protocol.fx_tone[5] == 5);

    // Writing it: the target byte and the eight bytes.
    openrig_session_set_tone(&session, tone);
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert(sent_count == 2);        // the chain (the dump asked for it) and the tone
    assert(sent[0].command == OPENRIG_CMD_CHAIN_GET);
    assert((sent[1].command == OPENRIG_CMD_FX_SET_TONE));
    assert((sent[1].length == 9) && (sent[1].payload[0] == 0x7F));
    assert((sent[1].payload[1] == 10) && (sent[1].payload[6] == 5));
}

static void test_advanced_settings(void)
{
    OpenRigSession session;
    uint8_t dump[340];
    uint8_t payload[33];

    connect_editor(&session);

    // The advanced settings of the preset come with the dump.
    memset(dump, 0, sizeof(dump));
    dump[OPENRIG_STATE_EQ_EXT_OFFSET] = 40;
    dump[OPENRIG_STATE_MTAP_OFFSET + 3] = 9;
    dump[OPENRIG_STATE_DYNEQ_OFFSET] = 30;
    dump[OPENRIG_STATE_NAM_CAL_OFFSET] = 5;
    dump[OPENRIG_STATE_EQ_CUT_OFFSET] = 7;
    feed(&session, OPENRIG_CMD_FX_STATE, dump, sizeof(dump));
    assert(session.protocol.eq_ext[0] == 40);
    assert(session.protocol.mtap[3] == 9);
    assert(session.protocol.dyneq[0] == 30);
    assert(session.protocol.nam_cal[0] == 5);
    assert(session.protocol.eq_cut[0] == 7);

    // Writing one of them: the target byte and the setting.
    payload[0] = 0x7F;
    memset(&payload[1], 0x55, 32);
    openrig_session_send_advanced(&session, OPENRIG_CMD_FX_SET_EQ, payload, sizeof(payload));
    sent_count = 0;
    openrig_session_tick(&session, 200, capture_send, NULL);
    assert(sent_count == 2);        // the chain (the dump asked for it) and the EQ
    assert(sent[0].command == OPENRIG_CMD_CHAIN_GET);
    assert((sent[1].command == OPENRIG_CMD_FX_SET_EQ) && (sent[1].length == 33));
    assert((sent[1].payload[0] == 0x7F) && (sent[1].payload[1] == 0x55));
}

int main(void)
{
    test_hello_retries_only_until_reply();
    test_wire_is_quiet_when_idle();
    test_footswitch_steps_skip_empty_slots();
    test_pedal_preset_change_cancels_pending_select();
    test_failed_send_is_retried();
    test_tuner_keepalive_only_while_open();
    test_pedal_side_tuner_is_followed();
    test_view_requests_are_on_demand();
    test_parameter_edits_coalesce_and_rate_limit();
    test_block_edits_use_current_state_and_final_value();
    test_preset_switch_cancels_pending_edits();
    test_editor_role_announces_and_pings();
    test_request_is_sent_and_matched();
    test_request_refusal_and_timeout();
    test_request_rejects_bad_input();
    test_editor_refreshes_after_a_preset_change();
    test_chain_split_looper_and_tempo();
    test_state_dump_spectrum_and_division();
    test_type_switch_and_reorder();
    test_preset_rename_and_save();
    test_cab_mic_autosave_and_state();
    test_knob_map();
    test_copy_and_clear_slot();
    test_swap_slots();
    test_snapshot_restore_and_saved();
    test_fx_tone();
    test_advanced_settings();
    printf("openrig session tests passed\n");
    return 0;
}
