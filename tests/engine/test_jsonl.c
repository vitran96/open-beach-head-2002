#include "jsonl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)
static int parse(const char *s, JsonObj *o) { char e[64]; return json_parse(s, strlen(s), o, e, sizeof e); }

int main(void) {
    static JsonObj o;
    CHECK(!parse("{\"id\":7,\"cmd\":\"input\",\"on\":true,\"off\":false,\"x\":-1.5e2,\"game\":{\"fire\":true,\"aim_x\":12},\"kinds\":[\"TANK\",\"JET\"],\"n\":[1,2,3],\"e\":[]}\n", &o));
    CHECK(json_get(&o, "id", 0)->num == 7 && json_get(&o, "id", 0)->type == J_NUM);
    CHECK(!strcmp(json_get(&o, "cmd", 0)->str, "input"));
    CHECK(json_get(&o, "on", 0)->num == 1 && json_get(&o, "off", 0)->num == 0 && json_get(&o, "off", 0)->type == J_BOOL);
    CHECK(json_get(&o, "x", 0)->num == -150);
    CHECK(json_get(&o, "game.fire", 0)->num == 1 && json_get(&o, "game.aim_x", 0)->num == 12);
    CHECK(json_count(&o, "kinds") == 2 && !strcmp(json_get(&o, "kinds", 1)->str, "JET") && !json_get(&o, "kinds", 2));
    CHECK(json_count(&o, "n") == 3 && json_get(&o, "n", 2)->num == 3 && json_count(&o, "e") == 0);
    CHECK(!json_get(&o, "missing", 0));

    /* escapes */
    CHECK(!parse("{\"s\":\"a\\\"b\\\\c\\n\\t\\u00e9\\u20ac\\/ \xc3\xa9\"}", &o));
    CHECK(!strcmp(json_get(&o, "s", 0)->str, "a\"b\\c\n\t\xc3\xa9\xe2\x82\xac/ \xc3\xa9"));

    /* writer round trip */
    char buf[256]; JsonW w;
    jw_begin(&w, buf, sizeof buf);
    jw_int(&w, "id", 3); jw_bool(&w, "ok", 1); jw_num(&w, "f", 0.1); jw_str(&w, "error", "say \"hi\"\n\x01");
    CHECK(!jw_end(&w));
    CHECK(!strcmp(buf, "{\"id\":3,\"ok\":true,\"f\":0.1,\"error\":\"say \\\"hi\\\"\\u000a\\u0001\"}\n"));
    CHECK(!parse(buf, &o) && !strcmp(json_get(&o, "error", 0)->str, "say \"hi\"\n\x01") && json_get(&o, "f", 0)->num == 0.1);
    jw_begin(&w, buf, sizeof buf);   /* nesting: arrays of numbers/strings/objects, commas right after a close */
    jw_open(&w, "a", '['); jw_str(&w, NULL, "x"); jw_num(&w, NULL, 2); jw_open(&w, NULL, '{'); jw_int(&w, "k", 1); jw_close(&w, '}'); jw_open(&w, NULL, '{'); jw_close(&w, '}'); jw_close(&w, ']');
    jw_open(&w, "o", '{'); jw_bool(&w, "t", 1); jw_close(&w, '}'); jw_int(&w, "z", 0);
    CHECK(!jw_end(&w) && !strcmp(buf, "{\"a\":[\"x\",2,{\"k\":1},{}],\"o\":{\"t\":true},\"z\":0}\n"));
    jw_begin(&w, buf, 8); jw_str(&w, "key", "too long for the buffer");
    CHECK(jw_end(&w) < 0);

    /* rejected input */
    const char *bad[] = { "", "{", "[]", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "{\"a\":1} x", "{\"a\":tru}", "{\"a\":\"x}", "{\"a\":\"\\q\"}",
        "{\"a\":\"\\u12\"}", "{\"a\":\"\\ud800\"}", "{\"a\":\"\\u0000\"}", "{\"a\":{\"b\":{\"c\":1}}}", "{\"a\":[[1]]}", "{\"a\":[1 2]}", "{\"a\":1e999}", "{\"a\":\"\x01\"}", "{a:1}" };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) { if (!parse(bad[i], &o)) { fprintf(stderr, "accepted bad input %zu\n", i); return 1; } }
    char big[JSON_MAX_LINE + 64]; memset(big, ' ', sizeof big);
    memcpy(big, "{}", 2);
    CHECK(json_parse(big, JSON_MAX_LINE, &o, NULL, 0) == 0);          /* exactly the limit, padded */
    CHECK(json_parse(big, JSON_MAX_LINE + 1, &o, NULL, 0) < 0);       /* one over */
    char many[JSON_MAX_FIELDS * 12 + 8], *q = many; *q++ = '{';
    for (int i = 0; i <= JSON_MAX_FIELDS; i++) q += sprintf(q, "%s\"k%d\":1", i ? "," : "", i);
    *q++ = '}'; *q = 0;
    CHECK(parse(many, &o) < 0);
    puts("jsonl ok");
    return 0;
}
