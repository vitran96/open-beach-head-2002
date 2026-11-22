/* POSIX names for the few filesystem/env calls the tests use, so they build on MinGW/MSVC too. */
#ifndef OBH_TEST_COMPAT_H
#define OBH_TEST_COMPAT_H
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#include <stdlib.h>
#define mkdir(p, m) _mkdir(p)
#define rmdir _rmdir
#define unlink _unlink
#define getpid _getpid
#define setenv(k, v, o) _putenv_s(k, v)
#define unsetenv(k) _putenv_s(k, "")
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#endif
