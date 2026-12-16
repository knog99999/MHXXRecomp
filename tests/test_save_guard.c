// Synthetic SDK mount, real function dispatch. No game files or save directories.
#include <assert.h>
#include <stdatomic.h>
#include "cpu.h"
static uint32_t ram[64];
#undef G2H
#define G2H(a) ((void *)((char *)ram + (uint32_t)(a)))
#include "../runtime/dispatch.c"
#include "../runtime/hle/save_guard.c"

enum { OPEN = 0x100, CLOSE = 0x104, COMMIT = 0x108, SAVE = 1, OTHER = 2, OUT_PTR = 16, FILE_ID = 32 };
static __thread unsigned tid = 1;
static atomic_int commits, plugin_calls, started, done, hold_commit;
volatile uint32_t g_code_gen;
volatile int g_rt_unwind;
void rt_log(const char *fmt, ...) {}
void rt_unwind_point(void) {}
uint64_t plat_now_ns(void) { return 0; }
void plat_print_backtrace(void) {}
void plat_fatal_notice(void) {}
Cpu *kernel_current_cpu(void) { return NULL; }
uint32_t kernel_current_thread_handle(void) { return tid; }
int interp_owns(uint32_t pc) { return 0; }
void interp_run(Cpu *c) { abort(); }
uint32_t gucompat_real(uint32_t pc) { return 0; }
const char *loader_symbol_at(uint32_t addr, uint32_t *off) { return NULL; }
uint32_t loader_find_symbol(const char *name) {
    if (strstr(name, "NotifyCloseFile")) return CLOSE;
    if (strstr(name, "OpenFile")) return OPEN;
    if (strstr(name, "CommitEv")) return COMMIT;
    return 0;
}

static void sdk_open(Cpu *c) {
    FN_ENTER(OPEN);
    if (ARG(2)) { RET(3); return; }
    ST32(ARG(1), FILE_ID + ARG(1) - OUT_PTR);
    RET(0);
}
static void sdk_close(Cpu *c) { FN_ENTER(CLOSE); }
static void sdk_commit(Cpu *c) {
    FN_ENTER(COMMIT);
    commits++;
    while (hold_commit) usleep(100);
    RET(0);
}
static void plugin(Cpu *c) {
    plugin_calls++;
    fnhook_call_original(c, COMMIT);
}

static void *worker(void *arg) {
    tid = arg ? 3 : 2;
    Cpu cpu = {.r = {SAVE, OUT_PTR, 0, 2}};
    started = 1;
    if (arg) sdk_open(&cpu);
    else sdk_commit(&cpu);
    assert(cpu.r[0] == 0);
    done = 1;
    return NULL;
}

int main(void) {
    alarm(5);  // a lock regression must fail the test instead of hanging the suite
    static const uint32_t addresses[] = {OPEN, CLOSE, COMMIT};
    static const GuestFn fns[] = {sdk_open, sdk_close, sdk_commit};
    tables[0] = (FnTable){addresses, fns, 3, OPEN, COMMIT};
    plugin_trace = 0;
    uint32_t mod = hle_register("test:plugin", plugin);
    assert(fnhook_set(COMMIT, mod));
    save_guard_init();
    assert(fnhook_get(COMMIT) == mod);

    sdk_open(&(Cpu){.r = {SAVE, OUT_PTR, 0, 2}});
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, worker, NULL));
    while (!started) usleep(100);
    usleep(30000);
    assert(!commits && !plugin_calls && !done);  // a plugin commit must wait for our file
    sdk_commit(&(Cpu){.r = {OTHER}});
    assert(commits == 1 && plugin_calls == 1);
    tid = 4;
    sdk_open(&(Cpu){.r = {SAVE, OUT_PTR + 4, 0, 2}});
    tid = 1;
    Cpu own = {.r = {SAVE}};
    sdk_commit(&own);
    assert(own.r[0] != 0 && commits == 1);  // never wait for our own file or enter the SDK abort
    sdk_close(&(Cpu){.r = {SAVE, FILE_ID + 4}});
    sdk_close(&(Cpu){.r = {SAVE, FILE_ID}});
    pthread_join(thread, NULL);
    assert(done && commits == 2 && plugin_calls == 2);

    assert(fnhook_set(COMMIT, 0));  // removing a plugin must leave the guard active
    sdk_open(&(Cpu){.r = {SAVE, OUT_PTR, 1, 2}});  // failed write open
    sdk_open(&(Cpu){.r = {SAVE, OUT_PTR, 0, 1}});  // read-only
    hold_commit = 1;
    assert(!pthread_create(&thread, NULL, worker, NULL));
    while (commits != 3) usleep(100);
    pthread_t writer;
    done = started = 0;
    assert(!pthread_create(&writer, NULL, worker, &writer));
    while (!started) usleep(100);
    usleep(30000);
    assert(!done);
    hold_commit = 0;
    pthread_join(thread, NULL);
    pthread_join(writer, NULL);
    sdk_close(&(Cpu){.r = {SAVE, FILE_ID}});
    assert(done && commits == 3 && plugin_calls == 2);
    assert(fnhook_set(COMMIT, mod));  // re-install after the guard
    sdk_open(&(Cpu){.r = {SAVE, OUT_PTR, 0, 2}});
    sdk_commit(&(Cpu){.r = {SAVE}});
    assert(commits == 3 && plugin_calls == 2);
    sdk_close(&(Cpu){.r = {SAVE, FILE_ID}});
    sdk_commit(&(Cpu){.r = {SAVE}});
    assert(commits == 4 && plugin_calls == 3);
    puts("Save guard: OK");
}
