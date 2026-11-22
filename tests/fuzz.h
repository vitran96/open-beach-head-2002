/* Tiny deterministic mutator for parser robustness tests (synthetic seeds only; run under ASAN/UBSAN). */
#ifndef OBH_TEST_FUZZ_H
#define OBH_TEST_FUZZ_H
#include <stdlib.h>
#include <string.h>
static unsigned fz_rng = 1;
static unsigned fz_next(void) { fz_rng = fz_rng * 1664525u + 1013904223u; return fz_rng >> 8; }
/* exact-size heap copy so ASAN flags any read past `len` */
static unsigned char *fz_dup(const unsigned char *s, size_t n) { unsigned char *p = malloc(n ? n : 1); if (n) memcpy(p, s, n); return p; }
/* Mutate in place: byte flips / overwrites with nasty numeric tokens. */
static void fz_mutate(unsigned char *b, size_t n) {
    static const char *const nasty[] = { "-1", "99999999999", "-99999999999", "1e308", "nan", "0", "65", "4096", "-4097", "0x7fffffff" };
    if (!n) return;
    for (int k = 1 + (int)(fz_next() % 6); k--; ) {
        size_t o = fz_next() % n;
        if (fz_next() & 1) b[o] = (unsigned char)fz_next();
        else { const char *t = nasty[fz_next() % 10]; size_t l = strlen(t); if (l > n - o) l = n - o; memcpy(b + o, t, l); }
    }
}
#endif
