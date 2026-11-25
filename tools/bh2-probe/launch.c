#include "win.h"

/* Usage: launch.exe <exe-win-path> <dll-win-path>. Both are full Windows paths (Z:\... under Wine). */
static char args[2048], dir[1024];
static STARTUPINFOA si;
static PROCESS_INFORMATION pi;

static void say(const char *s) {
    DWORD n = 0, w = 0;
    while (s[n]) n++;
    WriteFile(GetStdHandle(STD_ERROR_HANDLE), s, n, &w, 0);
}

/* Splits in place on spaces; a "quoted" token may hold spaces. */
static int split_args(char *s, char **v, int max) {
    int n = 0;
    while (n < max) {
        while (*s == ' ') s++;
        if (!*s) break;
        if (*s == '"') { v[n++] = ++s; while (*s && *s != '"') s++; }
        else { v[n++] = s; while (*s && *s != ' ') s++; }
        if (*s) *s++ = 0;
    }
    return n;
}

void launch_start(void) {
    char *v[4];
    const char *cl = GetCommandLineA();
    DWORD i = 0;
    while (cl[i] && i < sizeof args - 1) { args[i] = cl[i]; i++; }
    if (split_args(args, v, 4) != 3) {
        say("usage: launch.exe <exe-win-path> <dll-win-path>\r\n");
        ExitProcess(1);
    }

    DWORD cut = 0;
    for (DWORD k = 0; v[1][k] && k < sizeof dir - 1; k++) {
        dir[k] = v[1][k];
        if (v[1][k] == '\\') cut = k;
    }
    dir[cut] = 0;

    si.cb = sizeof si;
    if (!CreateProcessA(v[1], 0, 0, 0, 0, CREATE_SUSPENDED, 0, cut ? dir : 0, &si, &pi)) {
        say("CreateProcess failed\r\n");
        ExitProcess(2);
    }

    DWORD n = 0;
    while (v[2][n]) n++;
    n++; /* include NUL */
    void *remote = VirtualAllocEx(pi.hProcess, 0, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote || !WriteProcessMemory(pi.hProcess, remote, v[2], n, 0)) ExitProcess(3);

    Sleep(2000); // EXPERIMENT
    void *load = GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA");
    HANDLE th = CreateRemoteThread(pi.hProcess, 0, 0, load, remote, 0, 0);
    if (!th) ExitProcess(4);
    WaitForSingleObject(th, INFINITE);
    DWORD loaded = 0;
    GetExitCodeThread(th, &loaded);
    if (!loaded) { /* LoadLibraryA returned NULL: do not run the game without the probe */
        say("LoadLibraryA in target failed\r\n");
        TerminateProcess(pi.hProcess, 4);
        ExitProcess(4);
    }

    ResumeThread(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    ExitProcess(code);
}
