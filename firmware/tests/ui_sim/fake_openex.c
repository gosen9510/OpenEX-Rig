// Fake pedal for OpenEX (Controller mode): a made-up state behind openrig_usb.h. Edits do nothing.
#include <string.h>

#include "openrig_router.h"
#include "openrig_trace.h"
#include "openrig_usb.h"
#include "sim.h"

static void block(OpenRigStatus* s, int id, uint8_t category, uint8_t model, uint8_t on)
{
    s->block[id].id = (uint8_t)id;
    s->block[id].flags = on;
    s->block[id].category = category;
    s->block[id].model = model;
    for (int i = 0; i < OPENRIG_BLOCK_PARAMETER_COUNT; i++)
        s->block[id].parameter[i] = (uint8_t)(40 + 20 * i);
    s->meter_block[id] = on ? (uint8_t)(50 + 5 * id) : 0;
}

uint8_t openrig_usb_get_status(OpenRigStatus* s)
{
    static const char* const NAMES[] = { "Clean Chime", "Edge Crunch", "Plexi Lead", "Ambient Wash",
                                         "Country Comp", "Metal Rhythm", "Funk Wah", "Shoegaze" };
    memset(s, 0, sizeof(*s));
    if (!sim_pedal)
        return 1;

    s->connected = 1;
    s->usb_state = 1;
    s->hello_status = OPENRIG_HELLO_OK;
    s->role_granted = OPENRIG_EDITOR_ROLE;
    s->firmware_major = 1;
    s->firmware_minor = 3;
    s->firmware_patch = 83;
    openrig_caps_from_hello(&s->caps, 1, 3, 83, 0x3F, OPENRIG_PRESET_COUNT);

    s->presets_known = 1;
    for (int i = 0; i < 8; i++)
    {
        s->preset[i].flags = 1;
        strcpy(s->preset[i].name, NAMES[i]);
    }
    strcpy(s->preset_name, NAMES[0]);

    s->blocks_known = 1;
    block(s, 0, 1, 0, 1);       // gate
    block(s, 1, 2, 0, 1);       // compressor
    block(s, 2, 3, 0, 0);       // drive
    block(s, 3, 32, 0, 1);      // amp 1
    block(s, 4, 32, 1, 0);      // amp 2
    block(s, 5, 4, 6, 1);       // parametric EQ
    block(s, 6, 6, 0, 0);       // mod 1
    block(s, 7, 7, 0, 0);       // mod 2
    block(s, 8, 9, 0, 1);       // delay
    block(s, 9, 9, 6, 0);       // 4-tap delay
    block(s, 10, 10, 0, 1);     // reverb
    block(s, 11, 13, 0, 0);     // boost
    block(s, 12, 33, 0, 1);     // cab 1
    block(s, 13, 33, 1, 0);     // cab 2
    for (int i = 0; i < OPENRIG_BLOCK_COUNT; i++)
        s->chain_order[i] = (uint8_t)i;
    s->chain_known = 1;

    s->parameters_known = 1;
    for (int i = 0; i < OPENRIG_PARAMETER_COUNT; i++)
    {
        s->parameter_valid[i] = 1;
        s->parameters[i] = 64;
    }
    s->parameters[19] = 0;      // bypass off

    // Five EQ bands: frequency, gain and Q of each, then the level and the flags.
    for (int i = 0; i < 10; i++)
    {
        s->eq_ext[i * 3] = (uint8_t)(15 + 12 * i);
        s->eq_ext[i * 3 + 1] = (uint8_t)((i & 1) ? 48 : 82);
        s->eq_ext[i * 3 + 2] = 50;
    }
    s->eq_ext[30] = 64;
    s->eq_ext[31] = 0x40;

    // One 4-Tap unit, on the 4-tap delay (block 9): the block, the flags (sync), then 5 bytes per
    // tap: time (2 x 7 bits, 8192 = 100 % of Time), two bytes not used here, and the level.
    s->mtap[1] = 9;
    s->mtap[23] = 0x7F;         // the second unit is free
    for (int tap = 0; tap < 4; tap++)
    {
        const int time = 3500 * (tap + 1);
        s->mtap[3 + tap * 5] = (uint8_t)(time >> 7);
        s->mtap[4 + tap * 5] = (uint8_t)(time & 0x7F);
        s->mtap[7 + tap * 5] = (uint8_t)(110 - 22 * tap);
    }

    s->state_known = 1;
    s->pedal_bpm_x10 = 1200;
    s->meters_known = 1;
    s->meter_in = 70;
    s->meter_out = 92;
    s->meter_block_known = 1;
    s->looper_known = 1;
    s->looper_state[0] = 1;
    s->looper_level[0] = s->looper_level[1] = s->looper_level[2] = 100;
    memset(s->knob_map, 0x7F, sizeof(s->knob_map));
    s->autosave_known = 1;
    s->tuner_on = sim_tuner;
    s->tuner_active = sim_tuner;
    s->tuner_note = 45;         // A2
    s->tuner_cents = -7;
    s->tuner_locked = sim_tuner;
    s->ping_known = 1;
    s->cpu_pct = 41;
    s->temp_c = 48;
    s->booted_from_flash = 1;
    return 1;
}

