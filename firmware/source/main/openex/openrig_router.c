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

#include <string.h>

#include "esp_err.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "openrig_press.h"
#include "openrig_router.h"
#include "openrig_trace.h"
#include "openrig_usb.h"

// The pedal's parameter ids (param_sysex.h), the ones an action changes by itself.
#define PARAM_BYPASS     19
#define PARAM_STOMP_MODE 26
#define PARAM_TRAILS     29
#define PARAM_TUNER      30
#define PARAM_FREEZE     33
#define PARAM_KILL_DRY   36
#define PARAM_KNOB_LOCK  44

// The pedal's looper operations (the app's LOOPER_*).
#define LOOPER_LEVEL      5
#define LOOPER_STOP_ONE   7
#define LOOPER_TAP        9
#define LOOPER_CLEAR_LOOP 10
#define LOOPER_TONE_BASS  11
#define LOOPER_REVERSE    14
#define LOOPER_HALF       15

#define OPENRIG_ROUTER_NVS_NAMESPACE "storage"
#define OPENRIG_ROUTER_NVS_KEY       "btmap"
// Los flags de cada entrada van en un blob aparte: así el mapa, que ya existe en la NVS, sigue valiendo.
#define OPENRIG_ROUTER_NVS_KEY_FLAGS "btmap_p"

static OpenRigRouterEntry router_entry[OPENRIG_ROUTER_MAX];
// Un byte por entrada: bits 0..1 el modo de pulsación, bit 2 el «por valor».
static uint8_t router_flags[OPENRIG_ROUTER_MAX];
static OpenRigPressTimer router_timer[OPENRIG_ROUTER_MAX];
static uint8_t router_count;
static volatile uint8_t router_last_matched;

