/* Edit Replay Camera: see replay_camera_edit.h. The window is at (0, 0) (Create's
 * call FUN_08a4c244(..., 0, 0, ...) from the scene manager's set-up). */
#include "replay_camera_edit.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "menu_title.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "battle.h"
#include "battle_camera.h"
#include "battle_menu.h"
#include "gmo.h"
#include "okedb.h"
#include "replay_camera.h"
#include "sound.h"
#include "ui.h"

#define EB 0x08804000u
/* CReplayCameraEditString (FUN_08a44098): the table at 0x08c85648. */
#define EDIT_STRINGS (0x08c85648u - EB)
/* SCameraRect's settings (CReplayCameraEditCamera, FUN_08a4213c / FUN_08a42968):
 * per camera type the number of settings, their label strings and their kinds; per
 * kind the value strings (5 each), the number of values and the help string ids
 * (5 words each). */
#define T_COUNT (0x08c23888u - EB)
#define T_LABEL (0x08c23892u - EB)
#define T_KIND (0x08c238bau - EB)
#define T_VALUE (0x08c238e2u - EB)
#define T_VALUES (0x08c23a2cu - EB)
#define T_HELP (0x08c23950u - EB)
#define T_MAX_LEN (0x08c248c0u - EB) /* longest frame per type, seconds (30) */
/* The timeline's pictures in rp_parts (CBsPicture part 0x32). */
#define T_CELL_UV (0x08c24878u - EB)  /* 8 HP levels, u / v */
#define T_ICON_UV (0x08c248a0u - EB)  /* melee, fired, hit */
#define T_ROW_NUM (0x08c2486cu - EB)  /* the 1 / 2 / 3 of the row labels */
#define T_NAME_NUM (0x08c23c68u - EB) /* the name panel's 1 / 2 / 3 */

/* The CBsPicture parts (the battle scene's list at 0x08c7a398). */
#define BS_FRM0 "parts/bs/rp_frm0.gim"  /* 0x2f: the timeline's frame */
#define BS_FRM1 "parts/bs/rp_frm1.gim"  /* 0x30: the name panel */
#define BS_FRM3 "parts/bs/rp_frm3.gim"  /* 0x31: the preview's frame */
#define BS_PARTS "parts/bs/rp_parts.gim" /* 0x32 */
#define BS_3DVW "parts/bs/rp_3dvw.gim"  /* 0x33: over the preview */

/* Places (window at 0, 0): the timeline (FUN_08a456d4 at +2, +0x14), its clip
 * (FUN_08a47470), the name panel (FUN_08a43cd0 at +2, +0x76), the settings list
 * (FUN_08a41980: CWndList at 4, 0x8E, 0xC0 x 0x3F, four rows), the preview
 * (FUN_08a56130 / FUN_08a56228 at 0xC4, 0x76; its 3D view clipped to 0xC6, 0x78,
 * 0x116 x 0x54) and the key guide (part 0xE0 at 1, 0xCE). */
#define TL_X 2
#define TL_Y 0x14
#define CELL 11
#define ROW_H 13
#define CELLS 42
#define NAME_X 2
#define NAME_Y 0x76
#define LIST_X 4
#define LIST_Y 0x8E
#define LIST_W 0xC0
#define LIST_H 0x3F
#define PREVIEW_X 0xC4
#define PREVIEW_Y 0x76
#define GUIDE_X 1
#define GUIDE_Y 0xCE

/* DAT_08c24b70 / b74: fade in 0.2 s, out 0.1 s; DAT_08c248b0 / b4: the cursor's
 * slide 0.1 s; DAT_08c248ac: the hit marks' blink, 1.8 to 0 over 1.2 s. */
#define FADE_IN 0.2f
#define FADE_OUT 0.1f
#define SLIDE 0.1f
#define BLINK 1.2f

enum { ST_CLOSED, ST_OPEN, ST_EDIT, ST_CLOSING };

typedef struct Ease {
    float from, to, t, dur;
} Ease;

static float ease_value(const Ease *e) /* CTimeValue<.., eTIME_CHANGE 2> */
{
    if (e->from == e->to || e->t <= 0.0f)
        return e->t <= 0.0f ? e->from : e->to;
    if (e->t >= e->dur)
        return e->to;
    float k = 1.0f + expf(-4.0f) - expf(-4.0f * e->t / e->dur);
    return e->from + (e->to - e->from) * k;
}

static void ease_to(Ease *e, float to, float dur)
{
    e->from = ease_value(e);
    e->to = to;
    e->t = 0.0f;
    e->dur = dur;
}

static void ease_set(Ease *e, float v) { *e = (Ease){v, v, 0.0f, SLIDE}; }

static struct {
    int state;
    bool settings; /* +0x40: 0 the timeline, 1 the frame's settings */
    Replay *r;
    int length;   /* +0x10: the battle's seconds */
    float view;   /* +0x14: the first second shown */
    float cursor; /* +0x1C: the second under the cursor */
    Ease cur_x;   /* +0x3d90: the cursor's slide */
    Ease row;     /* +0x3d78: the row the cursor is on */
    int last_row;
    int moved_start; /* +0x3e14: the frame moving rows, -1 none */
    float blink;  /* +0x3db8 */
    float fade, fade_t;
    float pulse;
    float play;   /* the preview's time in the frame (+0x3e1c - start) */
    /* the settings list */
    int list_row;
    uint32_t saved; /* the frame's settings when the list opened (cross puts them back) */
    int help;       /* string id */
    bool dirty;
    /* the preview (CReplayCameraFieldView): its camera, the frame it plays */
    BattleCamera pv;
    uint32_t pv_word;
    bool pv_restart;
    BattleCamWorld pv_world;
} g;

/* ---- the game's tables and strings ---- */

static int16_t game_short(uint32_t addr, int16_t fallback)
{
    if (!gamedata_available())
        return fallback;
    uint32_t w = gamedata_word(addr & ~3u, 0);
    return (int16_t)((addr & 2) ? w >> 16 : w & 0xFFFF);
}