void fake_openex_midi_map(void)
{
    static const OpenRigRouterEntry MAP[] = {
        { 2, 0, 20, 1, 0, 0 }, { 2, 0, 21, 1, 1, 0 }, { 2, 0, 22, 10, 0, 0 }, { 3, 0, 4, 2, 0, 0 },
    };
    openrig_router_clear();
    for (unsigned i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++)
        openrig_router_append(&MAP[i]);
}

// ---- commands to the pedal: nothing to send them to

uint8_t openrig_usb_get_router_view(OpenRigRouterView* out) { memset(out, 0, sizeof(*out)); return 0; }
uint8_t openrig_usb_ab_toggle(void) { return 0; }
uint8_t openrig_usb_restore(const OpenRigSnapshot* snapshot) { (void)snapshot; return 1; }
uint8_t openrig_usb_restoring(void) { return 0; }
uint8_t openrig_usb_saved(uint8_t slot, OpenRigSnapshot* out) { (void)slot; (void)out; return 0; }
void openrig_usb_capture(OpenRigSnapshot* out) { memset(out, 0, sizeof(*out)); }
uint8_t openrig_usb_get_spectrum(uint8_t* b, uint8_t* count, uint8_t* in, uint8_t* out)
{
    (void)b; (void)count; (void)in; (void)out;
    return 0;
}
void openrig_usb_ab_reset(void) { }
void openrig_usb_read_saved(uint8_t slot) { (void)slot; }
void openrig_usb_clear_slot(uint8_t slot) { (void)slot; }
void openrig_usb_copy_slot(uint8_t a, uint8_t b) { (void)a; (void)b; }
void openrig_usb_swap_slots(uint8_t a, uint8_t b) { (void)a; (void)b; }
void openrig_usb_looper(uint8_t op, uint8_t a, uint8_t b, uint8_t n) { (void)op; (void)a; (void)b; (void)n; }
void openrig_usb_midi_map_read(void) { }
void openrig_usb_midi_map_write(const uint8_t* e, uint8_t n) { (void)e; (void)n; }
void openrig_usb_move_block(uint8_t b, int delta) { (void)b; (void)delta; }
void openrig_usb_request_autosave(void) { }
void openrig_usb_request_blocks(void) { }
void openrig_usb_request_chain(void) { }
void openrig_usb_request_parameters(void) { }
void openrig_usb_request_spectrum(uint8_t b) { (void)b; }
void openrig_usb_request_state(void) { }
void openrig_usb_save_preset(uint8_t slot) { (void)slot; }
void openrig_usb_select_preset(uint8_t slot) { (void)slot; }
void openrig_usb_send_advanced(uint8_t c, const uint8_t* p, size_t n) { (void)c; (void)p; (void)n; }
void openrig_usb_set_autosave(uint8_t on) { (void)on; }
void openrig_usb_set_block_division(uint8_t b, uint8_t d) { (void)b; (void)d; }
void openrig_usb_set_block_enabled(uint8_t b, uint8_t on) { (void)b; (void)on; }
void openrig_usb_set_block_parameter(uint8_t b, uint8_t i, uint8_t v) { (void)b; (void)i; (void)v; }
void openrig_usb_set_block_type(uint8_t b, uint8_t t) { (void)b; (void)t; }
void openrig_usb_set_bpm(uint16_t bpm) { (void)bpm; }
void openrig_usb_set_cab_mic(uint8_t unit, const uint8_t* bytes) { (void)unit; (void)bytes; }
void openrig_usb_set_knob_map(const uint8_t* map) { (void)map; }
void openrig_usb_set_parameter(uint8_t p, uint8_t v) { (void)p; (void)v; }
void openrig_usb_set_preset_name(uint8_t slot, const char* name) { (void)slot; (void)name; }
void openrig_usb_set_split(const uint8_t* split, const uint8_t* lanes) { (void)split; (void)lanes; }
void openrig_usb_set_tone(const uint8_t* tone) { (void)tone; }
void openrig_usb_set_tuner(uint8_t on) { sim_tuner = on; }
void openrig_usb_tap(void) { }
void openrig_usb_toggle_block_enabled(uint8_t b) { (void)b; }

uint32_t openrig_midi_stack_free(void) { return 2048; }
uint32_t openrig_usb_class_stack_free(void) { return 2048; }
uint32_t openrig_usb_midi_stack_free(void) { return 2048; }
