/* The debug menu's OKE EDIT (0x08bb44c0), the developers' OKE editor (okeedit.cpp):
 * this file is its frame, the first step of docs/DESIGN.md's "Plan: the debug menu's
 * OKE EDIT". See docs/mod-features/debug-menu.md for how to use it.
 *
 * The game: a 0xD0 object (FUN_089eedac, update FUN_089ef198) and a singleton COkeEdit
 * (FUN_089ef0f8: 0xD67A0 bytes, ctor FUN_089f1c84) that it makes and that is deleted
 * when the object is (FUN_089eee20 -> FUN_089ef160), so every open starts afresh.
 *
 * The object's mode (+0x14):
 *   0  the start: the GLOBAL menu's cursor (+0x80) goes to LOAD (3), LOAD is made as
 *      the child (mode 8), and the battle's sound set 1 (sound/se/seset_01bat) is
 *      loaded (not ported: the frame plays no sound).
 *   1  the GLOBAL menu (FUN_089f114c), when the camera mode is off: "GLOBAL" at (0, 0),
 *      the ten names (0x08c83df8) at (0x10, 0x10 + 10 i), "*" at (0, ...) on the
 *      cursor's; up / down (the pad's repeat) move it, wrapping; a fresh circle makes
 *      the item's tool (+0x88 + 4 mode) or, for WRITE and END, a question.
 *   2  the end (FUN_08b0d2fc).
 *   3  END's question ("Finish Editor." 0x08c18ff8, options 0x110: Yes / No, starting
 *      on No): Yes -> 2, anything else -> 1.
 *   4.. a child tool runs (LOAD is 8): the cursor's name at (0, 0), the bone the axis
 *      marks (+0x84) follows the child's +0x18, and when the child is done it is
 *      released and the mode goes back to 1.
 * Then, every mode: a fresh START toggles the camera mode (COkeEdit +0xD6124), the
 * stick turns the camera (the vertical stick above 0xA0 adds the frame's time to the
 * x turn, below 0x60 takes it; the horizontal stick below 0x60 adds to the y turn,
 * above 0xA0 takes it; with the menus' dead zone), and in the camera mode the camera
 * text and the d-pad (see okeedit_camera) move it. The angles are kept in -pi..pi.
 *
 * LOAD (a 0x24 object, update FUN_08ba3dd0): the 37 short names (COkeName, 0x08c84da8)
 * in two columns of 19 at x 0 / 0x40, rows 0x10 + 0xC n, "*" before the cursor's
 * (+0x1C), "PATTERN %d" (+0x20) at (0x50, 0). The pad's repeat: up / down move one
 * (wrapping), left / right move a column (only where the other column has a row),
 * each resetting the pattern to 0; L / R step the pattern through the body's count
 * (the COkeFile table's fourth word), wrapping. A fresh circle asks "Load OKE."
 * (0x08c18128, options 0x10: on Yes); Yes copies the defaults over the edited OKE,
 * reads the body's text file (FUN_0885bd14: okeedit/<body>.txt, its !PAINTCOLOR and
 * !EQUIPMENT here), sets its body and pattern and builds the OKE drawn (FUN_0885b794),
 * then LOAD ends; No or back returns to the list. A fresh select or cross ends LOAD
 * without loading. In the camera mode LOAD draws nothing and reads no buttons.
 *
 * COLOR, EQUIPMENT and EXT (the second step): see color_step, equip_step, ext_step.
 * Each draws "*" at (0, 0x10 + 10 row) and its rows at x 0x10.
 *
 * WRITE (the third step, GLOBAL case 4): the PSP message dialog with the Shift-JIS
 * question 0x08c18fb0 (options 0x10: on Yes), mode 0xC; when it closes, Yes writes the
 * OKE data (oke_data.c) as its body's text file (write_oke), then mode 1.
 *
 * The view: COkeEdit's scene (as SYSTEM > OKE VIEW's: ambient 0xFF404040, the light at
 * (-5, 10, 5)) holds the OKE (a CBattleOke out of battle: it stands in pose 0, see OKE
 * VIEW in debug_menu.c), the three axis models (common/axis_b/g/r.gmo, colour
 * 0x80FFFFFF) and the grid (16 x 16, colour 0x8000FF00, half see-through green), drawn
 * in that order (draw list layers 1, 2, 4). The camera (FUN_089ef198 at 0x089f0894):
 * a matrix of the target (+0xD6130), the x, y, z turns (+0xD6140, x first) and the
 * distance (+0xD6150: 0, 0, then +0xD6158) gives the eye (its translation), the point
 * looked at (the eye plus its z row) and the up (its y row) for a look-at; the CCamera
 * pass draws with a 30-degree field, near 1, far 1000 (FUN_08b08708, as PRIM's). Start:
 * target 0, turns (0, pi, 0), distance -16: in front of the OKE, 16 away.
 *
 * The axis models sit on the bone +0x84 (clamped to the model's bones), only while the
 * OKE has bones: at the bone's offset from its parent (FUN_08a6aed8) in the parent's
 * world matrix (FUN_08a6ae3c), turned by MOTION's angles for that bone (COkeEdit
 * +0xD6190, x / y / z; 0 until MOTION is ported) and scaled by 5: blue y, x, z, then a
 * y turn of -pi/2; green y, then a z turn of +pi/2; red y, x. Before the first load
 * there is no OKE, so only the grid shows.
 *
 * Port choices, not the game's: the PSP's message dialog is drawn as a plain box in the
 * debug font (as UTILITY > MSGDIALOG's); the GLOBAL items that aren't ported yet say
 * "(NOT PORTED YET)"; WRITE's file goes to the port's data folder (write_oke); EXT's
 * values are only kept (the CBattleOke they set isn't
 * ported here: ACTION and MOTION_TEST will read them). Not read: the order of the object's and the child's updates in a
 * frame (the port: the object first), the draw state of the axis models, and how the
 * game places a root bone's axis (the port: at the pose's root offset, where it draws
 * the body). Not compared with PPSSPP (the debug menu can't be reached there). */
