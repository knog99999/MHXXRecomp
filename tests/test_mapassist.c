// Exercise Forge dispatch and real Dear ImGui vertices without loading a game or plugin.
#include <assert.h>
#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#include "cimgui.h"
#include "gameplay_ram.h"
#include "../runtime/forge.c"

enum { MODULE_SIZE = 0x30000 };
static uint8_t *ram;

uint32_t g_render_size[2] = {1640, 1024}, g_fsr_output[2];
float g_render_aspect = 1.6f;
void rt_log(const char *fmt, ...) {}

uint8_t *guest_bytes;
bool kernel_mapped(uint64_t addr, uint32_t size) {
    return addr >= HEAP_BASE && addr + size <= HEAP_BASE + 0x20000;
}
static uint64_t time_ns;
uint64_t pause_clock_ns(void) { return time_ns; }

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
    assert(!mapassist_fix_pointers(ram, MODULE_SIZE));
    ram[0x40] ^= 1;
    ram[0xd7d4] ^= 1;
    assert(!mapassist_fix_pointers(ram, MODULE_SIZE));
    ram[0xd7d4] ^= 1;
    for (unsigned i = 0; i < 6; i++) assert(!memcmp(ram + sites[i][0], sites[i] + 1, 8));
    assert(mapassist_fix_pointers(ram, MODULE_SIZE));
    assert(!mapassist_fix_pointers(ram, MODULE_SIZE));
    for (unsigned i = 0; i < 6; i++) {
        uint32_t pair[2];
        memcpy(pair, ram + sites[i][0], 8);
        assert(pair[0] == (i == 5 ? 0xe3a02602u : 0xe3a03602u));
        assert(pair[1] == sites[i][2]);
    }
}

// Match a revealed marker in slot 7 to the *second* live enemy. Its twin
// shares the vtable and never enters combat. Exercise actual ImGui geometry.
typedef struct { float drop_y, skull_y; ImU32 iris; } Sample;
static Sample badges(bool yellow, bool red, bool blue, bool skull) {
    igNewFrame();
    int first = mapassist_begin(ram, MODULE_SIZE);
    assert(first == 0);
    image(pos, 25);
    image(pos, 21);
    mapassist_end(ram, first);
    const ImVector_ImDrawVert *v = &igGetForegroundDrawList_Nil()->VtxBuffer;
    Sample sample = {0};
    int outlines = 0;
    bool fight = false, rage = false, tired = false, ready = false;
    for (int i = 8; i < v->Size; ++i) {
        ImDrawVert p = v->Data[i];
        assert(p.pos.x > pos.x && p.pos.x < pos.x + 36);
        fight |= p.col == 0xff32ceffu;
        rage |= p.col == 0xff92b3ffu;
        tired |= p.col == 0xffffca4eu;
        ready |= p.col == 0xffdef9ffu;
        if (p.col == 0xff1a1313u) ++outlines;
        if (p.col == 0xffffca4eu) sample.drop_y = p.pos.y;
        if (p.col == 0xffdef9ffu) sample.skull_y = p.pos.y;
        if (p.col == 0xff4050ffu || p.col == 0xff2734c3u) sample.iris = p.col;
    }
    assert(fight == yellow && rage == red && tired == blue && ready == skull);
    assert((outlines > 0) == (yellow || red || blue || skull));
    igEndFrame();
    return sample;
}

