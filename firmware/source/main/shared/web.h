// El servidor web. Funciona mientras el Wi-Fi está encendido.
#pragma once

#include <stdbool.h>

void web_start(void);
void web_stop(void);

// La web de canciones (songs_web.c).
void songs_web_start(void);
void songs_web_stop(void);
bool songs_web_running(void);
