// The MHXX 1.5.1 limiter sleeps for floor(remaining_ms) - 1, then polls
// the clock for the last 1-2 ms. Leave it a shorter tail for wake-up jitter.
#pragma once
#include "../cpu.h"
#include "../game/addr.h"

static inline int64_t ipad_frame_sleep_ns(const Cpu *c, int64_t ns) {
    // The SDK tail-calls its sleep SVC, preserving the game's link register
    // and the callee-saved VFP registers. Only adjust this one call site.
    if (!A_FRAME_SLEEP_RET || c->r[14] != A_FRAME_SLEEP_RET || ns <= 0) return ns;
    float rate = c->v.f[22], target = c->v.f[20], elapsed = c->v.f[16];
    if (!(rate > 0 && elapsed >= 0)) return ns;

    // Match the game's single-precision calculation at 0xd9a70c. Only
    // extend a normal frame wait if it reproduces the exact SVC request.
    float ms = (1000.0f / rate) * (target - elapsed);
    if (!(ms >= 2 && ms <= 34) || ((int64_t)ms - 1) * 1000000 != ns) return ns;
    const int64_t wake_margin_ns = 400000;
    return (int64_t)((double)ms * 1000000) - wake_margin_ns;
}
