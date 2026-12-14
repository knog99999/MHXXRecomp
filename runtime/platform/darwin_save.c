// A new SaveLocation gets the default save once. Use a temporary directory on the
// destination volume so a failed copy never leaves a half-written save_0/system.
#include "../platform.h"
#include <copyfile.h>
#include <errno.h>
#include <limits.h>
#include <removefile.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

bool plat_prepare_save(const char *from, const char *to) {
    char src[PATH_MAX], dst[PATH_MAX], marker[PATH_MAX];
    struct stat st;
    if (snprintf(dst, sizeof dst, "%s/save_0", to) >= sizeof dst ||
        snprintf(marker, sizeof marker, "%s/system", dst) >= sizeof marker)
        return false;
    if (lstat(marker, &st) == 0) return S_ISREG(st.st_mode);  // already has its own save
    if (errno != ENOENT) return false;
    if (snprintf(src, sizeof src, "%s/save_0", from) >= sizeof src ||
        snprintf(marker, sizeof marker, "%s/system", src) >= sizeof marker)
        return false;
    if (lstat(marker, &st) != 0) return errno == ENOENT;  // nothing to copy
    if (!S_ISREG(st.st_mode)) return false;

    // Do not create the staging directory inside the tree about to be copied.
    char source[PATH_MAX], target[PATH_MAX];
    if (!realpath(src, source) || !realpath(to, target)) return false;
    size_t n = strlen(source);
    if (!strncmp(target, source, n) && (!target[n] || target[n] == '/')) return false;

    char tmp[PATH_MAX], staged[PATH_MAX];
    if (snprintf(tmp, sizeof tmp, "%s/.mhxx-save.XXXXXX", target) >= sizeof tmp || !mkdtemp(tmp)) return false;
    // rename can replace an empty directory but never a nonempty one, even if
    // another instance started using the destination while the copy ran.
    bool ok = snprintf(staged, sizeof staged, "%s/save_0", tmp) < sizeof staged &&
              copyfile(source, staged, NULL, COPYFILE_DATA | COPYFILE_RECURSIVE | COPYFILE_NOFOLLOW) == 0 &&
              rename(staged, dst) == 0;
    removefile(tmp, NULL, REMOVEFILE_RECURSIVE);
    return ok;
}
