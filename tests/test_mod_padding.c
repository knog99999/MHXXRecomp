// Exercise the mod loader and the real interpreter range registry on a synthetic module.
#include <assert.h>
#include <stdlib.h>
#include "cpu.h"
static unsigned char image[512];
#undef G2H
#define G2H(a) ((void *)(image + (uint32_t)(a)))
#include "../runtime/mods.c"
#include "interp.h"

Module g_modules[MAX_MODULES];
void rt_fatal_trace(void) { abort(); }
void rt_log(const char *fmt, ...) { (void)fmt; }

int main(void) {
    for (int i = 0; i < 3; ++i) {
        Module *m = &g_modules[i];
        m->name = "test";
        m->base = 128 * i;
        m->size = 128;
        m->text_size = 32;
        m->ro_off = 96;
        Apply a = {m, "test", "fixture", 0, 0, 0};
        const uint8_t bytes[100] = {1, 2, 3, 4};
        apply(&a, 48, bytes, 8);
        assert(image[m->base + 48] == 1);
        assert(interp_owns(m->base + 48) == (i < 2));
        if (i == 2) break;  // subsdk: no new range
        apply(&a, 64, bytes, 3);
        apply(&a, 69, bytes, 10);  // only [72, 76) is a complete word
        apply(&a, 92, bytes, 12);  // crosses into rodata
        apply(&a, 100, bytes, 8);
        apply(&a, 28, bytes, 8);  // crosses from compiled text
        assert(a.code == 1);
        apply(&a, 44, bytes, 100);
        assert(a.bad == 1);
        for (unsigned j = 0; j < m->size; ++j) {
            int expected = (32 <= j && j < 36) || (48 <= j && j < 56) ||
                           (72 <= j && j < 76) || (92 <= j && j < 96);
            assert(interp_owns(m->base + j) == expected);
        }
    }
    for (int i = 0; i < npending; ++i) free(pending[i].bytes);
    free(pending);
    puts("test-mod-padding: OK");
}
