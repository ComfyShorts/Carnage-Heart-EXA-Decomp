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
 * set-up, then CBattleModeFlow) the SOUND TEST tools (debug_sound.c), DIALOG TEST, SYSTEM > PAD, SYSTEM > MODEL (its empty
 * screen), SYSTEM > PRIM (its shapes and grid), SYSTEM > SPRITE, SYSTEM > FONT, SYSTEM > CHIP, SYSTEM > EFFECT and
 * UTILITY > OSK. The other tools aren't ported yet: circle on them
 * shows the port's note at the top right instead. */
#include "debug_menu.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle.h"
#include "debug_sound.h"
#include "fileio.h"
#include "font.h"
#include "gamedata.h"
#include "gmo.h"
#include "gu.h"
#include "heap.h"
#include "oke_menu.h"
#include "oke_parts.h"
#include "oke_script.h"
#include "oke_soft.h"
#include "osk.h"
#include "pad.h"
#include "pgchip_edit.h"
#include "picture.h"
#include "psp_shim.h"
#include "render.h"
#include "savedata.h"
#include "ui.h"
#include "adhoc_lan.h"
#include "okemodel.h"
#include "debug_okeedit.h"
#include "debug_stagegen.h"
#include "debug_stageobj.h"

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
    IT_BRIEFING,
    IT_ADV_FLAG,
    IT_NET_PLAY,
    IT_OKE_EDIT,
    IT_STAGE_GENERATE,
    IT_STAGE_OBJECT,
    IT_SOUND_BGM, /* the SOUND TEST tools, in DEBUG_SOUND_* order */
    IT_SOUND_SE,
    IT_SOUND_VOICE,
    IT_PAD_TEST,
    IT_OSK,
    IT_MSGDIALOG,
    IT_DIALOG_TEST,
    IT_MODEL,
    IT_PRIM,
    IT_SPRITE,
    IT_FONT,
    IT_CHIP,
    IT_EFFECT,
    IT_OKE_VIEW,
    IT_GIM,
    IT_ADHOC,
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

/* UTILITY (FUN_08ae25bc): the PSP's system dialogs */
static const Item k_utility[] = {
    {S(0x08c40ed4u), IT_MSGDIALOG, NULL}, /* MSGDIALOG (FUN_08bc06dc, update FUN_08bc0428) */
    {S(0x08c40ed0u), IT_OSK, NULL},  /* OSK (FUN_08bc0780, update FUN_08bc05a8) */
};
static const Menu k_utility_menu = {k_utility, 2};
/* FUN_08abc7d8 */
static const Item k_system[] = {
    {S(0x08c3c600u), IT_MODEL, NULL}, /* MODEL (FUN_08bbd6a4, update FUN_08bb9248) */
    {S(0x08c3c5f8u), IT_PRIM, NULL},  /* PRIM (FUN_08bbd78c, update FUN_08bb9f0c) */
    {S(0x08c3c5f0u), IT_SPRITE, NULL}, /* SPRITE (FUN_08bbd880, update FUN_08bb9ba4) */
    {S(0x08c40ee0u), IT_SUB, &k_utility_menu}, /* UTILITY (FUN_08ae269c) */
    {S(0x08c3c5ecu), IT_PAD_TEST, NULL}, /* PAD (FUN_08bbd9ec, update FUN_08bbae58) */
    {S(0x08c3c5e4u), IT_FONT, NULL}, /* FONT (FUN_08bbda90, update FUN_08bbccd4) */
    {S(0x08c3c5dcu), IT_CHIP, NULL}, /* CHIP (FUN_08bbdc04, update FUN_08bbd294) */
    {S(0x08c3c5d4u), IT_EFFECT, NULL}, /* EFFECT (FUN_08bbddac, update FUN_08bba528) */
    {S(0x08c3c5c8u), IT_OKE_VIEW, NULL}, /* OKE VIEW (FUN_08bbdf90, update FUN_08bbac00) */
    {S(0x08c3c5a0u), IT_GIM, NULL}, /* GIM IMAGE VIEWER (FUN_08bbe7f0, update FUN_08bbe15c) */
    {S(0x08c3c598u), IT_ADHOC, NULL}, /* ADHOC (FUN_08bbef30, update FUN_08bbe9f8) */
};
/* FUN_08ae6ed8 */
static const Item k_land[] = {
    {S(0x08c426d8u), IT_STAGE_OBJECT, NULL}, /* STAGE OBJECT EDIT (FUN_08af15d8, debug_stageobj.c) */
    {S(0x08c413ccu), IT_STAGE_GENERATE, NULL}, /* STAGE GENERATE (FUN_08ae70d8, debug_stagegen.c) */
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
    {S(0x08c2760cu), IT_BRIEFING, NULL},          /* BRIEFING (0x08bb47e0) */
    {S(0x08c27604u), IT_DESIGN, NULL},            /* DESIGN */
    {S(0x08c27618u), IT_NONE, NULL},              /* BATTLE SCENE */
    {S(0x08c275e0u), IT_OKE_EDIT, NULL},          /* OKE EDIT (0x08bb44c0, debug_okeedit.c) */
    {S(0x08c27628u), IT_NONE, NULL},              /* ADV TEST */
    {S(0x08c27634u), IT_BATTLE_MODE, NULL},       /* BATTLE MODE */
    {S(0x08c37888u), IT_SUB, &k_sound_menu},      /* SOUND TEST (FUN_08aa2e60) */
    {S(0x08c27640u), IT_DIALOG_TEST, NULL},       /* DIALOG TEST (FUN_08bb4d34) */
    {S(0x08c2764cu), IT_ADV_FLAG, NULL},          /* ADV DEBUG FLAG (0x08bb4dc0) */
    {S(0x08c2765cu), IT_NET_PLAY, NULL},          /* NET PLAY TEST (0x08bb4e4c) */
};
static const Menu k_root_menu = {k_root, 13};

#define MAX_DEPTH 4

static struct {
    const Menu *menu[MAX_DEPTH];
    int cursor[MAX_DEPTH]; /* +0x24 of each */
    int depth;
    bool design;           /* DESIGN's OKE Configuration is the child */
    bool sound;            /* a SOUND TEST tool is the child */
    bool pad_test;         /* SYSTEM > PAD is the child */
    bool osk;              /* UTILITY > OSK is the child */
    char osk_text[0xD];    /* its text (DAT_08cd2080), kept between opens */
    bool dialog_test;      /* DIALOG TEST is the child */
    UiAsk dialog;          /* its CDialogWnd */
    bool model;            /* SYSTEM > MODEL is the child */
    bool model_list;       /* its list (model.txt was found): not ported */
    bool prim;             /* SYSTEM > PRIM is the child */
    Gmo *prim_shape[4];    /* its shapes: common/simple.gmo's models 0-3 */
    float prim_rot[2];     /* its camera's turn about x and y (CCamera +0x10, +0x14) */
    bool sprite;           /* SYSTEM > SPRITE is the child */
    Picture *sprite_pic;   /* its picture (+0x1240): title/logo_a.gim */
    bool font;             /* SYSTEM > FONT is the child */
    int font_turn;         /* +0x11e0: the layout direction, 0-3 (circle) */
    int font_clip;         /* +0x11e4: ClipDraw in the screen's box (triangle) */
    int font_space;        /* +0x11e8: spacing after characters and lines, 0-16 (square) */
    int font_size;         /* +0x11ec: the characters' size, 8-72 (R) */
    int font_color;        /* +0x11f0: the colour, 0-4 (L) */
    int font_id;           /* +0x81204: the font (left / right never move it from 0) */
    bool font_cached;      /* +0x81200: the text is drawn from its recorded list */
    void *font_list;       /* +0x1200: that list, 0x80000 bytes */
    bool chip;             /* SYSTEM > CHIP is the child */
    PgChipCommand chip_cmd; /* +0x1200: its chip */
    bool chip_cursor;      /* +0x1224: its cursor shown (circle) */
    bool effect;           /* SYSTEM > EFFECT is the child */
    int fx_id;             /* +0x8404: the effect to play (L / R) */
    float fx_at[3];        /* +0x8440: where it plays (the matrix +0x8410's translation) */
    float fx_rot[2];       /* its camera's turn (CCamera +0x8450 +0x10, +0x14) */
    FreeFx fx[0x200];      /* the CEffectMgr's (+0x5350) effects, in play order */
    int fx_count;          /* +0x5350 +0x68 */
    int fx_shown_id, fx_shown_num; /* the line printed by this frame's update */
    bool oke_view;         /* SYSTEM > OKE VIEW is the child */
    OkeModel *ov_model;    /* its CBattleOke's (+0x5300) model: card 0's */
    int ov_body;           /* that card's body, -1 for none */
    float ov_rot[2];       /* its camera's turn (CCamera +0x13850 +0x10, +0x14) */
    bool gim;              /* SYSTEM > GIM IMAGE VIEWER is the child */
    int gim_id;            /* +0xbe8: the interface picture shown (0-0x2F1) */
    int gim_color;         /* +0xbec: the clear colour's place in its list of 6 */
    int gim_x, gim_y;      /* +0xbf0 / +0xbf4: the sprite's corner (+0x1d80 / +0x1d84) */
    float gim_scale;       /* +0xbfc: circle / triangle's size factor */
    int gim_w, gim_h;      /* the sprite's drawn size (+0x1db0 / +0x1db4) */
    int gim_shown_id;      /* the id printed by this frame's update */
    Picture *gim_pic;      /* +0x1dd0: the picture (released on a change, as the game) */
    bool msgdlg;           /* UTILITY > MSGDIALOG is the child */
    int md_state;          /* its +0x14: 0 open the error, 2 then the question, 3 wait, 1 end */
    int md_kind;           /* the PSP's message dialog (port stand-in): 0 closed, 1 error, 2 yes / no */
    int md_cursor;         /* 0 Yes, 1 No */
    int md_result;         /* buttonPressed (+0x250): 1 yes, 2 no, 3 back */
    int md_shown;          /* dialogs shown (port counter) */
    char md_text[0x200];   /* the message (+0x4c) */
    bool adv_flag;         /* ADV DEBUG FLAG is the child */
    int af_state;          /* its +0x14: 0 first frame, 1 running, 2 end */
    int af_cursor;         /* its +0x18: the row, 0-2 */
    bool adhoc;            /* SYSTEM > ADHOC is the child */
    int ah_ctl;            /* its NET::CAdhocctl's state (+0x198 +0x20): 1 out, 7 dialog, 3 / 2 in */
    float ah_dialog_t;     /* seconds the connect dialog (stand-in) has been up, -1 closed */
    AdhocLan *ah_lan;      /* the group on the home network while in it */
    int ah_pdp;            /* +0x354: -1 no PDP socket, 1 open, 2 deleted (the id is kept) */
    int ah_match;          /* the first matching context's state: 1 off, 2 host, 3 client */
    int ah_sent, ah_recv, ah_hellos; /* datagrams sent, read and hellos heard (port counters) */
    char ah_error[96];     /* why joining failed (the stand-in dialog shows it) */
    uint8_t stick_lx, stick_ly; /* the stick, after the menus' dead zone */
    /* The screen's clear colour (CRender +0x4F8, FUN_08b2027c): the root screen sets 0
     * (black, no colour clear), MODEL sets 0x800000 and nothing sets it back, so the
     * debug menu and its later tools are drawn on dark blue after MODEL. */
    uint32_t clear;
    DebugPad pad;          /* its buttons of this frame */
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

/* FUN_08b78250: the glyphs' set bits, a pixel each. */
void debug_print_color(int x, int y, uint32_t color, const char *s)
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
                ui_fill(x + b, y + r, run, 1, color);
                b += run - 1;
            }
        }
}

static void debug_print(int x, int y, const char *s) { debug_print_color(x, y, 0xFFFFFFFFu, s); }

/* SYSTEM > PAD (FUN_08bbae58): five rows of the pad's state, each a label at x 0 and the
 * name of each of 14 buttons at x 0x40 + 0x10 k when that state holds: held ("Push"),
 * released this frame ("Up"), pressed this frame ("One"), the auto-repeat ("Repeat")
 * and FUN_08b0eaf4 ("Delay"; the port's pad_trigger, which is a fresh press: what the
 * game's means by "Delay" wasn't read). Cross (a fresh press) ends it. */
static const uint32_t k_pad_label[5] = {S(0x08c3c6ecu), S(0x08c3c730u), S(0x08c3c734u), S(0x08c3c73cu),
                                        S(0x08c3c744u)};
