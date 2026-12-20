// Exercise Forge dispatch and real Dear ImGui vertices without loading a game or plugin.
#include <assert.h>
#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"
#include "hle.h"
#undef HLE_FUNC
#define HLE_FUNC(sym, fn) static void fn(Cpu *c)
static unsigned char ram[0x30000];
#undef G2H
#define G2H(a) ((void *)(ram + (uint32_t)(a)))
#include "../runtime/forge.c"

uint32_t g_render_size[2] = {1640, 1024}, g_fsr_output[2];
float g_render_aspect = 1.6f;
void rt_log(const char *fmt, ...) {}

static ImVec2_c pos;
static void image(ImVec2_c p, float r) {
    ImDrawList_AddImage(igGetForegroundDrawList_Nil(), (ImTextureRef_c){._TexID = 9},
        (ImVec2_c){p.x - r, p.y - r}, (ImVec2_c){p.x + r, p.y + r}, (ImVec2_c){0, 0}, (ImVec2_c){1, 1}, 0xffffffff);
}

// The other plugins draw at the very same location before and after MapAssist.
void guest_call(Cpu *c, uint32_t fn) {
    image(pos, 30);
    if (fn == 2) {
        image(pos, 26);
        image((ImVec2_c){1180, 820}, 24);  // large map
    }
}

static void check_image(int index, ImVec2_c p, float r) {
    const ImDrawVert *v = igGetForegroundDrawList_Nil()->VtxBuffer.Data + 4 * index;
    for (int j = 0; j < 4; ++j) {
        assert(fabsf(v[j].pos.x - (p.x + (j == 1 || j == 2 ? r : -r))) < .02f);
        assert(fabsf(v[j].pos.y - (p.y + (j >= 2 ? r : -r))) < .02f);
    }
}

static void frame(int which, float x, float y) {
    Cpu cpu = {0};
    igNewFrame();
    forge_plugins_imgui(&cpu, which, 0, 0, 0);
    assert(igGetForegroundDrawList_Nil()->VtxBuffer.Size == 20);
    check_image(0, pos, 30);
    check_image(1, (ImVec2_c){x, y}, 30);  // outline
    check_image(2, (ImVec2_c){x, y}, 26);  // icon
    check_image(3, (ImVec2_c){1180, 820}, 24);
    check_image(4, pos, 30);
    igEndFrame();
}

// Two live monsters can have the same species and vtable. The plugin must
// compare that vtable against MHXX's real image even on 16:9 displays.
static void test_monster_checks(void) {
    static const uint32_t sites[][3] = {
        {0x2d50, 0xe5933000, 0xe0463003}, {0x32e8, 0xe5933000, 0xe2831401},
        {0x3ce8, 0xe5933000, 0xe2832401}, {0x4420, 0xe5933000, 0xe2832401},
        {0x45b8, 0xe5933000, 0xe2832401}, {0xd7d0, 0xe5922000, 0xe0433002},
    };
    for (unsigned i = 0; i < 6; i++) memcpy(ram + sites[i][0], sites[i] + 1, 8);
    assert(!mapassist_fix_pointers(ram, 0x1000));
    ram[0x40] ^= 1;
    assert(!mapassist_fix_pointers(ram, sizeof ram));
    ram[0x40] ^= 1;
    ram[0xd7d4] ^= 1;
    assert(!mapassist_fix_pointers(ram, sizeof ram));
    ram[0xd7d4] ^= 1;
    for (unsigned i = 0; i < 6; i++) assert(!memcmp(ram + sites[i][0], sites[i] + 1, 8));
    assert(mapassist_fix_pointers(ram, sizeof ram));
    assert(!mapassist_fix_pointers(ram, sizeof ram));
    for (unsigned i = 0; i < 6; i++) {
        uint32_t pair[2];
        memcpy(pair, ram + sites[i][0], 8);
        assert(pair[0] == (i == 5 ? 0xe3a02602u : 0xe3a03602u));
        assert(pair[1] == sites[i][2]);
    }
}