#include "debug_okeedit.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font.h"
#include "gamedata.h"
#include "gmo.h"
#include "oke_data.h"
#include "oke_script.h"
#include "okemodel.h"
#include "gu.h"
#include "portable.h"
#include "psp_shim.h"
#include "ui.h"

#define S(a) ((uint32_t)(a) - 0x08804000u)

#define OE_NAMES S(0x08c83df8u)   /* ASSEMBLY .. END, 10 pointers */
#define OE_OKE_NAMES S(0x08c84da8u) /* COkeName: short name, long name per body */
#define OE_FILE_TABLE S(0x08c1a66cu) /* COkeFile: txt, gmo, paints, pattern count */
#define OE_STR_STAR S(0x08c18104u)
#define OE_STR_GLOBAL S(0x08c18f14u)
#define OE_STR_PATTERN S(0x08c1811cu)
#define OE_STR_LOAD_ASK S(0x08c18128u)
#define OE_STR_END_ASK S(0x08c18ff8u)
#define OE_STR_WRITE_ASK S(0x08c18fb0u) /* Shift-JIS: save the current state, overwriting? */
#define OE_STR_CAMERA S(0x08c18e50u)
#define OE_AXIS_R S(0x08c19034u)
#define OE_AXIS_G S(0x08c19048u)
#define OE_AXIS_B S(0x08c1905cu)
#define OE_STR_INT S(0x08c181b4u)    /* "%s %d" */
#define OE_STR_WEAPON S(0x08c181bcu) /* "WEAPON %d" */
#define OE_STR_CHAR S(0x08c18218u)   /* "%s %c" */
#define OE_STR_STR S(0x08c18244u)    /* "%s %s" */
/* COLOR's labels (MAIN R .. SPECULAR), EXT's (WEIGHT .. FORM), the five forms */
static const uint32_t k_color_label[7] = {S(0x08c18160u), S(0x08c1816cu), S(0x08c18178u), S(0x08c18184u),
                                          S(0x08c18190u), S(0x08c1819cu), S(0x08c181a8u)};
static const uint32_t k_ext_label[7] = {S(0x08c181c8u), S(0x08c181d4u), S(0x08c181e0u), S(0x08c181ecu),
                                        S(0x08c181f8u), S(0x08c18204u), S(0x08c18210u)};
static const uint32_t k_form_name[5] = {S(0x08c18220u), S(0x08c18228u), S(0x08c18230u), S(0x08c18238u),
                                        S(0x08c18240u)};
static const uint32_t k_cam_fmt[6] = {S(0x08c18e58u), S(0x08c18e70u), S(0x08c18e88u),
                                      S(0x08c18ea0u), S(0x08c18eb8u), S(0x08c18ed0u)};

#define OE_ITEMS 10
#define OE_BODIES 0x25
#define OE_ROWS 0x13
#define OE_PI 3.1415927f
#define OE_STEP_TURN 0.7853982f /* L + d-pad: pi / 4 */
#define OE_STEP_MOVE 5.0f       /* L + d-pad: 5 (0x08c18ee8, a double) */

enum { M_START = 0, M_MENU = 1, M_END = 2, M_END_ASK = 3, M_LOAD = 8, M_COLOR = 9, M_EQUIP = 10, M_EXT = 11,
       M_WRITE_ASK = 12 };
enum { ITEM_LOAD = 3, ITEM_WRITE = 4, ITEM_COLOR = 5, ITEM_EQUIP = 6, ITEM_EXT = 7, ITEM_END = 9 };
#define OE_NO_WEAPON 0x3C

static struct {
    bool open;
    int mode;    /* +0x14 */
    int cursor;  /* +0x80 */
    int bone;    /* +0x84 */
    int not_ported;
    /* LOAD */
    int ld_state, ld_cursor, ld_pattern;
    /* COLOR / EQUIPMENT / EXT: the child's state (+0x14) and cursor (+0x1C); COLOR's
     * seven values (+0x20: main R, G, B, accent R, G, B, specular), EQUIPMENT's five
     * weapons (+0x24) */
    int ch_state, ch_cursor;
    int ch_color[7];
    int ch_weapons[OKEMODEL_WEAPON_SLOTS];
    /* the question box */
    bool q_up;
    int q_cursor, q_result;
    const char *q_text;
    /* COkeEdit */
    bool cam;           /* +0xD6124 */
    float target[3];    /* +0xD6130 */
    float rot[3];       /* +0xD6140 */
    float dst;          /* +0xD6158 */
    int body, pattern;  /* the OKE data's +4 / +8 */
    uint32_t main, accent;
    int specular;
    int weapons[OKEMODEL_WEAPON_SLOTS];
    /* EXT's values: the CBattleOke's +0x10 (weight, A, B, C), the gravity kind
     * (COkeEdit +0xD6118, A..C), the flight altitude (CBattleOke +0xB68C) and the form
     * (+0xD611C: 2LEG, 4LEG, HOVER, TANK, FLY) */
    int ext[4];
    int gravity, form;
    float altitude;
    OkeData *data; /* COkeEdit +0x74B50: the body file held whole, for WRITE */
    char written[1100]; /* the last file WRITE made, for the test */
    OkeModel *model;
    const OkeScripts *sc;
    Gmo *axis[3]; /* red, green, blue */
} g;

static const char *str(uint32_t a)
{
    const char *s = gamedata_string(a);
    return s ? s : "";
}

static const char *ptr_str(uint32_t table, int i, int stride)
{
    uint32_t p = gamedata_word(table + (uint32_t)(i * stride), 0);
    if (!p)
        return "";
    return str(p >= 0x08804000u ? p - 0x08804000u : p);
}

