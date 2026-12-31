/* The game's startup path, written from the Ghidra export and the disassembly.
 * Addresses are splat addresses (Ghidra = splat + 0x08804000).
 *
 *   module_start      0x0033630C   SDK version calls, starts "user_main"
 *   user_main (crt0)  0x0033642C   heap, argv, newlib state, atexit/init, main, exit
 *   sbrk              0x0033695C   "UserSbrk" partition, 18 MiB
 *   main              0x0013BE0C   static constructors, CApplication::Init, then the
 *                                  application object (0x00001C64) and its run loop
 *                                  (0x000024B0, the per-frame main loop)
 *   CApplication::Init 0x00001714  everything below up to the graphics start-up
 *
 * CApplication::Init runs up to the GU initialisation (CGraphics, src/game/render.c);
 * the sound, the game's managers and the "gamecommon" file set after it are skipped.
 * main then runs the graphics half of CApplication::Start (display set-up, the first
 * screen's clear colour) and a frame loop that does what the real main loop does for
 * the screen each frame (CRender's frame end), until the HOME menu's exit callback
 * calls sceKernelExitGame. The screens and the scene code aren't ported, so nothing
 * but the clear is drawn. */
#include "startup.h"
#include "savedata.h"
#include "story.h"
#include "sound.h"
#include "gamedata.h"
#include "game_rng.h"
#include "battle.h"
#include "battle_menu.h"
#include "entrance.h"
#include "netplay_lobby.h"
#include "netplay_battle.h"
#include "debug_menu.h"
#include "modelview.h"
#include "pad.h"
#include "shop_menu.h"

#include <stdint.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gu.h"
#include "heap.h"
#include "psp_imports.h"
#include "render.h"
#include "psp_shim.h"
#include "ui.h"

const char *g_startup_stop_reason = "user_main has not run";
int g_startup_status = -1;
int g_startup_gu_trace_frames;
const char *g_game_elf_path = "orig/EBOOT.elf";

/* ---- newlib heap: sbrk and memalign ---- */

/* D_0044D8D0: the user heap size in KiB, a link-time constant. */
#define USER_HEAP_KB 18432

static uint8_t *g_sbrk_cur, *g_sbrk_base, *g_sbrk_end;
static SceUID g_sbrk_block;

/* sbrk (0x0033695C). The first call allocates the whole user heap as one partition
 * block; later calls move the break inside it. */
static void *game_sbrk(int32_t incr)
{
    if (!g_sbrk_base) {
        uint32_t size = USER_HEAP_KB * 1024;
        g_sbrk_block = sceKernelAllocPartitionMemory(2, "UserSbrk", 3, size, (void *)0x1000);
        if (g_sbrk_block > 0) {
            g_sbrk_cur = g_sbrk_base = sceKernelGetBlockHeadAddr(g_sbrk_block);
            g_sbrk_end = g_sbrk_base + size;
        }
    }
    if (!g_sbrk_base)
        return (void *)-1;
    uint8_t *next = g_sbrk_cur + incr;
    if (next < g_sbrk_base || next > g_sbrk_end)
        return (void *)-1;
    uint8_t *old = g_sbrk_cur;
    g_sbrk_cur = next;
    return old;
}

/* newlib memalign (0x0033CC14), used once at startup for the default heap. newlib's
 * allocator isn't reproduced: this carves the block straight from the break. Only
 * the game's own heaps (heap.c) hand out memory after that. */
static void *game_memalign(uint32_t align, uint32_t size)
{
    uint8_t *cur = game_sbrk(0);
    if (cur == (void *)-1)
        return NULL;
    uint32_t pad = (uint32_t)(-(uintptr_t)cur & (align - 1));
    uint8_t *p = game_sbrk((int32_t)(pad + size));
    return p == (void *)-1 ? NULL : p + pad;
}

/* ---- random numbers: Mersenne Twister (state at DAT_08ca4f4c) ---- */

static GameRng g_rng;

GameRng *game_rng_system(void) { return &g_rng; }

/* FUN_08b469c0. Returns the tempered current word, then regenerates it, so each word
 * is replaced right after it is used. */
