// MHGU Utility 0.3 Korean: the frame artwork and item icons are lists of
// coloured rectangles. The gathering checklist alone emits >10,000 per frame.
// Run its two pure drawing helpers on the host, leaving layout, translations,
// input, tracking and the actual map updates to the plugin.
#pragma STDC FP_CONTRACT OFF
#include <math.h>
#include <string.h>
#ifndef CIMGUI_INCLUDED
#define CIMGUI_NO_EXPORT
#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#endif
#include "cimgui.h"
#include "forge.h"
#include "hle.h"

enum {
    PART = 0x25710,
    PREVIEW = 0x2b93c,
    FRAMES = 0x81cb64,
    ICONS = 0x9a5498,
    FRAME_COUNT = 9,
    ICON_COUNT = 511,
    ROW_BYTES = 12
};

typedef struct {
    uint8_t x, y, w, h;
    uint32_t color;
} Run;
_Static_assert(sizeof(Run) == 8, "sprite run size");
typedef struct {
    const Run *runs;
    uint32_t count;
} Sprite;
static Sprite frames[FRAME_COUNT], icons[ICON_COUNT];

// Only the relocated, read-only runs inside this module can be used. Snapshot
// the spans at init so later plugin writes to a descriptor cannot change them.
static bool read_sprites(const Module *m, uint32_t offset, Sprite *out, unsigned n) {
    for (unsigned i = 0; i < n; ++i) {
        uint32_t row = m->base + offset + i * ROW_BYTES;
        uint32_t start = LD32(row), count = LD32(row + 4);
        if (offset == ICONS && count && LD32(row + 8) != 0x41c00000) return false; // 24.0f
        if (!count) {
            out[i] = (Sprite){0};
            continue;
        }
        uint32_t pos = start - m->base - m->ro_off;
        if ((pos & 3) || pos >= m->ro_size || count > (m->ro_size - pos) / sizeof(Run)) return false;
        out[i] = (Sprite){G2H(start), count};
    }
    return true;
}

static uint32_t tint(uint32_t pixel, uint32_t rgb) {
    // This build preserves the source alpha.
    if (rgb == UINT32_MAX) return pixel;
    uint32_t result = pixel & 0xff000000;
    for (int shift = 0; shift < 24; shift += 8)
        result |= (((pixel >> shift) & 255) * ((rgb >> shift) & 255) / 255) << shift;
    return result;
}

static void draw_part(Cpu *c) {
    uint32_t list = ARG(0), id = ARG(1);
    if (!list || id >= FRAME_COUNT || !kernel_mapped(ARG(2), 16) || !kernel_mapped(ARG(3), 16) ||
        !kernel_mapped(c->r[13], 4))
        return;
    float src[4], dst[4];
    memcpy(src, ARGP(2), sizeof src);
    memcpy(dst, ARGP(3), sizeof dst);
    if (!(src[2] > 0 && src[3] > 0 && dst[2] > 0 && dst[3] > 0)) return;
    uint32_t color = STK(0);
    ImDrawList *draw = forge_batch_begin(c, list);
    if (!draw) return;
    const Sprite *sprite = &frames[id];
    for (uint32_t i = 0; i < sprite->count; ++i) {
        const Run *r = &sprite->runs[i];
        float x0 = fmaxf(r->x, src[0]), y0 = fmaxf(r->y, src[1]);
        float x1 = fminf(r->x + r->w, src[0] + src[2]), y1 = fminf(r->y + r->h, src[1] + src[3]);
        if (x0 >= x1 || y0 >= y1) continue;
        ImVec2_c a = {dst[0] + (x0 - src[0]) * dst[2] / src[2], dst[1] + (y0 - src[1]) * dst[3] / src[3]};
        ImVec2_c b = {dst[0] + (x1 - src[0]) * dst[2] / src[2], dst[1] + (y1 - src[1]) * dst[3] / src[3]};
        ImDrawList_AddRectFilled(draw, a, b, tint(r->color, color), 0, 0);
    }
    forge_batch_end(list);
}

static void draw_icon(Cpu *c) {
    uint32_t id = ARG(0);
    if (id >= ICON_COUNT || !icons[id].count || !kernel_mapped(c->r[13], 4)) return;
    // The plugin exports this helper with the soft-float calling convention.
    float p[4];
    memcpy(p, &c->r[1], 12);
    memcpy(p + 3, G2H(c->r[13]), 4);
    ImDrawList *draw = forge_batch_begin(c, 0);
    if (!draw) return;
    const Sprite *sprite = &icons[id];
    for (uint32_t i = 0; i < sprite->count; ++i) {
        const Run *r = &sprite->runs[i];
        ImVec2_c a = {p[0] + r->x * p[2] / 24, p[1] + r->y * p[3] / 24};
        ImVec2_c b = {p[0] + (r->x + r->w) * p[2] / 24, p[1] + (r->y + 1) * p[3] / 24};
        ImDrawList_AddRectFilled(draw, a, b, r->color, 0, 0);
    }
    forge_batch_end(0);
}

bool compendium_init(Cpu *c, const Module *m) {
    static const uint8_t id[] = {0x62, 0xc0, 0xd0, 0x99, 0x4d, 0x93, 0xb1, 0xd5, 0xc6, 0xce, 0xf9,
                                 0xd7, 0xfb, 0x97, 0x91, 0xda, 0xb3, 0xd9, 0xeb, 0xae, 0xa3, 0x05,
                                 0x82, 0xe1, 0xf5, 0x37, 0x57, 0x3a, 0x3b, 0x9e, 0x35, 0xe8};
    static bool active;
    enum { TRANSLATE = 0x11d2c, TITLE = 0x4622a };
    if (active || m->size < ICONS + ICON_COUNT * ROW_BYTES || m->base > UINT32_MAX - m->size || m->text_off != 0 ||
        m->text_size != 0x40000 || m->ro_off != 0x40000 || m->ro_size != 0x637000 ||
        memcmp(G2H(m->base + 0x40), id, sizeof id) || LD32(m->base + TRANSLATE) != 0xe92d4ff0 ||
        memcmp(G2H(m->base + TITLE), "MHGU Utility", 12) || LD32(m->base + PART) != 0xe92d4ff8 ||
        LD32(m->base + PREVIEW) != 0xe92d48f0 || !read_sprites(m, FRAMES, frames, FRAME_COUNT) ||
        !read_sprites(m, ICONS, icons, ICON_COUNT))
        return false;
    // Forge has finished relocating the plugin. Only its in-memory copy changes.
    ST32(m->base + PART + 4, hle_register("compendium:part", draw_part));
    ST32(m->base + PART, 0xe51ff004u);
    ST32(m->base + PREVIEW + 4, hle_register("compendium:preview", draw_icon));
    ST32(m->base + PREVIEW, 0xe51ff004u);
    active = true;
    // The first translated label populates the plugin's process-local name
    // cache. Do it once after its init, with the modded RomFS already mounted,
    // so a hunt doesn't stall on thousands of file lookups. No save access.
    c->r[0] = m->base + TITLE;
    c->r[1] = 12;
    guest_call(c, m->base + TRANSLATE);
    return true;
}