/* FUN_089f2d24: the body's pattern count */
static int pattern_count(int body)
{
    int n = (int)gamedata_word(OE_FILE_TABLE + (uint32_t)body * 16 + 12, 0);
    return n > 0 ? n : 1;
}

static void ask(const char *text, int start_no)
{
    g.q_up = true;
    g.q_text = text;
    g.q_cursor = start_no;
    g.q_result = 0;
}

/* The question box: circle picks, cross is back (3), left / right move. Returns 0
 * while it is up, else the button: 1 Yes, 2 No, 3 back. */
static int ask_step(const DebugPad *pad)
{
    if (!g.q_up)
        return g.q_result;
    if (pad->pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT))
        g.q_cursor ^= 1;
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.q_result = g.q_cursor ? 2 : 1;
    else if (pad->pressed & PSP_CTRL_CROSS)
        g.q_result = 3;
    if (g.q_result)
        g.q_up = false;
    return 0;
}

static void model_free(void)
{
    okemodel_free(g.model);
    g.model = NULL;
    g.sc = NULL;
    g.body = -1;
}

/* LOAD's Yes: the defaults, then the file (FUN_0885bd14, oke_data.c), the body and
 * pattern, and the OKE drawn (FUN_0885b794).
 *
 * The COkeEdit ctor's OKE data (FUN_0885b590): body 10, pattern 0, colours 0xFF006464 /
 * 0xFF640064, specular 2, weapons 1, the rest at its ctors' values. */
static void data_defaults(int body, int pattern)
{
    static const int ones[5] = {1, 1, 1, 1, 1};
    oke_data_reset(g.data, body, pattern, 0xFF006464u, 0xFF640064u, 2, ones);
}

static void load_oke(int body, int pattern)
{
    model_free();
    data_defaults(body, pattern);
    long size = 0;
    char *text = oke_file_text(body, &size);
    if (text) {
        oke_data_parse(g.data, text);
        SDL_free(text);
    }
    g.main = g.data->main;
    g.accent = g.data->accent;
    g.specular = g.data->specular;
    memcpy(g.weapons, g.data->weapons, sizeof g.weapons);
    g.body = body;
    g.pattern = pattern;
    g.sc = oke_scripts_get(body);
    g.model = okemodel_load(body, pattern);
    if (g.model) {
        okemodel_set_battle_weapons(g.model, g.weapons);
        okemodel_set_paint_colors(g.model, g.main, g.accent);
        okemodel_set_polish(g.model, g.specular);
    }
    SDL_Log("[debug] OKE EDIT: loaded %s pattern %d (%s), colours %08X / %08X, specular %d", ptr_str(OE_OKE_NAMES, body, 8),
            pattern, g.model ? "model loaded" : "model not loaded", (unsigned)g.main, (unsigned)g.accent, g.specular);
}

void okeedit_close(void)
{
    model_free();
    SDL_free(g.data);
    g.data = NULL;
    for (int i = 0; i < 3; i++) {
        gmo_free(g.axis[i]);
        g.axis[i] = NULL;
    }
    g.open = false;
}

void okeedit_open(void)
{
    okeedit_close();
    memset(&g, 0, sizeof g);
    g.open = true;
    g.body = -1;
    g.mode = M_START;
    /* FUN_089f1c84 */
    g.rot[1] = OE_PI;
    g.dst = -16.0f;
    g.ext[0] = 100; /* FUN_08858aa4: weight 100, A / B / C 0 */
    g.gravity = 0;
    g.form = 0;
    g.altitude = 0.0f;
    g.data = SDL_malloc(sizeof *g.data);
    if (!g.data) {
        g.open = false;
        return;
    }
    data_defaults(10, 0);
    g.main = g.data->main;
    g.accent = g.data->accent;
    g.specular = g.data->specular;
    memcpy(g.weapons, g.data->weapons, sizeof g.weapons);
    g.axis[0] = gmo_load(str(OE_AXIS_R));
    g.axis[1] = gmo_load(str(OE_AXIS_G));
    g.axis[2] = gmo_load(str(OE_AXIS_B));
    for (int i = 0; i < 3; i++)
        if (g.axis[i])
            gmo_set_tint(g.axis[i], 0x80FFFFFFu);
    SDL_Log("[debug] OKE EDIT: the editor (axis models %s)", g.axis[0] && g.axis[1] && g.axis[2] ? "loaded" : "missing");
}

static void load_open(void)
{
    g.mode = M_LOAD;
    g.ld_state = 0;
    g.ld_cursor = 0;
    g.ld_pattern = 0;
}

/* FUN_08ba3dd0 */
static void load_step(const DebugPad *pad)
{
    if (g.cam)
        return;
    if (g.ld_state <= 0) {
        g.ld_state = 1;
        return;
    }
    if (g.ld_state == 2) {
        int r = ask_step(pad);
        if (!r)
            return;
        if (r == 1) {
            load_oke(g.ld_cursor, g.ld_pattern);
            g.mode = M_MENU; /* the child is done: released, back to the menu */
        } else {
            g.ld_state = 1;
        }
        return;
    }
    unsigned rep = pad->repeat;
    if (rep & PSP_CTRL_UP) {
        if (--g.ld_cursor < 0)
            g.ld_cursor = OE_BODIES - 1;
        g.ld_pattern = 0;
    } else if (rep & PSP_CTRL_DOWN) {
        if (++g.ld_cursor > OE_BODIES - 1)
            g.ld_cursor = 0;
        g.ld_pattern = 0;
    } else if (rep & PSP_CTRL_LEFT) {
        if (g.ld_cursor > OE_ROWS - 1)
            g.ld_cursor -= OE_ROWS;
        g.ld_pattern = 0;
    } else if (rep & PSP_CTRL_RIGHT) {
        if (g.ld_cursor < OE_ROWS - 1)
            g.ld_cursor += OE_ROWS;
        g.ld_pattern = 0;
    }
    if (rep & PSP_CTRL_LTRIGGER) {
        if (--g.ld_pattern < 0)
            g.ld_pattern = pattern_count(g.ld_cursor) - 1;
    } else if (rep & PSP_CTRL_RTRIGGER) {
        if (++g.ld_pattern >= pattern_count(g.ld_cursor))
            g.ld_pattern = 0;
    }
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        ask(str(OE_STR_LOAD_ASK), 0);
        g.ld_state = 2;
    } else if (pad->pressed & (PSP_CTRL_SELECT | PSP_CTRL_CROSS)) {
        g.mode = M_MENU;
        SDL_Log("[debug] OKE EDIT: LOAD closed without loading");
    }
}

