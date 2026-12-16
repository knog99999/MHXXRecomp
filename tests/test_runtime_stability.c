// Host-only checks. Simulate a wake racing the condvar deadline and use scratch guest RAM.
#include <assert.h>
#include <errno.h>
#include <sys/wait.h>
#include "kernel.h"
#include "hle.h"
static uint32_t ram[256];
#undef G2H
#define G2H(a) ((void *)((uint8_t *)ram + (uint32_t)(a)))
static bool handoff;
static int timed_wait(pthread_cond_t *cv, pthread_mutex_t *lock, const struct timespec *deadline) {
    if (handoff) {
        KThread *t = kernel_current_thread();
        t->wait_kind = WAIT_NONE;
        t->wait_result = 0;
    }
    return ETIMEDOUT;
}
#define pthread_cond_timedwait timed_wait
#include "../runtime/kernel.c"
#undef pthread_cond_timedwait
#undef MAX_HANDLES

// Do not retain all host imports in a test executable.
#undef HLE_FUNC
#define HLE_FUNC(name, fn) static void fn(Cpu *c)
#include "../runtime/hle/movie.c"
#include "../runtime/nvn/vulkan/exec.c"

void rt_log(const char *fmt, ...) {}
void rt_fatal_trace(void) { abort(); }
uint32_t guest_sym(const char *name) { abort(); }
void guest_call(Cpu *c, uint32_t addr) { abort(); }
void vk_lock(void) {}
void vk_unlock(void) {}
void buttonicons_forget(TexBackend *b) {}
VkG g_vk;
NvnDescPool *g_texture_pools[64];

static void wait_results(void) {
    KThread t = {.wait_kind = WAIT_CONDVAR};
    t_cur = &t;
    assert(block_current(0) == R_TIMEOUT);
    t.wait_kind = WAIT_CONDVAR;
    handoff = true;
    assert(block_current(0) == 0);
    assert(!g_waitlist);
    t_cur = NULL;
}

static void decoder_identity(void) {
    enum { SELF = 64, BUFFER = 128, METADATA = 256 };
    Decoder *d = calloc(1, sizeof *d);
    pthread_mutex_init(&d->lock, NULL);
    d->video = true;
    d->width = 320;
    ST32(SELF + 4, handle_new(d));
    // A different valid decoder at guest address zero makes a lost r0 observable without a crash.
    Decoder other = {.video = true, .width = 640};
    uint32_t sentinel = handle_new(&other);
    ST32(4, sentinel);
    Cpu c = {.r = {SELF, 0, BUFFER, METADATA}};
    dec_get_output_buffer_md(&c);
    assert(c.r[0] == 0 && md_find(md(METADATA), "width", false)->ival == 320);
    c.r[0] = SELF;
    dec_dtor(&c);
    assert(c.r[0] == SELF && LD32(SELF + 4) == 0 && LD32(4) == sentinel);
    handle_free(sentinel);
    c.r[0] = METADATA;
    md_dtor(&c);
}

static void texture_aliases(void) {
    NvnTexture a = {0}, b = {0};
    NvnTexEntry slots[] = {{.tex = &a}, {.tex = &b}, {.tex = &a}};
    NvnDescPool one = {.entries = slots, .count = 2}, two = {.entries = &slots[2], .count = 1};
    g_texture_pools[0] = &one;
    g_texture_pools[1] = &two;
    backend_texture_destroyed(&a);
    assert(!slots[0].tex && slots[1].tex == &b && !slots[2].tex);
    g_texture_pools[0] = g_texture_pools[1] = NULL;
}

static void shader_sources(void) {
    ShaderInfo vi = {0}, fi = {0};
    Prog p = {.vi = &vi, .fi = &fi, .vlen = 2, .flen = 2, .wk = warm_key("VS", "FS")};
    progcache_rf = tmpfile();
    assert(progcache_rf && fwrite("XXFSVSFS", 1, 8, progcache_rf) == 8);
    assert(!read_program_sources(&p) && !vi.msl && !fi.msl);  // same length, wrong content
    p.src_off = 5;
    assert(!read_program_sources(&p));  // cut short
    p.src_off = 4;
    assert(read_program_sources(&p) && !strcmp(vi.msl, "VS") && !strcmp(fi.msl, "FS"));
    free(vi.msl);
    free(fi.msl);
    fclose(progcache_rf);
}

// A second instance must not write to the same cache, even when both have write permission.
static void cache_lock(void) {
    char name[] = "cache-lock.XXXXXX";
    int file = mkstemp(name);
    assert(file >= 0);
    close(file);
    assert(plat_lock_file(name));
    pid_t child = fork();
    assert(child >= 0);
    if (!child) _exit(plat_lock_file(name) ? 1 : 0);
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(unlink(name) == 0);
    assert(!plat_lock_file("missing-directory/lock"));
}

int main(void) {
    cache_lock();
    wait_results();
    decoder_identity();
    texture_aliases();
    shader_sources();
    puts("Runtime stability: OK");
}
