/*
 * Copyright (C) 2024  Greg Smith
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *        http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Initialización exclusiva del modo controller (OpenEX).
 * Se llama desde app_main() tras elegir el modo en la pantalla de selección.
 * Cada modo gestiona sus propias dependencias para no colisionar con el otro.
 */

#include <stdio.h>
#include <string.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "lvgl.h"
#include "esp_vfs.h"
#include "esp_vfs_fat.h"
#include "esp_ota_ops.h"
#include "sys/param.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_crc.h"
#include "esp_now.h"
#include "driver/i2c_master.h"
#include "esp_intr_alloc.h"
#include "usb/usb_host.h"
#include "esp_private/periph_ctrl.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

#include "control.h"
#include "task_priorities.h"
#include "usb_comms.h"
#include "openrig_crash.h"
#include "display.h"
#include "footswitches.h"
#include "midi_control.h"
#include "CH422G.h"
#include "LP5562.h"
#include "midi_serial.h"
#include "leds.h"
#include "tonex_params.h"
#include "platform_common.h"
#include "store.h"
#include "net.h"
#include "main.h"

#define I2C_MASTER_FREQ_HZ              400000
#define I2C_MASTER_TX_BUF_DISABLE       0
#define I2C_MASTER_RX_BUF_DISABLE       0

#define I2C_CLR_BUS_SCL_NUM            (9)
#define I2C_CLR_BUS_HALF_PERIOD_US     (5)

static const char *TAG = "controller";

SemaphoreHandle_t I2CMutex_1;
SemaphoreHandle_t I2CMutex_2;
static lv_disp_drv_t disp_drv;
static i2c_master_bus_handle_t ic2_bus_handle_1;
static i2c_master_bus_handle_t ic2_bus_handle_2;

static esp_err_t i2c_master_init(i2c_master_bus_handle_t *bus_handle, uint32_t port, uint32_t scl_pin, uint32_t sda_pin);

/* i2c_master_reset removido */
    /* removido */
    /* removido */

static esp_err_t i2c_master_init(i2c_master_bus_handle_t *bus_handle, uint32_t port, uint32_t scl_pin, uint32_t sda_pin)
{
    esp_err_t res;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = port,
        .sda_io_num = sda_pin,
        .scl_io_num = scl_pin,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    res = i2c_new_master_bus(&bus_config, bus_handle);
    return res;
}

esp_err_t i2c_master_reset(void)
{
    int sda_io = I2C_MASTER_1_SDA_IO;
    int scl_io = I2C_MASTER_1_SCL_IO;
    const int scl_half_period = I2C_CLR_BUS_HALF_PERIOD_US;

    ESP_LOGI(TAG, "I2C bus reset");

    i2c_master_bus_reset(ic2_bus_handle_1);
    i2c_del_master_bus(ic2_bus_handle_1);

    gpio_set_direction(scl_io, GPIO_MODE_OUTPUT_OD);
    gpio_set_direction(sda_io, GPIO_MODE_INPUT_OUTPUT_OD);

    gpio_set_level(scl_io, 0);
    gpio_set_level(sda_io, 1);
    esp_rom_delay_us(scl_half_period);

    if (!gpio_get_level(sda_io))
    {
        ESP_LOGI(TAG, "I2C bus clearing stuck SDA");
    }

    int i = 0;
    while (!gpio_get_level(sda_io) && (i++ < I2C_CLR_BUS_SCL_NUM))
    {
        gpio_set_level(scl_io, 1);
        esp_rom_delay_us(scl_half_period);
        gpio_set_level(scl_io, 0);
        esp_rom_delay_us(scl_half_period);
    }

    gpio_set_level(sda_io, 0);
    gpio_set_level(scl_io, 1);
    esp_rom_delay_us(scl_half_period);
    gpio_set_level(sda_io, 1);

    return i2c_master_init(&ic2_bus_handle_1, I2C_MASTER_NUM_1, I2C_MASTER_1_SCL_IO, I2C_MASTER_1_SDA_IO);
}

// La biblioteca de canciones se carga en su propia tarea: la pila de app_main es corta para
// littleFS y cJSON. La tarea se borra al terminar y devuelve la RAM.
static void library_task(void* arg)
{
    (void)arg;
    if (store_start() != ESP_OK)
    {
        ESP_LOGE(TAG, "Song library not available");
    }
    net_start();
    vTaskDelete(NULL);
}

void controller_start(bool upside_down)
{
    (void)upside_down;

    ESP_LOGI(TAG, "Controller mode start");

    I2CMutex_1 = xSemaphoreCreateMutex();
    if (I2CMutex_1 == NULL)
    {
        ESP_LOGE(TAG, "I2C Mutex 1 create failed!");
    }

    I2CMutex_2 = xSemaphoreCreateMutex();
    if (I2CMutex_2 == NULL)
    {
        ESP_LOGE(TAG, "I2C Mutex 2 create failed!");
    }

    ESP_ERROR_CHECK(i2c_master_init(&ic2_bus_handle_1, I2C_MASTER_NUM_1, I2C_MASTER_1_SCL_IO, I2C_MASTER_1_SDA_IO));
    ESP_LOGI(TAG, "I2C 1 initialized successfully");

    if (I2C_MASTER_2_SCL_IO != -1)
    {
        ESP_ERROR_CHECK(i2c_master_init(&ic2_bus_handle_2, I2C_MASTER_NUM_2, I2C_MASTER_2_SCL_IO, I2C_MASTER_2_SDA_IO));
        ESP_LOGI(TAG, "I2C 2 initialized successfully");
    }

    ESP_LOGI(TAG, "Init Params");
    tonex_params_init();

    ESP_LOGI(TAG, "Init Control");
    control_init();

    ESP_LOGI(TAG, "Init Platform");
    platform_init(ic2_bus_handle_1, I2CMutex_1, &disp_drv);

    ESP_LOGI(TAG, "Init Display");
    display_init(ic2_bus_handle_1, I2CMutex_1, &disp_drv);

    ESP_LOGI(TAG, "Init footswitches");
    if (EXTERNAL_IO_EXPANDER_BUS == I2C_MASTER_NUM_1)
    {
        footswitches_init(ic2_bus_handle_1, EXTERNAL_IO_EXPANDER_MUTEX);
    }
    else
    {
        footswitches_init(ic2_bus_handle_2, EXTERNAL_IO_EXPANDER_MUTEX);
    }

    if (control_get_config_item_int(CONFIG_ITEM_BT_MODE) != BT_MODE_DISABLED)
    {
        ESP_LOGI(TAG, "Init MIDI BT");
        midi_init();
    }
    else
    {
        ESP_LOGI(TAG, "MIDI BT disabled");
    }

    if (control_get_config_item_int(CONFIG_ITEM_MIDI_ENABLE))
    {
        ESP_LOGI(TAG, "Init MIDI Serial");
        midi_serial_init();
    }
    else
    {
        ESP_LOGI(TAG, "Serial MIDI disabled");
    }

    ESP_LOGI(TAG, "Init USB (free heap %u KB, largest DMA block %u KB)",
             (unsigned)(esp_get_free_heap_size() / 1024U),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024U));
    init_usb_comms();
    ESP_LOGI(TAG, "USB started (free heap %u KB, largest DMA block %u KB)",
             (unsigned)(esp_get_free_heap_size() / 1024U),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DMA) / 1024U));

    if (xTaskCreate(library_task, "library", 6 * 1024, NULL, 2, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "Library task create failed");
    }
}