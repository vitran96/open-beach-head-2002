/* Emscripten implementation of obh/platform.h (SPEC-PLAT-018). /persist is an IDBFS mount set up by the page shell. */
#include "obh/platform.h"
#include <dirent.h>
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static const char *dir_for(const char *env, const char *def) {
    const char *o = getenv(env);
    const char *d = o && *o ? o : def;
    mkdir(d, 0755);   /* parents (/persist) exist: the mount point */
    return d;
}
const char *obh_platform_config_dir(void) { return dir_for("BH_CONFIG_DIR", "/persist/cfg"); }
const char *obh_platform_save_dir(void) { return dir_for("BH_SAVE_DIR", "/persist/save"); }
const char *obh_platform_exe_dir(void) { return "/"; }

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
        if (strlen(de->d_name) == clen && strncasecmp(de->d_name, comp, clen) == 0 && len + 1 + clen + 1 <= n) { snprintf(path + len, n - len, "/%s", de->d_name); ok = 0; break; }
    closedir(d);
    return ok;
}

EM_JS(void, web_lock_watch, (void), {
    if (Module.obhLockWatch) return;
    Module.obhLockWatch = 1; Module.obhLockLost = 0; Module.obhPlaying = 0; Module.obhHadLock = false;
    const canvas = document.getElementById('canvas');
    document.addEventListener('pointerlockchange', () => {
        const now = Boolean(document.pointerLockElement);
        if (Module.obhPlaying && Module.obhHadLock && !now) Module.obhLockLost = 1;
        Module.obhHadLock = now;
    });
    if (canvas) {
        canvas.addEventListener('mousedown', () => {
            if (Module.obhPlaying && document.pointerLockElement !== canvas) canvas.requestPointerLock?.();
        });
    }
});
EM_JS(void, web_pointer_mode, (int playing), {
    const canvas = document.getElementById('canvas');
    Module.obhLockLost = 0;
    if (playing) {
        Module.obhHadLock = Boolean(canvas && document.pointerLockElement === canvas);
        Module.obhPlaying = 1;
    } else {
        Module.obhPlaying = 0;
        Module.obhHadLock = false;
        if (canvas) canvas.style.cursor = 'none';
    }
});
EM_JS(int, web_lock_lost, (void), { const v = Module.obhLockLost | 0; Module.obhLockLost = 0; return v; });
int obh_platform_pointer_lost(void) { web_lock_watch(); return web_lock_lost(); }
void obh_platform_pointer_mode(int playing) { web_lock_watch(); web_pointer_mode(playing); }

/* control socket: unsupported in the browser */
int obh_ctl_open(const char *path) { (void)path; return -1; }
int obh_ctl_poll(char *line, size_t cap) { (void)line; (void)cap; return 0; }
int obh_ctl_send(const char *buf, size_t n) { (void)buf; (void)n; return -1; }
void obh_ctl_close(void) {}
