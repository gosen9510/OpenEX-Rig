// La pregunta del encendido: qué modo arrancar. Solo levanta pantalla y táctil; al elegir, guarda
// el modo y reinicia, así que ningún modo hereda nada de esta pantalla.
#pragma once

#include <stdbool.h>

void openrig_select_run(bool upside_down);
