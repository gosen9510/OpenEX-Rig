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
 * app_main: boot selector para OpenEX Rig.
 * Solo inicializa lo mínimo compartido (NVS, crash, config) y luego delega
 * al modo elegido: controller (OpenEX) o songs (Rig).
 * Cada modo gestiona sus propias dependencias para no colisionar.
 */

#include <stdio.h>
#include <string.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "control.h"
#include "openrig_crash.h"
#include "openrig_select.h"
#include "openrig_mode.h"
#include "metrics.h"
#include "songs.h"
#include "controller_start.h"

static const char *TAG = "app_main";

void app_main(void)
{
    ESP_LOGI(TAG, "ToneX One Controller App start");

    openrig_crash_start();
    control_load_config();
    metrics_start();

    if (esp_reset_reason() == ESP_RST_POWERON)
    {
        openrig_select_run(control_get_config_item_int(CONFIG_ITEM_SCREEN_ROTATION) == SCREEN_ROTATION_180);
        return;
    }

    if (openrig_mode_get() == OPENRIG_MODE_SONGS)
    {
        songs_start(control_get_config_item_int(CONFIG_ITEM_SCREEN_ROTATION) == SCREEN_ROTATION_180);
        return;
    }

    controller_start(control_get_config_item_int(CONFIG_ITEM_SCREEN_ROTATION) == SCREEN_ROTATION_180);
}