int main(void) {
    igCreateContext(NULL);
    ImGuiIO *io = igGetIO_Nil();
    io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io->IniFilename = NULL;

    Module module = {.size = sizeof ram};
    nplugins = 3;
    for (int i = 0; i < nplugins; ++i) {
        Plugin *p = &plugins[i];
        p->m = &module;
        p->active = true;
        strcpy(p->name, i == 1 ? "mapassist.nro" : "other.nro");
        p->on_imgui[FORGE_IMGUI_FREE_RENDER] = p->on_imgui[FORGE_IMGUI_RENDER] = i + 1;
    }
    // Synthetic MapAssist 1.0 module. Only the last minimap slot is in use.
    const uint8_t id[] = {0x30, 0x03, 0x7d, 0x2e, 0x81, 0x3d, 0x25, 0x6c, 0x4c, 0xe3,
                          0x72, 0xa4, 0x73, 0x72, 0xb1, 0x33, 0xa3, 0x94, 0x96, 0x5d};
    memcpy(ram + 0x40, id, sizeof id);
    test_monster_checks();
    const float marker[] = {1152, 205, 28, 28, 105};
    memcpy(ram + 0x27b70 + 12, marker, sizeof marker);
    ram[0x27b70] = 1;
    ram[0x1308c] = 1;

    // The iPad's 1640x1024 picture starts at y=83.22. The centred 16:9 HUD starts at y=156.25.
    io->DisplaySize = (ImVec2_c){2360, 1640};
    pos = (ImVec2_c){2124, 534.21875f};
    frame(FORGE_IMGUI_FREE_RENDER, 2124, 460.82f);
    frame(FORGE_IMGUI_RENDER, pos.x, pos.y);
    ram[0x40] ^= 1;  // unknown build
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    ram[0x40] ^= 1;
    module.size = 0x1000;
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    module.size = sizeof ram;
    ram[0x27b70] = 0;
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    ram[0x27b70] = 1;
    ram[0x1308c] = 4;  // the plugin still draws three-frame-old markers
    frame(FORGE_IMGUI_FREE_RENDER, 2124, 460.82f);
    ram[0x1308c] = 5;  // an unrelated image at an expired marker's position
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    ram[0x1308c] = 1;

    // Same game on a 16:10 display, with an upscaler.
    io->DisplaySize = (ImVec2_c){1920, 1200};
    g_fsr_output[0] = 1920;
    g_fsr_output[1] = 1200;
    pos = (ImVec2_c){1728, 367.5f};
    frame(FORGE_IMGUI_FREE_RENDER, 1728, 307.5f);
    g_fsr_output[0] = g_fsr_output[1] = 0;

    // 16:10 game on a wider monitor, including the plugin's Edges option.
    io->DisplaySize = (ImVec2_c){2520, 1080};
    pos = (ImVec2_c){2028, 307.5f};
    frame(FORGE_IMGUI_FREE_RENDER, 1951.875f, 276.75f);
    ram[0x27a04] = 1;
    pos.x = 2328;
    frame(FORGE_IMGUI_FREE_RENDER, 1951.875f, 276.75f);
    ram[0x27a04] = 0;
    ram[0x27a08] = 160;  // explicit picture aspect
    pos = (ImVec2_c){1951.2f, 330.75f};
    frame(FORGE_IMGUI_FREE_RENDER, 1951.875f, 276.75f);
    ram[0x27a08] = 0;

    // The renderer leaves ratios within 0.01 of 16:9 alone.
    g_render_aspect = 1.77f;
    pos = (ImVec2_c){2028, 307.5f};
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    g_render_aspect = 16.f / 9;
    io->DisplaySize = (ImVec2_c){1920, 1080};
    pos = (ImVec2_c){1728, 307.5f};
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    g_render_aspect = 21.f / 9;
    io->DisplaySize = (ImVec2_c){2520, 1080};
    pos.x = 2028;
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    igDestroyContext(NULL);
    puts("test-mapassist: OK");
}
