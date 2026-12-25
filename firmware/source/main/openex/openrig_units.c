/*
  Unidades reales de las perillas. Ver openrig_units.h.
*/

#include "openrig_units.h"

#include <math.h>
#include <stdio.h>

#define U(x) OPENRIG_UNIT_##x

static OpenRigUnit gate_unit(uint8_t model, uint8_t param)
{
    const int expander = (model == 2);

    switch (param)
    {
        case 0:  return U(GATE_THR_DB);
        case 1:  return expander ? U(GATE_RATIO) : U(GATE_REL_MS);
        case 2:  return expander ? U(KNEE_DB) : U(HOLD_MS);
        default: return expander ? U(EXP_REL_MS) : U(MUTE_PCT);
    }
}

static OpenRigUnit comp_unit(uint8_t model, uint8_t param)
{
    // Modelos: Opto, VCA, Dyna, Ross, Blend, CS-3, FET, Squeezer (comp.c).
    static const uint8_t knob[8][3] =
    {
        { U(DRIVE30_DB), U(OPTO_MS),     U(PCT) },
        { U(VCA_THR_DB), U(VCA_RATIO),   U(VCA_ATT_MS) },
        { U(DRIVE30_DB), U(DYNA_ATT_MS), U(DYNA_TONE_HZ) },
        { U(DRIVE30_DB), U(DYNA_ATT_MS), U(ROSS_TONE_HZ) },
        { U(DRIVE30_DB), U(PCT),         U(TILT8_DB) },
        { U(DRIVE36_DB), U(CS3_ATT_MS),  U(TILT10_DB) },
        { U(DRIVE36_DB), U(FET_RATIO),   U(FET_REL_MS) },
        { U(DRIVE24_DB), U(SQZ_TONE_HZ), U(PCT) },
    };

    if (param == 3)
        return (model == 1) ? U(LIN12_DB) : U(LIN15_DB);
    return (OpenRigUnit)knob[model & 7][param];
}

static OpenRigUnit pitch_unit(uint8_t model, uint8_t param)
{
    if ((model == 3) && (param == 0)) return U(DETUNE_CENTS);
    if ((model == 4) && (param == 0)) return U(WHAMMY_ST);
    if ((model == 5) && (param == 0)) return U(DROP_ST);
    if ((model == 5) && (param == 1)) return U(DROP_TRACK_MS);
    if ((model == 6) && (param == 0)) return U(KEY);
    if ((model == 6) && (param == 1)) return U(SCALE);
    if ((model == 6) && (param == 2)) return U(HARM_INTERVAL);
    if ((model == 7) && (param == 0)) return U(GLIDE_ST);
    if ((model == 7) && (param < 3)) return U(GLIDE_MS);
    return U(PCT);
}

