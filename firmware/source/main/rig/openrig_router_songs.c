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
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "openrig_press.h"
#include "openrig_router_songs.h"
#include "openrig_trace.h"
#include "orl_session.h"
#include "stage.h"

static bool openrig_router_songs_tuner_on(void)
{
    orl_status_t st;
    orl_get_status(&st);
    return st.tuner.on;
}

static void openrig_router_songs_run(const OpenRigRouterSongEntry* entry, uint8_t pressed,
                                     uint8_t released)
{
    if (!pressed && !released)
        return;

    switch (entry->action)
    {
        case OPENRIG_SONG_ACTION_PART:
            if (entry->arg0 >= 8)
                break;
            if (pressed)
                stage_button(entry->arg0, true);
            if (released)
                stage_button(entry->arg0, false);
            break;

        case OPENRIG_SONG_ACTION_PREV:
            // Directo a stage_step: ui_nav avanza al soltar, y un program change no suelta.
            if (pressed)
                stage_step(-1);
            break;

        case OPENRIG_SONG_ACTION_NEXT:
            if (pressed)
                stage_step(1);
            break;

        case OPENRIG_SONG_ACTION_TAP:
            if (pressed)
                stage_tap();
            break;

        case OPENRIG_SONG_ACTION_TUNER:
            if (pressed)
                orl_tuner(!openrig_router_songs_tuner_on());
            break;

        default:
            break;
    }
}

static OpenRigRouterSongEntry router_entry[OPENRIG_ROUTER_SONGS_MAX];
static uint8_t router_flags[OPENRIG_ROUTER_SONGS_MAX];
static OpenRigPressTimer router_timer[OPENRIG_ROUTER_SONGS_MAX];
static uint8_t router_count;
static volatile uint8_t router_last_matched;

// El mapa lo tocan la tarea del MIDI (mensajes y learn) y la de la pantalla (hold y lista).
static SemaphoreHandle_t router_mux;
static volatile uint8_t router_learning;
static uint8_t router_learn_action, router_learn_arg0;

static void router_lock(void) { xSemaphoreTake(router_mux, portMAX_DELAY); }
static void router_unlock(void) { xSemaphoreGive(router_mux); }

#define OPENRIG_ROUTER_SONGS_NVS_NAMESPACE "rig"
#define OPENRIG_ROUTER_SONGS_NVS_KEY       "songmap"
#define OPENRIG_ROUTER_SONGS_NVS_KEY_FLAGS "songmap_p"

