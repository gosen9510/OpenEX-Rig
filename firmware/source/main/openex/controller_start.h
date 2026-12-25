#pragma once

#include <stdbool.h>

// Arranque del modo controller (OpenEX): gestiona sus propias dependencias
// (I2C, platform, display, footswitches, control, MIDI BT, MIDI Serial, USB, library).
// Se llama desde app_main() tras elegir el modo en la pantalla de selección.
void controller_start(bool upside_down);