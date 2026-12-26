// Host stub for the UI simulator. The clock is virtual: it advances only when the simulator runs.
#pragma once

#include <stdint.h>

#include "esp_attr.h"
#include "esp_err.h"

int64_t esp_timer_get_time(void);