OpenRigUnit openrig_units_of(uint8_t category, uint8_t model, uint8_t param)
{
    switch (category)
    {
        case 1:  return gate_unit(model, param);
        case 2:  return comp_unit(model, param);
        case 5:  return ((model == 4) && (param == 0)) ? U(FILTER_HZ) : U(PCT);
        case 6:  return (param == 0) ? ((model == 4) ? U(VIBRATO_HZ) : U(MOD_HZ)) : U(PCT);
        case 7:
            if (param != 0) return U(PCT);
            if (model == 5) return U(ROTARY_HZ);
            return ((model == 3) || (model == 4)) ? U(MOD2_FAST_HZ) : U(MOD2_HZ);
        case 8:  return pitch_unit(model, param);
        case 9:
            if (param == 0) return (model == 5) ? U(SLAP_MS) : (model == 7) ? U(REVERSE_MS) : U(DELAY_MS);
            if (param == 1) return (model == 5) ? U(SLAP_REPEAT_PCT) : U(REPEAT_PCT);
            return U(PCT);
        case 11: return (param == 1) ? U(BRIGHT) : (param == 3) ? U(CENTER12_DB) : U(PCT);
        case 12:
            return (param == 0) ? U(FREEZE_LEVEL) : (param == 1) ? U(RISE_MS) : (param == 2) ? U(FALL_MS) : U(PCT);
        case 13:
            if ((model == 0) && (param == 0)) return U(DRIVE_RC);
            if ((model == 0) && ((param == 1) || (param == 3))) return U(LIN15_DB);
            return (((model == 1) || (model == 2)) && (param == 1)) ? U(BIAS) : U(PCT);
        case 14:
            return (param == 0) ? U(FB_LEVEL) : (param == 1) ? U(FB_ONSET_MS) : (param == 2) ? U(FB_SENS) : U(PCT);
        case 15: return ((param == 1) || (param == 2)) ? U(CENTER12_DB) : U(PCT);
        case 32:
            if (model == 0)
                return (param == 0) ? U(NAM_IN_DB) : (param == 1) ? U(NAM_OUT_DB) :
                       (param == 3) ? U(NAM_ALIGN_MS) : U(PCT);
            return (param == 2) ? U(VOICE) : (param == 3) ? U(CENTER12_DB) : U(PCT);
        case 33:
            return (param == 0) ? U(CAB_LO_HZ) : (param == 1) ? U(CAB_HI_HZ) :
                   (param == 2) ? U(CENTER12_DB) : U(CAB_ALIGN_MS);
        default: return U(PCT);
    }
}

uint8_t openrig_units_steps(OpenRigUnit unit)
{
    switch (unit)
    {
        case U(FET_RATIO):     return 5;
        case U(SCALE):         return 6;
        case U(HARM_INTERVAL): return 8;
        case U(KEY):           return 12;
        case U(DROP_ST):       return 13;    // 0..-12 semitonos enteros
        case U(GLIDE_ST):      return 49;    // -24..+24 semitonos enteros
        default:               return 0;
    }
}

// La posición que el firmware lee de un byte, en una perilla por pasos.
uint8_t openrig_units_step(OpenRigUnit unit, uint8_t byte)
{
    const uint32_t steps = openrig_units_steps(unit);

    if (steps == 0U)
        return byte;
    if (unit == U(FET_RATIO))
        return (uint8_t)(((uint32_t)byte * 5U) / 128U);
    return (uint8_t)(((uint32_t)byte * (steps - 1U) + 63U) / 127U);
}

uint8_t openrig_units_step_byte(OpenRigUnit unit, uint8_t step)
{
    const uint32_t steps = openrig_units_steps(unit);

    if (steps < 2U)
        return step;
    if (step >= steps)
        step = (uint8_t)(steps - 1U);
    if (unit == U(FET_RATIO))
        return (uint8_t)(((uint32_t)step * 128U + 64U) / 5U);
    return (uint8_t)(((uint32_t)step * 127U + (steps - 1U) / 2U) / (steps - 1U));
}

