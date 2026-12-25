/* PC entry point. Opens the window and either runs an empty frame loop or, with
 * --startup, the game's own start-up code (src/game/startup.c) on a PSP thread while
 * this thread handles window events.
 *
 * Options:
 *   --disc DIR        the game's files: the disc root (holding PSP_GAME/) or its
 *                     PSP_GAME/USRDIR folder. Served as disc0:. Default: $CHEXA_DISC
 *   --iso FILE        set up the game files from your ISO into data/game, then start
 *                     the game (implies --startup; docs/mod-features/rom-setup.md). A
 *                     file dropped onto CarnageHeartEXA-PC.exe (a bare path) does the same
 *   --eboot FILE      the decrypted EBOOT for that setup (PPSSPP's dump); checked and
 *                     copied to data/game/EBOOT.elf
 *   --reset-iso       set up the game files again from an ISO (implies --startup)
 *   --startup         run the game's start-up path (needs --disc); quits when it stops.
 *                     With no arguments at all (CarnageHeartEXA-PC.exe double-clicked) this is
 *                     the default, and a console window of its own is closed (the log
 *                     goes to data/log.txt then)
 *   --trace           log every call of an implemented import, not just the first
 *   --ms DIR          folder to serve as the memory stick (ms0:), writable. Optional
 *   --saves DIR       folder for save data, laid out as the memory stick's PSP/SAVEDATA
 *                     (one directory per save). Default data/saves beside the
 *                     executable (the port is portable: src/platform/portable.h)
 *   --make-test-save [NAME]  write a Battle Data save NAME.CHE (default TESTDATA) holding
 *                     a few of the shipped preset OKEs, then go on (needs --disc)
 *   --mute            no sound output (the sound code still runs, timed by the clock)
 *   --unlock-all      every chip in the chip editor and every part in OKE Configuration,
 *                     in Story Mode too (the save isn't changed)
 *   --unlock-shop     Battle Mode owns everything the Shop sells, for free (off by
 *                     default: the Shop sells it as in the game)
 *   --all-paint-patterns  every body may wear every body's Paint Pattern 4 (as the
 *                     settings menu's "All OKEs can use every unique paint pattern")
 *   --tone            play a 1 s 440 Hz tone through sceAudio and exit (an audio check)
 *   --skip-movie      don't play the opening movie (movie/che_op.pmf)
 *   --perf            log frame times and where they go every 120 frames, and battle
 *                     loading times (see docs/graphics.md, "Performance")
 *   --raster-threads N  draw on N threads (1: the game thread only; default: the CPU's
 *                     threads, at most 8). The picture is the same either way (docs/graphics.md)
 *   --gpu-both        with the GPU renderer: the CPU keeps drawing every frame too (as
 *                     before step 5), for comparing (docs/mod-features/gpu-renderer.md)
 *   --software        draw with the CPU this run, even if settings.ini picks the GPU
 *                     renderer (the default); the setting itself isn't changed
 *   --battle-hints    in battle, show the port's line of what each button does for a
 *                     manual OKE (the game has none)
 *   --button-prompts MODE  the buttons the screens show this run: keyboard_mouse (the
 *                     default), keyboard or psp (the game's own); settings.ini's
 *                     button_prompts isn't changed (docs/mod-features/keyboard-mouse-prompts.md)
 *   --debug-actions   log each battle frame's action chips, the actions they start and
 *                     the motion script that plays, per OKE (see docs/battle.md)
 *   --audio-driver NAME  SDL's audio driver (pulseaudio, pipewire, alsa, dummy...;
 *                     default: SDL's choice, or $SDL_AUDIO_DRIVER)
 *   --frames N        quit after N frames (for scripted runs). With --startup, N frames
 *                     shown by the game: then the HOME menu's exit is requested
 *   --gu-trace N      log the game's sceGu calls during its first N frames
 *   --ge-trace        log every GE command executed (very verbose)
 *   --screenshot [FILE]  save the first frame the game draws as a PNG
 *                     (default orig/first_frame.png)
 *   --shot N FILE     save displayed frame N as a PNG (repeatable, up to 8)
 *   --press N BUTTON  press a PSP button for 4 frames from displayed frame N
 *   --type N TEXT     type TEXT on the PC keyboard on displayed frame N, for the text
 *                     keyboard (\b, \r, \e: Backspace, Enter, Escape; repeatable)
 *   --mouse N X Y     move the mouse pointer to PSP pixel X, Y on displayed frame N
 *   --click N X Y B   click mouse button B (left, middle, right) at X, Y on frame N
 *   --drag N X Y M X2 Y2  press the left mouse button at X, Y on frame N, let it go
 *                     at X2, Y2 on frame M (--rdrag: the right button, --mdrag: middle)
 *   --hold N F BUTTON hold a PSP button for F frames from displayed frame N
 *   --wheel N D       turn the mouse wheel D notches (up positive) on frame N
 *   --stick N F X Y   hold the analog stick at X, Y (0-255, 128 centred) for F frames
 *                     from displayed frame N
 *                     (circle, cross, square, triangle, up, down, left, right,
 *                     start, select, l, r; repeatable)
 *   --gmo FILE        with --startup: show a GMO model from the pack instead of the
 *                     title (--gmo-tex FILE: take its textures from another model,
 *                     --gmo-angle DEG: starting turn)
 *   --oke ID          with --startup: show an assembled OKE body (--oke-pose N; --oke-paint
 *                     N its paint file 0-3; --oke-wear B body B's Paint Pattern 4 baked onto
 *                     it, the "every paint pattern" feature; both with example colours)
 *   --map N           with --startup: show the generated terrain of map N (on its own,
 *                     or with the model of --oke / --gmo standing on it)
 *   --mission N       with --startup: a new story save, then mission record N's battle (0-48)
 *                     (0 = the OKE Controls lesson, card 3, with the manual Agrios); for testing
 *   --story-step N    with --startup: start Story Mode on step N (0-84) of a new game,
 *                     85 for the ending
 *                     (the scenes and lessons before it are applied to the save)
 *   --debug-menu      start in the game's debug menu (CDebugMenu; implies --startup;
 *                     docs/mod-features/debug-menu.md)
 *   --battle-result R for scripted runs: every battle ends 1 s in, as R (win, lose, draw)
 *   --auto-scenes     for scripted runs: the story's scripts skip through on their own
 *   --elf FILE        the decrypted EBOOT, for interface text (default orig/EBOOT.elf,
 *                     else EBOOT.elf beside the exe, else EBOOT.elf in the --disc folder)
 *   --scale N         window scale (default 2, i.e. 960x544)
 *   --controls        print the keyboard and gamepad controls and exit (docs/controls.md)
 *   --write-controls  write the controls config file with the current bindings, to edit
 *   --list-gamepads   print the controllers SDL sees, their backend and button layout, and exit
 *                     (refuses to overwrite one), and exit
 *   --call-all-stubs  call every still-stubbed PSP import once with no arguments, to
 *                     check the logging (debug only)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "controls.h"
#include "settings.h"
#include "portable.h"
#include "rom_setup.h"
#include "overlay.h"
#include "psp_imports.h"
#include "psp_shim.h"
#include "ge.h"
#include "gpu.h"
#include "startup.h"
#include "modelview.h"
#include "debug_menu.h"
#include "story.h"
#include "battle.h"
#include "battle_pause.h"
#include "battle_menu.h"
#include "battle_sim.h"
#include "scene.h"
#include "gamedata.h"
#include "savedata.h"
#include "movie.h"
#include "shop_menu.h"
#include "paint_patterns.h"
#include "key_prompt.h"

#ifdef PCPORT_M32
/* The decompiled structs assume the PSP's ILP32 layout. */
_Static_assert(sizeof(void *) == 4, "32-bit build expected");
_Static_assert(sizeof(long) == 4, "32-bit build expected");
#endif

