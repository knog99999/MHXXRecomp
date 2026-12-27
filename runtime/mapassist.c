// MapAssist compatibility for MHXX. The plugin centres a 16:9 canvas. On a taller picture
// exec.c anchors layer 105 (minimap) to the top of the game picture instead.
// Only move the plugin's own minimap quads. Its large map, the game and other
// plugins sharing the same foreground draw list must keep their coordinates.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define CIMGUI_NO_EXPORT
#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"
#include "config.h"
#include "forge.h"
#include "rt.h"
#include "game/addr.h"
#include "pause.h"
#include "map_badges.h"

// The NRO's build ID guards all offsets below. Its free-render callback reads
// eight minimap slots, followed by a separate bank for the large map.
// The draw correction reads only the first bank.
enum { FRAME_COUNTER = 0x1308c, MINI_ENEMY = 0x142e8, UI_ANCHOR = 0x27a04, PICTURE_ASPECT = 0x27a08,
       MINI = 0x27a20, SLOTS = 8, STRIDE = 0x30 };
typedef struct {
    uint32_t frame;
    float original[2], x, y, w, h, z;
    uint32_t tile, visibility;
} Marker;
_Static_assert(sizeof(Marker) <= STRIDE, "minimap marker exceeds slot size");
static const float wide = 16.f / 9.f;

static bool supported(const uint8_t *image, size_t size) {
    static const uint8_t build_id[32] = {
        0x30, 0x03, 0x7d, 0x2e, 0x81, 0x3d, 0x25, 0x6c, 0x4c, 0xe3,
        0x72, 0xa4, 0x73, 0x72, 0xb1, 0x33, 0xa3, 0x94, 0x96, 0x5d
    };
    return size >= MINI + SLOTS * STRIDE && !memcmp(image + 0x40, build_id, sizeof build_id);
}

// GU plugins use GU_SHADOW for code and hooks. Actual enemy objects, however,
// contain vtable pointers into MHXX's main image. Comparing those with the
// shadow range rejects live monsters and leaves just one HUD placeholder.
// Keep the range checks and all the plugin's per-enemy matching logic.
// Only replace loads of the base for these six checks, never the shared base.
bool mapassist_fix_pointers(uint8_t *image, size_t size) {
    if (!supported(image, size)) return false;
    static const struct { unsigned offset; uint32_t load, next; } checks[] = {
        {0x2d50, 0xe5933000, 0xe0463003}, // tracked object
        {0x32e8, 0xe5933000, 0xe2831401}, // candidate list
        {0x3ce8, 0xe5933000, 0xe2832401}, // species key
        {0x4420, 0xe5933000, 0xe2832401}, // nested path
        {0x45b8, 0xe5933000, 0xe2832401}, // direct path
        {0xd7d0, 0xe5922000, 0xe0433002}, // live object
    };
    // Check every site before changing any of the in-memory guest instructions.
    for (size_t i = 0; i < sizeof checks / sizeof checks[0]; ++i) {
        uint32_t pair[2];
        memcpy(pair, image + checks[i].offset, sizeof pair);
        if (pair[0] != checks[i].load || pair[1] != checks[i].next) return false;
    }
    _Static_assert(MAIN_BASE == 0x00200000u, "update ARM immediate for main base");
    for (size_t i = 0; i < sizeof checks / sizeof checks[0]; ++i) {
        uint32_t mov = 0xe3a00602u | (checks[i].load & 0xf000u); // mov Rd, #MAIN_BASE
        memcpy(image + checks[i].offset, &mov, sizeof mov);
    }
    return true;
}

// MHXX 1.5.1. Only follow the minimap handler's exact live object, never the
// quest target index or species (both can refer to the wrong twin).
typedef struct { bool fight, rage, tired, skull; } MonsterStatus;

static bool in_heap(uint32_t p, uint32_t size) {
    return p >= HEAP_BASE && !(p & 3) && kernel_mapped(p, size);
}

