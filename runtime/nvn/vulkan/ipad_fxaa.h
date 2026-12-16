#pragma once

#include <stdbool.h>
#include <stdint.h>

// MHXX uses different shader binaries for the same full-screen FXAA pass.
// Restrict this variant to the observed pair and its single input at UV1.
static inline bool ipad_fxaa_pair(uint64_t vs, uint64_t fs, unsigned textures, uint32_t outputs) {
    return fs == UINT64_C(0xb9ed01c5da55e64e) && vs == UINT64_C(0xe38d7b7d5d9e5648) &&
           textures == 1 && (outputs & 2u);
}
