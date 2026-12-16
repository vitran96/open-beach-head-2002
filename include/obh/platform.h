/* Per-OS helpers (SPEC-PLAT-001..005). The only API that may differ between OSes.
   Returned strings are static buffers (not thread-safe); NULL on failure. Directories are created. */
#ifndef OBH_PLATFORM_H
#define OBH_PLATFORM_H
#include <stddef.h>

/* Settings dir. $BH_CONFIG_DIR overrides; else Linux $XDG_CONFIG_HOME|~/.config + /obh,
   Windows %APPDATA%\obh, macOS ~/Library/Application Support/obh. */
const char *obh_platform_config_dir(void);
/* Save-game dir. $BH_SAVE_DIR overrides; else Linux $XDG_DATA_HOME|~/.local/share + /obh,
   Windows %LOCALAPPDATA%\obh, macOS ~/Library/Application Support/obh. */
const char *obh_platform_save_dir(void);
/* Directory holding the running executable (no trailing slash), or NULL. */
const char *obh_platform_exe_dir(void);
/* Append "/<comp>" to path (in place, capacity n), matching an existing entry of the directory
   case-insensitively (exact match first). 0 = entry exists, path updated; <0 = not found/too long. */
int obh_platform_find_ci(char *path, size_t n, const char *comp, size_t clen);

/* Web only (src/platform/web.c): 1 once after the browser left pointer lock (browser Esc), then 0 until it happens again. */
int obh_platform_pointer_lost(void);
void obh_platform_pointer_mode(int playing);

/* Control socket (SPEC-DEBUG-020..022): one AF_UNIX listener, one client at a time, non-blocking. Windows: unsupported.
   open: creates the parent dir (0700) and the socket (0600); a stale socket at path is replaced, any other file is refused.
         0 = ok, <0 = error (message on stderr). */
int obh_ctl_open(const char *path);
/* Next complete request line (newline stripped, NUL-terminated) into line[cap]. >0 = its length; 0 = nothing yet.
   A second client gets {"ok":false,"error":"busy"} and is closed; a line over 65536 bytes (or cap) gets an error reply and drops the client. */
int obh_ctl_poll(char *line, size_t cap);
/* Write n bytes to the client (waits up to 1 s if its buffer is full). 0 = ok, -1 = no client or error. */
int obh_ctl_send(const char *buf, size_t n);
int obh_ctl_connected(void);                     /* a client is attached (the control channel serves one at a time) */
/* Close client and listener and unlink the socket. Safe to call when not open. */
void obh_ctl_close(void);

#endif