/* FUN_08859da8 on the OKE drawn: the paint and polish */
static void paint_model(uint32_t main, uint32_t accent, int specular)
{
    if (!g.model)
        return;
    okemodel_set_paint_colors(g.model, main, accent);
    okemodel_set_polish(g.model, specular);
}

static uint32_t pack_color(const int *c)
{
    return 0xFF000000u | (uint32_t)c[0] | (uint32_t)c[1] << 8 | (uint32_t)c[2] << 16;
}

/* GLOBAL's COLOR, EQUIPMENT and EXT (cases 5-7): each child starts in state 0 and
 * copies what it edits; COLOR from the OKE data's paint (the low three bytes of each
 * colour and the specular), EQUIPMENT from its five weapons. */
static void child_open(int mode)
{
    g.mode = mode;
    g.ch_state = 0;
    g.ch_cursor = 0;
    if (mode == M_COLOR) {
        for (int i = 0; i < 3; i++) {
            g.ch_color[i] = (int)(g.main >> (8 * i) & 0xFF);
            g.ch_color[3 + i] = (int)(g.accent >> (8 * i) & 0xFF);
        }
        g.ch_color[6] = g.specular;
    } else if (mode == M_EQUIP) {
        memcpy(g.ch_weapons, g.weapons, sizeof g.weapons);
    }
}

/* The three children's shared start: nothing in the camera mode, and state 0 only
 * moves to 1 (nothing drawn or read that frame). Then up / down (the pad's repeat)
 * move the cursor through `rows`, wrapping. Returns false when the frame stops. */
static bool child_begin(const DebugPad *pad, int rows)
{
    if (g.cam)
        return false;
    if (g.ch_state <= 0) {
        g.ch_state = 1;
        return false;
    }
    if (pad->repeat & PSP_CTRL_UP) {
        if (--g.ch_cursor < 0)
            g.ch_cursor = rows - 1;
    } else if (pad->repeat & PSP_CTRL_DOWN) {
        if (++g.ch_cursor > rows - 1)
            g.ch_cursor = 0;
    }
    return true;
}

/* COLOR (0x3C object, update FUN_08ba434c): left / right (the pad's repeat, left
 * first) take or add 1, the colours within 0..100 and the specular within 0..4, and
 * repaint the OKE drawn. A fresh circle keeps the values (FUN_0885b6b4: into the OKE
 * data's paint); a fresh select or cross puts the data's paint back on the OKE drawn.
 * Both end COLOR. */
static void color_step(const DebugPad *pad)
{
    if (!child_begin(pad, 7))
        return;
    int *v = &g.ch_color[g.ch_cursor];
    int top = g.ch_cursor == 6 ? 4 : 100;
    bool changed = false;
    if (pad->repeat & PSP_CTRL_LEFT) {
        *v = *v - 1 < 0 ? 0 : *v - 1;
        changed = true;
    } else if (pad->repeat & PSP_CTRL_RIGHT) {
        *v = *v + 1 > top ? top : *v + 1;
        changed = true;
    }
    if (changed)
        paint_model(pack_color(&g.ch_color[0]), pack_color(&g.ch_color[3]), g.ch_color[6]);
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        g.main = pack_color(&g.ch_color[0]);
        g.accent = pack_color(&g.ch_color[3]);
        g.specular = g.ch_color[6];
        g.mode = M_MENU;
        SDL_Log("[debug] OKE EDIT: COLOR kept %08X / %08X, specular %d", (unsigned)g.main, (unsigned)g.accent, g.specular);
    } else if (pad->pressed & (PSP_CTRL_SELECT | PSP_CTRL_CROSS)) {
        paint_model(g.main, g.accent, g.specular);
        g.mode = M_MENU;
        SDL_Log("[debug] OKE EDIT: COLOR closed, the paint put back");
    }
}

/* EQUIPMENT (0x38 object, update FUN_08ba48cc): left / right (the pad's repeat) take
 * or add 1 to the cursor's weapon, kept within 0..0x3B (so an empty slot, 0x3C, gets
 * 0x3B either way), and put the five on the OKE drawn (FUN_0885a8bc). A fresh circle
 * just ends EQUIPMENT: the OKE drawn keeps the weapons but the OKE data doesn't get
 * them. A fresh select or cross copies them into the data (FUN_0885b75c), puts the
 * data's weapons on the OKE drawn and ends. (Read in the machine code at 0x08ba4bf8:
 * circle goes straight to the end.) */
static void equip_step(const DebugPad *pad)
{
    if (!child_begin(pad, OKEMODEL_WEAPON_SLOTS))
        return;
    int *v = &g.ch_weapons[g.ch_cursor];
    bool changed = false;
    if (pad->repeat & PSP_CTRL_LEFT) {
        *v = *v - 1 < 0 ? 0 : *v - 1;
        changed = true;
    } else if (pad->repeat & PSP_CTRL_RIGHT) {
        *v = *v + 1 > OE_NO_WEAPON - 1 ? OE_NO_WEAPON - 1 : *v + 1;
        changed = true;
    }
    if (changed && g.model)
        okemodel_set_battle_weapons(g.model, g.ch_weapons);
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        g.mode = M_MENU;
        SDL_Log("[debug] OKE EDIT: EQUIPMENT closed (the OKE data keeps its weapons)");
    } else if (pad->pressed & (PSP_CTRL_SELECT | PSP_CTRL_CROSS)) {
        memcpy(g.weapons, g.ch_weapons, sizeof g.weapons);
        if (g.model)
            okemodel_set_battle_weapons(g.model, g.weapons);
        g.mode = M_MENU;
        SDL_Log("[debug] OKE EDIT: EQUIPMENT kept %d %d %d %d %d", g.weapons[0], g.weapons[1], g.weapons[2], g.weapons[3],
                g.weapons[4]);
    }
}

