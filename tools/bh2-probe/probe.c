#include "win.h"

/* Injected into BH2.exe by launch.exe. Addresses are the original image's virtual addresses (base 0x400000, checked at attach). */
#define BASE 0x400000u
#define IMG_SIZE 0x100000u
#define IAT_GETTICKCOUNT 0x47B218u
#define IAT_GETMESSAGEA  0x47B274u
#define IAT_PEEKMESSAGEA 0x47B27Cu
#define IAT_GETCURSORPOS 0x47B288u
#define HOOK_TICK 0x40206Bu   /* CALL 0x4050F1: last call of the once-per-tick chain */
#define TICK_TARGET 0x4050F1u
#define HOOK_LEVEL 0x40130Au  /* CALL 0x429201: level loader in WinMain, before the message pump */
#define LEVEL_TARGET 0x429201u
#define HOOK_SOUND_INIT 0x401321u /* CALL 0x42AC3C: sound_init_and_load_wavs */
#define SOUND_INIT_TARGET 0x42AC3Cu
#define SOUND_BUFS 0x45FB20u
#define SOUND_SLOTS 67
#define SOUND_MAGIC 0x53324842u /* "BH2S" */
#define SOUND_VERSION 1u
#define SOUND_OP_PLAY 1u
#define SOUND_OP_SETVOL 2u
#define SOUND_OP_STOP 3u
#define LEVEL_VAR 0x43B040u   /* level number, read from BeachheadIn by 0x429058 */
#define RNG_STATE 0x43B924u
#define RAND_FN 0x430230u     /* rand(): first instruction mov eax,[0x43B924] is 5 bytes, so it can be hooked; 0x430235 is the next one */
#define RAND_CONT 0x430235u
#define TRACE_VERSION 2u      /* v1 = no rand-caller block (BH_PROBE_TRACE_VERSION=1); layout in tools/trace/layout.mjs */
#define RAND_SLOTS 128        /* = RAND_CALLER_SLOTS in layout.mjs */
#define ENT_TAB 0x44ABE0u
#define ENT_N 650
#define ENT_STRIDE 132
#define STATE_TAB 0x463160u
#define STATE_STRIDE 124
#define POOL_BULLETS 0x462260u
#define POOL_SHELLS  0x476E00u
#define POOL_FLASH   0x477740u
#define POOL_FLARES  0x477480u
#define POOL_SMOKE   0x449700u
#define POOL_GRENADES 0x462EE0u /* 8 x 40 B, flight pass 0x41cf75; row +0 active (==1), +0x0C..+0x14 pos, +0x18..+0x20 vel */
#define EXTRA_VERSION 2u      /* v1 = no grenade rows (8 + record layout in tools/trace/p9/lib.mjs openExtra) */

typedef struct { short dx, dy; BYTE lbutton, key, flags, pad; } InputTick;
typedef struct { DWORD tick, addr, val; } InputPoke;

typedef struct { DWORD tick; int slot; DWORD op, flags; int volume; DWORD caller; } SoundRec;
typedef struct { DWORD *vtbl; DWORD play, setvol, stop; } SoundVtbl;
typedef DWORD (WINAPI *DsPlayFn)(void *, DWORD, DWORD, DWORD);
typedef DWORD (WINAPI *DsSetVolFn)(void *, int);
typedef DWORD (WINAPI *DsStopFn)(void *);

/* Entry hook: the loader resolves the IAT before it calls the entry point, so patch_all runs after the IAT holds final values
   (checked there). DllMain only replaces the first 5 bytes of the entry with a jump to entry_stub; patch_all restores them. */
