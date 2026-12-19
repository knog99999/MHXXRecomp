// Synthetic render commands only. No game or plugin files are needed.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define CIMGUI_NO_EXPORT
#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"
#include "hle.h"
#include "forge.h"

static uint8_t ram[0xa00000];
#undef G2H
#define G2H(a) ((void *)(ram + (uint32_t)(a)))
static HostFn hooks[2];
static int count, draws, batches, ends;
static ImDrawList foreground;
void rt_log(const char *fmt, ...) {}
bool kernel_mapped(uint64_t p, uint32_t n) { return p && p < sizeof ram && n <= sizeof ram - p; }
uint32_t hle_register(const char *name, HostFn fn) {
    assert(count < 2);
    hooks[count++] = fn;
    return 0xf0000000 + count * 16;
}
ImDrawList *forge_batch_begin(Cpu *c, uint32_t handle) {
    assert(handle == 77 || !handle);
    batches++;
    return &foreground;
}
void forge_batch_end(uint32_t handle) { ends++; }
static ImVec2_c lo[8], hi[8];
static uint32_t colors[8];
void ImDrawList_AddRectFilled(ImDrawList *d, ImVec2_c a, ImVec2_c b, ImU32 color, float rounding, ImDrawFlags flags) {
    assert(d == &foreground && draws < 8 && !rounding && !flags);
    lo[draws] = a;
    hi[draws] = b;
    colors[draws++] = color;
}

#include "../runtime/compendium.c"

static int warmups;
void guest_call(Cpu *c, uint32_t pc) {
    assert(pc == 0x10000 + 0x11d2c && c->r[1] == 12 && !memcmp(ARGP(0), "MHGU Utility", 12));
    warmups++;
}

int main(void) {
    Cpu cpu = {0};
    const uint8_t id[] = {0x62, 0xc0, 0xd0, 0x99, 0x4d, 0x93, 0xb1, 0xd5, 0xc6, 0xce, 0xf9,
                          0xd7, 0xfb, 0x97, 0x91, 0xda, 0xb3, 0xd9, 0xeb, 0xae, 0xa3, 0x05,
                          0x82, 0xe1, 0xf5, 0x37, 0x57, 0x3a, 0x3b, 0x9e, 0x35, 0xe8};
    const uint32_t base = 0x10000;
    Module m = {.base = base,
                .size = 0x9bd000,
                .text_size = 0x40000,
                .ro_off = 0x40000,
                .ro_size = 0x637000,
                .data_off = 0x677000,
                .data_size = 0x33a000};
    uint8_t *p = ram + base;
    ST32(base + 0x25710, 0xe92d4ff8);
    ST32(base + 0x11d2c, 0xe92d4ff0);
    memcpy(p + 0x4622a, "MHGU Utility", 12);
    ST32(base + 0x2b93c, 0xe92d48f0);
    const uint32_t frame = base + 0x81cb64, item = base + 0x9a5498 + 510 * 12, runs = base + 0x44000;
    const uint8_t sample[] = {0, 2, 8, 4, 255, 128, 32, 200, 9, 3, 1, 2, 11, 22, 33, 99};
    memcpy(G2H(runs), sample, sizeof sample);
    ST32(frame, runs);
    ST32(frame + 4, 2);
    ST32(item, runs);
    ST32(item + 4, 2);
    ST32(item + 8, 0x41c00000);
    assert(!compendium_init(&cpu, &m));
    memcpy(p + 0x40, id, sizeof id);
    m.size = 0x100;
    assert(!compendium_init(&cpu, &m));
    m.size = 0x9bd000;
    ST32(item + 4, 0xffffffffu);
    assert(!compendium_init(&cpu, &m));
    ST32(item + 4, 2);
    ST32(item, base + m.size - 4);
    assert(!compendium_init(&cpu, &m));
    ST32(item, runs);
    ST32(item + 8, 0);
    assert(!compendium_init(&cpu, &m));
    ST32(item + 8, 0x41c00000);
    ST32(base + 0x25710, 0);
    assert(!compendium_init(&cpu, &m));
    ST32(base + 0x25710, 0xe92d4ff8);
    assert(!count && compendium_init(&cpu, &m) && count == 2);
    assert(LD32(base + 0x25714) == 0xf0000010 && LD32(base + 0x2b940) == 0xf0000020);

    assert(!compendium_init(&cpu, &m) && warmups == 1);
    cpu.r[13] = 128;
    cpu.r[0] = 77;
    cpu.r[1] = 0;
    cpu.r[2] = 256;
    cpu.r[3] = 272;
    const float rects[] = {2, 1, 6, 4, 10, 12, 18, 8};
    memcpy(ram + 256, rects, sizeof rects);
    ST32(128, 0xff80ff40);
    hooks[0](&cpu);
    assert(draws == 1 && batches == 1 && ends == 1);
    assert(lo[0].x == 10 && lo[0].y == 14 && hi[0].x == 28 && hi[0].y == 20);
    assert(colors[0] == 0xc8108040);
    cpu.r[2] = 0;
    hooks[0](&cpu);
    cpu.r[2] = 256;
    cpu.r[1] = 9;
    hooks[0](&cpu);
    assert(draws == 1);

    cpu.r[0] = 510;
    // A change to the writable descriptor cannot redirect a draw after setup.
    ST32(item, 0xffffffffu);
    ST32(item + 4, 0xffffffffu);
    float xywh[] = {10, 12, 48, 72};
    memcpy(cpu.r + 1, xywh, 12);
    memcpy(ram + 128, xywh + 3, 4);
    hooks[1](&cpu);
    assert(draws == 3 && batches == 2 && ends == 2);
    assert(lo[1].x == 10 && lo[1].y == 18 && hi[1].x == 26 && hi[1].y == 21);
    assert(lo[2].x == 28 && hi[2].x == 30 && colors[2] == 0x6321160b);
    cpu.r[0] = 511;
    hooks[1](&cpu);
    cpu.r[0] = 510;
    cpu.r[13] = 0;
    hooks[1](&cpu);
    assert(draws == 3 && batches == ends);
    puts("test-compendium: OK");
}
