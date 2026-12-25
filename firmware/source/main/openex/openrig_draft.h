/*
  El borrador del preset: la última foto del estado que la placa tenía sin guardar. Se guarda en
  la NVS de la placa, así que sobrevive a un reinicio (el pedal, en cambio, pierde lo que no se
  ha guardado cuando se apaga).
*/

#pragma once

#include <stdint.h>

#include "openrig_session.h"

// Guarda la foto del estado del preset `slot`. Solo se llama cuando cambia, para no gastar la NVS.
void openrig_draft_save(uint8_t slot, const OpenRigSnapshot* snapshot);

// Devuelve 1 si hay un borrador guardado y es del preset `slot`; lo deja en `out`.
uint8_t openrig_draft_load(uint8_t slot, OpenRigSnapshot* out);

// Borra el borrador, si es del preset `slot`.
void openrig_draft_clear(uint8_t slot);