float openrig_units_value(OpenRigUnit unit, uint8_t byte)
{
    const float v = (float)byte;
    const float t = v / 127.0f;
    const float center = v - 64.0f;

    switch (unit)
    {
        case U(MUTE_PCT):       return byte ? (float)(((uint32_t)byte * 100U + 63U) / 127U) : NAN;
        case U(GATE_THR_DB):    return -80.0f + v * (60.0f / 127.0f);
        case U(GATE_RATIO):     return (byte >= 127U) ? INFINITY : 1.5f + (v / 126.0f) * (v / 126.0f) * 18.5f;
        case U(GATE_REL_MS):    return 20.0f + v * (480.0f / 127.0f);
        case U(KNEE_DB):        return v * (20.0f / 127.0f);
        case U(HOLD_MS):        return v * (148.0f / 127.0f);
        case U(EXP_REL_MS):     return powf(2.0f, v * (6.90689f / 127.0f));
        case U(DRIVE24_DB):     return 24.0f * t;
        case U(DRIVE30_DB):     return 30.0f * t;
        case U(DRIVE36_DB):     return 36.0f * t;
        case U(DRIVE_RC):       return 20.0f * log10f(1.0f + 9.0f * t * t);
        case U(OPTO_MS):        return 2000.0f * powf(0.15f, t);
        case U(VCA_THR_DB):     return -10.0f - 40.0f * t;
        case U(VCA_RATIO):      return (byte >= 127U) ? INFINITY : 1.5f + 18.5f * t * t;
        case U(VCA_ATT_MS):     return 0.3f * powf(200.0f, t);
        case U(DYNA_ATT_MS):    return powf(25.0f, t);
        case U(DYNA_TONE_HZ):   return byte ? 4500.0f * powf(12000.0f / 4500.0f, t) : NAN;
        case U(ROSS_TONE_HZ):   return byte ? 6000.0f * powf(14000.0f / 6000.0f, t) : NAN;
        case U(SQZ_TONE_HZ):    return 2500.0f * powf(4.0f, t);
        case U(TILT8_DB):       return center * (8.0f / 63.0f);
        case U(TILT10_DB):      return center * (10.0f / 63.0f);
        case U(CS3_ATT_MS):     return 0.5f * powf(80.0f, t);
        case U(FET_REL_MS):     return 50.0f * powf(22.0f, t);
        case U(LIN12_DB):       return center * (12.0f / 63.0f);
        case U(LIN15_DB):       return center * (15.0f / 63.0f);
        case U(CENTER12_DB):    return center * ((byte < 64U) ? (12.0f / 64.0f) : (12.0f / 63.0f));
        case U(NAM_IN_DB):
        {
            const float up = (t - 0.5f) * 2.0f;

            return (byte == 64U) ? 0.0f : 20.0f * log10f((t <= 0.5f) ? 0.25f + t * 1.5f : 1.0f + up * up * 3.0f);
        }
        case U(NAM_OUT_DB):     return byte ? 20.0f * log10f(v / 64.0f) : NAN;
        case U(NAM_ALIGN_MS):   return (byte <= 80U) ? v * (5.0f / 80.0f) : 5.0f + (v - 80.0f) * (35.0f / 47.0f);
        case U(VOICE):          return center;
        case U(CAB_LO_HZ):      return (byte <= 1U) ? NAN : 20.0f * powf(15.0f, t);
        case U(CAB_HI_HZ):      return (byte >= 126U) ? NAN : 2000.0f * powf(9.0f, t);
        case U(CAB_ALIGN_MS):   return v * (5.0f / 127.0f);
        case U(MOD_HZ):         return 0.12f + v * (5.5f / 127.0f);
        case U(VIBRATO_HZ):     return 0.12f + v * (8.5f / 127.0f);
        case U(MOD2_HZ):        return 0.15f + v * (6.5f / 127.0f);
        case U(MOD2_FAST_HZ):   return 0.15f + v * (10.5f / 127.0f);
        case U(ROTARY_HZ):      return 0.8f + v * (7.2f / 127.0f);
        case U(DELAY_MS):       return 20.0f + 1980.0f * (0.20f * t + 0.80f * t * t);
        case U(REVERSE_MS):     return 20.0f + 980.0f * (0.20f * t + 0.80f * t * t);
        case U(SLAP_MS):        return 35.0f + v * (115.0f / 127.0f);
        case U(REPEAT_PCT):     return v * (96.0f / 127.0f);
        case U(SLAP_REPEAT_PCT):return v * (50.0f / 127.0f);
        case U(DETUNE_CENTS):   return 5.0f + v * (30.0f / 127.0f);
        case U(WHAMMY_ST):      return center * ((byte < 64U) ? (12.0f / 64.0f) : (12.0f / 63.0f));
        case U(DROP_ST):        return -(float)openrig_units_step(unit, byte);
        case U(GLIDE_ST):       return (float)openrig_units_step(unit, byte) - 24.0f;
        case U(KEY):
        case U(SCALE):
        case U(HARM_INTERVAL):
        case U(FET_RATIO):      return (float)openrig_units_step(unit, byte);
        case U(DROP_TRACK_MS):  return (512.0f + v * (1024.0f / 127.0f)) / 48.0f;
        case U(GLIDE_MS):       return 5.0f + 1995.0f * t * t;
        case U(FILTER_HZ):      return 0.25f + v * (7.5f / 127.0f);
        case U(FREEZE_LEVEL):   return (float)(((uint32_t)byte * 150U) / 127U);
        case U(RISE_MS):        return 5.0f * powf(2.0f, v * (8.2288f / 127.0f));
        case U(FALL_MS):        return 20.0f * powf(2.0f, v * (7.2288f / 127.0f));
        case U(FB_LEVEL):       return 160.0f * t * t;
        case U(FB_ONSET_MS):    return 100.0f * powf(2.0f, v * (5.0f / 127.0f));
        case U(FB_SENS):        return -12.0f - 48.0f * t;
        case U(TONE_LO_HZ):     return byte ? 20.0f * powf(50.0f, t) : NAN;
        case U(TONE_HI_HZ):     return (byte >= 127U) ? NAN : 800.0f * powf(20.0f, v / 126.0f);
        // Cortes del EQ: low_cut_hz / high_cut_hz de la app (views/eq_panel.rs).
        case U(EQ_LO_HZ):       return byte ? 20.0f * powf(30.0f, v / 127.0f) : NAN;
        case U(EQ_HI_HZ):       return (byte >= 127U) ? NAN : 1500.0f * powf(20000.0f / 1500.0f, v / 126.0f);
        default:                return (float)(((uint32_t)byte * 100U) / 127U);
    }
}