static const struct {
    uint32_t bit, name;
} k_pad_buttons[14] = {
    {0x1, S(0x08c3c6f4u)},     {0x8, S(0x08c3c6f8u)},     {0x10, S(0x08c3c6fcu)},    {0x20, S(0x08c3c700u)},
    {0x40, S(0x08c3c704u)},    {0x80, S(0x08c3c708u)},    {0x100, S(0x08c3c70cu)},   {0x200, S(0x08c3c710u)},
    {0x1000, S(0x08c3c714u)},  {0x2000, S(0x08c3c718u)},  {0x4000, S(0x08c3c71cu)},  {0x8000, S(0x08c3c720u)},
    {0x10000, S(0x08c3c724u)}, {0x20000, S(0x08c3c728u)},
};

static unsigned pad_row_bits(int row)
{
    switch (row) {
    case 0: return g.pad.held;
    case 1: return g.pad.released;
    case 2: return g.pad.pressed;
    case 3: return g.pad.repeat;
    default: return g.pad.trigger;
    }
}

static void pad_test_draw(void)
{
    for (int row = 0; row < 5; row++) {
        int y = 0x10 * row;
        debug_print(0, y, gamedata_string(k_pad_label[row]));
        unsigned bits = pad_row_bits(row);
        for (int k = 0; k < 14; k++)
            if (bits & k_pad_buttons[k].bit)
                debug_print(0x40 + 0x10 * k, y, gamedata_string(k_pad_buttons[k].name));
    }
}

static const char *pad_test_line(int row)
{
    static char line[96];
    if (row < 0 || row > 4)
        return NULL;
    snprintf(line, sizeof line, "%s", gamedata_string(k_pad_label[row]));
    unsigned bits = pad_row_bits(row);
    for (int k = 0; k < 14; k++)
        if (bits & k_pad_buttons[k].bit) {
            size_t n = strlen(line);
            snprintf(line + n, sizeof line - n, " %s", gamedata_string(k_pad_buttons[k].name));
        }
    return line;
}

/* DIALOG TEST (FUN_088b896c; its screen FUN_088b8b38, window +0x1180: ctor FUN_088b8c7c,
 * update FUN_088b8e74, draw FUN_088b8f1c). The screen clears to 0x800000 (a dark
 * blue, FUN_08b7694c) and prints "No.%d:%d:%d" (0x08be2f68) of +0x24 - 1, +0x28 and
 * +0x20 at (0x14, 4); nothing read changes those from 0, so it reads "No.-1:0:0".
 * Circle opens a CDialogWnd (FUN_088c0ba0 with no text, type 1: one OK button) on the
 * window stack; the dialog runs as the game's other dialogs. Cross ends the test. */
static const char *dialog_test_title(void)
{
    static char line[48];
    const char *f = gamedata_string(S(0x08be2f68u));
    int n = 0;
    for (const char *p = f; *p; p++)
        if (*p == '%')
            n += p[1] == 'd' ? 1 : 100;
    if (n == 3)
        snprintf(line, sizeof line, f, 0 - 1, 0, 0);
    else
        line[0] = 0;
    return line;
}

static void dialog_test_open(void)
{
    ui_ask_open(&g.dialog, "", "OK", NULL, 0);
    SDL_Log("[debug] DIALOG TEST: the dialog (CDialogWnd type 1, no text)");
}

static void dialog_test_draw(void)
{
    ui_fill(0, 0, 480, 272, 0xFF800000); /* clear colour 0x800000 (ABGR) */
    debug_print(0x14, 4, dialog_test_title());
    ui_ask_draw(&g.dialog);
}

/* SYSTEM > MODEL (ctor FUN_08bbd6a4, update FUN_08bb9248, vtables at splat 0x49bdf8 +
 * 0x2530 / 0x2560). On its first frame it sets up a camera and a light, clears the
 * screen to 0x800000 (FUN_08b2027c) and reads "model.txt" (0x08c3c674) as a list of
 * lines (CStrRead FUN_08b0f2a8: 0 lines when the file isn't there, FUN_08b12a60 < 0).
 * With lines it shows them as a list (state 1: names at (0x30, 0x10 + 0x18 i), "*" at
 * x 0x10, up / down, circle loads that model); without, it goes straight to the
 * viewer (state 3), which turns the model with the d-pad (cross held: right / left
 * about the third axis) and ends on a fresh cross (state 2). The owner's disc has no
 * model.txt (not in the pack), so the game shows an empty dark blue screen until
 * cross; the port does the same. The list and the model viewer aren't ported. */
static void model_test_open(void)
{
    g.model = true;
    g.clear = 0x800000; /* FUN_08b2027c: kept after MODEL ends */
    g.model_list = fileio_file_size(gamedata_string(S(0x08c3c674u))) >= 0;
    SDL_Log("[debug] MODEL: %s", g.model_list ? "model.txt found: its list isn't ported (empty viewer)"
                                              : "no model.txt: the empty viewer, as the game");
}

/* The screen as CRender clears it: its colour (ABGR), or black for 0 (no colour clear:
 * the port shows black, as for the root screen). */
static void fill_clear(void)
{
    ui_fill(0, 0, 480, 272, 0xFF000000u | (g.clear & 0xFFFFFFu));
}

static void model_test_draw(void)
{
    fill_clear();
}

/* SYSTEM > PRIM (ctor FUN_08bbd78c, update FUN_08bb9f0c, its vtables at splat 0x49bdf8 +
 * 0x25b0 / 0x25e0). State 0 builds a scene: a CCamera pass (FUN_08b08708: 30-degree
 * field, near 1, far 1000) whose matrix the camera at +0x5480 writes each frame, an
 * ambient 0xFF404040 and a directional light (unused: every object turns lighting off),
 * four CPrimitive objects (FUN_08b222fc) showing common/simple.gmo's models 0-3
 * (FUN_08b223ac; the file's five models are loaded at start-up by FUN_08b22210) at x
 * -4, 0, 4 and 8, and a grid object (FUN_08b21bac: 16 x 16, white). The scene is drawn
 * until a fresh cross (state 2 -> 1, the end). It doesn't set the clear colour.
 *
 * The camera (FUN_08b0efe8, update FUN_08b0f0b4): position (0, 0, -16), turn (0, 0, 0),
 * scale 1. Each frame FUN_08b0eeb4 turns it by the frame's time (radians a second)
 * with the stick read after the menus' dead zone (FUN_08b1ed50: within 64 of the
 * centre reads 0x80): the vertical stick above 0xA0 adds to the x turn and below 0x60
 * takes from it; the horizontal stick does the same to the y turn. Its matrix
 * (FUN_08b0f1c4) is the scale, then the x, y and z turns (FUN_08b78948: x first), then
 * the position as the translation; the pass uses it as the view, as part_view.c does
 * (-16 back is the CCamera's own default, FUN_08b0811c).
 *
 * A CPrimitive's draw (FUN_08b2233c): patch division 4 x 4 (FUN_08b75fec), lighting,
 * texturing and fog off, the model with the object's matrix. The grid's draw
 * (FUN_08b21bfc): lighting, fog and texturing off, then for each of 16 x 16 cells at
 * (i - 8, 0, j - 8) two white lines of length 1 through the cell's point, along x
 * (0x08c8d3c0) and along z (0x08c8d3a0): unit squares from -8.5 to 7.5.
 *
 * Not read: what the two model flags cleared after loading do (FUN_08b09e78 bits 1 and
 * 2 of CGmo +0x2e); the culling and depth state the pass draws with (the port: no
 * culling, depth test on, as part_view.c). */
#define PRIM_FILE S(0x08c4959cu) /* "common/simple.gmo" */
#define PRIM_CAM_BACK 16.0f      /* 0xc1800000 */

static void prim_test_open(void)
{
    g.prim = true;
    g.prim_rot[0] = g.prim_rot[1] = 0.0f;
    int loaded = 0;
    for (int i = 0; i < 4; i++) {
        g.prim_shape[i] = gmo_load_model(gamedata_string(PRIM_FILE), i);
        loaded += g.prim_shape[i] != NULL;
    }
    SDL_Log("[debug] PRIM: %d of 4 shapes from %s", loaded, gamedata_string(PRIM_FILE));
}

static void prim_test_close(void)
{
    for (int i = 0; i < 4; i++) {
        gmo_free(g.prim_shape[i]);
        g.prim_shape[i] = NULL;
    }
    g.prim = false;
}

/* FUN_08b0eeb4: the debug camera's turn by the stick */
static void debug_cam_turn(float rot[2], float dt)
{
    if (g.stick_ly > 0xA0)
        rot[0] += dt;
    else if (g.stick_ly < 0x60)
        rot[0] -= dt;
    if (g.stick_lx < 0x60)
        rot[1] -= dt;
    else if (g.stick_lx > 0xA0)
        rot[1] += dt;
}

static void prim_test_turn(float dt) { debug_cam_turn(g.prim_rot, dt); }

/* The CCamera pass with the debug camera's view (FUN_08b0f1c4), and the state the
 * port draws its scene with (see PRIM above). */
static void debug_cam_begin(const float rot[2])
{
    fill_clear();
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(30.0f, 480.0f / 272.0f, 1.0f, 1000.0f); /* 0x3f05f92d rad, 0x3fe1e1e2 */
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 back = {0.0f, 0.0f, -PRIM_CAM_BACK};
    sceGumTranslate(&back);
    sceGumRotateY(rot[1]); /* gum order: the x turn reaches a vertex first */
    sceGumRotateX(rot[0]);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGuShadeModel(1);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_FOG);
}

/* The grid object (FUN_08b21bfc, see PRIM above). */
static void debug_grid_draw(void)
{
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_TEXTURE_2D);
    float *line = sceGuGetMemory(2 * 2 * 3 * sizeof(float));
    if (!line)
        return;
    const float xz[12] = {-0.5f, 0, 0, 0.5f, 0, 0, 0, 0, -0.5f, 0, 0, 0.5f};
    memcpy(line, xz, sizeof xz);
    sceGuColor(0xFFFFFFFF);
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            ScePspFVector3 at = {(float)(i - 8), 0.0f, (float)(j - 8)};
            sceGumTranslate(&at);
            sceGumUpdateMatrix();
            sceGuDrawArray(GU_LINES, GU_VERTEX_32BITF, 2, NULL, line);
            sceGuDrawArray(GU_LINES, GU_VERTEX_32BITF, 2, NULL, line + 6);
        }
}

static void debug_cam_end(void)
{
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}

static void prim_test_draw(void)
{
    debug_cam_begin(g.prim_rot);
    sceGuPatchDivision(4, 4);
    for (int i = 0; i < 4; i++) {
        if (!g.prim_shape[i])
            continue;
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        ScePspFVector3 at = {-4.0f + 4.0f * (float)i, 0.0f, 0.0f};
        sceGumTranslate(&at);
        gmo_draw(g.prim_shape[i]);
    }
    debug_grid_draw();
    debug_cam_end();
}

/* SYSTEM > SPRITE (ctor FUN_08bbd880, update FUN_08bb9ba4, its vtables at splat
 * 0x49bdf8 + 0x2570 / 0x25a0). The ctor reads "title/logo_a.gim" (0x08c3c684) into a
 * picture named "logo_a" (FUN_08b1fa24) at +0x1240. State 0 sets up two CSpriteObjects
 * (ctor FUN_08b210d4: position 0, colour 0xFFFFFFFF, no picture) with that picture;
 * FUN_08b2116c sets each one's source size (+0x28 / +0x2c) and drawn size (+0x30 /
 * +0x34) to the picture's and its source corner (+0x38 / +0x3c) to 0:
 *   - +0x11a0: at (16, 16), z 16, drawn at half the size (FUN_08b211f8 / FUN_08b21248);
 *   - +0x11f0: at (0, 0), z 18, colour 0x80FFFFFF, its source the middle half of the
 *     picture (size w / 2 x h / 2 from (w / 4, h / 4), FUN_08b212a8 .. FUN_08b212a0)
 *     drawn at the full size.
 * Both go into a sprite list (FUN_08b20d04 / FUN_08b20fb4) whose draw (FUN_08b20ddc)
 * sorts them by z, smaller first, and draws each (FUN_08b212d8: texturing on with its
 * picture, its colour, sceGuSpriteMode + sceGuDrawSprite of the source rectangle to
 * the drawn size, no flip or turn). The clear colour is set to 0x800000 (kept after,
 * as MODEL's). A fresh cross ends it (state 2 -> 1). Not read: the blend state the
 * sprites are drawn with (the port: CPicture's default, alpha). */
