// Exercise the same MHXX hooks and frame steps as the game, without any game data.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "game/addr.h"
#include "hle/hunt_controls.h"
#include "hle/input.h"
#include "hle/mousecam.h"
#include "mods.h"
#include "pause.h"

float emturn_per_update(uint32_t, float, float);
float plcarry_push(uint32_t);
float ballista_aim_add(uint32_t, float, float);
void emjump_launch(Cpu *);

uint8_t *guest_bytes;
volatile int g_rt_unwind;
enum { SYS = 0x1000, PL = 0x08010000, STATUS = 0x20000, CAMERA = 0x08030000, BAR = 0x9000 };
static struct { uint32_t addr; HostFn fn; } hooks[20];
static int count, passes, clears, frame, chord, sprint, smooth, trim_rumble, notices;
static bool offline = true, saving, menu;
static uint64_t now = 1000000000ull;
uint64_t plat_now_ns(void) { return now; }
void plat_sleep_until_ns(uint64_t until) { now = until; }
void rt_log(const char *fmt, ...) {}
int config_live_sprint_sheathe(void) { return sprint; }
int config_live_chord_rxa(void) { return chord; }
int config_live_stick_smoothing(void) { return smooth; }
int config_live_stop_stale_rumble(void) { return trim_rumble; }
float config_live_mouse_sensitivity(void) { return 1; }
int config_live_fix_walk_cycle(void) { return 1; }
int config_language(void) { return 0; }
bool fs_writing(void) { return saving; }
bool ldn_offline(void) { return offline; }
bool overlay_menu_open(void) { return menu; }
void overlay_frame(void *cpu) {}
void overlay_notice(const char *title, const char *text) { notices++; }

bool fnhook_set_outer(uint32_t addr, HostFn fn) {
    assert(addr && count < 20);
    for (int i = 0; i < count; i++) assert(addr != hooks[i].addr);
    hooks[count].addr = addr;
    hooks[count++].fn = fn;
    return true;
}
static void invoke(uint32_t addr, uint32_t obj, uint32_t lr) {
    Cpu c = {0};
    c.r[0] = obj;
    c.r[14] = lr;
    for (int i = 0; i < count; i++) if (hooks[i].addr == addr) { hooks[i].fn(&c); return; }
    assert(0 && "hook missing");
}
void guest_call(Cpu *c, uint32_t addr) {
    if (addr == A_PUSHSTEP_FN_PUSH_CLEAR) clears++;
    else if (addr == A_HUNT_QUEST_STATE || addr == BAR) c->r[0] = 0;
    else assert(0 && "unexpected guest call");
}
// Minimal model of the unmodified game's updates used by each outer hook.
void fnhook_call_next(Cpu *c, uint32_t addr) {
    uint32_t p = c->r[0];
    float dt = LDF(p + 0x1c);
    if (addr == A_PUSHSTEP_FN_PUSH_PASS) passes++;
    if (addr == A_MOUSECAM_FN_CAMERA_STICK) ST32(p + 0x9ec, LD32(p + 0x9ec) + 30);
    if (addr == A_EMJUMP_FN_MOVE) STF(STATUS + 0x44, LDF(STATUS + 0x44) + 5 * dt + .5f * LDF(STATUS + 0x24) * dt * dt);
    if (addr == A_EMJUMP_FN_GROUND) { STF(STATUS + 0x44, 0); c->r[0] = 1; }
    if (addr != A_SHELLSTEP_FN_W04_UPDATE && addr != A_SHELLSTEP_FN_W10_UPDATE) return;
    STF(p + 0x137c, LDF(p + 0x1378));
    if (addr == A_SHELLSTEP_FN_W04_UPDATE && !frame) { ST16(p + 0x15d8, 1); return; }
    float velocity = 1;
    if (addr == A_SHELLSTEP_FN_W10_UPDATE) {
        float timer = (frame ? LDF(p + 0x15ec) : 4) - dt;
        STF(p + 0x15ec, timer);
        if (timer <= 0) { STF(p + 0x1010, .7f); STF(p + 0x1404, 1); }
        velocity = LDF(p + 0x1010);
    }
    STF(p + 0x40, LDF(p + 0x40) + dt * velocity);
    STF(p + 0x1378, LDF(p + 0x1378) + dt);
}

