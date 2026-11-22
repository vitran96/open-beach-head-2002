#include "obh/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir(p, 0755)
#endif

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(void) {
    const char *c = obh_platform_config_dir(), *s = obh_platform_save_dir(), *e = obh_platform_exe_dir();
    struct stat st;
    CHECK(c && stat(c, &st) == 0);
    CHECK(s && stat(s, &st) == 0);
    CHECK(e && *e);
    /* case-insensitive lookup inside the (now existing) save dir */
    char d[512], f[512];
    snprintf(d, sizeof d, "%s/CiTest", s); MKDIR(d);
    snprintf(f, sizeof f, "%s/CiTest/Hello.TXT", s);
    FILE *fp = fopen(f, "wb"); CHECK(fp); fclose(fp);
    char p[512]; snprintf(p, sizeof p, "%s", s);
    CHECK(obh_platform_find_ci(p, sizeof p, "citest", 6) == 0);
    CHECK(obh_platform_find_ci(p, sizeof p, "hello.txt", 9) == 0);
    CHECK(obh_platform_find_ci(p, sizeof p, "missing", 7) < 0);
    remove(f); remove(d);
    puts("platform ok");
    return 0;
}
