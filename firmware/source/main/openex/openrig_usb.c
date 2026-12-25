/*
 Copyright (C) 2026  buzzyc (fork of TonexOneController by Greg Smith)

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

#include "openrig_usb.h"
#include "openrig_trace.h"

#include <string.h>

#include "sdkconfig.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/semphr.h"
#include "usb/midi_host.h"

#define OPENRIG_USB_TX_BUFFER_SIZE           320
#define OPENRIG_USB_ENCODED_BUFFER_SIZE      512
#define OPENRIG_USB_IN_BUFFER_SIZE           512
// Suficiente para absorber las respuestas del pedal entre un envío y otro.
#define OPENRIG_USB_RX_SLOTS                 2

static const char *TAG = "openrig_usb";

static midi_dev_hdl_t midi_device;
static QueueHandle_t input_queue;
static SemaphoreHandle_t state_mutex;
static OpenRigSession session;
// La RAM interna de la placa va justa (5 KB libres con el pedal conectado): los búferes de los
// mensajes van a la PSRAM, que sobra. Se piden una vez, al abrir.
static OpenRigSysexReassembler* reassembler;
static uint8_t* tx_sysex;
static uint8_t connected;
static uint32_t transport_error_count;
// Por qué no hay conexión, para que la pantalla lo diga en vez de quedarse esperando.
static uint8_t usb_error_stage;
static int32_t usb_error_code;
// Lo que le queda libre a la pila de la tarea USB-MIDI, en bytes.
static uint32_t usb_midi_stack_free;
static uint32_t rx_dropped;

// Un mensaje del pedal, tal como sale del reensamblador.
typedef struct
{
    uint16_t length;
    uint8_t data[OPENRIG_MAX_SYSEX_LENGTH];
} OpenRigUsbMessage;

// La tarea del driver MIDI: 4 KB de pila, la del driver. Los búferes de los mensajes ya no están en
// su pila (van a la PSRAM). La prioridad se deja en la del driver (10): es la que completa los
// envíos de la tarea de clase, y con el Bluetooth activo una prioridad menor la dejaba sin tiempo.
static const midi_host_driver_config_t openrig_midi_driver_config = {
    .driver_task_stack_size = (4 * 1024),
    .driver_task_priority = 10,
    .xCoreID = 0,
    .new_dev_cb = NULL,
};

// La recepción no puede tomar el mutex del estado: esta tarea es la que completa los envíos de la
// tarea de clase, y si espera el mutex el envío expira y el driver reinicia el endpoint. El mensaje
// se copia a la cola y lo procesa la tarea de clase.
static QueueHandle_t rx_queue;
static OpenRigUsbMessage* rx_out;     // solo lo usa la tarea USB-MIDI
static OpenRigUsbMessage* rx_in;      // solo lo usa la tarea de clase
static uint8_t* rx_storage;
static StaticQueue_t* rx_structure;

// Los envíos tampoco pueden hacerse con el mutex del estado tomado: cada uno puede tardar hasta
// 50 ms, y la pantalla —que lo toma 20 ms para leer el estado— se quedaba muda y sin refrescar
// nada. La sesión deja el mensaje en la cola y la tarea de clase lo manda sin el mutex.
typedef struct
{
    uint16_t length;
    uint8_t data[OPENRIG_USB_ENCODED_BUFFER_SIZE];
} OpenRigUsbTxFrame;

static QueueHandle_t tx_queue;
static OpenRigUsbTxFrame* tx_out;     // lo llena la sesión, con el mutex
static OpenRigUsbTxFrame* tx_in;      // lo saca la tarea de clase, sin el mutex
static uint8_t* tx_storage;
static StaticQueue_t* tx_structure;

// Los búferes de los mensajes, a la PSRAM si la hay; si no, a la RAM interna.
static void* openrig_usb_buffer(size_t size)
{
    void* block = heap_caps_malloc(size, MALLOC_CAP_SPIRAM);

    if (block == NULL)
        block = heap_caps_malloc(size, MALLOC_CAP_DEFAULT);
    return block;
}

// Una cola con su almacenamiento en la PSRAM, pero su estructura en la RAM interna: la estructura
// lleva el cerrojo de la cola (un portMUX, con operaciones atómicas) y la PSRAM no las soporta. Con
// la estructura en la PSRAM, la lista de tareas en espera se corrompía y el planificador acababa
// saltando a una dirección de datos (InstructionFetchError con el PC en la zona DROM).
static QueueHandle_t openrig_usb_queue(uint8_t slots, size_t item_size, uint8_t** storage,
                                       StaticQueue_t** structure)
{
    *storage = openrig_usb_buffer((size_t)slots * item_size);
    *structure = heap_caps_malloc(sizeof(StaticQueue_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if ((*storage == NULL) || (*structure == NULL))
        return NULL;
    return xQueueCreateStatic(slots, item_size, *storage, *structure);
}

uint32_t openrig_usb_midi_stack_free(void)
{
    return usb_midi_stack_free;
}

static esp_err_t openrig_usb_fail(uint8_t stage, esp_err_t code)
{
    usb_error_stage = stage;
    usb_error_code = (int32_t)code;
    return code;
}

static void openrig_usb_reset_session(void)
{
    openrig_session_init(&session);
#if CONFIG_TONEX_CONTROLLER_OPENRIG_EDITOR_ROLE
    openrig_session_set_role(&session, OPENRIG_EDITOR_ROLE);
#endif
}

static uint32_t openrig_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000U);
}

static int openrig_usb_send(uint8_t command, const uint8_t* payload, size_t length, void* context)
{
    size_t sysex_length;
    size_t usb_length;

    (void)context;
    if (!connected || (midi_device == NULL) || (tx_queue == NULL))
        return -1;

    OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 50);
    sysex_length = openrig_protocol_build_sysex(tx_sysex, OPENRIG_USB_TX_BUFFER_SIZE, command, payload, length);
    if (sysex_length == 0)
        return -1;
    usb_length = openrig_protocol_encode_usb_midi(tx_out->data, sizeof(tx_out->data), tx_sysex, sysex_length);
    if (usb_length == 0)
        return -1;

    // A la cola: el envío de verdad lo hace la tarea de clase, ya sin el mutex del estado.
    tx_out->length = (uint16_t)usb_length;
    OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 51);
    if (xQueueSend(tx_queue, tx_out, 0) != pdTRUE)
    {
        transport_error_count++;
        ESP_LOGE(TAG, "TX queue full, message dropped");
        return -1;
    }
    return 0;
}

// Corre en la tarea USB-MIDI: copia el mensaje y lo deja en la cola, sin tocar el estado.
static void openrig_message_callback(const uint8_t* message, size_t length, void* context)
{
    (void)context;

    OPENRIG_TRACE(OPENRIG_TRACE_USBMIDI, 81);
    if ((message == NULL) || (length == 0) || (length > sizeof(rx_out->data)) || (rx_queue == NULL))
        return;

    rx_out->length = (uint16_t)length;
    memcpy(rx_out->data, message, length);
    if (xQueueSend(rx_queue, rx_out, 0) != pdTRUE)
    {
        // La cola está llena: la tarea de clase no ha podido vaciarla. Se cuenta y se sigue.
        rx_dropped++;
        OPENRIG_TRACE(OPENRIG_TRACE_USBMIDI, 82);
        ESP_LOGW(TAG, "RX queue full, message dropped (%u)", (unsigned)rx_dropped);
    }
}

static bool openrig_rx_callback(const uint8_t* data, size_t data_length, void* context)
{
    (void)context;

    usb_midi_stack_free = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
    OPENRIG_TRACE(OPENRIG_TRACE_USBMIDI, 80);
    openrig_reassembler_feed(reassembler, data, data_length, openrig_message_callback, NULL);
    return true;
}

static void openrig_drain_queue(void)
{
    tUSBMessage message;

    // Proof of concept: only the onboard footswitches drive the pedal. Requests from
    // TRS MIDI, Wi-Fi config or the Builty control task are discarded, not forwarded.
    while ((input_queue != NULL) && (xQueueReceive(input_queue, &message, 0) == pdPASS))
    {
    }
}

esp_err_t openrig_usb_init(class_driver_t* driver_obj, uint16_t vendor_id, uint16_t product_id,
                          uint16_t interface_index, QueueHandle_t comms_queue)
{
    midi_host_device_config_t device_config =
    {
        .connection_timeout_ms = 1000,
        .out_buffer_size = 512,
        // El reensamblador acumula entre transferencias: no hace falta un búfer DMA de 2 KB.
        .in_buffer_size = OPENRIG_USB_IN_BUFFER_SIZE,
        .user_arg = NULL,
        .event_cb = NULL,
        .data_cb = openrig_rx_callback
    };
    esp_err_t result;

    (void)driver_obj;
    OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 72);

    if (state_mutex == NULL)
        state_mutex = xSemaphoreCreateMutex();
    if (state_mutex == NULL)
    {
        ESP_LOGE(TAG, "State mutex allocation failed");
        return openrig_usb_fail(1, ESP_ERR_NO_MEM);
    }
    if (reassembler == NULL)
    {
        // Los búferes de los mensajes, fuera de la RAM interna, que va justa.
        reassembler = openrig_usb_buffer(sizeof(OpenRigSysexReassembler));
        tx_sysex = openrig_usb_buffer(OPENRIG_USB_TX_BUFFER_SIZE);
        rx_out = openrig_usb_buffer(sizeof(OpenRigUsbMessage));
        rx_in = openrig_usb_buffer(sizeof(OpenRigUsbMessage));
        tx_out = openrig_usb_buffer(sizeof(OpenRigUsbTxFrame));
        tx_in = openrig_usb_buffer(sizeof(OpenRigUsbTxFrame));
        if ((reassembler == NULL) || (tx_sysex == NULL) || (rx_out == NULL) || (rx_in == NULL) ||
            (tx_out == NULL) || (tx_in == NULL))
        {
            ESP_LOGE(TAG, "Message buffers allocation failed");
            return openrig_usb_fail(2, ESP_ERR_NO_MEM);
        }
    }
    if (rx_queue == NULL)
        rx_queue = openrig_usb_queue(OPENRIG_USB_RX_SLOTS, sizeof(OpenRigUsbMessage), &rx_storage, &rx_structure);
    if (rx_queue == NULL)
    {
        ESP_LOGE(TAG, "RX queue allocation failed");
        return openrig_usb_fail(2, ESP_ERR_NO_MEM);
    }
    if (tx_queue == NULL)
        tx_queue = openrig_usb_queue(OPENRIG_USB_RX_SLOTS, sizeof(OpenRigUsbTxFrame), &tx_storage, &tx_structure);
    if (tx_queue == NULL)
    {
        ESP_LOGE(TAG, "TX queue allocation failed");
        return openrig_usb_fail(3, ESP_ERR_NO_MEM);
    }

    xSemaphoreTake(state_mutex, portMAX_DELAY);
    openrig_usb_reset_session();
    openrig_reassembler_init(reassembler);
    transport_error_count = 0;
    connected = 0;
    xQueueReset(rx_queue);
    xQueueReset(tx_queue);
    xSemaphoreGive(state_mutex);
    input_queue = comms_queue;

    if (!midi_host_is_installed())
    {
        OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 73);
        result = midi_host_install(&openrig_midi_driver_config);
        if (result != ESP_OK)
        {
            ESP_LOGE(TAG, "midi_host_install failed: %s", esp_err_to_name(result));
            return openrig_usb_fail(4, result);
        }
    }

    OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 74);
    result = midi_host_open(vendor_id, product_id, interface_index, &device_config, &midi_device);
    if (result != ESP_OK)
    {
        ESP_LOGE(TAG, "Failed to open OpenRig MIDI interface: %s", esp_err_to_name(result));
        midi_device = NULL;
        OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 76);
        return openrig_usb_fail(5, result);
    }

    OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 75);
    usb_error_stage = 0;
    usb_error_code = 0;
    connected = 1;
    return ESP_OK;
}

void openrig_usb_deinit(void)
{
    connected = 0;
    usb_error_stage = 0;
    usb_error_code = 0;
    if (midi_device != NULL)
        midi_host_close(midi_device);
    midi_device = NULL;

    if (rx_queue != NULL)
        xQueueReset(rx_queue);
    if (tx_queue != NULL)
        xQueueReset(tx_queue);

    if (state_mutex != NULL)
    {
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        openrig_usb_reset_session();
        xSemaphoreGive(state_mutex);
    }
}

// Lo que llegó del pedal, con el mutex: la tarea USB-MIDI nunca lo toma.
static void openrig_usb_process_rx(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(25)) != pdTRUE))
        return;

    OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 55);
    while ((rx_queue != NULL) && (xQueueReceive(rx_queue, rx_in, 0) == pdTRUE))
    {
        OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 56);
        openrig_session_on_message(&session, rx_in->data, rx_in->length);
    }
    xSemaphoreGive(state_mutex);
}

void openrig_usb_handle(class_driver_t* driver_obj)
{
    (void)driver_obj;
    openrig_drain_queue();

    if (!connected || (state_mutex == NULL))
        return;

    openrig_usb_process_rx();

    // La sesión solo deja los envíos en la cola: el mutex se suelta antes de mandarlos.
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(25)) == pdTRUE)
    {
        OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 57);
        openrig_session_tick(&session, openrig_now_ms(), openrig_usb_send, NULL);
        xSemaphoreGive(state_mutex);
    }

    // Sin el mutex: los envíos, que pueden tardar. La pantalla puede leer el estado mientras tanto,
    // y lo que llega entre uno y otro se procesa cuanto antes.
    while ((tx_queue != NULL) && (xQueueReceive(tx_queue, tx_in, 0) == pdTRUE))
    {
        esp_err_t result;

        OPENRIG_TRACE(OPENRIG_TRACE_CLASS, 52);
        result = midi_host_data_tx_blocking(midi_device, tx_in->data, tx_in->length, 50);
        if (result != ESP_OK)
        {
            transport_error_count++;
            ESP_LOGE(TAG, "MIDI transmit failed: %s", esp_err_to_name(result));
        }
        openrig_usb_process_rx();
    }
}

void openrig_usb_step_preset(int delta)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_step_preset(&session, delta);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_select_preset(uint8_t slot)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_select_preset(&session, slot);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_request_blocks(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_request_blocks(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_request_parameters(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_request_parameters(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_parameter(uint8_t parameter, uint8_t value)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 45);
    if (connected)
        openrig_session_set_parameter(&session, parameter, value);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_block_enabled(uint8_t block, uint8_t enabled)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_set_block_enabled(&session, block, enabled);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_toggle_block_enabled(uint8_t block)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_toggle_block_enabled(&session, block);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_block_parameter(uint8_t block, uint8_t index, uint8_t value)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    OPENRIG_TRACE(OPENRIG_TRACE_ROUTER, 46);
    if (connected)
        openrig_session_set_block_parameter(&session, block, index, value);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_tuner(uint8_t enabled)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_set_tuner(&session, enabled);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_toggle_tuner(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE))
        return;
    if (connected)
        openrig_session_set_tuner(&session, !session.tuner_on);
    xSemaphoreGive(state_mutex);
}

uint8_t openrig_usb_tuner_on(void)
{
    uint8_t on = 0;

    if ((state_mutex != NULL) && (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(20)) == pdTRUE))
    {
        on = connected && session.tuner_on;
        xSemaphoreGive(state_mutex);
    }
    return on;
}

void openrig_usb_set_block_type(uint8_t block, uint8_t type)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_block_type(&session, block, type);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_move_block(uint8_t block, int delta)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_move_block(&session, block, delta);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_preset_name(uint8_t slot, const char* name)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_preset_name(&session, slot, name);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_save_preset(uint8_t slot)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_save_preset(&session, slot);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_cab_mic(uint8_t unit, const uint8_t* bytes)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_cab_mic(&session, unit, bytes);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_knob_map(const uint8_t* map)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_knob_map(&session, map);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_send_advanced(uint8_t command, const uint8_t* payload, size_t length)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_send_advanced(&session, command, payload, length);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_tone(const uint8_t* tone)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_tone(&session, tone);
    xSemaphoreGive(state_mutex);
}

// The pedal's own MIDI map (0x36).
void openrig_usb_midi_map_clear(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_midi_map_clear(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_midi_map_add(uint8_t type, uint8_t channel, uint8_t number, uint8_t action, uint8_t arg0,
                              uint8_t arg1)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_midi_map_add(&session, type, channel, number, action, arg0, arg1);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_midi_map_save(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_midi_map_save(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_midi_map_read(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_midi_map_read(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_midi_map_write(const uint8_t* entries, uint8_t count)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_midi_map_write(&session, entries, count);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_copy_slot(uint8_t source, uint8_t target)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_copy_slot(&session, source, target);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_swap_slots(uint8_t first, uint8_t second)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_swap_slots(&session, first, second);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_capture(OpenRigSnapshot* out)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_capture(&session, out);
    xSemaphoreGive(state_mutex);
}

uint8_t openrig_usb_restore(const OpenRigSnapshot* snapshot)
{
    uint8_t accepted = 0;

    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return 0;
    accepted = openrig_session_restore(&session, snapshot);
    xSemaphoreGive(state_mutex);
    return accepted;
}

uint8_t openrig_usb_restoring(void)
{
    uint8_t value = 0;

    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return 0;
    value = openrig_session_restoring(&session);
    xSemaphoreGive(state_mutex);
    return value;
}

// El A/B: la referencia, la foto de trabajo y qué lado suena.
static OpenRigSnapshot usb_ab_other;
static OpenRigSnapshot usb_ab_now;
static uint8_t usb_ab_active;
static uint8_t usb_ab_listening_b;

uint8_t openrig_usb_ab_toggle(void)
{
    uint8_t result = 0;

    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return 0;
    if (openrig_session_restoring(&session))
    {
        xSemaphoreGive(state_mutex);
        return 0;
    }
    if (!usb_ab_active)
    {
        openrig_session_capture(&session, &usb_ab_other);
        usb_ab_active = 1;
        usb_ab_listening_b = 0;
        result = 0;
    }
    else
    {
        openrig_session_capture(&session, &usb_ab_now);
        if (openrig_session_restore(&session, &usb_ab_other))
        {
            usb_ab_other = usb_ab_now;
            usb_ab_listening_b = (uint8_t)(!usb_ab_listening_b);
        }
        result = usb_ab_listening_b ? 1 : 2;
    }
    xSemaphoreGive(state_mutex);
    return result;
}

uint8_t openrig_usb_ab_active(void)
{
    uint8_t value = 0;

    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return 0;
    value = usb_ab_active;
    xSemaphoreGive(state_mutex);
    return value;
}

void openrig_usb_ab_reset(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    usb_ab_active = 0;
    usb_ab_listening_b = 0;
    xSemaphoreGive(state_mutex);
}

void openrig_usb_read_saved(uint8_t slot)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_read_saved(&session, slot);
    xSemaphoreGive(state_mutex);
}

uint8_t openrig_usb_saved(uint8_t slot, OpenRigSnapshot* out)
{
    uint8_t present = 0;

    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return 0;
    present = openrig_session_saved(&session, slot, out);
    xSemaphoreGive(state_mutex);
    return present;
}

void openrig_usb_clear_slot(uint8_t slot)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_clear_slot(&session, slot);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_autosave(uint8_t enabled)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_autosave(&session, enabled);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_request_autosave(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_request_autosave(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_request_state(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_request_fx_state(&session);
    xSemaphoreGive(state_mutex);
}

uint8_t openrig_usb_get_status(OpenRigStatus* status)
{
    const OpenRigProtocolState* protocol = &session.protocol;

    memset(status, 0, sizeof(*status));
    if (state_mutex == NULL)
        return 1;       // todavía no se ha abierto nada: sin pedal, y la pantalla lo dice
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(20)) != pdTRUE)
        return 0;

    status->connected = connected;
    status->usb_error_stage = usb_error_stage;
    status->usb_error_code = usb_error_code;
    status->usb_state = openrig_usb_state();
    status->hello_status = session.hello_status;
    status->role_granted = protocol->role;
    status->request_state = session.request.state;
    status->firmware_major = protocol->firmware_major;
    status->firmware_minor = protocol->firmware_minor;
    status->firmware_patch = protocol->firmware_patch;
    if (protocol->hello_received)
        openrig_caps_from_hello(&status->caps, protocol->firmware_major, protocol->firmware_minor,
                                protocol->firmware_patch, protocol->features, protocol->slots);
    else
        openrig_caps_init(&status->caps);
    status->ping_known = protocol->ping_known;
    status->ping_count = protocol->ping_count;
    status->cpu_pct = protocol->cpu_pct;
    status->temp_c = protocol->temp_c;
    status->booted_from_flash = protocol->booted_from_flash;
    status->board_id = protocol->board_id;
    memcpy(status->chip_uid, protocol->chip_uid, sizeof(status->chip_uid));
    status->active_slot = protocol->active_slot;
    status->presets_known = protocol->presets_known;
    status->blocks_known = protocol->blocks_known;
    status->parameters_known = protocol->parameters_known;
    memcpy(status->preset, protocol->preset, sizeof(status->preset));
    memcpy(status->block, protocol->block, sizeof(status->block));
    memcpy(status->chain_order, protocol->chain_order, sizeof(status->chain_order));
    memcpy(status->parameters, protocol->parameters, sizeof(status->parameters));
    memcpy(status->parameter_valid, protocol->parameter_valid, sizeof(status->parameter_valid));
    status->midi_map_count = protocol->midi_map_count;
    status->midi_map_entries_read = protocol->midi_map_entries_read;
    memcpy(status->midi_map_entry, protocol->midi_map_entry, sizeof(status->midi_map_entry));
    status->block_settings_known = protocol->block_settings_known;
    memcpy(status->block_dyneq, protocol->block_dyneq, sizeof(status->block_dyneq));
    memcpy(status->block_dyneq_valid, protocol->block_dyneq_valid, sizeof(status->block_dyneq_valid));
    memcpy(status->block_eq, protocol->block_eq, sizeof(status->block_eq));
    memcpy(status->block_eq_valid, protocol->block_eq_valid, sizeof(status->block_eq_valid));
    if (protocol->active_slot < OPENRIG_PRESET_COUNT)
        memcpy(status->preset_name, protocol->preset[protocol->active_slot].name, sizeof(status->preset_name));
    status->tuner_on = session.tuner_on;
    status->tuner_active = protocol->tuner_active;
    status->tuner_note = protocol->tuner_note;
    status->tuner_cents = protocol->tuner_cents;
    status->tuner_locked = protocol->tuner_locked;
    status->chain_known = protocol->chain_known;
    memcpy(status->chain_lane, protocol->chain_lane, sizeof(status->chain_lane));
    status->split_enabled = protocol->split_enabled;
    status->split_type = protocol->split_type;
    status->split_xover = protocol->split_xover;
    status->split_level_a = protocol->split_level_a;
    status->split_level_b = protocol->split_level_b;
    status->split_pan_a = protocol->split_pan_a;
    status->split_pan_b = protocol->split_pan_b;
    status->split_flags = protocol->split_flags;
    status->split_blend = protocol->split_blend;
    status->meters_known = protocol->meters_known;
    status->meter_in = protocol->meter_in;
    status->meter_out = protocol->meter_out;
    status->meter_comp_known = protocol->meter_comp_known;
    memcpy(status->meter_comp_gain, protocol->meter_comp_gain, sizeof(status->meter_comp_gain));
    memcpy(status->meter_comp_in, protocol->meter_comp_in, sizeof(status->meter_comp_in));
    memcpy(status->meter_comp_out, protocol->meter_comp_out, sizeof(status->meter_comp_out));
    status->meter_looper_known = protocol->meter_looper_known;
    memcpy(status->meter_looper, protocol->meter_looper, sizeof(status->meter_looper));
    status->meter_block_known = protocol->meter_block_known;
    memcpy(status->meter_block, protocol->meter_block, sizeof(status->meter_block));
    status->meter_out_lim_known = protocol->meter_out_lim_known;
    status->meter_out_lim_gr = protocol->meter_out_lim_gr;
    status->meter_dyneq_known = protocol->meter_dyneq_known;
    memcpy(status->meter_dyneq, protocol->meter_dyneq, sizeof(status->meter_dyneq));
    status->meter_dyneq_per_slot_known = protocol->meter_dyneq_per_slot_known;
    memcpy(status->meter_dyneq_per_slot, protocol->meter_dyneq_per_slot,
           sizeof(status->meter_dyneq_per_slot));
    status->looper_known = protocol->looper_known;
    status->looper_selected = protocol->looper_selected;
    status->looper_memory = protocol->looper_memory;
    memcpy(status->looper_state, protocol->looper_state, sizeof(status->looper_state));
    memcpy(status->looper_level, protocol->looper_level, sizeof(status->looper_level));
    memcpy(status->looper_length, protocol->looper_length, sizeof(status->looper_length));
    status->state_known = protocol->state_known;
    memcpy(status->tempo_div, protocol->tempo_div, sizeof(status->tempo_div));
    status->pedal_bpm_x10 = protocol->pedal_bpm_x10;
    status->type_result_block = protocol->type_result_block;
    status->type_result_status = protocol->type_result_status;
    status->type_result_count = protocol->type_result_count;
    status->name_ack_slot = protocol->name_ack_slot;
    status->name_ack_status = protocol->name_ack_status;
    status->name_ack_count = protocol->name_ack_count;
    status->save_ack_slot = protocol->save_ack_slot;
    status->save_ack_status = protocol->save_ack_status;
    status->save_ack_count = protocol->save_ack_count;
    memcpy(status->cab_mic, protocol->cab_mic, sizeof(status->cab_mic));
    memcpy(status->knob_map, protocol->knob_map, sizeof(status->knob_map));
    status->knob_ack_count = protocol->knob_ack_count;
    status->knob_ack_status = protocol->knob_ack_status;
    status->slot_ack_count = protocol->slot_ack_count;
    status->slot_ack_status = protocol->slot_ack_status;
    status->slot_clear_count = protocol->slot_clear_count;
    status->slot_clear_status = protocol->slot_clear_status;
    memcpy(status->fx_tone, protocol->fx_tone, sizeof(status->fx_tone));
    status->tone_ack_count = protocol->tone_ack_count;
    status->tone_ack_status = protocol->tone_ack_status;
    memcpy(status->eq_ext, protocol->eq_ext, sizeof(status->eq_ext));
    memcpy(status->mtap, protocol->mtap, sizeof(status->mtap));
    memcpy(status->dyneq, protocol->dyneq, sizeof(status->dyneq));
    memcpy(status->eq_cut, protocol->eq_cut, sizeof(status->eq_cut));
    memcpy(status->nam_cal, protocol->nam_cal, sizeof(status->nam_cal));
    status->adv_ack_count = protocol->adv_ack_count;
    status->adv_ack_status = protocol->adv_ack_status;
    status->autosave_known = protocol->autosave_known;
    status->autosave_enabled = protocol->autosave_enabled;
    status->state_count = protocol->state_count;
    status->sent_count = session.sent_count;
    status->received_count = session.received_count;
    status->transport_error_count = transport_error_count;
    xSemaphoreGive(state_mutex);
    return 1;
}

// La vista reducida que usa el enrutado: lo justo del estado del pedal, sin la copia entera.
uint8_t openrig_usb_get_router_view(OpenRigRouterView* out)
{
    const OpenRigProtocolState* protocol = &session.protocol;

    memset(out, 0, sizeof(*out));
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(20)) != pdTRUE))
        return 0;
    memcpy(out->parameters, protocol->parameters, sizeof(out->parameters));
    for (uint8_t block = 0; block < OPENRIG_BLOCK_COUNT; block++)
        out->block_flags[block] = protocol->block[block].flags;
    out->split[0] = protocol->split_enabled;
    out->split[1] = protocol->split_type;
    out->split[2] = protocol->split_xover;
    out->split[3] = protocol->split_level_a;
    out->split[4] = protocol->split_level_b;
    out->split[5] = protocol->split_pan_a;
    out->split[6] = protocol->split_pan_b;
    out->split[7] = protocol->split_flags;
    out->split[8] = protocol->split_blend;
    out->active_slot = protocol->active_slot;
    out->chain_known = protocol->chain_known;
    out->autosave_known = protocol->autosave_known;
    out->autosave_enabled = protocol->autosave_enabled;
    xSemaphoreGive(state_mutex);
    return connected;
}

uint8_t openrig_usb_request(uint8_t command, const uint8_t* payload, size_t length, uint8_t reply_command,
                            uint32_t timeout_ms)
{
    uint8_t accepted = 0;

    if (state_mutex == NULL)
        return 0;
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return 0;
    accepted = openrig_session_request(&session, command, payload, length, reply_command, timeout_ms);
    xSemaphoreGive(state_mutex);
    return accepted;
}

enum OpenRigRequestState openrig_usb_request_take(uint8_t* reply, size_t capacity, size_t* length,
                                                  uint8_t* error_code)
{
    enum OpenRigRequestState state = OPENRIG_REQUEST_IDLE;

    if (length != NULL)
        *length = 0;
    if (error_code != NULL)
        *error_code = 0;
    if (state_mutex == NULL)
        return state;
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return state;

    state = openrig_session_request_state(&session);
    if ((state != OPENRIG_REQUEST_IDLE) && (state != OPENRIG_REQUEST_PENDING) &&
        (state != OPENRIG_REQUEST_SENT))
    {
        size_t reply_length = 0;
        const uint8_t* data = openrig_session_request_reply(&session, &reply_length, error_code);

        if ((data != NULL) && (reply != NULL) && (reply_length <= capacity))
        {
            memcpy(reply, data, reply_length);
            if (length != NULL)
                *length = reply_length;
        }
        openrig_session_request_clear(&session);
    }
    xSemaphoreGive(state_mutex);
    return state;
}

void openrig_usb_request_chain(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_request_chain(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_split(const uint8_t* split, const uint8_t* lanes)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_split(&session, split, lanes);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_looper(uint8_t op, uint8_t a, uint8_t b, uint8_t length)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_looper(&session, op, a, b, length);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_bpm(uint16_t bpm_x10)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_bpm(&session, bpm_x10);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_tap(void)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_tap(&session);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_set_block_division(uint8_t block, uint8_t division)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_set_block_division(&session, block, division);
    xSemaphoreGive(state_mutex);
}

void openrig_usb_request_spectrum(uint8_t block)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return;
    openrig_session_request_spectrum(&session, block);
    xSemaphoreGive(state_mutex);
}

uint8_t openrig_usb_get_spectrum(uint8_t* block, uint8_t* count, uint8_t* bands_in, uint8_t* bands_out)
{
    if ((state_mutex == NULL) || (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50)) != pdTRUE))
        return 0;
    if (block != NULL)
        *block = session.protocol.spectrum_block;
    if (count != NULL)
        *count = session.protocol.spectrum_count;
    if (bands_in != NULL)
        memcpy(bands_in, session.protocol.spectrum_in, OPENRIG_SPECTRUM_BANDS);
    if (bands_out != NULL)
        memcpy(bands_out, session.protocol.spectrum_out, OPENRIG_SPECTRUM_BANDS);
    xSemaphoreGive(state_mutex);
    return 1;
}
