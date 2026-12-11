/* Double-clicking CarnageHeartEXA-PC.exe in Explorer (portable.h, portable_detach_console):
 * Windows gives a console program a console window of its own. When nobody else shares
 * that console (no PowerShell, cmd or run.bat behind it), the port lets it go, so only
 * the game's window stays on screen, and the log goes to data/log.txt instead. */
#include "portable.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static FILE *g_log;

static void SDLCALL log_to_file(void *userdata, int category, SDL_LogPriority priority, const char *message)
{
    (void)userdata;
    (void)category;
    (void)priority;
    if (g_log) {
        fprintf(g_log, "%s\n", message);
        fflush(g_log);
    }
}

bool portable_detach_console(void)
{
    DWORD ids[2];
    if (GetConsoleProcessList(ids, 2) != 1) /* a shell or run.bat shares it: keep it */
        return false;
    char path[1100];
    portable_data_path("log.txt", path, sizeof path);
    FreeConsole();
    g_log = fopen(path, "w");
    if (g_log) {
        /* printf and fprintf(stderr) from the rest of the port go to the same file. */
        fflush(stdout);
        fflush(stderr);
        freopen(path, "a", stdout);
        freopen(path, "a", stderr);
        setvbuf(stdout, NULL, _IONBF, 0);
        setvbuf(stderr, NULL, _IONBF, 0);
        SDL_SetLogOutputFunction(log_to_file, NULL);
        SDL_Log("[pc] started from Explorer: the console window is closed, the log is %s", path);
    }
    return true;
}
#else
bool portable_detach_console(void) { return false; }
#endif
