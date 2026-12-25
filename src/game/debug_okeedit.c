/* The debug menu's OKE EDIT (0x08bb44c0), the developers' OKE editor (okeedit.cpp):
 * its frame and the tools ported so far (docs/DESIGN.md's "Plan: the debug menu's OKE
 * EDIT": steps 1-5). See docs/mod-features/debug-menu.md
 * for how to use it.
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
 * ASSEMBLY (GLOBAL case 0, step 4a): see the block above assembly_open. MOTION (case 1,
 * step 5): see the one above motion_open.
 *
 * MOTION_TEST (case 8, step 5c): see the block above mtest_open.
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
 * VIEW in debug_menu.c, until ASSEMBLY or MOTION lays a pose over it, see ext_pose), the three axis models (common/axis_b/g/r.gmo, colour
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
 * +0xD6190, x / y / z) and scaled by 5: blue y, x, z, then a
 * y turn of -pi/2; green y, then a z turn of +pi/2; red y, x. Before the first load
 * there is no OKE, so only the grid shows.
 *
 * Port choices, not the game's: the PSP's message dialog is drawn as a plain box in the
 * debug font (as UTILITY > MSGDIALOG's); the GLOBAL items that aren't ported yet say
 * "(NOT PORTED YET)"; WRITE's file goes to the port's data folder (write_oke); EXT's
 * values are only kept, for S PLAY's movement
 * (oke_frame; ACTION isn't ported yet). In the game a tool updates before the object in
 * a frame, from the frame after its making on (FUN_08b0d58c: priority 1 against 0); the
 * port runs the object first, so what is drawn can be a frame apart. Not read: the draw
 * state of the axis models, and how the
 * game places a root bone's axis (the port: at the pose's root offset, where it draws
 * the body). Not compared with PPSSPP (the debug menu can't be reached there). */
#include "debug_okeedit.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "debug_menu.h"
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
/* ASSEMBLY */
#define OE_ASM_NAMES S(0x08c83e24u)   /* ADD .. DEL, 16 pointers */
#define OE_STR_BONE S(0x08c187f4u)    /* "BONE %2d" */
#define OE_STR_BONE_N S(0x08c18800u)  /* "BONE N %2d" */
#define OE_STR_PRIM_N S(0x08c1880cu)  /* "PRIM N %3d" */
#define OE_STR_TURRET S(0x08c18818u)  /* "TURRET%2d" */
#define OE_STR_BODY S(0x08c18824u)    /* "BODY %2d" */
#define OE_STR_PART S(0x08c18490u)    /* "PART %d" */
#define OE_STR_PARENT S(0x08c18484u)  /* "PARENT %d" */
#define OE_STR_POS_X S(0x08c182dcu)   /* "    LR POS X %4d cm" */
#define OE_STR_POS_Y S(0x08c182f0u)
#define OE_STR_POS_Z S(0x08c18304u)
#define OE_STR_DEL_ASK S(0x08c18514u) /* Shift-JIS: delete the last part added? */
#define OE_LINK_LINES S(0x08c8d340u)  /* LINK's marker: 6 vertices (colour, x, y, z) */
#define OE_BIND_NAMES S(0x08c18354u)  /* "BIND X MIN" .. "BIND Z MAX", 12 bytes apart */
#define OE_STR_BIND_KEYS S(0x08c1839cu) /* "CIRCLE_RETURN", "TRIANGLE_0", "SQUARE_180", "CROSS_ALL_45", 16 apart */
#define OE_STR_BIND_ROW S(0x08c183dcu) /* "%s %4d dec" */
#define OE_STR_BIND_ASK S(0x08c183e8u) /* Shift-JIS: every part's turn limits to 45 degrees? */
#define OE_STR_BBOX_INDEX S(0x08c1855cu) /* "BBOX INDEX %d" */
#define OE_STR_CIRCLE_EDIT S(0x08c1856cu)
#define OE_STR_TRIANGLE_ADD S(0x08c1857cu)
#define OE_STR_SQUARE_DELETE S(0x08c1858cu)
#define OE_STR_CROSS_RETURN S(0x08c1859cu)
#define OE_STR_SCL_X S(0x08c18434u)
#define OE_STR_SCL_Y S(0x08c18448u)
#define OE_STR_SCL_Z S(0x08c1845cu)
#define OE_STR_HARD S(0x08c18470u)       /* "HARD %d" */
#define OE_STR_TIPTOE_ALL S(0x08c18634u) /* "TIPTOE 1:%2d 2:%2d .." */
#define OE_STR_TIPTOE S(0x08c18654u)     /* "TIPTOE %d" */
#define OE_STR_ATTACK_ALL S(0x08c18608u)
#define OE_STR_ATTACK S(0x08c18628u)
#define OE_STR_WEAPON_ALL S(0x08c185acu) /* "WEAPON 1:%2d,%2d 2:.." */
#define OE_STR_WEAPON_MOVE S(0x08c185f0u) /* "TRIANGLE SET MOVE BONE" */
/* MOTION */
#define OE_CMD_NAMES S(0x08c83e64u)    /* the commands 0x200-0x210's short names */
#define OE_MOTION_NAMES S(0x08c83ea8u) /* EDIT .. MARK, 31 pointers */
#define OE_STR_NUM3 S(0x08c18108u)     /* "%3d" */
#define OE_STR_POSE S(0x08c1810cu)
#define OE_STR_SCRIPT S(0x08c18114u)
#define OE_STR_POSE_N S(0x08c18b44u)   /* "POSE %3d" */
#define OE_STR_SCRIPT_N S(0x08c18b50u) /* "SCRIPT %3d" */
#define OE_STR_MIX S(0x08c18a1cu)      /* "MIX %d" */
#define OE_STR_FLAG S(0x08c18a00u)
#define OE_STR_LR_EDIT S(0x08c18d50u)
#define OE_STR_X_RETURN S(0x08c18d58u)
#define OE_STR_MARK S(0x08c18830u)
#define OE_STR_O_RETURN S(0x08c18884u)
#define OE_STR_P_DEL_USED S(0x08c18c40u) /* Shift-JIS: a script uses the pose; delete it still? */
#define OE_STR_P_DEL S(0x08c18ca4u)      /* Shift-JIS: delete the chosen pose? */
#define OE_STR_S_DEL S(0x08c18cd8u)      /* Shift-JIS: delete the chosen script? */
/* MOTION's S PLAY */
#define OE_STR_O_MODE S(0x08c189d0u) /* "O MODE %s" */
#define OE_STR_PHYSICS S(0x08c18950u)
#define OE_STR_MOTION S(0x08c18074u)
#define OE_STR_P_MODE S(0x08c189dcu) /* "P MODE %s" */
#define OE_STR_STAND S(0x08c18958u)
#define OE_STR_FLY S(0x08c18240u)
#define OE_STR_SPEED S(0x08c189e8u) /* "SPEED %2d" */
#define OE_STR_LOOP S(0x08c189f4u)  /* "LOOP %2d" */
#define OE_GRAVITY S(0x08c392c8u)   /* the three gravities (FUN_08ab1508) */
#define OE_MARK_FILE S(0x08c19070u)      /* the model MARK shows */
static const uint32_t k_attr_name[5] = {S(0x08c18d2cu), S(0x08c18d34u), S(0x08c18d3cu), S(0x08c18d44u), S(0x08c18d4cu)};
static const uint32_t k_pose_row[6] = {S(0x08c18a24u), S(0x08c18a3cu), S(0x08c18a54u),
                                       S(0x08c18a6cu), S(0x08c18a80u), S(0x08c18a94u)};
static const uint32_t k_tiptoe_y[4] = {S(0x08c18aa8u), S(0x08c18abcu), S(0x08c18ad0u), S(0x08c18ae4u)};
static const uint32_t k_mark_row[3] = {S(0x08c1883cu), S(0x08c18854u), S(0x08c1886cu)}; /* "%2.1f" */
/* ATTACK's rows (start x, y, z, end x, y, z) and WEAPON's size rows */
/* S PLAY's twelve values, POS X .. WVL Z, and its eight lines of help */
static const uint32_t k_play_row[12] = {S(0x08c18890u), S(0x08c188a0u), S(0x08c188b0u), S(0x08c188c0u), S(0x08c188d0u), S(0x08c188e0u),
                                        S(0x08c188f0u), S(0x08c18900u), S(0x08c18910u), S(0x08c18920u), S(0x08c18930u), S(0x08c18940u)};
static const uint32_t k_play_help[8] = {S(0x08c18960u), S(0x08c1896cu), S(0x08c1897cu), S(0x08c1898cu),
                                        S(0x08c1899cu), S(0x08c189a8u), S(0x08c189b4u), S(0x08c189c0u)};
/* MOTION_TEST's five rows (BASE No, 1st No .. 4th No) and its eight lines of help */
static const uint32_t k_mtest_row[5] = {S(0x08c18d64u), S(0x08c18d70u), S(0x08c18d7cu), S(0x08c18d88u), S(0x08c18d94u)};
static const uint32_t k_mtest_help[8] = {S(0x08c18960u), S(0x08c18db0u), S(0x08c1896cu), S(0x08c18dc4u),
                                         S(0x08c18dd8u), S(0x08c18de8u), S(0x08c18df8u), S(0x08c18e08u)};
#define OE_STR_OVERRIDE S(0x08c18da0u) /* "OVERRIDE %d" */
static const uint32_t k_attack_row[6] = {S(0x08c1824cu), S(0x08c18264u), S(0x08c1827cu),
                                         S(0x08c18294u), S(0x08c182acu), S(0x08c182c4u)};
static const uint32_t k_weapon_scl[3] = {S(0x08c18318u), S(0x08c1832cu), S(0x08c18340u)};
static const uint32_t k_center_row[3] = {S(0x08c18660u), S(0x08c186a0u), S(0x08c186e0u)};
static const uint32_t k_symmetry_row[2] = {S(0x08c1872cu), S(0x08c18760u)};
#define OE_STR_CENTER S(0x08c18720u)     /* "CENTER %d" */
#define OE_STR_SYMMETRY S(0x08c18794u)   /* "SYMMETRY %d" */
#define OE_STR_SELECT_L S(0x08c187a0u)
#define OE_STR_SELECT_R S(0x08c187b4u)
#define OE_STR_SCALE S(0x08c187c8u)      /* "LR SCALE %f" */
#define OE_STR_UPDATE S(0x08c187d4u)
#define OE_STR_SCALE_RETURN S(0x08c187e4u)
#define OE_SIMPLE_FILE S(0x08c4959cu)    /* "common/simple.gmo" */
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
#define OE_PLAY_TURN 12.566371f /* S PLAY's turn: 4 pi (0x41490fdb) */
#define OE_STEP_MOVE 5.0f       /* L + d-pad: 5 (0x08c18ee8, a double) */

enum { M_START = 0, M_MENU = 1, M_END = 2, M_END_ASK = 3, M_ASSEMBLY = 4, M_MOTION = 6, M_LOAD = 8, M_COLOR = 9, M_EQUIP = 10, M_EXT = 11,
       M_WRITE_ASK = 12, M_MTEST = 13 };
enum { ITEM_ASSEMBLY = 0, ITEM_MOTION = 1, ITEM_LOAD = 3, ITEM_WRITE = 4, ITEM_COLOR = 5, ITEM_EQUIP = 6, ITEM_EXT = 7, ITEM_MTEST = 8, ITEM_END = 9 };
#define OE_NO_WEAPON 0x3C
/* ASSEMBLY's modes (+0x14) and its menu's items */
enum { AS_START = 0, AS_MENU = 1, AS_PART = 2, AS_LINK = 3, AS_POS = 4, AS_BIND = 5, AS_BBOX = 6,
       AS_TIPTOE = 7, AS_WEAPON = 8, AS_ATTACK = 9,
       AS_CENTER = 10, AS_SYMMETRY = 0xB, AS_SYMMETRY_R = 0xC, AS_SCALE = 0x12, AS_BBOX_EDIT = 0xD, AS_TIPTOE_EDIT = 0xE,
       AS_WEAPON_EDIT = 0xF, AS_ATTACK_EDIT = 0x10, AS_DEL_ASK = 0x11,
       AS_BIND_ASK = 0x13 };
enum { AS_ADD = 0, AS_PART_ITEM = 1, AS_LINK_ITEM = 2, AS_POS_ITEM = 3, AS_BIND_ITEM = 4, AS_BBOX_ITEM = 5, AS_TURRET = 6, AS_BODY = 7,
       AS_WEAPON_ITEM = 8, AS_ATTACK_ITEM = 9, AS_TIPTOE_ITEM = 10,
       AS_CENTER_ITEM = 11, AS_SYMMETRY_ITEM = 12, AS_BROKEN = 13, AS_SCALE_ITEM = 14,
       AS_DEL = 15 };
#define AS_ITEMS 16
/* MOTION's modes (+0x14) and its menu's items; items 7-0x17 put a command in the list */
enum { MO_START = 0, MO_MENU = 1, MO_ATTR = 2, MO_PLAY = 3, MO_EDIT = 4, MO_MIX = 5, MO_FLAG = 6, MO_S_DEL_ASK = 7,
       MO_P_DEL_ASK = 8, MO_MARK = 9 };
enum { MO_EDIT_ITEM = 0, MO_ENTER_ITEM = 1, MO_PLAY_ITEM = 2, MO_REVERSE_ITEM = 3, MO_MIX_ITEM = 4, MO_FLAG_ITEM = 5,
       MO_P_DEL_ITEM = 6, MO_ATTR_ITEM = 0x18, MO_DELETE_ITEM = 0x19, MO_S_PLAY_ITEM = 0x1A, MO_S_ENTER_ITEM = 0x1B,
       MO_S_LOAD_ITEM = 0x1C, MO_S_DEL_ITEM = 0x1D, MO_MARK_ITEM = 0x1E };
