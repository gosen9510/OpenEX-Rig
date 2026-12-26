// Fakes for Tonex Rig (Songs mode): a small library, the show (stage.h), the pedal (orl_session.h)
// and the footswitches. Enough to draw every screen; edits are not kept.
#include <stdio.h>
#include <string.h>

#include "foot.h"
#include "orl_session.h"
#include "sim.h"
#include "stage.h"

library_t lib;

static song_t s_song[3];
static setlist_t s_set[2];
static tone_t s_tone[4];

void fake_rig_init(void)
{
    static const char* const SONGS[] = { "Northern Lights", "Paper Planes", "Slow River" };
    static const char* const PARTS[] = { "Intro", "Verse", "Chorus", "Solo" };
    static const uint8_t ROLE[] = { ROLE_CLEAN, ROLE_CLEAN, ROLE_DRIVE, ROLE_LEAD };
    static const char* const TONES[] = { "Glass Clean", "Crunch 68", "Singing Lead", "Big Pad" };

    for (int i = 0; i < 4; i++)
    {
        s_tone[i].id = (uint16_t)(i + 1);
        snprintf(s_tone[i].name, sizeof(s_tone[i].name), "%s", TONES[i]);
    }
    for (int i = 0; i < 3; i++)
    {
        s_song[i].id = (uint16_t)(i + 1);
        snprintf(s_song[i].name, sizeof(s_song[i].name), "%s", SONGS[i]);
        s_song[i].bpm_x10 = (uint16_t)(960 + 120 * i);
        s_song[i].delay_div = 2;
        s_song[i].parts = 4;
        for (int p = 0; p < 4; p++)
        {
            snprintf(s_song[i].part[p].name, PART_NAME_MAX, "%s", PARTS[p]);
            s_song[i].part[p].role = ROLE[p];
        }
    }
    strcpy(s_set[0].name, "Friday night");
    s_set[0].count = 4;
    s_set[0].song[0] = 1, s_set[0].song[1] = 2, s_set[0].song[2] = 0, s_set[0].song[3] = 3;
    strcpy(s_set[1].name, "Acoustic set");
    s_set[1].count = 1;
    s_set[1].song[0] = 3;

    lib.song = s_song, lib.songs = 3;
    lib.set = s_set, lib.sets = 2;
    lib.tone = s_tone, lib.tones = 4;
    lib.role[ROLE_CLEAN] = 1, lib.role[ROLE_DRIVE] = 2, lib.role[ROLE_LEAD] = 3, lib.role[ROLE_AMBIENT] = 4;
}

song_t* lib_song(uint16_t id)
{
    for (int i = 0; i < lib.songs; i++)
        if (lib.song[i].id == id)
            return &lib.song[i];
    return NULL;
}

tone_t* lib_tone(uint16_t id)
{
    for (int i = 0; i < lib.tones; i++)
        if (lib.tone[i].id == id)
            return &lib.tone[i];
    return NULL;
}

void lib_tone_order(uint8_t at[MAX_TONES])
{
    for (int i = 0; i < lib.tones; i++)
        at[i] = (uint8_t)i;
}

// ---- the show

void stage_view(stage_view_t* out)
{
    static const struct { uint8_t type; bool on; const char *label, *sub; } BOX[SONG_BUTTONS] = {
        { BTN_TAP, false, "Tap tempo", "96 BPM" }, { BTN_TOGGLE, true, "Delay", "Analog BBD" },
        { BTN_TOGGLE, false, "Mod 2", "Chorus" },  { BTN_PART, false, "Intro", "Glass Clean" },
        { BTN_PART, true, "Verse", "Glass Clean" }, { BTN_PART, false, "Chorus", "Crunch 68" },
    };
    memset(out, 0, sizeof(*out));
    strcpy(out->title, "Northern Lights");
    strcpy(out->pos, "1 / 4");
    strcpy(out->next, "Next: Paper Planes");
    out->bpm_x10 = 960;
    for (int i = 0; i < SONG_BUTTONS; i++)
    {
        out->box[i].type = BOX[i].type;
        out->box[i].on = BOX[i].on;
        strcpy(out->box[i].label, BOX[i].label);
        strcpy(out->box[i].sub, BOX[i].sub);
    }
}

void stage_chain(stage_chain_t* out)
{
    static const struct { uint8_t block, cat, model; bool on; const char* name; } FX[] = {
        { 1, FX_COMP, 0, true, "Opto Comp" },     { 2, FX_DRIVE, 0, false, "TS808 Overdrive" },
        { 8, FX_DELAY, 0, true, "Analog BBD" },   { 10, FX_REVERB, 0, true, "Hall Reverb" },
    };
    memset(out, 0, sizeof(*out));
    strcpy(out->part, "Verse");
    strcpy(out->tone, "Glass Clean");
    out->count = 4;
    for (int i = 0; i < out->count; i++)
    {
        out->fx[i].block = FX[i].block;
        out->fx[i].cat = FX[i].cat;
        out->fx[i].model = FX[i].model;
        out->fx[i].on = FX[i].on;
        strcpy(out->fx[i].name, FX[i].name);
        out->fx[i].p[0] = 50, out->fx[i].p[1] = 70, out->fx[i].p[2] = 90, out->fx[i].p[3] = 64;
    }
}

void stage_master(master_eq_t* eq, bool* fits, bool* on)
{
    *eq = MASTER_FLAT;
    eq->ext[1] = 80, eq->ext[7] = 50, eq->ext[13] = 72;
    *fits = true;
    *on = true;
}

song_t* stage_song(void) { return &s_song[0]; }
void stage_where(int* set, int* pos) { *set = 0; *pos = 0; }
int stage_box_block(int box) { return box == 1 ? 8 : -1; }
bool stage_saved(void) { return true; }
void stage_lock(void) { }
void stage_unlock(void) { }
void stage_edited(void) { }
void stage_set_tone(int part, uint16_t tone) { (void)part; (void)tone; }
void stage_goto(int set, int pos) { (void)set; (void)pos; }
void stage_step(int by) { (void)by; }
void stage_button(int box, bool down) { (void)box; (void)down; }
void stage_tap(void) { }
void stage_tweak(int block, int field, uint8_t value) { (void)block; (void)field; (void)value; }
void stage_tweak_end(keep_t how) { (void)how; }
void stage_part_reset(void) { }
void stage_master_set(const master_eq_t* eq) { (void)eq; }
void stage_master_on(bool on) { (void)on; }
void stage_copy_presets(void) { }

// ---- the pedal

void orl_get_status(orl_status_t* out)
{
    memset(out, 0, sizeof(*out));
    out->link = ORL_READY;
    out->ping.fw[0] = 1, out->ping.fw[1] = 3, out->ping.fw[2] = 83;
    out->params.known = true;
    out->params.one_volume = true;
    out->params.volume = 80;
    out->tuner.on = sim_tuner;
    out->tuner.locked = sim_tuner;
    out->tuner.note = 45;
    out->tuner.cents = -7;
}

esp_err_t orl_tuner(bool on) { sim_tuner = on; return ESP_OK; }
esp_err_t orl_volume(uint8_t value) { (void)value; return ESP_OK; }

// ---- footswitches

void foot_learn(bool start) { (void)start; }
const char* foot_learning(void) { return NULL; }
