#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "library/byte_source.h"

enum {
#if defined(ECHO_BOARD_NEO) || defined(ECHO_NEO_SIM)
    COVER_FULL_SIZE = 176,
#else
    COVER_FULL_SIZE = 128,
#endif
    COVER_HALF_SIZE = COVER_FULL_SIZE / 2,
    COVER_FULL_PIXELS = COVER_FULL_SIZE * COVER_FULL_SIZE,
    COVER_HALF_PIXELS = COVER_HALF_SIZE * COVER_HALF_SIZE,
    COVERS_VERSION = 1,
    COVERS_HEADER_SIZE = 16,
    COVERS_ENTRY_SIZE = 8
};

typedef enum CoverSize {
    COVER_FULL,
    COVER_HALF
} CoverSize;

typedef struct Covers {
    ByteSource source;
    uint32_t size;
    uint32_t count;
} Covers;

bool covers_open(Covers *covers, ByteSource source, uint32_t size);
bool covers_find(const Covers *covers, uint32_t key, uint32_t *record);
bool covers_read(const Covers *covers, uint32_t record, CoverSize size, uint16_t *pixels);
