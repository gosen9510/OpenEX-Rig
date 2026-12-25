/*
  El borrador del preset en la NVS de la placa. Ver openrig_draft.h.
*/

#include "esp_err.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "openrig_draft.h"

#define OPENRIG_DRAFT_NVS_NAMESPACE "storage"
#define OPENRIG_DRAFT_NVS_KEY       "draft"       // la foto del preset
#define OPENRIG_DRAFT_NVS_SLOT_KEY  "draft_s"     // el preset al que pertenece

// El slot va en su propia clave, y la foto se lee y se escribe directamente en el búfer de quien
// llama: así el módulo no gasta 1 KB de RAM fija.
void openrig_draft_save(uint8_t slot, const OpenRigSnapshot* snapshot)
{
    nvs_handle_t handle;

    if ((snapshot == NULL) || (nvs_open(OPENRIG_DRAFT_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK))
        return;
    nvs_set_u8(handle, OPENRIG_DRAFT_NVS_SLOT_KEY, slot);
    nvs_set_blob(handle, OPENRIG_DRAFT_NVS_KEY, snapshot, sizeof(*snapshot));
    nvs_commit(handle);
    nvs_close(handle);
}

uint8_t openrig_draft_load(uint8_t slot, OpenRigSnapshot* out)
{
    nvs_handle_t handle;
    size_t size = sizeof(*out);
    uint8_t stored = 0xFF;
    uint8_t present = 0;

    if ((out == NULL) || (nvs_open(OPENRIG_DRAFT_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK))
        return 0;
    if ((nvs_get_u8(handle, OPENRIG_DRAFT_NVS_SLOT_KEY, &stored) == ESP_OK) && (stored == slot))
        present = (uint8_t)((nvs_get_blob(handle, OPENRIG_DRAFT_NVS_KEY, out, &size) == ESP_OK) &&
                            (size == sizeof(*out)));
    nvs_close(handle);
    return present;
}

void openrig_draft_clear(uint8_t slot)
{
    nvs_handle_t handle;
    uint8_t stored = 0xFF;

    if (nvs_open(OPENRIG_DRAFT_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK)
        return;
    // Solo se borra si el borrador guardado es de este preset: el de otro sigue valiendo.
    if ((nvs_get_u8(handle, OPENRIG_DRAFT_NVS_SLOT_KEY, &stored) == ESP_OK) && (stored == slot))
    {
        nvs_erase_key(handle, OPENRIG_DRAFT_NVS_KEY);
        nvs_erase_key(handle, OPENRIG_DRAFT_NVS_SLOT_KEY);
        nvs_commit(handle);
    }
    nvs_close(handle);
}