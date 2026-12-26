#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define LCD_W 800
#define LCD_H 480
void board_set_upside_down(bool on);
esp_err_t board_init(void);
void board_lvgl_lock(void);
void board_lvgl_unlock(void);
void* board_i2c(void);
void board_download_mode(void);
typedef void (*board_switch_cb_t)(uint8_t pin, bool pressed);
esp_err_t board_switches_start(board_switch_cb_t cb);
bool board_switches_ok(void);