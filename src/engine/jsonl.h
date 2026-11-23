/* JSON-lines subset for the control channel (SPEC-DEBUG-026): one flat object per line with string, integer/number,
   boolean values, arrays of numbers/strings, and one nested object level (flattened to "outer.inner" keys).
   Array elements become consecutive fields with the same key. No allocation. */
#ifndef OBH_JSONL_H
#define OBH_JSONL_H
#include <stddef.h>

#define JSON_MAX_LINE 65536   /* longer lines are rejected (SPEC-DEBUG-023) */
#define JSON_MAX_FIELDS 64
#define JSON_KEY_LEN 40
#define JSON_STR_LEN 128
typedef enum { J_BOOL, J_NUM, J_STR } JsonType;
typedef struct { char key[JSON_KEY_LEN], str[JSON_STR_LEN]; JsonType type; double num; } JsonField;   /* bool: num 0/1 */
typedef struct { JsonField f[JSON_MAX_FIELDS]; int n; } JsonObj;

/* Parse one object (no trailing newline needed). 0 = ok; -1 = error, err gets a short message (may be NULL). */
int json_parse(const char *s, size_t len, JsonObj *o, char *err, size_t errn);
/* idx-th field named key (arrays: idx = element), or NULL. */
const JsonField *json_get(const JsonObj *o, const char *key, int idx);
int json_count(const JsonObj *o, const char *key);

/* Writer into a caller buffer: begin, any number of fields, end (adds "}\n"). Overflow sets w->err; check at end. */
typedef struct { char *buf; size_t cap, len; int err, n; } JsonW;
void jw_begin(JsonW *w, char *buf, size_t cap);
void jw_bool(JsonW *w, const char *key, int v);
void jw_int(JsonW *w, const char *key, long long v);
void jw_num(JsonW *w, const char *key, double v);   /* %.9g, SPEC-DEBUG-042 */
void jw_str(JsonW *w, const char *key, const char *v);
/* Nesting: jw_open(w, key, '{' or '[') ... jw_close(w, '}' or ']'). key NULL inside an array: the jw_* value calls then write bare elements. */
void jw_open(JsonW *w, const char *key, char open);
void jw_close(JsonW *w, char close);
int jw_end(JsonW *w);   /* 0 = ok, -1 = overflowed */
#endif