#define MO_ITEMS 31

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
    /* ASSEMBLY (0x1850 object): its mode (+0x14), menu cursor (+0x24), bone (+0x28),
     * the mode its last frame drew */
    int as_mode, as_cursor, as_bone, as_drawn;
    int as_bind_row; /* BIND's row (+0x38): X MIN, X MAX, Y MIN, Y MAX, Z MIN, Z MAX */
    int as_box;      /* BBOX's index among the bone's boxes (+0x2C) */
    int as_weapon, as_tiptoe, as_attack; /* the lists' chosen line (+0x3C, +0x40, +0x44) */
    int as_center, as_symmetry; /* CENTER's and SYMMETRY's chosen line (+0x48, +0x4C) */
    float as_scale;             /* SCALE's factor (+0x50) */
    /* ATTACK's four line objects (+0x770): their matrix and ends are only set while the
     * entry has a bone, so a deleted entry's line stays where it was */
    struct { ScePspFMatrix4 m; float v[6]; bool set; } as_line[OKE_DATA_ATTACKS];
    /* MOTION (0x420 object): its mode (+0x14) and the one its last frame drew, the pose's
     * and script's table (first number and row, +0x1C-0x28), the menu's item (+0x2C), the
     * list's place (+0x30), the bone (+0x38), MIX's share and start (+0x3C, +0x1E0), B
     * FLAG's place and the bone before it (+0x44, +0x48) */
    struct {
        int mode, drawn, table; /* table: 0 the poses' numbers, 1 the scripts' (L and R held) */
        int pose_top, pose_row, script_top, script_row;
        int item, cmd, bone, mix, flag, saved_bone;
        int wait; /* S PLAY: frames since the last one that moved (+0x34) */
        OkeDataPose mix_from;
    } mo;
    /* COkeEdit's part of it: the chosen pose and script (+0xD6104, +0xD6108), MARK's size
     * (+0xD6160), the work pose (+0xD6170), the command list (+0xD63B0) */
    int pose_at, script_at;
    float mark[3];
    OkeDataPose work;
    int16_t list[OKE_DATA_COMMANDS][4];
    int n_list;
    /* The OKE as the CBattleOke it is (FUN_0884c818): its motion plays S PLAY's copy of the
     * command list as script 0 of `play`, which has the rest from g.sc. x, y are the place
     * on the ground (the game's x and z); a heading of 180 faces +z. The matrix it is
     * drawn with (+0x30) follows the place only when the physics have run. */
    OkeMotion om;
    OkeScripts play;
    OkeScriptCmd play_cmds[OKE_DATA_COMMANDS];
    int n_play;
    /* CBattleOkeAction (+0x1AE0): its own copy of the scripts (FUN_08859508), taken at
     * LOAD and by S ENTER, never emptied, and where the two running ones stand while
     * MOTION_TEST is closed. `action` is CBattleOke +0xB734: they run. */
    struct {
        OkeScripts s;
        OkeScriptCmd cmds[OKE_SCRIPTS * OKE_DATA_COMMANDS];
        int script, pc, wscript, wpc, type[2];
        float wait, wwait;
        bool wdone;
    } act;
    bool action;
    int mt_row, mt_no[5]; /* MOTION_TEST's row and script numbers */
    bool mt_play, mt_new;
    float x, y, heading;
    struct { float x, h, y, heading; } at;
    bool physics;  /* CBattleOke +0xB73C */
    float factor;  /* +0xD6120: 1 or 0, times the frame's time */
    float frame_dt, moved_dt; /* the frame's time, and x the factor as the OKE took it */
    int interval;  /* the render's vertical blanks a frame */
    int sp_speed, sp_loop, sp_mode; /* +0xD610C, +0xD6110, +0xD6114 */
    /* Its trails: the TIPTOE places' last 20 (CBattleOke +0xB740, FUN_08849924) and the
     * ATTACK segments' ends now and a frame ago (+0xA5C0, FUN_0883a5ac) */
    struct { float v[3]; uint32_t color; } foot[OKE_DATA_EARTHS * 20];
    int foot_at;
    struct { float now[2][3], was[2][3]; bool armed; } swing[OKE_DATA_ATTACKS];
    /* The pose drawn: the motion's (pose 0 as loaded), and COkeMotion's ext pose over it
     * once a tool has set it (until the next LOAD) with the bones it leaves alone */
    OkeSkel ext_skel;
    uint32_t ext_skip;
    bool ext_on;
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
    OkeScripts *sc_own; /* the skeleton made from the edited OKE data (ASSEMBLY) */
    uint32_t broken;    /* the bones drawn broken (COkeObject's bone status), bit a bone */
    Gmo *axis[3]; /* red, green, blue */
    Gmo *box_shape;   /* common/simple.gmo's model 3 (FUN_08b223ac(.., 3)): a wire cube */
    Gmo *point_shape; /* its model 4 */
    Gmo *mark_shape;  /* MARK's model (+0xD60A0) */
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
    oke_scripts_free(g.sc_own);
    g.sc_own = NULL;
    g.broken = 0;
    g.body = -1;
    g.om.s = NULL;
}

/* S PLAY's script set again from g.sc, which an edit has made anew */
static void play_sync(void)
{
    if (!g.sc) {
        g.om.s = NULL;
        return;
    }
    g.play = *g.sc;
    g.play.cmds = g.play_cmds;
    memset(g.play.first, 0, sizeof g.play.first);
    memset(g.play.count, 0, sizeof g.play.count);
    g.play.count[0] = g.n_play;
    g.om.s = &g.play;
}

/* FUN_08859508: script i of the OKE data copied for CBattleOkeAction, at its start; one
 * without commands leaves what was there. */
static void act_copy(int i)
{
    const OkeDataScript *d = &g.data->script[i];
    if (d->n <= 0)
        return;
    OkeScriptCmd *c = &g.act.cmds[i * OKE_DATA_COMMANDS];
    for (int j = 0; j < d->n && j < OKE_DATA_COMMANDS; j++)
        c[j] = (OkeScriptCmd){d->cmd[j][0], d->cmd[j][1], (uint16_t)d->cmd[j][2], (uint16_t)d->cmd[j][3]};
    g.act.s.count[i] = d->n;
    if (i == g.act.script) {
        g.act.pc = 0;
        g.act.wait = 0.0f;
    }
    if (i == g.act.wscript) {
        g.act.wpc = 0;
        g.act.wwait = 0.0f;
    }
}

/* A pose as a skeleton (FUN_0885abf4): its place, and its first n_bones bones' angles;
 * the other bones aren't turned. */
static void pose_skel(const OkeDataPose *p, OkeSkel *k)
{
    memset(k, 0, sizeof *k);
    memcpy(k->root, p->translate, sizeof k->root);
    for (int b = 0; b < OKE_BONES; b++) {
        k->q[b][3] = 1.0f;
        if (b < p->n_bones && b < OKE_DATA_POSE_BONES)
            oke_skel_angles(p->rotate[b], k->q[b]);
    }
}

/* COkeMotion's "ext pose" (+0x230) at weight 1 (FUN_08a6c04c, FUN_08a6c090): the pose
 * laid over the script's. NULL for a pose without any turn. */
static const OkeDataPose k_rest;
static void ext_pose(const OkeDataPose *p)
{
    pose_skel(p ? p : &k_rest, &g.ext_skel);
    g.ext_skip = 0;
    for (int b = 0; p && b < p->n_bones && b < OKE_DATA_POSE_BONES; b++)
        if (p->flag[b])
            g.ext_skip |= 1u << b;
    g.ext_on = true;
}

/* The skeleton drawn (FUN_08a6b8ac): the ext pose where it is on, but its flagged bones
 * keep the motion's pose: the OKE's pose 0, or where S PLAY left it. */
static void drawn_skel(OkeSkel *k)
{
    if (g.om.s)
        *k = g.om.cur;
    else
        pose_skel(&k_rest, k);
    if (!g.ext_on)
        return;
    memcpy(k->root, g.ext_skel.root, sizeof k->root);
    for (int b = 0; b < OKE_BONES; b++)
        if (!(g.ext_skip >> b & 1))
            memcpy(k->q[b], g.ext_skel.q[b], sizeof k->q[b]);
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
    /* COkeMotion::Start (FUN_08a6bddc): pose 0, the ext pose's weights 0 */
    g.n_play = 0;
    play_sync();
    float h = g.om.h;
    if (g.om.s)
        oke_motion_list_reset(&g.om, &g.play);
    g.om.h = h;
    g.ext_on = false;
    for (int i = 0; i < OKE_SCRIPTS; i++)
        act_copy(i);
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
    gmo_free(g.box_shape);
    g.box_shape = NULL;
    gmo_free(g.point_shape);
    g.point_shape = NULL;
    gmo_free(g.mark_shape);
    g.mark_shape = NULL;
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
    g.heading = g.at.heading = 180.0f;
    g.factor = 1.0f;
    g.interval = 1;
    g.sp_speed = 1;
    g.act.wscript = -1; /* FUN_08859200 */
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
    g.box_shape = gmo_load_model(str(OE_SIMPLE_FILE), 3);
    g.point_shape = gmo_load_model(str(OE_SIMPLE_FILE), 4);
    g.mark_shape = gmo_load(str(OE_MARK_FILE));
    if (g.mark_shape)
        gmo_set_tint(g.mark_shape, 0x80FFFFFFu);
    g.mark[0] = g.mark[1] = g.mark[2] = 1.0f;
    if (!g.box_shape || !g.point_shape)
        SDL_Log("[debug] OKE EDIT: ASSEMBLY's marker shapes are missing");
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

/* ---- ASSEMBLY (GLOBAL case 0): the first part, docs/DESIGN.md step 4a ----
 *
 * The game's ASSEMBLY (a 0x1850 object, ctor FUN_08ba55c8) edits the OKE drawn: the
 * COkeObject's bones (FUN_0883e63c) and the CBattleOke's lists (the boxes, turret and
 * body bone). It starts on the bone the axis marks (COkeEdit's +0x84) and copies the
 * OKE data's !BODY into its own (+0x930). Each frame (FUN_08bad150), unless the camera
 * mode is on (then it does nothing): the top line "BONE %2d" (its bone) at (0x50, 0),
 * "BONE N %2d" (the bone count) at (0xA0, 0), "PRIM N %3d" at (0x100, 0) (FUN_08a6adfc
 * -> FUN_08b0a394 sums FUN_08b0961c over the bones, which returns 0: always 0),
 * "TURRET%2d" (+0x96FC) at (0x158, 0) and "BODY %2d" (+0x9700) at (0x1A8, 0). With
 * bones and R held, a fresh up adds 1 to the bone (wrapping to 0 at the count), else a
 * fresh down takes 1 (wrapping to the last); then a fresh right or left switches that
 * bone's broken look (FUN_08a6a6ec / FUN_08a6a7ac: the bone draws the odd, broken
 * part of its pair). Its bone goes to the axis (+0x18 -> +0x84), then FUN_08baa3f8
 * runs the mode:
 *   0  -> 1.
 *   1  the menu (FUN_08ba9c40): the 16 names (0x08c83e24) at (0x10, 0x20 + 10 i), "*"
 *      at (0, ...) on the cursor's. Without R held, down / up (the pad's repeat) move
 *      it, wrapping. A fresh circle runs the item (assembly_item); else a fresh select
 *      or cross ends ASSEMBLY, copying the bones (part, parent, offset, the motion's
 *      turn limits) and the lists into its !BODY and that into the OKE data
 *      (FUN_0885b670), so WRITE then saves them. There is no way out without that.
 *   2  PART: "PART %d" (the bone's part, FUN_08a6ac10) at (0, 0x20); a fresh right
 *      without R adds 1 while below the model's pairs - 1 (FUN_08a6ab78), else a fresh
 *      left without R takes 1 while above 0; the new part is drawn whole
 *      (FUN_08a6ac8c). A fresh circle -> 1.
 *   3  LINK (FUN_08ba98ec): "PARENT %d" at (0, 0x20); a fresh right without R adds 1
 *      to the bone's parent while below the count - 1, else a fresh left without R
 *      takes 1 while above -1 (no parent). The marker (+0x60, three lines: red x,
 *      blue y, green z, at 0x08c8d340) sits on the parent bone (clamped to 0 .. the
 *      count - 1), scaled by 5. A fresh circle takes the marker away -> 1.
 *   4  POS (FUN_08ba91ac): the bone's offset from its parent in cm (x 100, rounded
 *      half away from 0) at (0, 0x20 / 0x28 / 0x30). The pad's repeat, without R:
 *      up / down with cross held move z, else up / down move y and right / left x,
 *      by 0.01 (0.1 with L held). A fresh circle -> 1.
 *   0x11 DEL's question: Yes frees the boxes of the last bone (FUN_0884982c /
 *      FUN_088497e8 / FUN_088497c4) and removes it (FUN_08a6a698 -> FUN_08b0a104:
 *      its children take its parent; the bone moves to the new last if it was on it).
 *      Then -> 1.
 *   5  BIND (step 4b): see assembly_bind; 0x13 its question.
 *   6  BBOX (step 4c): see assembly_bbox; 0xD its editor.
 *   7 / 8 / 9  TIPTOE, WEAPON, ATTACK (step 4d); 0xE / 0xF / 0x10 their editors.
 *   0xA CENTER, 0xB / 0xC SYMMETRY, 0x12 SCALE (step 4e). In ASSEMBLY the editor's own update
 * (FUN_089ef198) draws the axis's bone red (FUN_08a6a914), the others white.
 *
 * The port keeps the edits in the OKE data at once, not at the end: the game's model
 * holds the same bones as the data from LOAD on (FUN_0885b794 builds it from the
 * data), ASSEMBLY can't be left without copying them back, and nothing reads the data
 * while it runs. Only a weapon's mount bone differs: the model draws the weapon's part
 * there, and the game's copy-back puts that part in the data, so ASSEMBLY's start
 * copies the model's parts into the data. After each change the OKE drawn takes the
 * data's bones (okemodel_set_bones) and its skeleton is made again from the data's
 * text (oke_scripts_from_text). */

static int as_count(void) { return g.data ? g.data->b.n_parts : 0; }
static bool as_bone_ok(int b) { return b >= 0 && b < as_count(); }

/* The OKE drawn follows the OKE data's bones */
static void as_sync(void)
{
    if (!g.model || !g.data)
        return;
    int n = as_count(), parent[OKE_DATA_PARTS], part[OKE_DATA_PARTS];
    float pivot[OKE_DATA_PARTS][3];
    for (int i = 0; i < n; i++) {
        parent[i] = g.data->b.parts[i].parent;
        part[i] = g.data->b.parts[i].part;
        memcpy(pivot[i], g.data->b.parts[i].v, sizeof pivot[i]);
    }
    okemodel_set_bones(g.model, n, parent, part, (const float (*)[3])pivot);
    size_t len = 0;
    char *text = oke_data_write(g.data, &len);
    OkeScripts *sc = text ? oke_scripts_from_text(g.body, text) : NULL;
    SDL_free(text);
    if (sc) {
        oke_scripts_free(g.sc_own);
        g.sc_own = sc;
        g.sc = sc;
        play_sync();
    }
}

static void assembly_open(void)
{
    g.mode = M_ASSEMBLY;
    ext_pose(NULL); /* its ctor (FUN_08ba55c8): the OKE without any turn, at the origin */
    g.as_mode = AS_START;
    g.as_cursor = 0;
    g.as_bind_row = 0;
    g.as_box = 0;
    g.as_weapon = g.as_tiptoe = g.as_attack = 0;
    g.as_center = g.as_symmetry = 0;
    g.as_scale = 1.0f;
    memset(g.as_line, 0, sizeof g.as_line);
    g.as_bone = g.bone;
    g.as_drawn = -1;
    if (g.model)
        for (int i = 0; i < as_count() && i < okemodel_bone_count(g.model); i++) {
            int part = okemodel_bone_part(g.model, i);
            if (part >= 0)
                g.data->b.parts[i].part = part;
        }
}

static void set_broken(int bone, bool on)
{
    if (bone < 0 || bone >= 32)
        return;
    g.broken = on ? g.broken | 1u << bone : g.broken & ~(1u << bone);
}

/* FUN_08bad150's bone picking, with R held */
static void assembly_pick(const DebugPad *pad)
{
    int n = as_count();
    if (n == 0 || !(pad->held & PSP_CTRL_RTRIGGER))
        return;
    if (pad->pressed & PSP_CTRL_UP) {
        if (++g.as_bone == n)
            g.as_bone = 0;
    } else if ((pad->pressed & PSP_CTRL_DOWN) && --g.as_bone < 0) {
        g.as_bone = n - 1;
    }
    if ((pad->pressed & (PSP_CTRL_RIGHT | PSP_CTRL_LEFT)) && as_bone_ok(g.as_bone))
        set_broken(g.as_bone, !((g.broken >> g.as_bone) & 1));
}

/* FUN_0884971c: the box into the first free slot (-1 when there is none) */
static int box_add(int bone)
{
    for (int i = 0; i < OKE_DATA_BOXES; i++)
        if (g.data->b.box[i].a == -1) {
            /* FUN_08a6c314's box: no part (b 0), at 0, sizes 2 */
            g.data->b.box[i].a = bone;
            g.data->b.box[i].b = 0;
            for (int k = 0; k < 6; k++)
                g.data->b.box[i].v[k] = k < 3 ? 0.0f : 2.0f;
            return i;
        }
    return -1;
}

/* FUN_0884982c: the boxes on a bone */
static int box_count(int bone)
{
    int n = 0;
    for (int i = 0; i < OKE_DATA_BOXES; i++)
        n += g.data->b.box[i].a == bone;
    return n;
}

/* FUN_088497e8: the k-th box on a bone, else the last one on it (-1 none) */
static int box_nth(int bone, int k)
{
    int last = -1, seen = 0;
    for (int i = 0; i < OKE_DATA_BOXES; i++)
        if (g.data->b.box[i].a == bone) {
            if (seen == k)
                return i;
            seen++;
            last = i;
        }
    return last;
}

/* DEL's Yes */
static void assembly_delete(void)
{
    int n = as_count(), last = n - 1;
    int boxes = box_count(last);
    for (int k = 0; k < boxes; k++) {
        int i = box_nth(last, k);
        if (i >= 0)
            g.data->b.box[i].a = -1; /* FUN_088497c4 */
    }
    /* FUN_08b0a104 on the last bone: its children take its parent, then every parent
     * at or past it comes down by one */
    int up = g.data->b.parts[last].parent;
    for (int i = 0; i < last; i++)
        if (g.data->b.parts[i].parent == last)
            g.data->b.parts[i].parent = up;
    for (int i = 0; i < last; i++)
        if (g.data->b.parts[i].parent >= last)
            g.data->b.parts[i].parent--;
    g.data->b.n_parts = last;
    set_broken(last, false);
    if (g.as_bone == last)
        g.as_bone = last - 1;
    as_sync();
    SDL_Log("[debug] OKE EDIT: ASSEMBLY DEL removed bone %d (%d boxes)", last, boxes);
}

/* The menu's circle (FUN_08ba9c40's switch) */
static void assembly_item(void)
{
    int n = as_count();
    switch (g.as_cursor) {
    case AS_ADD: {
        /* FUN_08a6a564(model, part 0, parent -1, no offset): the port gives the new
         * bone offset 0 (the game leaves the bone's offset as it finds it: not read).
         * The port's model holds at most OKE_MAX_BONES bones. */
        if (n >= OKE_MAX_BONES || n >= OKE_DATA_PARTS) {
            SDL_Log("[debug] OKE EDIT: ASSEMBLY ADD: the port holds at most %d bones", OKE_MAX_BONES);
            break;
        }
        g.data->b.parts[n].parent = -1;
        g.data->b.parts[n].part = 0;
        for (int k = 0; k < 3; k++)
            g.data->b.parts[n].v[k] = 0.0f;
        g.data->b.n_parts = n + 1;
        set_broken(n, false);
        g.as_bone = n;
        int box = box_add(n);
        as_sync();
        SDL_Log("[debug] OKE EDIT: ASSEMBLY ADD bone %d (box %d)", n, box);
        g.as_mode = AS_PART;
        break;
    }
    case AS_PART_ITEM:
        if (n > 0)
            g.as_mode = AS_PART;
        break;
    case AS_LINK_ITEM:
        g.as_mode = AS_LINK; /* the marker goes on the draw list */
        break;
    case AS_POS_ITEM:
        if (n > 0)
            g.as_mode = AS_POS;
        break;
    case AS_BIND_ITEM:
        if (n > 0)
            g.as_mode = AS_BIND; /* the three arcs go on the draw list */
        break;
    case AS_BBOX_ITEM:
        if (n > 0)
            g.as_mode = AS_BBOX;
        break;
    case AS_WEAPON_ITEM: /* this and the next five also open without bones */
        g.as_mode = AS_WEAPON;
        break;
    case AS_ATTACK_ITEM:
        g.as_mode = AS_ATTACK;
        break;
    case AS_TIPTOE_ITEM:
        g.as_mode = AS_TIPTOE;
        break;
    case AS_CENTER_ITEM:
        g.as_mode = AS_CENTER;
        break;
    case AS_SYMMETRY_ITEM:
        g.as_mode = AS_SYMMETRY;
        break;
    case AS_SCALE_ITEM:
        g.as_mode = AS_SCALE;
        break;
    case AS_TURRET:
        g.data->b.turret = g.as_bone; /* FUN_08849544 */
        as_sync();
        break;
    case AS_BODY:
        g.data->b.body_bone = g.as_bone; /* FUN_08849564 */
        as_sync();
        break;
    case AS_BROKEN:
        /* each bone broken or whole at random (FUN_08b0474c & 1; the port's own
         * random numbers) */
        for (int i = 0; i < n; i++)
            set_broken(i, SDL_rand_bits() & 1);
        break;
    case AS_DEL:
        if (n > 1) {
            ask(str(OE_STR_DEL_ASK), 1); /* options 0x110: starts on No */
            g.as_mode = AS_DEL_ASK;
        }
        break;
    default:
        break;
    }
}

/* FUN_08ba9c40 */
static void assembly_menu(const DebugPad *pad)
{
    bool r = pad->held & PSP_CTRL_RTRIGGER;
    int was = g.as_cursor;
    if ((pad->repeat & PSP_CTRL_DOWN) && !r) {
        if (++g.as_cursor == AS_ITEMS)
            g.as_cursor = 0;
    } else if ((pad->repeat & PSP_CTRL_UP) && !r) {
        if (--g.as_cursor < 0)
            g.as_cursor = AS_ITEMS - 1;
    }
    if (g.as_cursor != was)
        return; /* the game returns after moving */
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        assembly_item();
    } else if (pad->pressed & (PSP_CTRL_SELECT | PSP_CTRL_CROSS)) {
        g.mode = M_MENU; /* the copy-back: the port's data already holds the edits */
        SDL_Log("[debug] OKE EDIT: ASSEMBLY ended: %d bones, turret %d, body %d", as_count(), g.data->b.turret,
                g.data->b.body_bone);
    }
}