const char *replay_camera_edit_string(int i)
{
    if (i < 0)
        return "";
    uint32_t p = gamedata_word(EDIT_STRINGS + 4u * (uint32_t)i, 0);
    if (p >= EB)
        p -= EB;
    const char *s = p ? gamedata_string(p) : NULL;
    return s ? s : "";
}

static const char *edit_string(int i) { return replay_camera_edit_string(i); }

static int setting_count(uint32_t w) { return game_short(T_COUNT + 2u * (w & 0xF), 4); }
static int setting_kind(uint32_t w, int i) { return game_short(T_KIND + 8u * (w & 0xF) + 2u * (uint32_t)i, 0); }
static int kind_values(int kind) { return game_short(T_VALUES + 2u * (uint32_t)kind, 1); }

const char *replay_camera_setting_label(uint32_t w, int i)
{
    return edit_string(game_short(T_LABEL + 8u * (w & 0xF) + 2u * (uint32_t)i, -1));
}

const char *replay_camera_setting_value(uint32_t w, int i)
{
    return edit_string(game_short(T_VALUE + 10u * (uint32_t)setting_kind(w, i) + 2u * CAM_PARAM(w, i), -1));
}

static int value_help(uint32_t w, int i)
{
    return (int)gamedata_word(T_HELP + 0x14u * (uint32_t)setting_kind(w, i) + 4u * CAM_PARAM(w, i), 0x2F);
}

bool replay_camera_edit_dirty(void) { return g.dirty; }
void replay_camera_edit_set_dirty(bool dirty) { g.dirty = dirty; }
bool replay_camera_edit_running(void) { return g.state != ST_CLOSED; }

/* ---- rows and OKEs ---- */

/* GetOkeId2TimeLinePos (FUN_08a4bb9c): your team's members on rows 0-2, the
 * other team's on 3-5 (the table at 0x08c857d8 puts the player's team first). */
static int oke_row(int i) { return g.r->side[i] * 3 + g.r->member[i]; }

static int row_oke(int row)
{
    for (int i = 0; i < g.r->count; i++)
        if (oke_row(i) == row)
            return i;
    return -1;
}

static uint32_t *current(void) { return replay_cam_at(g.r, (int)g.cursor); } /* FUN_08a449dc */

static int rect_row(const uint32_t *c)
{
    int i = (int)CAM_ROW(*c);
    return i < g.r->count ? oke_row(i) : 0;
}

static void changed(void) { g.dirty = true; }

static void set_cursor(float t)
{
    ease_to(&g.cur_x, t, SLIDE);
    g.cursor = t;
}

/* The cursor's row follows the frame under it (FUN_08a44b4c's first part). */
static void follow_row(void)
{
    uint32_t *c = current();
    if (c) {
        int row = rect_row(c);
        if (row != g.last_row) {
            ease_to(&g.row, (float)row, SLIDE);
            g.last_row = row;
        }
    }
}

/* ---- open / close ---- */

void replay_camera_edit_open(Replay *r, int length) /* FUN_08a4b71c, FUN_08a442ac */
{
    bool dirty = g.dirty;
    memset(&g, 0, sizeof g);
    g.dirty = dirty;
    g.r = r;
    g.length = length < 1 ? 1 : length;
    g.state = ST_OPEN;
    g.fade = 0.0f;
    g.moved_start = -1;
    g.help = 0x2F; /* the camera-frame help */
    battle_camera_reset(&g.pv, 1);
    g.pv_word = 0;
    g.pv_restart = true;
    for (int t = 0; t < g.length; t++)
        if (replay_cam_at(r, t)) {
            g.cursor = (float)replay_cam_start(r, replay_cam_at(r, t));
            break;
        }
    ease_set(&g.cur_x, g.cursor);
    uint32_t *c = current();
    g.last_row = c ? rect_row(c) : 0;
    ease_set(&g.row, (float)g.last_row);
}

/* ---- the timeline's keys (FUN_08a452c4) ---- */

static float left_of(void) /* FUN_08a4589c */
{
    Replay *r = g.r;
    int t = (int)g.cursor;
    uint32_t *here = replay_cam_at(r, t), *p = replay_cam_before(r, t);
    if (!p)
        return 0.0f;
    int ps = replay_cam_start(r, p);
    if (!here || replay_cam_start(r, here) == ps + (int)CAM_LEN(*p))
        return (float)ps;
    return (float)(ps + (int)CAM_LEN(*p));
}

static float right_of(void) /* FUN_08a459f8 */
{
    Replay *r = g.r;
    int t = (int)g.cursor;
    uint32_t *here = replay_cam_at(r, t), *n = replay_cam_after(r, t);
    if (n) {
        if (!here)
            return (float)replay_cam_start(r, n);
        int hs = replay_cam_start(r, here);
        if (replay_cam_start(r, n) == hs + (int)CAM_LEN(*here))
            return (float)replay_cam_start(r, n);
        return (float)(hs + (int)CAM_LEN(*here));
    }
    if (!here)
        return (float)t;
    int hs = replay_cam_start(r, here);
    if (hs + (int)CAM_LEN(*here) < r->seconds + 1)
        return (float)(hs + (int)CAM_LEN(*here));
    return (float)hs;
}

/* FUN_08a45ec8 / FUN_08a461b4: to the nearest frame on the next row up / down that has one. */
static void cursor_row(int d)
{
    uint32_t *c = current();
    if (!c)
        return;
    Replay *r = g.r;
    int t = replay_cam_start(r, c);
    for (int row = rect_row(c) + d; row >= 0 && row < 6; row += d) {
        int oke = row_oke(row);
        if (oke < 0)
            continue;
        int before = 10000, before_len = 0, after = 10000, k = t;
        for (uint32_t *p; (p = replay_cam_before(r, k)) != NULL; k = replay_cam_start(r, p))
            if ((int)CAM_ROW(*p) == oke) {
                before = replay_cam_start(r, p);
                before_len = (int)CAM_LEN(*p);
                break;
            }
        k = t;
        for (uint32_t *n; (n = replay_cam_after(r, k)) != NULL; k = replay_cam_start(r, n))
            if ((int)CAM_ROW(*n) == oke) {
                after = replay_cam_start(r, n);
                break;
            }
        if (before == 10000 && after == 10000)
            continue;
        int to = abs(before + before_len - t) < abs(after - t) ? before : after;
        set_cursor((float)to);
        sound_se(SE_CURSOR, 1.0f);
        return;
    }
}

