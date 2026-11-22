/* Linux + macOS implementation of obh/platform.h. */
#include "obh/platform.h"
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

static void mkdir_p(char *p) {
    for (char *s = p + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; }
    mkdir(p, 0755);
}

/* $override, else <env>/obh, else $HOME/<home_rel>/obh */
static const char *dir_for(char *buf, size_t n, const char *override, const char *env, const char *home_rel) {
    const char *o = getenv(override), *e = env ? getenv(env) : NULL, *h = getenv("HOME");
    int r;
    if (o && *o) r = snprintf(buf, n, "%s", o);
    else if (e && *e) r = snprintf(buf, n, "%s/obh", e);
    else if (h && *h) r = snprintf(buf, n, "%s/%s/obh", h, home_rel);
    else return NULL;
    if (r < 0 || (size_t)r >= n) return NULL;
    mkdir_p(buf);
    return buf;
}

const char *obh_platform_config_dir(void) {
    static char b[PATH_MAX];
#ifdef __APPLE__
    return dir_for(b, sizeof b, "BH_CONFIG_DIR", NULL, "Library/Application Support");
#else
    return dir_for(b, sizeof b, "BH_CONFIG_DIR", "XDG_CONFIG_HOME", ".config");
#endif
}

const char *obh_platform_save_dir(void) {
    static char b[PATH_MAX];
#ifdef __APPLE__
    return dir_for(b, sizeof b, "BH_SAVE_DIR", NULL, "Library/Application Support");
#else
    return dir_for(b, sizeof b, "BH_SAVE_DIR", "XDG_DATA_HOME", ".local/share");
#endif
}

const char *obh_platform_exe_dir(void) {
    static char b[PATH_MAX];
#ifdef __APPLE__
    uint32_t sz = sizeof b;
    if (_NSGetExecutablePath(b, &sz) != 0) return NULL;
    char *slash = strrchr(b, '/');
#else
    ssize_t k = readlink("/proc/self/exe", b, sizeof b - 1);
    if (k <= 0) return NULL;
    b[k] = 0;
    char *slash = strrchr(b, '/');
#endif
    if (!slash) return NULL;
    *slash = 0;
    return b;
}

int obh_platform_find_ci(char *path, size_t n, const char *comp, size_t clen) {
    size_t len = strlen(path);
    if (len + 1 + clen + 1 > n) return -1;
    struct stat st;
    snprintf(path + len, n - len, "/%.*s", (int)clen, comp);
    if (stat(path, &st) == 0) return 0;
    path[len] = 0;
    DIR *d = opendir(path);
    if (!d) return -1;
    struct dirent *de; int ok = -1;
    while ((de = readdir(d)))
        if (strlen(de->d_name) == clen && strncasecmp(de->d_name, comp, clen) == 0 &&
            len + 1 + clen + 1 <= n) { snprintf(path + len, n - len, "/%s", de->d_name); ok = 0; break; }
    closedir(d);
    return ok;
}