static void assembly_part(const DebugPad *pad)
{
    bool r = pad->held & PSP_CTRL_RTRIGGER;
    int *part = as_bone_ok(g.as_bone) ? &g.data->b.parts[g.as_bone].part : NULL;
    /* FUN_08a6ab78: the model's parts / 2. The port numbers a body's parts by the
     * ones without "_b" (okemodel.c); on every body but 34 (abi) that is the same
     * count (abi: 48 parts, 25 without "_b", 23 of them with a twin). */
    int pairs = okemodel_model_parts(g.model) / 2;
    if (part && (pad->pressed & PSP_CTRL_RIGHT) && !r) {
        if (*part < pairs - 1) {
            ++*part;
            set_broken(g.as_bone, false);
            as_sync();
        }
    } else if (part && (pad->pressed & PSP_CTRL_LEFT) && !r && *part > 0) {
        --*part;
        set_broken(g.as_bone, false);
        as_sync();
    }
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.as_mode = AS_MENU;
}

static void assembly_link(const DebugPad *pad)
{
    bool r = pad->held & PSP_CTRL_RTRIGGER;
    int *parent = as_bone_ok(g.as_bone) ? &g.data->b.parts[g.as_bone].parent : NULL;
    if (parent && (pad->pressed & PSP_CTRL_RIGHT) && !r) {
        if (*parent < as_count() - 1) {
            ++*parent;
            as_sync();
        }
    } else if (parent && (pad->pressed & PSP_CTRL_LEFT) && !r && *parent > -1) {
        --*parent;
        as_sync();
    }
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.as_mode = AS_MENU; /* the marker leaves the draw list */
}

static void assembly_pos(const DebugPad *pad)
{
    if (!as_bone_ok(g.as_bone)) {
        if (pad->pressed & PSP_CTRL_CIRCLE)
            g.as_mode = AS_MENU;
        return;
    }
    float *v = g.data->b.parts[g.as_bone].v; /* x, y, z */
    float step = (pad->held & PSP_CTRL_LTRIGGER) ? 0.1f : 0.01f;
    bool free_r = !(pad->held & PSP_CTRL_RTRIGGER), cross = pad->held & PSP_CTRL_CROSS;
    unsigned rep = pad->repeat;
    bool moved = true;
    if ((rep & PSP_CTRL_UP) && cross && free_r)
        v[2] += step;
    else if ((rep & PSP_CTRL_DOWN) && cross && free_r)
        v[2] -= step;
    else if ((rep & PSP_CTRL_UP) && free_r)
        v[1] += step;
    else if ((rep & PSP_CTRL_DOWN) && free_r)
        v[1] -= step;
    else if ((rep & PSP_CTRL_RIGHT) && free_r)
        v[0] += step;
    else if ((rep & PSP_CTRL_LEFT) && free_r)
        v[0] -= step;
    else
        moved = false;
    if (moved)
        as_sync(); /* the game writes the offset back every frame (FUN_08a6ae90) */
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.as_mode = AS_MENU;
}

/* BIND (mode 5, FUN_08ba784c): the bone's turn limits (the motion's, FUN_08a6c1bc;
 * the PARTS2 line's last six numbers), as rows X MIN, X MAX, Y MIN, Y MAX, Z MIN,
 * Z MAX. Without R: a fresh down / up moves the row (+0x38, 0..5, no wrap); the pad's
 * repeat on right / left adds / takes a degree (0.017453292), within -pi..pi, a MIN
 * kept at or below its MAX and a MAX at or above its MIN; else a fresh triangle sets
 * it to 0 and a fresh square to -pi (MIN) or pi (MAX). Then a fresh circle ends BIND
 * (the arcs leave the draw list) -> 1; else a fresh cross asks, with more than one
 * bone, whether to set every bone's limits to 45 degrees (mode 0x13); else the
 * limits are kept (FUN_08a6c158) and the arcs follow them. So a change made in the
 * frame of a circle or cross is dropped, as in the game. */
static void assembly_bind(const DebugPad *pad)
{
    if (!as_bone_ok(g.as_bone)) {
        if (pad->pressed & PSP_CTRL_CIRCLE)
            g.as_mode = AS_MENU;
        return;
    }
    float *lim = &g.data->b.parts[g.as_bone].v[3]; /* min x y z, max x y z */
    float val[6] = {lim[0], lim[3], lim[1], lim[4], lim[2], lim[5]};
    bool free_r = !(pad->held & PSP_CTRL_RTRIGGER);
    int r = g.as_bind_row;
    if ((pad->pressed & PSP_CTRL_DOWN) && free_r) {
        if (g.as_bind_row < 5)
            g.as_bind_row++;
    } else if ((pad->pressed & PSP_CTRL_UP) && free_r && g.as_bind_row > 0) {
        g.as_bind_row--;
    }
    r = g.as_bind_row;
    const float pi = 3.1415927f;
    if ((pad->repeat & PSP_CTRL_RIGHT) && free_r) {
        val[r] += 0.017453292f;
        if (val[r] > pi)
            val[r] = pi;
        if (!(r & 1) && val[r] > val[r + 1])
            val[r] = val[r + 1];
    } else if ((pad->repeat & PSP_CTRL_LEFT) && free_r) {
        val[r] -= 0.017453292f;
        if (val[r] < -pi)
            val[r] = -pi;
        if ((r & 1) && val[r] < val[r - 1])
            val[r] = val[r - 1];
    } else if (pad->pressed & PSP_CTRL_TRIANGLE) {
        val[r] = 0.0f;
    } else if (pad->pressed & PSP_CTRL_SQUARE) {
        val[r] = (r & 1) ? pi : -pi;
    }
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        ext_pose(NULL);
        g.as_mode = AS_MENU;
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        if (as_count() > 1) {
            ask(str(OE_STR_BIND_ASK), 1); /* options 0x110: starts on No */
            g.as_mode = AS_BIND_ASK;
        }
    } else {
        float was[6];
        memcpy(was, lim, sizeof was);
        lim[0] = val[0];
        lim[3] = val[1];
        lim[1] = val[2];
        lim[4] = val[3];
        lim[2] = val[4];
        lim[5] = val[5];
        if (memcmp(was, lim, sizeof was))
            as_sync();
        /* the bone turned to the chosen limit, unless that is half a turn */
        static OkeDataPose turned;
        memset(&turned, 0, sizeof turned);
        turned.n_bones = OKE_DATA_POSE_BONES;
        if (fabsf(val[r]) < pi)
            turned.rotate[g.as_bone][r / 2] = val[r];
        ext_pose(&turned);
    }
}

/* Mode 0x13, BIND's question: Yes sets every bone's limits to -pi/4 .. pi/4; then
 * back to BIND either way */
static void assembly_bind_ask(const DebugPad *pad)
{
    int res = ask_step(pad);
    if (!res)
        return;
    if (res == 1) {
        for (int i = 0; i < as_count(); i++)
            for (int k = 0; k < 6; k++)
                g.data->b.parts[i].v[3 + k] = k < 3 ? -0.7853982f : 0.7853982f;
        as_sync();
        SDL_Log("[debug] OKE EDIT: ASSEMBLY BIND: every bone's limits set to 45 degrees");
    }
    g.as_mode = AS_BIND;
}

/* BBOX (mode 6, in FUN_08baa3f8): the hit boxes on the bone, one at a time. The index
 * is kept inside the bone's count; fresh right / left (without R) step it, no wrap.
 * Then the first of these pressed: circle edits the box (mode 0xD, its two markers go
 * on the draw list), triangle adds a box (FUN_08a6c314's: at 0, sizes 2, hard 0) and
 * steps the index, square deletes this one unless it is the bone's only box, cross
 * ends it -> 1.
 * A bone without any box (none on the disc; only a data file changed by hand, or 0x20
 * boxes used up before ADD): the game then reads and writes before its box list; the
 * port's circle and square do nothing there. */
static void assembly_bbox(const DebugPad *pad)
{
    bool free_r = !(pad->held & PSP_CTRL_RTRIGGER);
    int n = box_count(g.as_bone);
    if (g.as_box > n - 1)
        g.as_box = n - 1;
    if (g.as_box < 0)
        g.as_box = 0;
    if ((pad->pressed & PSP_CTRL_RIGHT) && free_r) {
        if (g.as_box < n - 1)
            g.as_box++;
    } else if ((pad->pressed & PSP_CTRL_LEFT) && free_r && g.as_box > 0) {
        g.as_box--;
    }
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        if (n > 0)
            g.as_mode = AS_BBOX_EDIT;
    } else if (pad->pressed & PSP_CTRL_TRIANGLE) {
        if (box_add(g.as_bone) < 0)
            SDL_Log("[debug] OKE EDIT: ASSEMBLY BBOX: all %d boxes are used", OKE_DATA_BOXES);
        else
            as_sync();
        g.as_box++;
    } else if (pad->pressed & PSP_CTRL_SQUARE) {
        if (n > 1) {
            g.data->b.box[box_nth(g.as_bone, g.as_box)].a = -1; /* FUN_088497c4 */
            as_sync();
        }
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.as_mode = AS_MENU;
    }
}

/* The editors' moving of a point or size, by 0.05 with the pad's repeat, without R:
 * right / left x, up / down y, with cross held up takes from z and down adds to it
 * (the other way round from POS). */
static bool edit_xyz(const DebugPad *pad, float v[3])
{
    bool cross = pad->held & PSP_CTRL_CROSS;
    unsigned rep = (pad->held & PSP_CTRL_RTRIGGER) ? 0 : pad->repeat;
    if ((rep & PSP_CTRL_UP) && cross)
        v[2] -= 0.05f;
    else if ((rep & PSP_CTRL_DOWN) && cross)
        v[2] += 0.05f;
    else if (rep & PSP_CTRL_UP)
        v[1] += 0.05f;
    else if (rep & PSP_CTRL_DOWN)
        v[1] -= 0.05f;
    else if (rep & PSP_CTRL_RIGHT)
        v[0] += 0.05f;
    else if (rep & PSP_CTRL_LEFT)
        v[0] -= 0.05f;
    else
        return false;
    return true;
}

/* Sizes stay at 0 or more. */
static bool clamp_size(float v[3])
{
    bool changed = false;
    for (int k = 0; k < 3; k++)
        if (v[k] < 0.0f) {
            v[k] = 0.0f;
            changed = true;
        }
    return changed;
}

/* Mode 0xD (FUN_08ba8464): one box's place, or with L held its size (edit_xyz). A
 * fresh square steps "hard" 0, 1, 2. The box is written back every frame, then a fresh
 * circle ends the editor (its markers leave the draw list) -> 1, the menu, not BBOX. */
static void assembly_bbox_edit(const DebugPad *pad)
{
    int i = box_nth(g.as_bone, g.as_box);
    if (i >= 0) {
        float *v = g.data->b.box[i].v;
        bool changed = edit_xyz(pad, (pad->held & PSP_CTRL_LTRIGGER) ? v + 3 : v);
        if (pad->pressed & PSP_CTRL_SQUARE) {
            g.data->b.box[i].b = (g.data->b.box[i].b + 1) % 3;
            changed = true;
        }
        changed |= clamp_size(v + 3);
        if (changed)
            as_sync();
    }
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.as_mode = AS_MENU;
}

/* The lists' choice: a fresh right / left without R, 0 .. n - 1, no wrap */
static void list_pick(const DebugPad *pad, int *at, int n)
{
    if (pad->held & PSP_CTRL_RTRIGGER)
        return;
    if (pad->pressed & PSP_CTRL_RIGHT) {
        if (*at < n - 1)
            ++*at;
    } else if ((pad->pressed & PSP_CTRL_LEFT) && *at > 0) {
        --*at;
    }
}

/* FUN_089eecb4: the multiple of `step` nearest to v, the outer one when halfway */
static float snap(float v, float step)
{
    float base = (float)((double)v - fmod((double)v, (double)step));
    float next = base + (v < 0.0f ? -step : step);
    return fabsf(v - base) < fabsf(v - next) ? base : next;
}

/* CENTER (mode 10): the 24 CENTER lines. The pad's repeat on right / left picks one (no
 * wrap, not with R); circle puts the chosen bone in it and ends CENTER -> 1, else square
 * clears it (-1), else cross ends. */
static void assembly_center(const DebugPad *pad)
{
    DebugPad p = *pad;
    p.pressed = pad->repeat;
    list_pick(&p, &g.as_center, OKE_DATA_CENTERS);
    int *c = &g.data->b.center[g.as_center];
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        *c = g.as_bone;
        as_sync();
        g.as_mode = AS_MENU;
    } else if (pad->pressed & PSP_CTRL_SQUARE) {
        *c = -1;
        as_sync();
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.as_mode = AS_MENU;
    }
}

/* SYMMETRY (modes 0xB, 0xC): the 8 SYMMETRY lines, a left and a right bone each. Mode 0xB
 * picks the line as CENTER does; circle puts the chosen bone in as the left one -> 0xC,
 * where circle puts it in as the right one -> 1. Square clears both (in either mode);
 * cross ends 0xB -> 1 and goes back from 0xC to 0xB, the left bone kept. */
static void assembly_symmetry(const DebugPad *pad)
{
    bool right = g.as_mode == AS_SYMMETRY_R;
    if (!right) {
        DebugPad p = *pad;
        p.pressed = pad->repeat;
        list_pick(&p, &g.as_symmetry, OKE_DATA_SYMMETRY);
    }
    int *lr = g.data->b.symmetry[g.as_symmetry];
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        lr[right] = g.as_bone;
        as_sync();
        g.as_mode = right ? AS_MENU : AS_SYMMETRY_R;
    } else if (pad->pressed & PSP_CTRL_SQUARE) {
        lr[0] = lr[1] = -1;
        as_sync();
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.as_mode = right ? AS_SYMMETRY : AS_MENU;
    }
}

static void scale_snap(float *v, int n, float by)
{
    for (int i = 0; i < n; i++)
        v[i] = snap(v[i] * by, 0.01f);
}

/* SCALE (mode 0x12): the pad's repeat on right / left (without R) changes the factor by
 * 0.01, without limits; circle multiplies by it every bone's offset, every ATTACK,
 * EARTH, WEAPON2 and BBOX2 line's numbers (each kept to a whole 0.01, FUN_089eecb4) and
 * the 512 poses' places (as they come), and puts the factor back to 1, still in SCALE;
 * else cross ends -> 1. The factor is kept between visits (+0x50). The model's parts
 * aren't scaled: only where they sit. */
static void assembly_scale(const DebugPad *pad)
{
    if (!(pad->held & PSP_CTRL_RTRIGGER)) {
        if (pad->repeat & PSP_CTRL_RIGHT)
            g.as_scale += 0.01f;
        else if (pad->repeat & PSP_CTRL_LEFT)
            g.as_scale -= 0.01f;
    }
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        OkeDataBody *b = &g.data->b;
        float by = g.as_scale;
        for (int i = 0; i < as_count(); i++)
            scale_snap(b->parts[i].v, 3, by);
        for (int i = 0; i < OKE_DATA_ATTACKS; i++)
            scale_snap(b->attack[i].v, 6, by);
        for (int i = 0; i < OKE_DATA_EARTHS; i++)
            scale_snap(b->earth[i].v, 3, by);
        for (int i = 0; i < OKE_DATA_WEAPON2; i++)
            scale_snap(b->weapon2[i].v, 6, by);
        for (int i = 0; i < OKE_DATA_BOXES; i++)
            scale_snap(b->box[i].v, 6, by);
        for (int i = 0; i < OKE_DATA_POSES; i++)
            for (int k = 0; k < 3; k++)
                g.data->pose[i].translate[k] *= by;
        as_sync();
        SDL_Log("[debug] OKE EDIT: ASSEMBLY SCALE by %f", (double)by);
        g.as_scale = 1.0f;
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.as_mode = AS_MENU;
    }
}

/* TIPTOE (mode 7), the four EARTH lines: circle edits (mode 0xE, FUN_08ba6450), else
 * square clears the line's bone (-1, its place kept), else cross ends -> 1. */
static void assembly_tiptoe(const DebugPad *pad)
{
    list_pick(pad, &g.as_tiptoe, OKE_DATA_EARTHS);
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        g.as_mode = AS_TIPTOE_EDIT;
    } else if (pad->pressed & PSP_CTRL_SQUARE) {
        g.data->b.earth[g.as_tiptoe].id = -1;
        as_sync();
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.as_mode = AS_MENU;
    }
}

/* ATTACK (mode 9), the four ATTACK lines: as TIPTOE, its editor is mode 0x10
 * (FUN_08ba5b40). */
static void assembly_attack(const DebugPad *pad)
{
    list_pick(pad, &g.as_attack, OKE_DATA_ATTACKS);
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        g.as_mode = AS_ATTACK_EDIT;
    } else if (pad->pressed & PSP_CTRL_SQUARE) {
        g.data->b.attack[g.as_attack].id = -1;
        as_sync();
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.as_mode = AS_MENU;
    }
}

/* WEAPON (mode 8), the six WEAPON2 lines: circle edits (mode 0xF, FUN_08ba6a38), and
 * after it, in the same frame, triangle makes the chosen bone the line's second bone
 * ("move bone"), else square clears both bones, else cross ends -> 1. */
static void assembly_weapon(const DebugPad *pad)
{
    list_pick(pad, &g.as_weapon, OKE_DATA_WEAPON2);
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.as_mode = AS_WEAPON_EDIT;
    if (pad->pressed & PSP_CTRL_TRIANGLE) {
        g.data->b.weapon2[g.as_weapon].b = g.as_bone;
        as_sync();
    } else if (pad->pressed & PSP_CTRL_SQUARE) {
        g.data->b.weapon2[g.as_weapon].a = g.data->b.weapon2[g.as_weapon].b = -1;
        as_sync();
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.as_mode = AS_MENU;
    }
}

/* The three editors. Every frame each puts its line on the chosen bone (WEAPON: both of
 * its bones), so only opening one already moves the line there; then a fresh circle
 * ends it -> 1, the menu, not the list. L held edits the second three numbers: ATTACK's
 * end point, WEAPON's size (0 or more); TIPTOE has only the place, with or without L. */
static void assembly_list_edit(const DebugPad *pad)
{
    bool l = pad->held & PSP_CTRL_LTRIGGER, changed;
    if (g.as_mode == AS_TIPTOE_EDIT) {
        changed = edit_xyz(pad, g.data->b.earth[g.as_tiptoe].v);
        changed |= g.data->b.earth[g.as_tiptoe].id != g.as_bone;
        g.data->b.earth[g.as_tiptoe].id = g.as_bone;
    } else if (g.as_mode == AS_ATTACK_EDIT) {
        float *v = g.data->b.attack[g.as_attack].v;
        changed = edit_xyz(pad, l ? v + 3 : v);
        changed |= g.data->b.attack[g.as_attack].id != g.as_bone;
        g.data->b.attack[g.as_attack].id = g.as_bone;
    } else {
        float *v = g.data->b.weapon2[g.as_weapon].v;
        changed = edit_xyz(pad, l ? v + 3 : v);
        changed |= clamp_size(v + 3);
        changed |= g.data->b.weapon2[g.as_weapon].a != g.as_bone || g.data->b.weapon2[g.as_weapon].b != g.as_bone;
        g.data->b.weapon2[g.as_weapon].a = g.data->b.weapon2[g.as_weapon].b = g.as_bone;
    }
    if (changed)
        as_sync();
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.as_mode = AS_MENU;
}

static void assembly_step(const DebugPad *pad)
{
    if (g.cam)
        return;
    assembly_pick(pad);
    g.bone = g.as_bone; /* the axis follows (+0x18 -> +0x84) */
    g.as_drawn = g.as_mode;
    switch (g.as_mode) {
    case AS_START:
        g.as_mode = AS_MENU;
        break;
    case AS_MENU:
        assembly_menu(pad);
        break;
    case AS_PART:
        assembly_part(pad);
        break;
    case AS_LINK:
        assembly_link(pad);
        break;
    case AS_POS:
        assembly_pos(pad);
        break;
    case AS_BIND:
        assembly_bind(pad);
        break;
    case AS_BIND_ASK:
        assembly_bind_ask(pad);
        break;
    case AS_BBOX:
        assembly_bbox(pad);
        break;
    case AS_BBOX_EDIT:
        assembly_bbox_edit(pad);
        break;
    case AS_TIPTOE:
        assembly_tiptoe(pad);
        break;
    case AS_WEAPON:
        assembly_weapon(pad);
        break;
    case AS_ATTACK:
        assembly_attack(pad);
        break;
    case AS_TIPTOE_EDIT:
    case AS_WEAPON_EDIT:
    case AS_ATTACK_EDIT:
        assembly_list_edit(pad);
        break;
    case AS_CENTER:
        assembly_center(pad);
        break;
    case AS_SYMMETRY:
    case AS_SYMMETRY_R:
        assembly_symmetry(pad);
        break;
    case AS_SCALE:
        assembly_scale(pad);
        break;
    case AS_DEL_ASK: {
        int res = ask_step(pad);
        if (res) {
            if (res == 1)
                assembly_delete();
            g.as_mode = AS_MENU;
        }
        break;
    }
    default:
        g.as_mode = AS_MENU;
        break;
    }
}

/* FUN_08ba91ac's cm: x 100, rounded half away from 0 */
static int as_cm(float v)
{
    float f = v * 100.0f;
    return (int)(f >= 0.0f ? f + 0.5f : f - 0.5f);
}

static void assembly_draw(void (*print)(int x, int y, const char *s))
{
    if (g.cam)
        return;
    char line[96];
    snprintf(line, sizeof line, str(OE_STR_BONE), g.as_bone);
    print(0x50, 0, line);
    snprintf(line, sizeof line, str(OE_STR_BONE_N), as_count());
    print(0xA0, 0, line);
    snprintf(line, sizeof line, str(OE_STR_PRIM_N), 0);
    print(0x100, 0, line);
    snprintf(line, sizeof line, str(OE_STR_TURRET), g.data->b.turret);
    print(0x158, 0, line);
    snprintf(line, sizeof line, str(OE_STR_BODY), g.data->b.body_bone);
    print(0x1A8, 0, line);
    bool ok = as_bone_ok(g.as_bone);
    switch (g.as_drawn) {
    case AS_MENU:
        for (int i = 0; i < AS_ITEMS; i++) {
            if (i == g.as_cursor)
                print(0, 0x20 + 10 * i, str(OE_STR_STAR));
            print(0x10, 0x20 + 10 * i, ptr_str(OE_ASM_NAMES, i, 4));
        }
        break;
    case AS_PART:
        snprintf(line, sizeof line, str(OE_STR_PART), ok ? g.data->b.parts[g.as_bone].part : -1);
        print(0, 0x20, line);
        break;
    case AS_LINK:
        snprintf(line, sizeof line, str(OE_STR_PARENT), ok ? g.data->b.parts[g.as_bone].parent : -1);
        print(0, 0x20, line);
        break;
    case AS_BIND:
        for (int i = 0; i < 4; i++)
            print(0, 0x10 + 10 * i, str(OE_STR_BIND_KEYS + (uint32_t)(16 * i)));
        if (ok) {
            const float *lim = &g.data->b.parts[g.as_bone].v[3];
            const float val[6] = {lim[0], lim[3], lim[1], lim[4], lim[2], lim[5]};
            for (int i = 0; i < 6; i++) {
                int y = 0x38 + 10 * i;
                if (i == g.as_bind_row)
                    print(0, y, str(OE_STR_STAR));
                float d = val[i] * 57.295776f;
                snprintf(line, sizeof line, str(OE_STR_BIND_ROW), str(OE_BIND_NAMES + (uint32_t)(12 * i)),
                         (int)(d >= 0.0f ? d + 0.5f : d - 0.5f));
                print(0x10, y, line);
            }
        }
        break;
    case AS_BBOX:
        snprintf(line, sizeof line, str(OE_STR_BBOX_INDEX), g.as_box);
        print(0, 0x20, line);
        print(0, 0x30, str(OE_STR_CIRCLE_EDIT));
        print(0, 0x38, str(OE_STR_TRIANGLE_ADD));
        print(0, 0x40, str(OE_STR_SQUARE_DELETE));
        print(0, 0x48, str(OE_STR_CROSS_RETURN));
        break;
    case AS_CENTER:
        for (int i = 0; i < 3; i++) {
            const int *c = g.data->b.center + 8 * i;
            snprintf(line, sizeof line, str(k_center_row[i]), c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7]);
            print(0, 0x14 + 10 * i, line);
        }
        snprintf(line, sizeof line, str(OE_STR_CENTER), g.as_center + 1);
        print(0, 0x34, line);
        print(0, 0x44, str(OE_STR_CIRCLE_EDIT));
        print(0, 0x4C, str(OE_STR_SQUARE_DELETE));
        print(0, 0x54, str(OE_STR_CROSS_RETURN));
        break;
    case AS_SYMMETRY:
    case AS_SYMMETRY_R:
        for (int i = 0; i < 2; i++) {
            const int (*c)[2] = (const int (*)[2])g.data->b.symmetry + 4 * i;
            snprintf(line, sizeof line, str(k_symmetry_row[i]), c[0][0], c[0][1], c[1][0], c[1][1], c[2][0], c[2][1],
                     c[3][0], c[3][1]);
            print(0, 10 + 10 * i, line);
        }
        snprintf(line, sizeof line, str(OE_STR_SYMMETRY), g.as_symmetry + 1);
        print(0, 0x20, line);
        print(0, 0x30, str(g.as_drawn == AS_SYMMETRY ? OE_STR_SELECT_L : OE_STR_SELECT_R));
        print(0, 0x38, str(OE_STR_SQUARE_DELETE));
        print(0, 0x40, str(OE_STR_CROSS_RETURN));
        break;
    case AS_SCALE:
        snprintf(line, sizeof line, str(OE_STR_SCALE), (double)g.as_scale);
        print(0, 10, line);
        print(0, 0x14, str(OE_STR_UPDATE));
        print(0, 0x1E, str(OE_STR_SCALE_RETURN));
        break;
    case AS_TIPTOE:
    case AS_ATTACK: {
        bool tip = g.as_drawn == AS_TIPTOE;
        int id[4];
        for (int i = 0; i < 4; i++)
            id[i] = tip ? g.data->b.earth[i].id : g.data->b.attack[i].id;
        snprintf(line, sizeof line, str(tip ? OE_STR_TIPTOE_ALL : OE_STR_ATTACK_ALL), id[0], id[1], id[2], id[3]);
        print(0, 10, line);
        snprintf(line, sizeof line, str(tip ? OE_STR_TIPTOE : OE_STR_ATTACK), (tip ? g.as_tiptoe : g.as_attack) + 1);
        print(0, 0x20, line);
        print(0, 0x30, str(OE_STR_CIRCLE_EDIT));
        print(0, 0x38, str(OE_STR_SQUARE_DELETE));
        print(0, 0x40, str(OE_STR_CROSS_RETURN));
        break;
    }
    case AS_WEAPON:
        snprintf(line, sizeof line, str(OE_STR_WEAPON_ALL), g.data->b.weapon2[0].a, g.data->b.weapon2[0].b,
                 g.data->b.weapon2[1].a, g.data->b.weapon2[1].b, g.data->b.weapon2[2].a, g.data->b.weapon2[2].b,
                 g.data->b.weapon2[3].a, g.data->b.weapon2[3].b, g.data->b.weapon2[4].a, g.data->b.weapon2[4].b,
                 g.data->b.weapon2[5].a, g.data->b.weapon2[5].b);
        print(0, 10, line);
        snprintf(line, sizeof line, str(OE_STR_WEAPON), g.as_weapon + 1);
        print(0, 0x20, line);
        print(0, 0x30, str(OE_STR_CIRCLE_EDIT));
        print(0, 0x38, str(OE_STR_SQUARE_DELETE));
        print(0, 0x40, str(OE_STR_WEAPON_MOVE));
        print(0, 0x50, str(OE_STR_CROSS_RETURN));
        break;
    case AS_TIPTOE_EDIT:
    case AS_WEAPON_EDIT:
    case AS_ATTACK_EDIT: {
        static const uint32_t pos[3] = {OE_STR_POS_X, OE_STR_POS_Y, OE_STR_POS_Z};
        const float *v = g.as_drawn == AS_TIPTOE_EDIT   ? g.data->b.earth[g.as_tiptoe].v
                         : g.as_drawn == AS_WEAPON_EDIT ? g.data->b.weapon2[g.as_weapon].v
                                                        : g.data->b.attack[g.as_attack].v;
        for (int i = 0; i < (g.as_drawn == AS_TIPTOE_EDIT ? 3 : 6); i++) {
            uint32_t fmt = g.as_drawn == AS_ATTACK_EDIT ? k_attack_row[i] : i < 3 ? pos[i] : k_weapon_scl[i - 3];
            snprintf(line, sizeof line, str(fmt), as_cm(v[i]));
            print(0, 0x20 + 8 * i, line);
        }
        break;
    }
    case AS_BBOX_EDIT: {
        int b = box_nth(g.as_bone, g.as_box);
        if (b < 0)
            break;
        static const uint32_t row[6] = {OE_STR_POS_X, OE_STR_POS_Y, OE_STR_POS_Z,
                                        OE_STR_SCL_X, OE_STR_SCL_Y, OE_STR_SCL_Z};
        for (int i = 0; i < 6; i++) {
            snprintf(line, sizeof line, str(row[i]), as_cm(g.data->b.box[b].v[i]));
            print(0, 0x20 + 8 * i, line);
        }
        snprintf(line, sizeof line, str(OE_STR_HARD), g.data->b.box[b].b);
        print(0, 0x50, line);
        break;
    }
    case AS_POS:
        if (ok) {
            const float *v = g.data->b.parts[g.as_bone].v;
            snprintf(line, sizeof line, str(OE_STR_POS_X), as_cm(v[0]));
            print(0, 0x20, line);
            snprintf(line, sizeof line, str(OE_STR_POS_Y), as_cm(v[1]));
            print(0, 0x28, line);
            snprintf(line, sizeof line, str(OE_STR_POS_Z), as_cm(v[2]));
            print(0, 0x30, line);
        }
        break;
    default:
        break;
    }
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