static void timing(int fps) {
    float dt = 60.f / fps;
    STF(SYS + 0x68, dt);
    STF(PL + 0x1c, dt);
    ST32(PL + 0x1428, STATUS);
    passes = clears = 0;
    float carry = 0, aim = 0;
    int turn = 0;
    STF(STATUS + 0x44, 0);
    STF(STATUS + 0x24, 5);
    for (int i = 0; i < fps; i++) {
        invoke(A_PUSHSTEP_FN_PUSH_PASS, SYS, 0);
        carry += plcarry_push(PL);
        turn += (int)emturn_per_update(PL, -19, 1);
        aim = truncf(ballista_aim_add(PL, aim, 1));
        invoke(A_EMJUMP_FN_MOVE, PL, A_EMJUMP_LR_LIFT_MOVE);
        assert(LDF(STATUS + 0x24) == 5);
    }
    assert(passes == 30 && clears == fps - 30);
    assert(carry == 75 && turn == -570 && aim == 30 && LDF(STATUS + 0x44) == 600);
    Cpu c = {0};
    c.r[0] = STATUS;
    c.r[4] = PL;
    c.v.f[0] = 100;
    STF(STATUS + 0x24, -6);
    emjump_launch(&c);
    assert(LDF(STATUS + 0x14) * dt - 3 * dt * dt == 188);
    STF(STATUS + 0x14, 144 - 6 * dt);
    STF(STATUS + 0x44, -500);
    invoke(A_EMJUMP_FN_GROUND, PL, A_EMJUMP_LR_HOP_MOVE);
    assert(LDF(STATUS + 0x44) == -(2 - dt) * (138 - 3 * dt));
    invoke(A_EMJUMP_FN_GROUND, PL, 0);
    assert(LDF(STATUS + 0x44) == 0);

    for (int bow = 0; bow < 2; bow++) {
        uint32_t p = 0x40000 + fps * 0x1000 + bow * 0x2000;
        STF(p + 0x1c, dt);
        STF(p + 0x1010, 1);
        STF(p + 0x1378, 12);
        for (frame = 0; frame < (bow ? 4 : 6) / dt; frame++)
            invoke(bow ? A_SHELLSTEP_FN_W10_UPDATE : A_SHELLSTEP_FN_W04_UPDATE, p, 0);
        assert(fabsf(LDF(p + 0x40) - (bow ? 3.4f : 4)) < .001f);
        assert(fabsf(LDF(p + 0x1378) - 16) < .001f);
    }
}

static void attack(void) {
    STF(SYS + 0x68, 1);
    for (int moving = 0; moving <= 1; moving++) {
        uint32_t at = 0x5000 + 0x100 * moving;
        ST8(at + 5, 1);
        ST8(at + 0x6d, 1);
        ST32(at + 0xc, PL);
        STF(PL + 0x4fc, moving ? 84.6f : 1);
        STF(at + 0x60, 10);
        for (int i = 0; i < 2; i++) {
            invoke(A_ATKSTEP_FN_UPDATE, at, 0);
            assert(LDF(at + 0x5c) == (moving ? 0 : 1.5f));
            assert(LDF(at + 0x60) == (moving ? 9 : 8.5f));
        }
    }
}

static void read_player(void) { invoke(A_HUNT_INPUT, PL, A_HUNT_INPUT_LR); }
// A mod's motion can have the same LMT layout and length. Its key data must be left alone.
static void custom_walk(void) {
    enum { LIST = 0x70000, DATA = 0x71000, MOTION = 0x72000, TRACK = 0x73000, KEYS = 0x74000 };
    ST32(LIST + 0x64, DATA);
    ST32(DATA, 0x00544d4c);
    ST16(DATA + 4, 67);
    ST16(DATA + 6, 3);
    ST32(DATA + 16, MOTION);
    ST32(MOTION, TRACK);
    ST32(MOTION + 4, 1);
    ST8(TRACK, 4);
    ST8(TRACK + 1, 1);
    ST8(TRACK + 3, 255);
    ST32(TRACK + 8, 240);
    ST32(TRACK + 12, KEYS);
    ST32(TRACK + 32, KEYS + 240);
    uint8_t keys[240];
    for (int i = 0; i < 240; i++) keys[i] = i;
    memcpy(G2H(KEYS), keys, sizeof keys);
    invoke(A_WALKCYCLE_FN_LMT_LOAD, LIST, 0);
    assert(!memcmp(G2H(KEYS), keys, sizeof keys));
}

