#include "board.h"

void board_set_upside_down(bool on) { (void)on; }
esp_err_t board_init(void) { return ESP_OK; }
void board_lvgl_lock(void) { }
void board_lvgl_unlock(void) { }
void* board_i2c(void) { return NULL; }
void board_download_mode(void) { }
typedef void (*board_switch_cb_t)(uint8_t pin, bool pressed);
esp_err_t board_switches_start(board_switch_cb_t cb) { (void)cb; return ESP_OK; }
bool board_switches_ok(void) { return true; }