#pragma once
#include <stddef.h>
#include "esp_err.h"

typedef int nvs_handle_t;
enum { NVS_READONLY, NVS_READWRITE };

static inline esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h) { (void)ns; (void)mode; *h = 0; return ESP_FAIL; }
static inline esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *out) { (void)h; (void)key; (void)out; return ESP_FAIL; }
static inline esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t val) { (void)h; (void)key; (void)val; return ESP_FAIL; }
static inline esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_FAIL; }
static inline void nvs_close(nvs_handle_t h) { (void)h; }