/* EXT (0x20 object, update FUN_08ba4d54) edits COkeEdit's values in place: left /
 * right (the pad's repeat) take or add 10 to WEIGHT (50..200) or A / B / C (0..99), 1
 * to the gravity kind (0..2, the CBattleOke's gravity from FUN_08ab1508), the
 * altitude (0..100) and the form (0..4, FUN_0883f7d0). A fresh select or cross ends
 * EXT; it has no circle. */
static void ext_step(const DebugPad *pad)
{
    if (!child_begin(pad, 7))
        return;
    int d = (pad->repeat & PSP_CTRL_LEFT) ? -1 : (pad->repeat & PSP_CTRL_RIGHT) ? 1 : 0;
    if (d) {
        switch (g.ch_cursor) {
        case 4:
            g.gravity += d;
            g.gravity = g.gravity < 0 ? 0 : g.gravity > 2 ? 2 : g.gravity;
            break;
        case 5: {
            int a = (int)g.altitude + d;
            g.altitude = (float)(a < 0 ? 0 : a > 100 ? 100 : a);
            break;
        }
        case 6:
            g.form += d;
            g.form = g.form < 0 ? 0 : g.form > 4 ? 4 : g.form;
            break;
        default: {
            int *v = &g.ext[g.ch_cursor];
            int lo = g.ch_cursor == 0 ? 50 : 0, hi = g.ch_cursor == 0 ? 200 : 99;
            *v += 10 * d;
            *v = *v < lo ? lo : *v > hi ? hi : *v;
            break;
        }
        }
    }
    if (pad->pressed & (PSP_CTRL_SELECT | PSP_CTRL_CROSS)) {
        g.mode = M_MENU;
        SDL_Log("[debug] OKE EDIT: EXT closed (weight %d, A %d, B %d, C %d, gravity %c, altitude %d, form %d)", g.ext[0],
                g.ext[1], g.ext[2], g.ext[3], 'A' + g.gravity, (int)g.altitude, g.form);
    }
}

static char g_write_dir[1024]; /* the test's folder in place of the data folder */

void okeedit_set_write_dir(const char *dir)
{
    snprintf(g_write_dir, sizeof g_write_dir, "%s", dir ? dir : "");
}

/* Makes each folder of `path` (up to its last separator) that isn't there yet. */
static void make_folders(const char *path)
{
    char buf[1100];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *c = buf + 1; *c; c++)
        if (*c == '/' || *c == '\\') {
            char keep = *c;
            *c = 0;
            if (!SDL_GetPathInfo(buf, NULL))
                SDL_CreateDirectory(buf);
            *c = keep;
        }
}

/* WRITE's Yes (FUN_089ef198 mode 0xC): FUN_0885baa4 on the OKE data, to "host0:" and
 * the body's file name (COkeFile, FUN_089f2bc4: okeedit/<body>.txt). host0: is the
 * developers' PC; a retail PSP has none. The port writes the file in its data folder
 * instead (data/okeedit/<body>.txt), never to the disc. The OKE data holds the paint
 * COLOR kept and the weapons EQUIPMENT kept; before any load it is the ctor's (body
 * 10, no parts, poses or scripts), as in the game. */
static void write_oke(void)
{
    OkeData *d = g.data;
    d->main = g.main;
    d->accent = g.accent;
    d->specular = g.specular;
    memcpy(d->weapons, g.weapons, sizeof g.weapons);
    const char *name = ptr_str(OE_FILE_TABLE, d->body, 16);
    char path[1100];
    if (g_write_dir[0])
        snprintf(path, sizeof path, "%s/%s", g_write_dir, name);
    else
        portable_data_path(name, path, sizeof path);
    size_t len = 0;
    char *text = name[0] ? oke_data_write(d, &len) : NULL;
    bool ok = false;
    if (text) {
        make_folders(path);
        SDL_IOStream *f = SDL_IOFromFile(path, "wb");
        if (f) {
            ok = SDL_WriteIO(f, text, len) == len;
            ok = SDL_CloseIO(f) && ok;
        }
    }
    SDL_free(text);
    if (ok)
        snprintf(g.written, sizeof g.written, "%s", path);
    SDL_Log("[debug] OKE EDIT: WRITE %s %s (%zu bytes)", ok ? "wrote" : "couldn't write", path, len);
}

/* FUN_089f114c */
static void menu_step(const DebugPad *pad)
{
    if (g.cam)
        return;
    int was = g.cursor;
    if (pad->repeat & PSP_CTRL_UP) {
        if (--g.cursor < 0)
            g.cursor = OE_ITEMS - 1;
    } else if (pad->repeat & PSP_CTRL_DOWN) {
        if (++g.cursor > OE_ITEMS - 1)
            g.cursor = 0;
    }
    if (g.cursor != was)
        g.not_ported = 0;
    if (!(pad->pressed & PSP_CTRL_CIRCLE))
        return;
    if (g.cursor == ITEM_LOAD) {
        load_open();
    } else if (g.cursor == ITEM_WRITE) {
        ask(str(OE_STR_WRITE_ASK), 0); /* options 0x10: starts on Yes */
        g.mode = M_WRITE_ASK;
    } else if (g.cursor == ITEM_COLOR) {
        child_open(M_COLOR);
    } else if (g.cursor == ITEM_EQUIP) {
        child_open(M_EQUIP);
    } else if (g.cursor == ITEM_EXT) {
        child_open(M_EXT);
    } else if (g.cursor == ITEM_END) {
        ask(str(OE_STR_END_ASK), 1); /* options 0x110: starts on No */
        g.mode = M_END_ASK;
    } else {
        g.not_ported = 1;
        SDL_Log("[debug] OKE EDIT: %s isn't ported yet", ptr_str(OE_NAMES, g.cursor, 4));
    }
}