#define SPRITE_FILE S(0x08c3c684u) /* "title/logo_a.gim" */

static void sprite_test_open(void)
{
    g.sprite = true;
    g.clear = 0x800000; /* FUN_08b2027c */
    g.sprite_pic = picture_load(gamedata_string(SPRITE_FILE));
    SDL_Log("[debug] SPRITE: %s %s", gamedata_string(SPRITE_FILE), g.sprite_pic ? "loaded" : "not found");
}

static void sprite_test_close(void)
{
    picture_release(g.sprite_pic);
    g.sprite_pic = NULL;
    g.sprite = false;
}

static void sprite_test_draw(void)
{
    fill_clear();
    Picture *p = g.sprite_pic;
    if (!p)
        return;
    int w = picture_width(p), h = picture_height(p);
    /* z 16 first, then z 18 over it */
    picture_draw_ex(p, 16, 16, 16, w / 2, h / 2, 0, 0, w, h, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_ex(p, 0, 0, 18, w, h, w / 2 / 2, h / 2 / 2, w / 2, h / 2, BLEND_ALPHA, 0x80FFFFFF, 0, 0, 0, 0);
}

/* SYSTEM > FONT (ctor FUN_08bbda90, update FUN_08bbccd4, its vtables at splat 0x49bdf8 +
 * 0x2710 / 0x2740; the text object at +0x11c0: vtable 0x26b0, draw FUN_08bbc97c). The
 * ctor sets the settings below to 0 (size 16) and makes an FSTRING::CStyle at +0x81208
 * (FUN_08b15df0: font 0, spacing 0, colour 0xFFFFFFFF, mode 0). State 0 puts the text
 * object in a sprite list drawn by a CCamera pass and sets the clear colour to
 * 0xFF800000 (dark blue; kept after, as MODEL's); state 2 reads fresh presses
 * (FUN_08b0ea34) each frame:
 *   - cross: the end (state 1);
 *   - circle: the direction + 1, of 4;  triangle: ClipDraw on / off;
 *   - square: the spacing + 1, of 17;   R: the size (s - 6) % 65 + 8 (+2, 8 to 72);
 *   - L: the colour + 1, of 5;
 *   - select: all back to the start (size 16), the list dropped;
 *   - start: with no list, the text's draw is recorded into a call list (sceGuStart(1,
 *     +0x1200, 0x80000) .. sceGuFinish) that is then drawn instead (sceGuCallList), so
 *     later changes don't show; with one, back to drawing live;
 *   - left / right: the font, but each only moves it toward 0 (left: n - 1 if above 0,
 *     else 0; right: n + 1 if below 0, else 0), so it stays 0.
 * The draw sets the style each frame: font, single-byte width size / 2, double-byte
 * width and height size, both spacings the square setting, the colour (0 white,
 * 1 0xFF4040FF, 2 0xFF40FF40, 3 0xFFFF4040, 4 0xFF101010) and the direction as the mode;
 * then it draws the text at 0x08c3c74c (the screen's Japanese instructions, then
 * half-width katakana and digits) from the corner the direction starts in, z -2048:
 * with FSTRING::Draw (FUN_08b161d0) or, clipped, ClipDraw (FUN_08b164c4) in the
 * screen's box (480 x 272, or 272 x 480 turned). */
#define FONT_TEXT S(0x08c3c74cu)
#define FONT_LIST_SIZE 0x80000

static void font_test_reset(void)
{
    g.font_turn = g.font_clip = g.font_space = g.font_color = 0;
    g.font_size = 0x10;
    g.font_cached = false;
    g.font_id = 0;
}

static void font_test_open(void)
{
    g.font = true;
    font_test_reset();
    g.font_list = heap_alloc(&g_default_heap, FONT_LIST_SIZE, 0x40, "FONT list", 0);
    g.clear = 0xFF800000u; /* FUN_08b2027c */
    SDL_Log("[debug] FONT: the text at 0x08c3c74c, %d bytes", (int)strlen(gamedata_string(FONT_TEXT)));
}

static void font_test_close(void)
{
    if (g.font_list)
        heap_free(&g_default_heap, g.font_list);
    g.font_list = NULL;
    g.font_cached = false;
    g.font = false;
}

static TextStyle font_test_style(void)
{
    static const uint32_t color[5] = {0xFFFFFFFFu, 0xFF4040FFu, 0xFF40FF40u, 0xFFFF4040u, 0xFF101010u};
    int c = g.font_color >= 0 && g.font_color < 5 ? g.font_color : 0;
    return text_style(g.font_id, g.font_size / 2, g.font_size, g.font_size, g.font_space, g.font_space, color[c],
                      g.font_turn >= 0 && g.font_turn <= 3 ? g.font_turn : 0);
}

/* FUN_08bbc97c's text: the corner it starts in and the box, by the direction */
static void font_test_place(int *x, int *y, int *w, int *h)
{
    switch (g.font_turn) {
    case 1: *x = 0; *y = 0x110; *w = 0x110; *h = 0x1E0; break;
    case 2: *x = 0x1E0; *y = 0x110; *w = 0x1E0; *h = 0x110; break;
    case 3: *x = 0x1E0; *y = 0; *w = 0x110; *h = 0x1E0; break;
    default: *x = 0; *y = 0; *w = 0x1E0; *h = 0x110; break;
    }
}

static void font_test_text(void)
{
    TextStyle st = font_test_style();
    int x, y, w, h;
    font_test_place(&x, &y, &w, &h);
    const char *s = gamedata_string(FONT_TEXT);
    if (g.font_clip == 1)
        text_draw_clip(s, &st, x, y, -0x800, w, h);
    else
        text_draw(s, &st, x, y, -0x800, NULL, NULL);
}

/* START (FUN_08bbccd4 with 8): record the text's draw, or drop the recording */
static void font_test_cache(void)
{
    if (g.font_cached) {
        g.font_cached = false;
        return;
    }
    if (!g.font_list || sceGuStart(GU_CALL, g.font_list, FONT_LIST_SIZE) < 0) {
        SDL_Log("[debug] FONT: can't record the display list (no GU or no memory)");
        return;
    }
    font_test_text();
    sceGuFinish();
    g.font_cached = true;
    SDL_Log("[debug] FONT: display list recorded");
}

static void font_test_step(unsigned pressed)
{
    if (pressed & PSP_CTRL_CROSS) /* 0x4000: state 1, the end */
        return;
    if (pressed & PSP_CTRL_CIRCLE)
        g.font_turn = (g.font_turn + 1) % 4;
    if (pressed & PSP_CTRL_TRIANGLE)
        g.font_clip = (g.font_clip + 1) % 2;
    if (pressed & PSP_CTRL_SQUARE)
        g.font_space = (g.font_space + 1) % 0x11;
    if (pressed & PSP_CTRL_RTRIGGER)
        g.font_size = (g.font_size - 6) % 0x41 + 8;
    if (pressed & PSP_CTRL_LTRIGGER)
        g.font_color = (g.font_color + 1) % 5;
    if (pressed & PSP_CTRL_SELECT)
        font_test_reset();
    if (pressed & PSP_CTRL_START)
        font_test_cache();
    if (pressed & PSP_CTRL_LEFT)
        g.font_id = g.font_id > 0 ? g.font_id - 1 : 0;
    if (pressed & PSP_CTRL_RIGHT)
        g.font_id = g.font_id < 0 ? g.font_id + 1 : 0;
}

static void font_test_draw(void)
{
    fill_clear();
    if (g.font_cached)
        sceGuCallList(g.font_list);
    else
        font_test_text();
}

/* SYSTEM > CHIP (ctor FUN_08bbdc04, update FUN_08bbd294, its vtables at splat 0x49bdf8 +
 * 0x28c0 / 0x28f0; the chip object at +0x11a0: vtable 0x2750, draw FUN_08bbd124). The
 * ctor makes a chip at +0x1200 (FUN_089fcd38, then FUN_089fcd54 with type 1: exit 0,
 * branch 4, the type's parameters) with bits 6 and 7 set, the cursor off (+0x1224), and
 * looks up five pictures by name (FUN_08ae3358 -> FUN_08ae33c0): parts/test/sd_chip0,
 * sd_cicn0, sd_qest0, sd_cara0 and sd_crsl0 (0x08c3ca1c .. 0x08c3ca7c), as "sd_chip0.gim"
 * and so on, or loaded from those paths. The folder isn't on the disc and nothing
 * registers those short names (Edit Chips' pictures go by their whole parts/soft/ paths,
 * FUN_08a9d0b4), so all five are none. State 0 sets the clear colour 0xFF800000 (kept);
 * state 2 reads fresh presses each frame:
 *   - cross: the end (state 1);
 *   - left / right: the chip type - 1 / + 1, 1 to 0x35 round (FUN_089fcda0: the type,
 *     its parameters zeroed and set again, bit 7 cleared), bits 6 and 7 kept;
 *   - L / R: the exit's / the branch's direction + 1, of 8;
 *   - triangle: bit 6 on / off;   circle: the cursor on / off.
 * The draw: the chip at (0xd0, 0x68) with FUN_08a0be68 (oke_soft.c), then with the cursor
 * on sd_crsl0 there (FUN_08a0c654 -> FUN_08b08afc). With no pictures the chip's sprites
 * all bind the game's white stand-in, so the chip shows as white blocks; the cursor,
 * drawn at its picture's size (FUN_08b57b9c: 0 with none), shows nothing. */
#define CHIP_X 0xD0
#define CHIP_Y 0x68

static void chip_test_open(void)
{
    g.chip = true;
    pgchip_default(&g.chip_cmd, 1);
    g.chip_cmd.b[0] |= 0x40 | 0x80;
    g.chip_cursor = false;
    g.clear = 0xFF800000u; /* FUN_08b2027c */
    SDL_Log("[debug] CHIP: parts/test/ isn't on the disc: the chip is drawn with no pictures (white), as the game");
}

/* FUN_089fcda0 with the update's bits 6 and 7 put back */
static void chip_test_set_type(int type)
{
    PgChipCommand *c = &g.chip_cmd;
    uint8_t keep0 = c->b[0] & 0xC0, keep1 = c->b[1];
    pgchip_default(c, type); /* type, bytes 2-7 zeroed, the type's parameters */
    c->b[0] = (uint8_t)((c->b[0] & 0x3F) | keep0);
    c->b[1] = keep1;
}

static void chip_test_step(unsigned pressed)
{
    PgChipCommand *c = &g.chip_cmd;
    int t = pgchip_type(c);
    if (pressed & PSP_CTRL_LEFT)
        chip_test_set_type(t == 1 ? 0x35 : t - 1);
    t = pgchip_type(c);
    if (pressed & PSP_CTRL_RIGHT)
        chip_test_set_type(t == 0x35 ? 1 : t + 1);
    if (pressed & PSP_CTRL_LTRIGGER)
        c->b[1] = (uint8_t)((c->b[1] & 0xF0) | (((c->b[1] & 0xF) + 1) & 7));
    if (pressed & PSP_CTRL_RTRIGGER)
        c->b[1] = (uint8_t)((c->b[1] & 0xF) | ((((c->b[1] & 0xF0) >> 4) + 1) & 7) << 4);
    if (pressed & PSP_CTRL_TRIANGLE)
        c->b[0] ^= 0x40;
    if (pressed & PSP_CTRL_CIRCLE)
        g.chip_cursor = !g.chip_cursor;
}

static void chip_test_draw(void)
{
    fill_clear();
    soft_draw_chip_blank(&g.chip_cmd, CHIP_X, CHIP_Y);
    /* the cursor: sd_crsl0 at its own size, 0 x 0 with no picture: nothing */
}

/* SYSTEM > EFFECT (ctor FUN_08bbddac, update FUN_08bba528, release FUN_08bba458). The
 * ctor sets CRender +0x4E8 / +0x4EC to 2 / 2 (30 frames a second; the release sets 1 /
 * 2 back) and builds, as PRIM, a CCamera pass with the debug camera (+0x8450,
 * FUN_08b0efe8: (0, 0, -16), turned by the stick), an ambient (0xFF404040) and a
 * directional light (FUN_08b17cf4), the grid (+0x52a0), an axis object (+0x5300,
 * FUN_08b21b08) and a CEffectMgr (+0x5350) set up with the battle's 49 model effects
 * and its billboards (FUN_08b0f91c with FUN_088c5108 / FUN_088c5114 / FUN_088c511c,
 * as the battle's FUN_0885f580). The effect number (+0x8404) starts at 0, the
 * effect's matrix (+0x8410) is the identity (0x08c4f880).
 *
 * Each frame (state 2):
 *   - "EFFECT %d NUM %d" (0x08c3c6d8: the number, the effects playing, +0x68) is
 *     printed at (16, 16) (FUN_08b78250, white; FUN_08bc2d40's flag 4, never set in
 *     this build, would hide it);
 *   - held up / down move the matrix's y by + / - the frame's time; held up or down
 *     with cross held move z by - / + instead of x, otherwise held right / left move
 *     x by + / -. Cross is also the end (below), so z only moves on the frame cross
 *     goes down;
 *   - the axis object takes the matrix: three lines of length 1 from its point, x red,
 *     y blue, z green (0x08c8d340; FUN_08b21b44: fog, lighting and texturing off);
 *   - L / R (fresh presses) step the number down / up through the 49 model effects
 *     (FUN_08b10728, the billboards after them aren't reachable), wrapping;
 *   - circle (with the pad's repeat, FUN_08b0ea94) plays the effect with the matrix
 *     (CEffectMgr::Play FUN_08b0fe5c: life FLT_MAX (0x08c46e60), priority 0, no
 *     speed or acceleration (0x08c46e40 / 0x08c46e50: 0, 0, 0, 1), flags 0); a full
 *     manager (0x200 effects) plays nothing;
 *   - triangle (fresh) stops every effect (FUN_08b106d4);
 *   - cross (fresh) ends the tool (state 1).
 * The manager (FUN_08b0fca8) then ages each effect by the frame's time and drops the
 * ones whose motion has ended (FUN_08b11050: a motion that doesn't repeat, at its
 * length; with the endless life nothing else ends one). The scene draws the grid, the
 * axis object, then the effects (oldest first). The clear colour isn't set.
 *
 * The port: runs at the port's 60 frames a second (as its battles: the game's 30 isn't
 * forced), and draws the effects with the battle's effect drawing (battle.c: lit with
 * the lights off and a white ambient, an assumption there); the scene's ambient
 * 0xFF404040 and its light are not used for them. Not compared with PPSSPP (the debug
 * menu can't be reached there). */
#define FX_TEXT S(0x08c3c6d8u) /* "EFFECT %d NUM %d" */
#define FX_MAX 0x200           /* the manager's list (FUN_08b0f6c0) */

static void effect_test_open(void)
{
    g.effect = true;
    g.fx_id = 0;
    g.fx_at[0] = g.fx_at[1] = g.fx_at[2] = 0.0f;
    g.fx_rot[0] = g.fx_rot[1] = 0.0f;
    g.fx_count = 0;
    g.fx_shown_id = g.fx_shown_num = 0;
    int loaded = 0;
    for (int i = 0; i < battle_fx_model_count(); i++)
        loaded += battle_fx_model_loaded(i);
    SDL_Log("[debug] EFFECT: %d of %d effect models loaded", loaded, battle_fx_model_count());
}

/* FUN_08b0fe5c with the tool's arguments */
static void effect_test_play(void)
{
    if (g.fx_count >= FX_MAX)
        return;
    FreeFx *f = &g.fx[g.fx_count++];
    f->effect = g.fx_id;
    memcpy(f->pos, g.fx_at, sizeof f->pos);
    f->age = 0.0f;
}

static void effect_test_step(float dt, const DebugPad *pad)
{
    g.fx_shown_id = g.fx_id;
    g.fx_shown_num = g.fx_count;
    unsigned held = pad->held;
    if (held & PSP_CTRL_UP)
        g.fx_at[1] += dt;
    else if (held & PSP_CTRL_DOWN)
        g.fx_at[1] -= dt;
    if ((held & PSP_CTRL_UP) && (held & PSP_CTRL_CROSS))
        g.fx_at[2] -= dt;
    else if ((held & PSP_CTRL_DOWN) && (held & PSP_CTRL_CROSS))
        g.fx_at[2] += dt;
    else if (held & PSP_CTRL_RIGHT)
        g.fx_at[0] += dt;
    else if (held & PSP_CTRL_LEFT)
        g.fx_at[0] -= dt;
    int n = battle_fx_model_count();
    if (pad->pressed & PSP_CTRL_LTRIGGER) {
        if (--g.fx_id < 0)
            g.fx_id = n - 1;
    } else if (pad->pressed & PSP_CTRL_RTRIGGER) {
        if (++g.fx_id >= n)
            g.fx_id = 0;
    }
    if (pad->repeat & PSP_CTRL_CIRCLE)
        effect_test_play();
    if (pad->pressed & PSP_CTRL_TRIANGLE)
        g.fx_count = 0;
    debug_cam_turn(g.fx_rot, dt);
    /* FUN_08b0fca8: age, then drop the ended ones, keeping the order */
    int k = 0;
    for (int i = 0; i < g.fx_count; i++) {
        g.fx[i].age += dt;
        if (!battle_fx_model_done(g.fx[i].effect, g.fx[i].age))
            g.fx[k++] = g.fx[i];
    }
    g.fx_count = k;
}

/* The game's format, used only when it holds two %d and nothing else to convert. */
static void effect_test_line(char *out, size_t size)
{
    const char *f = gamedata_string(FX_TEXT);
    int d = 0;
    bool ok = f != NULL;
    for (const char *c = f; ok && *c; c++)
        if (*c == '%') {
            if (c[1] == 'd')
                d++, c++;
            else
                ok = false;
        }
    if (ok && d == 2)
        snprintf(out, size, f, g.fx_shown_id, g.fx_shown_num);
    else
        snprintf(out, size, "%d %d", g.fx_shown_id, g.fx_shown_num);
}

static void effect_test_draw(void)
{
    debug_cam_begin(g.fx_rot);
    debug_grid_draw();
    /* the axis object (FUN_08b21b44) */
    typedef struct {
        uint32_t c;
        float x, y, z;
    } AxisVertex;
    AxisVertex *v = sceGuGetMemory(6 * (int)sizeof *v);
    if (v) {
        static const AxisVertex k_axes[6] = {{0xFF0000FFu, 0, 0, 0}, {0xFF0000FFu, 1, 0, 0}, {0xFFFF0000u, 0, 0, 0},
                                             {0xFFFF0000u, 0, 1, 0}, {0xFF00FF00u, 0, 0, 0}, {0xFF00FF00u, 0, 0, 1}};
        memcpy(v, k_axes, sizeof k_axes);
        sceGuDisable(GU_FOG);
        sceGuDisable(GU_LIGHTING);
        sceGuDisable(GU_TEXTURE_2D);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        ScePspFVector3 at = {g.fx_at[0], g.fx_at[1], g.fx_at[2]};
        sceGumTranslate(&at);
        sceGumUpdateMatrix();
        sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF, 6, NULL, v);
    }
    battle_fx_draw_free(g.fx, g.fx_count);
    debug_cam_end();
    char line[64];
    effect_test_line(line, sizeof line);
    debug_print(0x10, 0x10, line);
}