/* FUN_08a45c10: a new frame (one second, Circle OKE) where the cursor is, on the
 * first OKE alive the second before (rows from the top). */
static void add_frame(void)
{
    Replay *r = g.r;
    int t = (int)(g.view + (ease_value(&g.cur_x) - g.view));
    t = (int)g.cursor;
    int pick = -1, first = -1;
    for (int row = 0; row < 6; row++) {
        int oke = row_oke(row);
        if (oke < 0)
            continue;
        if (first < 0)
            first = oke;
        if (replay_oke_alive(r, oke, t > 0 ? t - 1 : 0)) {
            pick = oke;
            break;
        }
    }
    if (pick < 0)
        pick = first < 0 ? 0 : first;
    if (replay_cam_place(r, t, 0x10000u | (uint32_t)(pick & 7) << 25)) {
        changed();
        follow_row();
    }
}

/* FUN_08a46990 / FUN_08a46b50: the frame goes to the next OKE up / down that is
 * alive for some of it. */
static bool frame_row(int d)
{
    uint32_t *c = current();
    if (!c)
        return false;
    Replay *r = g.r;
    int s = replay_cam_start(r, c), from = s > 0 ? s - 1 : 0;
    for (int row = rect_row(c) + d; row >= 0 && row < 6; row += d) {
        int oke = row_oke(row);
        if (oke < 0)
            continue;
        bool alive = false;
        for (int k = 0; k < (int)CAM_LEN(*c) && !alive; k++)
            alive = replay_oke_alive(r, oke, from + k);
        if (!alive)
            continue;
        *c = (*c & 0xF1FFFFFFu) | (uint32_t)(oke & 7) << 25;
        g.moved_start = s;
        follow_row();
        return true;
    }
    return false;
}

/* FUN_08a48dd8: triangle held, the d-pad moves the frame. */
static void move_frame(void)
{
    Replay *r = g.r;
    uint32_t *c = current();
    if (!c)
        return;
    if (pad_repeat(PSP_CTRL_LEFT)) {
        if (replay_cam_start(r, c) > 0) {
            set_cursor((float)replay_cam_move_left(r, c));
            sound_se(SE_CURSOR, 1.0f);
            changed();
        }
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        int s = replay_cam_start(r, c);
        if (s + (int)CAM_LEN(*c) < r->seconds + 1) {
            set_cursor((float)replay_cam_move_right(r, c));
            sound_se(SE_CURSOR, 1.0f);
            changed();
        }
    } else if (pad_repeat(PSP_CTRL_UP)) {
        if (frame_row(-1)) {
            sound_se(0x10, 1.0f);
            changed();
        }
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (frame_row(1)) {
            sound_se(0x10, 1.0f);
            changed();
        }
    }
}

static void shrink(void) /* FUN_08a44624 */
{
    uint32_t *c = current();
    if (c && CAM_LEN(*c) > 1) {
        replay_cam_shrink(c);
        sound_se(SE_CURSOR, 1.0f);
        changed();
    }
}

static void extend(void) /* FUN_08a48570 */
{
    uint32_t *c = current();
    if (!c)
        return;
    int s = replay_cam_start(g.r, c);
    if (s + (int)CAM_LEN(*c) < g.r->seconds + 1 && (int)CAM_LEN(*c) < game_short(T_MAX_LEN + 2u * (*c & 0xF), 30)) {
        replay_cam_extend(g.r, c);
        sound_se(SE_CURSOR, 1.0f);
        changed();
    }
}

/* Returns true to open the frame's settings. */
static bool timeline_keys(void)
{
    if (pad_held(PSP_CTRL_TRIANGLE)) {
        move_frame();
        return false;
    }
    g.moved_start = -1;
    if (pad_repeat(PSP_CTRL_LTRIGGER)) {
        shrink();
    } else if (pad_repeat(PSP_CTRL_RTRIGGER)) {
        extend();
    } else if (pad_repeat(PSP_CTRL_LEFT)) {
        float to = left_of();
        if ((int)to != (int)g.cursor)
            sound_se(SE_CURSOR, 1.0f);
        set_cursor(to);
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        float to = right_of();
        if ((int)to != (int)g.cursor)
            sound_se(SE_CURSOR, 1.0f);
        set_cursor(to);
    } else if (pad_repeat(PSP_CTRL_UP)) {
        cursor_row(-1);
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        cursor_row(1);
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        if (ease_value(&g.cur_x) == g.cursor || g.cur_x.t >= g.cur_x.dur) {
            if (!current()) {
                add_frame();
                sound_se(SE_OK, 1.0f);
                return false;
            }
            sound_se(SE_DECIDE, 1.0f);
            return true;
        }
    } else if (pad_pressed(PSP_CTRL_SQUARE)) { /* FUN_08a45dcc */
        if (current()) {
            replay_cam_delete(g.r, (int)g.cursor);
            sound_se(SE_CANCEL, 1.0f);
            changed();
        }
    }
    follow_row();
    return false;
}

/* ---- the frame's settings (FUN_08a43474) ---- */

static void open_settings(void) /* FUN_08a41cb4 */
{
    uint32_t *c = current();
    g.saved = c ? *c : 0;
    g.list_row = 0;
    g.settings = true;
    if (c)
        g.help = value_help(*c, 0);
}

static void close_settings(void) /* FUN_08a41c78 */
{
    g.settings = false;
    g.help = 0x2F;
}

static void change(int d) /* FUN_08a42968 */
{
    uint32_t *c = current();
    if (!c)
        return;
    int row = g.list_row, n = kind_values(setting_kind(*c, row));
    if (n < 1)
        n = 1;
    uint32_t v = (uint32_t)(((int)CAM_PARAM(*c, row) + d + n) % n);
    *c = (*c & ~(0xFu << (4 * row))) | (v & 0xF) << (4 * row);
    if (row == 0) /* a new type starts its settings at 0 */
        *c &= ~0xFFF0u;
    sound_se(0x10, 1.0f);
    g.help = value_help(*c, row);
    changed();
}

