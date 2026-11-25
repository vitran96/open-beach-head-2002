/* Hand-declared Win32 subset: no SDK headers. Links kernel32 only (see kernel32.def). */
typedef void *HANDLE; typedef void *HINSTANCE; typedef void *LPVOID; typedef const void *LPCVOID;
typedef unsigned long DWORD; typedef int BOOL; typedef char *LPSTR; typedef const char *LPCSTR;
typedef unsigned short WORD; typedef unsigned char BYTE; typedef unsigned int SIZE_T;
#define WINAPI __stdcall
#define DLL_PROCESS_ATTACH 1
#define GENERIC_WRITE 0x40000000
#define GENERIC_READ  0x80000000u
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define FILE_ATTRIBUTE_NORMAL 0x80
#define CREATE_SUSPENDED 0x4
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define PAGE_READWRITE 4
#define PAGE_EXECUTE_READWRITE 0x40
#define INFINITE 0xFFFFFFFFu
#define STD_ERROR_HANDLE ((DWORD)-12)
#define INVALID_HANDLE_VALUE ((HANDLE)(long)-1)

typedef struct {
    DWORD cb; LPSTR lpReserved, lpDesktop, lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD wShowWindow, cbReserved2; BYTE *lpReserved2; HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOA;
typedef struct { HANDLE hProcess, hThread; DWORD dwProcessId, dwThreadId; } PROCESS_INFORMATION;
typedef struct { long x, y; } POINT;
typedef struct { void *hwnd; DWORD message; DWORD wParam; long lParam; DWORD time; POINT pt; } MSG;

__declspec(dllimport) HANDLE WINAPI CreateFileA(LPCSTR, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE, LPCVOID, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL WINAPI ReadFile(HANDLE, LPVOID, DWORD, DWORD *, void *);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE);
__declspec(dllimport) void WINAPI ExitProcess(unsigned int);
__declspec(dllimport) DWORD WINAPI GetEnvironmentVariableA(LPCSTR, LPSTR, DWORD);
__declspec(dllimport) LPSTR WINAPI GetCommandLineA(void);
__declspec(dllimport) HANDLE WINAPI GetStdHandle(DWORD);
__declspec(dllimport) HANDLE WINAPI GetModuleHandleA(LPCSTR);
__declspec(dllimport) void *WINAPI GetProcAddress(HANDLE, LPCSTR);
__declspec(dllimport) void *WINAPI VirtualAlloc(LPVOID, SIZE_T, DWORD, DWORD);
__declspec(dllimport) void *WINAPI VirtualAllocEx(HANDLE, LPVOID, SIZE_T, DWORD, DWORD);
__declspec(dllimport) BOOL WINAPI WriteProcessMemory(HANDLE, LPVOID, LPCVOID, SIZE_T, SIZE_T *);
__declspec(dllimport) HANDLE WINAPI CreateRemoteThread(HANDLE, void *, SIZE_T, void *, LPVOID, DWORD, DWORD *);
__declspec(dllimport) BOOL WINAPI GetExitCodeThread(HANDLE, DWORD *);
__declspec(dllimport) BOOL WINAPI GetExitCodeProcess(HANDLE, DWORD *);
__declspec(dllimport) BOOL WINAPI TerminateProcess(HANDLE, unsigned int);
__declspec(dllimport) DWORD WINAPI ResumeThread(HANDLE);
__declspec(dllimport) DWORD WINAPI WaitForSingleObject(HANDLE, DWORD);
__declspec(dllimport) DWORD WINAPI GetTickCount(void);
__declspec(dllimport) void WINAPI Sleep(DWORD);
__declspec(dllimport) BOOL WINAPI VirtualProtect(LPVOID, SIZE_T, DWORD, DWORD *);
__declspec(dllimport) BOOL WINAPI CreateProcessA(LPCSTR, LPSTR, void *, void *, BOOL, DWORD, LPVOID, LPCSTR, STARTUPINFOA *, PROCESS_INFORMATION *);
