/* Host OS differences, kept in one place. Linux is the reference platform; on Windows (MinGW-w64,
 * UCRT64) the few POSIX pieces the runtime uses are mapped to Win32 here and in platform.c. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>

/* per-user data directory (saves, mods): ~/.local/share/mss-recomp, or %APPDATA%\mss-recomp */
const char *plat_data_dir(void);

/* folder holding the running executable, '/'-separated, no trailing slash */
const char *plat_exe_dir(void);

/* is there a desktop to open a window on (Linux: X11 / Wayland session; Windows: always) */
int plat_has_display(void);

/* shared libraries (SDL2, mods) */
void *plat_dlopen(const char *name);
void *plat_dlsym(void *lib, const char *sym);
const char *plat_dlerror(void);
#ifdef _WIN32
#define PLAT_SDL2_LIB "SDL2.dll"
#define PLAT_MOD_EXT ".dll"
#define PLAT_PATH_SEP ";"
#else
#define PLAT_SDL2_LIB "libSDL2-2.0.so.0"
#define PLAT_MOD_EXT ".so"
#define PLAT_PATH_SEP ":"
#endif

/* rename, replacing an existing destination (POSIX rename semantics; Windows rename() refuses) */
int plat_rename(const char *from, const char *to);
void plat_mkdirs(const char *path);                       /* a folder and its parents */
void plat_copy_tree(const char *from, const char *to);    /* a folder and everything in it (existing files kept) */

/* read `n` bytes at `off` of a read-only file opened with plat_open_ro; returns bytes read or -1 */
intptr_t plat_open_ro(const char *path);   /* -1 on failure */
long long plat_pread(intptr_t fd, void *buf, size_t n, unsigned long long off);

/* seconds east of UTC for local time at `t` (struct tm's tm_gmtoff, which Windows lacks) */
long plat_gmtoff(time_t t);

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(p, mode) _mkdir(p)
static inline struct tm *localtime_r(const time_t *t, struct tm *out) { return localtime_s(out, t) ? NULL : out; }
#define popen _popen
#define pclose _pclose
#endif