uint32_t game_rng_next(GameRng *r)
{
    uint32_t i = r->index;
    uint32_t cur = r->mt[i];
    uint32_t nxt = i < 623 ? r->mt[i + 1] : r->mt[0];
    r->index = i < 623 ? i + 1 : 0;
    uint32_t y = cur ^ cur >> 11;
    y ^= (y & 0x013A58ADu) << 7;
    y ^= (y & 0x0001DF8Cu) << 15;
    uint32_t mix = ((cur & 0x80000000u) | (nxt & 0x7FFFFFFFu)) >> 1;
    if (nxt & 1)
        mix ^= 0x9908B0DFu;
    r->mt[i] = mix ^ r->mt[i < 227 ? i + 397 : i - 227];
    return y ^ y >> 18;
}

/* FUN_08b52254: the standard MT19937 seeding, then 624 draws to warm up. */
void game_rng_seed(GameRng *r, uint32_t seed)
{
    r->mt[0] = seed;
    for (uint32_t i = 1; i < 624; i++)
        r->mt[i] = (r->mt[i - 1] ^ r->mt[i - 1] >> 30) * 0x6C078965u + i;
    r->index = 0;
    for (int i = 0; i < 624; i++)
        game_rng_next(r);
}

/* FUN_08b04698: a seed from the local date and time. */
static uint32_t clock_seed(void)
{
    int tz = 0;
    ScePspDateTime t;
    memset(&t, 0, sizeof t);
    sceUtilityGetSystemParamInt(6 /* time zone */, &tz);
    sceRtcGetCurrentClock(&t, tz);
    /* The game also adds DAT_08c8bf70, which is 0 and never written. */
    return (uint32_t)t.year + t.month + t.day + t.hour + t.minute + t.second + t.microsecond;
}

/* ---- callbacks ---- */

/* FUN_0880568c: the HOME menu's "quit game". */
static int exit_callback(int count, int arg2, void *arg)
{
    sceKernelExitGame();
    return 0;
}

/* 0x000016AC: power events. Sets *state to 2 when resume completes (0x40000) and to
 * 1 while suspending (0x10000). */
static int power_callback(int count, int flags, void *arg)
{
    int *state = arg;
    if (flags & 0x40000)
        *state = 2;
    if (flags & 0x10000)
        *state = 1;
    return 0;
}

static int g_power_state[2]; /* DAT_08ccd820, DAT_08ccd824 */

/* FUN_088063a8. */
static void register_power_callback(SceKernelCallbackFunction fn, int *state)
{
    SceUID cb = sceKernelCreateCallback("PowerCB", fn, state);
    if (cb < 1)
        SDL_Log("[startup] CApplication::Initialize: sceKernelCreateCallback failed");
    else if (scePowerRegisterCallback(-1, cb) < 0)
        SDL_Log("[startup] CApplication::Initialize: scePowerRegisterCallback failed");
    *state = 0;
}

/* ---- CLoadModules (singleton at DAT_08c81be8) ---- */

typedef struct LoadModules {
    int loaded;
    void *jis2ucs; /* 128 KiB Shift-JIS -> UCS-2 table */
    void *ucs2jis; /* 128 KiB UCS-2 -> Shift-JIS table */
} LoadModules;

static LoadModules *g_load_modules;

/* Codec modules, loaded in this order and unloaded in reverse. */
static const int k_av_modules[] = {
    0x305, /* PSP_MODULE_AV_VAAC */
    0x301, /* PSP_MODULE_AV_SASCORE */
    0x300, /* PSP_MODULE_AV_AVCODEC */
    0x302, /* PSP_MODULE_AV_ATRAC3PLUS */
    0x304, /* PSP_MODULE_AV_MP3 */
    0x303, /* PSP_MODULE_AV_MPEGBASE */
};

/* The Shift-JIS conversion tables used by the text code (FUN_08b5219c). */
static const void *g_sjis_to_ucs, *g_ucs_to_sjis;

/* CLoadModules::GetInstance (FUN_0893fb4c) with its constructor (0x0013BD78). */
static LoadModules *load_modules_instance(void)
{
    if (!g_load_modules) {
        LoadModules *m = game_new(sizeof *m);
        if (m) {
            m->loaded = 0;
            m->jis2ucs = heap_alloc(&g_default_heap, 0x20000, 16, "CLoadModules", 0);
            m->ucs2jis = heap_alloc(&g_default_heap, 0x20000, 16, "CLoadModules", 0);
        }
        g_load_modules = m;
        if (!m)
            SDL_Log("[startup] static CLoadModules* CLoadModules::GetInstance(): allocation failed");
    }
    return g_load_modules;
}