void *entry_addr;
void *orig_tick, *orig_level, *orig_sound_init;
void *rand_cont = (void *)RAND_CONT;
DWORD rand_n, rand_calls[RAND_SLOTS];   /* return addresses of the rand() calls since the last tick record; rand_stub fills them */
extern char tick_stub[], level_stub[], sound_init_stub[], entry_stub[], rand_stub[]; /* asm stubs below */
static DWORD trace_version = TRACE_VERSION;
static BYTE entry_bytes[5];
static DWORD tick_calls, cursor_calls, seed_sum, tick_n, tick_max, level_n;
static int shot_tick = -1;
static HANDLE out_h, extra_h, sound_h = INVALID_HANDLE_VALUE;
static int sound_vol[SOUND_SLOTS];
static SoundVtbl sound_vtbls[16];
static DWORD n_sound_vtbls;
static InputTick *in_ticks;
static InputPoke *in_pokes;
static DWORD in_n_ticks, in_n_pokes;
static BYTE prev_lbutton, pending_key;
static DWORD last_key_tick = 0xFFFFFFFFu;
/* flags bit 0x01 on a key row: after the key is delivered the game is paused and the tick stays put, so the probe
   waits PAUSE_HOLD_MS wall-clock ms and presses the key again (the unpause). Ticks cannot drive this: a paused game records nothing. */
#define INPUT_HOLD 0x01u
#define PAUSE_HOLD_MS 3000
static BYTE hold_next;
typedef BOOL (WINAPI *PeekMsgFn)(MSG *, void *, DWORD, DWORD, DWORD);
typedef BOOL (WINAPI *GetMsgFn)(MSG *, void *, DWORD, DWORD);
static PeekMsgFn orig_peek;
static GetMsgFn orig_get;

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
static DWORD out_path(const char *leaf, char *path) {
    DWORD n = GetEnvironmentVariableA("BH_PROBE_OUT", path, 480), i = 0;
    if (n == 0 || n >= 480) return 0;
    for (; leaf[i] && n + i < 511; i++) path[n + i] = leaf[i];
    path[n + i] = 0;
    return 1;
}