/* Imports with real implementations take arguments, so --call-all-stubs must not call
 * them blind: whole libraries, then single functions. */
static const char *const k_implemented_libs[] = {"IoFileMgrForUser", "sceUmdUser"};
static const char *const k_implemented_funcs[] = {
    "sceKernelCreateThread", "sceKernelStartThread", "sceKernelExitThread", "sceKernelExitDeleteThread",
    "sceKernelDeleteThread", "sceKernelWaitThreadEnd", "sceKernelGetThreadId",
    "sceKernelGetThreadExitStatus", "sceKernelGetThreadCurrentPriority", "sceKernelChangeThreadPriority",
    "sceKernelChangeCurrentThreadAttr", "sceKernelDelayThread", "sceKernelDelayThreadCB",
    "sceKernelCreateCallback", "sceKernelDeleteCallback", "sceKernelCheckCallback", "sceKernelCreateMutex",
    "sceKernelDeleteMutex", "sceKernelLockMutexCB", "sceKernelUnlockMutex", "sceKernelCpuSuspendIntr",
    "sceKernelCpuResumeIntr", "sceKernelCpuResumeIntrWithSync", "sceKernelGetSystemTimeWide",
    "sceKernelGetSystemTimeLow", "sceKernelAllocPartitionMemory", "sceKernelFreePartitionMemory",
    "sceKernelGetBlockHeadAddr", "sceKernelPrintf", "sceKernelSetCompiledSdkVersion606",
    "sceKernelSetCompilerVersion", "sceKernelGetModuleId", "sceKernelGetModuleIdByAddress",
    "sceKernelExitGame", "sceKernelRegisterExitCallback", "sceKernelDcacheWritebackAll",
    "sceKernelDcacheWritebackInvalidateAll", "sceKernelDcacheWritebackRange", "sceKernelStdin",
    "sceKernelStdout", "sceKernelStderr", "sceUtilityGetSystemParamInt", "sceUtilityLoadModule",
    "sceUtilityUnloadModule", "sceImposeSetLanguageMode", "scePowerRegisterCallback",
    "scePowerUnregisterCallback", "sceRtcGetCurrentClock", "sceGeEdramGetAddr", "sceGeEdramGetSize", "sceGeListEnQueue", "sceGeListEnQueueHead",
    "sceGeListUpdateStallAddr", "sceGeListSync", "sceGeDrawSync", "sceGeSetCallback", "sceGeUnsetCallback",
    "sceGeBreak", "sceGeContinue", "sceDisplaySetMode", "sceDisplaySetFrameBuf", "sceDisplayGetFrameBuf",
    "sceDisplayGetVcount", "sceDisplayWaitVblankStartCB", "sceDisplayGetFramePerSec", "sceDmacMemcpy",
    "sceKernelCreateEventFlag", "sceKernelDeleteEventFlag", "sceKernelSetEventFlag", "sceKernelClearEventFlag",
    "sceKernelWaitEventFlag", "sceKernelWaitEventFlagCB",
    "sceCtrlSetSamplingMode",
};

