/*
 * Copyright (C) 2026  OpenEX | RIG
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *    http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <stdint.h>

/*
 * The map of the board's own, for the controllers it talks to (Bluetooth ones), when the
 * board runs in Songs mode. A message that arrives is turned into a song action: change part,
 * next / previous song, tap tempo, tuner on/off. Nothing is sent to the pedal: the pedal's own
 * table (0x36) is for a controller plugged into the pedal.
 */
#define OPENRIG_ROUTER_SONGS_MAX       64

// El byte de flags de una entrada: bits 0..1 el modo de pulsación, bit 2 el «por valor».
#define OPENRIG_ROUTER_SONGS_PRESS_MASK    0x03U   // 0 pulsa, 1 tap, 2 hold
#define OPENRIG_ROUTER_SONGS_FLAG_BY_VALUE 0x04U   // la entrada sigue el valor del control

// Acciones de canción que un interruptor MIDI puede ejecutar.
#define OPENRIG_SONG_ACTION_PART   0   // arg0 = part number (0-7): stage_button(arg0, pressed)
#define OPENRIG_SONG_ACTION_PREV   1   // previous song / part:  stage_step(-1)
#define OPENRIG_SONG_ACTION_NEXT   2   // next song / part:      stage_step(1)
#define OPENRIG_SONG_ACTION_TAP    3   // tap tempo:             stage_tap()
#define OPENRIG_SONG_ACTION_TUNER  4   // toggle tuner:          orl_tuner(on/off)

typedef struct
{
    uint8_t type;       // 1 note, 2 control change, 3 program change
    uint8_t channel;    // 0..15, or 127 (any channel)
    uint8_t number;     // the note, the CC or the program
    uint8_t action;     // one of OPENRIG_SONG_ACTION_*
    uint8_t arg0;       // part number for PART action
} OpenRigRouterSongEntry;

void openrig_router_songs_init(void);                 // reads the map kept in the NVS; before the screen
// Learn: the next press that arrives from the controller is kept for that action, and saved. It
// replaces what that action had and what that button did before. Nothing runs while learning.
void openrig_router_songs_learn(uint8_t action, uint8_t arg0);
void openrig_router_songs_learn_cancel(void);
uint8_t openrig_router_songs_learning(void);
// What is kept for an action. 0 = nothing.
uint8_t openrig_router_songs_find(uint8_t action, uint8_t arg0, OpenRigRouterSongEntry* out);
uint8_t openrig_router_songs_count(void);
const OpenRigRouterSongEntry* openrig_router_songs_entry(uint8_t index);
uint8_t openrig_router_songs_append(const OpenRigRouterSongEntry* entry);
void openrig_router_songs_replace(uint8_t index, const OpenRigRouterSongEntry* entry);
void openrig_router_songs_remove(uint8_t index);
void openrig_router_songs_clear(void);
void openrig_router_songs_save(void);                 // writes the map to the NVS
uint8_t openrig_router_songs_press(uint8_t index);
uint8_t openrig_router_songs_by_value(uint8_t index);
void openrig_router_songs_set_flags(uint8_t index, uint8_t press, uint8_t by_value);
// Every MIDI message the board receives, with the time it arrived. Called from the MIDI task,
// so it only sends.
void openrig_router_songs_on_midi(uint8_t type, uint8_t channel, uint8_t number, uint8_t value,
                                  uint32_t now_ms);
// Los hold que llevan 0,6 s abajo. Se llama desde el refresco de la pantalla.
void openrig_router_songs_tick(uint32_t now_ms);
// True when the last message matched a mapping (used by the learn to ignore what it listens to).
uint8_t openrig_router_songs_last_matched(void);
