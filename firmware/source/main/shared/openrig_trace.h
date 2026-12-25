/*
  Las marcas que sobreviven a un reinicio por panic: dicen en qué paso se quedó cada tarea antes de
  morir. Una sola marca global no vale: la pantalla refresca cada 40 ms y pisa la de las demás. Se
  enseñan en la línea de telemetría del Stage cuando no hay pedal, junto con el motivo del reinicio
  y, si lo hubo, la tarea y la dirección del panic (openrig_crash.h). No tocar desde las tareas: es
  solo para depurar.
*/

#ifndef OPENRIG_TRACE_H
#define OPENRIG_TRACE_H

#include <stdint.h>

#include "esp_attr.h"

// Una marca por tarea, para que ninguna pise la de otra.
enum OpenRigTraceTask
{
    OPENRIG_TRACE_DISPLAY = 0,   // la tarea de la pantalla
    OPENRIG_TRACE_CLASS,         // la tarea de clase del USB
    OPENRIG_TRACE_MIDI,          // la tarea del MIDI (MIDIRX) y el Bluetooth
    OPENRIG_TRACE_USBMIDI,       // la tarea USB-MIDI del driver: la recepción
    OPENRIG_TRACE_ROUTER,        // el enrutado y las acciones que salen de él, sea cual sea la tarea
    OPENRIG_TRACE_TASKS
};

// La definición lleva RTC_NOINIT_ATTR (vive en la RAM del RTC y sobrevive a un panic); aquí solo se
// declara, sin el atributo: el de la cabecera y el de la definición se pondrían en secciones
// distintas y el compilador no lo deja.
extern uint32_t openrig_trace_marks[OPENRIG_TRACE_TASKS];

// Los valores: 15/20 MIDI recibido y en la cola, 30 la tarea lo saca, 40 el enrutado lo recibe,
// 41 entrada encontrada, 42 vista del pedal leída, 43 acción enviada, 45/46 un parámetro o un
// parámetro de bloque, 50-52 la sesión construye, envía y termina el envío, 55-57 la tarea de clase
// procesa lo recibido y pasa la sesión, 60 la pantalla refresca, 61-66 el panel EXTRA (abre, toma
// los valores, las filas, cada ficha, el final y el refresco de una fila), 70-71 evento de conexión
// y desconexión USB, 72-76 la apertura del MIDI, 80-82 la recepción del driver.
#define OPENRIG_TRACE(task, mark) (openrig_trace_marks[(task)] = (uint32_t)(mark))

// Lo que le queda libre a la pila de cada tarea, en bytes (0 si aún no ha corrido).
uint32_t openrig_midi_stack_free(void);
uint32_t openrig_usb_class_stack_free(void);
uint32_t openrig_usb_midi_stack_free(void);

// Lo que la tarea de clase sabe del pedal OpenRig: 0 = no hay nada en el bus, 1 = el pedal está,
// 2 = el pedal está pero sin interfaz MIDIStreaming, 3 = hay otro dispositivo, no el pedal.
uint8_t openrig_usb_state(void);

#endif      // OPENRIG_TRACE_H
