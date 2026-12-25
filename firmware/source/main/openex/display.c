/*
 Copyright (C) 2024  Greg Smith
 Modified 2026 by gosen9510: reduced to the LVGL glue used by OpenEX | RIG.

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

#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "lvgl.h"
#include "display.h"
#include "openrig_ui.h"
#include "platform_common.h"
#include "task_priorities.h"

static const char *TAG = "app_display";

#define DISPLAY_TASK_STACK_SIZE         (8 * 1024)
#define DISPLAY_LVGL_TICK_PERIOD_MS     2

static SemaphoreHandle_t I2CMutexHandle;
static SemaphoreHandle_t lvgl_mux = NULL;
static lv_disp_drv_t* disp_drv;

void display_lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map)
{
    esp_lcd_panel_handle_t panel_handle = (esp_lcd_panel_handle_t) drv->user_data;

    // let platform adjust area
    platform_adjust_display_flush_area((lv_area_t*)area);

    // pass the draw buffer to the driver
    esp_lcd_panel_draw_bitmap(panel_handle, area->x1, area->y1, area->x2 + 1, area->y2 + 1, color_map);
    lv_disp_flush_ready(drv);
}

bool display_notify_lvgl_flush_ready(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_io_event_data_t *edata, void *user_ctx)
{
    lv_disp_flush_ready(disp_drv);
    return false;
}

bool display_on_vsync_event(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_data_t *event_data, void *user_data)
{
    return false;
}

void __attribute__((weak)) display_lvgl_touch_cb(lv_indev_drv_t * drv, lv_indev_data_t * data)
{
    esp_lcd_touch_point_data_t points[1] = {0};
    uint8_t touchpad_cnt = 0;
    bool touchpad_pressed = false;

    // poll the driver chip
    if (xSemaphoreTake(I2CMutexHandle, (TickType_t)10) == pdTRUE)
    {
        if (esp_lcd_touch_read_data(drv->user_data) == ESP_OK)
        {
            if (esp_lcd_touch_get_data(drv->user_data, points, &touchpad_cnt, 1) == ESP_OK)
            {
                touchpad_pressed = (touchpad_cnt > 0);
            }
        }

        xSemaphoreGive(I2CMutexHandle);
    }
    else
    {
        ESP_LOGE(TAG, "Touch cb mutex timeout");
    }

    if (touchpad_pressed)
    {
        data->point.x = points[0].x;
        data->point.y = points[0].y;

        // allow platform to adjust if needed
        platform_adjust_touch_coords(&data->point.x, &data->point.y);
        data->state = LV_INDEV_STATE_PR;
    }
    else
    {
        data->state = LV_INDEV_STATE_REL;
    }
}

static void display_increase_lvgl_tick(void *arg)
{
    lv_tick_inc(DISPLAY_LVGL_TICK_PERIOD_MS);
}

bool display_lvgl_lock(int timeout_ms)
{
    // -1 blocks until the mutex is free
    const TickType_t timeout_ticks = (timeout_ms == -1) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(lvgl_mux, timeout_ticks) == pdTRUE;
}

void display_lvgl_unlock(void)
{
    xSemaphoreGiveRecursive(lvgl_mux);
}

// Status hooks called by the inherited control and MIDI code. The OpenEX | RIG interface reads its
// state from the editor session, so these have nothing to draw.
void UI_SetUSBStatus(uint8_t state) {}
void UI_SetBTStatus(uint8_t state) {}
void UI_SetWiFiStatus(uint8_t state) {}
void UI_SetUSBHubStatus(uint8_t state) {}
void UI_SetTunerState(uint8_t state) {}
void UI_SetPresetLabel(uint16_t index, char* name) {}
void UI_SetTunerFrequencies(float error, float ref_freq, uint8_t midi_note) {}
void UI_SetBankIndex(uint16_t index) {}
void UI_SetAmpSkin(uint16_t index) {}
void UI_SetPresetDescription(char* text) {}
void UI_SetDebugText(char* text) {}
void UI_RefreshParameterValues(void) {}

static void display_task(void *arg)
{
    ESP_LOGI(TAG, "Display task start");

    while (1)
    {
        // LVGL APIs are not thread-safe
        if (display_lvgl_lock(1000))
        {
            lv_task_handler();
            openrig_ui_refresh();
            display_lvgl_unlock();
        }
        else
        {
            ESP_LOGW(TAG, "Display lock timeout");
        }

        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

void display_init(i2c_master_bus_handle_t bus_handle, SemaphoreHandle_t I2CMutex, lv_disp_drv_t* pdisp_drv)
{
    I2CMutexHandle = I2CMutex;
    disp_drv = pdisp_drv;

    lvgl_mux = xSemaphoreCreateRecursiveMutex();
    assert(lvgl_mux);

    // Tick interface for LVGL (esp_timer, 2 ms)
    const esp_timer_create_args_t lvgl_tick_timer_args = {
        .callback = &display_increase_lvgl_tick,
        .name = "lvgl_tick"
    };

    esp_timer_handle_t lvgl_tick_timer = NULL;
    ESP_ERROR_CHECK(esp_timer_create(&lvgl_tick_timer_args, &lvgl_tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(lvgl_tick_timer, DISPLAY_LVGL_TICK_PERIOD_MS * 1000));

    vTaskDelay(pdMS_TO_TICKS(10));

    ESP_LOGI(TAG, "Init OpenRig UI");
    openrig_ui_init();

    xTaskCreatePinnedToCore(display_task, "Dsp", DISPLAY_TASK_STACK_SIZE, NULL, DISPLAY_TASK_PRIORITY, NULL, 1);
}
