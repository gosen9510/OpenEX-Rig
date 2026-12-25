/*
 Copyright (C) 2025  Greg Smith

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


#include <inttypes.h>
#include <string.h>
#include <stdlib.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "usb/usb_host.h"
#include "nvs_flash.h"
#include "esp_vfs.h"
#include "esp_vfs_fat.h"
#include "esp_ota_ops.h"
#include "sys/param.h"
#include "main.h"
#include "control.h"
#include "usb_comms.h"
#include "usb/usb_host.h"
#include "tonex_params.h"
#include "openrig_usb.h"
#include "midi_helper.h"
#include "openrig_midi_learn.h"
#include "openrig_trace.h"
#include "midi_helper_tonex.h"
#include "display.h"

static const char *TAG = "app_midi_helper";

/****************************************************************************
* NAME:        
* DESCRIPTION: 
* PARAMETERS:  
* RETURN:      
* NOTES:       
*****************************************************************************/
float midi_helper_scale_midi_to_float(uint16_t param_index, uint8_t midi_value)
{
    //Alteração realizada para não usar mais a função tonex_params_get_min_max.
    //A função agora irá retornar valores convertidos de acordo com a medida do campo.
    //By: Wilson Baião 05/11/2026
    
    // float min;
    // float max;

    // // scale 0..127 midi value to param
    // return min + (((float)midi_value / 127.0f) * (max - min));
    float min = 0.0f;
    float max = 0.0f;
    esp_err_t err;

    // // get this params min/max values
    // tonex_params_get_min_max(param_index, &min, &max);
 
    err = tonex_params_get_min_max(param_index, &min, &max);
 
    if (err != ESP_OK)
    {
        ESP_LOGW(TAG, "Unable to get parameter %u range for MIDI scaling", (unsigned)param_index);
        return 0.0f;
    }
 
    // scale 0..127 midi value to param
    return min + (((float)midi_value / 127.0f) * (max - min));

}

/****************************************************************************
* NAME:        
* DESCRIPTION: 
* PARAMETERS:  
* RETURN:      
* NOTES:       
*****************************************************************************/
float midi_helper_boolean_midi_to_float(uint8_t midi_value)
{
    if (midi_value == MIDI_BOOL_ENABLE)
    {
        return 1.0f;
    }
    else
    {
        return 0.0f;
    }
}

/****************************************************************************
* NAME:        
* DESCRIPTION: 
* PARAMETERS:  
* RETURN:      
* NOTES:       
*****************************************************************************/
esp_err_t midi_helper_adjust_param_via_midi(uint8_t change_num, uint8_t midi_value)
{
#if CONFIG_TONEX_CONTROLLER_OPENRIG_CONTROLLER
    // Proof of concept: external MIDI does not control the OpenRig pedal.
    if (usb_get_connected_modeller_type() == AMP_MODELLER_OPENRIG_TONEX_ONE)
        return ESP_ERR_NOT_SUPPORTED;
#endif

    switch (usb_get_connected_modeller_type())
    {
        case AMP_MODELLER_TONEX_ONE:        // fallthrough
        case AMP_MODELLER_TONEX:            // fallthrough
        case AMP_MODELLER_TONEX_ONE_PLUS:   // fallthrough
        case AMP_MODELLER_TONEX_PLUG:
        default:
        {
            return midi_helper_tonex_adjust_param_via_midi(change_num, midi_value);
        } break;

    }
}

/****************************************************************************
* NAME:        
* DESCRIPTION: 
* PARAMETERS:  
* RETURN:      
* NOTES:       
*****************************************************************************/
uint16_t midi_helper_get_param_for_change_num(uint8_t change_num, uint8_t midi_value_1, uint8_t midi_value_2)
{
#if CONFIG_TONEX_CONTROLLER_OPENRIG_CONTROLLER
    if (usb_get_connected_modeller_type() == AMP_MODELLER_OPENRIG_TONEX_ONE)
        return TONEX_UNKNOWN;
#endif

    switch (usb_get_connected_modeller_type())
    {
        case AMP_MODELLER_TONEX_ONE:        // fallthrough
        case AMP_MODELLER_TONEX:            // fallthrough
        case AMP_MODELLER_TONEX_ONE_PLUS:   // fallthrough
        case AMP_MODELLER_TONEX_PLUG:
        default:
        {
            return midi_helper_tonex_get_param_for_change_num(change_num, midi_value_1, midi_value_2);
        } break;

    }    
}

