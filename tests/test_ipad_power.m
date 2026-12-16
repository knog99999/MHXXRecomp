// Build the iPad paths against Foundation on the Mac without an app container or game data.
#import "../runtime/platform/ipad.m"
#include "config.h"
#include "nvn/nvn.h"
#include "services/ipad_effects.h"
#include "nvn/vulkan/index16.h"
#include "nvn/vulkan/ipad_fxaa.h"
#include "nvn/vulkan/ipad_vertex.h"
#include "nvn/vulkan/ipad_rows.h"
#include "platform/ipad_pacing.h"
#include <assert.h>
#include <math.h>
#include <string.h>

void rt_log(const char *fmt, ...) { (void)fmt; }

static void test_frame_sleep(void) {
    Cpu c = {0};
    c.r[14] = 0xd9a744;
    c.v.f[22] = 60;
    c.v.f[20] = 1;  // 60 fps, 0.25 frame elapsed, 12.5 ms remaining
    c.v.f[16] = .25f;
    int64_t ns = ipad_frame_sleep_ns(&c, 11000000);
    assert(ns >= 12000000 && ns <= 12250000);
    assert(ipad_frame_sleep_ns(&c, 10000000) == 10000000);  // different sleep request
    assert(ipad_frame_sleep_ns(&c, 11000001) == 11000001);
    c.v.f[20] = 2;  // 30 fps, 25 ms remaining
    c.v.f[16] = .5f;
    ns = ipad_frame_sleep_ns(&c, 24000000);
    assert(ns >= 24500000 && ns <= 24750000);
    c.v.f[20] = .25f;  // 240 fps, 2.5 ms remaining
    c.v.f[16] = .1f;
    ns = ipad_frame_sleep_ns(&c, 1000000);
    assert(ns >= 2000000 && ns <= 2250000);
    assert(ipad_frame_sleep_ns(&c, 0) == 0);
    assert(ipad_frame_sleep_ns(&c, -1) == -1);
    c.r[14] = 0xd9a5cc;  // the same function's separate 1 ms wait
    assert(ipad_frame_sleep_ns(&c, 1000000) == 1000000);

    c.r[14] = 0xd9a744;
    c.v.f[22] = 0;
    assert(ipad_frame_sleep_ns(&c, 1000000) == 1000000);
    c.v.f[22] = 60;
    c.v.f[16] = NAN;
    assert(ipad_frame_sleep_ns(&c, 1000000) == 1000000);
    c.v.f[16] = 1;  // past the deadline
    assert(ipad_frame_sleep_ns(&c, 1000000) == 1000000);
    c.v.f[16] = 0;
    c.v.f[20] = 3;  // 50 ms is outside the normal frame range
    assert(ipad_frame_sleep_ns(&c, 49000000) == 49000000);
}

static void test_index_scan(void) {
    // Two batches, an unaligned start, and a scalar tail. The largest
    // value may be the primitive restart token, in either batch or tail.
    _Alignas(16) uint16_t values[41] = {0};
    uint16_t *s = values + 1;
    assert(max_index16_scan(s, 0, 0) == 0);
    for (int i = 0; i < 40; ++i) s[i] = 42;
    assert(max_index16_scan(s, 40, 42) == 0);
    s[0] = 32000;
    s[7] = s[16] = s[39] = UINT16_MAX;
    s[15] = 50123;
    s[31] = 50124;
    s[32] = 63000;
    assert(max_index16_scan(s, 15, UINT16_MAX) == 32000);
    assert(max_index16_scan(s, 16, UINT16_MAX) == 50123);
    assert(max_index16_scan(s, 31, UINT16_MAX) == 50123);
    assert(max_index16_scan(s, 32, UINT16_MAX) == 50124);
    assert(max_index16_scan(s, 33, UINT16_MAX) == 63000);
    assert(max_index16_scan(s, 40, UINT16_MAX) == 63000);
    assert(max_index16_scan(s, 32, 50124) == UINT16_MAX);
}

static void test_vertex_span(void) {
    const uint64_t pool = 2u << 20;
    assert(ipad_vertex_span(pool, 0, 4, 28, 16) == 16384);
    assert(ipad_vertex_span(pool - 560, 8, 4, 28, 16) + 560 == 16384);  // shared tail
    assert(ipad_vertex_span(pool, 0, 1, 0, 16380) == 32768);
    assert(ipad_vertex_span(pool, UINT32_MAX, 3, 4, 0) == pool);
    assert(ipad_vertex_span(pool, 10, 0, 4, 0) == pool);
    assert(ipad_vertex_span(pool, 0, 100000, 16, 0) == pool);
    assert(ipad_vertex_span(16384, 0, 4, 16, 0) == 16384);
    assert(ipad_vertex_span(5u << 20, 0, 4, 16, 0) == (5u << 20));
    for (uint32_t first = 0; first < 65536; first += 7) {
        const uint64_t size = pool - 3 * first;
        const uint64_t end = ((uint64_t)first + 3) * 24 + 48;
        const uint64_t n = ipad_vertex_span(size, first, 4, 24, 16);
        assert(n <= size && (n == size || (n >= end && n - end < 16384)));
        assert((size - n) % 16384 == 0);
    }
}

