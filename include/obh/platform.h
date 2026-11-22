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

#endif