/****************************************************************************
* NAME:        
* DESCRIPTION: 
* PARAMETERS:  
* RETURN:      
* NOTES:       
*****************************************************************************/
static openrig_midi_learn_callback_t learn_callback = NULL;

// Lo que llega por MIDI se guarda en una cola y lo saca una tarea propia, con su pila. El
// enrutado de la placa (openrig_router) copia el estado entero del pedal y espera el mutex de la
// sesión, y eso no cabe ni puede hacerse dentro de la tarea del Bluetooth o de la serie, que se
// quedaban sin pila (reinicio) y bloquedas (todo se volvía lento).
#define OPENRIG_MIDI_QUEUE_LENGTH   64
#define OPENRIG_MIDI_TASK_STACK     (4 * 1024)
// En el modo canciones las acciones (stage.c) corren en esta tarea, y no hay tarea de control.
#define OPENRIG_MIDI_TASK_STACK_SONGS (6 * 1024)
#define OPENRIG_MIDI_TASK_PRIORITY  (tskIDLE_PRIORITY + 5)

typedef struct
{
    uint8_t type;
    uint8_t channel;
    uint8_t number;
    uint8_t value;
} openrig_midi_message_t;

static QueueHandle_t midi_queue = NULL;
// Lo que le queda libre a la pila de la tarea del MIDI, en bytes (lo que se mide es el mínimo).
static uint32_t midi_stack_free;

static void midi_helper_task(void* arg)
{
    openrig_midi_message_t message;

    (void)arg;
    for (;;)
    {
        if (xQueueReceive(midi_queue, &message, portMAX_DELAY) == pdTRUE)
        {
            midi_stack_free = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
            OPENRIG_TRACE(OPENRIG_TRACE_MIDI, 30);
            if (learn_callback != NULL)
                learn_callback(message.type, message.channel, message.number, message.value);
        }
    }
}

uint32_t openrig_midi_stack_free(void)
{
    return midi_stack_free;
}

// Manda un mensaje a la cola sin esperar: si está llena, el mensaje se pierde.
static void midi_helper_dispatch(uint8_t type, uint8_t channel, uint8_t number, uint8_t value)
{
    openrig_midi_message_t message = { type, channel, number, value };

    OPENRIG_TRACE(OPENRIG_TRACE_MIDI, 20);
    if (midi_queue != NULL)
        xQueueSend(midi_queue, &message, 0);
    else if (learn_callback != NULL)
        learn_callback(type, channel, number, value);
}

void openrig_midi_set_learn_callback(openrig_midi_learn_callback_t callback)
{
    learn_callback = callback;
    if (midi_queue == NULL)
    {
        midi_queue = xQueueCreate(OPENRIG_MIDI_QUEUE_LENGTH, sizeof(openrig_midi_message_t));
        if (midi_queue != NULL)
            xTaskCreatePinnedToCore(midi_helper_task, "MIDIRX",
                                    control_is_running() ? OPENRIG_MIDI_TASK_STACK : OPENRIG_MIDI_TASK_STACK_SONGS, NULL,
                                    OPENRIG_MIDI_TASK_PRIORITY, NULL, 1);
    }
}

