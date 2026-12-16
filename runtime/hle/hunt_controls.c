// MHXX 1.5.1 subset of MHGURecomp's input_view.c (SprintSheathes, ChordRXA).
// Keep the game's own button translators. A dedicated L3 sprint never takes over weapon R.
// No simulated Y press: if sheathing finishes while a button is held, it cannot use an item.
#include <math.h>
#include <stdatomic.h>
#include "../config.h"
#include "../game/addr.h"
#include "../hle.h"
#include "hunt_controls.h"
#include "input.h"

void hunt_deadzone(int *x, int *y, int percent) {
    if (percent == 39) { // default: retain the existing axis filter and the game's own radial threshold
        if (abs(*x) < 3000) *x = 0;
        if (abs(*y) < 3000) *y = 0;
        return;
    }
    float fx = *x / 32767.f, fy = *y / 32767.f, d = percent / 100.f;
    float m = sqrtf(fx * fx + fy * fy);
    if (m <= d || m <= 0.f) { *x = *y = 0; return; }
    // The game's camera starts at ~39%. Map the usable range onto that threshold to full tilt.
    float tilt = .395f + .605f * (fminf(m, 1.f) - d) / (1.f - d);
    *x = (int)lrintf(fx / m * tilt * 32767.f);
    *y = (int)lrintf(fy / m * tilt * 32767.f);
}

enum { DRAWN = 1, DASH_ZR = 2, DASH = 1, RXA = 2 };
#define PAD_BIT(b) (1ull << (b))
#define MAX_AGE 150000000ull
// The game thread publishes the context, the input thread sends edges back once per press.
// Timestamps prevent stale requests after a load, a lost controller or a trip through a menu.
static _Atomic uint64_t context, ending_until, presses;
static atomic_bool sprint_held;

void hunt_controls_ending(void) {
    atomic_store(&ending_until, plat_now_ns() + MAX_AGE);
}

uint64_t hunt_controls_pad(uint64_t b, bool f5, bool blocked) {
    static unsigned last;
    static bool sprint;
    int chord = config_live_chord_rxa();
    bool l3 = (b & PAD_BIT(BTN_LSTICK)) != 0;
    bool combo = chord == 1 ? (b & PAD_BIT(BTN_RSTICK)) != 0 : chord == 2 && f5;
    unsigned held = (l3 ? DASH : 0) | (combo ? RXA : 0), edge = held & ~last;
    last = held;
    uint64_t ctx = atomic_load(&context), now = plat_now_ns();
    bool usable = ctx && !blocked && now - (ctx & ~3ull) < MAX_AGE && now >= atomic_load(&ending_until);
    if (!usable) {
        sprint = false;
        atomic_store(&sprint_held, false);
        atomic_store(&presses, 0);
        return b;
    }
    uint64_t role = PAD_BIT(ctx & DASH_ZR ? BTN_ZR : BTN_R);
    if (!config_live_sprint_sheathe() || !l3 || (b & role)) sprint = false;
    else {
        b &= ~PAD_BIT(BTN_LSTICK);
        if (edge & DASH) sprint = true;
        if (sprint && !(ctx & DRAWN)) b |= role;
    }
    if (chord == 1) b &= ~PAD_BIT(BTN_RSTICK);
    atomic_store(&sprint_held, sprint);
    if (edge & RXA) atomic_store(&presses, (now & ~3ull) | RXA);
    else if (sprint && (edge & DASH) && (ctx & DRAWN)) atomic_store(&presses, (now & ~3ull) | DASH);
    return b;
}

static bool sane(uint32_t p) { return p >= 0x08000000u && p < 0xf0000000u && !(p & 3); }
static uint32_t call(Cpu *c, uint32_t fn, uint32_t a, uint32_t b, uint32_t d) {
    Cpu copy = *c;
    copy.r[0] = a, copy.r[1] = b, copy.r[2] = d, copy.r[3] = 0;
    guest_call(&copy, fn);
    return copy.r[0];
}

// This call site clears the player's inputs during menus and other disabled-input periods.
static _Thread_local uint32_t wiped;
static void clear_request(Cpu *c) {
    if (c->r[14] == A_HUNT_WIPE_LR && sane(c->r[0]) && (LD8(c->r[0] + 0x13cc) & 1)) wiped = c->r[0];
    fnhook_call_next(c, A_HUNT_CLEAR);
}