static void test_table_rows(void) {
    uint8_t a[64 * 16] = {0}, b[sizeof a];
    IpadRows same = ipad_changed_rows(a, a, 16, 64);
    assert(!same.count);
    for (unsigned first = 0; first < 64; first++) {
        for (unsigned last = first; last < 64; last++) {
            memcpy(b, a, sizeof b);
            b[first * 16] = b[last * 16 + 15] = 1;
            IpadRows rows = ipad_changed_rows(a, b, 16, 64);
            assert(rows.first == first && rows.count == last - first + 1);
            memcpy(a + 16 * rows.first, b + 16 * rows.first, 16 * rows.count);
            assert(!memcmp(a, b, sizeof a));
            memset(a, 0, sizeof a);
        }
    }
    const uint16_t indices[] = {1, 4, UINT16_MAX, 22, 3};
    uint32_t vertices = max_index16_scan(indices, 5, UINT16_MAX) + 1;
    assert(vertices == 23);
    uint64_t bytes = ipad_vertex_span(1u << 20, 0, vertices, 1024, 28);
    assert(bytes == 32768 && bytes >= 22 * 1024 + 28 + 32);
}

// Compare all integer slots, including those copied by generic command recorders.
static void test_nvn_arguments(void) {
    const char *sigs[] = {"i", "iiil", "iiili", "iiiili", "iili", "ifif", NULL};
    uint32_t stack[32];
    uintptr_t old = g_guest_base;
    g_guest_base = (uintptr_t)stack;
    Cpu c = {0};
    for (unsigned t = 0; t < 256; ++t) {
        for (unsigned i = 0; i < 4; ++i) c.r[i] = 0x80000000u + t * 7919u + i;
        for (unsigned i = 0; i < 32; ++i) stack[i] = 0xf0a01234u ^ (t * 101u + i);
        c.r[13] = (t % 16) * 4;
        for (unsigned i = 0; i < sizeof sigs / sizeof *sigs; ++i) {
            NvnArgs normal = {0}, fast = {0};
            nvn_args(&c, sigs[i], &normal);
            nvn_read_args(&c, sigs[i], &fast);
            assert(!memcmp(&normal, &fast, sizeof normal));
        }
    }
    g_guest_base = old;
}

static void test_effect_order(void) {
    // Invalid orders, gaps, ties and the game's 70-slot configuration.
    IpadEffectLink links[130];
    uint32_t orders[130];
    for (uint32_t n = 0; n <= 130; n++) {
        memset(links, 0, sizeof links);
        for (uint32_t i = n; i-- > 0;) {
            orders[i] = i % 13 == 0 ? UINT32_MAX : (i * 3 + n) % (n / 2 + 2);
            ipad_effect_insert(links, n, i, orders[i]);
        }
        for (uint32_t k = 0; k < n; k++) {
            uint32_t link = links[k].first;
            for (uint32_t i = 0; i < n; i++) {
                if (orders[i] != k) continue;
                assert(link == i + 1);
                link = links[link - 1].next;
            }
            assert(!link);
        }
    }
}

// The iPad program cache contains this MHXX vertex/fragment pair. A
// different vertex interface must not select the full-screen replacement.
static void test_ipad_fxaa(void) {
    const uint64_t vs = UINT64_C(0xe38d7b7d5d9e5648), fs = UINT64_C(0xb9ed01c5da55e64e);
    assert(ipad_fxaa_pair(vs, fs, 1, 7));
    assert(!ipad_fxaa_pair(vs ^ 1, fs, 1, 7));
    assert(!ipad_fxaa_pair(vs, fs ^ 1, 1, 7));
    assert(!ipad_fxaa_pair(vs, fs, 2, 7));
    assert(!ipad_fxaa_pair(vs, fs, 1, 1));
    assert(!ipad_fxaa_pair(0, 0, 1, 7));
}

int main(void) {
    @autoreleasepool {
        test_ipad_fxaa();
        test_frame_sleep();
        test_index_scan();
        test_vertex_span();
        test_table_rows();
        test_nvn_arguments();
        test_effect_order();
        assert(!strcmp(heat_label(NSProcessInfoThermalStateNominal), "정상"));
        assert(!strcmp(heat_label(NSProcessInfoThermalStateFair), "약간 높음"));
        assert(!strcmp(heat_label(NSProcessInfoThermalStateSerious), "높음"));
        assert(!strcmp(heat_label(NSProcessInfoThermalStateCritical), "매우 높음"));
        unsetenv("MHGU_PIPE_WORKERS");
        unsetenv("MHGU_WARM_WORKERS");
        ipad_power_init();
        assert(!strcmp(getenv("MHGU_PIPE_WORKERS"), "3"));
        assert(!strcmp(getenv("MHGU_WARM_WORKERS"), "1"));
        assert(strlen(ipad_thermal_label()));
        Config defaults = config_defaults();
        assert(defaults.anisotropy == 2 && defaults.shader_prewarm == 1);
        for (uint64_t ns = 50000; ns <= 4000000; ns *= 2) {
            uint64_t until = plat_now_ns() + ns;
            plat_sleep_until_ns(until);
            assert(plat_now_ns() >= until);
        }
        puts("iPad graphics defaults, index scan, vertex copies, FXAA, texture rows, NVN arguments, effect order, thermal levels, frame pacing and timer deadlines: OK");
    }
}