// Match Capture Guru (0x280a58, 0x2bdbbc): rank picks a pair in the species
// table, and HP is relative to the actual scaled maximum. Only the explicit
// non-capturable sentinel gets the near-death fallback.
static bool skull_ready(uint32_t enemy, uint32_t state, uint8_t rank, int hp, int max_hp) {
    uint32_t cfg = LD32(enemy + 0x75ec);
    if (!in_heap(cfg, 0xb8)) return false;
    uint32_t table = LD32(cfg + 0xb4);
    if (!in_heap(table, 10)) return false;
    unsigned row = rank == 5 ? 3 : rank == 3 ? 1 : 0;
    uint8_t percent = LD8(table + 3 + 2 * row);
    if (percent == 0xff) return hp <= max_hp / 10;
    return percent > 0 && percent <= 100 && (int16_t)LD16(state + 0x5d6c) > 0
        && (float)hp / max_hp <= percent / 100.f;
}

static MonsterStatus read_status(uint32_t enemy) {
    MonsterStatus none = {0};
    if (!enemy) return none;
    uint32_t quest = LDG(A_G_SQUEST), enemies = LDG(A_G_SENEMY);
    // The quest phase is a byte (0x5aaac0). The separate flag at +0x52
    // can change in HP checks (0x5ab638, 0x5ab6b8) during a hunt.
    if (!in_heap(quest, 0xa8) || LD8(quest + 0x50) != 2 || !in_heap(enemies, 0x44)) return none;
    uint32_t data = LD32(quest + 0xa4);
    if (!in_heap(data, 16) || !LD32(data + 8)) return none;
    unsigned i = 0;
    while (i < 10 && LD32(enemies + 0x1c + 4 * i) != enemy) ++i;
    if (i == 10 || !in_heap(enemy, 0x75f0)) return none;
    uint32_t vtable = LD32(enemy);
    if (vtable < MAIN_BASE || vtable >= SDK_BASE) return none;
    uint32_t state = LD32(enemy + 0x1428);
    if (!in_heap(state, 0x5d6e)) return none;
    int hp = (int32_t)LD32(state + 0x370), max_hp = (int32_t)LD32(state + 0x374);
    if (hp <= 0 || max_hp <= 0 || hp > max_hp) return none;
    uint8_t fight = LD8(state + 0x2c0), tired = LD8(state + 0x505);
    return (MonsterStatus){
        .fight = fight == 1 || fight == 2,
        .rage = LD8(state + 0x518) == 1,      // 0x280658
        .tired = tired == 2 || tired == 3,   // 0x2805fc
        .skull = skull_ready(enemy, state, LD8(data + 15), hp, max_hp)
    };
}

typedef struct { uint32_t enemy; uint64_t start; } Overlap;

static void draw_status(ImDrawList *list, MonsterStatus s, Overlap *cycle, uint32_t enemy,
                        float cx, float cy, float width) {
    if (!s.rage || !s.tired) cycle->enemy = 0;
    if (!(s.fight || s.rage || s.tired || s.skull)) return;
    float scale = width / 28.f;
    float x = cx + width * (20.f / 42.f), y = cy + width * (12.f / 42.f);
    // Give each overlapping state a full second, starting with the red eye.
    // The same pausable clock drives both the switch and the animations.
    uint64_t now = pause_clock_ns();
    float t = (now % 12000000000ull) * 1e-9f;
    uint64_t phase = 0;
    if (s.rage && s.tired) {
        if (cycle->enemy != enemy) *cycle = (Overlap){enemy, now};
        phase = (now - cycle->start) % 2000000000ull;
    }
    if (s.rage && phase < 1000000000ull) {
        draw_badge(list, RAGE, x, y, scale, .5f + .5f * sinf(6.2831853f * t));
    } else if (s.tired) {
        float p = s.rage ? (phase - 1000000000ull) * 1e-9f : fmodf(t, 1.5f) / 1.5f;
        float drop = p < .8f ? p * p / .64f : (1.f - p) * 5.f;
        draw_badge(list, TIRED, x, y + scale * (4 * drop - 1), scale, 0);
    } else if (s.fight) {
        draw_badge(list, FIGHT, x, y, scale, 0);
    }
    if (s.skull) {
        float bob = 1.3f * scale * sinf(3.1415927f * t);
        draw_badge(list, SKULL, x, cy - width * (20.f / 42.f) + bob, scale, 0);
    }
}