uint8_t midi_helper_process_incoming_data(uint8_t* data, uint8_t length, uint8_t midi_channel, uint8_t enable_CC)
{
    uint8_t bytes_processed = 0;
    uint8_t command;
    uint8_t channel;
    uint8_t* ptr = data;
    uint8_t header_found = 0;
    // Un knob manda decenas de mensajes por segundo: el registro por mensaje se queda en DEBUG, que
    // no se compila en la placa. Con el registro a INFO, la tarea del Bluetooth se quedaba
    // escribiendo en el puerto serie por cada mensaje.
    ESP_LOGD(TAG, "Midi incoming data len: %d: ", (int)length);
    ESP_LOG_BUFFER_HEX_LEVEL(TAG, data, length, ESP_LOG_DEBUG);
    DEBUG_LOG_MIDI("Midi data RX");

    // make sure we have enough data
    if (length < 2)
    {
        ESP_LOGW(TAG, "Midi incoming wrong length %d", (int)length);
        return 0;
    }

    // an optional 1 byte header could be included, with 0b10xxxxxx
    // in this case, the next byte must also have bit 7 set
    if (((data[0] & 0x80) != 0) && ((data[0] & 0x40) == 0) && ((data[1] & 0x80) != 0))
    {
        // found header, skip it
        bytes_processed++;
        ptr++;

        header_found = 1;
    }

    // loop remaining bytes
    while (bytes_processed < length)
    {
        // if bit 7 is set, it's another timestamp low byte
        if (header_found && ((*ptr & 0x80) != 0))
        {
            // skip timestamp LSB and keep going
            ptr++;
            bytes_processed++;
        }

        // get Midi channel
        channel = *ptr & 0x0F;

        // get the command
        command = *ptr & 0xF0;

        //ESP_LOGW(TAG, "Midi incoming command: %02X, channel: %d", command, (int)channel);

        // this status byte is now processed, skip it
        ptr++;
        bytes_processed++;

        // check the command
        switch (command)
        {
            case 0xC0:
            {
                DEBUG_LOG_MIDI("Midi data PC");

                if (bytes_processed >= length)
                    return 0;           // un program change sin su byte

                // Program change Should be 0xC0 XX (XX = preset index, 0-based)
                midi_helper_dispatch(3, channel, *ptr, 0);
                if (control_is_running() && (channel == midi_channel))
                {
                    //ESP_LOGW(TAG, "Midi PC val %d", (int)*ptr);

                    // load the mapped value for this program change value
                    uint8_t map_val = control_get_pc_map()[*ptr];

                    // set preset
                    control_request_preset_index(map_val); 
                }
                else
                {
                    DEBUG_LOG_MIDI("Midi wrong chan");
                }

                ptr++;
                bytes_processed++;
            } break;

            case 0xB0:
            {
                // Control Change message
                uint8_t change_num;
                uint8_t value;

                if ((uint16_t)(bytes_processed + 2) > length)
                    return 0;           // un CC sin sus dos bytes: no se lee más allá del búfer
                change_num = *ptr++;
                value = *ptr++;
                bytes_processed += 2;

                DEBUG_LOG_MIDI("Midi data CC");

                midi_helper_dispatch(2, channel, change_num, value);
                if (enable_CC && control_is_running() && (channel == midi_channel))
                {
                    OPENRIG_TRACE(OPENRIG_TRACE_MIDI, 15);
                    midi_helper_adjust_param_via_midi(change_num, value);
                }

                // control change messages can be multiple appended together, 2 bytes each.
                while ((uint16_t)(bytes_processed + 2) <= length)
                {
                    // if MSB bit is set, it's a new timestamp, break out to process in main loop
                    if ((*ptr & 0x80) != 0)
                    {
                        break;
                    }
                    else
                    {
                        // process next CC
                        uint8_t change_num = *ptr++;
                        uint8_t value = *ptr++;
                        bytes_processed += 2;

                        midi_helper_dispatch(2, channel, change_num, value);
                        if (enable_CC && control_is_running() && (channel == midi_channel)) 
                        {
                            midi_helper_adjust_param_via_midi(change_num, value);
                        }
                    }
                }
            } break;

            case 0x90:
            case 0x80:
            {
                // Note on and note off: the editor learns them; the pedal ignores notes.
                uint8_t note;
                uint8_t value;

                if ((uint16_t)(bytes_processed + 2) > length)
                    return 0;           // una nota sin sus dos bytes
                note = *ptr++;
                value = *ptr++;
                bytes_processed += 2;

                DEBUG_LOG_MIDI("Midi data note");
                midi_helper_dispatch(1, channel, note, value);
            } break;

            default:
            {
                ESP_LOGW(TAG, "Midi incoming unexpected command %02X", (int)command);
                DEBUG_LOG_MIDI("Midi data unexpected");
            } break;
        }
    }

    return 1;
}
