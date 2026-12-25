/*
  Cuándo se ejecuta una acción de un mapa MIDI: al pulsar, al soltar (tap), tras aguantar (hold)
  o siguiendo el valor del control (por valor).

  Lógica pura, sin dependencias de la placa, para poder probarla en el host. Las reglas salen
  del firmware del pedal (midi_map.h: los modos de pulsación y el bit de «por valor») y del
  driver de la app (press_for / switch_of).
*/

#pragma once

#include <stdint.h>

#define OPENRIG_PRESS_HOLD_MS      600u   // 0,6 s, como el pedal y la app

#define OPENRIG_PRESS_ANY          0u     // en la pulsación
#define OPENRIG_PRESS_TAP          1u     // al soltar antes de 0,6 s
#define OPENRIG_PRESS_HOLD         2u     // al llevar 0,6 s abajo

#define OPENRIG_PRESS_RUN_NO       0u
#define OPENRIG_PRESS_RUN_YES      1u

typedef struct
{
    uint8_t down;         // el control está abajo
    uint8_t hold_done;    // el hold ya saltó
    uint32_t down_ms;     // cuándo bajó
} OpenRigPressTimer;

void openrig_press_reset(OpenRigPressTimer* timer);

// El modo que aplica de verdad: el pedido, o «en la pulsación» cuando la acción no admite
// tap/hold (continuas y freeze), el control no tiene soltar (program change) o la entrada
// va «por valor».
uint8_t openrig_press_mode(uint8_t mode, uint8_t action, uint8_t type, uint8_t by_value);

// Qué hacer con este mensaje: 1 = ejecutar la acción.
uint8_t openrig_press_on_message(OpenRigPressTimer* timer, uint8_t mode, uint8_t pressed,
                                 uint8_t released, uint32_t now_ms);

// Qué hacer porque el control lleva 0,6 s abajo (solo el modo hold): 1 = ejecutar la acción.
uint8_t openrig_press_on_tick(OpenRigPressTimer* timer, uint8_t mode, uint32_t now_ms);

// Las acciones que admiten tap/hold.
uint8_t openrig_press_allows_mode(uint8_t action);

// Las acciones que se pueden poner en ON o en OFF por valor. Solo las que la placa sabe poner
// en un estado concreto: los loops en reverso o a media velocidad también se conmutan, pero la
// placa no lee su estado, así que no puede fijarlos.
uint8_t openrig_press_is_switch(uint8_t action);

// Las acciones cuyo «por valor» lee el pedal en su tabla (fw/midi_map.h: mm_by_value). Ahí
// también entran los loops en reverso o a media velocidad: quien lo ejecuta es el pedal, que sí
// lee su estado.
uint8_t openrig_press_pedal_switch(uint8_t action);

// El arg1 que guarda la tabla del pedal: el de la propia acción (el bloque en los bits 3..6 de la
// acción 25) más el «por valor» (bit 0) y el modo de pulsación (bits 1..2), cada uno solo si la
// acción lo admite. Las acciones continuas usan arg1 para su índice, así que ahí no se toca nada
// (fw/midi_map.h: midi_map_press_mode y mm_by_value; app: pedal_map_arg1).
uint8_t openrig_press_pedal_arg1(uint8_t action, uint8_t arg1, uint8_t press, uint8_t by_value);