static int is_implemented(const PspImport *imp)
{
    for (size_t i = 0; i < SDL_arraysize(k_implemented_libs); i++)
        if (!strcmp(imp->library, k_implemented_libs[i]))
            return 1;
    for (size_t i = 0; i < SDL_arraysize(k_implemented_funcs); i++)
        if (!strcmp(imp->name, k_implemented_funcs[i]))
            return 1;
    return 0;
}

/* Without --saves: data/saves beside the executable (the portable install), next to
 * settings.ini and controls.ini. */
static void default_saves_dir(void)
{
    char dir[1100];
    psp_savedata_set_root(portable_data_path("saves", dir, sizeof dir));
    SDL_Log("[pc] saves: %s", psp_savedata_root());
}

/* Without --elf: orig/EBOOT.elf (the repository's place for it), else EBOOT.elf next to
 * the exe, else EBOOT.elf in the --disc folder. Only the interface text needs it. */
static bool find_game_elf(const char *disc)
{
    static char path[1100];
    if (SDL_GetPathInfo(g_game_elf_path, NULL))
        return true;
    const char *base = SDL_GetBasePath(); /* ends in a separator */
    if (base) {
        snprintf(path, sizeof path, "%sEBOOT.elf", base);
        if (SDL_GetPathInfo(path, NULL)) {
            g_game_elf_path = path;
            return true;
        }
    }
    if (disc) {
        snprintf(path, sizeof path, "%s/EBOOT.elf", disc);
        if (SDL_GetPathInfo(path, NULL)) {
            g_game_elf_path = path;
            return true;
        }
    }
    /* The one the ISO setup put in the data folder (rom_setup.h). */
    snprintf(path, sizeof path, "%sEBOOT.elf", rom_game_dir());
    if (SDL_GetPathInfo(path, NULL)) {
        g_game_elf_path = path;
        return true;
    }
    SDL_Log("[pc] no decrypted EBOOT found (orig/EBOOT.elf, EBOOT.elf beside CarnageHeartEXA-PC or in the disc "
            "folder, or --elf FILE): the menus will have no text");
    return false;
}

/* --controls: the table, and where the bindings came from. */
static int print_controls(void)
{
    static char buf[8192];
    controls_describe(psp_controls(), buf, sizeof buf);
    printf("Controls (%s):\n%s", psp_controls_status(), buf);
    const char *path = controls_config_path();
    printf("Config file: %s (CarnageHeartEXA-PC --write-controls writes one to edit)\n", path ? path : "none (no config folder)");
    return 0;
}

static const char *button_label(SDL_GamepadButtonLabel l)
{
    switch (l) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "(A)";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "(B)";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "(X)";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "(Y)";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "(cross)";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "(circle)";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "(square)";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "(triangle)";
    default: return "";
    }
}

/* The PSP controls a gamepad button is bound to, with the current bindings. */
static const char *bound_to(SDL_GamepadButton button)
{
    static char buf[64];
    const Controls *c = psp_controls();
    buf[0] = '\0';
    for (int id = 0; id < CTL_COUNT; id++)
        for (int k = 0; k < CTL_MAX_BINDS; k++)
            if (c->pad[id][k].kind == PAD_BUTTON && c->pad[id][k].code == (int)button) {
                size_t n = strlen(buf);
                snprintf(buf + n, sizeof buf - n, "%s%s", n ? "+" : "", controls_name((ControlId)id));
            }
    return buf[0] ? buf : "nothing";
}

/* --list-gamepads: every joystick SDL sees, whether it has a gamepad mapping (and so
 * works as a pad here), and through which backend. On Windows the path names it:
 * "XInput#N" for XInput, a \\?\HID#... path for HIDAPI or raw input. */