static void test_status(void) {
    enum { quest = HEAP_BASE + 0x1000, data = quest + 0x100, enemies = data + 0x100,
           twin = HEAP_BASE + 0x2000, enemy = twin + 0x8000, state = enemy + 0x8000,
           cfg = state + 0x6000, table = cfg + 0x100 };
    ST32(A_G_SQUEST, quest);
    ST32(quest + 0x50, 2);
    ST32(quest + 0xa4, data);
    ST32(data + 8, 423);
    ST32(A_G_SENEMY, enemies);
    ST32(enemies + 0x1c, twin);
    ST32(enemies + 0x20, enemy);
    ST32(twin, MAIN_BASE);
    ST32(enemy, MAIN_BASE);
    ST32(enemy + 0x1428, state);
    ST32(enemy + 0x75ec, cfg);
    ST32(cfg + 0xb4, table);
    ST8(table + 3, 25);
    ST8(table + 5, 23);
    ST8(table + 9, 18);
    ST16(state + 0x5d6c, 150);
    ST32(state + 0x374, 1453);
    ST32(state + 0x370, 364);
    ST8(state + 0x2c0, 1);
    uint32_t visibility = 0x27b70 + 0x24, link = 0x142e8 + 7 * 4;
    memcpy(ram + link, &(uint32_t){enemy}, 4);
    ram[visibility] = 1;
    badges(false, false, false, false);
    ram[visibility] = 2;
    badges(true, false, false, false);
    ST32(state + 0x370, 363);
    ST8(state + 0x505, 2);
    Sample a = badges(false, false, true, true);
    time_ns = 500000000;
    Sample b = badges(false, false, true, true);
    assert(b.drop_y > a.drop_y && b.skull_y > a.skull_y);
    assert(b.drop_y == badges(false, false, true, true).drop_y); // paused
    ST8(state + 0x518, 1);
    time_ns = 250000000;
    a = badges(false, true, false, true);
    time_ns = 750000000;
    b = badges(false, true, false, true);
    assert(a.iris != b.iris && a.iris && b.iris);
    // Overlap began at 250 ms. The skull stays independent on both sides
    // of each switch, and a paused clock holds the current badge.
    time_ns = 1249999999;
    badges(false, true, false, true);
    time_ns = 1250000000;
    a = badges(false, false, true, true);
    assert(a.drop_y == badges(false, false, true, true).drop_y);
    time_ns = 2249999999;
    badges(false, false, true, true);
    time_ns = 2250000000;
    badges(false, true, false, true);
    time_ns = 3250000000;
    badges(false, false, true, true);
    ST8(state + 0x505, 0);
    badges(false, true, false, true);
    ST8(state + 0x505, 2);
    badges(false, true, false, true); // fresh overlap starts with rage
    ST16(state + 0x5d6c, 0);
    badges(false, true, false, false);
    ST16(state + 0x5d6c, 150);
    ST8(data + 15, 3);
    badges(false, true, false, false);
    ST32(state + 0x370, 300);
    badges(false, true, false, true);
    ST8(data + 15, 5);
    badges(false, true, false, false);
    ST8(table + 9, 0xff);
    ST16(state + 0x5d6c, 0);
    ST32(state + 0x370, 146);
    badges(false, true, false, false);
    ST32(state + 0x370, 145);
    badges(false, true, false, true);
    ST32(cfg + 0xb4, 0xfffffffcu); // bad data must not activate the fallback
    badges(false, true, false, false);
    ST32(state + 0x370, 0);
    badges(false, false, false, false);
    ST32(state + 0x370, 1);
    ST32(enemies + 0x20, 0);
    badges(false, false, false, false);
    ST32(enemies + 0x20, enemy);
    // Quest phase is one byte. Neighbouring flags can change while a
    // monster is weak; neither its marker nor its combat state should vanish.
    ST32(cfg + 0xb4, table);
    ST8(data + 15, 3);
    ST8(table + 5, 30);
    ST16(state + 0x5d6c, 150);
    ST32(state + 0x374, 1843);
    ST32(state + 0x370, 553);
    ST32(quest + 0x50, 0x10002);
    badges(false, true, false, false);
    ST32(state + 0x370, 552);
    badges(false, true, false, true);
    ST8(state + 0x518, 0);
    ST32(quest + 0x50, 0x20402);
    badges(false, false, true, true);
    ST32(quest + 0x50, 0x403);
    badges(false, false, false, false);
    ram[visibility] = 0;
}

