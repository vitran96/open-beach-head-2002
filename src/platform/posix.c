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

/* ---- control socket (SPEC-DEBUG-020..022) ---- */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

#define CTL_MAX 65536
static int ctl_lfd = -1, ctl_cfd = -1;
static char ctl_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
static char ctl_buf[CTL_MAX + 2];
static size_t ctl_len;

static void ctl_say(int fd, const char *msg) { ssize_t r = send(fd, msg, strlen(msg), MSG_NOSIGNAL); (void)r; }
static void ctl_drop(void) { if (ctl_cfd >= 0) close(ctl_cfd); ctl_cfd = -1; ctl_len = 0; }

int obh_ctl_open(const char *path) {
    if (ctl_lfd >= 0) return -1;
    if (strlen(path) >= sizeof ctl_path) { fprintf(stderr, "obh: control socket path too long\n"); return -1; }
    struct stat st;
    if (lstat(path, &st) == 0) {
        if (!S_ISSOCK(st.st_mode)) { fprintf(stderr, "obh: %s exists and is not a socket\n", path); return -1; }
        unlink(path);                                   /* stale */
    }
    char dir[sizeof ctl_path]; snprintf(dir, sizeof dir, "%s", path);
    char *sl = strrchr(dir, '/');
    mode_t old = umask(077);
    if (sl && sl != dir) {
        *sl = 0;
        for (char *s = dir + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(dir, 0700); *s = '/'; }
        mkdir(dir, 0700);
    }
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0), ok = fd >= 0 && bind(fd, (struct sockaddr *)&a, sizeof a) == 0 && chmod(path, 0600) == 0 && listen(fd, 4) == 0;   /* bind gives 0777 & ~umask = 0700 */
    umask(old);
    if (!ok) { perror("obh: control socket"); if (fd >= 0) close(fd); return -1; }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    ctl_lfd = fd; snprintf(ctl_path, sizeof ctl_path, "%s", path);
    return 0;
}

int obh_ctl_poll(char *line, size_t cap) {
    if (ctl_lfd < 0) return 0;
    for (int c; (c = accept(ctl_lfd, NULL, NULL)) >= 0;) {
        if (ctl_cfd >= 0) { ctl_say(c, "{\"ok\":false,\"error\":\"busy\"}\n"); close(c); }
        else { ctl_cfd = c; ctl_len = 0; fcntl(c, F_SETFL, fcntl(c, F_GETFL) | O_NONBLOCK); }
    }
    if (ctl_cfd < 0) return 0;
    ssize_t r = recv(ctl_cfd, ctl_buf + ctl_len, sizeof ctl_buf - ctl_len, 0);
    if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) { ctl_drop(); return 0; }
    if (r > 0) ctl_len += (size_t)r;
    char *nl = memchr(ctl_buf, '\n', ctl_len);
    if (!nl) {
        if (ctl_len > CTL_MAX) { ctl_say(ctl_cfd, "{\"ok\":false,\"error\":\"line too long\"}\n"); ctl_drop(); }
        return 0;
    }
    size_t n = (size_t)(nl - ctl_buf);
    if (n > CTL_MAX || n >= cap) { ctl_say(ctl_cfd, "{\"ok\":false,\"error\":\"line too long\"}\n"); ctl_drop(); return 0; }
    memcpy(line, ctl_buf, n); line[n] = 0;
    ctl_len -= n + 1; memmove(ctl_buf, nl + 1, ctl_len);
    return n ? (int)n : obh_ctl_poll(line, cap);        /* skip empty lines */
}

int obh_ctl_send(const char *buf, size_t n) {
    while (ctl_cfd >= 0 && n) {
        ssize_t w = send(ctl_cfd, buf, n, MSG_NOSIGNAL);
        if (w > 0) { buf += w; n -= (size_t)w; continue; }
        struct pollfd p = { ctl_cfd, POLLOUT, 0 };
        if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && poll(&p, 1, 1000) > 0) continue;
        if (w < 0 && errno == EINTR) continue;
        ctl_drop(); return -1;
    }
    return ctl_cfd >= 0 ? 0 : -1;
}

int obh_ctl_connected(void) { return ctl_cfd >= 0; }

void obh_ctl_close(void) {
    ctl_drop();
    if (ctl_lfd >= 0) { close(ctl_lfd); unlink(ctl_path); }
    ctl_lfd = -1;
}