void openrig_router_save(void)
{
    nvs_handle_t handle;

    if (nvs_open(OPENRIG_ROUTER_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK)
        return;
    nvs_set_blob(handle, OPENRIG_ROUTER_NVS_KEY, router_entry, sizeof(router_entry));
    nvs_set_blob(handle, OPENRIG_ROUTER_NVS_KEY_FLAGS, router_flags, sizeof(router_flags));
    nvs_set_u8(handle, "btmap_n", router_count);
    nvs_commit(handle);
    nvs_close(handle);
}

void openrig_router_init(void)
{
    nvs_handle_t handle;
    size_t size = sizeof(router_entry);
    size_t flags_size = sizeof(router_flags);
    uint8_t count = 0;

    memset(router_entry, 0, sizeof(router_entry));
    memset(router_flags, 0, sizeof(router_flags));
    memset(router_timer, 0, sizeof(router_timer));
    router_count = 0;
    if (nvs_open(OPENRIG_ROUTER_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK)
        return;
    if (nvs_get_blob(handle, OPENRIG_ROUTER_NVS_KEY, router_entry, &size) != ESP_OK)
        size = 0;
    // Un mapa guardado antes de esta versión no tiene el blob de los flags: se queda todo en «pulsa».
    if ((nvs_get_blob(handle, OPENRIG_ROUTER_NVS_KEY_FLAGS, router_flags, &flags_size) != ESP_OK) ||
        (flags_size != sizeof(router_flags)))
        memset(router_flags, 0, sizeof(router_flags));
    if (nvs_get_u8(handle, "btmap_n", &count) != ESP_OK)
        count = 0;
    nvs_close(handle);
    if ((size == sizeof(router_entry)) && (count <= OPENRIG_ROUTER_MAX))
        router_count = count;
}

uint8_t openrig_router_press(uint8_t index)
{
    return (index < router_count) ? (uint8_t)(router_flags[index] & OPENRIG_ROUTER_PRESS_MASK) : 0;
}

uint8_t openrig_router_by_value(uint8_t index)
{
    return (index < router_count) ?
               (uint8_t)((router_flags[index] & OPENRIG_ROUTER_FLAG_BY_VALUE) ? 1 : 0) : 0;
}

void openrig_router_set_flags(uint8_t index, uint8_t press, uint8_t by_value)
{
    if (index >= router_count)
        return;
    router_flags[index] = (uint8_t)(((press > 2) ? 0 : (press & OPENRIG_ROUTER_PRESS_MASK)) |
                                    (by_value ? OPENRIG_ROUTER_FLAG_BY_VALUE : 0U));
    openrig_press_reset(&router_timer[index]);
}

uint8_t openrig_router_count(void)
{
    return router_count;
}

const OpenRigRouterEntry* openrig_router_entry(uint8_t index)
{
    return (index < router_count) ? &router_entry[index] : NULL;
}

uint8_t openrig_router_append(const OpenRigRouterEntry* entry)
{
    if ((entry == NULL) || (router_count >= OPENRIG_ROUTER_MAX))
        return 0;
    router_entry[router_count] = *entry;
    router_flags[router_count] = 0;
    openrig_press_reset(&router_timer[router_count]);
    router_count++;
    return 1;
}

void openrig_router_replace(uint8_t index, const OpenRigRouterEntry* entry)
{
    if ((entry == NULL) || (index >= router_count))
        return;
    router_entry[index] = *entry;
}

void openrig_router_remove(uint8_t index)
{
    if (index >= router_count)
        return;
    for (uint8_t row = index; (row + 1) < router_count; row++)
    {
        router_entry[row] = router_entry[row + 1];
        router_flags[row] = router_flags[row + 1];
        router_timer[row] = router_timer[row + 1];
    }
    router_count--;
    openrig_press_reset(&router_timer[router_count]);
}

void openrig_router_clear(void)
{
    memset(router_flags, 0, sizeof(router_flags));
    memset(router_timer, 0, sizeof(router_timer));
    router_count = 0;
}

uint8_t openrig_router_last_matched(void)
{
    return router_last_matched;
}

// The value the pedal takes for a footswitch mode (param 26: <30 / <60 / <88 / <114 / else).
static const uint8_t stomp_mode_value[5] = { 0, 45, 75, 100, 127 };

// True when the action takes the MIDI value (a knob or a fader) instead of running on the press.
static uint8_t openrig_router_continuous(uint8_t action)
{
    switch (action)
    {
        case 6:      // a block's parameter
        case 7:      // a pedal parameter
        case 12:     // the split blend
        case 19:     // a loop's level
        case 21:     // a loop's tone
            return 1;
        default:
            return 0;
    }
}

// El valor de un interruptor que el pedal lee como ON u OFF: 127 en ON, 0 en OFF. Sin forzar,
// alterna lo que haya.
static uint8_t openrig_router_switch_value(uint8_t current, int8_t force)
{
    if (force > 0)
        return 127;
    if (force < 0)
        return 0;

    return (uint8_t)((current >= 64) ? 0 : 127);
}

// Runs what a mapping says, as the app's apply_midi_action does: an intent that goes to the pedal
// as SysEx through the editor session. `pressed` and `released` follow the pedal's button rule.
// `force` is for an entry that goes «by value»: 1 puts the switch ON, -1 puts it OFF, 0 leaves the
// action to do what it does (it alternates).
static void openrig_router_run(const OpenRigRouterEntry* entry, uint8_t value, uint8_t pressed,
                               uint8_t released, int8_t force)
{
    // Solo lo que el enrutado necesita del estado del pedal: la copia entera mide unos 3 KB y no
    // cabe en la pila de las tareas que lo llaman.
    OpenRigRouterView status;
    const uint8_t argument = entry->arg0;
    const uint8_t has_status = openrig_usb_get_router_view(&status);

    OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 42);
    if (openrig_router_continuous(entry->action))
        pressed = 1;                 // the value drives it, the press edge means nothing
    if (!pressed && !released)
        return;
    // Una entrada «por valor» también se ejecuta al soltar: ahí deja el interruptor en OFF.
    if (force != 0)
        pressed = 1;

    OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 400 + entry->action);
    switch (entry->action)
    {
        case 1:     // select a preset
            if (pressed && (argument < OPENRIG_PRESET_COUNT))
                openrig_usb_select_preset(argument);
            break;

        case 2:     // bypass (the pedal reads 64 or more as bypassed)
            if (pressed && has_status)
                openrig_usb_set_parameter(PARAM_BYPASS,
                                          openrig_router_switch_value(status.parameters[PARAM_BYPASS], force));
            break;

        case 3:     // tuner
            if (pressed && has_status)
                openrig_usb_set_parameter(PARAM_TUNER,
                                          openrig_router_switch_value(status.parameters[PARAM_TUNER], force));
            break;

        case 4:     // trails
            if (pressed && has_status)
                openrig_usb_set_parameter(PARAM_TRAILS,
                                          openrig_router_switch_value(status.parameters[PARAM_TRAILS], force));
            break;

        case 5:     // a block on or off
            if (pressed && has_status && (argument < OPENRIG_BLOCK_COUNT))
            {
                const uint8_t on = (force > 0) ? 1 :
                                   ((force < 0) ? 0 : (uint8_t)((status.block_flags[argument] & 1U) ? 0 : 1));

                openrig_usb_set_block_enabled(argument, on);
            }
            break;

        case 6:     // one of a block's four parameters
            if ((argument < OPENRIG_BLOCK_COUNT) && (entry->arg1 < OPENRIG_BLOCK_PARAMETER_COUNT))
                openrig_usb_set_block_parameter(argument, entry->arg1, value);
            break;

        case 7:     // one of the pedal's parameters
            if ((argument >= OPENRIG_FIRST_PARAMETER_ID) && (argument <= OPENRIG_LAST_PARAMETER_ID))
                openrig_usb_set_parameter(argument, value);
            break;

        case 8:     // the footswitch mode
            if (pressed && (argument < 5))
                openrig_usb_set_parameter(PARAM_STOMP_MODE, stomp_mode_value[argument]);
            break;

        case 9:     // the next preset
        case 10:    // the previous one
            if (pressed && has_status)
            {
                const uint8_t slot = (uint8_t)((status.active_slot + OPENRIG_PRESET_COUNT +
                                                ((entry->action == 9) ? 1 : (OPENRIG_PRESET_COUNT - 1))) %
                                               OPENRIG_PRESET_COUNT);

                openrig_usb_select_preset(slot);
            }
            break;

        case 11:    // save the preset that plays
            if (pressed && has_status)
                openrig_usb_save_preset(status.active_slot);
            break;

        case 12:    // the blend of the parallel split
        case 13:    // the split on or off
            if (has_status && status.chain_known)
            {
                uint8_t split[9];

                memcpy(split, status.split, sizeof(split));
                if (entry->action == 12)
                {
                    split[8] = value;
                }
                else if (pressed)
                {
                    split[0] = (force > 0) ? 1 : ((force < 0) ? 0 : (uint8_t)(split[0] ? 0 : 1));
                }
                else
                {
                    break;
                }
                openrig_usb_set_split(split, NULL);
            }
            break;

        case 14:    // freeze, held down while the control is
            if (pressed)
                openrig_usb_set_parameter(PARAM_FREEZE, 127);
            else if (released)
                openrig_usb_set_parameter(PARAM_FREEZE, 0);
            break;

        case 15:    // delay kill dry
            if (pressed && has_status)
                openrig_usb_set_parameter(PARAM_KILL_DRY,
                                          openrig_router_switch_value(status.parameters[PARAM_KILL_DRY], force));
            break;

        case 16:    // a loop: select it and tap its stomp
            if (pressed)
            {
                openrig_usb_looper(1, argument, 0, 2);
                openrig_usb_looper(LOOPER_TAP, argument, 0, 2);
            }
            break;

        case 17:    // stop a loop
            if (pressed)
                openrig_usb_looper(LOOPER_STOP_ONE, argument, 0, 2);
            break;

        case 18:    // clear a loop
            if (pressed)
                openrig_usb_looper(LOOPER_CLEAR_LOOP, argument, 0, 2);
            break;

        case 19:    // a loop's level
            openrig_usb_looper(LOOPER_LEVEL, argument, value, 3);
            break;

        case 20:    // the pedal's own auto-save
            if (pressed && has_status && status.autosave_known)
            {
                const uint8_t on = (force > 0) ? 1 :
                                   ((force < 0) ? 0 : (uint8_t)(status.autosave_enabled ? 0 : 1));

                openrig_usb_set_autosave(on);
            }
            break;

        case 21:    // a loop's bass, mid or treble
            if (entry->arg1 < 3)
                openrig_usb_looper((uint8_t)(LOOPER_TONE_BASS + entry->arg1), argument, value, 3);
            break;

        case 22:    // a loop reversed
            if (pressed)
                openrig_usb_looper(LOOPER_REVERSE, argument, 0, 2);
            break;

        case 23:    // a loop at half speed
            if (pressed)
                openrig_usb_looper(LOOPER_HALF, argument, 0, 2);
            break;

        case 24:    // a tap for the tempo
            if (pressed)
                openrig_usb_tap();
            break;

        case 25:    // a block's type (arg0 the model, arg1 bits 3..6 the block)
            if (pressed)
            {
                const uint8_t block = (uint8_t)((entry->arg1 >> 3) & 0x0FU);

                if (block < OPENRIG_BLOCK_COUNT)
                    openrig_usb_set_block_type(block, argument);
            }
            break;

        case 26:    // the knob lock (the pedal reports 0 or 64, and reads 43 or more as locked)
            if (pressed && has_status)
            {
                const uint8_t locked = (status.parameters[PARAM_KNOB_LOCK] >= 43) ? 1 : 0;
                const uint8_t value = (force > 0) ? 64 : ((force < 0) ? 0 : (uint8_t)(locked ? 0 : 64));

                openrig_usb_set_parameter(PARAM_KNOB_LOCK, value);
            }
            break;

        case 27:    // el A/B de la placa: no pasa por el pedal, lo resuelve ella con su foto del estado
            if (pressed)
                openrig_usb_ab_toggle();
            break;

        default:
            break;
    }
}

