/*
  Cuándo se ejecuta una acción de un mapa MIDI. Ver openrig_press.h.
*/

#include "openrig_press.h"

#include <string.h>

void openrig_press_reset(OpenRigPressTimer* timer)
{
    if (timer != NULL)
        memset(timer, 0, sizeof(*timer));
}

// Las acciones que toman el valor del control (el router las trata como continuas) y el
// disparo del freeze, que sigue la pulsación y el soltar por su cuenta.
static uint8_t openrig_press_mode_denied(uint8_t action)
{
    switch (action)
    {
        case 6:      // un parámetro de bloque
        case 7:      // un parámetro del pedal
        case 12:     // el blend del split
        case 14:     // el freeze
        case 19:     // el nivel de un loop
        case 21:     // el tono de un loop
            return 1;
        default:
            return 0;
    }
}

uint8_t openrig_press_allows_mode(uint8_t action)
{
    return (uint8_t)(openrig_press_mode_denied(action) == 0);
}

uint8_t openrig_press_is_switch(uint8_t action)
{
    switch (action)
    {
        case 2:      // bypass
        case 3:      // tuner
        case 4:      // trails
        case 5:      // un bloque en ON u OFF
        case 13:     // el split en ON u OFF
        case 15:     // kill dry
        case 20:     // el auto-guardado del pedal
        case 26:     // el bloqueo de los knobs
            return 1;
        default:
            return 0;
    }
}

uint8_t openrig_press_pedal_switch(uint8_t action)
{
    switch (action)
    {
        case 2:      // bypass
        case 3:      // tuner
        case 4:      // trails
        case 5:      // un bloque en ON u OFF
        case 13:     // el split en ON u OFF
        case 15:     // kill dry
        case 20:     // el auto-guardado del pedal
        case 22:     // un loop en reverso
        case 23:     // un loop a media velocidad
        case 26:     // el bloqueo de los knobs
            return 1;
        default:
            return 0;
    }
}

uint8_t openrig_press_pedal_arg1(uint8_t action, uint8_t arg1, uint8_t press, uint8_t by_value)
{
    uint8_t value = arg1;

    // El «por valor» solo en las acciones que el pedal conmuta, y nunca en la 1: desde el
    // firmware 1.4.0 su bit 0 es la parte alta del slot.
    if (by_value && openrig_press_pedal_switch(action) && (action != 1))
        value |= 0x01U;
    // El modo de pulsación solo en las que lo admiten; las continuas usan arg1 para su índice.
    if (openrig_press_allows_mode(action))
        value = (uint8_t)((value & ~0x06U) | ((press & 0x03U) << 1));
    return value;
}

uint8_t openrig_press_mode(uint8_t mode, uint8_t action, uint8_t type, uint8_t by_value)
{
    if ((mode != OPENRIG_PRESS_TAP) && (mode != OPENRIG_PRESS_HOLD))
        return OPENRIG_PRESS_ANY;
    if (type == 3)              // un program change no tiene soltar
        return OPENRIG_PRESS_ANY;
    if (by_value)               // por valor manda el valor del control, no el gesto
        return OPENRIG_PRESS_ANY;
    if (!openrig_press_allows_mode(action))
        return OPENRIG_PRESS_ANY;

    return mode;
}

uint8_t openrig_press_on_message(OpenRigPressTimer* timer, uint8_t mode, uint8_t pressed,
                                 uint8_t released, uint32_t now_ms)
{
    if (timer == NULL)
        return OPENRIG_PRESS_RUN_NO;

    if (mode == OPENRIG_PRESS_ANY)
    {
        // Sin gesto: el flanco de pulsar y el de soltar ejecutan. El temporizador no interviene.
        if (pressed)
        {
            timer->down = 1;
            timer->hold_done = 0;
            timer->down_ms = now_ms;
        }
        else if (released)
        {
            timer->down = 0;
            timer->hold_done = 0;
        }

        return (uint8_t)((pressed || released) ? OPENRIG_PRESS_RUN_YES : OPENRIG_PRESS_RUN_NO);
    }

    if (pressed)
    {
        timer->down = 1;
        timer->hold_done = 0;
        timer->down_ms = now_ms;
        return OPENRIG_PRESS_RUN_NO;
    }

    if (released)
    {
        const uint8_t was_down = timer->down;

        timer->down = 0;
        timer->hold_done = 0;
        if ((mode == OPENRIG_PRESS_TAP) && was_down &&
            ((now_ms - timer->down_ms) < OPENRIG_PRESS_HOLD_MS))
            return OPENRIG_PRESS_RUN_YES;
    }

    return OPENRIG_PRESS_RUN_NO;
}

uint8_t openrig_press_on_tick(OpenRigPressTimer* timer, uint8_t mode, uint32_t now_ms)
{
    if ((timer == NULL) || (mode != OPENRIG_PRESS_HOLD) || !timer->down || timer->hold_done)
        return OPENRIG_PRESS_RUN_NO;

    if ((now_ms - timer->down_ms) < OPENRIG_PRESS_HOLD_MS)
        return OPENRIG_PRESS_RUN_NO;

    timer->hold_done = 1;

    return OPENRIG_PRESS_RUN_YES;
}
