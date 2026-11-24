/* Windows implementation of obh/platform.h (MinGW-w64 / MSVC). Untested on real Windows. */
#include "obh/platform.h"
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <windows.h>

static void mkdir_p(char *p) {
    for (char *s = p + 1; *s; s++)
        if (*s == '\\' || *s == '/') { char c = *s; *s = 0; _mkdir(p); *s = c; }
    _mkdir(p);
}

static const char *dir_for(char *buf, size_t n, const char *override, const char *env) {
    const char *o = getenv(override), *e = getenv(env);
    int r;
    if (o && *o) r = snprintf(buf, n, "%s", o);
    else if (e && *e) r = snprintf(buf, n, "%s\\obh", e);
    else return NULL;
    if (r < 0 || (size_t)r >= n) return NULL;
    mkdir_p(buf);
    return buf;
}

const char *obh_platform_config_dir(void) { static char b[MAX_PATH]; return dir_for(b, sizeof b, "BH_CONFIG_DIR", "APPDATA"); }
const char *obh_platform_save_dir(void) { static char b[MAX_PATH]; return dir_for(b, sizeof b, "BH_SAVE_DIR", "LOCALAPPDATA"); }

const char *obh_platform_exe_dir(void) {
    static char b[MAX_PATH];
    DWORD k = GetModuleFileNameA(NULL, b, sizeof b);
    if (k == 0 || k >= sizeof b) return NULL;
    char *slash = strrchr(b, '\\');
    if (!slash) return NULL;
    *slash = 0;
    return b;
}

/* NTFS/FAT lookups are already case-insensitive, so one stat suffices. */
int obh_platform_find_ci(char *path, size_t n, const char *comp, size_t clen) {
    size_t len = strlen(path);
    if (len + 1 + clen + 1 > n) return -1;
    struct stat st;
    snprintf(path + len, n - len, "/%.*s", (int)clen, comp);
    if (stat(path, &st) == 0) return 0;
    path[len] = 0;
    return -1;
}

/* control socket: unsupported on Windows (ADR-0013) */
int obh_ctl_open(const char *path) { (void)path; return -1; }
int obh_ctl_poll(char *line, size_t cap) { (void)line; (void)cap; return 0; }
int obh_ctl_send(const char *buf, size_t n) { (void)buf; (void)n; return -1; }
int obh_ctl_connected(void) { return 0; }
void obh_ctl_close(void) {}
