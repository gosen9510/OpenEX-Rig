/*
  Controles táctiles que sustituyen a un slider sin cambiar su lógica: el slider queda oculto y
  guarda el valor; los botones lo mueven y le mandan sus eventos (VALUE_CHANGED y RELEASED).
*/
#pragma once

#include "lvgl.h"
#include "openrig_units.h"

typedef enum
{
    OPENRIG_CONTROL_SLIDER = 0,   // el slider tal cual
    OPENRIG_CONTROL_STEPPER,      // botones - y + a los lados del hueco del slider
    OPENRIG_CONTROL_BUTTONS,      // un botón por opción (hasta 8)
    OPENRIG_CONTROL_GRID,         // un botón que abre la rejilla de opciones
    OPENRIG_CONTROL_KEYPAD,       // slider y un botón que abre el teclado numérico
    OPENRIG_CONTROL_NUMBER        // un botón con el número; abre -10 -1 +1 +10
} OpenRigControlMode;

typedef struct OpenRigControl OpenRigControl;

// El hueco (x, y, ancho, alto) es del padre del slider. Vive mientras viva el slider.
OpenRigControl* openrig_control_create(lv_obj_t* slider, lv_coord_t x, lv_coord_t y, lv_coord_t width,
                                       lv_coord_t height);
// `map` es un mapa de lv_btnmatrix que no cambia (BUTTONS y GRID); `unit` es la del teclado.
void openrig_control_set(OpenRigControl* control, OpenRigControlMode mode, const char** map, OpenRigUnit unit);
// Oculta todo, el slider incluido.
void openrig_control_hide(OpenRigControl* control);
// Refleja el valor y el estado del slider. Barato si nada cambió.
void openrig_control_sync(OpenRigControl* control);
// Cierra el teclado o la rejilla si están abiertos.
void openrig_control_close_popup(void);
// El mapa de opciones de una unidad por pasos; NULL si la unidad no es de opciones.
const char** openrig_control_unit_map(OpenRigUnit unit);
// En NUMBER: cómo se muestra el número. `offset` se suma; si el valor es `special` se ve `text`.
void openrig_control_number_format(OpenRigControl* control, int8_t offset, int16_t special, const char* text);