/* SYSTEM > OKE VIEW (ctor FUN_08bbdf90, update FUN_08bbac00, its vtables at splat
 * 0x49bdf8 + 0x2630 / 0x2660). The ctor builds a scene (+0x20) with a draw list
 * (+0x170), an ambient (+0x5264, FUN_08b17ba4: 0xFF404040), a directional light
 * (+0x5270, FUN_08b17cf4: at (-5, 10, 5), ambient black, diffuse and specular white),
 * the grid (+0x52a0), a CBattleOke (+0x5300, FUN_0884aaf8) and the debug camera
 * (+0x13850, FUN_08b0efe8: (0, 0, -16), turned by the stick, as PRIM's).
 *
 * State 0 puts the light, the ambient and the grid in the scene, then makes the
 * CBattleOke from OKE card 0 (FUN_0889cac0(db, 0) -> FUN_0885bfd0: the battle's
 * CBattleOkeSetupBody, so the card's paint, weapons, emblem and polish) and puts its
 * model in the draw list (FUN_0883d170 with 1). FUN_0885bfd0 then clears the OKE's
 * "in battle" word (+0xb738, FUN_0883e888) and its physics word (+0xb73c,
 * FUN_0883e898). Its matrix stays the constructor's identity (+0x30, 0x08c4f880) and
 * its height 0 (+0x70).
 *
 * Each frame (state 2): the camera, then the OKE's three updates (FUN_0883e8a8,
 * FUN_0883eb2c, FUN_0884c818). With +0xb738 clear the chips don't run (FUN_0883eb2c
 * skips FUN_08840494), nor the energy and heat (FUN_0884fa9c), nor the weapons and
 * tint (FUN_08851d30); with +0xb73c clear nothing moves it (FUN_088407a0). What runs
 * is the action player (FUN_08859390) on the idle script 0, whose one command is pose
 * 0, and the model's bones. So the OKE stands in pose 0 at the grid's middle and
 * doesn't run its program. A fresh cross ends it (state 1). The OKE's shadow (+0xb71c)
 * is off; its callback object (+0xe4d0, FUN_08b22994) has no callback, so it draws
 * nothing. There's no text.
 *
 * The port: the card's model from battle_oke_model_load, drawn with pose 0's
 * skeleton (oke_skel_pose, as oke_motion_reset starts a battle OKE). The light
 * vector is given to the GE as the light's position, as the oke_view.c light. Not
 * read: the scene's culling and depth state (the port: PRIM's). Not compared with
 * PPSSPP (the debug menu can't be reached there). */
#define OV_AMBIENT 0xFF404040u /* FUN_08b17ba4 */

static void oke_view_test_close(void)
{
    okemodel_free(g.ov_model);
    g.ov_model = NULL;
    g.ov_body = -1;
    g.oke_view = false;
}

static void oke_view_test_open(void)
{
    oke_view_test_close();
    g.oke_view = true;
    g.ov_rot[0] = g.ov_rot[1] = 0.0f;
    const OkeDataBase *card = savedata_card(0);
    if (card && savedata_card_used(0)) {
        g.ov_body = hw_get(card, HW_BODY);
        g.ov_model = battle_oke_model_load(card);
    }
    SDL_Log("[debug] OKE VIEW: card 1, body %d, model %s", g.ov_body, g.ov_model ? "loaded" : "not loaded");
}

static void oke_view_test_draw(void)
{
    debug_cam_begin(g.ov_rot);
    debug_grid_draw();
    const OkeScripts *sc = g.ov_body >= 0 ? oke_scripts_get(g.ov_body) : NULL;
    if (g.ov_model && sc) {
        OkeSkel k;
        oke_skel_pose(sc, 0, &k);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumUpdateMatrix();
        ScePspFVector3 light = {-5.0f, 10.0f, 5.0f}; /* FUN_08b17cf4 +0x20 */
        sceGuEnable(GU_LIGHTING);
        sceGuEnable(GU_LIGHT0);
        sceGuDisable(GU_LIGHT1);
        sceGuDisable(GU_LIGHT2);
        sceGuDisable(GU_LIGHT3);
        sceGuAmbient(OV_AMBIENT);
        sceGuColorMaterial(0);
        sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &light); /* FUN_08b17bd4: type 0, 6 */
        sceGuLightColor(0, GU_AMBIENT, 0xFF000000u);
        sceGuLightColor(0, GU_DIFFUSE, 0xFFFFFFFFu);
        sceGuLightColor(0, GU_SPECULAR, 0xFFFFFFFFu);
        sceGuTexFunc(0, 1);
        sceGuTexFilter(1, 1);
        okemodel_draw_skel(g.ov_model, k.root, (const float (*)[4])k.q, OKE_BONES, 0);
        sceGuDisable(GU_LIGHT0);
        sceGuDisable(GU_LIGHTING);
        sceGuLightMode(0);
    }
    debug_cam_end();
}

static void gim_test_load(void)
{
    picture_release(g.gim_pic); /* FUN_08b1faac */
    g.gim_pic = ui_part_load(g.gim_id);
}

static void gim_test_close(void)
{
    picture_release(g.gim_pic);
    g.gim_pic = NULL;
    g.gim = false;
}