/* 0x0013BD0C. */
static void load_modules_unload(LoadModules *m)
{
    for (int i = (int)SDL_arraysize(k_av_modules) - 1; i >= 0; i--)
        sceUtilityUnloadModule(k_av_modules[i]);
    m->loaded = 0;
}

/* CLoadModules::Load (FUN_0893fbd4). */
static int load_modules_load(LoadModules *m)
{
    if (m->loaded)
        return 1;
    for (size_t i = 0; i < SDL_arraysize(k_av_modules); i++)
        if (sceUtilityLoadModule(k_av_modules[i]) < 0) {
            load_modules_unload(m);
            return 0;
        }
    if (fileio_read_file("common/jis2ucs.bin", m->jis2ucs, 0x20000) != 0x20000 ||
        fileio_read_file("common/ucs2jis.bin", m->ucs2jis, 0x20000) != 0x20000) {
        load_modules_unload(m);
        return 0;
    }
    g_sjis_to_ucs = m->jis2ucs;
    g_ucs_to_sjis = m->ucs2jis;
    m->loaded = 1;
    return 1;
}

/* ---- controller (FUN_08b1ecb8) ---- */

/* Pad state globals around DAT_08cd2f64 / DAT_08cb78c0. The three masks are probably
 * the buttons that auto-repeat: everything but SELECT/START, the d-pad with L/R, and
 * the d-pad alone. */
static struct {
    uint32_t state[8];
    uint32_t mask_buttons;   /* 0xF3F0 */
    uint32_t mask_dpad_lr;   /* 0x03F0 */
    uint32_t mask_dpad;      /* 0x00F0 */
} g_pad;

static void pad_init(void)
{
    sceCtrlSetSamplingMode(1 /* analog */);
    memset(&g_pad, 0, sizeof g_pad);
    g_pad.mask_buttons = 0xF3F0;
    g_pad.mask_dpad_lr = 0x03F0;
    g_pad.mask_dpad = 0x00F0;
}

/* ---- CApplication::Init (0x00001714) ---- */