static int list_gamepads(void)
{
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL can't start its gamepad support: %s\n", SDL_GetError());
        return 1;
    }
    if (SDL_getenv("CHEXA_TEST_VIRTUAL_PAD")) { /* for ctest: one pad with a mapping */
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.name = "chexa test pad";
        SDL_AttachVirtualJoystick(&desc);
    }
    /* Some backends (HIDAPI, Bluetooth) report their devices a moment after start-up. */
    for (int i = 0; i < 20; i++) {
        SDL_PumpEvents();
        SDL_Delay(50);
    }
    int v = SDL_GetVersion();
    printf("SDL %d.%d.%d\n", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v));
    int count = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&count);
    if (!count)
        printf("No controllers found. Plug one in (or pair it) and run this again.\n");
    for (int i = 0; i < count; i++) {
        SDL_JoystickID id = ids[i];
        const char *name = SDL_GetJoystickNameForID(id), *path = SDL_GetJoystickPathForID(id);
        printf("%d. %s\n", i + 1, name ? name : "(no name)");
        printf("   USB id %04x:%04x, path %s\n", SDL_GetJoystickVendorForID(id), SDL_GetJoystickProductForID(id),
               path ? path : "(none)");
        if (!SDL_IsGamepad(id)) {
            printf("   not a gamepad to SDL (no mapping): the port won't use it. A controller with a\n"
                   "   mode switch usually works in its XInput (X) mode.\n");
            continue;
        }
        SDL_GamepadType type = SDL_GetGamepadTypeForID(id);
        const char *tname = SDL_GetGamepadStringForType(type);
        printf("   gamepad (type %s); face buttons as labelled on it and what they press here:\n",
               tname && *tname ? tname : "standard");
        static const SDL_GamepadButton face[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
                                                 SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH};
        static const char *const pos[] = {"south", "east", "west", "north"};
        printf("  ");
        for (int b = 0; b < 4; b++)
            printf("  %s %s = %s", pos[b], button_label(SDL_GetGamepadButtonLabelForType(type, face[b])),
                   bound_to(face[b]));
        printf("\n");
    }
    SDL_free(ids);
    SDL_Quit();
    return 0;
}

/* --write-controls: the current bindings as a commented config file. */
static int write_controls(void)
{
    const char *path = controls_config_path();
    if (!path) {
        fprintf(stderr, "no config folder found (set CHEXA_CONTROLS to a file path)\n");
        return 1;
    }
    if (SDL_GetPathInfo(path, NULL)) {
        fprintf(stderr, "%s already exists: edit it, or delete it to start again\n", path);
        return 1;
    }
    char dir[1024];
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/'), *bslash = strrchr(dir, '\\');
    if (bslash && (!slash || bslash > slash))
        slash = bslash;
    if (slash) {
        *slash = 0;
        SDL_CreateDirectory(dir);
    }
    static char buf[8192];
    size_t n = controls_write(psp_controls(), buf, sizeof buf);
    if (!SDL_SaveFile(path, buf, n)) {
        fprintf(stderr, "can't write %s: %s\n", path, SDL_GetError());
        return 1;
    }
    printf("wrote %s\n", path);
    return 0;
}

