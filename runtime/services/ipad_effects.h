#pragma once
#include <stdint.h>
#include <string.h>

// One bucket per effect order. Links are one-based so a zeroed table is empty.
typedef struct { uint32_t first, next; } IpadEffectLink;

static inline void ipad_effect_insert(IpadEffectLink *list, uint32_t count, uint32_t slot, uint32_t order) {
    if (order >= count) return;
    list[slot].next = list[order].first;
    list[order].first = slot + 1;
}