/* Returns 0 when it ran as far as the port goes. */
static int application_init(void)
{
    /* 1. FUN_08b3a26c: an empty hook. */

    /* 2. The exit callback, then two power callbacks (one per state flag). */
    SceUID cb = sceKernelCreateCallback("exit", exit_callback, NULL);
    sceKernelRegisterExitCallback(cb);
    register_power_callback(power_callback, &g_power_state[0]);
    register_power_callback(power_callback, &g_power_state[1]);

    /* 3. This thread uses the VFPU. */
    sceKernelChangeCurrentThreadAttr(0, 0x4000);

    /* 4. English text, cross confirms. */
    if (sceImposeSetLanguageMode(1, 1) != 0)
        SDL_Log("[startup] assertion failed: sceImposeSetLanguageMode(SCE_UTILITY_LANG_ENGLISH, ...) == 0");

    /* 5. Wait for the disc and mount it. */
    if (sceUmdCheckMedium() == 0)
        sceUmdWaitDriveStat(PSP_UMD_PRESENT);
    sceUmdActivate(1, "disc0:");
    sceUmdWaitDriveStat(PSP_UMD_READY);

    /* 6. The default heap: all of the user heap but 32 KiB, left for newlib. */
    uint32_t heap_size = USER_HEAP_KB * 1024 - 0x8000;
    void *heap_mem = game_memalign(16, heap_size);
    if (!heap_mem) {
        SDL_Log("[startup] assertion failed: pHeep (no memory for the default heap)");
        return -1;
    }
    heap_init(&g_default_heap, heap_mem, heap_size, "default heap");

    /* 7. A 2.5 MiB buffer kept in DAT_08ccd818 (new[]; first use not traced yet). */
    void *big_buffer = game_new_array(0x280000);
    (void)big_buffer;

    /* 8. The fast heap: video memory above the first 0xCC000 bytes (FUN_08b0f538). */
    uint32_t edram_size = sceGeEdramGetSize();
    uint8_t *edram = sceGeEdramGetAddr();
    heap_init(&g_fast_heap, edram + 0xCC000, edram_size - 0xCC000, "fast heap");

    /* 9. Seed the random numbers from the clock. */
    game_rng_seed(&g_rng, clock_seed());

    /* 10. File I/O, then the pack index (retried until it loads, like the game). */
    fileio_init();
    if (!gamedata_available())
        gamedata_open(g_game_elf_path);
    for (int tries = 0; !packindex_read("chexa.idx"); tries++)
        if (tries >= 3) {
            SDL_Log("[startup] PackFile::ReadIndex(\"chexa.idx\") keeps failing");
            return -1;
        }

    /* 11. The "boot" file set: fonts, Shift-JIS tables, map parameters, sound tables. */
    int boot_set = fileset_open("boot", &g_default_heap, 1, 0);
    if (boot_set < 0)
        SDL_Log("[startup] OpenFileSet(\"boot\") failed");

    /* 12. Codec modules and the Shift-JIS tables. */
    LoadModules *lm = load_modules_instance();
    if (!lm || !load_modules_load(lm))
        SDL_Log("[startup] CLoadModules::Load failed");

    /* 13. Controller. */
    pad_init();

    /* 14. CGraphics::GetInstance() and GU start-up. */
    Render *gfx = render_instance();
    if (!gfx) {
        SDL_Log("[startup] CGraphics::GetInstance: out of memory");
        return -1;
    }
    psp_gu_set_trace(g_startup_gu_trace_frames > 0);
    render_gu_init(gfx);

    /* 15. CSound: the sound library, its thread, the SE table and the system bank
     * (sound.c). Music and voices aren't ported. */
    sound_init();

    /* 16-21. The manager singletons aren't made here; nothing in the port needs them
     * at this point (docs/startup.md, "The end of CApplication::Init"): the GU state
     * (FUN_08b1f904), the save-data utility (FUN_08b24038), the texture manager
     * (FUN_08b1fd84: picture.c), library callbacks (FUN_08b08834, FUN_08b09830),
     * common/simple.gmo (FUN_08b22210), the game database (FUN_0889ea30: savedata.c),
     * FUN_0885c390, the shadow manager (FUN_08a70f1c), the scene file-set manager
     * (FUN_089f2ecc), CFontMngr (font.c, on first use), CPresetStage (FUN_08a35690),
     * the system sound bank (FUN_08b36470: sound_init) and
     * AssignSpecialBufferToUtilitySave (FUN_08805f38).
     *
     * The file sets are switched as the game does: "boot" is closed once the sound
     * tables (its only files that aren't loose pack entries too) and the Shift-JIS
     * tables are read, and "gamecommon" (the common menu parts, the result banners, the
     * system sound bank, the tutorial script) is read into the top of the default
     * heap. Every file in it is a loose entry too, so it only saves reads. */
    if (boot_set >= 0)
        fileset_close(boot_set);
    int common_set = fileset_open("gamecommon", &g_default_heap, 1, 0);
    if (common_set < 0)
        SDL_Log("[startup] OpenFileSet(\"gamecommon\") failed");
    SDL_Log("[startup] state: default heap %u KiB used of %u, fast heap %u KiB, gamecommon set slot %d, "
            "SJIS tables %s, first random number 0x%08X",
            (unsigned)(g_default_heap.used / 1024), (unsigned)(g_default_heap.size / 1024),
            (unsigned)(g_fast_heap.size / 1024), common_set,
            g_sjis_to_ucs && g_ucs_to_sjis ? "loaded" : "missing", (unsigned)game_rng_next(&g_rng));
    return 0;
}

/* ---- main loop ---- */

/* Battle Mode (2) or Story Mode (4) after the entrance or the System Menu's Load
 * Game; `loaded`: the save's data is already in. */
static int start_mode(SaveKind kind, bool loaded)
{
    if (kind == SAVE_BATTLE) {
        if (loaded && savedata_stock(STOCK_WEAPON, 0) == 0) {
            /* A Battle Data file written before the port kept the stock (the game
             * keeps "No Weapon" owned): give it a new game's. */
            SDL_Log("[startup] the save has no parts stock: a new Battle Mode game's");
            savedata_battle_mode_new();
        }
        /* The port's Shop unlock (not in the game, off by default): a new game and
         * every loaded save get what the Shop sells, bought for free. */
        if (shop_unlock_enabled)
            shop_unlock_all();
        battle_mode_start();
        return 2;
    }
    /* Story Mode: FUN_088d3d80 mode 0 (new) or 3 (Story Data loaded). */
    story_start(loaded);
    return 4;
}

