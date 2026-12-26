// PC screen captures of the whole interface: boot selector, OpenEX (Controller) and Tonex Rig (Songs).
// The real UI code draws; the pedal, the board and the library are fakes. Run through tools/ui_sim.py.
//   ui_sim.exe --list                 the names of the captures
//   ui_sim.exe <name> <file.ppm>      one capture, in a process of its own
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "openrig_select.h"
#include "openrig_ui.h"
#include "songs_ui.h"
#include "sim.h"

#define W 800
#define H 480
#define STEP_MS 10

static lv_color_t s_buf[W * H], s_frame[W * H];
static lv_point_t s_point;
static bool s_pressed, s_openex;
static int64_t s_now_us;

bool sim_pedal = true, sim_tuner, sim_wifi;

int64_t esp_timer_get_time(void) { return s_now_us; }

// ---- screen and touch

static void flush(lv_disp_drv_t* drv, const lv_area_t* a, lv_color_t* px)
{
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++)
            s_frame[y * W + x] = *px++;
    lv_disp_flush_ready(drv);
}

static void touch_read(lv_indev_drv_t* drv, lv_indev_data_t* data)
{
    (void)drv;
    data->point = s_point;
    data->state = s_pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

static void run(int ms)
{
    for (int t = 0; t < ms; t += STEP_MS)
    {
        s_now_us += STEP_MS * 1000;
        lv_tick_inc(STEP_MS);
        if (s_openex)
            openrig_ui_refresh();
        lv_timer_handler();
    }
}

static void press_at(int x, int y, int ms)
{
    s_point.x = x;
    s_point.y = y;
    s_pressed = true;
    run(ms);
    s_pressed = false;
    run(500);
}

// The label shown with `text`. Exact text wins over a part of it; `first` picks the oldest match
// (the header), else the newest one (what is drawn on top).
static void search(lv_obj_t* obj, const char* text, bool first, lv_obj_t** exact, lv_obj_t** part)
{
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN))
        return;
    if (lv_obj_check_type(obj, &lv_label_class))
    {
        const char* have = lv_label_get_text(obj);
        if (!strcmp(have, text) && !(first && *exact))
            *exact = obj;
        else if (strstr(have, text) && !(first && *part))
            *part = obj;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(obj); i++)
        search(lv_obj_get_child(obj, i), text, first, exact, part);
}

static void on_label(const char* text, bool first, int ms)
{
    lv_obj_t *exact = NULL, *part = NULL;
    search(lv_scr_act(), text, first, &exact, &part);
    lv_obj_t* label = exact ? exact : part;
    if (!label)
    {
        fprintf(stderr, "no label \"%s\" on the screen\n", text);
        exit(1);
    }
    lv_obj_scroll_to_view_recursive(label, LV_ANIM_OFF);
    lv_obj_update_layout(label);
    lv_area_t a;
    lv_obj_get_coords(label, &a);
    press_at((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, ms);
}

static void tap(const char* text)   { on_label(text, false, 80); }
static void tap1(const char* text)  { on_label(text, true, 80); }
static void hold(const char* text)  { on_label(text, false, 800); }

// A card of the Blocks view, by its place in the chain (two rows of seven).
static void hold_block(int i) { press_at(70 + (i % 7) * 110, 125 + (i / 7) * 162, 800); }

static void save(const char* path)
{
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(NULL);
    FILE* f = fopen(path, "wb");
    if (!f)
    {
        perror(path);
        exit(1);
    }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++)
    {
        lv_color32_t c = { .full = lv_color_to32(s_frame[i]) };
        unsigned char rgb[3] = { c.ch.red, c.ch.green, c.ch.blue };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

// ---- the three programs

static void selector(void)
{
    openrig_select_run(false);
    run(200);
}

static void openex(void)
{
    s_openex = true;
    openrig_ui_init();
    fake_openex_midi_map();
    run(1000);
}

static void rig(void)
{
    fake_rig_init();
    ui_build();
    run(500);
}

#include "sim_scenes.h"

int main(int argc, char** argv)
{
    const int count = (int)(sizeof(SCENES) / sizeof(SCENES[0]));
    if (argc == 2 && !strcmp(argv[1], "--list"))
    {
        for (int i = 0; i < count; i++)
            puts(SCENES[i].name);
        return 0;
    }
    if (argc != 3)
    {
        fprintf(stderr, "use: ui_sim.exe --list | <name> <file.ppm>\n");
        return 2;
    }

    lv_init();
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t disp;
    static lv_indev_drv_t indev;
    lv_disp_draw_buf_init(&draw, s_buf, NULL, W * H);
    lv_disp_drv_init(&disp);
    disp.hor_res = W;
    disp.ver_res = H;
    disp.draw_buf = &draw;
    disp.flush_cb = flush;
    lv_disp_drv_register(&disp);
    lv_indev_drv_init(&indev);
    indev.type = LV_INDEV_TYPE_POINTER;
    indev.read_cb = touch_read;
    lv_indev_drv_register(&indev);

    for (int i = 0; i < count; i++)
    {
        if (!strcmp(SCENES[i].name, argv[1]))
        {
            SCENES[i].draw();
            save(argv[2]);
            return 0;
        }
    }
    fprintf(stderr, "no capture named %s\n", argv[1]);
    return 2;
}