/* SYSTEM > GIM IMAGE VIEWER (ctor FUN_08bbe7f0, update FUN_08bbe15c). The ctor makes
 * its own parts cache (+0x18, FUN_0888763c: the game's 0x2F2 interface pictures named
 * by the table at 0x08c79468, the port's ui_part), a CCamera pass (+0xc00), a sprite
 * list (+0xd50) and a CSpriteObject (+0x1d80), sets the id to 0x86, the colour, x, y
 * and z to 0 and the size factor to 1, and loads picture 0x86 (FUN_088878e4).
 *
 * State 0 gives the sprite the picture (FUN_08b21164 + FUN_08b2116c: its source and
 * drawn size the picture's, FUN_08b57b9c / FUN_08b57bec), puts it at (x, y), in the
 * list and the list in the pass, and sets the clear colour to 0xFFFFFFFF (white).
 * Each frame (state 2):
 *   - "ID : %d" (0x08c3ca94, the id) at (0, 0) in the debug font, before the buttons
 *     are read (so it shows the id of the frame before);
 *   - circle / triangle (fresh): the factor + / - 0.1, held between 0.3 and 3, and the
 *     drawn size becomes the picture's size x the factor, cut to whole pixels;
 *   - square (fresh): the next clear colour of white, 0xFF7F7F7F, black, red, green,
 *     blue (ABGR 0xFF0000FF, 0xFF00FF00, 0xFFFF0000), round;
 *   - cross (fresh): the end (state 1); nothing puts the clear colour back;
 *   - L (fresh): id - 1, not below 0; R (fresh): id + 1, after 0x2F1 back to 0. Either
 *     frees the old picture, loads the new one and gives it to the sprite at its own
 *     size (FUN_08b2116c), the factor kept;
 *   - held up / down: y - / + 1 a frame; held left / right: x - / + 1 a frame;
 *   - start is read and nothing done;
 *   - select (fresh): colour 0, x and y 0, factor 1, the picture's own size, white.
 * The sprite is drawn as SPRITE's (FUN_08b212d8, colour 0xFFFFFFFF). A name with no
 * file shows nothing. Not read: the blend state (the port: alpha, as SPRITE). The
 * port runs it at 60 frames a second, as the rest of the debug menu. Not compared
 * with PPSSPP (the debug menu can't be reached there). */
#define GIM_TEXT S(0x08c3ca94u) /* "ID : %d" */
#define GIM_FIRST 0x86

static const uint32_t k_gim_clear[6] = {0xFFFFFFFFu, 0xFF7F7F7Fu, 0xFF000000u, 0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u};

static void gim_test_size(float factor)
{
    Picture *p = g.gim_pic;
    g.gim_w = p ? (int)((float)picture_width(p) * factor) : 0;
    g.gim_h = p ? (int)((float)picture_height(p) * factor) : 0;
}

static void gim_test_open(void)
{
    g.gim = true;
    g.gim_id = GIM_FIRST;
    g.gim_color = 0;
    g.gim_x = g.gim_y = 0;
    g.gim_scale = 1.0f;
    g.gim_shown_id = g.gim_id;
    gim_test_load();
    gim_test_size(1.0f);
    g.clear = 0xFFFFFFFFu; /* FUN_08b2027c */
    SDL_Log("[debug] GIM IMAGE VIEWER: picture 0x%X %s", g.gim_id, g.gim_pic ? "loaded" : "not found");
}

static void gim_test_step(const DebugPad *pad)
{
    g.gim_shown_id = g.gim_id;
    unsigned fresh = pad->pressed, held = pad->held;
    if (fresh & PSP_CTRL_CIRCLE) {
        g.gim_scale += 0.1f;
        if (g.gim_scale > 3.0f)
            g.gim_scale = 3.0f;
        gim_test_size(g.gim_scale);
    }
    if (fresh & PSP_CTRL_TRIANGLE) {
        g.gim_scale -= 0.1f;
        if (g.gim_scale < 0.3f)
            g.gim_scale = 0.3f;
        gim_test_size(g.gim_scale);
    }
    if (fresh & PSP_CTRL_SQUARE) {
        if (++g.gim_color > 5)
            g.gim_color = 0;
        g.clear = k_gim_clear[g.gim_color];
    }
    bool end = (fresh & PSP_CTRL_CROSS) != 0; /* state 1, the end; the clear colour stays */
    if (fresh & PSP_CTRL_LTRIGGER) {
        g.gim_id = g.gim_id - 1 < 0 ? 0 : g.gim_id - 1;
        gim_test_load();
        gim_test_size(1.0f);
    }
    if (fresh & PSP_CTRL_RTRIGGER) {
        if (++g.gim_id > PART_COUNT - 1)
            g.gim_id = 0;
        gim_test_load();
        gim_test_size(1.0f);
    }
    if (held & PSP_CTRL_UP)
        g.gim_y--;
    if (held & PSP_CTRL_DOWN)
        g.gim_y++;
    if (held & PSP_CTRL_LEFT)
        g.gim_x--;
    if (held & PSP_CTRL_RIGHT)
        g.gim_x++;
    if (fresh & PSP_CTRL_SELECT) {
        g.gim_color = 0;
        g.gim_x = g.gim_y = 0;
        g.gim_scale = 1.0f;
        gim_test_size(1.0f);
        g.clear = 0xFFFFFFFFu;
    }
    if (end)
        gim_test_close();
}

/* The game's format, used only when it holds one %d and nothing else to convert. */
static void gim_test_line(char *out, size_t size)
{
    const char *f = gamedata_string(GIM_TEXT);
    int d = 0;
    bool ok = f != NULL;
    for (const char *c = f; ok && *c; c++)
        if (*c == '%') {
            if (c[1] == 'd')
                d++, c++;
            else
                ok = false;
        }
    if (ok && d == 1)
        snprintf(out, size, f, g.gim_shown_id);
    else
        snprintf(out, size, "%d", g.gim_shown_id);
}

static void gim_test_draw(void)
{
    fill_clear();
    Picture *p = g.gim_pic;
    if (p && g.gim_w > 0 && g.gim_h > 0)
        picture_draw_ex(p, g.gim_x, g.gim_y, 0, g.gim_w, g.gim_h, 0, 0, picture_width(p), picture_height(p), BLEND_ALPHA,
                        0xFFFFFFFF, 0, 0, 0, 0);
    char line[32];
    gim_test_line(line, sizeof line);
    debug_print(0, 0, line);
}

/* SYSTEM > ADHOC (ctor FUN_08bbef30, update FUN_08bbe9f8; it draws nothing, so the
 * screen is the clear colour). A developers' test of the PSP's ad hoc wireless
 * library (NET::, the one Network Play uses): the ctor starts the network core
 * (+0x70, product "NPUH10188"), ad hoc control (+0x150), the matching core (+0x160),
 * a NET::CAdhocctl (+0x198, state at +0x20), two matching contexts (+0x304 / +0x32c)
 * and sets the PDP socket id (+0x354) to -1.
 *
 * While the PSP's system dialog is up (the utility manager's busy flag, FUN_08b24030)
 * the update does nothing else. Otherwise, each frame (state 2):
 *   - CAdhocctl out of a group (state 1): cross (fresh) ends the tool; circle (fresh)
 *     connects to the group "TEST00" (0x08c3ca9c) with timeout 60 (FUN_08b0219c:
 *     state 9, which opens the PSP's network dialog, sceUtilityNetconf action 2,
 *     FUN_08b0325c, state 7). The ad hoc "connected" event sets state 3, and 2 once the
 *     dialog has closed (FUN_08b03094); a dialog that ends without it goes back to 1.
 *   - In the group (state 2): cross (fresh) disconnects (FUN_08b02310: state 8,
 *     sceNetAdhocctlDisconnect, then 1) and deletes the PDP socket
 *     (sceNetAdhocPdpDelete) but keeps its id, so it's never made again.
 *   - In the group with no socket: sceNetAdhocPdpCreate on this PSP's address, port
 *     0x10.
 *   - select (fresh): +0x18 takes the clock's time (FUN_08b23a98; not read further).
 *   - With a socket id: triangle (fresh) sends "0123456789" (10 bytes, 0x08c3caa4) to
 *     every member (FF:FF:FF:FF:FF:FF) on PDP port 0x10; else square (fresh) reads one
 *     datagram of at most 5 bytes into a 16-byte buffer. Results are only checked, not
 *     shown.
 *   - R (fresh): the first context starts matching as host (FUN_08af9e94: matching
 *     port 1, 4 members, hello "Hellow World" with its 0, the attribute block
 *     0x08c43740: hello every 1000 ms) when it's stopped and the CAdhocctl is in a group
 *     (FUN_08afa478), or stops when it runs as host (FUN_08afa084); nothing else this
 *     frame.
 *   - L (fresh): both contexts start as clients on matching port 1 (FUN_08afa13c) on
 *     the same terms, or both stop when the first runs as client (FUN_08afa2e4).
 *     Neither side picks a partner, so the hellos are only heard.
 *
 * The port (the owner lifted the offline rule for this tool, 2026-12-25): the group
 * is the copies of the port on the home network that joined "TEST00"
 * (platform/net/adhoc_lan.c: UDP broadcast, each copy's own random id for the PSP's
 * address). The PSP's network dialog is a firmware screen, not the game's: the port
 * shows a plain box of its own while connecting (1 s, then in the group; cross
 * cancels), see docs/mod-features/debug-menu.md. What is sent and read goes to the
 * log (port lines "[adhoc]"), as the game shows nothing. Not read: what the PSP's
 * dialog shows and how long it stays; whether the second client context's start on
 * the same port succeeds on a PSP (the port runs one listener). Not compared with
 * PPSSPP (the debug menu can't be reached there). */
#define AH_GROUP S(0x08c3ca9cu)  /* "TEST00" */
#define AH_DATA S(0x08c3caa4u)   /* "0123456789" */
#define AH_HELLO S(0x08c3cab0u)  /* "Hellow World" */
#define AH_PDP_PORT 0x10
#define AH_MATCH_PORT 1
#define AH_HELLO_MS 1000u        /* 0x08c43740 +4 */
#define AH_DIALOG_S 1.0f         /* port: the stand-in dialog's time */

static void ah_id_text(const uint8_t *id, char *out, size_t n)
{
    if (id)
        snprintf(out, n, "%02x:%02x:%02x:%02x:%02x:%02x", id[0], id[1], id[2], id[3], id[4], id[5]);
    else
        snprintf(out, n, "-");
}

static void adhoc_test_leave(void)
{
    adhoc_lan_leave(g.ah_lan);
    g.ah_lan = NULL;
    if (g.ah_match != 1)
        g.ah_match = 1; /* the group is gone; the port's contexts stop with it */
}

static void adhoc_test_open(void)
{
    g.adhoc = true;
    g.ah_ctl = 1;
    g.ah_dialog_t = -1.0f;
    g.ah_lan = NULL;
    g.ah_pdp = -1;
    g.ah_match = 1;
    g.ah_sent = g.ah_recv = g.ah_hellos = 0;
    g.ah_error[0] = 0;
    SDL_Log("[debug] ADHOC: the ad hoc test (circle joins \"%s\" on the home network, cross ends)",
            gamedata_string(AH_GROUP) ? gamedata_string(AH_GROUP) : "?");
}

static void adhoc_test_close(void)
{
    adhoc_test_leave();
    g.adhoc = false;
}

static void adhoc_test_net(void)
{
    if (!g.ah_lan)
        return;
    adhoc_lan_update(g.ah_lan);
    uint8_t from[6], buf[ADHOC_LAN_MAX_DATA];
    size_t n = sizeof buf - 1;
    while (adhoc_lan_hello_recv(g.ah_lan, from, buf, &n)) {
        buf[n] = 0;
        char id[24];
        ah_id_text(from, id, sizeof id);
        if (g.ah_hellos++ % 30 == 0) /* the first, then one in 30 */
            SDL_Log("[adhoc] hello %d from %s: \"%.*s\"", g.ah_hellos, id, (int)strnlen((char *)buf, n), buf);
        n = sizeof buf - 1;
    }
}