static uint32_t button_by_name(const char *n)
{
    static const struct { const char *name; uint32_t bit; } k[] = {
        {"circle", PSP_CTRL_CIRCLE}, {"cross", PSP_CTRL_CROSS}, {"square", PSP_CTRL_SQUARE},
        {"triangle", PSP_CTRL_TRIANGLE}, {"up", PSP_CTRL_UP}, {"down", PSP_CTRL_DOWN},
        {"left", PSP_CTRL_LEFT}, {"right", PSP_CTRL_RIGHT}, {"start", PSP_CTRL_START},
        {"select", PSP_CTRL_SELECT}, {"l", PSP_CTRL_LTRIGGER}, {"r", PSP_CTRL_RTRIGGER},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (!SDL_strcasecmp(n, k[i].name))
            return k[i].bit;
    return 0;
}

/* --tone: one second of a 440 Hz sine at half volume through a reserved sceAudio
 * channel, the way the game's sound thread writes, then a wait for it to drain. */
static int play_tone(void)
{
    enum { N = 512 };
    static int16_t buf[2 * N];
    int ch = sceAudioChReserve(-1, N, 0);
    if (ch < 0) {
        SDL_Log("[pc] --tone: no audio channel (0x%08X)", (unsigned)ch);
        return 1;
    }
    const char *drv = psp_audio_driver();
    SDL_Log("[pc] --tone: 1 s of 440 Hz on channel %d, driver %s%s", ch, drv ? drv : "none",
            psp_audio_muted() ? " (no device: silent)" : "");
    long t = 0;
    for (int k = 0; k < 44100 / N + 1; k++) {
        for (int i = 0; i < N; i++, t++) {
            float env = t < 441 ? t / 441.0f : t > 44100 - 441 ? SDL_max(0.0f, (44100 - t) / 441.0f) : 1.0f;
            int16_t v = (int16_t)(SDL_sinf(2.0f * SDL_PI_F * 440.0f * (float)t / 44100.0f) * 16000.0f * env);
            buf[2 * i] = buf[2 * i + 1] = v;
        }
        sceAudioOutputBlocking(ch, 0x8000, buf);
    }
    while (sceAudioGetChannelRestLength(ch) > 0)
        SDL_Delay(5);
    SDL_Delay(100);
    sceAudioChRelease(ch);
    psp_platform_shutdown();
    return 0;
}

int main(int argc, char **argv)
{
    psp_ge_reserve_vram_window();
    long frames = -1;
    int scale = 2;
    int raster_threads = 0;
    int call_all = 0;
    int startup = 0;
    int tone = 0;
    const char *disc = getenv("CHEXA_DISC");
    const char *default_disc = NULL;
    const char *settings_page = NULL;
    const char *ms = NULL;
    const char *test_save = NULL;
    int saves_given = 0, elf_given = 0;
    const char *iso_arg = NULL, *eboot_arg = NULL;
    bool reset_iso = false;
    /* The portable install: data/ beside the exe. On its first start, a copy of the
     * old %APPDATA%\chexa-pc (Windows). Then the port's settings.ini (the F1 menu's):
     * the command line below wins over it. */
    portable_migrate_old_data();
    /* No arguments = double-clicked (or a plain "chexa-pc"): play the game. Without game
     * files this opens the ISO setup window first (rom_setup.h), so one file does both. */
    if (argc == 1) {
        startup = 1;
        portable_detach_console();
    }
    settings_load();
    scale = g_settings.window_scale;
    raster_threads = g_settings.raster_threads;
    savedata_unlock_all = g_settings.unlock_all;
    shop_unlock_enabled = g_settings.unlock_shop;
    paint_patterns_enabled = g_settings.all_paint_patterns;
    g_battle_hints = g_settings.battle_hints;
    g_test_oke_in_progress = g_settings.test_oke_in_progress;
    g_key_prompts = g_settings.button_prompts;
    if (g_settings.audio_driver[0])
        psp_audio_set_driver(g_settings.audio_driver); /* --audio-driver below wins */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc)
            disc = argv[++i];
        else if (!strcmp(argv[i], "--default-disc") && i + 1 < argc)
            default_disc = argv[++i];
        else if (!strcmp(argv[i], "--iso") && i + 1 < argc) {
            iso_arg = argv[++i];
            startup = 1;
        } else if (!strcmp(argv[i], "--eboot") && i + 1 < argc)
            eboot_arg = argv[++i];
        else if (!strcmp(argv[i], "--reset-iso")) {
            reset_iso = true;
            startup = 1;
        } else if (argv[i][0] != '-' && !iso_arg) {
            /* A file dropped onto CarnageHeartEXA-PC.exe (or run.bat) arrives as a bare path. */
            iso_arg = argv[i];
            startup = 1;
        }
        else if (!strcmp(argv[i], "--settings-menu") && i + 1 < argc)
            settings_page = argv[++i];
        else if (!strcmp(argv[i], "--window-shot") && i + 2 < argc) {
            psp_platform_window_shot_at((uint32_t)strtoul(argv[i + 1], NULL, 0), argv[i + 2]);
            i += 2;
        }
        else if (!strcmp(argv[i], "--ms") && i + 1 < argc)
            ms = argv[++i];
        else if (!strcmp(argv[i], "--saves") && i + 1 < argc) {
            psp_savedata_set_root(argv[++i]);
            saves_given = 1;
        }
        else if (!strcmp(argv[i], "--make-test-save"))
            test_save = i + 1 < argc && strncmp(argv[i + 1], "--", 2) ? argv[++i] : "TESTDATA";
        else if (!strcmp(argv[i], "--mute"))
            psp_audio_set_mute(true);
        else if (!strcmp(argv[i], "--unlock-all"))
            savedata_unlock_all = true;
        else if (!strcmp(argv[i], "--unlock-shop"))
            shop_unlock_enabled = true;
        else if (!strcmp(argv[i], "--all-paint-patterns"))
            paint_patterns_enabled = true;
        else if (!strcmp(argv[i], "--shop-locked"))
            SDL_Log("[pc] --shop-locked: the Shop is locked by default now (--unlock-shop unlocks it)");
        else if (!strcmp(argv[i], "--perf"))
            psp_perf_enable(true);
        else if (!strcmp(argv[i], "--battle-hints"))
            g_battle_hints = true;
        else if (!strcmp(argv[i], "--window-pos") && i + 2 < argc) { /* port: window's top-left on the desktop */
            psp_platform_set_window_pos((int)strtol(argv[i + 1], NULL, 0), (int)strtol(argv[i + 2], NULL, 0));
            i += 2;
        } else if (!strcmp(argv[i], "--fast")) { /* port: no waiting for the 60 Hz tick */
            psp_display_set_fast(true);
            psp_platform_force_vsync(); /* docs/mod-features/fast-forward.md: the driver hang */
        }
        else if (!strcmp(argv[i], "--fixed-step")) /* port: Normal-speed battles in 1/30 s steps */
            g_battle_fixed_step = true;
        else if (!strcmp(argv[i], "--button-prompts") && i + 1 < argc) {
            int p = settings_prompts_parse(argv[++i]);
            if (p >= 0)
                g_key_prompts = p;
            else
                SDL_Log("[pc] --button-prompts: keyboard_mouse, keyboard or psp, not \"%s\"", argv[i]);
        } else if (!strcmp(argv[i], "--debug-actions"))
            g_battle_debug_actions = true;
        else if (!strcmp(argv[i], "--skip-movie"))
            movie_set_skip_all(true);
        else if (!strcmp(argv[i], "--tone"))
            tone = 1;
        else if (!strcmp(argv[i], "--audio-driver") && i + 1 < argc)
            psp_audio_set_driver(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc)
            frames = strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--shots-only")) /* port: draw only the frames --shot saves */
            g_psp_shots_only = true;
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc) {
            uint32_t n = (uint32_t)strtoul(argv[i + 1], NULL, 0);
            psp_display_request_screenshot_at(n, argv[i + 2]);
            i += 2;
        } else if (!strcmp(argv[i], "--press") && i + 2 < argc) {
            uint32_t b = button_by_name(argv[i + 2]);
            if (!b) {
                fprintf(stderr, "unknown button %s\n", argv[i + 2]);
                return 2;
            }
            psp_ctrl_script_press((uint32_t)strtoul(argv[i + 1], NULL, 0), b);
            i += 2;
        } else if (!strcmp(argv[i], "--hold") && i + 3 < argc) {
            uint32_t b = button_by_name(argv[i + 3]);
            if (!b) {
                fprintf(stderr, "unknown button %s\n", argv[i + 3]);
                return 2;
            }
            psp_ctrl_script_hold((uint32_t)strtoul(argv[i + 1], NULL, 0), (uint32_t)strtoul(argv[i + 2], NULL, 0), b);
            i += 3;
        } else if (!strcmp(argv[i], "--mouse") && i + 3 < argc) {
            psp_mouse_script((uint32_t)strtoul(argv[i + 1], NULL, 0), MOUSE_SCRIPT_MOVE, atoi(argv[i + 2]),
                             atoi(argv[i + 3]), 0);
            i += 3;
        } else if (!strcmp(argv[i], "--click") && i + 4 < argc) {
            const char *b = argv[i + 4];
            int button = !strcmp(b, "left") ? 1 : !strcmp(b, "middle") ? 2 : !strcmp(b, "right") ? 3 : 0;
            if (!button) {
                fprintf(stderr, "--click: unknown mouse button %s (left, middle, right)\n", b);
                return 2;
            }
            psp_mouse_script((uint32_t)strtoul(argv[i + 1], NULL, 0), MOUSE_SCRIPT_CLICK, atoi(argv[i + 2]),
                             atoi(argv[i + 3]), button);
            i += 4;
        } else if ((!strcmp(argv[i], "--drag") || !strcmp(argv[i], "--rdrag") || !strcmp(argv[i], "--mdrag")) &&
                   i + 6 < argc) {
            int b = !strcmp(argv[i], "--rdrag") ? 3 : !strcmp(argv[i], "--mdrag") ? 2 : 1;
            psp_mouse_script((uint32_t)strtoul(argv[i + 1], NULL, 0), MOUSE_SCRIPT_DOWN, atoi(argv[i + 2]),
                             atoi(argv[i + 3]), b);
            psp_mouse_script((uint32_t)strtoul(argv[i + 4], NULL, 0), MOUSE_SCRIPT_UP, atoi(argv[i + 5]),
                             atoi(argv[i + 6]), b);
            i += 6;
        } else if (!strcmp(argv[i], "--wheel") && i + 2 < argc) {
            psp_mouse_script((uint32_t)strtoul(argv[i + 1], NULL, 0), MOUSE_SCRIPT_WHEEL, 0, 0, atoi(argv[i + 2]));
            i += 2;
        } else if (!strcmp(argv[i], "--type") && i + 2 < argc) {
            psp_ctrl_script_type((uint32_t)strtoul(argv[i + 1], NULL, 0), argv[i + 2]);
            i += 2;
        } else if (!strcmp(argv[i], "--stick") && i + 4 < argc) {
            psp_ctrl_script_stick((uint32_t)strtoul(argv[i + 1], NULL, 0), (uint32_t)strtoul(argv[i + 2], NULL, 0),
                                  (uint8_t)strtoul(argv[i + 3], NULL, 0), (uint8_t)strtoul(argv[i + 4], NULL, 0));
            i += 4;
        } else if (!strcmp(argv[i], "--gmo") && i + 1 < argc)
            g_modelview_path = argv[++i];
        else if (!strcmp(argv[i], "--gmo-tex") && i + 1 < argc)
            g_modelview_textures = argv[++i];
        else if (!strcmp(argv[i], "--oke") && i + 1 < argc)
            g_modelview_oke = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--oke-paint") && i + 1 < argc)
            g_modelview_oke_paint = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--oke-wear") && i + 1 < argc)
            g_modelview_oke_wear = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--map") && i + 1 < argc)
            g_modelview_map = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--land-seed") && i + 1 < argc) {
            g_modelview_land_seed = (uint32_t)strtoul(argv[++i], NULL, 16);
            g_modelview_land_seed_set = true;
        }
        else if (!strcmp(argv[i], "--mission") && i + 1 < argc) {
            /* Only the game's mission records: a number past them would read the
             * bytes after the table as a battle. */
            const char *arg = argv[++i];
            char *end;
            long n = strtol(arg, &end, 10);
            if (end == arg || *end || n < 0 || n >= MISSION_COUNT) {
                fprintf(stderr, "--mission: '%s' is not a mission number (0 to %d)\n", arg,
                        MISSION_COUNT - 1);
                return 2;
            }
            g_battle_mission = (int)n;
        }
        else if (!strcmp(argv[i], "--story-step") && i + 1 < argc)
            g_story_step = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--story-oke") && i + 1 < argc) { /* port: a disc design for team 1 */
            if (g_story_okes < (int)(sizeof g_story_oke / sizeof g_story_oke[0]))
                g_story_oke[g_story_okes++] = argv[i + 1];
            i++;
        }
        else if (!strcmp(argv[i], "--auto-scenes"))
            g_scene_auto = 1;
        else if (!strcmp(argv[i], "--debug-menu")) {
            g_debug_menu = true;
            startup = 1;
        }
        else if (!strcmp(argv[i], "--battle-result") && i + 1 < argc) {
            const char *r = argv[++i];
            g_battle_forced_result = !strcmp(r, "win") ? 0 : !strcmp(r, "lose") ? 1 : !strcmp(r, "draw") ? 2 : -1;
        }
        else if (!strcmp(argv[i], "--oke-pose") && i + 1 < argc)
            g_modelview_pose = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--gmo-angle") && i + 1 < argc)
            g_modelview_angle = strtof(argv[++i], NULL);
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc) {
            g_game_elf_path = argv[++i];
            elf_given = 1;
        }
        else if (!strcmp(argv[i], "--gpu-both"))
            psp_gpu_set_keep_software(true);
        else if (!strcmp(argv[i], "--software"))
            psp_platform_force_software(true);
        else if (!strcmp(argv[i], "--raster-threads") && i + 1 < argc)
            raster_threads = (int)strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc)
            scale = (int)strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--controls"))
            return print_controls();
        else if (!strcmp(argv[i], "--list-gamepads"))
            return list_gamepads();
        else if (!strcmp(argv[i], "--write-controls"))
            return write_controls();
        else if (!strcmp(argv[i], "--call-all-stubs"))
            call_all = 1;
        else if (!strcmp(argv[i], "--startup"))
            startup = 1;
        else if (!strcmp(argv[i], "--trace"))
            psp_trace_enable(true);
        else if (!strcmp(argv[i], "--gu-trace") && i + 1 < argc)
            g_startup_gu_trace_frames = (int)strtol(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--ge-trace"))
            psp_ge_set_trace(true);
        else if (!strcmp(argv[i], "--screenshot"))
            psp_display_request_screenshot(i + 1 < argc && strncmp(argv[i + 1], "--", 2) ? argv[++i]
                                                                                       : "orig/first_frame.png");
        else {
            fprintf(stderr,
                    "usage: %s [ISO] [--iso FILE] [--eboot FILE] [--reset-iso] [--disc DIR] [--default-disc DIR] [--ms DIR] [--saves DIR] [--make-test-save [NAME]] [--mute] [--unlock-all] [--unlock-shop] [--audio-driver NAME] [--tone] [--skip-movie] [--mission N] [--story-step N] [--debug-menu] [--battle-result R] [--auto-scenes] [--perf] [--raster-threads N] [--gpu-both] [--software] [--battle-hints] [--fixed-step] [--button-prompts MODE] [--debug-actions] [--startup] [--trace] [--frames N] [--scale N] "
                    "[--gu-trace N] [--ge-trace] [--screenshot [FILE]] [--shot N FILE] [--press N BUTTON] [--type N TEXT] [--mouse N X Y] [--click N X Y BUTTON] [--hold N FRAMES BUTTON] [--drag|--rdrag|--mdrag N X Y M X2 Y2] [--wheel N D] [--stick N F X Y] "
                    "[--elf FILE] [--settings-menu PAGE] [--window-shot N FILE] [--gmo FILE] [--controls] [--list-gamepads] [--write-controls] [--call-all-stubs]\n",
                    argv[0]);
            return 2;
        }
    }

    SDL_Log("[pc] Carnage Heart EXA PC port (CarnageHeartEXA-PC), %d-bit build, %d PSP imports stubbed", (int)(sizeof(void *) * 8),
            psp_import_count);
    /* Folders: the command line (or CHEXA_DISC), else settings.ini (its paths are from
     * the exe's folder, portable.h), else disc/ beside the exe, else run.bat's
     * --default-disc and the port's defaults. */
    static char disc_path[1100], saves_path[1100], elf_path[1100];
    if (!disc && g_settings.disc[0])
        disc = portable_resolve(g_settings.disc, disc_path, sizeof disc_path);
    if (!disc)
        disc = portable_disc_dir(); /* disc/ beside the exe, if it holds PSP_GAME */
    if (!disc && rom_dir_has_disc(rom_game_dir()))
        disc = rom_game_dir(); /* what the ISO setup copied (rom_setup.h) */
    if (!disc)
        disc = default_disc;
    if (!saves_given && g_settings.saves[0]) {
        psp_savedata_set_root(portable_resolve(g_settings.saves, saves_path, sizeof saves_path));
        saves_given = 1;
        SDL_Log("[pc] saves: %s (settings.ini)", psp_savedata_root());
    }
    if (!elf_given && g_settings.elf[0]) {
        g_game_elf_path = portable_resolve(g_settings.elf, elf_path, sizeof elf_path);
        elf_given = 1;
    }
    if (!saves_given)
        default_saves_dir();
    bool elf_found = elf_given || find_game_elf(disc);
    /* First start without the game files, --iso / --eboot / --reset-iso, or the F1
     * menu's "Set up the game files again": the setup window (rom_setup.h). Not in
     * scripted runs (--frames), so the tests without game files still skip. */
    bool redo = reset_iso || rom_setup_redo_requested();
    bool interactive = startup && frames < 0;
    if (iso_arg || eboot_arg || (redo && (interactive || reset_iso)) || (interactive && (!disc || !elf_found))) {
        bool need_disc = iso_arg || redo || !disc;
        RomSetupArgs sa = {iso_arg, eboot_arg, need_disc, redo, !interactive};
        if (!rom_setup_run(&sa)) {
            SDL_Log("[pc] game files setup not finished: quitting");
            return interactive ? 0 : 1;
        }
        static char game_elf[1100];
        snprintf(game_elf, sizeof game_elf, "%sEBOOT.elf", rom_game_dir());
        g_game_elf_path = game_elf;
        elf_found = true;
        if (need_disc)
            disc = rom_game_dir();
        /* The copy just made is the one to use from now on: folders picked in the F1
         * menu would win over it, so they are cleared. */
        if ((need_disc && g_settings.disc[0]) || g_settings.elf[0]) {
            if (need_disc)
                g_settings.disc[0] = 0;
            g_settings.elf[0] = 0;
            settings_save();
            SDL_Log("[pc] settings.ini: Game files and EBOOT folders cleared (the ISO setup's copy is used)");
        }
    }
    if (disc) {
        if (!psp_io_mount_disc(disc))
            return startup ? 77 : 1; /* 77: "skipped" for the CTest run without game files */
        SceIoStat st;
        if (sceIoGetstat("disc0:/PSP_GAME/USRDIR/chexa.idx", &st) == 0)
            SDL_Log("[pc] game index found: disc0:/PSP_GAME/USRDIR/chexa.idx, %lld bytes",
                    (long long)st.st_size);
        else
            SDL_Log("[pc] warning: disc0:/PSP_GAME/USRDIR/chexa.idx not found");
    } else {
        SDL_Log("[pc] no game files mounted (pass --disc DIR or set CHEXA_DISC)");
    }
    if (ms && !psp_io_mount("ms0", ms, true))
        return 1;
    if (test_save) {
        /* The name the game's keyboard would take (8 characters) plus ".CHE". */
        char file[SAVE_FILE_MAX];
        snprintf(file, sizeof file, "%.8s.CHE", test_save);
        if (!disc) {
            fprintf(stderr, "--make-test-save needs the game files (--disc DIR or CHEXA_DISC)\n");
            return 2;
        }
        if (!gamedata_available())
            gamedata_open(g_game_elf_path);
        if (!savedata_make_test_save(file))
            return 1;
    }
    if (startup && !disc) {
        fprintf(stderr, "--startup needs the game files (--disc DIR or CHEXA_DISC)\n");
        return 2;
    }

    if (!psp_platform_init("Carnage Heart EXA (PC port)", scale))
        return 1;
    psp_audio_open(); /* logs the audio driver and device */
    psp_ge_set_raster_threads(raster_threads);
    psp_platform_overlay_start(disc, psp_savedata_root(), g_game_elf_path, psp_ge_raster_threads());
    if (settings_page) {
        /* A testing option: the menu's pause would stop the game's frames, so --frames and
         * --window-shot (which count them with --startup) would never be reached. */
        psp_platform_menu_pause_off();
        if (!overlay_open_page(settings_page))
            SDL_Log("[pc] --settings-menu %s: no such page (general, graphics, effects, audio, controls, folders, network, features), "
                    "or the port was built without the overlay", settings_page);
        else
            SDL_Log("[pc] --settings-menu: the menu doesn't pause the game in this run (settings.ini unchanged)");
    }
    if (tone)
        return play_tone();

    if (call_all)
        for (int i = 0; i < psp_import_count; i++)
            if (!is_implemented(&psp_imports[i]))
                psp_imports[i].fn();

    if (startup) {
        /* The argument block the PSP passes to module_start: the boot path. */
        static char boot_args[] = "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN";
        SDL_Log("[pc] running the game's start-up code");
        if (game_module_start(sizeof boot_args, boot_args) != 0) {
            SDL_Log("[pc] module_start failed");
            startup = 0;
        }
    }

    long n = 0;
    bool quit_sent = false;
    for (;;) {
        if (!psp_platform_pump()) {
            if (!startup || !psp_kernel_threads_alive())
                break;
            if (!quit_sent) { /* window closed: ask the game to quit, as the HOME menu would */
                psp_kernel_request_exit();
                quit_sent = true;
            }
        }
        psp_platform_present();
        if (startup) {
            /* Count the game's frames, then quit the way the HOME menu does. */
            if (frames >= 0 && !quit_sent && psp_display_frame_count() >= (uint32_t)frames) {
                SDL_Log("[pc] %ld frames shown: requesting exit", frames);
                psp_kernel_request_exit();
                quit_sent = true;
            }
        } else if (frames >= 0 && ++n >= frames) {
            break;
        }
        if (startup && !psp_kernel_threads_alive())
            break;
    }
    if (startup) {
        SDL_Log("[pc] start-up path ended: %s", g_startup_stop_reason);
        if (psp_kernel_exit_called())
            SDL_Log("[pc] the game called sceKernelExitGame");
    }

    psp_import_report();
    psp_platform_shutdown();
    if (startup) {
        SDL_Log("[pc] %u frames shown", (unsigned)psp_display_frame_count());
    }
    if (startup && (psp_kernel_threads_alive() || (g_startup_status != 0 && !psp_kernel_exit_called()))) {
        SDL_Log("[pc] start-up path did not finish cleanly (status %d)", g_startup_status);
        return 1;
    }
    return 0;
}
