// MapAssist compatibility for MHXX. The plugin centres a 16:9 canvas. On a taller picture
// exec.c anchors layer 105 (minimap) to the top of the game picture instead.
// Only move the plugin's own minimap quads. Its large map, the game and other
// plugins sharing the same foreground draw list must keep their coordinates.
#include <math.h>
#include <string.h>
#define CIMGUI_NO_EXPORT
#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"
#include "config.h"
#include "forge.h"
#include "rt.h"

// The NRO's build ID guards all offsets below. Its free-render callback reads
// eight minimap slots, followed by a separate bank for the large map.
// The draw correction reads only the first bank.
enum { FRAME_COUNTER = 0x1308c, UI_ANCHOR = 0x27a04, PICTURE_ASPECT = 0x27a08,
       MINI = 0x27a20, SLOTS = 8, STRIDE = 0x30 };
typedef struct {
    uint32_t frame;
    float original[2], x, y, w, h, z;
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

int mapassist_begin(const uint8_t *image, size_t size) {
    // Use the same 16:9 tolerance as the HUD transform in exec.c.
    if (!(g_render_aspect > 0 && wide - g_render_aspect > .01f) || !supported(image, size)) return -1;
    return igGetForegroundDrawList_Nil()->VtxBuffer.Size;
}

void mapassist_end(const uint8_t *image, int first) {
    ImVector_ImDrawVert *vertices = &igGetForegroundDrawList_Nil()->VtxBuffer;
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
            float dx = left + m.x * width / 1280 - cx;
            float dy = top + m.y * height * sy / 720 - cy;
            for (int k = 0; k < 4; ++k) {
                v[k].pos.x += dx;
                v[k].pos.y += dy;
            }
            break;
        }
    }
}
