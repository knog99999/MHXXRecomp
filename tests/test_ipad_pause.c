// Drive background transitions both before and inside a held frame. No iPad or game required.
#include <assert.h>
#include <stdio.h>
#include "pause.h"
#include "rt.h"

static uint64_t now = 1000000000ull, expected;
static bool away, saving, online;
static int draws, waits;
volatile int g_rt_unwind;

uint64_t plat_now_ns(void) { return now; }
bool ui_window_away(void) { return away; }
bool ldn_offline(void) { return !online; }
bool fs_writing(void) { return saving; }
void rt_log(const char *fmt, ...) {}
int config_language(void) { return 2; }
bool overlay_menu_open(void) { return false; }
void overlay_frame(void *cpu) { assert(!away); }
void overlay_notice(const char *title, const char *text) { assert(0 && "no UI in a lifecycle callback"); }

static void background(bool value) {
    away = value;
    pause_ipad_background(value);
}

void plat_sleep_until_ns(uint64_t until) {
    assert(until >= now && ++waits < 10);
    now = until;
    if (away) {
        now += 30000000000ull;
        assert(pause_clock_ns() == expected);
        background(false);
        assert(pause_held() && pause_wanted());
    }
}

static void present(void *arg) {
    assert(!away && pause_held() && pause_clock_ns() == expected);
    if (++draws == 1) {
        background(true); // Switch away a second time while already paused.
        background(true);
        assert(pause_wanted());
    } else {
        assert(pause_resume());
    }
}

static void verify_hold(void) {
    draws = waits = 0;
    pause_frame(NULL, present, NULL);
    assert(draws == 2 && !pause_wanted() && !away);
    assert(pause_clock_ns() == expected);
    now += 100;
    assert(pause_clock_ns() == expected + 100);
}

int main(void) {
    expected = pause_clock_ns();
    background(true);
    assert(pause_wanted());
    assert(!pause_resume()); // queued shortcut while hidden
    now += 90000000000ull; // suspended before the render thread ran
    background(false);
    assert(pause_clock_ns() == expected && pause_wanted());
    verify_hold();

    expected = pause_clock_ns();
    background(true);
    verify_hold(); // render thread entered the pause while the app was hidden

    expected = pause_clock_ns();
    pause_toggle();
    background(true);
    background(false);
    assert(pause_wanted());
    verify_hold();

    for (int i = 0; i < 2; i++) {
        online = i == 0;
        saving = !online;
        expected = pause_clock_ns();
        background(true);
        now += 100;
        background(false);
        assert(!pause_wanted() && pause_clock_ns() == expected + 100);
    }
    online = saving = false;
    background(true);
    saving = true; // recheck eligibility at present
    background(false);
    pause_frame(NULL, NULL, NULL);
    assert(!pause_wanted());
    puts("iPad background pause, delayed present, repeated switching and save/network guards: OK");
}
