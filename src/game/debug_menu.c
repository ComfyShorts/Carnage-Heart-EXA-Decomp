/* See debug_menu.h. Hand-written from CDebugMenu (ctor FUN_088b8434, size FUN_088b8544,
 * Entry FUN_088b8580, Update FUN_088b861c), the root test that builds it
 * (FUN_08a60ac8) and its sub-menus (SYSTEM FUN_08abc7d8, LAND FUN_08ae6ed8, SOUND TEST
 * FUN_08aa2d5c).
 *
 * A CDebugMenu holds items of (create, release, name). Its update draws each name with
 * the debug print (FUN_08b78250: the 8 x 8 font, white) at (0x30, 0x10 + 0x14 i) and
 * "*" at (0x10, same) on the cursor's row; up / down move the cursor (fresh presses,
 * wrapping); circle calls the item's create and runs what it returns as the menu's
 * child (state 2) until that ends, then calls its release and shows the menu again;
 * cross ends the menu. A sub-menu is another CDebugMenu run as a child.
 *
 * Items the port runs: ENTRANCE (the game flow, as at boot), DESIGN (a new Battle Mode
 * game's save set-up, then CDesignFlow: OKE Configuration), BATTLE MODE (the same
 * set-up, then CBattleModeFlow) and the SOUND TEST tools (debug_sound.c). The other tools aren't ported yet: circle on them
 * shows the port's note at the top right instead. */
#include "debug_menu.h"

#include <stddef.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "debug_sound.h"
#include "gamedata.h"
#include "oke_menu.h"
#include "pad.h"
#include "psp_shim.h"
#include "render.h"
#include "savedata.h"
#include "ui.h"

bool g_debug_menu;

#define FONT 0x0044CE78u     /* 0x08c50e78: 8 bytes a character from ' ' */
#define STAR 0x003DEF20u     /* 0x08be2f20: "*" */
#define MENU_X 0x30
#define STAR_X 0x10
#define ROW_Y0 0x10
#define ROW_DY 0x14

typedef enum {
    IT_NONE,     /* not ported yet */
    IT_SUB,      /* a sub-menu */
    IT_ENTRANCE,
    IT_DESIGN,
    IT_BATTLE_MODE,
    IT_SOUND_BGM, /* the SOUND TEST tools, in DEBUG_SOUND_* order */
    IT_SOUND_SE,
    IT_SOUND_VOICE,
} ItemKind;

typedef struct Menu Menu;
typedef struct Item {
    uint32_t name; /* the name's splat address */
    ItemKind kind;
    const Menu *sub;
} Item;
struct Menu {
    const Item *items;
    int count;
};

#define S(a) ((a) - 0x08804000u)

/* FUN_08abc7d8 */
static const Item k_system[] = {
    {S(0x08c3c600u), IT_NONE, NULL}, /* MODEL */
    {S(0x08c3c5f8u), IT_NONE, NULL}, /* PRIM */
    {S(0x08c3c5f0u), IT_NONE, NULL}, /* SPRITE */
    {S(0x08c40ee0u), IT_NONE, NULL}, /* UTILITY (FUN_08ae269c) */
    {S(0x08c3c5ecu), IT_NONE, NULL}, /* PAD */
    {S(0x08c3c5e4u), IT_NONE, NULL}, /* FONT */
    {S(0x08c3c5dcu), IT_NONE, NULL}, /* CHIP */
    {S(0x08c3c5d4u), IT_NONE, NULL}, /* EFFECT */
    {S(0x08c3c5c8u), IT_NONE, NULL}, /* OKE VIEW */
    {S(0x08c3c5a0u), IT_NONE, NULL}, /* GIM IMAGE VIEWER */
    {S(0x08c3c598u), IT_NONE, NULL}, /* ADHOC */
};
/* FUN_08ae6ed8 */
static const Item k_land[] = {
    {S(0x08c426d8u), IT_NONE, NULL}, /* STAGE OBJECT EDIT (FUN_08af15d8) */
    {S(0x08c413ccu), IT_NONE, NULL}, /* STAGE GENERATE (FUN_08ae70d8) */
};
/* FUN_08aa2d5c */
static const Item k_sound[] = {
    {S(0x08c3787cu), IT_SOUND_BGM, NULL},   /* BGM TEST (FUN_08bb8e50) */
    {S(0x08c37874u), IT_SOUND_SE, NULL},    /* SE TEST (FUN_08bb8d90) */
    {S(0x08c37868u), IT_SOUND_VOICE, NULL}, /* VOICE TEST (FUN_08bb8f0c) */
};
static const Menu k_system_menu = {k_system, 11};
static const Menu k_land_menu = {k_land, 2};
static const Menu k_sound_menu = {k_sound, 3};
/* FUN_08a60ac8: 13 items */
static const Item k_root[] = {
    {S(0x08c3c608u), IT_SUB, &k_system_menu},     /* SYSTEM (FUN_08abca0c) */
    {S(0x08c412e8u), IT_SUB, &k_land_menu},       /* LAND (FUN_08ae7000) */
    {S(0x08c275ecu), IT_ENTRANCE, NULL},          /* ENTRANCE */
    {S(0x08c2760cu), IT_NONE, NULL},              /* BRIEFING */
    {S(0x08c27604u), IT_DESIGN, NULL},            /* DESIGN */
    {S(0x08c27618u), IT_NONE, NULL},              /* BATTLE SCENE */
    {S(0x08c275e0u), IT_NONE, NULL},              /* OKE EDIT */
    {S(0x08c27628u), IT_NONE, NULL},              /* ADV TEST */
    {S(0x08c27634u), IT_BATTLE_MODE, NULL},       /* BATTLE MODE */
    {S(0x08c37888u), IT_SUB, &k_sound_menu},      /* SOUND TEST (FUN_08aa2e60) */
    {S(0x08c27640u), IT_NONE, NULL},              /* DIALOG TEST */
    {S(0x08c2764cu), IT_NONE, NULL},              /* ADV DEBUG FLAG */
    {S(0x08c2765cu), IT_NONE, NULL},              /* NET PLAY TEST */
};
static const Menu k_root_menu = {k_root, 13};

#define MAX_DEPTH 4

static struct {
    const Menu *menu[MAX_DEPTH];
    int cursor[MAX_DEPTH]; /* +0x24 of each */
    int depth;
    bool design;           /* DESIGN's OKE Configuration is the child */
    bool sound;            /* a SOUND TEST tool is the child */
    bool node_added;
    const char *note;
} g;

unsigned debug_font_row(int c, int r)
{
    if (c < 0x20 || c > 0x7F || r < 0 || r > 7)
        return 0;
    uint32_t a = FONT + (uint32_t)(c - 0x20) * 8u + (uint32_t)r;
    return (gamedata_word(a & ~3u, 0) >> (8 * (a & 3))) & 0xFFu;
}

/* FUN_08b78250 with colour 0xFFFFFFFF: the glyphs' set bits, a pixel each. */
static void debug_print(int x, int y, const char *s)
{
    for (; s && *s; s++, x += 8)
        for (int r = 0; r < 8; r++) {
            unsigned bits = debug_font_row((unsigned char)*s, r);
            for (int b = 0; b < 8; b++) {
                if (!(bits >> b & 1))
                    continue;
                int run = 1;
                while (b + run < 8 && (bits >> (b + run) & 1))
                    run++;
                ui_fill(x + b, y + r, run, 1, 0xFFFFFFFF);
                b += run - 1;
            }
        }
}

static const Menu *menu(void) { return g.menu[g.depth - 1]; }

const char *debug_menu_name(int i)
{
    const Menu *m = menu();
    if (i < 0 || i >= m->count)
        return NULL;
    return gamedata_string(m->items[i].name);
}

static void draw(void *ctx)
{
    (void)ctx;
    if (g.design) {
        oke_menu_draw();
        return;
    }
    if (g.sound) {
        ui_fill(0, 0, 480, 272, 0xFF000000);
        debug_sound_draw(debug_print);
        return;
    }
    ui_fill(0, 0, 480, 272, 0xFF000000); /* the root screen's black clear */
    const Menu *m = menu();
    for (int i = 0; i < m->count; i++) {
        int y = ROW_Y0 + ROW_DY * i;
        if (i == g.cursor[g.depth - 1])
            debug_print(STAR_X, y, gamedata_string(STAR));
        debug_print(MENU_X, y, gamedata_string(m->items[i].name));
    }
    if (g.note) /* the port's: the item isn't ported */
        debug_print(480 - 8 * 17, 0x10, g.note); /* top right: clear of the 13 rows */
}

void debug_menu_start(void)
{
    memset(&g.menu, 0, sizeof g.menu);
    memset(&g.cursor, 0, sizeof g.cursor);
    g.menu[0] = &k_root_menu;
    g.depth = 1;
    g.design = false;
    g.sound = false;
    g.note = NULL;
    /* the root test's save (FUN_08a60ac8 seeds cards, teams and a player name) isn't
     * ported: a new game stands in */
    savedata_new_game();
    if (!g.node_added)
        render_add_node(render_instance(), 2, draw, &g);
    g.node_added = true;
    SDL_Log("[debug] the debug menu (CDebugMenu, FUN_08a60ac8)");
}

