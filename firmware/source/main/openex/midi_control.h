/*
 Copyright (C) 2024  Greg Smith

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


#ifndef _MIDI_H
#define _MIDI_H

#ifdef __cplusplus
extern "C" {
#endif

void midi_init(void);
void midi_delete_bluetooth_bonds(void);

// What the Bluetooth radio is doing, so the editor can show it.
typedef struct
{
    uint8_t connected;        // a controller is connected and its MIDI arrives
    uint8_t remembered;       // how many controllers it knows by name
    char device_name[32];     // the controller it is connected to
} midi_bluetooth_status_t;

void midi_bluetooth_get_status(midi_bluetooth_status_t* status);

// One device the last scan saw, for the editor's Bluetooth panel.
typedef struct
{
    char name[32];
    uint8_t address[6];
    int8_t rssi;
} midi_bluetooth_device_t;

// Empties the list and scans again; the devices appear as they are found.
void midi_bluetooth_scan_restart(void);
uint8_t midi_bluetooth_scan_count(void);
uint8_t midi_bluetooth_scan_get(uint8_t index, midi_bluetooth_device_t* out);
// Connects to a device of the list, leaving the one connected now.
void midi_bluetooth_connect(uint8_t index);
void midi_bluetooth_disconnect(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif