/* The port is a portable install: everything it writes (settings.ini, controls.ini,
 * the saves) goes into a "data" folder beside the executable, so the whole port can
 * live on a USB drive and be moved between computers (docs/mod-features/portable-install.md).
 *
 *   CarnageHeartEXA-PC.exe
 *   data/settings.ini
 *   data/controls.ini
 *   data/saves/...
 *   disc/PSP_GAME/...   (optional: the game files, used when no other folder is set)
 *
 * Paths in settings.ini may be relative: they are read relative to the executable's
 * folder, not the current folder. On Windows a path starting with "\" is on the
 * executable's own drive, whatever its letter is on this computer.
 *
 * CHEXA_DATA names another data folder; CHEXA_SETTINGS and CHEXA_CONTROLS still name
 * single files. If the data folder can't be made (a read-only folder), the old
 * per-user folder is used instead and the log says so. */
#ifndef PLATFORM_PORTABLE_H
#define PLATFORM_PORTABLE_H

#include <stdbool.h>
#include <stddef.h>

/* The executable's folder, ending in a separator ("./" if SDL can't tell). */
const char *portable_base_dir(void);
/* The data folder, ending in a separator; made on the first call. */
const char *portable_data_dir(void);
/* `name` inside the data folder. Returns `buf`. */
char *portable_data_path(const char *name, char *buf, size_t size);

/* A path from settings.ini as a usable path: absolute ones unchanged, others joined
 * to the executable's folder (Windows: "\x" goes on the executable's drive). */
char *portable_resolve(const char *path, char *buf, size_t size);
/* The inverse, for storing a picked folder: under the executable's folder it becomes
 * relative ("disc"), on the same Windows drive it loses its letter ("\psp\chexa"),
 * anything else stays absolute. */
char *portable_shorten(const char *path, char *buf, size_t size);

/* The same with the base folder given, and Windows' rules or POSIX's: for the tests. */
char *portable_resolve_in(const char *base, bool windows, const char *path, char *buf, size_t size);
char *portable_shorten_in(const char *base, bool windows, const char *path, char *buf, size_t size);

/* Windows only: when the data folder was made by this run and the old per-user folder
 * (%APPDATA%\chexa-pc) exists, copies its settings.ini, controls.ini and saves into
 * the data folder once. The old folder is left as it is. Skipped when CHEXA_DATA,
 * CHEXA_SETTINGS or CHEXA_CONTROLS is set (tests). Returns the number of files copied. */
int portable_migrate_old_data(void);
/* What it copies: settings.ini, controls.ini and saves/ from `old_dir` into `new_dir`
 * (both ending in a separator), never over a file `new_dir` has. File count. */
int portable_copy_old_data(const char *old_dir, const char *new_dir);

/* Windows: when CarnageHeartEXA-PC.exe was double-clicked (its console window is its own), closes
 * that console and sends the log to data/log.txt. True if it did. Elsewhere false. */
bool portable_detach_console(void);

/* The disc folder beside the executable ("<exe folder>/disc") if it holds PSP_GAME,
 * else NULL. */
const char *portable_disc_dir(void);

#endif