static void leave(void)
{
    if (g.node_added)
        render_remove_node(render_instance(), &g);
    g.node_added = false;
}

void debug_menu_resume(void)
{
    if (!g.node_added)
        render_add_node(render_instance(), 2, draw, &g);
    g.node_added = true;
}

/* DESIGN / BATTLE MODE's set-up (0x08bb460c / 0x08bb4b54): a Battle Mode game's menu
 * limits (FUN_0895de04), parts on sale (FUN_08918d5c) and maps (FUN_0882f65c). */
static void battle_mode_setup(void)
{
    savedata_battle_mode_new();
}

int debug_menu_step_pad(float dt, const DebugPad *pad)
{
    unsigned pressed = pad->pressed;
    if (g.design) {
        int k = oke_menu_update(dt);
        if (k == 2) { /* Start Test Program: the debug menu has no test battle */
            SDL_Log("[debug] DESIGN: Start Test Program isn't run from the debug menu");
            oke_menu_resume();
        } else if (k == 0) {
            g.design = false;
            SDL_Log("[debug] DESIGN ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.sound) {
        if (!debug_sound_step(pad)) {
            g.sound = false;
            SDL_Log("[debug] the sound test ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    const Menu *m = menu();
    int *cur = &g.cursor[g.depth - 1];
    if (pressed & PSP_CTRL_CIRCLE) { /* 0x2000 */
        const Item *it = &m->items[*cur];
        g.note = NULL;
        switch (it->kind) {
        case IT_SUB:
            if (g.depth < MAX_DEPTH) {
                g.menu[g.depth] = it->sub;
                g.cursor[g.depth] = 0;
                g.depth++;
            }
            break;
        case IT_ENTRANCE:
            leave();
            return DEBUG_MENU_ENTRANCE;
        case IT_DESIGN:
            battle_mode_setup();
            oke_menu_open();
            g.design = true;
            break;
        case IT_SOUND_BGM:
        case IT_SOUND_SE:
        case IT_SOUND_VOICE:
            debug_sound_open((int)(it->kind - IT_SOUND_BGM));
            g.sound = true;
            break;
        case IT_BATTLE_MODE:
            battle_mode_setup();
            leave();
            return DEBUG_MENU_BATTLE_MODE;
        default:
            g.note = "(not ported yet)";
            SDL_Log("[debug] %s isn't ported", debug_menu_name(*cur));
            break;
        }
    } else if (pressed & PSP_CTRL_UP) { /* 0x10 */
        *cur = *cur < 1 ? m->count - 1 : *cur - 1;
        g.note = NULL;
    } else if (pressed & PSP_CTRL_DOWN) { /* 0x40 */
        *cur = *cur < m->count - 1 ? *cur + 1 : 0;
        g.note = NULL;
    }
    /* cross (0x4000) ends this menu: a sub-menu goes back to its parent, the top menu
     * to the root screen's game flow (FUN_088f1d98's mode 0 -> 3) */
    if (pressed & PSP_CTRL_CROSS) {
        g.note = NULL;
        if (g.depth > 1) {
            g.depth--;
        } else {
            leave();
            return DEBUG_MENU_LEAVE;
        }
    }
    return DEBUG_MENU_RUNNING;
}

int debug_menu_step(float dt, unsigned pressed)
{
    DebugPad pad = {pressed, pressed, pressed};
    return debug_menu_step_pad(dt, &pad);
}

int debug_menu_update(float dt)
{
    DebugPad pad = {0, 0, 0};
    for (unsigned bit = 1; bit <= PSP_CTRL_SQUARE; bit <<= 1) {
        if (pad_pressed(bit))
            pad.pressed |= bit;
        if (pad_repeat(bit))
            pad.repeat |= bit;
        if (pad_trigger(bit))
            pad.trigger |= bit;
    }
    return debug_menu_step_pad(dt, &pad);
}

int debug_menu_depth(void) { return g.depth; }
int debug_menu_cursor(void) { return g.cursor[g.depth - 1]; }
int debug_menu_count(void) { return menu()->count; }
const char *debug_menu_note(void) { return g.note ? g.note : ""; }
bool debug_menu_in_design(void) { return g.design; }
bool debug_menu_in_sound(void) { return g.sound; }