/* FUN_089eecb4: the multiple of `step` nearest to v */
static float snap(float v, float step)
{
    float base = (float)((double)v - fmod((double)v, (double)step));
    float next = base + (v < 0.0f ? -step : step);
    return fabsf(v - next) < fabsf(v - base) ? next : base;
}

static float wrap_angle(float a)
{
    if (a < -OE_PI) {
        a -= (float)(int)(a * 0.15915494f) * 6.2831855f;
        if (a < -OE_PI)
            a += 6.2831855f;
    } else if (a > OE_PI) {
        a -= (float)(int)(a * 0.15915494f) * 6.2831855f;
        if (a > OE_PI)
            a -= 6.2831855f;
    }
    return a;
}

/* FUN_089ef198's camera mode. Held buttons with the d-pad held: circle moves the
 * distance (2 a second), cross the target's z, square its x / y, none turns it (a
 * radian a second). With L held (and not R) the same with the d-pad's repeat in steps:
 * snapped to and moved by 5, or pi/4 for the turns. */
static void okeedit_camera(const DebugPad *pad, float dt)
{
    unsigned h = pad->held, r = pad->repeat;
    bool steps = (h & PSP_CTRL_LTRIGGER) && !(h & PSP_CTRL_RTRIGGER);
    unsigned d = steps ? r : h;
    float *v = NULL;
    float sign = 0.0f;
    if (h & PSP_CTRL_CIRCLE) {
        v = &g.dst;
        sign = (d & PSP_CTRL_UP) ? 1.0f : (d & PSP_CTRL_DOWN) ? -1.0f : 0.0f;
        if (!steps)
            sign *= 2.0f;
    } else if (h & PSP_CTRL_CROSS) {
        v = &g.target[2];
        sign = (d & PSP_CTRL_UP) ? -1.0f : (d & PSP_CTRL_DOWN) ? 1.0f : 0.0f;
    } else if (h & PSP_CTRL_SQUARE) {
        if (d & PSP_CTRL_UP) {
            v = &g.target[1];
            sign = 1.0f;
        } else if (d & PSP_CTRL_DOWN) {
            v = &g.target[1];
            sign = -1.0f;
        } else if (d & PSP_CTRL_RIGHT) {
            v = &g.target[0];
            sign = 1.0f;
        } else if (d & PSP_CTRL_LEFT) {
            v = &g.target[0];
            sign = -1.0f;
        }
    } else {
        if (d & PSP_CTRL_UP) {
            v = &g.rot[0];
            sign = 1.0f;
        } else if (d & PSP_CTRL_DOWN) {
            v = &g.rot[0];
            sign = -1.0f;
        } else if (d & PSP_CTRL_RIGHT) {
            v = &g.rot[1];
            sign = 1.0f;
        } else if (d & PSP_CTRL_LEFT) {
            v = &g.rot[1];
            sign = -1.0f;
        }
        if (v && steps) {
            *v = snap(*v, OE_STEP_TURN) + sign * OE_STEP_TURN;
            return;
        }
    }
    if (!v || sign == 0.0f)
        return;
    if (steps)
        *v = (float)((double)snap(*v, OE_STEP_MOVE) + (double)sign * 5.0);
    else
        *v += sign * dt;
}

bool okeedit_step(float dt, const DebugPad *pad, uint8_t stick_lx, uint8_t stick_ly)
{
    if (!g.open)
        return false;
    switch (g.mode) {
    case M_START:
        g.cursor = ITEM_LOAD;
        load_open();
        break;
    case M_MENU:
        menu_step(pad);
        break;
    case M_END:
        SDL_Log("[debug] OKE EDIT ended: back to the menu");
        okeedit_close();
        return false;
    case M_END_ASK: {
        int r = ask_step(pad);
        if (r)
            g.mode = r == 1 ? M_END : M_MENU;
        break;
    }
    case M_WRITE_ASK: {
        int r = ask_step(pad);
        if (r) {
            if (r == 1)
                write_oke();
            g.mode = M_MENU;
        }
        break;
    }
    default:
        break;
    }
    if (pad->pressed & PSP_CTRL_START)
        g.cam = !g.cam;
    if (stick_ly > 0xA0)
        g.rot[0] += dt;
    else if (stick_ly < 0x60)
        g.rot[0] -= dt;
    if (stick_lx < 0x60)
        g.rot[1] += dt;
    else if (stick_lx > 0xA0)
        g.rot[1] -= dt;
    if (g.cam) {
        okeedit_camera(pad, dt);
        for (int i = 0; i < 3; i++)
            g.rot[i] = wrap_angle(g.rot[i]);
    }
    if (g.mode == M_LOAD)
        load_step(pad);
    else if (g.mode == M_COLOR)
        color_step(pad);
    else if (g.mode == M_EQUIP)
        equip_step(pad);
    else if (g.mode == M_EXT)
        ext_step(pad);
    return true;
}

/* ---- drawing ---- */