// MapAssist 1.0 uses 7 x 14 tiles per sheet and 1024-high texture UVs even
// for micon01. MHXX stores the second sheet at half height. Present the
// plugin with a private, zero-padded BC3 view; leave game resources untouched.
// Both images use 16-GOB block height, so the upper 512 rows are contiguous.
static uint32_t icon_sheet(bool second) {
    uint32_t n = 0;
    const char *name = second ? "GUI\\99_texture\\HD_cmn_micon01_BM_MQ_NOMIP"
                              : "GUI\\99_texture\\HD_cmn_micon00_BM_MQ_NOMIP";
    uint8_t *tex = gametex_member("nativeNX/arc/resident.arc", name, &n);
    // Single-layer 512x512 or 512x1024 BC3 TEX, one level, no offset past the table.
    uint32_t bytes = second ? 0x40000 : 0x80000;
    const uint32_t header[] = {0x00584554, 0x200080a0, second ? 0x10008001 : 0x20008001, 0x11701, bytes, 0};
    if (!tex || n != sizeof header + bytes || memcmp(tex, header, sizeof header)) {
        free(tex);
        return 0;
    }

    // The plugin reads sprite -> texture -> descriptor. Keep a stable pixel
    // address across quests so its own texture cache and outline renderer work.
    uint32_t sprite = hle_alloc(0x400 + 0x80000); // zeroed, transparent BC3 padding
    uint32_t texture = sprite + 0x40, desc = sprite + 0x140, pixels = sprite + 0x400;
    ST32(sprite + 0x28, texture);
    ST32(texture + 0xd0, desc);
    ST32(desc + 0x30, 0x44);
    ST32(desc + 0x1c4, pixels);
    ST32(desc + 0x1d0, 0x80000);
    ST32(desc + 0x1e8, 512);
    ST32(desc + 0x1ec, 1024);
    memcpy(G2H(pixels), tex + sizeof header, bytes);
    free(tex);
    return sprite;
}

static void prepare_sheet(uint8_t *image, size_t size) {
    enum { COUNT = 0x279a0, TILES = 0x279a4, TARGET = 0x27d2c, SECOND = 0x27d34, FIRST = 0x27d38 };
    static uint32_t sheet, fallback;
    static bool tried, tried_first;
    if (size < FIRST + 4 || (tried && !sheet)) return;
    uint32_t count;
    memcpy(&count, image + COUNT, 4);
    if (count > SLOTS) return;
    for (uint32_t j = 0; j < count; ++j) {
        uint32_t tile;
        memcpy(&tile, image + TILES + 4 * j, 4);
        if (tile < 98 || tile >= 98 + 49) continue;
        if (!tried) {
            tried = true;
            sheet = icon_sheet(true);
            LOG("[forge] MapAssist: MHXX second icon sheet %s\n", sheet ? "ready" : "unavailable");
        }
        // The HUD rebinds this slot when changing targets. This only supplies
        // the image; the plugin remains responsible for visibility and identity.
        if (!sheet) return;
        memcpy(image + SECOND, &sheet, 4);

        // MapAssist checks micon00 even for tiles on micon01. When the
        // monster scan wins the race with the HUD (e.g. Barroth, quest 717),
        // only micon01 is bound. Never replace an existing first sheet.
        // Wait for panel discovery. A nonzero FIRST disables the plugin's
        // own lookup of the target sprite at 0x54c4.
        uint32_t first, target;
        memcpy(&first, image + FIRST, 4);
        memcpy(&target, image + TARGET, 4);
        if (target && !first) {
            if (!tried_first) {
                tried_first = true;
                fallback = icon_sheet(false);
                LOG("[forge] MapAssist: MHXX first icon sheet fallback %s\n", fallback ? "ready" : "unavailable");
            }
            if (fallback) memcpy(image + FIRST, &fallback, 4);
        }
        break;
    }
}

int mapassist_begin(uint8_t *image, size_t size) {
    if (!supported(image, size)) return -1;
    prepare_sheet(image, size);
    return igGetForegroundDrawList_Nil()->VtxBuffer.Size;
}

