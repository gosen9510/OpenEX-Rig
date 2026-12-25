// La interfaz de crash.h de tonex-rig sobre el registro de panic de la placa (openrig_crash.c).
#include "crash.h"

#include <stdio.h>

#include "cJSON.h"
#include "openrig_crash.h"

void crash_start(void)
{
}

void crash_restarting(void)
{
}

bool crash_wifi_off(void)
{
    const OpenRigCrashInfo* info = openrig_crash_info();

    return info->known && (info->count >= 2);
}

void crash_wifi_back(void)
{
}

void crash_text(char* out, size_t n)
{
    const OpenRigCrashInfo* info = openrig_crash_info();

    out[0] = 0;
    if (info->known)
        snprintf(out, n, "A crash (%s) at 0x%08x", info->reason, (unsigned)info->pc[0]);
}

char* crash_json(void)
{
    char text[96];
    char code[16];
    const OpenRigCrashInfo* info = openrig_crash_info();

    if (!info->known)
        return NULL;
    crash_text(text, sizeof(text));
    snprintf(code, sizeof(code), "0x%08x", (unsigned)info->pc[0]);
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "text", text);
    cJSON_AddNumberToObject(root, "count", info->count);
    cJSON_AddStringToObject(root, "code", code);
    cJSON_AddStringToObject(root, "build", "");
    char* out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

void crash_clear(void)
{
}