static void oe_text_draw(void (*print)(int x, int y, const char *s))
{
    char line[96];
    if (g.mode == M_MENU && !g.cam) {
        print(0, 0, str(OE_STR_GLOBAL));
        for (int i = 0; i < OE_ITEMS; i++) {
            if (i == g.cursor)
                print(0, 0x10 + 10 * i, str(OE_STR_STAR));
            print(0x10, 0x10 + 10 * i, ptr_str(OE_NAMES, i, 4));
        }
        if (g.not_ported)
            print(480 - 8 * 17, 0, "(NOT PORTED YET)");
    } else if (g.mode >= 4 && g.mode != M_WRITE_ASK) {
        /* FUN_089ef198's default case: modes 7 (ACTION) and 0xC (WRITE's question) have
         * their own cases and draw no name */
        print(0, 0, ptr_str(OE_NAMES, g.cursor, 4));
    }
    if (g.mode == M_LOAD && !g.cam && g.ld_state == 1) {
        int i = 0;
        for (int col = 0; col < 2 && i < OE_BODIES; col++)
            for (int row = 0; row < OE_ROWS && i < OE_BODIES; row++, i++) {
                int y = 0x10 + 0xC * row;
                if (i == g.ld_cursor)
                    print(col * 0x40, y, str(OE_STR_STAR));
                print(0x10 + col * 0x40, y, ptr_str(OE_OKE_NAMES, i, 8));
            }
        snprintf(line, sizeof line, str(OE_STR_PATTERN), g.ld_pattern);
        print(0x50, 0, line);
    }
    if ((g.mode == M_COLOR || g.mode == M_EQUIP || g.mode == M_EXT) && !g.cam && g.ch_state == 1) {
        int rows = g.mode == M_EQUIP ? OKEMODEL_WEAPON_SLOTS : 7;
        for (int i = 0; i < rows; i++) {
            int y = 0x10 + 10 * i;
            if (i == g.ch_cursor)
                print(0, y, str(OE_STR_STAR));
            if (g.mode == M_COLOR) {
                snprintf(line, sizeof line, str(OE_STR_INT), str(k_color_label[i]), g.ch_color[i]);
            } else if (g.mode == M_EQUIP) {
                if (g.ch_weapons[i] == OE_NO_WEAPON)
                    continue; /* an empty slot has no row, only the cursor */
                snprintf(line, sizeof line, str(OE_STR_WEAPON), g.ch_weapons[i]);
            } else if (i == 4) {
                snprintf(line, sizeof line, str(OE_STR_CHAR), str(k_ext_label[i]), 'A' + g.gravity);
            } else if (i == 5) {
                snprintf(line, sizeof line, str(OE_STR_INT), str(k_ext_label[i]), (int)g.altitude);
            } else if (i == 6) {
                snprintf(line, sizeof line, str(OE_STR_STR), str(k_ext_label[i]), str(k_form_name[g.form]));
            } else {
                snprintf(line, sizeof line, str(OE_STR_INT), str(k_ext_label[i]), g.ext[i]);
            }
            print(0x10, y, line);
        }
    }
    if (g.cam) {
        static const int xs[6] = {0x40, 0x40, 0x40, 0x100, 0x100, 0x100};
        static const int ys[6] = {10, 0x14, 0x1E, 10, 0x14, 0x1E};
        float val[6] = {g.target[0] * 100.0f, g.target[1] * 100.0f, g.target[2] * 100.0f,
                        g.rot[0] * 57.295776f, g.rot[1] * 57.295776f, g.dst * 100.0f};
        print(0xD8, 0, str(OE_STR_CAMERA));
        for (int i = 0; i < 6; i++) {
            float f = val[i] >= 0.0f ? val[i] + 0.5f : val[i] - 0.5f;
            snprintf(line, sizeof line, str(k_cam_fmt[i]), (int)f);
            print(xs[i], ys[i], line);
        }
    }
}

static void ask_draw(void (*print)(int x, int y, const char *s))
{
    if (!g.q_up)
        return;
    ui_fill(24, 80, 432, 112, 0xFF303030u);
    ui_fill(24, 80, 432, 1, 0xFFFFFFFFu);
    ui_fill(24, 191, 432, 1, 0xFFFFFFFFu);
    char line[64];
    int y = 96;
    const char *c = g.q_text ? g.q_text : "";
    bool wide = false;
    for (const unsigned char *u = (const unsigned char *)c; *u; u++)
        wide |= *u >= 0x80;
    if (wide) {
        /* WRITE's question is Japanese (Shift-JIS), which the debug font can't show:
         * the game's own font draws it (lines 18 apart). */
        TextStyle st = text_style_native(0, 0, 2, 0xFFFFFFFFu, 0);
        text_draw(c, &st, 40, 92, 0, NULL, NULL);
        c = "";
    }
    while (*c && y < 152) {
        size_t n = strcspn(c, "\n");
        if (n > 50)
            n = 50;
        snprintf(line, sizeof line, "%.*s", (int)n, c);
        print(40, y, line);
        y += 12;
        c += n;
        if (*c == '\n')
            c++;
    }
    print(40, 168, g.q_cursor ? "  YES  [NO]" : " [YES]  NO");
}

/* The grid (FUN_08b21bfc) in the object's colour */
static void grid_draw(uint32_t color)
{
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_TEXTURE_2D);
    float *line = sceGuGetMemory(2 * 2 * 3 * sizeof(float));
    if (!line)
        return;
    const float xz[12] = {-0.5f, 0, 0, 0.5f, 0, 0, 0, 0, -0.5f, 0, 0, 0.5f};
    memcpy(line, xz, sizeof xz);
    sceGuColor(color);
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

/* The camera's look-at (FUN_089ef198 at 0x089f0894) as the GU_VIEW matrix */
static void camera_view(void)
{
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 t = {g.target[0], g.target[1], g.target[2]};
    sceGumTranslate(&t);
    sceGumRotateZ(g.rot[2]); /* gum order: the x turn reaches a vertex first */
    sceGumRotateY(g.rot[1]);
    sceGumRotateX(g.rot[0]);
    ScePspFVector3 d = {0.0f, 0.0f, g.dst};
    sceGumTranslate(&d);
    ScePspFMatrix4 m;
    sceGumStoreMatrix(&m);
    /* m[12..14] the translation, m[8..10] the z axis, m[4..6] the y axis */
    ScePspFVector3 eye = {m.m[12], m.m[13], m.m[14]};
    ScePspFVector3 at = {m.m[12] + m.m[8], m.m[13] + m.m[9], m.m[14] + m.m[10]};
    ScePspFVector3 up = {m.m[4], m.m[5], m.m[6]};
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &at, &up);
}

