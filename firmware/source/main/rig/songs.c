// De tonex-rig main.c (MIT, highway11; aviso completo en NOTICE), adaptado a OpenRig Controller.
#include "songs.h"

#include <stdint.h>

#include "board.h"
#include "esp_err.h"          // control.h lo necesita antes
#include "control.h"
#include "esp_log.h"
#include "foot.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "midi_control.h"
#include "openrig_midi_learn.h"
#include "net.h"
#include "openrig_router_songs.h"
#include "orl_session.h"
#include "pedalfw.h"
#include "songs_ui.h"
#include "stage.h"
#include "store.h"

static const char* TAG = "songs";

#define PC_LOG_MS 3000

static void on_switch(uint8_t pin, bool pressed)     // the switch task
{
    static uint32_t ignore;                          // pins whose release means nothing, as bits
    orl_status_t pedal;

    orl_get_status(&pedal);
    if (pressed && pedal.tuner.on && !foot_learning())       // any switch leaves the tuner
    {
        ignore |= 1u << pin;
        orl_tuner(false);
        return;
    }
    if (!pressed && ((ignore >> pin) & 1))
    {
        ignore &= ~(1u << pin);
        return;
    }
    if (foot_learning())
    {
        if (pressed)
            foot_learn_press(pin);
        return;
    }
    const int number = foot_number(pin);
    if ((number == FOOT_PREV) || (number == FOOT_NEXT))
        ui_nav(number == FOOT_NEXT, pressed);
    else if (number >= 0)
        stage_button(number, pressed);
}

// Traduce un mensaje MIDI entrante en una acción de canción. Se registra como el callback del
// aprendizaje MIDI cuando el modo canciones arranca.
static void songs_midi_callback(uint8_t type, uint8_t channel, uint8_t number, uint8_t value)
{
    openrig_router_songs_on_midi(type, channel, number, value,
                                 (uint32_t)(esp_timer_get_time() / 1000U));
}

static void songs_task(void* arg)
{
    ESP_LOGI(TAG, "songs_task: starting, stack high-water mark: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    board_set_upside_down((bool)(uintptr_t)arg);
    ESP_LOGI(TAG, "songs_task: foot_load");
    foot_load();
    ESP_LOGI(TAG, "songs_task: after foot_load, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    ESP_LOGI(TAG, "songs_task: orl_session_init");
    if (orl_session_init() != ESP_OK)
    {
        ESP_LOGE(TAG, "songs_task: orl_session_init failed");
    }
    ESP_LOGI(TAG, "songs_task: after orl_session_init, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));

    // El único puerto USB también lleva el log al PC hasta que lo toma el pedal.
    // USB va ANTES de store_start/stage_start/ui_build/net_start: necesita un
    // bloque DMA contiguo de RAM interna. Si se deja para después, la memoria
    // está fragmentada y usb_host_install() crashea con LoadProhibited.
    ESP_LOGI(TAG, "songs_task: calling orl_session_start");
    if (orl_session_start() != ESP_OK)
    {
        ESP_LOGE(TAG, "songs_task: orl_session_start failed");
    }
    ESP_LOGI(TAG, "songs_task: after orl_session_start, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));

    // El Bluetooth va justo detrás del USB y antes de la pantalla: la tarea de Bluedroid pide
    // RAM interna y, si no la hay, el IDF se cae al limpiar (LoadProhibited en l2c_free).
    // Lo que llegue antes de registrar el router, más abajo, se descarta.
    const bool bt_on = control_get_config_item_int(CONFIG_ITEM_BT_MODE) != BT_MODE_DISABLED;
    if (bt_on)
    {
        midi_init();
    }

    ESP_LOGI(TAG, "songs_task: store_start");
    if (store_start() != ESP_OK)
    {
        ESP_LOGE(TAG, "songs_task: store_start failed");
    }
    ESP_LOGI(TAG, "songs_task: after store_start, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    ESP_LOGI(TAG, "songs_task: stage_start");
    if (stage_start() != ESP_OK)
    {
        ESP_LOGE(TAG, "songs_task: stage_start failed");
    }
    ESP_LOGI(TAG, "songs_task: after stage_start, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    ESP_LOGI(TAG, "songs_task: pedalfw_start");
    pedalfw_start();
    ESP_LOGI(TAG, "songs_task: after pedalfw_start, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    openrig_router_songs_init();     // antes de la pantalla: su refresco ya usa el mapa
    ESP_LOGI(TAG, "songs_task: board_init");
    if (board_init() != ESP_OK)
    {
        ESP_LOGE(TAG, "songs_task: board_init failed");
    }
    ESP_LOGI(TAG, "songs_task: after board_init, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    ESP_LOGI(TAG, "songs_task: board_switches_start");
    if (board_switches_start(on_switch) != ESP_OK)
    {
        ESP_LOGE(TAG, "songs_task: board_switches_start failed");
    }
    ESP_LOGI(TAG, "songs_task: after board_switches_start, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    board_lvgl_lock();
    ui_build();
    board_lvgl_unlock();
    ESP_LOGI(TAG, "songs_task: after ui_build, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    ESP_LOGI(TAG, "songs_task: net_start");
    net_start();
    ESP_LOGI(TAG, "songs_task: after net_start, stack: %u",
             (unsigned)uxTaskGetStackHighWaterMark(NULL));

    // MIDI por Bluetooth (el Chocolate): con el escenario ya en marcha, los mensajes se traducen
    // a acciones de canción. El callback crea la cola y la tarea que las ejecuta.
    if (bt_on)
    {
        openrig_midi_set_learn_callback(songs_midi_callback);
    }
    // Lo demás corre en sus propias tareas: se devuelven los 16 KB de esta pila.
    vTaskDelete(NULL);
}

void songs_start(bool upside_down)
{
    if (xTaskCreate(songs_task, "songs", 16 * 1024, (void*)(uintptr_t)upside_down, 3, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "Songs task create failed");
    }
}
