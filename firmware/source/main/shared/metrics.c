// Memoria libre en el log. Usa un esp_timer: no gasta pila de una tarea propia.
#include "metrics.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#define METRICS_PERIOD_US   (10 * 1000 * 1000)

static const char *TAG = "mem";

static void report(const char *name, uint32_t caps)
{
    ESP_LOGI(TAG, "%s: free %u, min %u, largest %u", name,
             (unsigned)heap_caps_get_free_size(caps),
             (unsigned)heap_caps_get_minimum_free_size(caps),
             (unsigned)heap_caps_get_largest_free_block(caps));
}

static void on_timer(void *arg)
{
    (void)arg;
    report("internal", MALLOC_CAP_INTERNAL);
    report("dma", MALLOC_CAP_DMA);
    report("psram", MALLOC_CAP_SPIRAM);
}

void metrics_start(void)
{
    const esp_timer_create_args_t args = { .callback = on_timer, .name = "mem" };
    esp_timer_handle_t timer;

    if ((esp_timer_create(&args, &timer) != ESP_OK) ||
        (esp_timer_start_periodic(timer, METRICS_PERIOD_US) != ESP_OK))
    {
        ESP_LOGW(TAG, "Memory report not available");
        return;
    }
    on_timer(NULL);
}