void mapassist_end(const uint8_t *image, int first) {
    ImDrawList *list = igGetForegroundDrawList_Nil();
    ImVector_ImDrawVert *vertices = &list->VtxBuffer;
    bool adjust = g_render_aspect > 0 && wide - g_render_aspect > .01f;
    if (vertices->Size <= first || (vertices->Size - first) % 4) return;

    // Match device.c's centred presentation, including bars and even-size
    // rounding. With FSR the HUD is presented at the output resolution.
    ImVec2_c screen = igGetIO_Nil()->DisplaySize;
    const uint32_t *out = g_fsr_output[0] ? g_fsr_output : g_render_size;
    if (!out[0] || !out[1] || screen.x <= 0 || screen.y <= 0) return;
    float fit = fminf(screen.x / out[0], screen.y / out[1]);
    float width = out[0] * fit, height = out[1] * fit;
    float left = (screen.x - width) / 2, top = (screen.y - height) / 2;
    float sy = g_render_aspect / wide;

    // Identify quads by their centre in the plugin's original projection.
    // Both settings are in hundredths. Anchor 0 centres the HUD, 1 uses the edges.
    int32_t aspect, anchor;
    memcpy(&aspect, image + PICTURE_ASPECT, sizeof aspect);
    memcpy(&anchor, image + UI_ANCHOR, sizeof anchor);
    float picture = aspect > 0 ? aspect / 100.f : screen.x / screen.y;
    float ph = fminf(screen.y, screen.x / picture);
    float scale = ph * fminf(picture, wide) / 1280;
    float ui = anchor == 1 ? picture : anchor > 0 ? anchor / 100.f : wide;
    float right = ph * fmaxf(0, fminf(picture, ui) - wide) / 2;

    // MapAssist stops drawing a slot after three frames but retains its coordinates.
    uint32_t now;
    memcpy(&now, image + FRAME_COUNTER, sizeof now);
    struct { float x, y, width; } icons[SLOTS] = {0};
    for (int i = first; i < vertices->Size; i += 4) {
        ImDrawVert *v = vertices->Data + i;
        float cx = (v[0].pos.x + v[2].pos.x) / 2, cy = (v[0].pos.y + v[2].pos.y) / 2;
        for (int j = 0; j < SLOTS; ++j) {
            Marker m;
            memcpy(&m, image + MINI + STRIDE * j, sizeof m);
            if (!m.frame || now - m.frame > 3 || !(fabsf(m.z - 105) < .5f)) continue;
            // The icon and its outline have different sizes but the same centre.
            float px = screen.x / 2 + right + (m.x - 640) * scale;
            float py = screen.y / 2 + (m.y - 360) * scale;
            if (!(fabsf(px - cx) < .5f && fabsf(py - cy) < .5f)) continue;
            float dx = adjust ? left + m.x * width / 1280 - cx : 0;
            float dy = adjust ? top + m.y * height * sy / 720 - cy : 0;
            if (adjust) {
                for (int k = 0; k < 4; ++k) {
                    v[k].pos.x += dx;
                    v[k].pos.y += dy;
                }
            }
            // Use the smaller (inner) quad. Never reveal a silhouette or '?'.
            float w = fabsf(v[2].pos.x - v[0].pos.x);
            if (m.visibility == 2 && w > 0 && (!icons[j].width || w < icons[j].width)) {
                icons[j].x = cx + dx;
                icons[j].y = cy + dy;
                icons[j].width = w;
            }
            break;
        }
    }
    // Appending geometry may reallocate the list. Finish reading all quads first.
    static Overlap cycles[SLOTS];
    for (int j = 0; j < SLOTS; ++j) {
        if (!icons[j].width) {
            cycles[j].enemy = 0;
            continue;
        }
        uint32_t enemy;
        memcpy(&enemy, image + MINI_ENEMY + 4 * j, sizeof enemy);
        draw_status(list, read_status(enemy), &cycles[j], enemy, icons[j].x, icons[j].y, icons[j].width);
    }
}