static bool bone_matrix(const OkeSkel *k, int bone, ScePspFMatrix4 *m);

/* ---- MOTION ----
 *
 * The pose and script editor (0x420 object, opened by GLOBAL's case 1, update
 * FUN_08bb0c30). COkeEdit keeps what it works on: the work pose (+0xD6170), the chosen
 * pose and script (+0xD6104, +0xD6108) and the command list (+0xD63B0, 0x30 places). */

static int wrap_index(int i, int n) { return (i % n + n) % n; }

static void motion_open(void)
{
    g.mode = M_MOTION;
    memset(&g.mo, 0, sizeof g.mo);
    g.mo.pose_top = g.pose_at - g.pose_at % 8;
    g.mo.pose_row = g.pose_at;
    g.mo.script_top = g.script_at - g.script_at % 8;
    g.mo.script_row = g.script_at;
    g.mo.bone = g.bone;
    g.mo.drawn = -1;
    g.n_play = 0; /* the child's copy of the list (+0x4C) starts empty */
    g.om.pc = 0;
    g.om.wait = 0.0f;
    play_sync();
}

/* R held without L: up / down (the pad's repeat) pick the bone, a fresh left or right
 * switches its broken look. */
static void motion_bone(const DebugPad *pad)
{
    int n = as_count();
    if (n == 0 || !(pad->held & PSP_CTRL_RTRIGGER) || (pad->held & PSP_CTRL_LTRIGGER))
        return;
    if (pad->repeat & PSP_CTRL_UP) {
        if (++g.mo.bone == n)
            g.mo.bone = 0;
    } else if ((pad->repeat & PSP_CTRL_DOWN) && --g.mo.bone < 0) {
        g.mo.bone = n - 1;
    }
    if ((pad->pressed & (PSP_CTRL_RIGHT | PSP_CTRL_LEFT)) && as_bone_ok(g.mo.bone))
        set_broken(g.mo.bone, !((g.broken >> g.mo.bone) & 1));
}

/* The pose's and the script's number table: right / left one on, down / up eight. The
 * row isn't wrapped, only what is picked with it; the table's first number follows. */
static void motion_number(const DebugPad *pad, int *row, int *top, int *at, int n)
{
    if (pad->repeat & PSP_CTRL_RIGHT)
        ++*row;
    else if (pad->repeat & PSP_CTRL_LEFT)
        --*row;
    else if (pad->repeat & PSP_CTRL_DOWN)
        *row += 8;
    else if (pad->repeat & PSP_CTRL_UP)
        *row -= 8;
    if (*row < *top)
        *top -= 8;
    else if (*top + 0x20 <= *row)
        *top += 8;
    *at = wrap_index(*row, n);
}

/* FUN_08bb07a8: a new command {number, attribute 4, 0, 0} before the chosen place, or
 * at the end when the end is chosen; nothing when the list is full. */
static void motion_insert(int cmd)
{
    if (g.n_list >= OKE_DATA_COMMANDS)
        return;
    int at = g.mo.cmd < g.n_list ? g.mo.cmd : g.n_list;
    memmove(g.list[at + 1], g.list[at], (size_t)(g.n_list - at) * sizeof g.list[0]);
    g.list[at][0] = (int16_t)cmd;
    g.list[at][1] = 4;
    g.list[at][2] = g.list[at][3] = 0;
    g.n_list++;
}

/* Whether a script other than `but` has a command for this pose */
static bool pose_used(int pose, int but)
{
    for (int i = 0; i < OKE_DATA_SCRIPTS; i++)
        if (i != but)
            for (int c = 0; c < g.data->script[i].n && c < OKE_DATA_COMMANDS; c++)
                if (g.data->script[i].cmd[c][0] == pose)
                    return true;
    return false;
}

/* REVERSE: the work pose mirrored. Each CENTER bone's Y and Z angles change sign, and
 * each SYMMETRY pair swaps its angles with Y and Z's signs changed. */
static void motion_reverse(void)
{
    const OkeDataBody *b = &g.data->b;
    for (int i = 0; i < OKE_DATA_CENTERS; i++) {
        int c = b->center[i];
        if (c < 0 || c >= OKE_DATA_POSE_BONES)
            continue;
        g.work.rotate[c][1] = -g.work.rotate[c][1];
        g.work.rotate[c][2] = -g.work.rotate[c][2];
    }
    for (int i = 0; i < OKE_DATA_SYMMETRY; i++) {
        int l = b->symmetry[i][0], r = b->symmetry[i][1];
        if (l < 0 || r < 0 || l >= OKE_DATA_POSE_BONES || r >= OKE_DATA_POSE_BONES)
            continue;
        const float *a = g.work.rotate[l], *c = g.work.rotate[r];
        float was_l[3] = {a[0], -a[1], -a[2]}, was_r[3] = {c[0], -c[1], -c[2]};
        memcpy(g.work.rotate[l], was_r, sizeof was_r);
        memcpy(g.work.rotate[r], was_l, sizeof was_l);
    }
}

/* The menu's circle: 31 items */
static void motion_item(void)
{
    /* items 7-0x17's commands */
    static const int16_t cmds[17] = {0x209, 0x208, 0x200, 0x201, 0x202, 0x203, 0x204, 0x205, 0x20E,
                                     0x206, 0x20F, 0x20B, 0x20A, 0x20C, 0x20D, 0x207, 0x210};
    OkeDataScript *script = &g.data->script[g.script_at];
    switch (g.mo.item) {
    case MO_EDIT_ITEM:
        g.mo.mode = MO_EDIT;
        break;
    case MO_ENTER_ITEM:
        g.data->pose[g.pose_at] = g.work;
        as_sync(); /* the motion reads the poses */
        break;
    case MO_PLAY_ITEM:
        g.work = g.data->pose[g.pose_at];
        break;
    case MO_REVERSE_ITEM:
        motion_reverse();
        break;
    case MO_MIX_ITEM:
        g.mo.mix_from = g.work;
        g.mo.mode = MO_MIX;
        break;
    case MO_FLAG_ITEM:
        g.mo.mode = MO_FLAG;
        g.mo.saved_bone = g.mo.bone;
        break;
    case MO_P_DEL_ITEM: /* both questions start on No (options 0x110) */
        ask(str(pose_used(g.pose_at, -1) ? OE_STR_P_DEL_USED : OE_STR_P_DEL), 1);
        g.mo.mode = MO_P_DEL_ASK;
        break;
    case MO_ATTR_ITEM:
        if (g.n_list && g.mo.cmd != g.n_list)
            g.mo.mode = MO_ATTR;
        break;
    case MO_DELETE_ITEM:
        if (g.mo.cmd < g.n_list) {
            memmove(g.list[g.mo.cmd], g.list[g.mo.cmd + 1], (size_t)(g.n_list - g.mo.cmd - 1) * sizeof g.list[0]);
            g.n_list--;
            if (g.mo.cmd > g.n_list - 1)
                g.mo.cmd = g.n_list - 1;
            if (g.mo.cmd < 0)
                g.mo.cmd = 0;
        }
        break;
    case MO_S_PLAY_ITEM:
        g.mo.mode = MO_PLAY;
        g.interval = 2;
        g.physics = true;
        break;
    case MO_S_ENTER_ITEM: /* an empty list isn't kept */
        if (g.n_list) {
            memcpy(script->cmd, g.list, (size_t)g.n_list * sizeof g.list[0]);
            script->n = g.n_list;
            act_copy(g.script_at);
        }
        break;
    case MO_S_LOAD_ITEM:
        g.n_list = script->n;
        memcpy(g.list, script->cmd, (size_t)g.n_list * sizeof g.list[0]);
        break;
    case MO_S_DEL_ITEM:
        ask(str(OE_STR_S_DEL), 1);
        g.mo.mode = MO_S_DEL_ASK;
        break;
    case MO_MARK_ITEM:
        g.mo.mode = MO_MARK;
        break;
    default:
        motion_insert(cmds[g.mo.item - 7]);
        break;
    }
}

/* Mode 1. L held: the pose's table, where circle puts the pose in the command list; L and
 * R: the script's; neither: the menu (up / down), the list's place (left / right), and
 * with triangle or square held the chosen command's two numbers (0-998). A fresh select
 * or cross ends MOTION. */
static void motion_menu(const DebugPad *pad)
{
    bool l = pad->held & PSP_CTRL_LTRIGGER, r = pad->held & PSP_CTRL_RTRIGGER;
    if (l && !r)
        motion_number(pad, &g.mo.pose_row, &g.mo.pose_top, &g.pose_at, OKE_DATA_POSES);
    if (l && r)
        motion_number(pad, &g.mo.script_row, &g.mo.script_top, &g.script_at, OKE_DATA_SCRIPTS);
    if (!l && !r) {
        int was = g.mo.item;
        if (pad->repeat & PSP_CTRL_DOWN) {
            if (++g.mo.item == MO_ITEMS)
                g.mo.item = 0;
        } else if ((pad->repeat & PSP_CTRL_UP) && --g.mo.item < 0) {
            g.mo.item = MO_ITEMS - 1;
        }
        if (g.mo.item != was)
            g.not_ported = 0;
        bool tri = pad->held & PSP_CTRL_TRIANGLE, sq = pad->held & PSP_CTRL_SQUARE;
        if (!tri && !sq) {
            if (pad->repeat & PSP_CTRL_LEFT) {
                if (--g.mo.cmd < 0)
                    g.mo.cmd = g.n_list;
                if (g.mo.cmd == OKE_DATA_COMMANDS)
                    g.mo.cmd = g.n_list - 1;
            } else if (pad->repeat & PSP_CTRL_RIGHT) {
                if (++g.mo.cmd == OKE_DATA_COMMANDS || g.mo.cmd > g.n_list)
                    g.mo.cmd = 0;
            }
        } else if (g.mo.cmd < g.n_list) {
            int16_t *v = &g.list[g.mo.cmd][tri ? 2 : 3];
            if (pad->repeat & PSP_CTRL_RIGHT) {
                if (*v < 0x3E6)
                    ++*v;
            } else if ((pad->repeat & PSP_CTRL_LEFT) && *v != 0) {
                --*v;
            }
        }
        if (pad->pressed & PSP_CTRL_CIRCLE)
            motion_item();
    } else if (l && !r && (pad->pressed & PSP_CTRL_CIRCLE)) {
        motion_insert(g.pose_at);
    }
    if (pad->pressed & (PSP_CTRL_SELECT | PSP_CTRL_CROSS)) {
        g.not_ported = 0;
        g.mode = M_MENU;
    }
}

/* EDIT (mode 4, FUN_08bafe38 / FUN_08baf1d0), without R: up / down turn the bone's X,
 * left / right its Y, with cross held its Z, by 1 degree; with square held they move the
 * pose's Z and X, with triangle (up / down) its Y, by 1 cm. L: 10 degrees, from the
 * nearest whole 10, or 10 cm. A fresh circle goes back to the menu. */
