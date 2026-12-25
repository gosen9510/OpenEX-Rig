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
 * The map of the board's own, for the controllers it talks to (Bluetooth ones, exactly as the
 * app keeps its Bluetooth controllers' maps in the app). A message that arrives is turned into
 * what it does, and that is sent to the pedal as SysEx through the editor session. Nothing is
 * forwarded in the raw: the pedal's own table (0x36) is for a controller plugged into the pedal.
 */
#define OPENRIG_ROUTER_MAX       64

// El byte de flags de una entrada: bits 0..1 el modo de pulsación, bit 2 el «por valor».
#define OPENRIG_ROUTER_PRESS_MASK    0x03U   // 0 pulsa, 1 tap, 2 hold
#define OPENRIG_ROUTER_FLAG_BY_VALUE 0x04U   // la entrada sigue el valor del control

typedef struct
{
    uint8_t type;       // 1 note, 2 control change, 3 program change
    uint8_t channel;    // 0..15, or 127 (any channel)
    uint8_t number;     // the note, the CC or the program
    uint8_t action;     // one of the 26 actions the pedal's table knows
    uint8_t arg0;
    uint8_t arg1;       // el argumento propio de la acción: índice de parámetro, banda, bloque...
} OpenRigRouterEntry;

void openrig_router_init(void);                 // reads the map kept in the NVS
uint8_t openrig_router_count(void);
const OpenRigRouterEntry* openrig_router_entry(uint8_t index);
uint8_t openrig_router_append(const OpenRigRouterEntry* entry);
void openrig_router_replace(uint8_t index, const OpenRigRouterEntry* entry);
void openrig_router_remove(uint8_t index);
void openrig_router_clear(void);
void openrig_router_save(void);                 // writes the map to the NVS
// Los flags de una entrada. Van aparte de arg1 porque arg1 es el argumento propio de la acción
// en las acciones 6, 21 y 25: meterle encima los bits de pulsación cambiaría el parámetro que se
// mueve. El modo sale del valor del control (0,6 s es el umbral del pedal y de la app); «por
// valor» solo vale para las acciones que la placa puede dejar en ON o en OFF.
uint8_t openrig_router_press(uint8_t index);
uint8_t openrig_router_by_value(uint8_t index);
void openrig_router_set_flags(uint8_t index, uint8_t press, uint8_t by_value);
// Every MIDI message the board receives, with the time it arrived. Called from the MIDI task, so
// it only sends.
void openrig_router_on_midi(uint8_t type, uint8_t channel, uint8_t number, uint8_t value,
                            uint32_t now_ms);
// Los hold que llevan 0,6 s abajo. Se llama desde el refresco de la pantalla.
void openrig_router_tick(uint32_t now_ms);
// True when the last message matched a mapping (used by the learn to ignore what it listens to).
uint8_t openrig_router_last_matched(void);
