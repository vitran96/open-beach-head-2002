#include "win.h"

/* Injected into BH2.exe by launch.exe. Addresses are the original image's virtual addresses (base 0x400000, checked at attach). */
#define BASE 0x400000u
#define IMG_SIZE 0x100000u
#define IAT_GETTICKCOUNT 0x47B218u
#define IAT_GETCURSORPOS 0x47B288u
#define HOOK_TICK 0x40206Bu   /* CALL 0x4050F1: last call of the once-per-tick chain */
#define TICK_TARGET 0x4050F1u
#define HOOK_LEVEL 0x40130Au  /* CALL 0x429201: level loader in WinMain, before the message pump */
#define LEVEL_TARGET 0x429201u
#define LEVEL_VAR 0x43B040u   /* level number, read from BeachheadIn by 0x429058 */
#define RNG_STATE 0x43B924u
#define ENT_TAB 0x44ABE0u
#define ENT_N 650
#define ENT_STRIDE 132
#define STATE_TAB 0x463160u
#define STATE_STRIDE 124

/* Entry hook: the loader resolves the IAT before it calls the entry point, so patch_all runs after the IAT holds final values
   (checked there). DllMain only replaces the first 5 bytes of the entry with a jump to entry_stub; patch_all restores them. */
void *entry_addr;
void *orig_tick, *orig_level;
extern char tick_stub[], level_stub[], entry_stub[]; /* asm stubs below */
static BYTE entry_bytes[5];
static DWORD tick_calls, cursor_calls, seed_sum, tick_n, tick_max, level_n;
static HANDLE out_h;

static void put(void *dst, const void *src, DWORD n) {
    DWORD old = 0, dummy = 0;
    BYTE *d = dst;
    const BYTE *s = src;
    VirtualProtect(dst, n, PAGE_EXECUTE_READWRITE, &old);
    for (DWORD i = 0; i < n; i++) d[i] = s[i];
    VirtualProtect(dst, n, old, &dummy);
}

static void jmp5(BYTE *b, DWORD op, DWORD site, DWORD target) {
    DWORD rel = target - (site + 5);
    b[0] = (BYTE)op;
    for (DWORD i = 0; i < 4; i++) b[1 + i] = (BYTE)(rel >> (8 * i));
}

static DWORD env_num(LPCSTR name) {
    char buf[32];
    DWORD n = GetEnvironmentVariableA(name, buf, sizeof buf), v = 0;
    for (DWORD i = 0; i < n && i < sizeof buf; i++) if (buf[i] >= '0' && buf[i] <= '9') v = v * 10 + (buf[i] - '0');
    return v;
}

/* leaf starts with a backslash, e.g. "\\ticks.bin", appended to BH_PROBE_OUT. */
static HANDLE open_out(const char *leaf) {
    char path[512];
    DWORD n = GetEnvironmentVariableA("BH_PROBE_OUT", path, 480), i = 0;
    if (n == 0 || n >= 480) ExitProcess(8);
    for (; leaf[i] && n + i < 511; i++) path[n + i] = leaf[i];
    path[n + i] = 0;
    return CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
}

#ifdef PROBE_DEBUG
static HANDLE log_h;
/* One line "text value" in %BH_PROBE_OUT%\probe.log. Dev builds only (BH_PROBE_DEBUG=1 in build.mjs). */
static void dbg(const char *s, DWORD v) {
    char b[96];
    DWORD n = 0, w = 0, t[10], k = 0;
    while (*s && n < 64) b[n++] = *s++;
    b[n++] = ' ';
    do { t[k++] = '0' + v % 10; v /= 10; } while (v && k < 10);
    while (k) b[n++] = (char)t[--k];
    b[n++] = '\r'; b[n++] = '\n';
    if (log_h != INVALID_HANDLE_VALUE) WriteFile(log_h, b, n, &w, 0);
}
#else
#define dbg(s, v) ((void)0)
#endif

static DWORD WINAPI fake_tick(void) {
    tick_calls++;
    if (tick_calls <= 3 || tick_calls % 100 == 0) dbg("GetTickCount calls", tick_calls);
    return 29 * tick_calls; /* the frame wait passes once per call (difference 29 > 28) */
}

static BOOL WINAPI fake_cursor(POINT *p) {
    if (cursor_calls++ == 0) { p->x = seed_sum / 2; p->y = seed_sum - p->x; } /* first call: srand seed at 0x40115C */
    else { p->x = 320; p->y = 240; }
    if (cursor_calls <= 3 || cursor_calls % 100 == 0) dbg("GetCursorPos calls", cursor_calls);
    return 1;
}

static void finish(void) {
    DWORD w = 0, c[2] = { tick_calls, cursor_calls };
    HANDLE h = open_out("\\counts.bin");
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, c, sizeof c, &w, 0); CloseHandle(h); }
    CloseHandle(out_h);
    dbg("finish at tick", tick_n);
    ExitProcess(0);
}

