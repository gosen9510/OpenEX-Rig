/*
  Capacidades del pedal según el firmware que anuncia.

  La placa habla con el pedal, no con la app: lo que puede hacer depende del firmware del pedal.
  Cada capacidad sale de la tabla de comandos del firmware y de las constantes de versión del
  driver de la app (pod-midi/src/tonex.rs). Nada de lo que hay aquí se deduce de la placa.
*/

#ifndef _OPENRIG_CAPS_H
#define _OPENRIG_CAPS_H

#include <stdint.h>

#include "openrig_protocol.h"

typedef struct
{
    uint8_t known;                      // 1 cuando el HELLO_REPLY ya dio la versión del firmware
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
    uint16_t features;                  // los bits de feature del HELLO_REPLY
    uint8_t slots;                      // los que anuncia el HELLO_REPLY

    // Bits de feature del HELLO_REPLY.
    uint8_t feature_looper;
    uint8_t feature_tuner;
    uint8_t feature_meters;
    uint8_t feature_preset_names;
    uint8_t feature_blocks;
    uint8_t feature_chain;
    uint8_t feature_slots_150;          // bit 6, solo desde 1.4.0

    // Por versión de firmware.
    uint8_t sysex_parameters;           // 1.3.46: los parámetros y el preset van por SysEx
    uint8_t mmc_map;                    // 1.3.47
    uint8_t clear_slot;                 // 1.3.49
    uint8_t usb_audio;                  // 1.3.53
    uint8_t spectrum;                   // 1.3.54
    uint8_t block_type;                 // 1.3.55
    uint8_t asset_info;                 // 1.3.60: 0x55 y 0x56, los activos de un slot
    uint8_t dyneq;                      // 1.3.61
    uint8_t nam_calibration;            // 1.3.62
    uint8_t pedal_lock;                 // 1.3.70
    uint8_t flash_backup;               // 1.3.70: 0x2E y 0x2F, backup de solo lectura
    uint8_t shimmer;                    // 1.3.71: el intervalo del Shimmer Plate
    uint8_t dyneq_per_block;            // 1.3.73
    uint8_t hardware_report;            // 1.3.74
    uint8_t knob_lock;                  // 1.3.74
    uint8_t eq_per_block;               // 1.3.77
    uint8_t no_hiss_compressor;         // 1.3.77
    uint8_t select_slot_high;           // 1.4.0: arg1 bit0 = parte alta del slot en la acción 1
} OpenRigCaps;

void openrig_caps_init(OpenRigCaps* caps);
// Con lo que trae el HELLO_REPLY: deja solo las capacidades de ese firmware.
void openrig_caps_from_hello(OpenRigCaps* caps, uint8_t major, uint8_t minor, uint8_t patch,
                             uint16_t features, uint8_t slots);
// 1 cuando el firmware del pedal es esa versión o una posterior; 0 si no se conoce la versión.
uint8_t openrig_caps_at_least(const OpenRigCaps* caps, uint8_t major, uint8_t minor, uint8_t patch);

#endif