static bool at_end(int d) /* FUN_08a42ee8 */
{
    uint32_t *c = current();
    if (!c)
        return false;
    int v = (int)CAM_PARAM(*c, g.list_row), n = kind_values(setting_kind(*c, g.list_row));
    return (d < 0 && v == 0) || (d > 0 && v == n - 1);
}

static void randomise(void) /* FUN_08a42478 */
{
    uint32_t *c = current();
    if (!c)
        return;
    uint32_t type = replay_cam_rand() % 5u;
    *c = (*c & 0xFFFF0000u) | type;
    int n = setting_count(*c);
    for (int i = 1; i < n && i < 4; i++) {
        int vals = kind_values(setting_kind(*c, i));
        uint32_t v = vals > 0 ? replay_cam_rand() % (uint32_t)vals : 0;
        *c |= (v & 0xF) << (4 * i);
    }
    sound_se(SE_DECIDE, 1.0f);
    g.list_row = 0;
    g.help = value_help(*c, 0);
    changed();
}

/* Returns true to go back to the timeline. */
static bool settings_keys(void)
{
    uint32_t *c = current();
    if (!c)
        return true;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        return true;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) { /* the settings go back to how they were */
        *c = (*c & 0xFFFF0000u) | (g.saved & 0xFFFFu);
        sound_se(SE_CANCEL, 1.0f);
        return true;
    }
    if (pad_pressed(PSP_CTRL_TRIANGLE)) {
        randomise();
        return false;
    }
    if (pad_repeat(PSP_CTRL_LEFT) && !at_end(-1))
        change(-1);
    else if (pad_trigger(PSP_CTRL_LEFT) && at_end(-1))
        change(-1);
    else if (pad_repeat(PSP_CTRL_RIGHT) && !at_end(1))
        change(1);
    else if (pad_trigger(PSP_CTRL_RIGHT) && at_end(1))
        change(1);
    else if (pad_repeat(PSP_CTRL_LTRIGGER))
        shrink();
    else if (pad_repeat(PSP_CTRL_RTRIGGER))
        extend();
    else {
        int n = setting_count(*c), row = g.list_row;
        if (n < 1)
            n = 1;
        /* CWndList: held stops at the ends, a fresh press wraps */
        if (pad_repeat(PSP_CTRL_UP) && (row > 0 || pad_trigger(PSP_CTRL_UP)))
            row = (row + n - 1) % n;
        else if (pad_repeat(PSP_CTRL_DOWN) && (row < n - 1 || pad_trigger(PSP_CTRL_DOWN)))
            row = (row + 1) % n;
        if (row != g.list_row) {
            g.list_row = row;
            sound_se(SE_CURSOR, 1.0f);
            g.help = value_help(*c, row);
        }
    }
    return false;
}

/* ---- update ---- */

/* FUN_08a46e18: keep the cursor between the 6th and 34th cell. */
static void scroll(void)
{
    float rel = ease_value(&g.cur_x) - g.view;
    if (rel < 6.0f) {
        g.view -= 6.0f - rel;
        if (g.view < 0.0f)
            g.view = 0.0f;
    } else if (rel > 34.0f) {
        g.view += rel - 34.0f;
        float cap = (float)g.length - 42.0f + 2.0f;
        if (g.view > cap)
            g.view = cap < 0.0f ? 0.0f : cap;
    }
}


/* ---- the preview's world (CReplayCameraFieldView's worker, FUN_08a539f4) ---- */

static float preview_ground(void *user, float x, float z)
{
    (void)user;
    return battle_ground_height(x, z);
}

#define CAMERA_TABLE 0x00475118u      /* 0x08c79118: by body, look height, pitch, distance */
#define MARK_SCALE (0x08c25630u - EB) /* by body: the marker box's x, y, z */
#define MARK_DROP (0x08c25880u - EB)  /* by body: the box's height from the OKE's point */
#define FLAG_RISE (0x08c257ecu - EB)  /* by body: the flag's height over the point */
#define FLAG_DIGIT_U (0x08c25cdcu - EB) /* by member: the number's u in bs_font0 */

static float game_float(uint32_t addr, float fallback)
{
    if (!gamedata_available())
        return fallback;
    uint32_t w = gamedata_word(addr, 0);
    float f;
    memcpy(&f, &w, sizeof f);
    return f;
}

static int body_of(int i)
{
    int b = battle_record_body(&g.r->rec[i]);
    return b >= 0 && b <= 0x24 ? b : 0;
}

/* The OKEs at time t (seconds from the battle's start) from the per-second data, each
 * second's place eased to the next. */
static void preview_world(BattleCamWorld *w, float t)
{
    Replay *r = g.r;
    memset(w, 0, sizeof *w);
    int s = (int)floorf(t);
    if (s < 0)
        s = 0;
    float f = t - (float)s;
    int last = r->seconds > 0 ? r->seconds - 1 : 0;
    if (s > last) {
        s = last;
        f = 0.0f;
    }
    int n = s < last ? s + 1 : s;
    for (int i = 0; i < r->count && i < BCAM_OKES; i++) {
        const ReplaySecond *a = &r->sec[i][s], *b = &r->sec[i][n];
        BattleCamOke *o = &w->oke[i];
        o->present = true;
        o->alive = (a->flags & 0x3FF) > 0;
        o->team = r->side[i];
        o->target = -1;
        o->lock = -1;
        for (int k = 0; k < 3; k++)
            o->pos[k] = ((float)a->pos[k] + ((float)b->pos[k] - (float)a->pos[k]) * f) / 32.0f;
        float h = (float)a->rot[0] / 1024.0f, tu = (float)a->rot[1] / 1024.0f;
        o->fwd[0] = sinf(h);
        o->fwd[2] = -cosf(h);
        o->aim[0] = sinf(tu);
        o->aim[2] = -cosf(tu);
        uint32_t e = CAMERA_TABLE + 16u * (uint32_t)body_of(i);
        o->look = game_float(e, 2.0f);
        o->pitch = battle_body_cam_pitch(body_of(i));
        o->dist = game_float(e + 8, 12.0f);
    }
    w->ground = preview_ground;
}