static void axes_draw(const OkeSkel *k)
{
    int n = okemodel_bone_count(g.model);
    if (n <= 0 || !g.sc)
        return;
    int b = g.bone < n - 1 ? g.bone : n - 1;
    if (b < 0)
        b = 0;
    g.bone = b;
    int parent = b < OKE_BONES ? g.sc->parent[b] : -1;
    ScePspFMatrix4 pw;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    if (parent >= 0 && parent != b &&
        okemodel_skel_bone_matrix(g.model, k->root, (const float (*)[4])k->q, OKE_BONES, parent, &pw)) {
        sceGumLoadMatrix(&pw);
    } else {
        ScePspFVector3 r = {k->root[0], k->root[1], k->root[2]};
        sceGumTranslate(&r);
    }
    sceGumStoreMatrix(&pw);
    const float *pv = b < OKE_BONES ? g.sc->pivot[b] : (const float[3]){0, 0, 0};
    ScePspFVector3 piv = {pv[0], pv[1], pv[2]}, five = {5.0f, 5.0f, 5.0f};
    const float ax = 0.0f, ay = 0.0f, az = 0.0f; /* MOTION's angles (+0xD6190), not ported */
    sceGuBlendFunc(0, 2, 3, 0, 0);
    for (int i = 2; i >= 0; i--) { /* blue, green, red: the draw list's order */
        if (!g.axis[i])
            continue;
        sceGumLoadMatrix(&pw);
        sceGumTranslate(&piv);
        sceGumRotateY(ay);
        if (i == 2) {
            sceGumRotateX(ax);
            sceGumRotateZ(az);
            sceGumRotateY(-1.5707964f);
        } else if (i == 1) {
            sceGumRotateZ(1.5707964f);
        } else {
            sceGumRotateX(ax);
        }
        sceGumScale(&five);
        sceGumUpdateMatrix();
        gmo_draw(g.axis[i]);
    }
}

void okeedit_draw(void (*print)(int x, int y, const char *s))
{
    if (!g.open)
        return;
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(30.0f, 480.0f / 272.0f, 1.0f, 1000.0f);
    camera_view();
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGuShadeModel(1);
    OkeSkel k;
    memset(&k, 0, sizeof k);
    if (g.model && g.sc) {
        oke_skel_pose(g.sc, 0, &k);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumUpdateMatrix();
        ScePspFVector3 light = {-5.0f, 10.0f, 5.0f}; /* FUN_08b17cf4 */
        sceGuEnable(GU_LIGHTING);
        sceGuEnable(GU_LIGHT0);
        sceGuDisable(GU_LIGHT1);
        sceGuDisable(GU_LIGHT2);
        sceGuDisable(GU_LIGHT3);
        sceGuAmbient(0xFF404040u); /* FUN_08b17ba4 */
        sceGuColorMaterial(0);
        sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &light);
        sceGuLightColor(0, GU_AMBIENT, 0xFF000000u);
        sceGuLightColor(0, GU_DIFFUSE, 0xFFFFFFFFu);
        sceGuLightColor(0, GU_SPECULAR, 0xFFFFFFFFu);
        sceGuTexFunc(0, 1);
        sceGuTexFilter(1, 1);
        okemodel_draw_skel(g.model, k.root, (const float (*)[4])k.q, OKE_BONES, 0);
        axes_draw(&k);
    }
    sceGuBlendFunc(0, 2, 3, 0, 0);
    grid_draw(0x8000FF00u);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGuDisable(GU_LIGHTING);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    oe_text_draw(print);
    ask_draw(print);
}

/* ---- for the test ---- */

bool okeedit_is_open(void) { return g.open; }
int okeedit_mode(void) { return g.open ? g.mode : -1; }
int okeedit_cursor(void) { return g.cursor; }
int okeedit_load_cursor(int *pattern)
{
    if (pattern)
        *pattern = g.ld_pattern;
    return g.ld_cursor;
}
int okeedit_body(int *pattern)
{
    if (pattern)
        *pattern = g.pattern;
    return g.body;
}
bool okeedit_camera_mode(float target[3], float rot[3], float *dst)
{
    if (target)
        memcpy(target, g.target, sizeof g.target);
    if (rot)
        memcpy(rot, g.rot, sizeof g.rot);
    if (dst)
        *dst = g.dst;
    return g.cam;
}
bool okeedit_asking(int *cursor)
{
    if (cursor)
        *cursor = g.q_cursor;
    return g.q_up;
}
uint32_t okeedit_colors(uint32_t *accent, int *specular, int weapons[5])
{
    if (accent)
        *accent = g.accent;
    if (specular)
        *specular = g.specular;
    if (weapons)
        memcpy(weapons, g.weapons, sizeof g.weapons);
    return g.main;
}
int okeedit_child_cursor(void) { return g.ch_cursor; }
void okeedit_child_values(int color[7], int weapons[5])
{
    if (color)
        memcpy(color, g.ch_color, sizeof g.ch_color);
    if (weapons)
        memcpy(weapons, g.ch_weapons, sizeof g.ch_weapons);
}
void okeedit_ext(int ext[4], int *gravity, int *altitude, int *form)
{
    if (ext)
        memcpy(ext, g.ext, sizeof g.ext);
    if (gravity)
        *gravity = g.gravity;
    if (altitude)
        *altitude = (int)g.altitude;
    if (form)
        *form = g.form;
}
const char *okeedit_written(void) { return g.written; }