void openrig_router_songs_save(void)
{
    nvs_handle_t handle;

    if (nvs_open(OPENRIG_ROUTER_SONGS_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK)
        return;
    nvs_set_blob(handle, OPENRIG_ROUTER_SONGS_NVS_KEY, router_entry, sizeof(router_entry));
    nvs_set_blob(handle, OPENRIG_ROUTER_SONGS_NVS_KEY_FLAGS, router_flags, sizeof(router_flags));
    nvs_set_u8(handle, "songmap_n", router_count);
    nvs_commit(handle);
    nvs_close(handle);
}

void openrig_router_songs_init(void)
{
    nvs_handle_t handle;
    size_t size = sizeof(router_entry);
    size_t flags_size = sizeof(router_flags);
    uint8_t count = 0;

    if (router_mux == NULL)
        router_mux = xSemaphoreCreateMutex();
    router_learning = 0;
    memset(router_entry, 0, sizeof(router_entry));
    memset(router_flags, 0, sizeof(router_flags));
    memset(router_timer, 0, sizeof(router_timer));
    router_count = 0;
    if (nvs_open(OPENRIG_ROUTER_SONGS_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK)
        return;
    if (nvs_get_blob(handle, OPENRIG_ROUTER_SONGS_NVS_KEY, router_entry, &size) != ESP_OK)
        size = 0;
    if ((nvs_get_blob(handle, OPENRIG_ROUTER_SONGS_NVS_KEY_FLAGS, router_flags, &flags_size) != ESP_OK) ||
        (flags_size != sizeof(router_flags)))
        memset(router_flags, 0, sizeof(router_flags));
    if (nvs_get_u8(handle, "songmap_n", &count) != ESP_OK)
        count = 0;
    nvs_close(handle);
    if ((size == sizeof(router_entry)) && (count <= OPENRIG_ROUTER_SONGS_MAX))
        router_count = count;
}

uint8_t openrig_router_songs_press(uint8_t index)
{
    return (index < router_count) ? (uint8_t)(router_flags[index] & OPENRIG_ROUTER_SONGS_PRESS_MASK) : 0;
}

uint8_t openrig_router_songs_by_value(uint8_t index)
{
    return (index < router_count) ?
               (uint8_t)((router_flags[index] & OPENRIG_ROUTER_SONGS_FLAG_BY_VALUE) ? 1 : 0) : 0;
}

void openrig_router_songs_set_flags(uint8_t index, uint8_t press, uint8_t by_value)
{
    if (index >= router_count)
        return;
    router_flags[index] = (uint8_t)(((press > 2) ? 0 : (press & OPENRIG_ROUTER_SONGS_PRESS_MASK)) |
                                    (by_value ? OPENRIG_ROUTER_SONGS_FLAG_BY_VALUE : 0U));
    openrig_press_reset(&router_timer[index]);
}

uint8_t openrig_router_songs_count(void)
{
    return router_count;
}

const OpenRigRouterSongEntry* openrig_router_songs_entry(uint8_t index)
{
    return (index < router_count) ? &router_entry[index] : NULL;
}

uint8_t openrig_router_songs_append(const OpenRigRouterSongEntry* entry)
{
    if ((entry == NULL) || (router_count >= OPENRIG_ROUTER_SONGS_MAX))
        return 0;
    router_entry[router_count] = *entry;
    router_flags[router_count] = 0;
    openrig_press_reset(&router_timer[router_count]);
    router_count++;
    return 1;
}

void openrig_router_songs_replace(uint8_t index, const OpenRigRouterSongEntry* entry)
{
    if ((entry == NULL) || (index >= router_count))
        return;
    router_entry[index] = *entry;
}

void openrig_router_songs_remove(uint8_t index)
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

void openrig_router_songs_clear(void)
{
    router_lock();
    memset(router_flags, 0, sizeof(router_flags));
    memset(router_timer, 0, sizeof(router_timer));
    router_count = 0;
    router_unlock();
}

void openrig_router_songs_learn(uint8_t action, uint8_t arg0)
{
    router_lock();
    router_learn_action = action;
    router_learn_arg0 = arg0;
    router_learning = 1;
    router_unlock();
}

void openrig_router_songs_learn_cancel(void)
{
    router_learning = 0;
}

uint8_t openrig_router_songs_learning(void)
{
    return router_learning;
}

uint8_t openrig_router_songs_find(uint8_t action, uint8_t arg0, OpenRigRouterSongEntry* out)
{
    uint8_t found = 0;

    router_lock();
    for (uint8_t index = 0; index < router_count && !found; index++)
    {
        if ((router_entry[index].action == action) && (router_entry[index].arg0 == arg0))
        {
            *out = router_entry[index];
            found = 1;
        }
    }
    router_unlock();
    return found;
}

// Con el mutex tomado. Una acción tiene un solo botón y un botón hace una sola cosa.
static void openrig_router_songs_keep(uint8_t type, uint8_t channel, uint8_t number)
{
    const OpenRigRouterSongEntry learned = { type, channel, number, router_learn_action, router_learn_arg0 };

    for (uint8_t index = router_count; index > 0; index--)
    {
        const OpenRigRouterSongEntry* old = &router_entry[index - 1];
        const uint8_t same_button = (old->type == type) && (old->number == number) &&
                                    ((old->channel == channel) || (old->channel == 127));

        if (same_button || ((old->action == learned.action) && (old->arg0 == learned.arg0)))
            openrig_router_songs_remove((uint8_t)(index - 1));
    }
    if (openrig_router_songs_append(&learned))
        openrig_router_songs_save();
    router_learning = 0;
}

uint8_t openrig_router_songs_last_matched(void)
{
    return router_last_matched;
}

// The pedal's rule for a footswitch going down: Note On, CC of 64 or more, any Program Change.
static uint8_t openrig_router_songs_is_pressed(uint8_t type, uint8_t value)
{
    return (type == 1) ? (uint8_t)(value > 0) :
               ((type == 2) ? (uint8_t)(value >= 64) : 1);
}

void openrig_router_songs_on_midi(uint8_t type, uint8_t channel, uint8_t number, uint8_t value,
                                  uint32_t now_ms)
{
    const uint8_t pressed = openrig_router_songs_is_pressed(type, value);
    const uint8_t released = (type == 3) ? 0 : (uint8_t)(!pressed);

    router_lock();
    router_last_matched = 0;
    OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 40);
    if (router_learning)
    {
        if (pressed)
            openrig_router_songs_keep(type, channel, number);
        router_unlock();
        return;
    }
    for (uint8_t index = 0; index < router_count; index++)
    {
        const OpenRigRouterSongEntry* entry = &router_entry[index];
        const uint8_t flags = router_flags[index];
        const uint8_t by_value = (uint8_t)((flags & OPENRIG_ROUTER_SONGS_FLAG_BY_VALUE) ? 1 : 0);
        const uint8_t mode = openrig_press_mode((uint8_t)(flags & OPENRIG_ROUTER_SONGS_PRESS_MASK),
                                                entry->action, type, by_value);

        if ((entry->type != type) || (entry->number != number))
            continue;
        if ((entry->channel != 127) && (entry->channel != channel))
            continue;
        router_last_matched = 1;
        OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 41);
        if (!openrig_press_on_message(&router_timer[index], mode, pressed, released, now_ms))
            continue;

        // Un program change o un gesto (tap, hold) es un solo disparo: pulsar y soltar.
        const uint8_t one_shot = (uint8_t)((type == 3) || (mode != OPENRIG_PRESS_ANY));
        openrig_router_songs_run(entry, one_shot ? 1 : pressed, one_shot ? 1 : released);
    }
    router_unlock();
}

// El hold salta cuando un control lleva 0,6 s abajo. Se llama desde el refresco de la pantalla.
void openrig_router_songs_tick(uint32_t now_ms)
{
    router_lock();
    for (uint8_t index = 0; index < router_count; index++)
    {
        const OpenRigRouterSongEntry* entry = &router_entry[index];
        const uint8_t flags = router_flags[index];
        const uint8_t by_value = (uint8_t)((flags & OPENRIG_ROUTER_SONGS_FLAG_BY_VALUE) ? 1 : 0);
        const uint8_t mode = openrig_press_mode((uint8_t)(flags & OPENRIG_ROUTER_SONGS_PRESS_MASK),
                                                entry->action, entry->type, by_value);

        if (entry->type == 3)     // un program change no tiene soltar
            continue;
        if (openrig_press_on_tick(&router_timer[index], mode, now_ms))
            openrig_router_songs_run(entry, 1, 1);
    }
    router_unlock();
}
