// Qué herramienta arranca la placa. Se recuerda en NVS; cambiarla reinicia.
#pragma once

typedef enum
{
    OPENRIG_MODE_CONTROLLER,        // editor del pedal (el de siempre)
    OPENRIG_MODE_SONGS,             // canciones y setlists (tonex-rig)
} openrig_mode_t;

openrig_mode_t openrig_mode_get(void);              // tras nvs_flash_init
void openrig_mode_switch(openrig_mode_t mode);      // guarda y reinicia
