/*
  Qué significa cada perilla de un bloque: su unidad real. Lógica pura, con test de host.

  Las curvas salen de la etiqueta fijada de OpenRig (tools/openrig-upstream.json): del formateador
  de la app (format_fx_param, comp_readout) y, donde manda el sonido, del firmware (fw/fx.c,
  fw/fx_curves.h, fw/cab_ir.c). El pedal solo guarda un byte 0..127 por perilla.
*/
#pragma once

#include <stddef.h>
#include <stdint.h>

#define OPENRIG_UNITS_TEXT   24

typedef enum
{
    OPENRIG_UNIT_PCT = 0, OPENRIG_UNIT_MUTE_PCT, OPENRIG_UNIT_GATE_THR_DB, OPENRIG_UNIT_GATE_RATIO,
    OPENRIG_UNIT_GATE_REL_MS, OPENRIG_UNIT_KNEE_DB, OPENRIG_UNIT_HOLD_MS, OPENRIG_UNIT_EXP_REL_MS,
    OPENRIG_UNIT_DRIVE24_DB, OPENRIG_UNIT_DRIVE30_DB, OPENRIG_UNIT_DRIVE36_DB, OPENRIG_UNIT_DRIVE_RC, OPENRIG_UNIT_OPTO_MS,
    OPENRIG_UNIT_VCA_THR_DB, OPENRIG_UNIT_VCA_RATIO, OPENRIG_UNIT_VCA_ATT_MS, OPENRIG_UNIT_DYNA_ATT_MS,
    OPENRIG_UNIT_DYNA_TONE_HZ, OPENRIG_UNIT_ROSS_TONE_HZ, OPENRIG_UNIT_SQZ_TONE_HZ,
    OPENRIG_UNIT_TILT8_DB, OPENRIG_UNIT_TILT10_DB, OPENRIG_UNIT_CS3_ATT_MS, OPENRIG_UNIT_FET_RATIO,
    OPENRIG_UNIT_FET_REL_MS, OPENRIG_UNIT_LIN12_DB, OPENRIG_UNIT_LIN15_DB, OPENRIG_UNIT_NAM_IN_DB,
    OPENRIG_UNIT_NAM_OUT_DB, OPENRIG_UNIT_NAM_ALIGN_MS, OPENRIG_UNIT_VOICE, OPENRIG_UNIT_CENTER12_DB,
    OPENRIG_UNIT_CAB_LO_HZ, OPENRIG_UNIT_CAB_HI_HZ, OPENRIG_UNIT_CAB_ALIGN_MS, OPENRIG_UNIT_MOD_HZ,
    OPENRIG_UNIT_VIBRATO_HZ, OPENRIG_UNIT_MOD2_HZ, OPENRIG_UNIT_MOD2_FAST_HZ, OPENRIG_UNIT_ROTARY_HZ,
    OPENRIG_UNIT_DELAY_MS, OPENRIG_UNIT_SLAP_MS, OPENRIG_UNIT_REVERSE_MS, OPENRIG_UNIT_REPEAT_PCT,
    OPENRIG_UNIT_SLAP_REPEAT_PCT, OPENRIG_UNIT_DETUNE_CENTS, OPENRIG_UNIT_WHAMMY_ST, OPENRIG_UNIT_DROP_ST,
    OPENRIG_UNIT_DROP_TRACK_MS, OPENRIG_UNIT_KEY, OPENRIG_UNIT_SCALE, OPENRIG_UNIT_HARM_INTERVAL,
    OPENRIG_UNIT_GLIDE_ST, OPENRIG_UNIT_GLIDE_MS, OPENRIG_UNIT_FILTER_HZ, OPENRIG_UNIT_BRIGHT,
    OPENRIG_UNIT_FREEZE_LEVEL, OPENRIG_UNIT_RISE_MS, OPENRIG_UNIT_FALL_MS, OPENRIG_UNIT_BIAS,
    OPENRIG_UNIT_FB_LEVEL, OPENRIG_UNIT_FB_ONSET_MS, OPENRIG_UNIT_FB_SENS, OPENRIG_UNIT_TONE_LO_HZ,
    OPENRIG_UNIT_TONE_HI_HZ, OPENRIG_UNIT_EQ_LO_HZ, OPENRIG_UNIT_EQ_HI_HZ, OPENRIG_UNIT_COUNT
} OpenRigUnit;

// La unidad de la perilla 0..3 de un modelo del catálogo (categoría y modelo como en openrig_catalog).
OpenRigUnit openrig_units_of(uint8_t category, uint8_t model, uint8_t param);
// El valor en su unidad (Hz, ms, dB, semitonos, %). NAN si ese byte es «Off» o «Mute».
float openrig_units_value(OpenRigUnit unit, uint8_t byte);
void openrig_units_format(OpenRigUnit unit, uint8_t byte, char* text, size_t size);
// Cuántas posiciones distintas tiene de verdad la perilla en el pedal; 0 = continua (128).
uint8_t openrig_units_steps(OpenRigUnit unit);
// La posición (0..steps-1) que el pedal lee de un byte; en una perilla continua, el propio byte.
uint8_t openrig_units_step(OpenRigUnit unit, uint8_t byte);
// El byte que pone la posición `step` (0..steps-1) de una perilla por pasos.
uint8_t openrig_units_step_byte(OpenRigUnit unit, uint8_t step);
// El byte cuyo valor queda más cerca de `target`.
uint8_t openrig_units_nearest(OpenRigUnit unit, float target);