static HANDLE open_out(const char *leaf) {
    char path[512];
    if (!out_path(leaf, path)) ExitProcess(8);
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

static void apply_pokes(DWORD t) {
    for (DWORD i = 0; i < in_n_pokes; i++) {
        if (in_pokes[i].tick == t) put((void *)in_pokes[i].addr, &in_pokes[i].val, 4);
    }
}

static void load_input(void) {
    char path[512];
    DWORD n = GetEnvironmentVariableA("BH_PROBE_INPUT", path, sizeof path - 1), hdr[3], rd = 0;
    if (n == 0 || n >= sizeof path - 1) return;
    HANDLE h = CreateFileA(path, GENERIC_READ, 1, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) ExitProcess(9);
    if (!ReadFile(h, hdr, sizeof hdr, &rd, 0) || rd != sizeof hdr || hdr[0] != 0x49324842u /* "BH2I" */) ExitProcess(9);
    in_n_ticks = hdr[1];
    in_n_pokes = hdr[2];
    DWORD bytes = in_n_ticks * sizeof(InputTick) + in_n_pokes * sizeof(InputPoke);
    if (bytes) {
        BYTE *mem = VirtualAlloc(0, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!mem || !ReadFile(h, mem, bytes, &rd, 0) || rd != bytes) ExitProcess(9);
        in_ticks = (InputTick *)mem;
        in_pokes = (InputPoke *)(mem + in_n_ticks * sizeof(InputTick));
    }
    CloseHandle(h);
}

static BOOL WINAPI fake_cursor(POINT *p) {
    if (cursor_calls++ == 0) { p->x = seed_sum / 2; p->y = seed_sum - p->x; } /* first call: srand seed at 0x40115C */
    else if (in_ticks && tick_n < in_n_ticks) {
        p->x = 320 + in_ticks[tick_n].dx;
        p->y = 240 + in_ticks[tick_n].dy;
    } else { p->x = 320; p->y = 240; }
    if (cursor_calls <= 3 || cursor_calls % 100 == 0) dbg("GetCursorPos calls", cursor_calls);
    return 1;
}

static BOOL WINAPI fake_peek_msg(MSG *m, void *w, DWORD mn, DWORD mx, DWORD rm) {
    if (!in_ticks || tick_n >= in_n_ticks) return orig_peek(m, w, mn, mx, rm);
    InputTick *it = &in_ticks[tick_n];
    if (hold_next) {   /* the held key has been dispatched: wait, then unpause with the same key */
        hold_next = 0;
        Sleep(PAUSE_HOLD_MS);
        it->flags &= ~INPUT_HOLD;
        last_key_tick = 0xFFFFFFFFu;
    }
    m->hwnd = w; m->lParam = 0; m->time = 29 * tick_calls; m->pt.x = 320 + it->dx; m->pt.y = 240 + it->dy;
    if (it->lbutton != prev_lbutton) {
        prev_lbutton = it->lbutton;
        m->message = it->lbutton ? 0x0201u /* WM_LBUTTONDOWN */ : 0x0202u /* WM_LBUTTONUP */;
        m->wParam = it->lbutton ? 1u : 0u;
        return 1;
    }
    if (pending_key) {
        m->hwnd = w; m->message = 0x0102u; /* WM_CHAR */
        m->wParam = pending_key; m->lParam = 0;
        pending_key = 0;
        if (it->flags & INPUT_HOLD) hold_next = 1;
        return 1;
    }
    if (it->key && last_key_tick != tick_n) {
        last_key_tick = tick_n;
        pending_key = it->key;
        m->message = 0x0100u; /* WM_KEYDOWN */
        m->wParam = it->key;
        return 1;
    }
    m->message = 0; m->wParam = 0;
    return 0;
}

static BOOL WINAPI fake_get_msg(MSG *m, void *w, DWORD mn, DWORD mx) {
    if (!in_ticks || tick_n >= in_n_ticks) return orig_get(m, w, mn, mx);
    if (pending_key) {
        m->hwnd = w; m->message = 0x0102u; /* WM_CHAR */
        m->wParam = pending_key; m->lParam = 0;
        pending_key = 0;
        if (in_ticks[tick_n].flags & INPUT_HOLD) hold_next = 1;
        return 1;
    }
    return 0;
}

static void finish(void) {
    DWORD w = 0, c[2] = { tick_calls, cursor_calls };
    HANDLE h = open_out("\\counts.bin");
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, c, sizeof c, &w, 0); CloseHandle(h); }
    CloseHandle(out_h);
    if (extra_h != INVALID_HANDLE_VALUE) CloseHandle(extra_h);
    if (sound_h != INVALID_HANDLE_VALUE) CloseHandle(sound_h);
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
    if (trace_version >= 2) {
        WriteFile(out_h, &rand_n, sizeof rand_n, &w, 0);   /* may exceed RAND_SLOTS: the list is then cut */
        WriteFile(out_h, rand_calls, sizeof rand_calls, &w, 0);
        rand_n = 0;
        for (DWORD i = 0; i < RAND_SLOTS; i++) rand_calls[i] = 0;
    }
    if (extra_h != INVALID_HANDLE_VALUE) {
        DWORD g[14] = {
            tick_n, *(DWORD *)RNG_STATE,
            *(DWORD *)0x46224Cu, /* ammo_bullets */
            *(DWORD *)0x4630A8u, /* ammo_shells */
            *(DWORD *)0x44A9C4u, /* ammo_missiles */
            *(DWORD *)0x463050u, /* ammo_flares */
            *(DWORD *)0x476F84u, /* ammo_pistol_clip */
            *(DWORD *)0x479024u, /* player_shield */
            *(DWORD *)0x462250u, /* enemy_remaining (f32 bits) */
            *(DWORD *)0x4478F0u, /* weapon_mode */
            *(DWORD *)0x45FC34u, /* altgun_mode */
            *(DWORD *)0x462240u, /* daytime_flag */
            *(DWORD *)0x4478DCu, /* lbutton_latch */
            *(DWORD *)0x447D24u  /* level-end / death countdown */
        };
        WriteFile(extra_h, g, sizeof g, &w, 0);
        WriteFile(extra_h, (void *)POOL_BULLETS, 80 * 40, &w, 0);
        WriteFile(extra_h, (void *)POOL_SHELLS, 6 * 40, &w, 0);
        WriteFile(extra_h, (void *)POOL_FLASH, 32 * 40, &w, 0);
        WriteFile(extra_h, (void *)POOL_FLARES, 4 * 40, &w, 0);
        WriteFile(extra_h, (void *)POOL_SMOKE, 120 * 40, &w, 0);
        WriteFile(extra_h, (void *)POOL_GRENADES, 8 * 40, &w, 0);   /* v2 section */
    }
    if (shot_tick >= 0 && tick_n == (DWORD)shot_tick) {
        char done_path[512];
        HANDLE rh = open_out("\\shot.ready");
        if (rh != INVALID_HANDLE_VALUE) CloseHandle(rh);
        dbg("shot.ready at tick", tick_n);
        if (out_path("\\shot.done", done_path)) {
            for (DWORD i = 0; i < 6000; i++) {
                HANDLE dh = CreateFileA(done_path, GENERIC_READ, 1, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
                if (dh != INVALID_HANDLE_VALUE) { CloseHandle(dh); break; }
                Sleep(20);
            }
        }
    }
    if (++tick_n >= tick_max) finish();
    apply_pokes(tick_n);
}

