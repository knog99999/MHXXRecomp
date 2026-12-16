#pragma once
#include <stdint.h>

// Non-indexed draws often bind everything left in a large vertex pool.
// Round the prefix up in chunks measured from its common end, so adjacent
// draws can still share a copy via vtail_find. Keep the original fallback
// for small pools, distant reads and draws with unbounded first + count.
static inline uint64_t ipad_vertex_span(uint64_t size, uint32_t first, uint32_t count, uint32_t stride, uint32_t max_offset) {
    if (size < (256u << 10) || size > (4u << 20) || first > UINT32_MAX - count || !count) return size;
    // Include the last active attribute and spare room for a full vector.
    uint64_t end = (uint64_t)(first + count - 1) * stride + max_offset + 32;
    if (end > size / 2) return size;
    const uint64_t chunk = 16u << 10;
    return size - ((size - end) & ~(chunk - 1));
}
