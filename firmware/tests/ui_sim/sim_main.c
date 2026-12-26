// Simulador de PC del selector de modo (OpenEX | RIG).
// Compila openrig_select.c real con stubs y dibuja la pantalla de arranque.
#include <stdio.h>
#include "lvgl.h"
#include "openrig_select.h"

/* Dummy display buffer para LVGL (800x480) */
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf1[800 * 10];

int main(int argc, char** argv)
{
    (void)argc; (void)argv;

    lv_init();

    lv_disp_draw_buf_init(&draw_buf, buf1, NULL, 800 * 10);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = 800;
    disp_drv.ver_res = 480;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.flush_cb = NULL;
    lv_disp_drv_register(&disp_drv);

    openrig_select_run(false);

    /* Ejecutar unos ticks para que el temporizador del countdown dispare al menos una vez */
    for (int i = 0; i < 6; i++) {
        lv_tick_inc(1000);
        lv_timer_handler();
    }

    return 0;
}