static void motion_edit(const DebugPad *pad)
{
    float *at = g.work.translate, *turn = g.work.rotate[g.mo.bone & (OKE_DATA_POSE_BONES - 1)];
    unsigned d = pad->held & PSP_CTRL_RTRIGGER ? 0 : pad->repeat;
    bool big = pad->held & PSP_CTRL_LTRIGGER;
    if (!(pad->held & (PSP_CTRL_TRIANGLE | PSP_CTRL_SQUARE))) {
        float *v = NULL, sign = 1.0f;
        if (d & (PSP_CTRL_UP | PSP_CTRL_DOWN)) {
            v = &turn[0];
            sign = d & PSP_CTRL_UP ? -1.0f : 1.0f;
        } else if ((d & (PSP_CTRL_RIGHT | PSP_CTRL_LEFT)) && (pad->held & PSP_CTRL_CROSS)) {
            v = &turn[2];
            sign = d & PSP_CTRL_RIGHT ? 1.0f : -1.0f;
        } else if (d & (PSP_CTRL_RIGHT | PSP_CTRL_LEFT)) {
            v = &turn[1];
            sign = d & PSP_CTRL_RIGHT ? -1.0f : 1.0f;
        }
        if (v && big)
            *v = snap(*v, 0.17453292f) + sign * 0.17453292f;
        else if (v)
            *v += sign * 0.017453292f;
    } else {
        bool tri = pad->held & PSP_CTRL_TRIANGLE, sq = pad->held & PSP_CTRL_SQUARE;
        float by = big ? 0.1f : 0.01f;
        if (sq && (d & (PSP_CTRL_UP | PSP_CTRL_DOWN)))
            at[2] += d & PSP_CTRL_UP ? -by : by;
        else if (tri && (d & (PSP_CTRL_UP | PSP_CTRL_DOWN)))
            at[1] += d & PSP_CTRL_UP ? by : -by;
        else if (sq && (d & (PSP_CTRL_RIGHT | PSP_CTRL_LEFT)))
            at[0] += d & PSP_CTRL_RIGHT ? by : -by;
    }
    for (int i = 0; i < 3; i++)
        turn[i] = wrap_angle(turn[i]);
    g.work.n_bones = as_count();
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.mo.mode = MO_MENU;
}

/* MIX (mode 5): the work pose between what it was and the chosen pose, 0-100 %. The
 * share is kept until MOTION ends. A fresh circle goes back, keeping the mix. */
static void motion_mix(const DebugPad *pad)
{
    if (!(pad->held & PSP_CTRL_RTRIGGER)) {
        if (pad->repeat & PSP_CTRL_RIGHT) {
            if (g.mo.mix < 100)
                g.mo.mix++;
        } else if ((pad->repeat & PSP_CTRL_LEFT) && g.mo.mix > 0) {
            g.mo.mix--;
        }
    }
    const OkeDataPose *from = &g.mo.mix_from, *to = &g.data->pose[g.pose_at];
    float f = (float)g.mo.mix / 100.0f, rest = 1.0f - f;
    for (int i = 0; i < 3; i++)
        g.work.translate[i] = from->translate[i] * rest + to->translate[i] * f;
    for (int b = 0; b < OKE_DATA_POSE_BONES; b++)
        for (int i = 0; i < 3; i++)
            g.work.rotate[b][i] = from->rotate[b][i] * rest + to->rotate[b][i] * f;
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.mo.mode = MO_MENU;
}

/* B FLAG (mode 6, FUN_08baee14): the d-pad picks one of the bones in the table (one or
 * eight on, staying inside), circle switches its flag, cross goes back to the menu with
 * the bone chosen before. */
static void motion_flag(const DebugPad *pad)
{
    int n = as_count(), was = g.mo.flag;
    if (n > OKE_DATA_POSE_BONES)
        n = OKE_DATA_POSE_BONES;
    if (pad->repeat & PSP_CTRL_LEFT)
        g.mo.flag--;
    if (pad->repeat & PSP_CTRL_RIGHT)
        g.mo.flag++;
    if (pad->repeat & PSP_CTRL_UP)
        g.mo.flag -= 8;
    if (pad->repeat & PSP_CTRL_DOWN)
        g.mo.flag += 8;
    if (g.mo.flag < 0 || g.mo.flag >= n)
        g.mo.flag = was;
    g.mo.bone = g.mo.flag;
    if (pad->pressed & PSP_CTRL_CIRCLE)
        g.work.flag[g.mo.flag] = !g.work.flag[g.mo.flag];
    if (pad->pressed & PSP_CTRL_CROSS) {
        g.mo.bone = g.mo.saved_bone;
        g.mo.mode = MO_MENU;
    }
}

/* ATTR (mode 2): a fresh left / right without R changes the chosen command's attribute,
 * 0-4 round and round; cross goes back. */
static void motion_attr(const DebugPad *pad)
{
    bool r = pad->held & PSP_CTRL_RTRIGGER;
    int16_t *v = &g.list[g.mo.cmd][1];
    if ((pad->pressed & PSP_CTRL_RIGHT) && !r) {
        if (++*v > 4)
            *v = 0;
    } else if ((pad->pressed & PSP_CTRL_LEFT) && !r) {
        if (--*v < 0)
            *v = 4;
    } else if (pad->pressed & PSP_CTRL_CROSS) {
        g.mo.mode = MO_MENU;
    }
}

/* S DEL's Yes: each pose of the script that no other script uses is cleared, then the
 * script is emptied. */
static void motion_delete_script(void)
{
    OkeDataScript *s = &g.data->script[g.script_at];
    for (int c = 0; c < s->n && c < OKE_DATA_COMMANDS; c++) {
        int pose = s->cmd[c][0];
        if (pose >= 0 && pose < OKE_DATA_POSES && !pose_used(pose, g.script_at))
            memset(&g.data->pose[pose], 0, sizeof g.data->pose[pose]);
    }
    s->n = 0;
}

/* MARK (mode 9, FUN_08bad510): the size of a model stood at the origin, by 0.1 within
 * 0.1-10: left / right X, up / down Y, with cross held up / down Z (its text says left /
 * right). Circle goes back and takes the model away; the size stays. */
static void motion_mark(const DebugPad *pad)
{
    if (pad->pressed & PSP_CTRL_CIRCLE) {
        g.mo.mode = MO_MENU;
    } else if (pad->held & PSP_CTRL_CROSS) {
        if (pad->repeat & PSP_CTRL_UP)
            g.mark[2] += 0.1f;
        else if (pad->repeat & PSP_CTRL_DOWN)
            g.mark[2] -= 0.1f;
    } else if (pad->repeat & PSP_CTRL_LEFT) {
        g.mark[0] -= 0.1f;
    } else if (pad->repeat & PSP_CTRL_RIGHT) {
        g.mark[0] += 0.1f;
    } else if (pad->repeat & PSP_CTRL_UP) {
        g.mark[1] += 0.1f;
    } else if (pad->repeat & PSP_CTRL_DOWN) {
        g.mark[1] -= 0.1f;
    }
    for (int i = 0; i < 3; i++)
        g.mark[i] = g.mark[i] < 0.1f ? 0.1f : g.mark[i] < 10.0f ? g.mark[i] : 10.0f;
}

/* FUN_0883ebb8: the OKE back at the origin and still, EXT's altitude up and falling.
 * It is drawn at the origin until the physics run. */
static void play_reset(void)
{
    oke_motion_list_stop(&g.om, g.altitude);
    g.x = g.y = 0.0f;
    g.heading = 180.0f;
    memset(&g.at, 0, sizeof g.at);
    g.at.heading = 180.0f;
}

/* A place in the body's frame, in the world by the matrix the OKE is drawn with */
static void at_world(const float p[3], float out[3])
{
    float f[2];
    oke_body_to_field(g.at.x, g.at.y, g.at.heading, p, f);
    out[0] = f[0];
    out[1] = g.at.h + p[1];
    out[2] = f[1];
}

/* S PLAY (mode 3, FUN_08badc20): the command list played on the OKE, at 30 frames a
 * second. Circle copies the list and plays it from the top; L + left / right the speed
 * (a step every 1, 2, 4 .. 32 frames, or by L + circle at 0), L + up / down the loop
 * count (0-16) a 0x209 of 0 frames takes, L + triangle with or without the physics; left
 * / right held turn the OKE; square puts it back; cross too, and ends S PLAY. */
static void motion_play(const DebugPad *pad)
{
    static const int frames[7] = {0, 1, 2, 4, 8, 16, 32};
    bool l = pad->held & PSP_CTRL_LTRIGGER;
    unsigned fresh = pad->pressed;
    if ((fresh & PSP_CTRL_CIRCLE) && !l) {
        g.n_play = g.n_list;
        for (int i = 0; i < g.n_list; i++) {
            const int16_t *c = g.list[i];
            g.play_cmds[i] = (OkeScriptCmd){c[0], c[1], (uint16_t)c[2], (uint16_t)c[3]};
        }
        play_sync();
        oke_motion_list_start(&g.om, g.sp_loop);
    } else if ((fresh & PSP_CTRL_LEFT) && l) {
        g.sp_speed--;
    } else if ((fresh & PSP_CTRL_RIGHT) && l) {
        g.sp_speed++;
    } else if (pad->held & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
        oke_motion_walk_turn(&g.om, !(pad->held & PSP_CTRL_LEFT), OE_PLAY_TURN, g.frame_dt);
    } else if ((fresh & PSP_CTRL_UP) && l) {
        g.sp_loop++;
    } else if ((fresh & PSP_CTRL_DOWN) && l) {
        g.sp_loop--;
    } else if ((fresh & PSP_CTRL_TRIANGLE) && l) {
        g.sp_mode ^= 1;
    } else if ((fresh & PSP_CTRL_SQUARE) && !l) {
        play_reset();
    }
    g.physics = g.sp_mode != 1;
    g.sp_speed = g.sp_speed < 0 ? 0 : g.sp_speed > 6 ? 6 : g.sp_speed;
    g.sp_loop = g.sp_loop < 0 ? 0 : g.sp_loop > 16 ? 16 : g.sp_loop;
    g.factor = 0.0f;
    if (g.sp_speed == 0) {
        if ((fresh & PSP_CTRL_CIRCLE) && l)
            g.factor = 1.0f;
    } else if (++g.mo.wait >= frames[g.sp_speed]) {
        g.factor = 1.0f;
        g.mo.wait = 0;
    }
    if (fresh & PSP_CTRL_CROSS) {
        play_reset();
        g.interval = 1;
        g.physics = false;
        g.factor = 1.0f;
        g.mo.mode = MO_MENU;
    }
    oke_motion_list_run(&g.om, g.moved_dt, g.heading);
    g.mo.cmd = g.om.pc < g.n_play - 1 ? g.om.pc : g.n_play - 1; /* the list's star follows */
    if (g.mo.cmd < 0)
        g.mo.cmd = 0;
}

/* The OKE's own frame (FUN_0884c818 with the time x the factor, from FUN_089ef198, before
 * the tool's): the pose blend, the physics where they are on, then the trails. */
static void oke_frame(float dt)
{
    g.frame_dt = dt;
    g.moved_dt = dt * g.factor;
    if (g.moved_dt == 0.0f || !g.om.s)
        return;
    OkeMotion *m = &g.om;
    if (g.action) /* b734 = 1: the scripts take their turn first (FUN_08859390) */
        oke_motion_action(m, g.moved_dt, g.heading);
    /* EXT's values; the rest is as CBattleOke's constructor sets it (FUN_0884aaf8) */
    m->load = g.ext[0];
    for (int i = 1; i < 4; i++)
        m->mod_add[i] = g.ext[i];
    uint32_t w = gamedata_word(OE_GRAVITY + 4u * (uint32_t)g.gravity, 0);
    if (w)
        memcpy(&m->gravity, &w, sizeof w);
    m->move_type = g.form;
    m->altitude = g.altitude;
    m->flying = m->powered = true; /* +0xB688 = 1; no card, so the energy reads full */
    m->alt_k = 4.0f;
    m->alt_up = m->alt_down = 3.4028235e38f;
    oke_motion_list_physics(m, g.moved_dt, g.physics, &g.x, &g.y, &g.heading);
    if (g.physics) {
        g.at.x = g.x;
        g.at.h = m->h;
        g.at.y = g.y;
        g.at.heading = g.heading;
    }
    OkeSkel k;
    drawn_skel(&k);
    for (int i = 0; i < OKE_DATA_ATTACKS; i++) {
        float p[3];
        g.swing[i].armed = false;
        int bone = g.data->b.attack[i].id;
        if (bone == -1)
            continue;
        memcpy(g.swing[i].was, g.swing[i].now, sizeof g.swing[i].was);
        for (int e = 0; e < 2; e++)
            if (oke_skel_point(g.sc, &k, bone, g.data->b.attack[i].v + 3 * e, p))
                at_world(p, g.swing[i].now[e]);
        g.swing[i].armed = m->attack_t[i] != 0.0f;
        m->attack_t[i] -= g.moved_dt;
        if (m->attack_t[i] < 1e-5f)
            m->attack_t[i] = 0.0f;
    }
    for (int i = 0; i < OKE_DATA_EARTHS; i++) {
        float p[3];
        int bone = g.data->b.earth[i].id;
        if (bone == -1) {
            for (int j = 0; j < 20; j++)
                g.foot[20 * i + j].color = 0;
        } else if (oke_skel_point(g.sc, &k, bone, g.data->b.earth[i].v, p)) {
            at_world(p, g.foot[20 * i + g.foot_at].v);
            g.foot[20 * i + g.foot_at].color = m->foot_t[i] != 0.0f ? 0xFF0000FFu : 0xFFFFFFFFu;
        }
    }
    g.foot_at = (g.foot_at + 1) % 20;
}

static void motion_step(const DebugPad *pad)
{
    if (g.cam || !g.data)
        return;
    motion_bone(pad);
    g.mo.drawn = g.mo.mode;
    g.mo.table = (pad->held & PSP_CTRL_LTRIGGER) && (pad->held & PSP_CTRL_RTRIGGER);
    int res;
    switch (g.mo.mode) {
    case MO_START:
        g.mo.mode = MO_MENU;
        break;
    case MO_MENU:
        motion_menu(pad);
        break;
    case MO_ATTR:
        motion_attr(pad);
        break;
    case MO_PLAY:
        motion_play(pad);
        break;
    case MO_EDIT:
        motion_edit(pad);
        break;
    case MO_MIX:
        motion_mix(pad);
        break;
    case MO_FLAG:
        motion_flag(pad);
        break;
    case MO_S_DEL_ASK:
    case MO_P_DEL_ASK:
        res = ask_step(pad);
        if (!res)
            break;
        if (res == 1 && g.mo.mode == MO_S_DEL_ASK)
            motion_delete_script();
        else if (res == 1)
            memset(&g.data->pose[g.pose_at], 0, sizeof g.data->pose[0]);
        if (res == 1)
            as_sync();
        g.mo.mode = MO_MENU;
        break;
    case MO_MARK:
        motion_mark(pad);
        break;
    default:
        break;
    }
    g.bone = g.mo.bone; /* the axis follows (+0x18 -> +0x84) */
    ext_pose(&g.work);
    if (g.mo.drawn == MO_PLAY)
        g.ext_on = false; /* its weights 0 (FUN_08a6c090): the motion's pose shows */
}

/* ---- MOTION_TEST ----
 *
 * GLOBAL's case 8 (0x38 object, update FUN_08bb3384): five scripts of the OKE, played as
 * a battle plays them (CBattleOkeAction). Circle starts the first one, and while it
 * plays each way of the d-pad starts one of the others, on the body or over it by the
 * script's type. */

static void mtest_open(void)
{
    g.mode = M_MTEST;
    g.mt_row = 0;
    g.mt_play = false;
    g.mt_new = true;
    memset(g.mt_no, 0, sizeof g.mt_no);
    g.factor = 1.0f;
    g.interval = 2;
    if (!g.sc)
        return;
    /* the motion plays the OKE's own scripts, from where they stood */
    OkeScripts *s = &g.act.s;
    int count[OKE_SCRIPTS];
    memcpy(count, s->count, sizeof count);
    *s = *g.sc;
    s->cmds = g.act.cmds;
    memcpy(s->count, count, sizeof count);
    for (int i = 0; i < OKE_SCRIPTS; i++)
        s->first[i] = i * OKE_DATA_COMMANDS;
    g.om.s = s;
    g.om.script = g.act.script;
    g.om.pc = g.act.pc;
    g.om.wait = g.act.wait;
    g.om.wscript = g.act.wscript;
    g.om.wpc = g.act.wpc;
    g.om.wwait = g.act.wwait;
    g.om.wdone = g.act.wdone;
    memcpy(g.om.pose_type, g.act.type, sizeof g.act.type);
}

