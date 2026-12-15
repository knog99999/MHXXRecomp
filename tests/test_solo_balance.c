// Synthetic quest archives and difficulty rows. Run only in a fresh directory (make test-solo-balance).
#include <assert.h>
#include <math.h>
#include <sys/stat.h>
#include <zlib.h>
#include "cpu.h"
static uint8_t ram[1 << 20];
#undef G2H
#define G2H(a) ((void *)(ram + ((uint32_t)(a) % sizeof ram)))
#include "../runtime/hle/hpscale.c"

#define ROW 0x08000000u
#define ENEMY 0x08060000u
Config g_config;
const char *g_game_dir = ".";
void rt_log(const char *fmt, ...) { (void)fmt; }
void config_live_hp(HpScale *out) { *out = g_config.hp; }
float config_live_hp_village(void) { return g_config.hp.village; }
void fnhook_call_original(Cpu *c, uint32_t addr) { assert(addr == FN_NANDO_ROW); c->r[0] = ROW; }
bool kernel_mapped(uint64_t a, uint32_t size) { return a == ENEMY + EN_SPECIES && size == 2; }
uint64_t plat_now_ns(void) { return 0; }

// One zlib member in an ARC v17 file.
static void archive(const char *path, const char *name, uint32_t type, const uint8_t *data, uint32_t size) {
    uint8_t head[12] = {'A', 'R', 'C', 0, 17, 0, 1}, blob[8192];
    char member[64] = {0};
    snprintf(member, sizeof member, "%s", name);
    uLongf n = sizeof blob;
    assert(compress(blob, &n, data, size) == Z_OK);
    uint32_t fields[] = {type, (uint32_t)n, size | 0x40000000, 92};
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fwrite(head, sizeof head, 1, f) && fwrite(member, sizeof member, 1, f));
    assert(fwrite(fields, sizeof fields, 1, f) && fwrite(blob, n, 1, f));
    assert(!fclose(f));
}

#define ARC "romfs/nativeNX/arc"
static void quest(uint32_t id, int first, int second, int row, int hyper) {
    uint8_t data[249] = {0};
    memcpy(data + 12, &id, 4);
    data[31] = data[34] = data[46] = 1;
    data[32] = data[100] = first;
    data[103] = hyper;
    data[105] = row;
    data[113] = second;
    char path[128], name[64];
    snprintf(path, sizeof path, ARC "/quest/q%07u.arc", id);
    snprintf(name, sizeof name, "quest\\questData\\questData_%07u", id);
    archive(path, name, 0x1bbfd18e, data, sizeof data);
}

static void fixtures(void) {
    assert(!mkdir("romfs", 0700) && !mkdir("romfs/nativeNX", 0700) &&
           !mkdir(ARC, 0700) && !mkdir(ARC "/quest", 0700));
    uint8_t table[16 + 141 * 32] = {'N', 'A', 'N', 0, 0, 0, 0, 0, 141};
    float hp[] = {0, .4f, .6f, .8f, 1.f};
    for (int i = 1; i <= 4; ++i) memcpy(table + 16 + 32 * i, &hp[i], 4);
    archive(ARC "/resident.arc", "enemy\\resident\\em_nando_tbl", 0x630ed7bb, table, sizeof table);
    quest(101, 7, 0, 1, 0);
    quest(102, 7, 0, 2, 0);
    quest(103, 8, 0, 3, 0);
    quest(10101, 7, 0, 4, 0);  // .5 / 1
    quest(10102, 7, 0, 3, 0);  // .5 / .8
    quest(10103, 8, 0, 4, 0);  // .8 / 1
    quest(10104, 7, 8, 2, 0);
    quest(10105, 7, 0, 4, 1);
    quest(10106, 9, 0, 4, 0);
}

static void check(unsigned q, int species, int party, float hp, float stagger) {
    ST32(0x08040000 + 8, q);
    ST32(0x08050000 + A_SEL_JOINED, party);
    ST16(ENEMY + EN_SPECIES, species);
    for (int col = 0; col < 3; ++col) {
        Cpu cpu = {0};
        cpu.r[0] = ENEMY;
        cpu.r[1] = col;
        nando_row(&cpu);
        for (int i = 0; i < 8; ++i) {
            float scale = col == 0 && i == 0 ? hp : col == 2 && i == 3 ? stagger : 1.f;
            assert(fabsf(f32(LD32(cpu.r[0] + 4 * i)) - (i + 1) * scale) < .00001f);
            assert(f32(LD32(ROW + 4 * i)) == i + 1);
        }
    }
}

int main(int argc, char **argv) {
    assert(argc == 2);
    if (!strcmp(argv[1], "custom")) {
        assert(solo_hub_factor(10101, 7, .95f) == .4f);
        assert(solo_hub_factor(10101, 8, .95f) == .5f);
        assert(solo_hub_factor(10102, 7, .95f) == .6f);
        return 0;
    }
    if (!strcmp(argv[1], "invalid")) {
        // A duplicate must invalidate the entire file, not just its final line.
        assert(solo_hub_factor(10101, 7, .95f) == .475f);
        return 0;
    }
    fixtures();
    ST32(G_SENEMY, 0x08010000);
    ST32(0x08010000 + 0x257c, 0x08020000);
    ST32(0x08020000 + 0x64, ROW);
    ST32(0x08020000 + 0x68, 1);
    ST32(G_SQUEST, 0x08030000);
    ST32(0x08030000 + 0xa4, 0x08040000);
    ST32(G_SELECTOR, 0x08050000);
    g_ring = ROW + 0x100;
    for (int i = 0; i < 8; ++i) ST32(ROW + 4 * i, u32f(i + 1));
    g_config.hp = (HpScale){.scale = {1, 1, 1, 1}, .village = 2, .stagger = 1, .solo_village = .95f};
    g_town = 1;
    check(101, 7, 1, 1, 1);
    g_town = 0;
    check(10101, 7, 1, 1, 1);
    g_config.hp.solo = 1;
    check(10101, 7, 1, .475f, .475f);
    check(10104, 7, 1, .534375f, .534375f);
    check(10104, 8, 1, .76f, .76f);
    check(10105, 7, 1, .534375f, .534375f);
    check(10106, 9, 1, .59375f, .59375f);
    check(19999, 7, 1, .6954f, .6954f);
    check(101, 7, 1, .95f, .95f);
    check(10101, 0x1001, 1, 1, 1);
    for (int n = 2; n <= 4; ++n) {
        float curve = 1 + (n - 1) / 3.f;
        check(101, 7, n, curve, curve);
        check(10101, 7, n, 1, 1);
    }
    g_town = 1;
    check(100001, 7, 4, .95f, .95f);  // stale Hub player count in a Village
    g_town = -1;
    check(101, 7, 2, 1, 1);          // unknown posting area, never assume solo
    check(101, 7, 1, .95f, .95f);
    g_town = 7;
    g_config.hp.solo_village = .8f;
    g_config.hp.stagger = 0;
    g_config.hp.scale[0] = 1.5f;
    check(101, 7, 1, .8f, 1);
    check(10101, 7, 1, .6f, 1);
    g_config.hp.quests = 1;
    g_config.hp.quest[0].quest = 10101;
    g_config.hp.quest[0].scale[0] = .7f;
    check(10101, 7, 1, .7f, 1);
    g_have_host = true;
    g_host.scale[0] = g_host.scale[1] = 1.2f;
    g_host.stagger = 1;
    check(10101, 7, 1, 1.2f, 1.2f);
    check(10101, 7, 2, 1.2f, 1.2f);
    return 0;
}
