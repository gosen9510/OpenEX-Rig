// UI simulator: what the fakes and the scenes share.
#pragma once

#include <stdbool.h>

// Made-up state, changed by a scene before it starts its app.
extern bool sim_pedal;          // false = no pedal on the USB port
extern bool sim_tuner;          // the pedal's tuner is on
extern bool sim_wifi;           // the board's hotspot is on

void fake_openex_midi_map(void);    // a few mappings in the board's own map, after openrig_ui_init
void fake_rig_init(void);           // songs, setlists and tones, before ui_build
