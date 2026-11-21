#include "obh/assets.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static char g_err[160];
const char *obh_err(void) { return g_err; }
void obh_seterr(const char *what, const char *arg) { snprintf(g_err, sizeof g_err, "%s: %s", what, arg ? arg : ""); }

const char *obh_asset_root(void) {
    const char *e = getenv("BH_ASSET_DIR");
    return e && *e ? e : "out/assets";
}

/* Resolve one component case-insensitively inside dir (exact match first). */
static int find_in(char *path, size_t n, const char *comp, size_t clen) {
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

static int find_under_root(const char *rel, char *out, size_t n) {
    snprintf(out, n, "%s", obh_asset_root());
    while (*rel) {
        while (*rel == '/' || *rel == '\\') rel++;
        const char *s = rel;
        while (*rel && *rel != '/' && *rel != '\\') rel++;
        if (rel == s) break;
        if (find_in(out, n, s, (size_t)(rel - s)) != 0) return -1;
    }
    return 0;
}

int obh_asset_find(const char *rel, char *out, size_t n) {
    static const char *const pre[] = { "", "BH2Game/", "Fichas/" };
    char buf[512];
    for (int i = 0; i < 3; i++) {
        snprintf(buf, sizeof buf, "%s%s", pre[i], rel);
        struct stat st;
        if (find_under_root(buf, out, n) == 0 && stat(out, &st) == 0) return 0;
    }
    obh_seterr("asset not found", rel);
    return -1;
}

unsigned char *obh_read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) { obh_seterr("cannot open", path); return NULL; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = sz < 0 ? NULL : malloc((size_t)sz + 1);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); obh_seterr("cannot read", path); return NULL; }
    fclose(f);
    b[sz] = 0; if (len) *len = (size_t)sz;
    return b;
}

unsigned char *obh_asset_read(const char *rel, size_t *len) {
    char p[1024];
    return obh_asset_find(rel, p, sizeof p) ? NULL : obh_read_file(p, len);
}
