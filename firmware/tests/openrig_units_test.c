// Unidades de las perillas contra las fórmulas del firmware. Con --table escribe docs/12.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../source/components/rig/openrig/fx_curves.h"
#include "openex/openrig_catalog.h"
#include "openex/openrig_units.h"

static int same(OpenRigUnit unit, uint8_t byte, const char* want)
{
    char text[OPENRIG_UNITS_TEXT];

    openrig_units_format(unit, byte, text, sizeof(text));
    if (strcmp(text, want) != 0)
        printf("unit %d byte %u: \"%s\", want \"%s\"\n", (int)unit, (unsigned)byte, text, want);
    return strcmp(text, want) == 0;
}

static const char* control_of(OpenRigUnit unit)
{
    const uint8_t steps = openrig_units_steps(unit);
    char text[OPENRIG_UNITS_TEXT];

    if ((steps != 0U) && (steps <= 8U)) return "botones";
    if (steps == 12U) return "rejilla de botones";
    if (steps != 0U) return "- / + por paso";
    openrig_units_format(unit, 64, text, sizeof(text));
    return (strstr(text, "Hz") || strstr(text, "ms") || strstr(text, " s")) ? "slider + teclado" : "slider";
}

static void table(void)
{
    puts("# Perillas de cada modelo: unidad, rango y control propuesto\n");
    puts("Generado con `openrig_units_test --table`; no se edita a mano. Curvas de la etiqueta fijada");
    puts("(`tools/openrig-upstream.json`). **Control propuesto: pendiente de aprobar.** Sin probar en placa.\n");
    puts("| Cat | Modelo | Perilla | En 0 | En 64 | En 127 | Posiciones | Control propuesto |");
    puts("|---|---|---|---|---|---|---|---|");
    for (int category = 0; category < 64; category++)
        for (int model = 0; model < 128; model++)
        {
            const OpenRigCatalogModel* m = openrig_catalog_find_model((uint8_t)category, (uint8_t)model);

            for (uint8_t param = 0; (m != NULL) && (param < 4); param++)
            {
                const OpenRigUnit unit = openrig_units_of((uint8_t)category, (uint8_t)model, param);
                const uint8_t steps = openrig_units_steps(unit);
                char low[OPENRIG_UNITS_TEXT], mid[OPENRIG_UNITS_TEXT], high[OPENRIG_UNITS_TEXT];

                if ((m->parameter_used_mask & (1U << param)) == 0)
                    continue;
                openrig_units_format(unit, 0, low, sizeof(low));
                openrig_units_format(unit, 64, mid, sizeof(mid));
                openrig_units_format(unit, 127, high, sizeof(high));
                printf("| %s | %s | %s | %s | %s | %s | %u | %s |\n",
                       openrig_catalog_category_name((uint8_t)category), m->name, m->parameter[param],
                       low, mid, high, (unsigned)(steps ? steps : 128U), control_of(unit));
            }
        }
}