static void adhoc_test_step(float dt, const DebugPad *pad)
{
    adhoc_test_net();
    unsigned fresh = pad->pressed;
    /* the PSP's network dialog (port stand-in) holds the update while it's up */
    if (g.ah_dialog_t >= 0.0f) {
        if (g.ah_ctl == 7 && !g.ah_lan && g.ah_error[0]) { /* failed: shown until a button */
            if (fresh & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS)) {
                g.ah_dialog_t = -1.0f;
                g.ah_ctl = 1; /* FUN_08b0315c -> 5 -> 1 */
            }
            return;
        }
        if (fresh & PSP_CTRL_CROSS) { /* cancelled: FUN_08b0315c -> 4 -> 1 */
            adhoc_test_leave();
            g.ah_dialog_t = -1.0f;
            g.ah_ctl = 1;
            SDL_Log("[adhoc] connecting cancelled");
            return;
        }
        g.ah_dialog_t += dt;
        if (g.ah_dialog_t >= AH_DIALOG_S - 0.001f) { /* 60 steps of 1/60 add up to a hair under 1 */
            const char *group = gamedata_string(AH_GROUP);
            g.ah_lan = adhoc_lan_join(group ? group : "TEST00", ADHOC_LAN_PORT);
            if (!g.ah_lan) {
                snprintf(g.ah_error, sizeof g.ah_error, "%s", adhoc_lan_error());
                SDL_Log("[adhoc] can't join the group: %s", g.ah_error);
                return;
            }
            char id[24];
            ah_id_text(adhoc_lan_id(g.ah_lan), id, sizeof id);
            SDL_Log("[adhoc] in the group \"%s\" as %s (UDP port %d)", group ? group : "TEST00", id, ADHOC_LAN_PORT);
            g.ah_ctl = 3;          /* the connect event (FUN_08b03364 event 1) */
            g.ah_dialog_t = -1.0f; /* the dialog closes */
        }
        return;
    }
    if (g.ah_ctl == 3)
        g.ah_ctl = 2; /* FUN_08b03094: the dialog is gone */
    if (g.ah_ctl == 1) {
        if (fresh & PSP_CTRL_CROSS) {
            adhoc_test_close(); /* state 1, the end */
            SDL_Log("[debug] ADHOC ended: back to the menu");
            return;
        }
        if (fresh & PSP_CTRL_CIRCLE) { /* FUN_08b0219c("TEST00", 60): state 9 -> the dialog */
            g.ah_ctl = 7;
            g.ah_dialog_t = 0.0f;
            g.ah_error[0] = 0;
            SDL_Log("[adhoc] connecting to the group (the PSP's network dialog, port stand-in)");
            return;
        }
    } else if (g.ah_ctl == 2 && (fresh & PSP_CTRL_CROSS)) { /* states 8 -> 6 -> 1 */
        adhoc_test_leave();
        g.ah_ctl = 1;
        if (g.ah_pdp == 1) {
            g.ah_pdp = 2; /* sceNetAdhocPdpDelete; +0x354 keeps the id */
        }
        SDL_Log("[adhoc] left the group");
    }
    if (g.ah_ctl == 2 && g.ah_pdp < 0 && adhoc_lan_pdp_bind(g.ah_lan, AH_PDP_PORT)) {
        g.ah_pdp = 1; /* sceNetAdhocPdpCreate(own address, 0x10, 0xc, 0) */
        SDL_Log("[adhoc] PDP socket on port %d", AH_PDP_PORT);
    }
    if (g.ah_pdp >= 0) {
        bool ok = g.ah_pdp == 1 && g.ah_lan;
        if (fresh & PSP_CTRL_TRIANGLE) {
            static const uint8_t k_all[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
            const char *d = gamedata_string(AH_DATA);
            ok = ok && d && adhoc_lan_pdp_send(g.ah_lan, AH_PDP_PORT, k_all, AH_PDP_PORT, d, 10);
            g.ah_sent += ok;
            SDL_Log("[adhoc] PDP send of \"%.10s\" to everyone: %s", d ? d : "", ok ? "sent" : "failed (no socket)");
        } else if (fresh & PSP_CTRL_SQUARE) {
            uint8_t buf[16] = {0}, from[6];
            uint16_t port = 0;
            size_t n = 5;
            ok = ok && adhoc_lan_pdp_recv(g.ah_lan, AH_PDP_PORT, from, &port, buf, &n);
            if (ok) {
                char id[24];
                ah_id_text(from, id, sizeof id);
                g.ah_recv++;
                SDL_Log("[adhoc] PDP read %d bytes from %s port %d: \"%.*s\"", (int)n, id, port, (int)n, buf);
            } else {
                SDL_Log("[adhoc] PDP read: %s", g.ah_pdp == 1 ? "nothing waiting" : "failed (no socket)");
            }
        }
    }
    if (fresh & PSP_CTRL_RTRIGGER) {
        if (g.ah_match == 1 && g.ah_ctl == 2) {
            const char *h = gamedata_string(AH_HELLO);
            if (h) {
                adhoc_lan_hello(g.ah_lan, AH_MATCH_PORT, h, strlen(h) + 1, AH_HELLO_MS);
                g.ah_match = 2;
                SDL_Log("[adhoc] matching as host on port %d, hello \"%s\" every %u ms", AH_MATCH_PORT, h, AH_HELLO_MS);
            }
        } else if (g.ah_match == 2) {
            adhoc_lan_hello(g.ah_lan, 0, NULL, 0, 0);
            g.ah_match = 1;
            SDL_Log("[adhoc] matching host stopped");
        }
        return;
    }
    if (fresh & PSP_CTRL_LTRIGGER) {
        if (g.ah_match == 1 && g.ah_ctl == 2) {
            adhoc_lan_hello_listen(g.ah_lan, AH_MATCH_PORT);
            g.ah_match = 3;
            SDL_Log("[adhoc] matching as client on port %d (listening for hellos)", AH_MATCH_PORT);
        } else if (g.ah_match == 3) {
            adhoc_lan_hello_listen(g.ah_lan, 0);
            g.ah_match = 1;
            SDL_Log("[adhoc] matching clients stopped");
        }
    }
}

/* The port's stand-in for the PSP's network dialog: a plain box in the debug font. */
static void adhoc_test_draw(void)
{
    fill_clear();
    if (g.ah_dialog_t < 0.0f)
        return;
    ui_fill(40, 96, 400, 80, 0xFF303030u);
    ui_fill(40, 96, 400, 1, 0xFFFFFFFFu);
    ui_fill(40, 175, 400, 1, 0xFFFFFFFFu);
    char line[128];
    const char *group = gamedata_string(AH_GROUP);
    if (g.ah_error[0]) {
        debug_print(56, 112, "CAN'T CONNECT:");
        snprintf(line, sizeof line, "%.40s", g.ah_error);
        debug_print(56, 128, line);
        debug_print(56, 152, "O / X: CLOSE");
    } else {
        snprintf(line, sizeof line, "CONNECTING TO %s ...", group ? group : "TEST00");
        debug_print(56, 112, line);
        debug_print(56, 128, "(HOME NETWORK, PC STAND-IN)");
        debug_print(56, 152, "X: CANCEL");
    }
}

/* UTILITY > MSGDIALOG (ctor FUN_08bc06dc, update FUN_08bc0428): a test of the game's
 * utility dialog manager (FUN_08b24038) with the PSP's message dialog
 * (sceUtilityMsgDialog). Its state (+0x14):
 *   0: an error dialog (FUN_08b23b3c: mode 0, error 0x80110301, "no memory stick" on
 *      load) -> 2.
 *   2: once the manager isn't busy (FUN_08b24030): a message dialog (FUN_08b23b98: mode
 *      1, options 0x10 = Yes / No buttons) with system message 0x79 (FUN_08abbee8:
 *      table 0x08c8b784, "#T" / "#R" become the strings at 0x08c8b9c4 / 0x08c8b9c8, a
 *      trademark and a registered sign) -> 3.
 *   3: once it's closed: the button pressed (+0x250) is Yes (1) -> 0, the error again;
 *      anything else -> 1, the end (FUN_08b0d2fc).
 * The tool draws nothing; the dialogs are the PSP's (firmware), not the game's, so the
 * port draws a plain box of its own for each: the error shows only its number (the
 * firmware's wording for it isn't in the game), the question the game's text. Circle
 * picks, cross is back, left / right move between Yes and No (default Yes, the option
 * 0x100 that starts on No isn't set). The trademark signs show as (TM) / (R) in the
 * debug font. See docs/mod-features/debug-menu.md. */
#define MD_ERROR 0x80110301u
#define MD_TEXT_ID 0x79
#define MD_TABLE S(0x08c8b784u)
#define MD_TM S(0x08c8b9c4u)
#define MD_R S(0x08c8b9c8u)

/* FUN_08abbee8(id, 0) without its Shift-JIS and printf handling (system message 0x79 has
 * neither). */
static void md_message(int id, char *out, size_t n)
{
    out[0] = 0;
    uint32_t p = gamedata_word(MD_TABLE + 4u * (uint32_t)id, 0);
    const char *src = p ? gamedata_string(p >= 0x08804000u ? p - 0x08804000u : p) : NULL;
    if (!src)
        return;
    size_t o = 0;
    for (const char *c = src; *c && o + 1 < n; c++) {
        if (c[0] == '#' && (c[1] == 'T' || c[1] == 'R')) {
            const char *sign = gamedata_string(c[1] == 'T' ? MD_TM : MD_R);
            o += (size_t)snprintf(out + o, n - o, "%s", sign ? sign : "");
            c++;
            if (o >= n)
                o = n - 1;
            continue;
        }
        out[o++] = *c;
    }
    out[o] = 0;
}

static void msgdlg_open(void)
{
    g.msgdlg = true;
    g.md_state = 0;
    g.md_kind = 0;
    g.md_result = 0;
    g.md_shown = 0;
    SDL_Log("[debug] MSGDIALOG: the error dialog, then the question (yes repeats, no ends)");
}

static void msgdlg_step(const DebugPad *pad)
{
    unsigned fresh = pad->pressed;
    if (g.md_kind) { /* the manager is busy while the dialog is up */
        if (g.md_kind == 2 && (fresh & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)))
            g.md_cursor ^= 1;
        int r = 0;
        if (fresh & PSP_CTRL_CIRCLE)
            r = g.md_kind == 2 && g.md_cursor ? 2 : 1;
        else if (fresh & PSP_CTRL_CROSS)
            r = 3;
        if (r) {
            g.md_result = r;
            SDL_Log("[debug] MSGDIALOG: %s dialog closed (%s)", g.md_kind == 1 ? "the error" : "the question",
                    r == 1 ? "yes / OK" : r == 2 ? "no" : "back");
            g.md_kind = 0;
        }
        return;
    }
    switch (g.md_state) {
    case 0:
        g.md_kind = 1;
        g.md_result = 0;
        g.md_shown++;
        g.md_state = 2;
        break;
    case 2:
        md_message(MD_TEXT_ID, g.md_text, sizeof g.md_text);
        g.md_kind = 2;
        g.md_cursor = 0;
        g.md_result = 0;
        g.md_shown++;
        g.md_state = 3;
        break;
    case 3:
        g.md_state = g.md_result != 1;
        break;
    default:
        g.msgdlg = false;
        SDL_Log("[debug] MSGDIALOG ended: back to the menu");
        break;
    }
}

/* The port's stand-in for the PSP's message dialog: a plain box in the debug font. */
static void msgdlg_draw(void)
{
    ui_fill(0, 0, 480, 272, 0xFF000000u);
    if (!g.md_kind)
        return;
    ui_fill(24, 80, 432, 112, 0xFF303030u);
    ui_fill(24, 80, 432, 1, 0xFFFFFFFFu);
    ui_fill(24, 191, 432, 1, 0xFFFFFFFFu);
    char line[64];
    if (g.md_kind == 1) {
        snprintf(line, sizeof line, "ERROR %08X", MD_ERROR);
        debug_print(40, 96, line);
        debug_print(40, 112, "(PSP SYSTEM MESSAGE, PC STAND-IN)");
        debug_print(40, 168, "O: OK");
        return;
    }
    int y = 96;
    const char *c = g.md_text;
    while (*c && y < 152) {
        size_t o = 0;
        while (*c && *c != '\n' && o + 5 < sizeof line && o < 50) {
            const unsigned char u = (unsigned char)*c;
            if (u == 0xE2 && (unsigned char)c[1] == 0x84 && (unsigned char)c[2] == 0xA2) { /* trademark */
                memcpy(line + o, "(TM)", 4), o += 4, c += 3;
            } else if (u == 0xC2 && (unsigned char)c[1] == 0xAE) { /* registered */
                memcpy(line + o, "(R)", 3), o += 3, c += 2;
            } else {
                line[o++] = u < 0x80 ? *c : '?';
                c++;
            }
        }
        line[o] = 0;
        debug_print(40, y, line);
        y += 16;
        if (*c == '\n')
            c++;
    }
    debug_print(40 + 16, 168, "YES");
    debug_print(40 + 96, 168, "NO");
    debug_print(40 + (g.md_cursor ? 80 : 0), 168, "*");
}

/* ADV DEBUG FLAG (0x08bb4dc0: a 0x1C object, ctor FUN_0880437c, update FUN_08804c4c;
 * neither is in the Ghidra export, read from the machine code). Three rows in the debug
 * font, "*" at (10, 0x20 + 10 row):
 *   (0x14, 0x20) "TUTORIAL COMPLETE      [%s] " with NORMAL / COMPLETE / INITIALIZE
 *                (0x08bc5e40 / 48 / 54) by the word at 0x08c518c0;
 *   (0x14, 0x2A) "TUTORIAL MUST VICTORY  [%s] " ON / OFF by the word at 0x08c518c4;
 *   (0x14, 0x34) "SCENARIO MUST VICTORY  [%s] " ON / OFF by the word at 0x08c518c8.
 * With the pad's repeat (FUN_08b0ea94): up / down move the row (wrapping), circle on row
 * 0 steps the word 0 -> 1 -> 2 -> 0, and on reaching 1 sets the system data's words +0x10
 * to 0xB and +0x18 to 1 (FUN_0889c170 / FUN_0889c188), on 2 to -1 and 0 (what the game
 * uses those two words for is unknown, see savedata_system_word);
 * on rows 1 / 2 it flips the word. Cross (a fresh press, FUN_08b0ea34) ends. The
 * three words keep their values between opens (they're globals, 0 at start); nothing
 * else in the EBOOT reads them (a search of the machine code finds only this tool), so
 * only row 0's system data change does anything. */
static int g_adv_flag[3]; /* 0x08c518c0, 0x08c518c4, 0x08c518c8 */

static void adv_flag_step(const DebugPad *pad)
{
    if (g.af_state <= 0) {
        g.af_state = 1;
        return;
    }
    if (g.af_state >= 2) { /* FUN_08b0d2fc: done */
        g.adv_flag = false;
        SDL_Log("[debug] ADV DEBUG FLAG ended: back to the menu");
        return;
    }
    unsigned rep = pad->repeat;
    if (rep & PSP_CTRL_UP) {
        if (--g.af_cursor < 0)
            g.af_cursor = 2;
    } else if (rep & PSP_CTRL_DOWN) {
        if (++g.af_cursor >= 3)
            g.af_cursor = 0;
    } else if (rep & PSP_CTRL_CIRCLE) {
        if (g.af_cursor == 0) {
            if (++g_adv_flag[0] >= 3)
                g_adv_flag[0] = 0;
            if (g_adv_flag[0] == 1) {
                savedata_set_system_word(0x10, 0xB);
                savedata_set_system_word(0x18, 1);
            } else if (g_adv_flag[0] == 2) {
                savedata_set_system_word(0x10, 0xFFFFFFFFu);
                savedata_set_system_word(0x18, 0);
            }
            SDL_Log("[debug] ADV DEBUG FLAG: tutorial %d (system data +0x10 = %d, +0x18 = %d)", g_adv_flag[0],
                    (int)savedata_system_word(0x10), (int)savedata_system_word(0x18));
        } else {
            g_adv_flag[g.af_cursor] ^= 1;
            SDL_Log("[debug] ADV DEBUG FLAG: row %d = %d", g.af_cursor, g_adv_flag[g.af_cursor]);
        }
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.af_state = 2;
    }
}