static void controls(void) {
    enum { GC = 0x08004000, VT = 0x8000, OPT = 0x08050000, L3 = 1 << BTN_LSTICK, R3 = 1 << BTN_RSTICK };
    ST32(A_G_GAMECONTROL, GC);
    ST32(A_G_SQUEST, 0x08007000);
    ST32(A_HUNT_OPTIONS, OPT);
    ST8(GC + 0x4c, 0xff);
    ST32(PL, VT);
    ST8(PL + 0x13cc, 1);
    ST32(VT + 0x25c, BAR);
    read_player();
    assert(hunt_controls_pad(L3 | R3, false, false) == (L3 | R3));
    hunt_controls_pad(0, false, false);
    sprint = chord = 1;
    ST8(PL + 0x114c, 1);
    read_player();
    assert(!hunt_controls_pad(L3, false, false));
    read_player();
    assert(LD32(PL + 0x1414) == 0x6000 && (LD32(PL + 0x2500) & 0x20000));
    ST8(PL + 0x114c, 0);
    read_player();
    assert(hunt_controls_pad(L3, false, false) == 1 << BTN_R);
    ST8(OPT + 0x446e, 1);
    read_player();
    assert(hunt_controls_pad(L3, false, false) == 1 << BTN_ZR);
    assert(!hunt_controls_pad(R3, false, false));
    read_player();
    assert(LD32(PL + 0x1444) == 0x400);
    ST32(PL + 0x1444, 0);
    hunt_controls_pad(R3, false, false);
    read_player();
    assert(!LD32(PL + 0x1444)); // holding a shortcut doesn't repeat
    hunt_controls_pad(0, false, false);
    hunt_controls_pad(R3, false, false);
    invoke(A_HUNT_CLEAR, PL, A_HUNT_WIPE_LR);
    read_player();
    assert(!LD32(PL + 0x1444));
    read_player();
    hunt_controls_ending();
    assert(hunt_controls_pad(R3, false, false) == R3);
    now += 200000000;
    assert(hunt_controls_pad(L3, false, false) == L3); // stale player context
    chord = 2;
    read_player();
    hunt_controls_pad(0, true, true);
    read_player();
    assert(!LD32(PL + 0x1444));
    hunt_controls_pad(0, false, false);
    hunt_controls_pad(0, true, false);
    read_player();
    assert(LD32(PL + 0x1444) == 0x400);
    ST32(VT + 0x22c, A_HUNT_PROWLER_MAPPER);
    read_player();
    assert(hunt_controls_pad(L3, false, false) == L3);
}

static void controller(void) {
    int x = 2999, y = 3020;
    hunt_deadzone(&x, &y, 39);
    assert(!x && y == 3020);
    hunt_deadzone(&x, &y, 20);
    assert(!x && !y);
    x = y = 7000;
    hunt_deadzone(&x, &y, 20);
    assert(x == y && x > 7000);
    smooth = 1;
    invoke(A_MOUSECAM_FN_CAMERA_STICK, CAMERA, 0);
    assert(!LD32(CAMERA + 0x9e4));
    smooth = 0;
    invoke(A_MOUSECAM_FN_CAMERA_STICK, CAMERA, 0);
    assert(LD32(CAMERA + 0x9e4) == 30);
    invoke(A_MOUSECAM_FN_AIM_CAMERA, CAMERA, 0);
    invoke(A_MOUSECAM_FN_CAMERA_STICK, CAMERA, 0);
    assert(LD32(CAMERA + 0x9e4) == 30);
    trim_rumble = 1;
    now = (UINT32_MAX - 100ull) * 1000000ull;
    input_set_rumble(1, 2);
    now += 249000000;
    assert(input_rumble() == 0x10002);
    now += 1000000;
    assert(!input_rumble());
    trim_rumble = 0;
    input_set_rumble(3, 4);
    now += 300000000;
    assert(input_rumble() == 0x30004);
}

static int redraws;
static void redraw(void *arg) {
    assert(pause_held() && pause_clock_ns() == *(uint64_t *)arg);
    if (++redraws == 3) pause_resume();
}
static void pause_tests(void) {
    offline = false;
    pause_toggle();
    offline = saving = true;
    pause_toggle();
    assert(!pause_wanted() && notices == 2);
    saving = false;
    pause_toggle();
    saving = true; // a save started between the request and the next presentation
    pause_frame(NULL, NULL, NULL);
    assert(!pause_wanted());
    saving = false;
    for (int i = 0; i < 2; i++) {
        uint64_t start = now, guest = pause_clock_ns();
        menu = i;
        redraws = 0;
        pause_toggle();
        pause_frame(NULL, redraw, &guest);
        assert(!pause_wanted() && redraws == 3 && pause_clock_ns() == guest);
        assert(now - start == 3 * (1000000000ull / (menu ? 60 : 15)));
        now += 100;
        assert(pause_clock_ns() == guest + 100);
    }
}

int main(void) {
    guest_bytes = calloc(1, 0x4000000);
    assert(guest_bytes);
    ST32(A_G_SYSTEM, SYS);
    atkstep_init(); emjump_init(); shellstep_init(); pushstep_init();
    hunt_controls_init(); mousecam_init(); walkcycle_init();
    timing(30); timing(60); timing(120);
    attack(); custom_walk(); controls(); controller(); pause_tests();
    free(guest_bytes);
    puts("test-gameplay: ok");
}
