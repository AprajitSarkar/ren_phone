#pragma once
// Pengganti heap_caps ESP32 untuk Linux: semua memori sama saja.
#include <stdlib.h>
#include <stdint.h>
#define MALLOC_CAP_SPIRAM   1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT     4
#define MALLOC_CAP_DMA      8
#define MALLOC_CAP_32BIT    16
#define heap_caps_malloc(n, c)       malloc(n)
#define heap_caps_calloc(n, s, c)    calloc(n, s)
#define heap_caps_realloc(p, n, c)   realloc(p, n)
#define heap_caps_free(p)            free(p)
#define heap_caps_get_free_size(c)          ((size_t)16 * 1024 * 1024)
#define heap_caps_get_largest_free_block(c) ((size_t)16 * 1024 * 1024)