static unsigned sheet_reads;
uint8_t *gametex_member(const char *arc, const char *name, uint32_t *size) {
    assert(!strcmp(arc, "nativeNX/arc/resident.arc"));
    bool base = strstr(name, "micon00") != NULL;
    assert(base || strstr(name, "micon01"));
    const uint32_t header[] = {0x00584554, 0x200080a0, base ? 0x20008001 : 0x10008001,
                               0x11701, base ? 0x80000 : 0x40000, 0};
    *size = sizeof header + header[4];
    uint8_t *t = malloc(*size);
    assert(t);
    memcpy(t, header, sizeof header);
    memset(t + sizeof header, base ? 0x77 : 0x5a, header[4]);
    ++sheet_reads;
    return t;
}

uint32_t hle_alloc(uint32_t size) {
    assert(size == 0x80400);
    static unsigned allocated;
    assert(allocated < 2);
    return HLE_HEAP + allocated++ * size;
}

static void test_second_sheet(void) {
    igNewFrame();
    ST32(0x279a0, 1);
    ST32(0x279a4, 6); // Khezu: no additional sheet required
    ST32(0x27d38, 0x11110000);
    mapassist_begin(ram, MODULE_SIZE);
    assert(!sheet_reads);
    ST32(0x279a4, 124); // Giadrome in Village quest 705
    mapassist_begin(ram, 0x27d34);
    assert(!sheet_reads);
    mapassist_begin(ram, MODULE_SIZE);
    uint32_t view = LD32(0x27d34);
    assert(view == HLE_HEAP && sheet_reads == 1);
    uint32_t desc = LD32(LD32(view + 0x28) + 0xd0);
    assert(LD32(desc + 0x30) == 0x44 && LD32(desc + 0x1d0) == 0x80000);
    assert(LD32(desc + 0x1e8) == 512 && LD32(desc + 0x1ec) == 1024);
    uint32_t pixels = LD32(desc + 0x1c4);
    for (uint32_t i = 0; i < 0x40000; ++i) {
        assert(LD8(pixels + i) == 0x5a);
        assert(!LD8(pixels + 0x40000 + i));
    }
    ST32(0x27d34, 0x22220000); // HUD has populated the original short texture
    mapassist_begin(ram, MODULE_SIZE);
    assert(LD32(0x27d34) == view && LD32(0x27d38) == 0x11110000 && sheet_reads == 1);
    // Quest 717: the HUD binds Barroth's second sheet before it ever
    // supplies the first. MapAssist requires both to replace the marker.
    ST32(0x279a4, 126);
    ST32(0x27d38, 0);
    mapassist_begin(ram, 0x27d38);
    assert(!LD32(0x27d38) && sheet_reads == 1);
    mapassist_begin(ram, MODULE_SIZE);
    assert(!LD32(0x27d38) && sheet_reads == 1); // let the HUD find its target
    ST32(0x27d2c, 0x44440000);
    mapassist_begin(ram, MODULE_SIZE);
    uint32_t base = LD32(0x27d38);
    assert(base && base != view && LD32(0x27d34) == view && sheet_reads == 2);
    desc = LD32(LD32(base + 0x28) + 0xd0);
    pixels = LD32(desc + 0x1c4);
    assert(LD32(desc + 0x1ec) == 1024 && LD8(pixels + 0x7ffff) == 0x77);
    ST32(0x27d38, 0);
    mapassist_begin(ram, MODULE_SIZE);
    assert(LD32(0x27d38) == base && sheet_reads == 2);
    ST32(0x27d38, 0x33330000);
    mapassist_begin(ram, MODULE_SIZE);
    assert(LD32(0x27d38) == 0x33330000 && sheet_reads == 2);
    igEndFrame();
}

int main(void) {
    ram = guest_bytes = calloc(1, 0x4000000);
    assert(guest_bytes);
    igCreateContext(NULL);
    ImGuiIO *io = igGetIO_Nil();
    io->BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io->IniFilename = NULL;

    Module module = {.size = MODULE_SIZE};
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
    module.size = MODULE_SIZE;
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
    test_status();
    g_render_aspect = 21.f / 9;
    io->DisplaySize = (ImVec2_c){2520, 1080};
    pos.x = 2028;
    frame(FORGE_IMGUI_FREE_RENDER, pos.x, pos.y);
    test_second_sheet();
    igDestroyContext(NULL);
    free(guest_bytes);
    puts("test-mapassist: OK");
}