/* Called by tick_stub before the game's 0x4050F1 (once per tick). */
void tick_record(void) {
    DWORD w = 0, hdr[2];
    if (tick_n < 2 || tick_n % 100 == 0) dbg("tick hook", tick_n);
    hdr[0] = tick_n;
    hdr[1] = *(DWORD *)RNG_STATE;
    WriteFile(out_h, hdr, sizeof hdr, &w, 0);
    WriteFile(out_h, (void *)ENT_TAB, ENT_N * ENT_STRIDE, &w, 0);
    WriteFile(out_h, (void *)STATE_TAB, ENT_N * STATE_STRIDE, &w, 0);
    if (++tick_n >= tick_max) finish();
}

/* Called by level_stub before the game's 0x429201. */
void level_set(void) { *(DWORD *)LEVEL_VAR = level_n; dbg("level stub, level", level_n); }

/* Patches one 5-byte CALL rel32 at site: the callee becomes stub, the old target is saved in *orig. */
static void patch_call(DWORD site, DWORD want, void *stub, void **orig) {
    BYTE *s = (BYTE *)site, b[5];
    DWORD target;
    if (s[0] != 0xE8) ExitProcess(7);
    target = site + 5 + *(DWORD *)(s + 1);
    if (target != want) ExitProcess(7);
    *orig = (void *)target;
    jmp5(b, 0xE8, site, (DWORD)stub);
    put(s, b, 5);
}

/* Runs once, from entry_stub, after the loader resolved the IAT and before the game's own code. */
void patch_all(void) {
    DWORD f;
    dbg("entry stub reached, patch_all", 0);
    put(entry_addr, entry_bytes, 5);
    if (*(DWORD *)IAT_GETTICKCOUNT - BASE < IMG_SIZE || *(DWORD *)IAT_GETCURSORPOS - BASE < IMG_SIZE) ExitProcess(6);
    seed_sum = env_num("BH_PROBE_SEED");
    if (!seed_sum) seed_sum = 640; /* x=320, y=320 */
    tick_max = env_num("BH_PROBE_TICKS");
    if (!tick_max) tick_max = 300;
    level_n = env_num("BH_PROBE_LEVEL");

    out_h = open_out("\\ticks.bin");
    if (out_h == INVALID_HANDLE_VALUE) ExitProcess(8);
    {
        DWORD w = 0, hdr[7] = { 0x54324842 /* "BH2T" */, 1, ENT_STRIDE, ENT_N, STATE_STRIDE, ENT_N, seed_sum };
        WriteFile(out_h, hdr, sizeof hdr, &w, 0);
    }

    f = (DWORD)fake_tick;
    put((void *)IAT_GETTICKCOUNT, &f, 4);
    f = (DWORD)fake_cursor;
    put((void *)IAT_GETCURSORPOS, &f, 4);
    patch_call(HOOK_TICK, TICK_TARGET, tick_stub, &orig_tick);
    if (level_n) patch_call(HOOK_LEVEL, LEVEL_TARGET, level_stub, &orig_level);
    dbg("patch_all done, IAT GetTickCount/GetCursorPos set", 0);
}

__asm__(
    ".globl _tick_stub\n_tick_stub:\n"
    " pushfl\n pushal\n call _tick_record\n popal\n popfl\n jmp *_orig_tick\n"
    ".globl _level_stub\n_level_stub:\n"
    " pushfl\n pushal\n call _level_set\n popal\n popfl\n jmp *_orig_level\n"
    ".globl _entry_stub\n_entry_stub:\n"
    " pushfl\n pushal\n call _patch_all\n popal\n popfl\n jmp *_entry_addr\n");

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    char path[512];
    static const char name[] = "\\probe-loaded.txt";
    static const char msg[] = "loaded\r\n";
    DWORD n, w = 0;
    BYTE *img;
    (void)inst; (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return 1;
    n = GetEnvironmentVariableA("BH_PROBE_OUT", path, 480);
    if (n == 0 || n >= 480) return 1;
    for (DWORD i = 0; i < sizeof name; i++) path[n + i] = name[i];
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (h != INVALID_HANDLE_VALUE) {
        WriteFile(h, msg, sizeof msg - 1, &w, 0);
        CloseHandle(h);
    }

#ifdef PROBE_DEBUG
    log_h = open_out("\\probe.log");
    dbg("DllMain attach", 0);
#endif
    img = (BYTE *)GetModuleHandleA(0);
    if ((DWORD)img != BASE) ExitProcess(5); /* addresses above assume the preferred base */
    entry_addr = img + *(DWORD *)(img + *(DWORD *)(img + 0x3C) + 0x28); /* AddressOfEntryPoint */
    for (DWORD i = 0; i < 5; i++) entry_bytes[i] = ((BYTE *)entry_addr)[i];
    {
        BYTE b[5];
        jmp5(b, 0xE9, (DWORD)entry_addr, (DWORD)entry_stub);
        put(entry_addr, b, 5);
    }
    return 1;
}