/* Called by level_stub before the game's 0x429201. */
void level_set(void) {
    *(DWORD *)LEVEL_VAR = level_n;
    apply_pokes(0);
    dbg("level stub, level", level_n);
}

static int sound_slot(void *self) {
    void **bufs = (void **)SOUND_BUFS;
    for (int i = 0; i < SOUND_SLOTS; i++) if (bufs[i] == self) return i;
    return -1;
}

static SoundVtbl *sound_find_vtbl(void *self) {
    if (!self) return 0;
    DWORD *v = *(DWORD **)self;
    for (DWORD i = 0; i < n_sound_vtbls; i++) if (sound_vtbls[i].vtbl == v) return &sound_vtbls[i];
    return 0;
}

static void sound_log(DWORD op, int slot, DWORD flags, int vol, DWORD caller) {
    if (sound_h == INVALID_HANDLE_VALUE || slot < 0) return;
    SoundRec r = { tick_n, slot, op, flags, vol, caller };
    DWORD w = 0;
    WriteFile(sound_h, &r, sizeof r, &w, 0);
}

static DWORD WINAPI hook_ds_play(void *self, DWORD r1, DWORD r2, DWORD flags) {
    DWORD caller = (DWORD)__builtin_return_address(0);
    int slot = sound_slot(self);
    if (slot >= 0) sound_log(SOUND_OP_PLAY, slot, flags, sound_vol[slot], caller);
    SoundVtbl *v = sound_find_vtbl(self);
    return v ? ((DsPlayFn)v->play)(self, r1, r2, flags) : 0;
}

static DWORD WINAPI hook_ds_setvol(void *self, int vol) {
    DWORD caller = (DWORD)__builtin_return_address(0);
    int slot = sound_slot(self);
    if (slot >= 0) {
        sound_vol[slot] = vol;
        sound_log(SOUND_OP_SETVOL, slot, 0, vol, caller);
    }
    SoundVtbl *v = sound_find_vtbl(self);
    return v ? ((DsSetVolFn)v->setvol)(self, vol) : 0;
}

static DWORD WINAPI hook_ds_stop(void *self) {
    DWORD caller = (DWORD)__builtin_return_address(0);
    int slot = sound_slot(self);
    if (slot >= 0) sound_log(SOUND_OP_STOP, slot, 0, sound_vol[slot], caller);
    SoundVtbl *v = sound_find_vtbl(self);
    return v ? ((DsStopFn)v->stop)(self) : 0;
}

