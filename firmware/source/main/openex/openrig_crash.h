/*
  Lo que la placa sabe del último panic: el motivo, la tarea y las direcciones. Se guarda en la RAM
  del RTC desde el manejador del panic (envuelto con --wrap=esp_panic_handler) y se enseña al
  arrancar. Con la dirección, addr2line sobre el ELF de esa compilación da la línea exacta.
*/

#ifndef OPENRIG_CRASH_H
#define OPENRIG_CRASH_H

#include <stdint.h>

#define OPENRIG_CRASH_PCS   4

typedef struct
{
    uint8_t known;                     // 1 = la placa murió por un panic y se sabe dónde
    uint32_t count;                    // panics seguidos hasta este
    char reason[40];
    uint32_t core;                     // el núcleo que falló
    uint32_t pc[OPENRIG_CRASH_PCS];    // pc[0] = la instrucción que falló
} OpenRigCrashInfo;

// Lee lo que dejó el panic anterior y deja el registro limpio para este arranque.
void openrig_crash_start(void);

// Lo del último arranque; known = 0 si no hubo panic.
const OpenRigCrashInfo* openrig_crash_info(void);

#endif      // OPENRIG_CRASH_H