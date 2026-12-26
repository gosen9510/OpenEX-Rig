#pragma once
#include <stdint.h>

#define OPENRIG_CRASH_PCS 4

typedef struct {
    uint8_t known;
    uint32_t count;
    char reason[40];
    uint32_t core;
    uint32_t pc[OPENRIG_CRASH_PCS];
} OpenRigCrashInfo;

static inline const OpenRigCrashInfo* openrig_crash_info(void) {
    static const OpenRigCrashInfo empty = {0};
    return &empty;
}