bool replay_camera_edit_update(float dt)
{
    if (g.state == ST_CLOSED)
        return false;
    g.cur_x.t += dt;
    g.row.t += dt;
    g.blink += dt;
    if (g.blink >= BLINK)
        g.blink -= BLINK;
    g.pulse += dt;
    uint32_t *c = current();
    if (c) { /* the preview plays the frame over and over (FUN_08a55ef8) */
        bool restart = *c != g.pv_word || g.pv_restart;
        if (restart) {
            g.play = 0.0f;
            g.pv_word = *c;
        } else {
            g.play += dt;
            if (g.play >= (float)CAM_LEN(*c)) {
                g.play = 0.0f;
                restart = true;
            }
        }
        g.pv_restart = false;
        preview_world(&g.pv_world, (float)(replay_cam_start(g.r, c) - 1) + g.play);
        battle_camera_replay_frame(&g.pv, &g.pv_world, *c, restart, dt);
    }
    switch (g.state) {
    case ST_OPEN:
        g.fade_t += dt;
        g.fade = g.fade_t >= FADE_IN ? 1.0f : 1.0f + expf(-4.0f) - expf(-4.0f * g.fade_t / FADE_IN);
        if (g.fade_t >= FADE_IN) {
            g.state = ST_EDIT;
            g.fade = 1.0f;
            battle_menu_field(0x50, 0); /* FUN_08a4be90: a lesson's script, once it is open */
        }
        break;
    case ST_EDIT:
        if (!g.settings) {
            if (timeline_keys()) {
                open_settings();
                g.play = 0.0f;
            } else if (pad_pressed(PSP_CTRL_CROSS)) { /* FUN_08a4c024 */
                g.state = ST_CLOSING;
                g.fade_t = 0.0f;
                sound_se(SE_CANCEL, 1.0f);
            }
        } else if (settings_keys()) {
            close_settings();
        }
        break;
    case ST_CLOSING:
        g.fade_t += dt;
        g.fade = g.fade_t >= FADE_OUT ? 0.0f : 1.0f - (1.0f + expf(-4.0f) - expf(-4.0f * g.fade_t / FADE_OUT));
        if (g.fade_t >= FADE_OUT) {
            g.state = ST_CLOSED;
            return false;
        }
        break;
    }
    scroll();
    return true;
}

/* ---- draw ---- */

static void sprite(Picture *p, int x, int y, int w, int h, int u, int v, int sw, int sh, int alpha)
{
    if (p && alpha > 0)
        picture_draw_ex(p, x, y, 0, w, h, u, v, sw, sh, BLEND_ALPHA, (uint32_t)(alpha > 255 ? 255 : alpha) << 24 | 0xFFFFFF,
                        0, 0, 0, 0);
}

static void sprite_tint(Picture *p, int x, int y, int w, int h, int u, int v, int sw, int sh, uint32_t abgr)
{
    if (p)
        picture_draw_ex(p, x, y, 0, w, h, u, v, sw, sh, BLEND_ALPHA, abgr, 0, 0, 0, 0);
}

static void uv(uint32_t table, int i, int *u, int *v)
{
    *u = game_short(table + 4u * (uint32_t)i, 0);
    *v = game_short(table + 4u * (uint32_t)i + 2, 0);
}

static uint16_t sec_flags(int oke, int t)
{
    if (t < 0)
        t = 0;
    return t < REPLAY_SECONDS ? g.r->sec[oke][t].flags : 0;
}

/* FUN_08a47228: the frame and the row labels. */
static void draw_frame(int a)
{
    Picture *frm = picture_load(BS_FRM0), *parts = picture_load(BS_PARTS);
    int y = TL_Y + 3;
    sprite(frm, TL_X, y, 8, 99, 0, 0, 8, 99, a);
    sprite(frm, TL_X + 0x1D6, y, 8, 99, 0x56, 0, 8, 99, a);
    sprite(frm, TL_X + 8, y, 0x1CE, 99, 8, 0, 8, 99, a);
    for (int r = 0; r < 6; r++) {
        sprite(parts, TL_X + 4, TL_Y + 6 + ROW_H * r, 13, 13, r < 3 ? 0x24 : 0x32, 0x18, 13, 13, a);
        int u, v;
        uv(T_ROW_NUM, r % 3, &u, &v);
        sprite(parts, TL_X + 6, TL_Y + 8 + ROW_H * r, 8, 8, u, v, 8, 8, a);
    }
}

/* FUN_08a46ef4: a time label, "<n>s" in the small digits. */
static void draw_seconds(Picture *parts, int x, int y, int n, int a)
{
    char d[12];
    int len = snprintf(d, sizeof d, "%d", n);
    for (int i = 0; i < len; i++, x += 8)
        sprite(parts, x, y + 2, 8, 5, (d[i] - '0') * 8, 0x2C, 8, 5, a);
    sprite(parts, x, y + 2, 8, 5, 0x50, 0x2C, 8, 5, a);
}

/* FUN_08a46fec: the time scale under the rows, a mark and label every 10 s. */
static void draw_scale(int x, int y, int a)
{
    Picture *parts = picture_load(BS_PARTS);
    int shown = 0, sec = (int)floorf(g.view) - 1, label = -1, label_x = 0;
    while (shown < CELLS) {
        int s = sec;
        if (s % 10 != 0) {
            int run = s < 0 ? -(s % 10) : 10 - s % 10, w = run * CELL;
            sprite(parts, x, y, w, 7, 4, 0xC, CELL, 7, a);
            sprite(parts, x, y + 7, w, 2, 4, 0x16, CELL, 2, a);
            shown += run;
            x += w;
            s += run;
            if (shown > 0x29)
                break;
            if (label != -1)
                draw_seconds(parts, label_x, y, label, a);
        }
        sprite(parts, x, y, CELL, 7, 0, 0xC, CELL, 7, a);
        sprite(parts, x, y + 7, CELL, 2, 0, 0x16, CELL, 2, a);
        label_x = x + 2;
        shown++;
        x += CELL;
        sec = s + 1;
        label = s;
    }
    if (label != -1)
        draw_seconds(parts, label_x, y, label, a);
}