void openrig_router_on_midi(uint8_t type, uint8_t channel, uint8_t number, uint8_t value,
                            uint32_t now_ms)
{
    // The pedal's rule for a button going down: Note On, CC of 64 or more, any Program Change.
    const uint8_t pressed = (type == 1) ? (uint8_t)(value > 0) :
                                          ((type == 2) ? (uint8_t)(value >= 64) : 1);
    const uint8_t released = (type == 3) ? 0 : (uint8_t)(!pressed);

    router_last_matched = 0;
    OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 40);
    for (uint8_t index = 0; index < router_count; index++)
    {
        const OpenRigRouterEntry* entry = &router_entry[index];
        const uint8_t flags = router_flags[index];
        const uint8_t by_value = (uint8_t)((flags & OPENRIG_ROUTER_FLAG_BY_VALUE) ? 1 : 0);
        const uint8_t mode = openrig_press_mode((uint8_t)(flags & OPENRIG_ROUTER_PRESS_MASK),
                                                entry->action, type, by_value);

        if ((entry->type != type) || (entry->number != number))
            continue;
        if ((entry->channel != 127) && (entry->channel != channel))
            continue;
        router_last_matched = 1;
        OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 41);
        if (!openrig_press_on_message(&router_timer[index], mode, pressed, released, now_ms))
            continue;

        // «Por valor»: el control deja el interruptor como él está, en vez de alternarlo.
        openrig_router_run(entry, value, pressed, released,
                           (by_value && openrig_press_is_switch(entry->action)) ?
                               (int8_t)(pressed ? 1 : -1) : 0);
    }
}

// El hold salta cuando un control lleva 0,6 s abajo. Se llama desde el refresco de la pantalla.
void openrig_router_tick(uint32_t now_ms)
{
    for (uint8_t index = 0; index < router_count; index++)
    {
        const OpenRigRouterEntry* entry = &router_entry[index];
        const uint8_t flags = router_flags[index];
        const uint8_t by_value = (uint8_t)((flags & OPENRIG_ROUTER_FLAG_BY_VALUE) ? 1 : 0);
        const uint8_t mode = openrig_press_mode((uint8_t)(flags & OPENRIG_ROUTER_PRESS_MASK),
                                                entry->action, entry->type, by_value);

        if (entry->type == 3)     // un program change no tiene soltar
            continue;
        if (openrig_press_on_tick(&router_timer[index], mode, now_ms))
            openrig_router_run(entry, 127, 1, 0, 0);
    }
}

