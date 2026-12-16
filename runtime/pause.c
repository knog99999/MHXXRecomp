// Pause/Suspend: runtime/pause.h.
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>

#include "config.h"
#include "net/net.h"
#include "overlay.h"
#include "pause.h"
#include "platform.h"
#include "rt.h"
#include "settings_locale.h"

bool fs_writing(void);  // runtime/services/fs.c: a file open for writing, or a save's changes not committed yet

static atomic_int g_want;  // the window thread asked for a pause (cleared to resume)
static atomic_int g_held;  // the render thread holds

// A seqlock keeps the guest clock's frequent reads free of mutexes.
static atomic_uint g_seq;
static _Atomic uint64_t g_frozen;  // the guest's time when it stopped (0: running)
static _Atomic uint64_t g_total;   // host time spent paused before now

uint64_t pause_clock_ns(void) {
    for (;;) {
        unsigned s = atomic_load_explicit(&g_seq, memory_order_acquire);
        if (s & 1) continue;
        uint64_t now = plat_now_ns();  // (read inside: a time read before a resume would come out earlier than the stop)
        uint64_t f = atomic_load_explicit(&g_frozen, memory_order_relaxed);
        uint64_t t = atomic_load_explicit(&g_total, memory_order_relaxed);
        atomic_thread_fence(memory_order_acquire);
        if (atomic_load_explicit(&g_seq, memory_order_relaxed) == s) return f ? f : now - t;
    }
}

// UIKit can suspend the process before the next present. Freeze the guest clock immediately.
// The render loop may also be holding it, so subtract their combined interval exactly once.
enum { FRAME_HOLD = 1, BACKGROUND_HOLD = 2 };
static void clock_hold(unsigned reason, bool hold) {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static unsigned owners;
    pthread_mutex_lock(&lock);
    unsigned before = owners;
    if (hold) owners |= reason;
    else owners &= ~reason;
    if ((before == 0) != (owners == 0)) {
        atomic_fetch_add_explicit(&g_seq, 1, memory_order_acq_rel);
        uint64_t now = plat_now_ns();
        if (owners) {
            atomic_store(&g_frozen, now - atomic_load(&g_total));
        } else {
            atomic_store(&g_total, now - atomic_load(&g_frozen));
            atomic_store(&g_frozen, 0);
        }
        atomic_fetch_add_explicit(&g_seq, 1, memory_order_release);
    }
    pthread_mutex_unlock(&lock);
}

// Why a pause can't start now (English, settings_locale.h translates it); NULL: it can
static const char *refused(void) {
    if (!ldn_offline()) return "Pausing works only offline: not in a hub or with Hunter Search.";
    if (fs_writing()) return "The game is saving. Try again in a moment.";
    return NULL;
}

#ifdef MHXX_IPAD
void pause_ipad_background(bool background) {
    // A lifecycle event is a request, never a toggle. Don't show notices or wait for a frame here.
    if (background && refused()) return;
    clock_hold(BACKGROUND_HOLD, background);
    if (background) atomic_store(&g_want, 1);
}
#endif

void pause_toggle(void) {
    if (atomic_load(&g_want)) { pause_resume(); return; }
    const char *why = refused();
    if (why) {
        LOG("[pause] refused: %s\n", why);
        int lang = config_language();
        overlay_notice(settings_text(lang, "Can't pause"), settings_text(lang, why));
        return;
    }
    LOG("[pause] asked\n");
    atomic_store(&g_want, 1);
}
bool pause_resume(void) {
#ifdef MHXX_IPAD
    if (ui_window_away()) return false;
#endif
    if (!atomic_exchange(&g_want, 0)) return false;
    LOG("[pause] resume asked\n");
    return true;
}
bool pause_wanted(void) { return atomic_load(&g_want) || atomic_load(&g_held); }
bool pause_held(void) { return atomic_load(&g_held); }

void pause_frame(void *cpu, void (*present)(void *), void *arg) {
    if (!atomic_load(&g_want)) return;
    const char *why = refused();
    if (why) {  // (went online or started a save in the frame since the key)
        LOG("[pause] dropped: %s\n", why);
        atomic_store(&g_want, 0);
        return;
    }
    uint64_t t0 = plat_now_ns();
    clock_hold(FRAME_HOLD, true);
    atomic_store(&g_held, 1);
    LOG("[pause] paused\n");
    uint64_t next = t0;
    while (atomic_load(&g_want) && !g_rt_unwind && !refused()) {
#ifdef MHXX_IPAD
        if (ui_window_away()) {
            // No overlay or Metal presents while hidden, even if already manually paused.
            plat_sleep_until_ns(plat_now_ns() + 50000000ull);
            next = plat_now_ns();
            continue;
        }
#endif
        const uint64_t period = 1000000000ull / (overlay_menu_open() ? 60 : 15);
        overlay_frame(cpu);
        present(arg);
        uint64_t now = plat_now_ns();
        next += period;
        if (next < now) next = now;
        plat_sleep_until_ns(next);
    }
    // A new background request may have arrived just after a manual resume.
    if (g_rt_unwind || refused()) atomic_store(&g_want, 0);
    uint64_t t1 = plat_now_ns();
    clock_hold(FRAME_HOLD, false);
    atomic_store(&g_held, 0);
    LOG("[pause] resumed after %.1f s\n", (double)(t1 - t0) / 1e9);
}