static void hz_text(float hz, char* text, size_t size)
{
    if (hz >= 1000.0f)
        snprintf(text, size, "%.1f kHz", (double)(hz / 1000.0f));
    else if (hz >= 20.0f)
        snprintf(text, size, "%.0f Hz", (double)hz);
    else
        snprintf(text, size, "%.2f Hz", (double)hz);
}

static void ms_text(float ms, char* text, size_t size)
{
    if (ms >= 1000.0f)
        snprintf(text, size, "%.2f s", (double)(ms / 1000.0f));
    else if (ms >= 10.0f)
        snprintf(text, size, "%.0f ms", (double)ms);
    else
        snprintf(text, size, "%.1f ms", (double)ms);
}

static void db_text(float db, char* text, size_t size)
{
    if (fabsf(db) < 0.05f)
        snprintf(text, size, "0.0 dB");
    else
        snprintf(text, size, "%+.1f dB", (double)db);
}

void openrig_units_format(OpenRigUnit unit, uint8_t byte, char* text, size_t size)
{
    static const char* const key[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static const char* const scale[6] =
        { "Major", "Nat Minor", "Harm Minor", "Dorian", "Mixolydian", "Pent Minor" };
    static const char* const interval[8] = { "-6th", "-5th", "-4th", "-3rd", "+3rd", "+4th", "+5th", "+6th" };
    static const char* const ratio[5] = { "4:1", "8:1", "12:1", "20:1", "All" };
    const float value = openrig_units_value(unit, byte);

    if (isnan(value))
    {
        const int stock = (unit == U(DYNA_TONE_HZ)) || (unit == U(ROSS_TONE_HZ));
        const int mute = (unit == U(MUTE_PCT)) || (unit == U(NAM_OUT_DB));

        snprintf(text, size, "%s", stock ? "Stock" : mute ? "Mute" : "Off");
        return;
    }
    switch (unit)
    {
        case U(GATE_THR_DB): case U(VCA_THR_DB):
            snprintf(text, size, "%.0f dB", (double)value);
            break;
        case U(KNEE_DB): case U(DRIVE24_DB): case U(DRIVE30_DB): case U(DRIVE36_DB): case U(DRIVE_RC):
        case U(TILT8_DB): case U(TILT10_DB): case U(LIN12_DB): case U(LIN15_DB): case U(CENTER12_DB):
        case U(NAM_IN_DB): case U(NAM_OUT_DB):
            db_text(value, text, size);
            break;
        case U(GATE_RATIO): case U(VCA_RATIO):
            if (isinf(value))
                snprintf(text, size, "Limit");
            else
                snprintf(text, size, "%.1f:1", (double)value);
            break;
        case U(GATE_REL_MS): case U(HOLD_MS): case U(EXP_REL_MS): case U(OPTO_MS): case U(VCA_ATT_MS):
        case U(DYNA_ATT_MS): case U(CS3_ATT_MS): case U(FET_REL_MS): case U(DELAY_MS): case U(SLAP_MS):
        case U(REVERSE_MS): case U(DROP_TRACK_MS): case U(GLIDE_MS): case U(RISE_MS): case U(FALL_MS):
        case U(FB_ONSET_MS):
            ms_text(value, text, size);
            break;
        case U(NAM_ALIGN_MS): case U(CAB_ALIGN_MS):
            snprintf(text, size, "%.2f ms", (double)value);
            break;
        case U(DYNA_TONE_HZ): case U(ROSS_TONE_HZ): case U(SQZ_TONE_HZ): case U(CAB_LO_HZ):
        case U(CAB_HI_HZ): case U(MOD_HZ): case U(VIBRATO_HZ): case U(MOD2_HZ): case U(MOD2_FAST_HZ):
        case U(ROTARY_HZ): case U(FILTER_HZ): case U(TONE_LO_HZ): case U(TONE_HI_HZ): case U(EQ_LO_HZ): case U(EQ_HI_HZ):
            hz_text(value, text, size);
            break;
        case U(DETUNE_CENTS):
            snprintf(text, size, "+/-%.0f cent", (double)value);
            break;
        case U(WHAMMY_ST):
            snprintf(text, size, "%+.1f st", (double)value);
            break;
        case U(DROP_ST):
            if (value == 0.0f)
                snprintf(text, size, "Standard");
            else
                snprintf(text, size, "%.0f st", (double)value);
            break;
        case U(GLIDE_ST):
            snprintf(text, size, "%+.0f st", (double)value);
            break;
        case U(KEY):           snprintf(text, size, "%s", key[(int)value % 12]); break;
        case U(SCALE):         snprintf(text, size, "%s", scale[(int)value % 6]); break;
        case U(HARM_INTERVAL): snprintf(text, size, "%s", interval[(int)value % 8]); break;
        case U(FET_RATIO):     snprintf(text, size, "%s", ratio[(int)value % 5]); break;
        case U(VOICE):
            if (fabsf(value) <= 2.0f)
                snprintf(text, size, "Stock");
            else
                snprintf(text, size, "%s %+.0f", (value < 0.0f) ? "Warm" : "Bright", (double)value);
            break;
        case U(BRIGHT):
            snprintf(text, size, "%s", (byte < 64U) ? "Dark" : (byte > 64U) ? "Bright" : "Center");
            break;
        case U(BIAS):
            snprintf(text, size, "%.0f%% %s", (double)value,
                     (byte <= 24U) ? "Starved" : (byte <= 52U) ? "Gated" : (byte <= 76U) ? "Sweet" : "Round");
            break;
        case U(FB_SENS):
            snprintf(text, size, "until %.0f dB", (double)value);
            break;
        default:
            snprintf(text, size, "%.0f%%", (double)value);
            break;
    }
}

uint8_t openrig_units_nearest(OpenRigUnit unit, float target)
{
    float best = INFINITY;
    uint8_t found = 0;

    for (uint16_t byte = 0; byte <= 127U; byte++)
    {
        const float distance = fabsf(openrig_units_value(unit, (uint8_t)byte) - target);

        if (distance < best)
        {
            best = distance;
            found = (uint8_t)byte;
        }
    }
    return found;
}