/* FUN_08a47878: each second's cell, coloured by HP (8 levels); past the recorded
 * seconds at a third of the alpha. */
static void draw_cells(int oke, int first, int x, int y, int a)
{
    Picture *parts = picture_load(BS_PARTS);
    int alpha = a;
    for (int i = 0, t = first; i < CELLS && t <= 299 && (float)t < (float)g.length; i++, t++, x += CELL) {
        if (t >= g.r->seconds)
            alpha = a / 3;
        int hp = sec_flags(oke, t) & 0x3FF, lvl = (hp + 0x7C) / 0x7D, u, v;
        if (lvl > 7)
            lvl = 7;
        uv(T_CELL_UV, lvl, &u, &v);
        sprite(parts, x, y, 12, 12, u, v, 12, 12, alpha);
    }
}

/* FUN_08a47a14 / FUN_08a47b90: fired / melee marks, then the hit marks blinking
 * (up to the second the OKE was destroyed). */
static void draw_events(int oke, int first, int x, int y, int a)
{
    Picture *parts = picture_load(BS_PARTS);
    float b = 1.8f + (0.0f - 1.8f) * g.blink / BLINK; /* linear, 1.8 to 0 */
    int ba = (int)(b * 255.0f);
    ba = ba > 255 ? 255 : ba < 0 ? 0 : ba;
    ba = a * ba / 255;
    ba = ba * ba / 255;
    bool alive_seen = true;
    for (int i = 0, t = first; i < CELLS; i++, t++, x += CELL) {
        if (t < 0)
            continue;
        if (t > 299 || t >= g.r->seconds)
            break;
        uint16_t f = sec_flags(oke, t);
        int u, v;
        if (f & 0x3FF) {
            if (f & 0x800) {
                uv(T_ICON_UV, 0, &u, &v);
                sprite(parts, x, y, 12, 12, u, v, 12, 12, a);
            } else if (f & 0x400) {
                uv(T_ICON_UV, 1, &u, &v);
                sprite(parts, x, y, 12, 12, u, v, 12, 12, a);
            }
        }
        if (!(f & 0x3FF)) {
            if (!alive_seen)
                continue;
            alive_seen = false;
        }
        if (f & 0x1000) {
            uv(T_ICON_UV, 2, &u, &v);
            sprite(parts, x, y, 12, 12, u, v, 12, 12, ba);
        }
    }
}

/* FUN_08a4a954: a frame, the teal box rp_parts (0x31, 0x32) with its ends. */
static void draw_rect_box(Picture *parts, int x, int y, int w, int vy, int h, int ul, int ur, int um, int a)
{
    if (w < 4)
        w = 4;
    sprite(parts, x, y, 2, h, ul, vy, 2, h, a);
    sprite(parts, x + w - 2, y, 2, h, ur, vy, 2, h, a);
    sprite(parts, x + 2, y, w - 4, h, um, vy, 4, h, a);
}

static void draw_rects(int x0, int a) /* FUN_08a47edc */
{
    Picture *parts = picture_load(BS_PARTS);
    Replay *r = g.r;
    int view = (int)g.view;
    float row_now = ease_value(&g.row);
    for (int t = 0; (float)t <= (float)g.length && t < REPLAY_CAMERA_SLOTS;) {
        uint32_t *c = replay_cam_at(r, t);
        if (!c) {
            t++;
            continue;
        }
        int s = replay_cam_start(r, c), len = (int)CAM_LEN(*c);
        int y = TL_Y + rect_row(c) * ROW_H + 7;
        if (s == g.moved_start)
            y = (int)((float)(TL_Y + 7) + row_now * 13.0f);
        draw_rect_box(parts, (s - view) * CELL + x0, y, len * CELL, 0x32, 10, 0x31, 0x5A, 0x33, a);
        t = s + (len > 0 ? len : 1);
    }
}

/* FUN_08a4a050: the yellow box round the frame under the cursor, pulsing while the
 * timeline has the keys. */
static void draw_selection(int x0, int a)
{
    uint32_t *c = current();
    if (!c)
        return;
    Picture *parts = picture_load(BS_PARTS);
    int k = g.settings ? a : (int)((float)a * ui_breath_at(g.pulse));
    int s = replay_cam_start(g.r, c), len = (int)CAM_LEN(*c);
    int y = (int)((float)(TL_Y + 4) + ease_value(&g.row) * 13.0f);
    draw_rect_box(parts, (s - (int)g.view) * CELL + x0, y, len * CELL, 0x32, 16, 0, 0x2D, 4, k);
}

/* FUN_08a480e0: the same box round the row's label. */
static void draw_row_box(int a)
{
    uint32_t *c = current();
    if (!c)
        return;
    Picture *parts = picture_load(BS_PARTS);
    int k = g.settings ? a : (int)((float)a * ui_breath_at(g.pulse));
    int y = TL_Y + rect_row(c) * ROW_H + 4;
    sprite(parts, TL_X + 3, y, 8, 16, 0, 0x32, 8, 16, k);
    sprite(parts, TL_X + 0xB, y, 8, 16, 0x29, 0x32, 8, 16, k);
}

/* FUN_08a47d8c: a time line down the rows (rp_parts 0x79, 2 x 0x4D) in a colour. */
static void draw_line(int x, uint32_t abgr)
{
    sprite_tint(picture_load(BS_PARTS), x, TL_Y + 7, 2, 0x4D, 0x79, 0, 2, 0x4D, abgr);
}

