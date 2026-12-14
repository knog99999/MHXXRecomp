// Run in a fresh temporary directory, never against the player's save.
#include "platform.h"
#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static void put(const char *path, int value) {
    FILE *f = fopen(path, "wx");
    assert(f && fputc(value, f) == value && fclose(f) == 0);
}

static void check(const char *path, int value) {
    FILE *f = fopen(path, "r");
    assert(f && fgetc(f) == value && fgetc(f) == EOF && fclose(f) == 0);
}

int main(void) {
    assert(mkdir("source", 0700) == 0 && mkdir("target", 0700) == 0);
    assert(plat_prepare_save("source", "target"));
    assert(access("target/save_0", F_OK) != 0);
    assert(mkdir("source/save_0", 0700) == 0);
    put("source/save_0/system", 'A');
    assert(mkdir("source/save_0/extra", 0700) == 0);
    put("source/save_0/extra/data", 'B');

    // A failed copy must not publish even the system file, which marks a save as complete.
    assert(chmod("source/save_0/extra/data", 0000) == 0);
    assert(!plat_prepare_save("source", "target"));
    assert(access("target/save_0", F_OK) != 0);
    assert(chmod("source/save_0/extra/data", 0600) == 0);
    assert(!plat_prepare_save("source", "source/save_0/extra"));

    assert(mkdir("empty", 0700) == 0 && mkdir("empty/save_0", 0700) == 0);
    assert(plat_prepare_save("source", "empty"));
    check("empty/save_0/system", 'A');
    assert(plat_prepare_save("source", "target"));
    check("target/save_0/system", 'A');
    check("target/save_0/extra/data", 'B');
    assert(unlink("target/save_0/system") == 0);
    put("target/save_0/system", 'C');
    assert(plat_prepare_save("source", "target"));
    check("target/save_0/system", 'C');
    check("source/save_0/system", 'A');

    // Never merge a partial or unrelated save with the original.
    assert(unlink("target/save_0/system") == 0);
    assert(!plat_prepare_save("source", "target"));
    check("target/save_0/extra/data", 'B');
    assert(access("target/save_0/system", F_OK) != 0);
    puts("test-macos-save: OK");
}