/* The graphics part of CApplication::Start (FUN_08806960) and of the main loop
 * (FUN_088064b0). Runs until the exit callback ends the thread in sceKernelExitGame. */
static void main_loop(void)
{
    Render *gfx = render_instance();
    render_setup_display(gfx, 1);
    /* The root screen (FUN_088f1d98) sets a black clear colour and starts the entrance
     * as its state-3 child. When that ends it would open the next screens. */
    render_set_clear_color(gfx, 0);
    int entrance_running = 1;
    bool net_from_debug = false; /* Network Play opened by NET PLAY TEST */
    if (g_modelview_path || g_modelview_oke >= 0 || g_modelview_map >= 0) {
        modelview_start();
        entrance_running = 3;
    } else if (g_battle_mission >= 0) {
        savedata_new_game();
        savedata_story_preset();
        savedata_story_test_team();
        battle_mode_start_mission(g_battle_mission);
        entrance_running = 2;
    } else if (g_story_step >= 0) {
        story_start_at(g_story_step);
        entrance_running = 4;
    } else if (g_debug_menu) { /* the port's --debug-menu: the root test's CDebugMenu */
        debug_menu_start();
        entrance_running = 7;
    } else {
        entrance_start();
    }
    g_startup_stop_reason = "main loop: frames run until sceKernelExitGame";
    SDL_Log("[startup] CApplication::Start: display on; entering the main loop");
    for (uint32_t frame = 0;; frame++) {
        if (g_startup_gu_trace_frames > 0 && frame < (uint32_t)g_startup_gu_trace_frames)
            SDL_Log("[gu] ---- frame %u ----", (unsigned)frame);
        /* The pad, then the screens (the update command sent through the command
         * manager), with dt = the frame's vertical blanks / 60. Sound and timers aren't
         * ported. */
        int step = render_interval(gfx);
        uint64_t perf_t0 = PERF_BEGIN();
        pad_update(step);
        sound_update();
        float dt = (float)step * (1.0f / 60.0f);
        ui_clock_step(dt);
        int lobby_r = 1;
        int dbg;
        if (entrance_running == 3)
            modelview_update(dt);
        else if (entrance_running == 7 && (dbg = debug_menu_update(dt)) != DEBUG_MENU_RUNNING) {
            if (dbg == DEBUG_MENU_BATTLE_MODE) { /* CBattleModeFlow, then back to the menu */
                battle_mode_start();
                entrance_running = 8;
            } else if (dbg == DEBUG_MENU_BRIEFING) { /* CBriefingMngr, then back */
                battle_mode_start_story();
                entrance_running = 8;
            } else if (dbg == DEBUG_MENU_NET_PLAY) { /* CNetPlayFlow, then back */
                netplay_lobby_start(SAVE_BATTLE);
                net_from_debug = true;
                entrance_running = 5;
            } else { /* ENTRANCE, or cross: the game flow (FUN_088d2d30) */
                SDL_Log("[startup] debug menu: into the game flow");
                entrance_start();
                entrance_running = 1;
            }
        } else if (entrance_running == 8 && !battle_mode_update(dt)) {
            SDL_Log("[startup] BATTLE MODE / BRIEFING ended: back to the debug menu");
            debug_menu_resume();
            entrance_running = 7;
        }
        else if (entrance_running == 1 && !entrance_update(dt)) {
            if (entrance_network()) { /* Network Play with the loaded save */
                netplay_lobby_start(entrance_selection() == 1 ? SAVE_BATTLE : SAVE_STORY);
                entrance_running = 5;
            } else if (entrance_selection() == 1) {
                if (!entrance_loaded()) { /* Start Game: CCarnageHeart::Reinitialize */
                    savedata_new_game();
                    savedata_battle_mode_new(); /* FUN_088d3d80 mode 1 */
                    if (entrance_player_name()) /* phase 7's keyboard */
                        savedata_set_player_name(entrance_player_name(), false);
                }
                entrance_running = start_mode(SAVE_BATTLE, entrance_loaded());
            } else {
                entrance_running = start_mode(SAVE_STORY, entrance_loaded());
            }
        } else if (entrance_running == 5 && (lobby_r = netplay_lobby_update(dt)) != 1) {
            if (lobby_r == 2) { /* CNetPlayFlow mode 8: CNetPlayGameFlow, the Battle screen */
                netplay_battle_begin();
                battle_mode_start_net(!net_from_debug && entrance_selection() != 1);
                entrance_running = 6;
            } else if (net_from_debug) {
                SDL_Log("[startup] NET PLAY TEST ended: back to the debug menu");
                net_from_debug = false;
                debug_menu_resume();
                entrance_running = 7;
            } else {
                SDL_Log("[startup] Network Play ended: back to the title");
                entrance_start();
                entrance_running = 1;
            }
        } else if (entrance_running == 6 && !battle_mode_update(dt)) {
            netplay_battle_close(); /* CNetPlayFlow mode 10: the session ends */
            if (net_from_debug) { /* mode 0xB ends the flow: the debug menu's child */
                SDL_Log("[startup] NET PLAY TEST ended: back to the debug menu");
                net_from_debug = false;
                debug_menu_resume();
                entrance_running = 7;
            } else {
                SDL_Log("[startup] Network Play ended: back to the title");
                entrance_start();
                entrance_running = 1;
            }
        } else if ((entrance_running == 4 && !story_update(dt)) ||
                   (entrance_running == 2 && !battle_mode_update(dt))) {
            int loaded = battle_menu_take_loaded();
            if (loaded >= 0) { /* the System Menu's Load Game: CSystemMngr result 1 */
                SDL_Log("[startup] Load Game: into %s", loaded == SAVE_STORY ? "Story Mode" : "Battle Mode");
                entrance_running = start_mode((SaveKind)loaded, true);
            } else {
                SDL_Log("[startup] back to the title");
                entrance_start();
                entrance_running = 1;
            }
        }
        psp_perf_end(PERF_LOGIC, perf_t0);
        render_end_frame(gfx);
        if (frame + 1 == (uint32_t)g_startup_gu_trace_frames)
            psp_gu_set_trace(false);
    }
}

