/*
  Prueba de la temporización de las acciones de un mapa MIDI: pulsar, tap, hold y por valor.
*/

#include <assert.h>
#include <stdio.h>

#include "openex/openrig_press.h"

static void test_modes(void)
{
    // Un parámetro continuo y el freeze no admiten tap/hold.
    assert(openrig_press_mode(OPENRIG_PRESS_TAP, 6, 1, 0) == OPENRIG_PRESS_ANY);
    assert(openrig_press_mode(OPENRIG_PRESS_HOLD, 14, 1, 0) == OPENRIG_PRESS_ANY);
    // Un program change no tiene soltar, y una entrada «por valor» no mira el gesto.
    assert(openrig_press_mode(OPENRIG_PRESS_TAP, 2, 3, 0) == OPENRIG_PRESS_ANY);
    assert(openrig_press_mode(OPENRIG_PRESS_TAP, 2, 1, 1) == OPENRIG_PRESS_ANY);
    // Lo demás sí.
    assert(openrig_press_mode(OPENRIG_PRESS_TAP, 2, 1, 0) == OPENRIG_PRESS_TAP);
    assert(openrig_press_mode(OPENRIG_PRESS_HOLD, 24, 2, 0) == OPENRIG_PRESS_HOLD);
    // Un modo que no existe cae en «en la pulsación».
    assert(openrig_press_mode(7, 2, 1, 0) == OPENRIG_PRESS_ANY);
}

static void test_press_and_tap(void)
{
    OpenRigPressTimer timer;

    openrig_press_reset(&timer);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_ANY, 1, 0, 100) == OPENRIG_PRESS_RUN_YES);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_ANY, 0, 1, 150) == OPENRIG_PRESS_RUN_YES);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_ANY, 0, 0, 160) == OPENRIG_PRESS_RUN_NO);

    // Tap: no hace nada al pulsar y ejecuta al soltar antes de 0,6 s.
    openrig_press_reset(&timer);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_TAP, 1, 0, 1000) == OPENRIG_PRESS_RUN_NO);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_TAP, 0, 1, 1200) == OPENRIG_PRESS_RUN_YES);

    // Un toque de 0,7 s ya no es un tap.
    openrig_press_reset(&timer);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_TAP, 1, 0, 1000) == OPENRIG_PRESS_RUN_NO);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_TAP, 0, 1, 1700) == OPENRIG_PRESS_RUN_NO);

    // Un soltar sin pulsar delante no ejecuta.
    openrig_press_reset(&timer);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_TAP, 0, 1, 2000) == OPENRIG_PRESS_RUN_NO);
}

static void test_hold(void)
{
    OpenRigPressTimer timer;

    openrig_press_reset(&timer);
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_HOLD, 1, 0, 2000) == OPENRIG_PRESS_RUN_NO);
    assert(openrig_press_on_tick(&timer, OPENRIG_PRESS_HOLD, 2500) == OPENRIG_PRESS_RUN_NO);
    assert(openrig_press_on_tick(&timer, OPENRIG_PRESS_HOLD, 2600) == OPENRIG_PRESS_RUN_YES);
    assert(openrig_press_on_tick(&timer, OPENRIG_PRESS_HOLD, 2700) == OPENRIG_PRESS_RUN_NO);   // solo una vez
    assert(openrig_press_on_message(&timer, OPENRIG_PRESS_HOLD, 0, 1, 2800) == OPENRIG_PRESS_RUN_NO);

    // El tick no hace nada sin pulsar.
    openrig_press_reset(&timer);
    assert(openrig_press_on_tick(&timer, OPENRIG_PRESS_HOLD, 9000) == OPENRIG_PRESS_RUN_NO);
}

static void test_switches(void)
{
    assert(openrig_press_is_switch(2) && openrig_press_is_switch(26));
    assert(!openrig_press_is_switch(1) && !openrig_press_is_switch(22));
    assert(openrig_press_allows_mode(2));
    assert(!openrig_press_allows_mode(6) && !openrig_press_allows_mode(14));
}

static void test_pedal_arg1(void)
{
    // Un botón: el modo va en los bits 1..2 y el «por valor» en el bit 0.
    assert(openrig_press_pedal_arg1(2, 0, OPENRIG_PRESS_TAP, 0) == 0x02);
    assert(openrig_press_pedal_arg1(2, 0, OPENRIG_PRESS_HOLD, 0) == 0x04);
    assert(openrig_press_pedal_arg1(2, 0, OPENRIG_PRESS_ANY, 1) == 0x01);
    assert(openrig_press_pedal_arg1(2, 0, OPENRIG_PRESS_HOLD, 1) == 0x05);
    // El «por valor» solo en las acciones que el pedal conmuta (los loops en reverso y a media
    // velocidad también, que la placa no puede forzar pero el pedal sí).
    assert(openrig_press_pedal_switch(22) && openrig_press_pedal_switch(23));
    assert(!openrig_press_pedal_switch(1) && !openrig_press_pedal_switch(6));
    assert(openrig_press_pedal_arg1(22, 0, OPENRIG_PRESS_ANY, 1) == 0x01);
    assert(openrig_press_pedal_arg1(9, 0, OPENRIG_PRESS_ANY, 1) == 0x00);
    // Una acción continua usa arg1 para su índice: no se toca.
    assert(openrig_press_pedal_arg1(6, 2, OPENRIG_PRESS_TAP, 1) == 2);
    assert(openrig_press_pedal_arg1(21, 1, OPENRIG_PRESS_HOLD, 0) == 1);
    // El tipo de bloque vive en los bits 3..6; el modo va debajo.
    assert(openrig_press_pedal_arg1(25, 3 << 3, OPENRIG_PRESS_HOLD, 0) == ((3 << 3) | 0x04));
    // La acción 1 nunca lleva «por valor»: desde 1.4.0 su bit 0 es la parte alta del slot.
    assert(openrig_press_pedal_arg1(1, 0, OPENRIG_PRESS_ANY, 1) == 0x00);
    assert(openrig_press_pedal_arg1(1, 0, OPENRIG_PRESS_TAP, 0) == 0x02);
}

int main(void)
{
    test_modes();
    test_press_and_tap();
    test_hold();
    test_switches();
    test_pedal_arg1();
    puts("openrig_press_test: ok");
    return 0;
}