/* Its end (dtor FUN_08bb3298) */
static void mtest_close(void)
{
    g.mode = M_MENU;
    play_reset();
    g.action = g.physics = false;
    g.interval = 1;
    if (!g.om.s)
        return;
    g.act.script = g.om.script;
    g.act.pc = g.om.pc;
    g.act.wait = g.om.wait;
    g.act.wscript = g.om.wscript;
    g.act.wpc = g.om.wpc;
    g.act.wwait = g.om.wwait;
    g.act.wdone = g.om.wdone;
    memcpy(g.act.type, g.om.pose_type, sizeof g.act.type);
    /* S PLAY's list again, at its end */
    g.om.script = 0;
    g.om.pc = g.n_play;
    g.om.wait = 0.0f;
    g.om.wscript = -1;
    g.om.walk_cap = 0;
    play_sync();
}

static void mtest_step(const DebugPad *pad)
{
    if (g.mt_new) { /* a tool first runs the frame after the one that made it (FUN_08b0d58c) */
        g.mt_new = false;
        return;
    }
    if (g.cam)
        return;
    g.target[0] = g.at.x; /* the camera follows the OKE over the ground */
    g.target[2] = g.at.y;
    if (!g.mt_play) {
        if (pad->repeat & PSP_CTRL_UP)
            g.mt_row--;
        else if (pad->repeat & PSP_CTRL_DOWN)
            g.mt_row++;
        g.mt_row = g.mt_row < 0 ? 0 : g.mt_row > 4 ? 4 : g.mt_row;
        if (pad->repeat & PSP_CTRL_LEFT)
            g.mt_no[g.mt_row]--;
        else if (pad->repeat & PSP_CTRL_RIGHT)
            g.mt_no[g.mt_row]++;
        g.mt_no[g.mt_row] = wrap_index(g.mt_no[g.mt_row], OKE_SCRIPTS);
    }
    unsigned fresh = pad->pressed;
    bool end = false;
    if (fresh & PSP_CTRL_CIRCLE) {
        g.action = g.physics = true;
        oke_motion_set_script(&g.om, g.mt_no[0]);
        g.om.loop_count = 10; /* +0x20: a 0x209 of 0 frames goes back ten times */
        g.mt_play = true;
    } else if (fresh & (PSP_CTRL_SELECT | PSP_CTRL_CROSS)) {
        end = true;
    }
    if (g.mt_play) {
        g.ext_on = false; /* its weights 0 (FUN_08a6c090) */
        if (fresh & PSP_CTRL_UP) {
            oke_motion_set_script(&g.om, g.mt_no[1]);
        } else if (fresh & PSP_CTRL_RIGHT) {
            oke_motion_set_script(&g.om, g.mt_no[2]);
        } else if (fresh & PSP_CTRL_DOWN) {
            oke_motion_set_script(&g.om, g.mt_no[3]);
        } else if (fresh & PSP_CTRL_LEFT) {
            oke_motion_set_script(&g.om, g.mt_no[4]);
        } else if (fresh & PSP_CTRL_LTRIGGER) {
            g.om.wlayer = false; /* FUN_08a6c300 */
        } else if (fresh & PSP_CTRL_SQUARE) {
            g.mt_play = false;
            play_reset();
            g.action = g.physics = false;
            g.factor = 1.0f;
        }
    }
    if (end)
        mtest_close();
}

/* The place in cm, the speed and the turn a frame, the walk's own move (S PLAY's and
 * MOTION_TEST's) */
static void play_rows(void (*print)(int x, int y, const char *s))
{
    char line[96];
    const OkeMotion *m = &g.om;
    float dt = g.frame_dt, v[12] = {g.at.x * 100, g.at.h * 100, g.at.y * 100, m->vx * 100 * dt, m->vz * 100 * dt, m->vy * 100 * dt,
                                    0, -m->omega * dt, 0, m->walk[0] * 100, m->walk[1] * 100, m->walk[2] * 100};
    for (int i = 0; i < 12; i++) {
        snprintf(line, sizeof line, str(k_play_row[i]), (int)(v[i] >= 0.0f ? v[i] + 0.5f : v[i] - 0.5f));
        print(0x160, 0xAC + 8 * i, line);
    }
}

static void mtest_draw(void (*print)(int x, int y, const char *s))
{
    char line[96];
    if (g.cam)
        return;
    for (int i = 0; i < 5; i++) {
        int y = 0x10 + 8 * i;
        if (i == g.mt_row)
            print(0, y, str(OE_STR_STAR));
        print(0x10, y, str(k_mtest_row[i]));
        snprintf(line, sizeof line, str(OE_STR_NUM3), g.mt_no[i] + 1);
        print(0x50, y, line);
    }
    snprintf(line, sizeof line, str(OE_STR_OVERRIDE), g.om.wlayer);
    print(0x160, 0xA4, line);
    play_rows(print);
    for (int i = 0; i < 8; i++)
        print(i < 4 ? 0x10 : 0xC0, 0xCC + 8 * (i % 4), str(k_mtest_help[i]));
}

/* The 4 x 8 table of numbers from `top` (FUN_08ba37cc, FUN_08ba3ab8): the ones with
 * something in them green */
static void motion_table(void (*print)(int x, int y, const char *s), bool scripts)
{
    char line[64];
    int n = scripts ? OKE_DATA_SCRIPTS : OKE_DATA_POSES, at = scripts ? g.script_at : g.pose_at;
    int i = wrap_index(scripts ? g.mo.script_top : g.mo.pose_top, n);
    print(0x60, 0xD8, str(scripts ? OE_STR_SCRIPT : OE_STR_POSE));
    for (int c = 0; c < 32; c++, i = (i + 1) % n) {
        int x = 0x58 + 0x28 * (c % 8), y = 0xE8 + 10 * (c / 8);
        if (i == at)
            print(x, y, str(OE_STR_STAR));
        bool full = scripts ? g.data->script[i].n != 0 : g.data->pose[i].n_bones != 0;
        snprintf(line, sizeof line, str(OE_STR_NUM3), i + 1);
        debug_print_color(x + 8, y, full ? 0xFF00FF00u : 0xFFFFFFFFu, line);
    }
}

static void motion_draw(void (*print)(int x, int y, const char *s))
{
    char line[96];
    int mode = g.mo.drawn;
    if (g.cam || !g.data)
        return;
    if (mode != MO_EDIT) {
        /* the command list: 12 a row, each its number (a pose, or a command's short
         * name) over its two values, in its attribute's colour */
        static const uint32_t colors[5] = {0xFFFF0000u, 0xFF00FF00u, 0xFF00FFFFu, 0xFF0000FFu, 0xFFFFFFFFu};
        for (int i = 0; i <= g.n_list; i++) {
            int x = 0x48 + 0x1E * (i % 12), y = 0x10 + 0x20 * (i / 12);
            if (i == g.mo.cmd)
                print(x, y, str(OE_STR_STAR));
            if (i == g.n_list)
                break;
            const int16_t *c = g.list[i];
            uint32_t color = colors[c[1] >= 0 && c[1] < 5 ? c[1] : 4];
            if (c[0] < 0x200)
                snprintf(line, sizeof line, str(OE_STR_NUM3), c[0] + 1);
            else
                snprintf(line, sizeof line, "%s", c[0] <= 0x210 ? ptr_str(OE_CMD_NAMES, c[0] - 0x200, 4) : "");
            debug_print_color(x, y, color, line);
            snprintf(line, sizeof line, str(OE_STR_NUM3), c[2]);
            debug_print_color(x, y + 10, color, line);
            snprintf(line, sizeof line, str(OE_STR_NUM3), c[3]);
            debug_print_color(x, y + 20, color, line);
        }
    }
    snprintf(line, sizeof line, str(OE_STR_POSE_N), g.pose_at + 1);
    print(0x40, 0, line);
    snprintf(line, sizeof line, str(OE_STR_SCRIPT_N), g.script_at + 1);
    print(0x90, 0, line);
    snprintf(line, sizeof line, str(OE_STR_BONE), g.mo.bone);
    print(0xF0, 0, line);
    if (g.not_ported)
        print(480 - 8 * 17, 0, "(NOT PORTED YET)");
    if (mode == MO_MENU) {
        for (int i = 0; i < MO_ITEMS; i++) {
            if (i == g.mo.item)
                print(0, 0x10 + 8 * i, str(OE_STR_STAR));
            print(0x10, 0x10 + 8 * i, ptr_str(OE_MOTION_NAMES, i, 4));
        }
        motion_table(print, g.mo.table);
    } else if (mode == MO_PLAY) {
        static const int frames[7] = {0, 1, 2, 4, 8, 16, 32};
        const OkeMotion *m = &g.om;
        play_rows(print);
        for (int i = 0; i < 8; i++)
            print(0, 0xCC + 8 * i, str(k_play_help[i]));
        snprintf(line, sizeof line, str(OE_STR_O_MODE), str(g.sp_mode ? OE_STR_MOTION : OE_STR_PHYSICS));
        print(0x80, 0xCC, line);
        snprintf(line, sizeof line, str(OE_STR_P_MODE), str(m->airborne ? OE_STR_FLY : OE_STR_STAND));
        print(0x80, 0xD4, line);
        snprintf(line, sizeof line, str(OE_STR_SPEED), frames[g.sp_speed]);
        print(0x80, 0xDC, line);
        snprintf(line, sizeof line, str(OE_STR_LOOP), g.sp_loop);
        print(0x80, 0xE4, line);
    } else if (mode == MO_ATTR) {
        int a = g.list[g.mo.cmd][1];
        print(0, 0x20, str(k_attr_name[a >= 0 && a < 5 ? a : 4]));
        print(0, 0x30, str(OE_STR_LR_EDIT));
        print(0, 0x38, str(OE_STR_X_RETURN));
    } else if (mode == MO_EDIT) {
        const float *turn = g.work.rotate[g.bone & (OKE_DATA_POSE_BONES - 1)];
        OkeSkel k;
        drawn_skel(&k);
        for (int i = 0; i < 3; i++) {
            float deg = turn[i] * 57.295776f;
            snprintf(line, sizeof line, str(k_pose_row[i]), (int)(deg >= 0.0f ? deg + 0.5f : deg - 0.5f));
            print(0, 0x10 + 8 * i, line);
            snprintf(line, sizeof line, str(k_pose_row[3 + i]), as_cm(g.work.translate[i]));
            print(0, 0x28 + 8 * i, line);
        }
        /* each TIPTOE place's height on the OKE as it stands; 0 without a bone */
        for (int i = 0; i < OKE_DATA_EARTHS; i++) {
            ScePspFMatrix4 m;
            const float *v = g.data->b.earth[i].v;
            float y = 0.0f;
            if (g.model && bone_matrix(&k, g.data->b.earth[i].id, &m))
                y = m.m[1] * v[0] + m.m[5] * v[1] + m.m[9] * v[2] + m.m[13];
            snprintf(line, sizeof line, str(k_tiptoe_y[i]), as_cm(y));
            print(0x140, 0x10 + 8 * i, line);
        }
    } else if (mode == MO_MIX) {
        snprintf(line, sizeof line, str(OE_STR_MIX), g.mo.mix);
        print(0x10, 0x10, line);
    } else if (mode == MO_FLAG) {
        print(0x60, 0xD8, str(OE_STR_FLAG));
        for (int b = 0; b < as_count() && b < OKE_DATA_POSE_BONES; b++) {
            int x = 0x58 + 0x28 * (b % 8), y = 0xE8 + 10 * (b / 8);
            if (b == g.mo.flag)
                print(x, y, str(OE_STR_STAR));
            snprintf(line, sizeof line, str(OE_STR_NUM3), b);
            debug_print_color(x + 8, y, g.work.flag[b] ? 0xFF808080u : 0xFF00FF00u, line);
        }
    } else if (mode == MO_MARK) {
        print(0x20, 0x18, str(OE_STR_MARK));
        for (int i = 0; i < 3; i++) {
            snprintf(line, sizeof line, str(k_mark_row[i]), g.mark[i]);
            print(0, 0x20 + 8 * i, line);
        }
        print(0, 0x38, str(OE_STR_O_RETURN));
    }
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
    if (g.cursor == ITEM_ASSEMBLY) {
        assembly_open();
    } else if (g.cursor == ITEM_MOTION) {
        motion_open();
    } else if (g.cursor == ITEM_LOAD) {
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
    } else if (g.cursor == ITEM_MTEST) {
        mtest_open();
    } else if (g.cursor == ITEM_END) {
        ask(str(OE_STR_END_ASK), 1); /* options 0x110: starts on No */
        g.mode = M_END_ASK;
    } else {
        g.not_ported = 1;
        SDL_Log("[debug] OKE EDIT: %s isn't ported yet", ptr_str(OE_NAMES, g.cursor, 4));
    }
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
    oke_frame(dt);
    if (g.mode == M_ASSEMBLY)
        assembly_step(pad);
    else if (g.mode == M_MOTION)
        motion_step(pad);
    else if (g.mode == M_LOAD)
        load_step(pad);
    else if (g.mode == M_COLOR)
        color_step(pad);
    else if (g.mode == M_EQUIP)
        equip_step(pad);
    else if (g.mode == M_EXT)
        ext_step(pad);
    else if (g.mode == M_MTEST)
        mtest_step(pad);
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
    if (g.mode == M_ASSEMBLY)
        assembly_draw(print);
    if (g.mode == M_MOTION)
        motion_draw(print);
    if (g.mode == M_MTEST)
        mtest_draw(print);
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

/* The OKE's matrix (CBattleOke +0x30) as the model matrix */
static void place_matrix(void)
{
    ScePspFVector3 at = {g.at.x, g.at.h, g.at.y};
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumTranslate(&at);
    sceGumRotateY((180.0f - g.at.heading) * (OE_PI / 180.0f));
}

/* The trails, on layer 0 as the editor's constructor puts them on its draw list
 * (FUN_0883d294, FUN_0883d408): a point at each of the TIPTOE places' last 20 places
 * (FUN_08b225c0), white, red where the foot was planted; and for each ATTACK segment,
 * while a 0x20a arms it, the area it swept in the last frame, white, half see-through at
 * the segment to nothing where it was (FUN_08b22a34). */
static void trails_draw(void)
{
    struct Vert { uint32_t color; float v[3]; };
    int n = 0;
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_TEXTURE_2D);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    struct Vert *v = sceGuGetMemory((int)(SDL_arraysize(g.foot) * sizeof *v));
    if (!v)
        return;
    for (size_t i = 0; i < SDL_arraysize(g.foot); i++)
        if (g.foot[i].color) {
            v[n].color = g.foot[i].color;
            memcpy(v[n++].v, g.foot[i].v, sizeof v[0].v);
        }
    if (n)
        sceGuDrawArray(GU_POINTS, GU_COLOR_8888 | GU_VERTEX_32BITF, n, NULL, v);
    for (int i = 0; i < OKE_DATA_ATTACKS; i++) {
        static const int order[8] = {0, 1, 2, 3, 1, 0, 3, 2}; /* front, then back */
        if (!g.swing[i].armed || !(v = sceGuGetMemory(8 * sizeof *v)))
            continue;
        for (int j = 0; j < 8; j++) {
            int c = order[j];
            v[j].color = c < 2 ? 0x80FFFFFFu : 0x00FFFFFFu;
            memcpy(v[j].v, c < 2 ? g.swing[i].now[c] : g.swing[i].was[c - 2], sizeof v[0].v);
        }
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF, 8, NULL, v);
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
    place_matrix();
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
    /* MOTION's work pose's angles of the bone (+0xD6190), whichever tool is open */
    const float *turn = g.work.rotate[b < OKE_DATA_POSE_BONES ? b : 0];
    const float ax = turn[0], ay = turn[1], az = turn[2];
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

/* The marker at +0x60 (FUN_08b21b08; its draw FUN_08b21b44): fog, lighting and
 * texture off, and the three coloured lines at 0x08c8d340 with its matrix, which its
 * users scale by 5. */
static void link_lines_draw(const ScePspFMatrix4 *m)
{
    struct { uint32_t color; float x, y, z; } *v = sceGuGetMemory(6 * 16);
    if (!v)
        return;
    for (int i = 0; i < 6; i++) {
        uint32_t w[4];
        for (int j = 0; j < 4; j++)
            w[j] = gamedata_word(OE_LINK_LINES + (uint32_t)(16 * i + 4 * j), 0);
        v[i].color = w[0];
        memcpy(&v[i].x, &w[1], 4);
        memcpy(&v[i].y, &w[2], 4);
        memcpy(&v[i].z, &w[3], 4);
    }
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_TEXTURE_2D);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(m);
    ScePspFVector3 five = {5.0f, 5.0f, 5.0f};
    sceGumScale(&five);
    sceGumUpdateMatrix();
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF, 6, NULL, v);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}

