/* Whitespace tokenizer shared by the text loaders (the original reads %s words, line breaks irrelevant). */
#ifndef OBH_TOK_H
#define OBH_TOK_H
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
typedef struct { const char *p, *e; } Tok;
/* Next word into buf (truncated to n-1, whole word consumed). 0 at EOF. */
static inline int tok_word(Tok *t, char *buf, size_t n) {
    while (t->p < t->e && isspace((unsigned char)*t->p)) t->p++;
    if (t->p >= t->e) return 0;
    size_t i = 0;
    while (t->p < t->e && !isspace((unsigned char)*t->p)) { if (i + 1 < n) buf[i++] = *t->p; t->p++; }
    buf[i] = 0;
    return 1;
}
/* Next word as a number; on failure nothing is consumed (scanf-style "read fails, old value stays"). */
static inline int tok_num(Tok *t, double *v) {
    Tok s = *t; char w[64], *end;
    if (!tok_word(&s, w, sizeof w)) return 0;
    *v = strtod(w, &end);
    if (end == w || *end) return 0;
    *t = s; return 1;
}
static inline int tok_int(Tok *t, int *v) { double d; if (!tok_num(t, &d)) return 0; *v = (int)d; return 1; }
static inline int tok_flt(Tok *t, float *v) { double d; if (!tok_num(t, &d)) return 0; *v = (float)d; return 1; }
#endif