static void draw_timeline(int a)
{
    draw_frame(a);
    float frac = g.view - floorf(g.view);
    int x0 = TL_X - (int)(frac * 11.0f) + 0x10, first = (int)g.view - 1;
    sceGuScissor(0x14, 0x15, 0x1C6, 0x5D);
    for (int row = 0; row < 6; row++) {
        int oke = row_oke(row);
        if (oke >= 0)
            draw_cells(oke, first, x0, TL_Y + 6 + row * ROW_H, a);
    }
    draw_scale(x0, TL_Y + 6 + 6 * ROW_H, a);
    for (int row = 0; row < 6; row++) {
        int oke = row_oke(row);
        if (oke >= 0)
            draw_events(oke, first, x0, TL_Y + 6 + row * ROW_H, a);
    }
    draw_rects(x0, a);
    draw_selection(x0, a);
    sceGuScissor(0, 0, 480, 272);
    /* FUN_08a47ce8: the blue line and its marker at the cursor; FUN_08a47e28: the
     * red line where the preview is in the frame */
    float rel = ease_value(&g.cur_x) - g.view;
    int bx = TL_X + (int)(rel * 11.0f) + 0x10;
    draw_line(bx, (uint32_t)a << 24 | 0xD68069u);
    sprite(picture_load(BS_PARTS), bx - 0x10 + 0xB, TL_Y + 0x54, 12, 8, 0x74, 0x4F, 12, 8, a);
    uint32_t *c = current();
    if (c)
        draw_line(TL_X + (int)(((float)replay_cam_start(g.r, c) + g.play - g.view) * 11.0f) + 0x10,
                  (uint32_t)a << 24 | 0x6980D6u);
    draw_row_box(a);
}

/* FUN_08a43cd0: the filmed OKE's number and name. */
static void draw_name(int a)
{
    Picture *frm = picture_load(BS_FRM1), *parts = picture_load(BS_PARTS);
    sprite(frm, NAME_X, NAME_Y, 8, 0x1A, 0, 0, 8, 0x1A, a);
    sprite(frm, NAME_X + 0xBA, NAME_Y, 8, 0x1A, 0x58, 0, 8, 0x1A, a);
    sprite(frm, NAME_X + 8, NAME_Y, 0xB2, 0x1A, 8, 0, 8, 0x1A, a);
    uint32_t *c = current();
    if (!c)
        return;
    int oke = (int)CAM_ROW(*c), row = rect_row(c), u, v;
    sprite(parts, NAME_X + 6, NAME_Y + 4, 0x11, 0x11, row < 3 ? 0 : 0x12, 0x18, 0x11, 0x11, a);
    uv(T_NAME_NUM, row % 3, &u, &v);
    sprite(parts, NAME_X + 9, NAME_Y + 6, 8, 10, u, v, 8, 10, a);
    char name[32];
    replay_oke_name(g.r, oke, name, sizeof name);
    if (!name[0] && oke < g.r->count && g.r->member[oke] < SETUP_TEAM_MAX)
        snprintf(name, sizeof name, "%s", g.r->setup.oke[g.r->side[oke]][g.r->member[oke]].label);
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF808080u, 0); /* FUN_08a43c00 */
    ui_text(name, &st, NAME_X + 0x18, NAME_Y + 5, (float)a / 255.0f);
}

/* FUN_08a41f0c: the frame's settings, "label|value" rows in the CWndList. */
static void draw_settings(int a)
{
    ui_frame4(ui_part(0x9C), LIST_X, LIST_Y, LIST_W, LIST_H, 0x1F, 0x12, 8, 8);
    uint32_t *c = current();
    if (!c)
        return;
    TextStyle dark = text_style(0, 6, 12, 12, 0, 1, 0xFF404040u, 0);
    TextStyle white = text_style(0, 6, 12, 12, 0, 1, 0xFFFFFFFFu, 0);
    int n = setting_count(*c);
    for (int i = 0; i < n && i < 4; i++) {
        int y = LIST_Y + 4 + i * 13;
        bool sel = g.settings && i == g.list_row;
        if (sel)
            /* CWndList's cursor bar (FUN_0893ed2c): 0x3f3f3f, breathing while it has
             * the keys (FUN_0888f870) */
            ui_fill(LIST_X + 8, y - 1, LIST_W - 12, 14, ui_cursor_bar(&g.list_row, true, ui_game_color(8, a)));
        ui_text(replay_camera_setting_label(*c, i), sel ? &white : &dark, LIST_X + 14, y, (float)a / 255.0f);
        ui_text(replay_camera_setting_value(*c, i), sel ? &white : &dark, LIST_X + 94, y, (float)a / 255.0f);
    }
}

/* FUN_08a555fc: the stage through the preview's camera in (0xC6, 0x78, 0x116, 0x54),
 * each standing OKE as a box (rp_oke_friend / rp_oke_enemy, sized by body, FUN_08a56c20),
 * then its team flag and member number over it (bs_mark1 / bs_font0, FUN_08a562c4). */
#define VIEW_X 0xC6
#define VIEW_Y 0x78
#define VIEW_W 0x116
#define VIEW_H 0x54

static Gmo *g_marker[2]; /* rp_oke_enemy, rp_oke_friend (0x08c85820) */

static void preview_models(void *user)
{
    (void)user;
    if (!g_marker[0]) {
        g_marker[0] = gmo_load("parts/bs/rp_oke_enemy.gmo");
        g_marker[1] = gmo_load("parts/bs/rp_oke_friend.gmo");
    }
    const BattleCamWorld *w = &g.pv_world;
    for (int i = 0; i < BCAM_OKES; i++) {
        const BattleCamOke *o = &w->oke[i];
        if (!o->present || !o->alive)
            continue;
        const Gmo *m = g_marker[o->team == 0 ? 1 : 0];
        if (!m)
            continue;
        int body = body_of(i);
        uint32_t sc = MARK_SCALE + 12u * (uint32_t)body;
        ScePspFVector3 pos = {o->pos[0], o->pos[1] + game_float(MARK_DROP + 4u * (uint32_t)body, -3.0f), o->pos[2]};
        ScePspFVector3 scale = {game_float(sc, 3.0f), game_float(sc + 4, 3.0f), game_float(sc + 8, 3.0f)};
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumTranslate(&pos);
        sceGumRotateY(atan2f(o->fwd[0], o->fwd[2]));
        sceGumScale(&scale);
        gmo_draw(m);
    }
}

