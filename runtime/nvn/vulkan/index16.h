#pragma once
#include <stdint.h>
#include <string.h>

// Highest vertex index referenced by the draw, ignoring primitive restart.
static inline uint32_t max_index16_scan(const uint16_t *s, uint32_t n, uint16_t skip) {
    uint32_t i = 0, m = 0;
#if defined(MHXX_IPAD) && defined(__aarch64__)
    if (n >= 16) {
        // Use Clang vectors for NEON. arm_neon.h conflicts with the guest's
        // VFP conversion helpers. memcpy also accepts unaligned vector loads.
        typedef uint16_t U16x8 __attribute__((ext_vector_type(8)));
        U16x8 a = {0}, b = {0};
        for (; n - i >= 16; i += 16) {
            U16x8 x, y;
            memcpy(&x, s + i, sizeof x);
            memcpy(&y, s + i + 8, sizeof y);
            // A restart token contributes zero, as in the scalar loop.
            a = __builtin_elementwise_max(a, x & (U16x8)(x != skip));
            b = __builtin_elementwise_max(b, y & (U16x8)(y != skip));
        }
        m = __builtin_reduce_max(__builtin_elementwise_max(a, b));
    }
#endif
    for (; i < n; i++) if (s[i] > m && s[i] != skip) m = s[i];
    return m;
}