/* ---- main (0x0013BE0C) ---- */

static int game_main(int argc, char **argv)
{
    SDL_Log("[startup] main(argc=%d, argv[0]=\"%s\")", argc, argc > 0 ? argv[0] : "");
    /* FUN_08b46d74 -> FUN_08b46c48: runs the 26 static constructors in the table at
     * 0x0049BDF8, sorted by priority (all 0). They only set up font and text-style
     * globals (no imports) that nothing before the stop point reads; not written yet. */
    if (application_init() != 0)
        return 1;
    /* The CApplication object (0x00001C64), then its run loop (0x000024B0), which never
     * returns on the PSP. */
    main_loop();
    return 0;
}

/* ---- C runtime start-up ---- */

#define MAX_ARGS 20

/* user_main (0x0033642C), the SN Systems crt0 thread. */
static int user_main(SceSize args, void *argp)
{
    game_sbrk(0);

    /* argv: the NUL-separated strings of the argument block, at most 20. */
    char *argv[MAX_ARGS + 1];
    int argc = 0;
    char *p = argp;
    while (args > 0 && argc < MAX_ARGS && p < (char *)argp + args) {
        argv[argc++] = p;
        p += strlen(p) + 1;
    }
    argv[argc] = NULL;

    /* newlib's per-thread state (_REENT_INIT on the stack, pointed to by $k0+4), then
     * atexit(0x0034A5E8) and the empty _init (0x0034A5E0): the host C library already
     * has its own. */
    int status = game_main(argc, argv);
    g_startup_status = status;

    /* exit (0x0033CB68) would run the atexit handlers and unload the module; on the PSP
     * main never returns. */
    SDL_Log("[startup] main returned %d", status);
    return sceKernelExitDeleteThread(status);
}

int game_module_start(SceSize args, void *argp)
{
    sceKernelSetCompiledSdkVersion606(0x06060010);
    sceKernelSetCompilerVersion(0x00030306);
    SceUID th = sceKernelCreateThread("user_main", user_main, 0x20, 0x40000, 0x80000000, NULL);
    if (th >= 0)
        sceKernelStartThread(th, args, argp);
    return th < 0;
}