static void adv_flag_draw(void)
{
    fill_clear();
    if (g.af_state != 1)
        return;
    static const uint32_t k_kind[3] = {S(0x08bc5e40u), S(0x08bc5e48u), S(0x08bc5e54u)};
    char line[64];
    debug_print(10, 0x20 + 10 * g.af_cursor, gamedata_string(S(0x08bc5de4u)) ? gamedata_string(S(0x08bc5de4u)) : "*");
    const char *f0 = gamedata_string(S(0x08bc5e60u)), *f1 = gamedata_string(S(0x08bc5e80u)),
               *f2 = gamedata_string(S(0x08bc5ea8u)), *on = gamedata_string(S(0x08bc5ea0u)),
               *off = gamedata_string(S(0x08bc5ea4u)), *kind = gamedata_string(k_kind[g_adv_flag[0]]);
    if (!f0 || !f1 || !f2 || !on || !off || !kind)
        return;
    snprintf(line, sizeof line, f0, kind);
    debug_print(0x14, 0x20, line);
    snprintf(line, sizeof line, f1, g_adv_flag[1] ? on : off);
    debug_print(0x14, 0x2A, line);
    snprintf(line, sizeof line, f2, g_adv_flag[2] ? on : off);
    debug_print(0x14, 0x34, line);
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
    if (g.pad_test) {
        ui_fill(0, 0, 480, 272, 0xFF000000);
        pad_test_draw();
        return;
    }
    if (g.msgdlg) {
        msgdlg_draw();
        return;
    }
    if (g.adv_flag) {
        adv_flag_draw();
        return;
    }
    if (okeedit_is_open()) {
        fill_clear();
        okeedit_draw(debug_print);
        return;
    }
    if (stagegen_is_open()) {
        fill_clear();
        stagegen_draw(debug_print, debug_print_color);
        return;
    }
    if (stageobj_is_open()) {
        stageobj_draw();
        return;
    }
    if (g.osk) {
        ui_fill(0, 0, 480, 272, 0xFF000000);
        osk_draw();
        return;
    }
    if (g.dialog_test) {
        dialog_test_draw();
        return;
    }
    if (g.model) {
        model_test_draw();
        return;
    }
    if (g.prim) {
        prim_test_draw();
        return;
    }
    if (g.sprite) {
        sprite_test_draw();
        return;
    }
    if (g.font) {
        font_test_draw();
        return;
    }
    if (g.chip) {
        chip_test_draw();
        return;
    }
    if (g.effect) {
        effect_test_draw();
        return;
    }
    if (g.oke_view) {
        oke_view_test_draw();
        return;
    }
    if (g.gim) {
        gim_test_draw();
        return;
    }
    if (g.adhoc) {
        adhoc_test_draw();
        return;
    }
    fill_clear(); /* the root screen's clear colour (black until MODEL) */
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

/* The root test's save (CRootTest, FUN_08a60ac8), the parts the port keeps:
 *   - cards 0-5, each a new design of a body (FUN_089f3dd4: the body's default parts,
 *     no file name) with a name (card +4, Shift-JIS, 0x08c276a0 ..) and a file name
 *     (card +0x24, "AYA-00" ..), its paint pattern (hardware +0x244) and status
 *     (card +0): bodies 4, 0, 10, 0x10, 5, 7, patterns 0, 0, 0, 1, 1, 1, status 1, 1,
 *     1, 2, 2, 2; card 5 private (card +0x20 = 1);
 *   - the battle HUD's display word 0 = 1 (FUN_0889c464 on +0x40C08);
 *   - the player name "Player Name" (0x08c27784; the teams' owners aren't changed);
 *   - teams 0-15 made as new teams of the player's (FUN_089f38a0) named "Team %02d" /
 *     owned by "Owner %02d" (0x08c27790 / 0x08c2779c) with their number from 1. Teams
 *     0-2 hold cards 0, 1, 2 on spots 0, 4, 8 (the game passes the member's index as
 *     the card in every one of them), battles word (+0x330) 1000 / 2000 / 3000, +0x334
 *     1000, status 2 for teams 1 and 2. Teams 3-15 hold card 0 on spot 0;
 *   - the story step (+0x83570) 0.
 * Not ported: the battle the CCarnageHeart's own CBattleParam (+0) describes for the
 * battle items (map size 180, both teams' formations at (-20 / 0 / 20, 0, +-20), the
 * land generator's defaults, the clock as the battle seed), the words at +0x83560 and
 * +0x8a410 +0x45d90 (0 each; what they mean wasn't read), the briefing pictures it
 * loads (CBriefingCommon, parts/bf/bf_back.gim) and its timer (FUN_08806cf8 with 360
 * and the play time). */
#define ROOT_NAMES S(0x08c276a0u)  /* name, file name: 8 + 8 bytes a card */
#define ROOT_PLAYER S(0x08c27784u) /* "Player Name" */
#define ROOT_TEAM S(0x08c27790u)   /* "Team %02d" */
#define ROOT_OWNER S(0x08c2779cu)  /* "Owner %02d" */

/* the game's "...%02d" format, used only when it has that one conversion */
static void root_number(char *out, size_t n, uint32_t fmt, int v)
{
    const char *f = gamedata_string(fmt);
    const char *pc = f ? strchr(f, '%') : NULL;
    if (pc && !strncmp(pc, "%02d", 4) && !strchr(pc + 4, '%') && strlen(f) < 32) {
        snprintf(out, n, "%.*s%02d%s", (int)(pc - f), f, v, pc + 4);
    } else {
        snprintf(out, n, "%02d", v);
    }
}

static void root_test_save(void)
{
    static const int body[6] = {4, 0, 10, 0x10, 5, 7};
    for (int i = 0; i < 6; i++) {
        OkeDataBase *c = savedata_card_edit(i);
        if (!c)
            continue;
        memset(c->header + 0x24, 0, 0xC); /* FUN_089f3dd4: no file name */
        hw_new_design(c, body[i]);
        const char *name = gamedata_string(ROOT_NAMES + 16u * (uint32_t)i);
        const char *file = gamedata_string(ROOT_NAMES + 16u * (uint32_t)i + 8u);
        memset(c->header + 4, 0, 0x20);
        if (name)
            snprintf((char *)c->header + 4, 0x20, "%s", name);
        if (file)
            snprintf((char *)c->header + 0x24, 0xC, "%s", file);
        hw_set(c, HW_PAINT, i < 3 ? 0 : 1);
        uint32_t status = i < 3 ? 1u : 2u;
        memcpy(c->header, &status, 4);
        if (i == 5) {
            uint32_t priv = 1;
            memcpy(c->header + 0x20, &priv, 4);
        }
    }
    savedata_set_display_setting(0, 1);
    const char *player = gamedata_string(ROOT_PLAYER);
    savedata_set_player_name(player ? player : "", false);
    for (int t = 0; t < SAVE_TEAMS; t++) {
        char name[32], owner[32];
        root_number(name, sizeof name, ROOT_TEAM, t + 1);
        root_number(owner, sizeof owner, ROOT_OWNER, t + 1);
        savedata_team_create(t, name, owner);
        if (t < 3) {
            for (int m = 0; m < 3; m++)
                savedata_team_set_member(t, m, m, 4 * m);
            savedata_team_set_word(t, 0x330, 1000 * (t + 1));
            savedata_team_set_word(t, 0x334, 1000);
            if (t)
                savedata_team_set_word(t, 0, 2);
        } else {
            savedata_team_set_member(t, 0, 0, 0);
        }
    }
    savedata_set_story_step(0);
}

void debug_menu_start(void)
{
    memset(&g.menu, 0, sizeof g.menu);
    memset(&g.cursor, 0, sizeof g.cursor);
    g.menu[0] = &k_root_menu;
    g.depth = 1;
    g.design = false;
    g.sound = false;
    g.pad_test = false;
    g.osk = false;
    g.msgdlg = false;
    g.adv_flag = false;
    okeedit_close();
    stagegen_close();
    stageobj_close();
    g.dialog_test = false;
    g.model = false;
    prim_test_close();
    sprite_test_close();
    font_test_close();
    g.chip = false;
    g.effect = false;
    oke_view_test_close();
    gim_test_close();
    adhoc_test_close();
    g.clear = 0; /* the root screen (FUN_088f1d98) */
    g.note = NULL;
    /* the save as the root test leaves it: a new game (the port starts the debug menu
     * straight away; the game first runs its own flow), then the root test's cards,
     * teams and player name */
    savedata_new_game();
    root_test_save();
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
    if (g.dialog_test) {
        /* FUN_088b8e74: circle empties the window stack and opens the dialog again
         * (FUN_088b8f9c), the stack runs, cross ends the test (+0x2C = 1) */
        if (pad->pressed & PSP_CTRL_CIRCLE)
            dialog_test_open();
        else if (g.dialog.open)
            ui_ask_update(&g.dialog, dt);
        if (pad->pressed & PSP_CTRL_CROSS) {
            g.dialog.open = false;
            g.dialog_test = false;
            SDL_Log("[debug] DIALOG TEST ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.model) {
        if (pad->pressed & PSP_CTRL_CROSS) { /* FUN_08b0ea34(0x4000): state 2, the end */
            g.model = false;
            SDL_Log("[debug] MODEL ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.prim) {
        prim_test_turn(dt);
        if (pad->pressed & PSP_CTRL_CROSS) { /* FUN_08b0ea34(0x4000): state 2 -> 1, the end */
            prim_test_close();
            SDL_Log("[debug] PRIM ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.sprite) {
        if (pad->pressed & PSP_CTRL_CROSS) { /* FUN_08b0ea34(0x4000): state 2 -> 1, the end */
            sprite_test_close();
            SDL_Log("[debug] SPRITE ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.font) {
        font_test_step(pad->pressed);
        if (pad->pressed & PSP_CTRL_CROSS) {
            font_test_close();
            SDL_Log("[debug] FONT ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.chip) {
        if (pad->pressed & PSP_CTRL_CROSS) { /* FUN_08b0ea34(0x4000): state 1, the end */
            g.chip = false;
            SDL_Log("[debug] CHIP ended: back to the menu");
        } else {
            chip_test_step(pad->pressed);
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.effect) {
        effect_test_step(dt, pad);
        if (pad->pressed & PSP_CTRL_CROSS) { /* FUN_08b0ea34(0x4000): state 1, the end */
            g.effect = false;
            g.fx_count = 0;
            SDL_Log("[debug] EFFECT ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.oke_view) {
        debug_cam_turn(g.ov_rot, dt); /* FUN_08b0f0b4 */
        if (pad->pressed & PSP_CTRL_CROSS) { /* FUN_08b0ea34(0x4000): state 1, the end */
            oke_view_test_close();
            SDL_Log("[debug] OKE VIEW ended: back to the menu");
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.adhoc) {
        adhoc_test_step(dt, pad);
        return DEBUG_MENU_RUNNING;
    }
    if (g.gim) {
        gim_test_step(pad);
        if (!g.gim)
            SDL_Log("[debug] GIM IMAGE VIEWER ended: back to the menu");
        return DEBUG_MENU_RUNNING;
    }
    if (g.msgdlg) {
        msgdlg_step(pad);
        return DEBUG_MENU_RUNNING;
    }
    if (g.adv_flag) {
        adv_flag_step(pad);
        return DEBUG_MENU_RUNNING;
    }
    if (okeedit_is_open()) {
        okeedit_step(dt, pad, g.stick_lx, g.stick_ly);
        return DEBUG_MENU_RUNNING;
    }
    if (stagegen_is_open()) {
        stagegen_step(dt, pad);
        return DEBUG_MENU_RUNNING;
    }
    if (stageobj_is_open()) {
        stageobj_step(dt, pad, g.stick_lx, g.stick_ly);
        return DEBUG_MENU_RUNNING;
    }
    if (g.osk) {
        int r = osk_update();
        if (r == OSK_OK) /* status 2: FUN_08b25730 copies the text back */
            snprintf(g.osk_text, sizeof g.osk_text, "%s", osk_text());
        if (r != OSK_RUNNING) {
            g.osk = false;
            SDL_Log("[debug] OSK ended (\"%s\"): back to the menu", g.osk_text);
        }
        return DEBUG_MENU_RUNNING;
    }
    if (g.pad_test) {
        g.pad = *pad;
        if (pad->pressed & PSP_CTRL_CROSS) { /* FUN_08b0ea34(0x4000): the end */
            g.pad_test = false;
            SDL_Log("[debug] PAD ended: back to the menu");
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
        case IT_DIALOG_TEST:
            /* FUN_088b8a78: the screen is registered; the dialog waits for circle */
            memset(&g.dialog, 0, sizeof g.dialog);
            g.dialog_test = true;
            break;
        case IT_MSGDIALOG:
            msgdlg_open();
            break;
        case IT_OKE_EDIT:
            okeedit_open();
            break;
        case IT_STAGE_GENERATE:
            stagegen_open();
            break;
        case IT_STAGE_OBJECT:
            stageobj_open();
            break;
        case IT_ADV_FLAG:
            g.adv_flag = true;
            g.af_state = 0;
            g.af_cursor = 0; /* FUN_0880437c: +0x18 = 0 */
            SDL_Log("[debug] ADV DEBUG FLAG: three debug switches");
            break;
        case IT_OSK:
            /* FUN_08bc05a8: the text starts as "CarnageHeart" (0x08c8bbd0) once, then
             * keeps what was typed; the limit is 12. The title (0x08c40ee8) is Japanese
             * and the port's keyboard draws ASCII only, so it shows none. */
            if (!g.osk_text[0])
                snprintf(g.osk_text, sizeof g.osk_text, "%s", gamedata_string(S(0x08c8bbd0u)));
            osk_open("", g.osk_text, 0xC);
            g.osk = true;
            break;
        case IT_MODEL:
            model_test_open();
            break;
        case IT_PRIM:
            prim_test_open();
            break;
        case IT_SPRITE:
            sprite_test_open();
            break;
        case IT_FONT:
            font_test_open();
            break;
        case IT_CHIP:
            chip_test_open();
            break;
        case IT_EFFECT:
            effect_test_open();
            break;
        case IT_OKE_VIEW:
            oke_view_test_open();
            break;
        case IT_GIM:
            gim_test_open();
            break;
        case IT_ADHOC:
            adhoc_test_open();
            break;
        case IT_PAD_TEST:
            memset(&g.pad, 0, sizeof g.pad);
            g.pad_test = true;
            break;
        case IT_BATTLE_MODE:
            battle_mode_setup();
            leave();
            return DEBUG_MENU_BATTLE_MODE;
        case IT_NET_PLAY:
            /* 0x08bb4e4c: DESIGN's set-up (0x08bb460c, the same calls: Battle Mode
             * play mode 2, the menu words, stock, maps...), then a CNetPlayFlow
             * (FUN_0897b778, the title's Network Play) as the child. The flow ends
             * itself at its mode 0xB (FUN_0897b8ac -> FUN_08b0d2fc), and the menu
             * comes back. */
            battle_mode_setup();
            SDL_Log("[debug] NET PLAY TEST: Battle Mode set-up, then Network Play's lobby");
            leave();
            return DEBUG_MENU_NET_PLAY;
        case IT_BRIEFING:
            /* 0x08bb47e0: Story Mode (FUN_0889dc38(1)), the set-up below, then a
             * CBriefingMngr (FUN_088926d0) as the child. The game also clears the
             * briefing's title stack (FUN_0895f188), makes a "briefing" memory area
             * (FUN_08b14be4) and sets words the port doesn't keep (+0x3ae10 / +0x3ae18 /
             * +0x83560 = 0xB, 1, 0xB, as DESIGN does, and three flags of the play-mode
             * object to 0). */
            savedata_debug_briefing_new();
            SDL_Log("[debug] BRIEFING: Story Mode at step 0x55, every item owned, the briefing");
            leave();
            return DEBUG_MENU_BRIEFING;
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
    DebugPad pad = {pressed, pressed, pressed, pressed, 0};
    return debug_menu_step_pad(dt, &pad);
}

/* FUN_08b1ed50's dead zone: within 64 of the centre reads as centred (0x80). */
static uint8_t stick_dead_zone(uint8_t v)
{
    int d = v >= 0x80 ? v - 0x80 : 0x80 - v;
    return d < 0x40 ? 0x80 : v;
}

void debug_menu_set_stick(uint8_t lx, uint8_t ly)
{
    g.stick_lx = stick_dead_zone(lx);
    g.stick_ly = stick_dead_zone(ly);
}

int debug_menu_update(float dt)
{
    uint8_t lx, ly;
    pad_stick(&lx, &ly);
    debug_menu_set_stick(lx, ly);
    DebugPad pad = {0, 0, 0, 0, 0};
    for (unsigned bit = 1; bit <= 0x20000u; bit <<= 1) {
        if (pad_held(bit))
            pad.held |= bit;
        if (pad_released(bit))
            pad.released |= bit;
        if (pad_pressed(bit))
            pad.pressed |= bit;
        if (pad_repeat(bit))
            pad.repeat |= bit;
        if (pad_trigger(bit))
            pad.trigger |= bit;
    }
    int r = debug_menu_step_pad(dt, &pad);
    render_set_interval(render_instance(), okeedit_interval()); /* S PLAY: 30 frames a second */
    return r;
}

int debug_menu_depth(void) { return g.depth; }
int debug_menu_cursor(void) { return g.cursor[g.depth - 1]; }
int debug_menu_count(void) { return menu()->count; }
const char *debug_menu_note(void) { return g.note ? g.note : ""; }
bool debug_menu_in_design(void) { return g.design; }
bool debug_menu_in_sound(void) { return g.sound; }
bool debug_menu_in_pad_test(void) { return g.pad_test; }
bool debug_menu_in_osk(void) { return g.osk; }
bool debug_menu_in_dialog_test(void) { return g.dialog_test; }
bool debug_menu_in_model(void) { return g.model; }
bool debug_menu_in_prim(void) { return g.prim; }
bool debug_menu_in_sprite(void) { return g.sprite; }
bool debug_menu_sprite_loaded(void) { return g.sprite_pic != NULL; }
bool debug_menu_in_font(void) { return g.font; }
bool debug_menu_in_chip(void) { return g.chip; }
bool debug_menu_in_effect(void) { return g.effect; }
bool debug_menu_in_oke_view(void) { return g.oke_view; }
bool debug_menu_in_gim(void) { return g.gim; }
void debug_menu_gim_state(int out[7])
{
    out[0] = g.gim_id;
    out[1] = g.gim_color;
    out[2] = g.gim_x;
    out[3] = g.gim_y;
    out[4] = g.gim_w;
    out[5] = g.gim_h;
    out[6] = (int)(g.gim_scale * 10.0f + 0.5f);
}
uint32_t debug_menu_clear(void) { return g.clear; }
bool debug_menu_in_adhoc(void) { return g.adhoc; }
bool debug_menu_in_msgdialog(void) { return g.msgdlg; }
bool debug_menu_in_adv_flag(void) { return g.adv_flag; }
int debug_menu_adv_flag(int out[3])
{
    for (int i = 0; i < 3; i++)
        out[i] = g_adv_flag[i];
    return g.af_cursor;
}
int debug_menu_msgdialog(int *cursor, int *shown, const char **text)
{
    if (cursor)
        *cursor = g.md_cursor;
    if (shown)
        *shown = g.md_shown;
    if (text)
        *text = g.md_text;
    return g.md_kind;
}
void debug_menu_adhoc_state(int out[7])
{
    out[0] = g.ah_ctl;
    out[1] = g.ah_dialog_t >= 0.0f;
    out[2] = g.ah_pdp;
    out[3] = g.ah_match;
    out[4] = g.ah_sent;
    out[5] = g.ah_recv;
    out[6] = g.ah_hellos;
}
int debug_menu_oke_view_body(void) { return g.oke_view && g.ov_model ? g.ov_body : -1; }
void debug_menu_oke_view_turn(float out[2]) { out[0] = g.ov_rot[0]; out[1] = g.ov_rot[1]; }
void debug_menu_effect_state(int *id, int *count, float at[3])
{
    *id = g.fx_id;
    *count = g.fx_count;
    memcpy(at, g.fx_at, 3 * sizeof(float));
}
void debug_menu_chip_state(uint8_t out[8], bool *cursor)
{
    memcpy(out, g.chip_cmd.b, 8);
    *cursor = g.chip_cursor;
}
void debug_menu_font_state(int out[7])
{
    out[0] = g.font_turn;
    out[1] = g.font_clip;
    out[2] = g.font_space;
    out[3] = g.font_size;
    out[4] = g.font_color;
    out[5] = g.font_id;
    out[6] = g.font_cached;
}
int debug_menu_prim_shapes(void)
{
    int n = 0;
    for (int i = 0; i < 4; i++)
        n += g.prim_shape[i] != NULL;
    return n;
}
void debug_menu_prim_turn(float out[2]) { out[0] = g.prim_rot[0]; out[1] = g.prim_rot[1]; }
uint32_t debug_menu_clear_color(void) { return g.clear; }
bool debug_menu_dialog_open(void) { return g.dialog_test && g.dialog.open; }
const char *debug_menu_dialog_title(void) { return dialog_test_title(); }
const char *debug_pad_line(int row) { return pad_test_line(row); }
