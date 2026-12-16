// A Forge plugin can commit the game's save from another thread while the game is writing it.
// FileSystemAccessor::Commit aborts before reaching the host file service in this case (2002-6457).
// Reserve each writable open through NotifyCloseFile, including the SDK's registration and removal
// of the file. No walking a live guest list, and no host lock held while guest code runs.
#include <stdlib.h>
#include <time.h>

#include "../hle.h"
#include "../mods.h"

#define ACCESSOR "_ZN2nn2fs6detail18FileSystemAccessor"
#define SAVE_BUSY MAKE_RESULT(2, 6457)
static uint32_t open_addr, close_addr, commit_addr;

typedef struct SaveOp {
    uint32_t mount, owner, file;
    bool commit;
    struct SaveOp *next;
} SaveOp;

static SaveOp *operations;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;

// Writers may coexist. A commit excludes both writers and other commits on this mount only.
static SaveOp *reserve(uint32_t mount, bool commit) {
    uint32_t owner = kernel_current_thread_handle();
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 10;
    pthread_mutex_lock(&lock);
    for (;;) {
        bool busy = false, own = false;
        for (SaveOp *op = operations; op; op = op->next) {
            if (op->mount != mount || (!commit && !op->commit)) continue;
            busy = true;
            if (op->owner == owner) { own = true; break; }
        }
        if (!busy) break;
        // Even with other writers ahead of us, never wait for our own file to close.
        if (own || g_rt_unwind || pthread_cond_timedwait(&changed, &lock, &deadline)) {
            pthread_mutex_unlock(&lock);
            LOG("[fs] mount %08x busy, refusing conflicting %s\n", mount, commit ? "commit" : "open");
            return NULL;
        }
    }
    SaveOp *op = malloc(sizeof *op);
    if (op) {
        *op = (SaveOp){mount, owner, 0, commit, operations};
        operations = op;
    }
    pthread_mutex_unlock(&lock);
    return op;
}

static void release_op(SaveOp *op) {
    pthread_mutex_lock(&lock);
    SaveOp **link = &operations;
    while (*link != op) link = &(*link)->next;
    *link = op->next;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
    free(op);
}

static void guard_open(Cpu *c) {
    if (!(ARG(3) & 2)) { fnhook_call_next(c, open_addr); return; }
    uint32_t out = ARG(1);
    SaveOp *op = reserve(ARG(0), false);
    if (!op) { RET(SAVE_BUSY); return; }
    fnhook_call_next(c, open_addr);
    if (ARG(0) || !out || !LD32(out)) { release_op(op); return; }
    pthread_mutex_lock(&lock);
    op->file = LD32(out);  // SDK returns a unique_ptr<FileAccessor>
    pthread_mutex_unlock(&lock);
}

static void guard_close(Cpu *c) {
    uint32_t mount = ARG(0), file = ARG(1);
    pthread_mutex_lock(&lock);
    SaveOp *op = operations;
    while (op && (op->mount != mount || !file || op->file != file)) op = op->next;
    if (op) op->file = 0;  // do not match this address again during close
    pthread_mutex_unlock(&lock);
    fnhook_call_next(c, close_addr);
    if (op) release_op(op);
}

static void guard_commit(Cpu *c) {
    SaveOp *op = reserve(ARG(0), true);
    if (!op) { RET(SAVE_BUSY); return; }
    fnhook_call_next(c, commit_addr);
    release_op(op);
}

void save_guard_init(void) {
    open_addr = loader_find_symbol(ACCESSOR "8OpenFileEPNSt3__110unique_ptrINS1_12FileAccessorENS3_14default_deleteIS5_EEEEPKcNS0_8OpenModeE");
    close_addr = loader_find_symbol(ACCESSOR "15NotifyCloseFileEPNS1_12FileAccessorE");
    commit_addr = loader_find_symbol(ACCESSOR "6CommitEv");
    if (open_addr && close_addr && commit_addr && fnhook_set_outer(close_addr, guard_close)) {
        if (fnhook_set_outer(open_addr, guard_open)) {
            if (fnhook_set_outer(commit_addr, guard_commit)) return;
            fnhook_set_outer(open_addr, NULL);
        }
        fnhook_set_outer(close_addr, NULL);
    }
    LOG("[fs] save guard unavailable: could not hook all three SDK functions\n");
}