/* Called by sound_init_stub right after 0x42AC3C populates 0x45FB20..0x45FC28. */
void sound_hook_vtbls(void) {
    void **bufs = (void **)SOUND_BUFS;
    sound_vol[63] = -1500; sound_vol[64] = -500; sound_vol[65] = -1500; sound_vol[66] = -500;
    for (int i = 0; i < SOUND_SLOTS; i++) {
        void *b = bufs[i];
        if (!b) continue;
        DWORD *v = *(DWORD **)b;
        if (!v || sound_find_vtbl(b) || n_sound_vtbls >= 16) continue;
        SoundVtbl *h = &sound_vtbls[n_sound_vtbls++];
        h->vtbl = v;
        h->play = v[12]; h->setvol = v[15]; h->stop = v[18];
        DWORD p = (DWORD)hook_ds_play, sv = (DWORD)hook_ds_setvol, st = (DWORD)hook_ds_stop;
        put(&v[12], &p, 4);
        put(&v[15], &sv, 4);
        put(&v[18], &st, 4);
    }
    dbg("sound vtables hooked", n_sound_vtbls);
}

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
    f = env_num("BH_PROBE_TRACE_VERSION");
    if (f == 1) trace_version = 1;
    {
        char sb[32];
        if (GetEnvironmentVariableA("BH_PROBE_SHOT_TICK", sb, sizeof sb) > 0) shot_tick = (int)env_num("BH_PROBE_SHOT_TICK");
    }

    load_input();
    out_h = open_out("\\ticks.bin");
    if (out_h == INVALID_HANDLE_VALUE) ExitProcess(8);
    {
        DWORD w = 0, hdr[7] = { 0x54324842 /* "BH2T" */, trace_version, ENT_STRIDE, ENT_N, STATE_STRIDE, ENT_N, seed_sum };
        WriteFile(out_h, hdr, sizeof hdr, &w, 0);
    }
    extra_h = open_out("\\extra.bin");
    if (extra_h != INVALID_HANDLE_VALUE) {
        DWORD w = 0, ehdr[2] = { 0x58324842 /* "BH2X" */, EXTRA_VERSION };
        WriteFile(extra_h, ehdr, sizeof ehdr, &w, 0);
    }
    sound_h = open_out("\\sound.bin");
    if (sound_h != INVALID_HANDLE_VALUE) {
        DWORD w = 0, shdr[2] = { SOUND_MAGIC, SOUND_VERSION };
        WriteFile(sound_h, shdr, sizeof shdr, &w, 0);
    }

    f = (DWORD)fake_tick;
    put((void *)IAT_GETTICKCOUNT, &f, 4);
    f = (DWORD)fake_cursor;
    put((void *)IAT_GETCURSORPOS, &f, 4);
    orig_peek = (PeekMsgFn)(*(DWORD *)IAT_PEEKMESSAGEA);
    orig_get = (GetMsgFn)(*(DWORD *)IAT_GETMESSAGEA);
    if (in_ticks) {
        f = (DWORD)fake_peek_msg;
        put((void *)IAT_PEEKMESSAGEA, &f, 4);
        f = (DWORD)fake_get_msg;
        put((void *)IAT_GETMESSAGEA, &f, 4);
    }
    patch_call(HOOK_TICK, TICK_TARGET, tick_stub, &orig_tick);
    if (level_n) patch_call(HOOK_LEVEL, LEVEL_TARGET, level_stub, &orig_level);
    patch_call(HOOK_SOUND_INIT, SOUND_INIT_TARGET, sound_init_stub, &orig_sound_init);
    if (trace_version >= 2) {   /* rand() entry: replace its first instruction by a jump to rand_stub, which runs it and continues at RAND_CONT */
        BYTE *r = (BYTE *)RAND_FN, b[5];
        if (r[0] != 0xA1 || *(DWORD *)(r + 1) != RNG_STATE) ExitProcess(7);
        jmp5(b, 0xE9, RAND_FN, (DWORD)rand_stub);
        put(r, b, 5);
    }
    dbg("patch_all done, IAT GetTickCount/GetCursorPos set", 0);
}

__asm__(
    ".globl _tick_stub\n_tick_stub:\n"
    " pushfl\n pushal\n call _tick_record\n popal\n popfl\n jmp *_orig_tick\n"
    ".globl _level_stub\n_level_stub:\n"
    " pushfl\n pushal\n call _level_set\n popal\n popfl\n jmp *_orig_level\n"
    ".globl _sound_init_stub\n_sound_init_stub:\n"
    " call *_orig_sound_init\n pushfl\n pushal\n call _sound_hook_vtbls\n popal\n popfl\n ret\n"
    /* the 128 below is RAND_SLOTS */
    ".globl _rand_stub\n_rand_stub:\n"
    " pushfl\n pushl %ecx\n pushl %eax\n movl _rand_n, %ecx\n cmpl $128, %ecx\n jae 1f\n"
    " movl 12(%esp), %eax\n movl %eax, _rand_calls(,%ecx,4)\n"
    "1: incl _rand_n\n popl %eax\n popl %ecx\n popfl\n movl 0x43B924, %eax\n jmp *_rand_cont\n"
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
