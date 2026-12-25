/*
  El panic del arranque anterior, en la RAM del RTC: el motivo, el núcleo y la dirección. El
  manejador del panic se envuelve con --wrap=esp_panic_handler (ver CMakeLists.txt), así que esto
  corre antes de que el IDF imprima y reinicie. Al arrancar, openrig_crash_start() lo lee y lo deja
  en openrig_crash_info(), que la pantalla enseña.

  Aquí dentro no se puede llamar a nada que viva en la flash: el panic puede llegar con la caché
  apagada (el IDF la reactiva dentro de su propio manejador, después de esto) y una llamada así
  colgaría la placa en vez de reiniciarla. Por eso no se guarda el nombre de la tarea ni se recorre
  el backtrace: la tarea la dicen las marcas por tarea de openrig_trace.h.
*/

#include "openrig_crash.h"

#include <stdbool.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_private/cache_utils.h"
#include "esp_private/panic_internal.h"
#include "esp_system.h"

static const char *TAG = "openrig_crash";

#define OPENRIG_CRASH_MAGIC   0x4F524331u      // "ORC1"

typedef struct                      // en la memoria que un reinicio deja como está
{
    uint32_t magic;
    uint32_t count;                 // panics seguidos
    char what[40];                  // el motivo del panic
    uint32_t core;
    uint32_t pc[OPENRIG_CRASH_PCS];
} crash_rtc_t;

static RTC_NOINIT_ATTR crash_rtc_t s_rtc;
static OpenRigCrashInfo s_info;

// ¿Se puede leer esa dirección sin la caché? Rangos del ESP32-S3, a mano y sin llamar a nadie: la
// RAM interna y la del RTC siempre; la flash solo con la caché en marcha (spi_flash_cache_enabled
// sí está en IRAM).
static IRAM_ATTR bool readable(const char* from)
{
    const uint32_t address = (uint32_t)from;

    if (((address >= 0x3FC80000U) && (address < 0x3FD00000U)) ||      // DRAM
        ((address >= 0x40370000U) && (address < 0x403E0000U)) ||      // IRAM
        ((address >= 0x50000000U) && (address < 0x50002000U)))        // RTC
        return true;
    if ((address >= 0x3C000000U) && (address < 0x3D000000U))          // DROM
        return spi_flash_cache_enabled();
    return false;
}

static IRAM_ATTR void copy(char* to, const char* from, size_t n)
{
    size_t i = 0;

    if (readable(from))
        for (; (i + 1) < n && from[i]; i++)
            to[i] = from[i];
    to[i] = 0;
}

static IRAM_ATTR void clear_record(void)
{
    uint8_t* bytes = (uint8_t*)&s_rtc;

    for (size_t i = 0; i < sizeof(s_rtc); i++)
        bytes[i] = 0;
    s_rtc.magic = OPENRIG_CRASH_MAGIC;
}

void __real_esp_panic_handler(panic_info_t* info);

IRAM_ATTR void __wrap_esp_panic_handler(panic_info_t* info)
{
    if (s_rtc.magic != OPENRIG_CRASH_MAGIC)
        clear_record();

    if (!s_rtc.what[0])
    {
        // Solo el primer panic de cada arranque: el segundo ya no dice nada del primero.
        copy(s_rtc.what, g_panic_abort ? g_panic_abort_details : info->reason, sizeof(s_rtc.what));
        if (!s_rtc.what[0])
            copy(s_rtc.what, "?", sizeof(s_rtc.what));
        s_rtc.core = (uint32_t)info->core;
        s_rtc.pc[0] = (uint32_t)info->addr;
    }
    s_rtc.count++;

    __real_esp_panic_handler(info);
}

void openrig_crash_start(void)
{
    const esp_reset_reason_t why = esp_reset_reason();
    const bool crashed = (why == ESP_RST_PANIC) || (why == ESP_RST_INT_WDT) || (why == ESP_RST_TASK_WDT) ||
                         (why == ESP_RST_WDT) || (why == ESP_RST_BROWNOUT);
    uint32_t previous = 0;

    if (crashed && (s_rtc.magic == OPENRIG_CRASH_MAGIC) && s_rtc.what[0])
    {
        s_info.known = 1;
        s_info.count = s_rtc.count;
        s_info.core = s_rtc.core;
        memcpy(s_info.reason, s_rtc.what, sizeof(s_info.reason));
        memcpy(s_info.pc, s_rtc.pc, sizeof(s_info.pc));
        s_info.reason[sizeof(s_info.reason) - 1] = 0;
        previous = s_rtc.count;

        ESP_LOGW(TAG, "The last run ended in a crash: %s, core %u, pc %08x (x%u)", s_info.reason,
                 (unsigned)s_info.core, (unsigned)s_info.pc[0], (unsigned)s_info.count);
    }

    // El registro se limpia: el próximo panic de este arranque será el primero.
    clear_record();
    s_rtc.count = previous;
}

const OpenRigCrashInfo* openrig_crash_info(void)
{
    return &s_info;
}