/* LINK's use of it (FUN_08ba98ec): on the parent bone, clamped to 0 .. the count - 1 */
static void link_marker_draw(const OkeSkel *k)
{
    int n = okemodel_bone_count(g.model);
    if (n <= 0 || !as_bone_ok(g.as_bone))
        return;
    int parent = g.data->b.parts[g.as_bone].parent;
    int b = parent >= n - 1 ? n - 1 : parent;
    if (b < 0)
        b = 0;
    ScePspFMatrix4 m;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    if (!okemodel_skel_bone_matrix(g.model, k->root, (const float (*)[4])k->q, OKE_BONES, b, &m))
        return;
    link_lines_draw(&m);
}

/* An arc (FUN_08b22710, its draw FUN_08b22774): a fan from the centre through 33
 * points (sin a, 0, cos a), a from the smaller of its two angles (+0x54, +0x58) on
 * in 32 steps of their difference, in its colour (+0x50), with fog, lighting,
 * texture and culling off (culling back on after). */
static void arc_draw(const ScePspFMatrix4 *m, float start, float end, uint32_t color)
{
    float span = fabsf(end - start), a = end < start ? end : start;
    float *v = sceGuGetMemory(34 * 3 * sizeof(float));
    if (!v)
        return;
    v[0] = v[1] = v[2] = 0.0f;
    for (int i = 1; i < 34; i++) {
        v[3 * i] = sinf(a);
        v[3 * i + 1] = 0.0f;
        v[3 * i + 2] = cosf(a);
        a = wrap_angle(span * 0.03125f + a);
    }
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_CULL_FACE);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(m);
    sceGumUpdateMatrix();
    sceGuColor(color);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_VERTEX_32BITF, 34, NULL, v);
    sceGuEnable(GU_CULL_FACE);
}

/* BIND's three arcs (+0x110 Y green, +0x170 X red, +0x1D0 Z blue), from the bone's
 * limits, each at the bone's offset in its parent's world matrix, turned (X: -pi/2
 * about z, Z: pi/2 about x) and scaled by 5 (FUN_08ba784c). For a bone without a
 * parent the port starts from the pose's root, as the axis models do. */
static void bind_arcs_draw(const OkeSkel *k)
{
    int n = okemodel_bone_count(g.model);
    if (!as_bone_ok(g.as_bone) || g.as_bone >= n)
        return;
    int parent = g.data->b.parts[g.as_bone].parent;
    ScePspFMatrix4 base;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    if (parent < 0 || parent >= n ||
        !okemodel_skel_bone_matrix(g.model, k->root, (const float (*)[4])k->q, OKE_BONES, parent, &base)) {
        ScePspFVector3 r = {k->root[0], k->root[1], k->root[2]};
        sceGumTranslate(&r);
        sceGumStoreMatrix(&base);
    }
    const float *v = g.data->b.parts[g.as_bone].v; /* offset, min x y z, max x y z */
    static const uint32_t colors[3] = {0xFF00FF00u, 0xFF0000FFu, 0xFFFF0000u};
    static const int axis[3] = {1, 0, 2};
    ScePspFVector3 piv = {v[0], v[1], v[2]}, five = {5.0f, 5.0f, 5.0f};
    for (int i = 0; i < 3; i++) {
        ScePspFMatrix4 m;
        sceGumLoadMatrix(&base);
        sceGumTranslate(&piv);
        if (i == 1)
            sceGumRotateZ(-1.5707964f);
        else if (i == 2)
            sceGumRotateX(1.5707964f);
        sceGumScale(&five);
        sceGumStoreMatrix(&m);
        arc_draw(&m, v[3 + axis[i]], v[6 + axis[i]], colors[i]);
    }
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}

static bool bone_matrix(const OkeSkel *k, int bone, ScePspFMatrix4 *m)
{
    place_matrix();
    return bone >= 0 && bone < okemodel_bone_count(g.model) &&
           okemodel_skel_bone_matrix(g.model, k->root, (const float (*)[4])k->q, OKE_BONES, bone, m);
}

/* The three coloured lines at a place on a bone */
static void lines_at(const OkeSkel *k, int bone, const float at[3])
{
    ScePspFMatrix4 m;
    if (!bone_matrix(k, bone, &m))
        return;
    ScePspFVector3 t = {at[0], at[1], at[2]};
    sceGumLoadMatrix(&m);
    sceGumTranslate(&t);
    sceGumStoreMatrix(&m);
    link_lines_draw(&m);
}

/* A CPrimitive with one of common/simple.gmo's models (its draw FUN_08b2233c: nothing
 * for the colour 0, else patch division 4 x 4, lighting, texture and fog off): the
 * bone's world matrix moved to `at` and, when given, scaled by `size`. */
static void shape_draw(const OkeSkel *k, Gmo *shape, int bone, const float at[3], const float *size, uint32_t color)
{
    ScePspFMatrix4 m;
    if (!shape || !color || !bone_matrix(k, bone, &m))
        return;
    ScePspFVector3 t = {at[0], at[1], at[2]};
    sceGumLoadMatrix(&m);
    sceGumTranslate(&t);
    if (size) {
        ScePspFVector3 s = {size[0], size[1], size[2]};
        sceGumScale(&s);
    }
    sceGumUpdateMatrix();
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuPatchDivision(4, 4);
    gmo_set_tint(shape, color);
    gmo_draw(shape);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}

/* A hit box: a CPrimitive with model 3, moved to the box's place and scaled by its
 * size, in the colour of its "hard" number (blue,
 * green, yellow). The game reads past its three colours for another number (none on
 * the disc); the port draws nothing then. */
static void box_draw(const OkeSkel *k, int i, bool marker)
{
    static const uint32_t colors[3] = {0xFFFF0000u, 0xFF00FF00u, 0xFF00FFFFu};
    const float *v = g.data->b.box[i].v;
    int hard = g.data->b.box[i].b;
    if (marker)
        lines_at(k, g.data->b.box[i].a, v);
    shape_draw(k, g.box_shape, g.data->b.box[i].a, v, v + 3, hard >= 0 && hard < 3 ? colors[hard] : 0);
}

/* TIPTOE's, WEAPON's and ATTACK's markers (the end of FUN_08baa3f8), while their list or
 * editor is up: the chosen line's white, the others' 0xFF808080; none for a line without
 * a bone. TIPTOE: model 4 at each place. WEAPON, the first five lines only: a box of the
 * line's size, or model 4 when the size is 0. ATTACK: a line from the start to the end in
 * the bone's matrix. The editors of TIPTOE and WEAPON also show the three coloured lines
 * at the place. The game's marker objects stay on its draw list in every mode, with the
 * colour 0 when they aren't shown: the shapes skip that colour, and ATTACK's lines are
 * then drawn see-through (blending is always on), so the port draws nothing. */
static void list_markers_draw(const OkeSkel *k)
{
    const OkeDataBody *b = &g.data->b;
    const uint32_t on = 0xFFFFFFFFu, off = 0xFF808080u;
    int mode = g.as_mode;
    if (mode == AS_TIPTOE || mode == AS_TIPTOE_EDIT)
        for (int i = 0; i < OKE_DATA_EARTHS; i++)
            shape_draw(k, g.point_shape, b->earth[i].id, b->earth[i].v, NULL, i == g.as_tiptoe ? on : off);
    if (mode == AS_WEAPON || mode == AS_WEAPON_EDIT)
        for (int i = 0; i < 5; i++) {
            const float *v = b->weapon2[i].v;
            bool point = sqrtf(v[3] * v[3] + v[4] * v[4] + v[5] * v[5]) == 0.0f;
            shape_draw(k, point ? g.point_shape : g.box_shape, b->weapon2[i].a, v, point ? NULL : v + 3,
                       i == g.as_weapon ? on : off);
        }
    for (int i = 0; i < OKE_DATA_ATTACKS; i++) {
        ScePspFMatrix4 m;
        if (bone_matrix(k, b->attack[i].id, &m)) {
            g.as_line[i].m = m;
            memcpy(g.as_line[i].v, b->attack[i].v, sizeof g.as_line[i].v);
            g.as_line[i].set = true;
        }
        if (!g.as_line[i].set || (mode != AS_ATTACK && mode != AS_ATTACK_EDIT))
            continue;
        float *v = sceGuGetMemory(6 * sizeof(float));
        if (!v)
            break;
        memcpy(v, g.as_line[i].v, 6 * sizeof(float));
        sceGuDisable(GU_FOG);
        sceGuDisable(GU_LIGHTING);
        sceGuDisable(GU_TEXTURE_2D);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadMatrix(&g.as_line[i].m);
        sceGumUpdateMatrix();
        sceGuColor(i == g.as_attack ? on : off);
        sceGuDrawArray(GU_LINES, GU_VERTEX_32BITF, 2, NULL, v);
    }
    if (mode == AS_TIPTOE_EDIT)
        lines_at(k, b->earth[g.as_tiptoe].id, b->earth[g.as_tiptoe].v);
    else if (mode == AS_WEAPON_EDIT)
        lines_at(k, b->weapon2[g.as_weapon].a, b->weapon2[g.as_weapon].v);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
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
        drawn_skel(&k);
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
        trails_draw();
        if (g.mode == M_ASSEMBLY && g.as_mode == AS_LINK)
            link_marker_draw(&k); /* draw list layer 0, before the OKE */
        if (g.mode == M_ASSEMBLY && (g.as_mode == AS_BIND || g.as_mode == AS_BIND_ASK))
            bind_arcs_draw(&k);
        if (g.mode == M_ASSEMBLY)
            list_markers_draw(&k);
        if (g.mode == M_ASSEMBLY && g.as_mode == AS_BBOX) {
            /* every box of the OKE (FUN_0883d348(.., 1), FUN_0884a000) */
            for (int i = 0; i < OKE_DATA_BOXES; i++)
                if (g.data->b.box[i].a != -1)
                    box_draw(&k, i, false);
        } else if (g.mode == M_ASSEMBLY && g.as_mode == AS_BBOX_EDIT) {
            int i = box_nth(g.as_bone, g.as_box);
            if (i >= 0)
                box_draw(&k, i, true);
        }
        /* FUN_089ef198, with bones: every bone white (FUN_08a6aa2c), and in ASSEMBLY
         * the axis's bone red (FUN_08a6a914 with 0xFF0000FF) */
        okemodel_set_bone_color(g.model, -1, 0xFFFFFFFFu);
        if (g.mode == M_ASSEMBLY && g.bone >= 0 && g.bone < okemodel_bone_count(g.model))
            okemodel_set_bone_color(g.model, g.bone, 0xFF0000FFu);
        if (g.mode == M_MOTION) { /* B FLAG: the flagged bones grey; always its bone red */
            for (int b = 0; g.mo.mode == MO_FLAG && b < okemodel_bone_count(g.model) && b < OKE_DATA_POSE_BONES; b++)
                if (g.work.flag[b])
                    okemodel_set_bone_color(g.model, b, 0xA0A0A0A0u);
            if (g.bone >= 0 && g.bone < okemodel_bone_count(g.model))
                okemodel_set_bone_color(g.model, g.bone, 0xFF0000FFu);
        }
        sceGuEnable(GU_LIGHTING);
        place_matrix();
        okemodel_draw_skel(g.model, k.root, (const float (*)[4])k.q, OKE_BONES, g.broken);
        axes_draw(&k);
        if (g.mode == M_MOTION && g.mo.mode == MO_MARK && g.mark_shape) {
            ScePspFVector3 size = {g.mark[0], g.mark[1], g.mark[2]};
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            sceGumScale(&size);
            sceGumUpdateMatrix();
            gmo_draw(g.mark_shape);
        }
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
int okeedit_assembly(int *mode, int *cursor)
{
    if (mode)
        *mode = g.as_mode;
    if (cursor)
        *cursor = g.as_cursor;
    return g.as_bone;
}
uint32_t okeedit_broken(void) { return g.broken; }
int okeedit_box(void) { return g.as_box; }
int okeedit_list(int *tiptoe, int *attack)
{
    if (tiptoe)
        *tiptoe = g.as_tiptoe;
    if (attack)
        *attack = g.as_attack;
    return g.as_weapon;
}
const OkeData *okeedit_data(void) { return g.data; }
int okeedit_motion(int *item, int *pose, int *script, int *cmd, int *count)
{
    if (item)
        *item = g.mo.item;
    if (pose)
        *pose = g.pose_at;
    if (script)
        *script = g.script_at;
    if (cmd)
        *cmd = g.mo.cmd;
    if (count)
        *count = g.n_list;
    return g.mo.mode;
}
const OkeDataPose *okeedit_work(void) { return &g.work; }
const int16_t *okeedit_command(int i) { return g.list[i]; }
const OkeMotion *okeedit_play(float place[4], int *speed, int *loop, int *mode)
{
    if (place) {
        place[0] = g.at.x;
        place[1] = g.at.h;
        place[2] = g.at.y;
        place[3] = g.at.heading;
    }
    if (speed)
        *speed = g.sp_speed;
    if (loop)
        *loop = g.sp_loop;
    if (mode)
        *mode = g.sp_mode;
    return &g.om;
}
int okeedit_interval(void) { return g.open ? g.interval : 1; }
int okeedit_trail(int foot, int *planted, float last[3])
{
    int n = 0;
    *planted = 0;
    for (int i = 20 * foot; i < 20 * foot + 20; i++) {
        n += g.foot[i].color != 0;
        *planted += g.foot[i].color == 0xFF0000FFu;
    }
    memcpy(last, g.foot[20 * foot + (g.foot_at + 19) % 20].v, 3 * sizeof(float));
    return n;
}
bool okeedit_mtest(int *row, int no[5], float target[3])
{
    *row = g.mt_row;
    memcpy(no, g.mt_no, sizeof g.mt_no);
    memcpy(target, g.target, sizeof g.target);
    return g.mt_play;
}
bool okeedit_swing(int attack) { return g.swing[attack].armed; }
const float *okeedit_mark(void) { return g.mark; }
void okeedit_skel(OkeSkel *k) { drawn_skel(k); }
int okeedit_drawn_bones(void) { return g.sc ? g.sc->n_bones : 0; }
