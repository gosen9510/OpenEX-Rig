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

// The editor asks for every MIDI message that arrives, to learn a mapping.
// type: 1 note, 2 control change, 3 program change. channel is 0..15.
typedef void (*openrig_midi_learn_callback_t)(uint8_t type, uint8_t channel, uint8_t number, uint8_t value);

void openrig_midi_set_learn_callback(openrig_midi_learn_callback_t callback);
