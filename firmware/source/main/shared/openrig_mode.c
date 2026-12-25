#include "openrig_mode.h"

#include <stdint.h>

#include "esp_log.h"
#include "esp_system.h"
#include "nvs.h"
#include "openrig_crash.h"

static const char* TAG = "mode";

openrig_mode_t openrig_mode_get(void)
{
    nvs_handle_t handle;
    uint8_t mode = OPENRIG_MODE_CONTROLLER;
    const OpenRigCrashInfo* crash = openrig_crash_info();

    // Si el modo canciones se cae una y otra vez, desde él no se podría salir.
    if (crash->known && (crash->count >= 2))
    {
        ESP_LOGW(TAG, "Crashed twice in a row, starting the controller mode");
        return OPENRIG_MODE_CONTROLLER;
    }
    if (nvs_open("openrig", NVS_READONLY, &handle) == ESP_OK)
    {
        nvs_get_u8(handle, "mode", &mode);
        nvs_close(handle);
    }
    return (mode == OPENRIG_MODE_SONGS) ? OPENRIG_MODE_SONGS : OPENRIG_MODE_CONTROLLER;
}

void openrig_mode_switch(openrig_mode_t mode)
{
    nvs_handle_t handle;

    if (nvs_open("openrig", NVS_READWRITE, &handle) != ESP_OK)
    {
        ESP_LOGE(TAG, "Can't save the mode");
        return;
    }
    if ((nvs_set_u8(handle, "mode", (uint8_t)mode) == ESP_OK) && (nvs_commit(handle) == ESP_OK))
    {
        nvs_close(handle);
        esp_restart();
    }
    nvs_close(handle);
}