int main(int argc, char** argv)
{
    int ok = 1;

    if ((argc > 1) && (strcmp(argv[1], "--table") == 0))
    {
        table();
        return 0;
    }

    // Por pasos: cada posición vuelve a sí misma con la lectura del firmware (fx.c, comp.c).
    for (uint32_t step = 0; step < 13; step++)
        assert((openrig_units_step_byte(OPENRIG_UNIT_DROP_ST, (uint8_t)step) * 12U + 63U) / 127U == step);
    for (int step = 0; step < 49; step++)
    {
        const uint8_t byte = openrig_units_step_byte(OPENRIG_UNIT_GLIDE_ST, (uint8_t)step);
        assert((int)(((float)byte * 48.0f + 63.5f) / 127.0f) == step);
    }
    for (uint32_t step = 0; step < 5; step++)
        assert((openrig_units_step_byte(OPENRIG_UNIT_FET_RATIO, (uint8_t)step) * 5U) / 128U == step);

    ok &= same(OPENRIG_UNIT_DROP_ST, 0, "Standard");
    ok &= same(OPENRIG_UNIT_DROP_ST, openrig_units_step_byte(OPENRIG_UNIT_DROP_ST, 3), "-3 st");
    ok &= same(OPENRIG_UNIT_DROP_ST, 127, "-12 st");
    // Los mismos casos que prueba la app (tonex_comp.rs).
    ok &= same(OPENRIG_UNIT_DRIVE30_DB, 127, "+30.0 dB");
    ok &= same(OPENRIG_UNIT_VCA_THR_DB, 127, "-50 dB");
    ok &= same(OPENRIG_UNIT_VCA_ATT_MS, 0, "0.3 ms");
    ok &= same(OPENRIG_UNIT_VCA_ATT_MS, 127, "60 ms");
    ok &= same(OPENRIG_UNIT_DYNA_TONE_HZ, 0, "Stock");
    ok &= same(OPENRIG_UNIT_FET_RATIO, 127, "All");
    ok &= same(OPENRIG_UNIT_LIN15_DB, 127, "+15.0 dB");
    // Cortes de tono: la fórmula de fx_set_tone_cfg (fx.c), logarítmica.
    for (int byte = 1; byte < 127; byte++)
    {
        const float lo = 20.0f * powf(2.0f, (float)byte * (5.643856f / 127.0f));
        const float hi = 800.0f * powf(2.0f, (float)byte * (4.321928f / 126.0f));
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_TONE_LO_HZ, (uint8_t)byte) / lo - 1.0f) < 0.001f);
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_TONE_HI_HZ, (uint8_t)byte) / hi - 1.0f) < 0.001f);
    }
    // Cortes del EQ: los extremos que fija la app (tests/invariants.rs y eq_panel.rs).
    assert(isnan(openrig_units_value(OPENRIG_UNIT_EQ_LO_HZ, 0)));
    assert(isnan(openrig_units_value(OPENRIG_UNIT_EQ_HI_HZ, 127)));
    assert(fabsf(openrig_units_value(OPENRIG_UNIT_EQ_LO_HZ, 127) - 600.0f) < 0.5f);
    assert(fabsf(openrig_units_value(OPENRIG_UNIT_EQ_HI_HZ, 0) - 1500.0f) < 0.5f);
    assert(fabsf(openrig_units_value(OPENRIG_UNIT_EQ_HI_HZ, 126) - 20000.0f) < 1.0f);
    // Tiempo y velocidad: las mismas curvas que fx_curves.h.
    for (int byte = 0; byte < 128; byte++)
    {
        const uint8_t b = (uint8_t)byte;
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_DELAY_MS, b) - fx_curve_delay_ms(0, b, 1)) < 0.01f);
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_SLAP_MS, b) - fx_curve_delay_ms(5, b, 1)) < 0.01f);
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_MOD_HZ, b) - fx_curve_mod_hz(0, b)) < 0.001f);
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_VIBRATO_HZ, b) - fx_curve_mod_hz(4, b)) < 0.001f);
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_MOD2_HZ, b) - fx_curve_mod2_hz(0, b)) < 0.001f);
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_ROTARY_HZ, b) - fx_curve_mod2_hz(5, b)) < 0.001f);
    }
    // El byte más cercano a un valor pedido.
    for (float want = 30.0f; want < 900.0f; want *= 1.3f)
    {
        const uint8_t byte = openrig_units_nearest(OPENRIG_UNIT_TONE_LO_HZ, want);
        assert(fabsf(openrig_units_value(OPENRIG_UNIT_TONE_LO_HZ, byte) - want) / want < 0.02f);
    }
    // Todo modelo del catálogo da un texto para cualquier byte, sin cortarse.
    for (int category = 0; category < 64; category++)
        for (int model = 0; model < 128; model++)
        {
            if (openrig_catalog_find_model((uint8_t)category, (uint8_t)model) == NULL)
                continue;
            for (int param = 0; param < 4; param++)
                for (int byte = 0; byte < 128; byte++)
                {
                    char text[64];
                    openrig_units_format(openrig_units_of((uint8_t)category, (uint8_t)model, (uint8_t)param),
                                         (uint8_t)byte, text, sizeof(text));
                    assert(text[0] != 0 && strlen(text) < OPENRIG_UNITS_TEXT);
                }
        }
    assert(ok);
    puts("openrig_units_test: ok");
    return 0;
}