static void key(uint32_t pl, unsigned k) {
    uint32_t p = pl + 0x1414 + 4 * (k / 32);
    ST32(p, LD32(p) | (1u << (k % 32)));
}

static bool accepts_input(Cpu *c, uint32_t pl) {
    uint32_t gc = LDG(A_G_GAMECONTROL), q = LDG(A_G_SQUEST), vt = LD32(pl);
    if (!sane(gc) || LD8(gc + 0x4c) != 0xff || !sane(q) || !vt) return false;
    if (LD32(vt + 0x22c) == A_HUNT_PROWLER_MAPPER) return false;
    uint32_t bar = LD32(vt + 0x25c);
    if (!bar || (call(c, bar, pl, 1, 0) & 0xff)) return false;
    return call(c, A_HUNT_QUEST_STATE, q, 5, 0) != 1;
}

static void player_input(Cpu *c) {
    uint32_t pl = c->r[0], lr = c->r[14];
    fnhook_call_next(c, A_HUNT_INPUT);
    if (lr != A_HUNT_INPUT_LR || !sane(pl) || !(LD8(pl + 0x13cc) & 1)) return;
    static uint32_t previous;
    static bool waiting;
    bool blocked = wiped == pl;
    wiped = 0;
    uint64_t press = atomic_exchange(&presses, 0), now = plat_now_ns();
    if ((!config_live_sprint_sheathe() && !config_live_chord_rxa()) || blocked ||
        now < atomic_load(&ending_until) || !accepts_input(c, pl)) {
        atomic_store(&context, 0);
        waiting = false;
        previous = 0;
        return;
    }
    uint32_t opt = LDG(A_HUNT_OPTIONS);
    bool zr = sane(opt) && LD8(opt + 0x446e), drawn = LD8(pl + 0x114c) != 0;
    uint64_t ctx = (now & ~3ull) | (zr ? DASH_ZR : 0) | (drawn ? DRAWN : 0);
    uint64_t old = atomic_exchange(&context, ctx);
    if (previous != pl || !old || now - (old & ~3ull) > MAX_AGE) {
        waiting = false;
        press = 0;
    }
    previous = pl;
    if (now - (press & ~3ull) > MAX_AGE) press = 0;
    if ((press & RXA) && config_live_chord_rxa()) {
        // 0x479cbc sets the resolved three-button flag before dispatch to the class mapper.
        ST32(pl + 0x1444, (LD32(pl + 0x1444) & ~1u) | 0x400u);
        key(pl, 0xf); key(pl, 0x10); key(pl, 0x12); key(pl, 0x13);
        waiting = false;
        return;
    }
    if (!drawn || !config_live_sprint_sheathe() || (LD16(pl + 0x13f4) & (zr ? 0x800 : 0x40))) {
        waiting = false;
        return;
    }
    unsigned st = LD16(pl + 0x2506) & 0x7fff, no = LD16(pl + 0x250a);
    if (st == 1 && (no == 2 || no == 3 || no == 276)) { waiting = false; return; }
    bool held = atomic_load(&sprint_held);
    if (waiting && held && (st == 1 || st == 2) && no == 0) {
        // Some Valor command tables do not accept the regular sheathe keys. Only from neutral,
        // request the actual stance, including its normal duration, never a faster Guild sheathe.
        uint32_t info = LD32(pl + 0x13c4);
        if (sane(info) && LD8(info + 0x4d9) == 5) {
            call(c, A_HUNT_ACTION, pl, 1, 276);
            waiting = false;
            return;
        }
    }
    waiting = (press & DASH) || (waiting && held);
    if (waiting) {
        key(pl, 0xd); key(pl, 0xe); key(pl, 0x5c);
        ST32(pl + 0x2500, LD32(pl + 0x2500) | 0x20000u);
    }
}

void hunt_controls_init(void) {
    PORT_OFF(HUNT, "hunt controls");
    if (fnhook_set_outer(A_HUNT_CLEAR, clear_request))
        fnhook_set_outer(A_HUNT_INPUT, player_input);
}