/* The point's place in the preview, as FUN_08a562c4 works it out (in front of the eye
 * by more than 2, within 1.5 of the view's edges). */
static bool preview_project(const float eye[3], const float at[3], const float up[3], const float p[3], float *sx,
                            float *sy)
{
    float f[3], r[3], u[3], d[3];
    for (int k = 0; k < 3; k++) {
        f[k] = at[k] - eye[k];
        d[k] = p[k] - eye[k];
    }
    float n = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (n < 1e-6f)
        return false;
    for (int k = 0; k < 3; k++)
        f[k] /= n;
    r[0] = f[1] * up[2] - f[2] * up[1];
    r[1] = f[2] * up[0] - f[0] * up[2];
    r[2] = f[0] * up[1] - f[1] * up[0];
    n = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (n < 1e-6f)
        return false;
    for (int k = 0; k < 3; k++)
        r[k] /= n;
    u[0] = r[1] * f[2] - r[2] * f[1];
    u[1] = r[2] * f[0] - r[0] * f[2];
    u[2] = r[0] * f[1] - r[1] * f[0];
    float z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    if (z <= 2.0f)
        return false;
    float t = tanf(BCAM_FOV_DEG * 0.017453292f * 0.5f);
    float nx = (d[0] * r[0] + d[1] * r[1] + d[2] * r[2]) / (z * t * ((float)VIEW_W / (float)VIEW_H));
    float ny = (d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) / (z * t);
    if (nx < -1.5f || nx > 1.5f || ny < -1.5f || ny > 1.5f)
        return false;
    *sx = (nx + 1.0f) * 0.5f * (float)VIEW_W + 198.0f;
    *sy = (1.0f - ny) * 0.5f * (float)VIEW_H + 120.0f;
    return true;
}

static void draw_field_view(int a)
{
    if (!current() || g.state == ST_CLOSING)
        return;
    float eye[3], at[3], up[3];
    battle_camera_view(&g.pv, eye, at, up);
    battle_camera_pull_back(eye, at, BCAM_NEAR);
    battle_preview_draw(eye, at, up, VIEW_X, VIEW_Y, VIEW_W, VIEW_H, preview_models, NULL);
    Picture *flag = picture_load("parts/bs/bs_mark1.gim"), *font = picture_load("parts/bs/bs_font0.gim");
    int member[2] = {0, 0};
    for (int i = 0; i < BCAM_OKES; i++) {
        const BattleCamOke *o = &g.pv_world.oke[i];
        if (!o->present)
            continue;
        int team = o->team == 0 ? 0 : 1, m = member[team]++;
        if (!o->alive)
            continue;
        float p[3] = {o->pos[0], o->pos[1] + game_float(FLAG_RISE + 4u * (uint32_t)body_of(i), 2.5f), o->pos[2]};
        float sx, sy;
        if (!preview_project(eye, at, up, p, &sx, &sy))
            continue;
        int x = (int)sx, y = (int)sy;
        sceGuScissor(VIEW_X, VIEW_Y, VIEW_W, VIEW_H);
        sceGuEnable(GU_SCISSOR_TEST);
        if (flag) {
            picture_set_palette(flag, team == 0); /* palette 1 (blue) for an even team, as in battle (FUN_0890552c) */
            sprite_tint(flag, x - 7 + 1, y - 23 + 1, 13, 15, 0, 0, 13, 15, (uint32_t)a << 24);
            sprite(flag, x - 7, y - 23, 13, 15, 0, 0, 13, 15, a);
        }
        int du = game_short(FLAG_DIGIT_U + 2u * (uint32_t)(m < 3 ? m : 2), 8 + 8 * m);
        sprite(font, x - 4, y - 18, 7, 5, du, 10, 7, 5, a);
        sceGuScissor(0, 0, 480, 272);
        sceGuDisable(GU_SCISSOR_TEST);
    }
}

/* FUN_08a56130 / FUN_08a56228: the preview's frame and the glass over it. */
static void draw_preview(int a)
{
    /* FUN_08a555fc draws the frame first (FUN_08a56130), then the stage over its
     * inside, then the glass (FUN_08a56228) last. */
    Picture *frm = picture_load(BS_FRM3);
    sprite(frm, PREVIEW_X, PREVIEW_Y, 8, 0x5B, 0, 0, 8, 0x5B, a);
    sprite(frm, PREVIEW_X + 0x114, PREVIEW_Y, 8, 0x5B, 0x54, 0, 8, 0x5B, a);
    sprite(frm, PREVIEW_X + 8, PREVIEW_Y, 0x10C, 0x5B, 8, 0, 8, 0x5B, a);
    if (!current() || g.state == ST_CLOSING)
        return; /* the game skips the stage and the glass with no frame under the cursor */
    draw_field_view(a);
    Picture *glass = picture_load(BS_3DVW);
    if (glass)
        picture_draw(glass, PREVIEW_X, PREVIEW_Y, 0, BLEND_ALPHA, (uint32_t)a << 24 | 0xFFFFFFu, 0, 0);
}

void replay_camera_edit_draw(void)
{
    if (g.state == ST_CLOSED)
        return;
    int a = (int)(g.fade * 255.0f);
    if (a < 1)
        return;
    /* FUN_08a4c0bc: the menus' background */
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_ALPHA, (uint32_t)a << 24 | 0xFFFFFFu, 0, 0);
    MenuTitle title = {edit_string(0x5B), 4};
    menu_title_draw(&title, 1);
    draw_timeline(a);
    draw_name(a);
    draw_settings(a);
    draw_preview(a);
    TextStyle ks = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    int guide = g.settings ? 0x58 : current() ? 0x56 : 0x57;
    key_guide_draw(edit_string(guide), ui_part(0xE0), &ks, GUIDE_X, GUIDE_Y, (float)a / 255.0f);
    ui_help_draw(edit_string(g.help));
}
