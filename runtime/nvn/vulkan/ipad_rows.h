#pragma once
#include <stdint.h>
#include <string.h>

typedef struct { uint32_t first, count; } IpadRows;

// Compare whole rows at the two edges. A single upload also covers
// unchanged rows between changed ones. Return the empty span for a match.
static inline IpadRows ipad_changed_rows(const uint8_t *before, const uint8_t *now, uint32_t pitch, uint32_t rows) {
    uint32_t first = 0;
    while (first < rows && !memcmp(before + first * pitch, now + first * pitch, pitch)) first++;
    while (rows > first && !memcmp(before + (rows - 1) * pitch, now + (rows - 1) * pitch, pitch)) rows--;
    return (IpadRows){first, rows - first};
}
