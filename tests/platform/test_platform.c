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

#ifndef _WIN32
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
static int ctl_connect(const char *path) {
    struct sockaddr_un a = { .sun_family = AF_UNIX }; snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a)) return -1;
    return fd;
}
static int ctl_poll_wait(char *line, size_t cap) {   /* poll until a line arrives (up to ~1 s) */
    for (int i = 0; i < 1000; i++) { int r = obh_ctl_poll(line, cap); if (r) return r; usleep(1000); }
    return 0;
}
static int ctl_test(void) {
    char root[] = "/tmp/obhctlXXXXXX", dir[64], sock[96], file[96], line[100], rep[200];
    CHECK(mkdtemp(root));
    snprintf(dir, sizeof dir, "%s/a/ctl", root); snprintf(sock, sizeof sock, "%s/obh.sock", dir); snprintf(file, sizeof file, "%s/file", root);
    /* a regular file at the path is refused and left alone */
    FILE *fp = fopen(file, "wb"); CHECK(fp); fputs("x", fp); fclose(fp);
    CHECK(obh_ctl_open(file) < 0);
    struct stat st; CHECK(stat(file, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == 1);
    /* a stale socket is replaced; modes 700 / 600 */
    CHECK(obh_ctl_open(sock) == 0); obh_ctl_close();
    CHECK(stat(sock, &st) != 0);                               /* unlinked on close */
    int s = socket(AF_UNIX, SOCK_STREAM, 0); struct sockaddr_un a = { .sun_family = AF_UNIX }; snprintf(a.sun_path, sizeof a.sun_path, "%s", sock);
    CHECK(bind(s, (struct sockaddr *)&a, sizeof a) == 0); close(s);   /* leaves a stale socket file */
    CHECK(obh_ctl_open(sock) == 0);
    CHECK(stat(dir, &st) == 0 && (st.st_mode & 0777) == 0700);
    CHECK(stat(sock, &st) == 0 && (st.st_mode & 0777) == 0600);
    /* line in, reply out, split and empty lines */
    int c = ctl_connect(sock); CHECK(c >= 0);
    CHECK(obh_ctl_poll(line, sizeof line) == 0);
    CHECK(write(c, "{\"id\":1}\n\n{\"i", 13) == 13);
    CHECK(ctl_poll_wait(line, sizeof line) == 8 && !strcmp(line, "{\"id\":1}"));
    CHECK(obh_ctl_poll(line, sizeof line) == 0);
    CHECK(write(c, "d\":2}\n", 6) == 6);
    CHECK(ctl_poll_wait(line, sizeof line) == 8 && !strcmp(line, "{\"id\":2}"));
    CHECK(obh_ctl_send("ok\n", 3) == 0);
    CHECK(read(c, rep, sizeof rep) == 3 && !memcmp(rep, "ok\n", 3));
    /* second client: busy */
    int c2 = ctl_connect(sock); CHECK(c2 >= 0);
    CHECK(obh_ctl_poll(line, sizeof line) == 0);
    ssize_t n = read(c2, rep, sizeof rep - 1); CHECK(n > 0); rep[n] = 0;
    CHECK(strstr(rep, "\"busy\"")); CHECK(read(c2, rep, 1) == 0); close(c2);
    /* oversize line: error reply, client dropped; a new client then works */
    char *big = malloc(70000); memset(big, 'a', 69999); big[69999] = '\n';
    for (size_t off = 0; off < 70000;) { ssize_t w = write(c, big + off, 70000 - off); if (w <= 0) break; off += (size_t)w; obh_ctl_poll(line, sizeof line); }
    free(big);
    for (int i = 0; i < 50; i++) { obh_ctl_poll(line, sizeof line); usleep(1000); }
    n = read(c, rep, sizeof rep - 1); CHECK(n > 0); rep[n] = 0; CHECK(strstr(rep, "too long"));
    close(c);
    c = ctl_connect(sock); CHECK(c >= 0);
    CHECK(write(c, "{}\n", 3) == 3 && ctl_poll_wait(line, sizeof line) == 2);
    close(c);
    obh_ctl_close(); CHECK(stat(sock, &st) != 0);
    remove(file); rmdir(dir); snprintf(file, sizeof file, "%s/a", root); rmdir(file); rmdir(root);
    return 0;
}
#endif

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
#ifndef _WIN32
    CHECK(ctl_test() == 0);
#endif
    puts("platform ok");
    return 0;
}
