// Host stub for the UI simulator: every memory region is the PC heap.
#pragma once

#include <stdlib.h>

#include "esp_attr.h"

#define MALLOC_CAP_8BIT     (1 << 0)
#define MALLOC_CAP_DMA      (1 << 1)
#define MALLOC_CAP_INTERNAL (1 << 2)
#define MALLOC_CAP_SPIRAM   (1 << 3)

static inline void* heap_caps_malloc(size_t size, int caps) { (void)caps; return malloc(size); }
static inline void* heap_caps_calloc(size_t n, size_t size, int caps) { (void)caps; return calloc(n, size); }
static inline void* heap_caps_realloc(void* p, size_t size, int caps) { (void)caps; return realloc(p, size); }
static inline void heap_caps_free(void* p) { free(p); }
static inline size_t heap_caps_get_free_size(int caps) { return (caps & MALLOC_CAP_SPIRAM) ? 6000000u : 120000u; }
static inline size_t heap_caps_get_largest_free_block(int caps) { return heap_caps_get_free_size(caps); }
