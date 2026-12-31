/* Software Setup's parameter sub-menus. Hand-written from CSoftDesignMngr:
 *   SetupSubMenu FUN_08a8ddbc (the list of sub-menus, labels through 0x08C2E494),
 *     UpdateModeSubMenu FUN_08a854fc, its circle FUN_08a87894;
 *   the value window (mode 0x14) FUN_08a7e600, its confirm FUN_08a92db0, the windows
 *     FUN_08a8b290 (a list), FUN_08a8b56c (a list with only the first n usable), the
 *     dials with GetSubMenuMin / Max FUN_08a8a4b8 / FUN_08a8a7ac and their unit
 *     pictures (sd_tani0, rectangles at 0x08C40C60);
 *   mode 0x15 FUN_08a93f28 / FUN_08a87b10 (the number after "Value" or "Specify
 *     Altitude");
 *   the range editor (mode 0x17) FUN_08a87ea0 / FUN_08a87fc8 with its input
 *     FUN_08a9fa58, the direction / elevation editors (modes 0x18 / 0x19)
 *     FUN_08a88584 / FUN_08a88894 with FUN_08a99954 / FUN_08a9b490;
 *   the "no assign button" warning (mode 0x2E, CSoftString 0x18E).
 * The values' places in the chip and the editors' rules are in pgchip_edit.c. */
#include "oke_param.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_prompt.h"
#include "oke_parts.h"
#include "mouse.h"
#include "pad.h"
#include "psp_shim.h"
#include "pgchip_edit.h"
#include "savedata.h"
#include "picture.h"
#include "sound.h"
#include "soft_angle.h"
#include "ui.h"

#define ADDR(a) ((a) - 0x08804000u)
#define T_SOFT_STRING 0x00486BA0u /* CSoftString */
#define T_CHIP_NAME 0x00481100u
#define T_COUNTER_NAME 0x004810B8u
#define T_SUB_LABEL ADDR(0x08C2E494u)     /* sub-menu -> CSoftString */
#define T_UNIT ADDR(0x08C40C60u)          /* sd_tani0 rectangles: u8 u, v, w, h */
#define T_ABILITY ADDR(0x08C7B3B0u)       /* CEquipmentName: weapon abilities */
#define T_OKE_TYPE ADDR(0x08C8508Cu)      /* COkeName: Two Legged, ... */
#define T_CPU_CLASS ADDR(0x08BD5F68u)     /* FUN_088566ec: per CPU part */
#define T_WEAPON_OPTION ADDR(0x08C3560Cu) /* 0x39's 10 entries */
#define SOFT_STRINGS 0x2A3
#define PIC_UNIT "parts/soft/sd_tani0.gim" /* CSoftPicture 44 */
#define PART_BF_SWND2 0x99
#define PART_BF_MENB2 0x08 /* SetupSubMenu's CTopMenuWnd parts (as oke_soft.c's menu) */
#define PART_BF_MENL2 0x09
#define T_SOFT_PICTURE ADDR(0x08C8AAC8u) /* CSoftPicture's names, by the game's type */

/* ---- the game's text ---- */

static const char *ptr_string(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static const char *sstr(int id)
{
    const char *s = id >= 0 && id < SOFT_STRINGS ? ptr_string(T_SOFT_STRING, id) : NULL;
    return s ? s : "";
}

static int32_t rd32(uint32_t a)
{
    return (int32_t)gamedata_word(a, 0);
}

static const TextStyle *style(int size, uint32_t color)
{
    static TextStyle st[4];
    static int n;
    TextStyle *s = &st[n++ & 3];
    *s = text_style(0, size / 2, size, size, 0, 4, color, 0);
    return s;
}

/* ---- what each sub-menu's window is ---- */

/* A dial: GetSubMenuMin / Max and the step and unit its window is made with. */
typedef struct Dial {
    uint8_t sub;
    int32_t min, max;
    int step;
    int8_t unit; /* sd_tani0 rectangle, -1 none */
    int8_t shown; /* added for display (0x22's codes are stored one lower) */
} Dial;

static const Dial k_dials[] = {
    {0x0D, 1, 120, 1, 0x12, 0},   {0x0E, 5, 60, 1, 0x12, 0},   {0x12, 20, 100, 10, 8, 0},
    {0x16, 1, 16, 1, 9, 0},       {0x19, 1, 8, 1, 9, 0},       {0x1B, 1, 990, 1, 9, 0},
    {0x21, 1, 3, 1, 0x10, 0},     {0x22, -1, 41, 1, -1, 1},    {0x23, 0, 30, 1, 8, 0},
    {0x25, 0, 100, 1, 6, 0},      {0x26, 1, 99, 1, 6, 0},      {0x2A, 1, 300, 1, 0xB, 0},
    {0x2D, 1, 3, 1, 0x10, 0},     {0x35, -9999999, 9999999, 1, -1, 0},
    {0x3A, 0, 500, 1, 8, 0},      {0x3B, 0, 360, 1, 0x11, 0},  {0x42, -128, 127, 1, -1, 0},
    {0x48, 1, 5, 1, 0xB, 0},
};

static const Dial *find_dial(int sub)
{
    for (size_t i = 0; i < sizeof k_dials / sizeof k_dials[0]; i++)
        if (k_dials[i].sub == sub)
            return &k_dials[i];
    return NULL;
}

/* A list of CSoftString ids (FUN_08a8b290 / FUN_08a8b56c's text tables). */
typedef struct List {
    uint8_t sub, count;
    uint32_t table;
} List;

static const List k_lists[] = {
    {0x02, 2, 0x08C35634}, {0x09, 8, 0x08C352D0}, {0x0A, 2, 0x08C352D0}, {0x0B, 9, 0x08C352D0},
    {0x0C, 8, 0x08C352D0}, {0x0F, 4, 0x08C352F8}, {0x10, 2, 0x08C35308}, {0x11, 3, 0x08C35310},
    {0x13, 6, 0x08C3531C}, {0x14, 5, 0x08C35334}, {0x17, 3, 0x08C35348}, {0x18, 12, 0x08C3538C},
    {0x1A, 4, 0x08C35360}, {0x1C, 4, 0x08C3537C}, {0x1D, 4, 0x08C3537C}, {0x1E, 3, 0x08C3537C},
    {0x24, 3, 0x08C353BC}, {0x27, 21, 0x08C353C8}, {0x28, 21, 0x08C353C8}, {0x29, 12, 0x08C3541C},
    {0x2B, 2, 0x08C35458}, {0x2C, 2, 0x08C35468}, {0x2E, 2, 0x08C35470}, {0x2F, 6, 0x08C35478},
    {0x30, 4, 0x08C35490}, {0x34, 44, 0x08C354A0}, {0x37, 19, 0x08C3559C}, {0x38, 8, 0x08C355EC},
    {0x39, 10, 0x08C3560C}, {0x3C, 4, 0x08C3563C}, {0x3D, 8, 0x08C3564C}, {0x3E, 3, 0x08C3566C},
    {0x3F, 10, 0x08C35678}, {0x40, 5, 0x08C356A0}, {0x41, 2, 0x08C356B4}, {0x43, 7, 0x08C356BC},
    {0x44, 2, 0x08C356F0}, {0x45, 6, 0x08C356D8}, {0x46, 6, 0x08C356F8}, {0x47, 6, 0x08C35710},
    {0x49, 4, 0x08C3563C}, {0x4A, 3, 0x08C3544C}, {0x4B, 2, 0x08C35460}, {0x4C, 3, 0x08C35354},
};

static const List *find_list(int sub)
{
    for (size_t i = 0; i < sizeof k_lists / sizeof k_lists[0]; i++)
        if (k_lists[i].sub == sub)
            return &k_lists[i];
    return NULL;
}

/* ---- state ---- */

typedef enum {
    W_MENU,  /* mode 0x13 */
    W_LIST,  /* mode 0x14, a list */
    W_DIAL,  /* mode 0x14 / 0x15, a number */
    W_CHECK, /* mode 0x14, Assign Button's checklist */
    W_RANGE, /* mode 0x17 */
    W_ANGLE, /* modes 0x18 / 0x19 */
    W_WARN,  /* mode 0x2E */
} Window;

#define LIST_MAX 48
#define LIST_SHOWN 8 /* the lists' rows (LIST_ROWS) */

static struct {
    PgChipCommand chip;
    const SoftwareDataBase *sw;
    const OkeDataBase *card; /* its OKE stands in the direction view */
    int weapons, options, cpu_class;
    int subs[PGCHIP_SUB_ITEMS], count, cursor;
    Window win;
    int sub; /* the value window's sub-menu */
    /* list / checklist */
    int n, sel, top;
    bool usable[LIST_MAX];
    uint16_t mask;
    /* dial */
    const Dial *dial;
    int32_t value;
    int digit; /* the step's power of ten (a stand-in for the number pad) */
    int then;  /* mode 0x15: the sub-menu the dial is for, written with `then_value` */
    int then_sub, then_value;
    /* range / angle */
    uint8_t range[4];
    bool elevation;
    int angle, angle_step;
    float t;
    UiMenu menu;                      /* the sub-menus, a CTopMenuWnd */
    Tween hl[PGCHIP_SUB_ITEMS];       /* CPgChipInfoWnd's row highlights, per menu item */
    int hl_on;                        /* the item whose highlight is fading in, -1 none */
    int info_sub;                     /* the CInfoListWnd's sub-menu (+0x58), -1 none */
    int info_page;                    /* its page (+0xc4) */
    /* The windows' fades and slides (the CWnd CTimeValue members):
     *   open_fade: CPgChipRefWnd and CPgChipInfoWnd fade in over 1/6 s when the sub-menu
     *     opens (FUN_08a84270: FUN_08a1377c / FUN_08a03550, DAT_08c1f388 / DAT_08c1da24);
     *   win_slide / win_fade: a value window comes in from half its width to the right
     *     (1 -> 0 of w / 2) and fades in, both over 1/12 s (FUN_08a8e358: CListWnd
     *     FUN_0893c5d0 / FUN_0893c70c, DAT_08bfe660 / 664; CPopupMenu FUN_08bb66f4:
     *     FUN_08a6df74 / FUN_08a6e0b0, DAT_08c2bed8 / dc; CNumListWnd FUN_089e1624 /
     *     FUN_089e1760, DAT_08c13a10 / 14; mode 0x15 FUN_08a93f28 the same);
     *   info_fade: the CInfoListWnd fades in over 1/12 s (FUN_08a88ba4: FUN_08917230,
     *     DAT_08bf5938), also when the same list opens again;
     *   cur_row: CListWnd's cursor slides to its row over 1/6 s, 1/60 s when it goes
     *     round (FUN_0893cd14 -> FUN_0893e2ac, 0x3e2aaaab / 0x3c888889). */
    Tween open_fade, win_slide, win_fade, info_fade, cur_row;
} p;

#define WINDOW_OPEN_TIME (1.0f / 12.0f)
#define PANEL_FADE_TIME (1.0f / 6.0f)
#define CURSOR_MOVE_TIME (1.0f / 6.0f)
#define CURSOR_WRAP_TIME (1.0f / 60.0f)

/* Value lists' popup (draw_list): static so the port's mouse finds its rows by its
 * address. */
static UiPopup g_list_pop;

/* ---- the chip's parameters ---- */

static int type(void)
{
    return pgchip_type(&p.chip);
}

static int32_t get(int sub)
{
    int32_t v = 0;
    pgchip_param_get(&p.chip, sub, &v);
    return v;
}

static int label(int sub)
{
    return rd32(T_SUB_LABEL + 4u * (uint32_t)sub);
}

static void counter_name(int i, char *out, size_t n)
{
    char name[7] = {0};
    if (p.sw)
        memcpy(name, p.sw->counter_name[i], 6);
    const char *d = name[0] ? name : ptr_string(T_COUNTER_NAME, i);
    snprintf(out, n, "%s", d ? d : "");
}

/* The entries of a list window and their text. */
static int entry_count(int sub)
{
    switch (sub) {
    case 0x07: return 2;
    case 0x08: return type() == 0x1A || type() == 0x1C ? 3 : 2;
    case 0x15: return 17;
    case 0x1F: return 6;
    case 0x20: return 7;
    case 0x31: case 0x32: case 0x33: return 8;
    case 0x36: return 9;
    default: {
        const List *l = find_list(sub);
        return l ? l->count : 0;
    }
    }
}

static void entry_text(int sub, int i, char *out, size_t n)
{
    const char *s = NULL;
    switch (sub) {
    case 0x07: /* Halt / Passthrough; Wait (9) says Halt Until Changed */
        s = sstr(rd32(ADDR(type() == 0x09 ? 0x08C352C8u : 0x08C352C0u) + 4u * (uint32_t)i));
        break;
    case 0x08: s = sstr(rd32(ADDR(0x08C35370u) + 4u * (uint32_t)i)); break;
    case 0x15: /* FUN_08aa1644: the weapon abilities, then two of its own */
        s = i < 15 ? ptr_string(T_ABILITY, i) : sstr(0x179 + i - 15);
        break;
    case 0x1F: s = ptr_string(T_OKE_TYPE, i); break;
    case 0x20: s = i < 5 ? ptr_string(T_OKE_TYPE, i) : i == 5 ? sstr(0x178) : ptr_string(T_OKE_TYPE, 5); break;
    case 0x31: case 0x32: case 0x33: counter_name(i, out, n); return;
    case 0x36:
        if (i < 8) {
            counter_name(i, out, n);
            return;
        }
        s = sstr(0x132); /* Value */
        break;
    default: {
        const List *l = find_list(sub);
        if (l && i >= 0 && i < l->count)
            s = sstr(rd32(ADDR(l->table) + 4u * (uint32_t)i));
    }
    }
    if (sub == 0x3F && s) /* the port's keyboard prompts: "○ button" -> "Z key" (key_prompt.h) */
        s = key_prompt_text_raw(s);
    snprintf(out, n, "%s", s ? s : "");
}

/* FUN_08a8b56c's usable entries: the body's weapons / options, a CPU of class 3 for
 * the sub-programs; 0x39 (FUN_08aa2640) both. */
static bool entry_usable(int sub, int i)
{
    switch (sub) {
    case 0x13: case 0x45: return i < p.weapons + 1;
    case 0x1A: return i < p.options;
    case 0x2C: return p.cpu_class == 3;
    case 0x43: return i < p.weapons;
    case 0x39: return i < 6 ? i <= p.weapons : i - 6 < p.options;
    default: return true;
    }
}

/* ---- CInfoListWnd: what the card has, beside a value window ----
 * FUN_08a88ba4, as mode 0x14 opens a value window (FUN_08a7b418): for some sub-menus
 * a CInfoListWnd (+0x7e0) at the top right lists what the numbers stand for on this
 * OKE. Each is made by its own function, all a CInfoListWnd (Create FUN_0891820c) at
 * x 0x1E3 - 0xC2, y 0, 0xC2 wide, parts 0xCF-0xD3, rows numbered:
 *   0x11 (FUN_08a8ce1c): the body's attacks (COkeName FUN_089f35ac, 0x08c84ed0,
 *        3 a body; the first empty one ends them), 3 rows;
 *   0x13 / 0x43 / 0x45, not for chip 0x18 (FUN_08a8d130): the weapons fitted
 *        (FUN_089ed2dc, names FUN_088d8c0c) as far as the body's weapon slots go, 5 rows;
 *   0x1A (FUN_08a8d410): the options (FUN_089ed4a4, FUN_088d8c68), 4 rows;
 *   0x22 (FUN_08a8d6f0): 0 "Cancel Lock-On" (CSoftString 0x17C), 1-0x25 the bodies
 *        (owned ones by name, FUN_0889ec28: stock 2), then the 5 body types, 5 a page;
 *   0x39 (FUN_08a96bb8): the weapons, then (if chip 0x2D is offered, FUN_0889ecdc) the
 *        options numbered 1-4, 5 a page.
 * Rows past what the body has say "----" (CSoftString 0x17B). Opening the same
 * sub-menu's window again keeps the page. */
#define INFO_MAX 0x2B

static Picture *soft_picture(int type);

typedef struct {
    int number;
    const char *text;
} InfoRow;

static const char *info_dash(void)
{
    return sstr(0x17B);
}

static int info_rows(int sub, InfoRow *rows, int *per_page)
{
    const OkeDataBase *card = p.card;
    int n = 0;
    if (!card)
        return 0;
    switch (sub) {
    case 0x11: {
        int body = hw_get(card, HW_BODY), have = 0;
        while (have < 3 && body >= 0 && body < OKE_BODIES) {
            const char *a = ptr_string(ADDR(0x08C84ED0u), body * 3 + have);
            if (!a || !*a)
                break;
            rows[have].number = have + 1;
            rows[have].text = a;
            have++;
        }
        for (n = have; n < 3; n++)
            rows[n] = (InfoRow){n + 1, info_dash()};
        *per_page = 3;
        return 3;
    }
    case 0x13: case 0x43: case 0x45:
        if (type() == 0x18)
            return 0;
        /* fall through */
    case 0x39: {
        for (n = 0; n < 5; n++) {
            const char *w = n < p.weapons ? oke_weapon_name(hw_get(card, HW_WEAPON + 4 * n)) : NULL;
            rows[n] = (InfoRow){n + 1, n < p.weapons && w ? w : info_dash()};
        }
        *per_page = 5;
        if (sub != 0x39 || !savedata_chip_unlocked(0x2D))
            return 5;
        for (int i = 0; i < 4; i++) {
            const char *o = i < p.options ? oke_option_name(hw_get(card, HW_OPTION + 4 * i)) : NULL;
            rows[n++] = (InfoRow){i + 1, i < p.options && o ? o : info_dash()};
        }
        return n;
    }
    case 0x1A:
        for (n = 0; n < 4; n++) {
            const char *o = n < p.options ? oke_option_name(hw_get(card, HW_OPTION + 4 * n)) : NULL;
            rows[n] = (InfoRow){n + 1, n < p.options && o ? o : info_dash()};
        }
        *per_page = 4;
        return 4;
    case 0x22:
        rows[n++] = (InfoRow){0, sstr(0x17C)};
        for (int b = 0; b < OKE_BODIES; b++, n++) {
            bool owned = savedata_unlock_all || savedata_stock(STOCK_BODY, b) == 2;
            const char *name = owned ? oke_body_name(b) : NULL;
            rows[n] = (InfoRow){n, name ? name : info_dash()};
        }
        for (int t = 0; t < 5; t++, n++) {
            const char *name = oke_body_type_name(t);
            rows[n] = (InfoRow){n, name ? name : ""};
        }
        *per_page = 5;
        return n;
    default:
        return 0;
    }
}

/* The sub-menu whose CInfoListWnd shows now, -1 none: while its value window (a
 * list or mode 0x14's number) is open. */
static int info_shown(void)
{
    if (p.win == W_LIST || (p.win == W_DIAL && p.then_sub < 0))
        return p.info_sub;
    return -1;
}

/* FUN_08a88ba4: a value window opens for `sub`. */
static void info_open(int sub)
{
    InfoRow rows[INFO_MAX];
    int per = 1;
    tween_start(&p.info_fade, 0.0f, 1.0f, WINDOW_OPEN_TIME);
    if (sub == p.info_sub && sub >= 0)
        return; /* the same window again, at its page */
    p.info_sub = info_rows(sub, rows, &per) > 0 ? sub : -1;
    p.info_page = 0;
}

/* FUN_089175e0: with more than one page, L and R turn them; held, they stop at the
 * ends, a fresh press there goes round. */
static void info_update(void)
{
    int sub = info_shown();
    if (sub < 0)
        return;
    InfoRow rows[INFO_MAX];
    int per = 1, n = info_rows(sub, rows, &per), pages = (n + per - 1) / per;
    if (pages < 2)
        return;
    if (pad_repeat(PSP_CTRL_LTRIGGER)) {
        if (p.info_page > 0)
            p.info_page--;
        else if (pad_pressed(PSP_CTRL_LTRIGGER))
            p.info_page = pages - 1;
    } else if (pad_repeat(PSP_CTRL_RTRIGGER)) {
        if (p.info_page < pages - 1)
            p.info_page++;
        else if (pad_pressed(PSP_CTRL_RTRIGGER))
            p.info_page = 0;
    }
}

/* CInfoListWnd's draw: the frame (FUN_08ab31cc), the page (CPageWnd FUN_08917c80)
 * and the arrows (FUN_08918588). A page sits at (8, 6), 0x10 narrower, or with more
 * than one page at (0xD, 6), 0x1A narrower, between sd_cnt's arrows (9 x 0xF, u 0
 * left at x + 3 and u 10 right at the right edge - 0xD, halfway down less 7). Rows
 * are the style's height or 0x14 if more, 2 apart (0x16 for this style: 8 / 0xE wide,
 * 0x10 high, colour 8, FUN_08b168e0). A row (FUN_08917e54): sd_wifrm, its number
 * (% 100) in sd_num3's 8 x 0xB digits at y + 4 (x + 5, or x + 1 and x + 8 for two),
 * the text at (0x16, (0x14 - 0x10) / 2 - 1). It fades in over 1/12 s (FUN_08917230,
 * p.info_fade, applied by param_draw). */
static void draw_info_list(void)
{
    int sub = info_shown();
    if (sub < 0)
        return;
    InfoRow rows[INFO_MAX];
    int per = 1, n = info_rows(sub, rows, &per);
    if (n <= 0)
        return;
    int pages = (n + per - 1) / per;
    if (p.info_page >= pages)
        p.info_page = pages - 1;
    TextStyle st = text_style(0, 8, 0xE, 0x10, 0, 4, ui_game_color(8, 255), 0);
    int line = st.height > 0x14 ? st.height : 0x14;
    int w = 0xC2, h = per * (line + 2) - 2 + 0xE, x = 0x1E3 - w, y = 0;
    ui_five_piece(0xCF, x, y, w, h);
    bool multi = pages > 1;
    int px = x + (multi ? 0xD : 8), py = y + 6;
    Picture *arrows = soft_picture(0x2F), *frame = soft_picture(0x35), *digits = soft_picture(0x13);
    if (multi && arrows) {
        int ay = y + (h - 0xE) / 2;
        if (p.info_page > 0)
            picture_draw_rect(arrows, x + 3, ay, 0, 0, 0, 9, 0xF, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        if (p.info_page < pages - 1)
            picture_draw_rect(arrows, x + w - 0xD, ay, 0, 10, 0, 9, 0xF, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    int box_y = 0, text_y = (0x14 - st.height) / 2 - 1;
    if (st.height >= 0x14) {
        box_y = (st.height - 0x14) / 2;
        text_y = -1;
    }
    for (int r = 0; r < per; r++) {
        int i = p.info_page * per + r;
        if (i >= n)
            break;
        int ry = py + r * (line + 2);
        if (frame)
            picture_draw(frame, px, ry + box_y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        int num = rows[i].number > 0 ? rows[i].number % 100 : 0;
        if (digits) {
            int dy = ry + box_y + 4;
            if (num < 10)
                picture_draw_rect(digits, px + 5, dy, 0, num * 8, 0, 8, 0xB, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
            else {
                picture_draw_rect(digits, px + 1, dy, 0, num / 10 * 8, 0, 8, 0xB, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
                picture_draw_rect(digits, px + 8, dy, 0, num % 10 * 8, 0, 8, 0xB, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
            }
        }
        if (rows[i].text)
            ui_text(rows[i].text, &st, px + 0x16, ry + text_y, 1.0f);
    }
}

/* The value as the reference panel and the dials show it. */
static void value_text(int sub, char *out, size_t n)
{
    if (sub == PGCHIP_SUB_DIRECTION || sub == PGCHIP_SUB_ELEVATION) {
        int a = 0;
        pgchip_angle_get(&p.chip, sub == PGCHIP_SUB_ELEVATION, &a);
        snprintf(out, n, "%d.%02d", a / 100, (a < 0 ? -a : a) % 100);
        return;
    }
    if (sub == PGCHIP_SUB_POLAR || sub == PGCHIP_SUB_CARTESIAN) {
        out[0] = 0;
        return;
    }
    int32_t v = get(sub);
    if (sub == 0x3F) { /* the buttons, by name */
        out[0] = 0;
        for (int i = 0; i < 10; i++)
            if (v >> i & 1) {
                char e[32];
                entry_text(sub, i, e, sizeof e);
                size_t l = strlen(out);
                snprintf(out + l, n - l, "%s%s", l ? ", " : "", e);
            }
        return;
    }
    const Dial *d = find_dial(sub);
    if (d) {
        snprintf(out, n, "%d", (int)(v + d->shown));
        return;
    }
    entry_text(sub, v, out, n);
    int then = sub == 0x36 && v == 8 ? 0x35 : sub == 0x4C && v == 2 ? 0x12 : -1; /* mode 0x15's number */
    if (then >= 0) {
        size_t l = strlen(out);
        snprintf(out + l, n - l, " %d", (int)get(then));
    }
}

/* ---- opening ---- */

bool param_has(int type)
{
    int subs[PGCHIP_SUB_ITEMS];
    return pgchip_sub_menus(type, subs) > 0;
}

void param_open(const PgChipCommand *chip, const SoftwareDataBase *sw, const OkeDataBase *card)
{
    memset(&p, 0, sizeof p);
    p.chip = *chip;
    p.sw = sw;
    p.card = card;
    if (card) {
        int body = hw_get(card, HW_BODY), cpu = oke_cpu_part(card);
        p.weapons = body_weapons(body);
        p.options = body_options(body);
        p.cpu_class = cpu >= 0 && cpu < 8 ? rd32(T_CPU_CLASS + 4u * (uint32_t)cpu) : 0;
    }
    p.count = pgchip_sub_menus(type(), p.subs);
    p.win = W_MENU;
    /* SetupSubMenu (FUN_08a8ddbc): a CTopMenuWnd of parts 8 / 9 at (0, the title band
     * + 4), items 0x18 - 5 apart, text (0, 6, 12, 12) */
    ui_menu_init(&p.menu, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int i = 0; i < p.count; i++)
        ui_menu_add(&p.menu, sstr(label(p.subs[i])), p.subs[i], -1, PART_BF_MENB2, PART_BF_MENL2);
    ui_menu_open(&p.menu);
    tween_start(&p.open_fade, 0.0f, 1.0f, PANEL_FADE_TIME);
    p.hl_on = -1;
    p.info_sub = -1;
    p.info_page = 0;
    SDL_Log("[soft] %s: %d sub-menus", ptr_string(T_CHIP_NAME, type()), p.count);
}

const PgChipCommand *param_chip(void)
{
    return &p.chip;
}

/* A value window opens: from half its width to the right, faded out. */
static void window_open(void)
{
    tween_start(&p.win_slide, 1.0f, 0.0f, WINDOW_OPEN_TIME);
    tween_start(&p.win_fade, 0.0f, 1.0f, WINDOW_OPEN_TIME);
}

static void open_list(int sub, int cur)
{
    p.win = W_LIST;
    window_open();
    p.sub = sub;
    info_open(sub);
    p.n = entry_count(sub);
    if (p.n > LIST_MAX)
        p.n = LIST_MAX;
    for (int i = 0; i < p.n; i++)
        p.usable[i] = entry_usable(sub, i);
    p.sel = cur >= 0 && cur < p.n ? cur : 0;
    p.top = p.sel >= LIST_SHOWN ? p.sel - LIST_SHOWN + 1 : 0;
    tween_start(&p.cur_row, (float)(p.sel - p.top), (float)(p.sel - p.top), 0.0f);
}

static void open_dial(const Dial *d, int32_t v, int then_sub, int then_value)
{
    p.win = W_DIAL;
    window_open();
    p.dial = d;
    p.value = v < d->min ? d->min : v > d->max ? d->max : v;
    p.digit = 0;
    p.then_sub = then_sub;
    p.then_value = then_value;
    if (then_sub < 0) /* mode 0x14; mode 0x15 (FUN_08a7b5a4) makes none */
        info_open(d->sub);
}

/* FUN_08a87894: circle on a sub-menu item. */
static void choose(void)
{
    int sub = p.subs[p.cursor];
    if (sub == PGCHIP_SUB_CONFIRM)
        return; /* handled by the caller */
    if (sub == PGCHIP_SUB_POLAR || sub == PGCHIP_SUB_CARTESIAN) {
        memcpy(p.range, p.chip.b + 2, 4);
        pgchip_range_set_shape(p.range, sub == PGCHIP_SUB_CARTESIAN);
        p.win = W_RANGE;
        soft_range_open(p.range);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    if (sub == PGCHIP_SUB_DIRECTION || sub == PGCHIP_SUB_ELEVATION) {
        p.elevation = sub == PGCHIP_SUB_ELEVATION;
        pgchip_angle_get(&p.chip, p.elevation, &p.angle);
        p.angle_step = pgchip_angle_step(&p.chip);
        p.win = W_ANGLE;
        soft_angle_open(p.elevation);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    if (sub == PGCHIP_SUB_PROCESSING && (type() == 0x1E || type() == 0x1F) && !(p.chip.b[4] | p.chip.b[5])) {
        sound_se(SE_ERROR, 1.0f); /* an endless move / turn always passes through */
        return;
    }
    p.sub = sub;
    const Dial *d = find_dial(sub);
    if (d)
        open_dial(d, get(sub) + d->shown, -1, 0);
    else if (sub == 0x3F) {
        p.win = W_CHECK;
        window_open();
        p.n = 10;
        p.sel = 0;
        p.top = 0;
        p.mask = (uint16_t)get(sub);
        info_open(sub);
    } else
        open_list(sub, get(sub));
    sound_se(SE_DECIDE, 1.0f);
}

/* ---- input ---- */

static int wrap_index(int i, int n)
{
    return (i % n + n) % n;
}

static void update_menu(void)
{
    int old = p.cursor, hit;
    if ((mouse_click(&p.menu, &hit) || mouse_hover(&p.menu, &hit)) && hit < p.count)
        p.cursor = hit; /* the port's mouse */
    else if (pad_repeat(PSP_CTRL_UP))
        p.cursor = wrap_index(p.cursor - 1, p.count);
    else if (pad_repeat(PSP_CTRL_DOWN))
        p.cursor = wrap_index(p.cursor + 1, p.count);
    else if (pad_pressed(PSP_CTRL_LEFT) && p.cursor != p.count - 1) /* to Confirm */
        p.cursor = p.count - 1;
    if (p.cursor != old)
        sound_se(SE_CURSOR, 1.0f);
}

static void back_to_menu(int se)
{
    p.win = W_MENU;
    sound_se(se, 1.0f);
}

/* FUN_08a92db0: the list's choice. */
static void list_chosen(void)
{
    int sub = p.sub, v = p.sel;
    if (sub == PGCHIP_SUB_RANGE) { /* the shape, then the range itself */
        memcpy(p.range, p.chip.b + 2, 4);
        pgchip_range_set_shape(p.range, v);
        p.win = W_RANGE;
        soft_range_open(p.range);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    if (sub == 0x36 && v == 8) { /* Value: a number for 0x35 */
        open_dial(find_dial(0x35), get(0x35), 0x36, 8);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    if (sub == 0x4C && v == 2) { /* Specify Altitude: a number for 0x12 */
        open_dial(find_dial(0x12), get(0x12), 0x4C, 2);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    pgchip_param_set(&p.chip, sub, v);
    back_to_menu(SE_DECIDE);
}

static void update_list(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        back_to_menu(SE_CANCEL);
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        if (p.win == W_CHECK) {
            pgchip_param_set(&p.chip, p.sub, p.mask);
            back_to_menu(SE_DECIDE);
        } else if (p.usable[p.sel])
            list_chosen();
        else
            sound_se(SE_ERROR, 1.0f);
        return;
    }
    if (p.win == W_CHECK && pad_pressed(PSP_CTRL_TRIANGLE)) {
        p.mask ^= (uint16_t)(1u << p.sel);
        sound_se(p.mask >> p.sel & 1 ? SE_DECIDE : 0xE, 1.0f);
        return;
    }
    if (p.win == W_LIST && p.sub == 0x47 && pad_pressed(PSP_CTRL_TRIANGLE)) {
        int se = pgchip_alert_se(p.sel); /* FUN_08a7e600 -> FUN_08ae329c */
        SDL_Log("[soft] alert sound %d: effect %d", p.sel + 1, se);
        if (se >= 0)
            sound_se(se, 1.0f);
        return;
    }
    int old = p.sel, hit, dir = 0;
    /* the port's mouse: point at a row; a click picks it (circle), or in Assign
     * Button's checklist ticks it (triangle) */
    if (p.win == W_CHECK && mouse_take(&g_list_pop, &hit) && hit < p.n) {
        p.sel = hit;
        p.mask ^= (uint16_t)(1u << p.sel);
        sound_se(p.mask >> p.sel & 1 ? SE_DECIDE : 0xE, 1.0f);
        return;
    }
    if ((mouse_click(&g_list_pop, &hit) || mouse_hover(&g_list_pop, &hit)) && hit < p.n)
        p.sel = hit;
    else if (pad_repeat(PSP_CTRL_UP)) {
        /* CListWnd (FUN_0893cd14) and Assign Button's CPopupMenu (FUN_08a700c0):
         * held stops at the ends, a fresh press goes round */
        dir = -1;
        if (p.sel > 0)
            p.sel--;
        else if (pad_trigger(PSP_CTRL_UP))
            p.sel = p.n - 1;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        dir = 1;
        if (p.sel < p.n - 1)
            p.sel++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            p.sel = 0;
    }
    if (p.sel != old) {
        sound_se(SE_CURSOR, 1.0f);
        if (p.sel < p.top)
            p.top = p.sel;
        if (p.sel >= p.top + LIST_SHOWN)
            p.top = p.sel - LIST_SHOWN + 1;
        tween_start(&p.cur_row, tween_value(&p.cur_row), (float)(p.sel - p.top),
                    param_cursor_move_time(old, p.sel, dir));
    }
}

/* FUN_0893cd14 (CListWnd) and FUN_08a700c0 -> FUN_08a6fa7c (Assign Button's
 * CPopupMenu): a step moves the cursor over 1/6 s, going round over 1/60 s. */
float param_cursor_move_time(int old, int sel, int dir)
{
    bool wrapped = (dir > 0 && sel < old) || (dir < 0 && sel > old);
    return wrapped ? CURSOR_WRAP_TIME : CURSOR_MOVE_TIME;
}

static int pow10i(int e)
{
    int v = 1;
    while (e-- > 0)
        v *= 10;
    return v;
}

/* CNumListWnd: up / down by the step; a fresh press past an end goes round, a held
 * one stops there. Left / right pick the digit: a stand-in for the number pad
 * (mode 0x16) that triangle opens in the game. */
static void update_dial(void)
{
    const Dial *d = p.dial;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        back_to_menu(SE_CANCEL);
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        if (p.then_sub >= 0) { /* mode 0x15: both values */
            pgchip_param_set(&p.chip, d->sub, p.value);
            pgchip_param_set(&p.chip, p.then_sub, p.then_value);
        } else
            pgchip_param_set(&p.chip, d->sub, p.value - d->shown);
        back_to_menu(SE_DECIDE);
        return;
    }
    int span = d->max - d->min, digits = 0;
    while (pow10i(digits + 1) * d->step <= span && digits < 7)
        digits++;
    if (pad_repeat(PSP_CTRL_LEFT) && p.digit < digits) {
        p.digit++;
        sound_se(SE_CURSOR, 1.0f);
    } else if (pad_repeat(PSP_CTRL_RIGHT) && p.digit > 0) {
        p.digit--;
        sound_se(SE_CURSOR, 1.0f);
    }
    int dir = 0;
    bool fresh = false;
    if (pad_repeat(PSP_CTRL_UP)) {
        dir = 1;
        fresh = pad_trigger(PSP_CTRL_UP);
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        dir = -1;
        fresh = pad_trigger(PSP_CTRL_DOWN);
    }
    if (!dir)
        return;
    int32_t lo = d->min + d->shown, hi = d->max + d->shown, old = p.value;
    int64_t v = (int64_t)p.value + (int64_t)dir * d->step * pow10i(p.digit);
    if (v > hi)
        v = fresh && p.value == hi ? lo : hi;
    else if (v < lo)
        v = fresh && p.value == lo ? hi : lo;
    p.value = (int32_t)v;
    if (p.value != old)
        sound_se(0x10, 1.0f);
}

/* FUN_08a9fa58 (the rules in pgchip_range_edit): circle keeps it (FUN_08a87fc8). */
static void update_range(float dt)
{
    soft_angle_input(dt);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        back_to_menu(SE_CANCEL);
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        memcpy(p.chip.b + 2, p.range, 4);
        back_to_menu(SE_DECIDE);
        return;
    }
    if (pad_pressed(PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER))
        sound_se(0x11, 1.0f);
    int dx = 0, dy = 0;
    if (pad_repeat(PSP_CTRL_LEFT))
        dx--;
    if (pad_repeat(PSP_CTRL_RIGHT))
        dx++;
    if (pad_repeat(PSP_CTRL_UP))
        dy++;
    if (pad_repeat(PSP_CTRL_DOWN))
        dy--;
    if ((dx || dy) && pgchip_range_edit(p.range, dx, dy, pad_held(PSP_CTRL_RTRIGGER), pad_held(PSP_CTRL_LTRIGGER)))
        sound_se(0x10, 1.0f);
}

static void update_angle(float dt)
{
    if (!p.elevation)
        soft_angle_input(dt);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        back_to_menu(SE_CANCEL);
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) { /* FUN_08a88698 / FUN_08a889a8 */
        pgchip_angle_set(&p.chip, p.elevation, p.angle);
        back_to_menu(SE_DECIDE);
        return;
    }
    int old = p.angle;
    if (!p.elevation) {
        int d = (pad_repeat(PSP_CTRL_RIGHT) ? 1 : 0) - (pad_repeat(PSP_CTRL_LEFT) ? 1 : 0);
        if (d)
            p.angle = pgchip_angle_edit(p.angle, false, p.angle_step, d, false, pad_held(PSP_CTRL_LTRIGGER));
        if (pad_pressed(PSP_CTRL_LTRIGGER))
            sound_se(0x11, 1.0f);
    } else {
        int fresh = (pad_trigger(PSP_CTRL_UP) ? 1 : 0) - (pad_trigger(PSP_CTRL_DOWN) ? 1 : 0);
        int held = (pad_repeat(PSP_CTRL_UP) ? 1 : 0) - (pad_repeat(PSP_CTRL_DOWN) ? 1 : 0);
        if (fresh)
            p.angle = pgchip_angle_edit(p.angle, true, p.angle_step, fresh, true, false);
        else if (held)
            p.angle = pgchip_angle_edit(p.angle, true, p.angle_step, held, false, false);
    }
    if (p.angle != old)
        sound_se(0x10, 1.0f);
}

/* FUN_08a87e20: Button Input (0x1B) needs at least one button. */
static bool buttons_ok(void)
{
    return type() != 0x1B || (get(0x3F) & 0x3FF);
}

ParamResult param_update(float dt)
{
    p.t += dt;
    ui_menu_update(&p.menu, dt);
    p.menu.active = p.win == W_MENU; /* a window over it takes the keys */
    if (p.menu.cursor != p.cursor) {
        p.menu.cursor = p.cursor;
        p.menu.pulse_t = 0.0f;
    }
    /* FUN_08a06d44: the cursor's row fades in over DAT_08c1da28 (1/6 s), the others out */
    int on = p.cursor >= 0 && p.cursor < p.count ? p.cursor : -1;
    if (on != p.hl_on) {
        for (int i = 0; i < p.count; i++)
            if (i == on || i == p.hl_on)
                tween_start(&p.hl[i], tween_value(&p.hl[i]), i == on ? 1.0f : 0.0f, UI_TWEEN_TIME);
        p.hl_on = on;
    }
    for (int i = 0; i < p.count; i++)
        tween_step(&p.hl[i], dt);
    tween_step(&p.open_fade, dt);
    tween_step(&p.win_slide, dt);
    tween_step(&p.win_fade, dt);
    tween_step(&p.info_fade, dt);
    tween_step(&p.cur_row, dt);
    switch (p.win) {
    case W_MENU:
        if (pad_pressed(PSP_CTRL_CROSS)) {
            if (!buttons_ok()) {
                sound_se(SE_ERROR, 1.0f);
                p.win = W_WARN;
                return PARAM_OPEN;
            }
            sound_se(SE_CANCEL, 1.0f);
            return PARAM_CANCEL;
        }
        if (pad_pressed(PSP_CTRL_CIRCLE)) {
            if (p.subs[p.cursor] == PGCHIP_SUB_CONFIRM) {
                if (!buttons_ok()) {
                    sound_se(SE_ERROR, 1.0f);
                    p.win = W_WARN;
                    return PARAM_OPEN;
                }
                sound_se(0x11, 1.0f);
                return PARAM_CONFIRM;
            }
            choose();
            return PARAM_OPEN;
        }
        update_menu();
        break;
    case W_LIST:
    case W_CHECK: info_update(); update_list(); break;
    case W_DIAL: info_update(); update_dial(); break;
    case W_RANGE: update_range(dt); break;
    case W_ANGLE: update_angle(dt); break;
    case W_WARN: /* FUN_08a7fc04 */
        if (pad_pressed(PSP_CTRL_CIRCLE | PSP_CTRL_CROSS))
            back_to_menu(SE_CANCEL);
        break;
    }
    return PARAM_OPEN;
}

/* ---- drawing ---- */

#define MENU_Y (0x18 + 4) /* the sub-menu (p.menu) */
#define MENU_PITCH (24 - 5)

static void draw_unit(int unit, int x, int y)
{
    static Picture *pic;
    static bool tried;
    if (!tried) {
        tried = true;
        pic = picture_load(PIC_UNIT);
    }
    if (!pic || unit < 0 || unit >= 0x17)
        return;
    uint32_t r = gamedata_word(T_UNIT + 4u * (uint32_t)unit, 0);
    int u = r & 0xFF, v = r >> 8 & 0xFF, w = r >> 16 & 0xFF, h = r >> 24 & 0xFF;
    picture_draw_ex(pic, x, y, 0, w, h, u, v, w, h, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

static void draw_menu(void)
{
    ui_menu_draw(&p.menu);
}

/* ---- CPgChipInfoWnd (Create FUN_08a06084, its CInfoWnd FUN_08a03984) ----
 * A CStripeWnd (parts 0xCF-0xD3) right of CPgChipRefWnd, out to x 0x1E8, 0x40 + 10
 * high. Inside it, 6 pixels in, the chip's values sit in up to 2 columns of 4 rows
 * (FUN_08a063f0): with 5 or more, the first half in the left column; the range and
 * angle sub-menus (2-6) take the left column for a picture and the rest go right.
 * Confirm (0) and Preview (1) are left out. */

#define REF_W (0x40 + 0x12) /* CPgChipRefWnd: the chip's size (FUN_08a0bd64 / 6c) + 0x12, + 10 */
#define REF_H (0x40 + 10)
#define REF_X (-4) /* CPgChipRefWnd::Create (FUN_08a13b08) puts it 4 left of the screen */
#define INFO_X (REF_X + REF_W)
#define INFO_W (0x1E8 - INFO_X)
#define INFO_IN 6

static Picture *soft_picture(int type)
{
    static Picture *cache[0x36];
    static bool tried[0x36];
    if (type < 0 || type >= 0x36)
        return NULL;
    if (!tried[type]) {
        tried[type] = true;
        const char *name = ptr_string(T_SOFT_PICTURE, type);
        if (name && *name) {
            char path[64];
            snprintf(path, sizeof path, "parts/soft/%s.gim", name);
            cache[type] = picture_load(path);
        }
    }
    return cache[type];
}

int param_reference_x(void)
{
    return REF_X;
}

int param_reference_y(void)
{
    return UI_HELP_Y - REF_H;
}

bool param_reference_shown(void)
{
    return p.win != W_RANGE && p.win != W_ANGLE && p.win != W_WARN;
}

/* FUN_08a03e58 / FUN_08a03eb4: the labels (0, 7, 13, 13) in colour 8, the values
 * (0, 6, 12, 13) in 0xFFB2916B. */
static TextStyle label_style(void)
{
    return text_style(0, 7, 13, 13, 0, 0, ui_game_color(8, 0xFF), 0);
}

static TextStyle value_style(void)
{
    return text_style(0, 6, 12, 13, 0, 0, 0xFFB2916B, 0);
}

/* sd_num2 (CSoftPicture 0x12): digits 10 x 11 at u = 10 d, '.' at u 100 (6 wide), '-'
 * at u 120; drawn on the baseline (FUN_08a053e4 / FUN_08a0550c / FUN_08a0584c). */
static void num_piece(int u, int w, int dw, int x, int base)
{
    Picture *pic = soft_picture(0x12);
    if (pic)
        picture_draw_ex(pic, x, base - 0xB, 0, dw, 0xB, u, 0, w, 0xB, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

/* FUN_08a05150: the digits 9 apart, then the unit 2 further on its baseline. */
static int draw_digits(int x, int base, int32_t v, int unit)
{
    if (v < 0)
        v = -v;
    char d[16];
    int n = snprintf(d, sizeof d, "%d", (int)v);
    for (int i = 0; i < n; i++, x += 9)
        num_piece((d[i] - '0') * 10, 10, 10, x, base);
    if (unit >= 0) {
        uint32_t r = gamedata_word(T_UNIT + 4u * (uint32_t)unit, 0);
        int h = r >> 24 & 0xFF;
        draw_unit(unit, x + 2, base - h);
        x += r >> 16 & 0xFF;
    }
    return x;
}

/* FUN_08a052ac: hundredths, "-" first, the point and the tenths / hundredths only when
 * they aren't 0. */
static void draw_hundredths(int x, int base, int32_t v)
{
    if (v < 0) {
        num_piece(120, 10, 10, x, base);
        x += 9;
        v = -v;
    }
    x = draw_digits(x, base, v / 100, -1);
    if (v % 100) {
        num_piece(100, 6, 6, x - 2, base);
        num_piece(v / 10 % 10 * 10, 10, 10, x + 5, base);
        x += 0xE;
        if (v % 10)
            num_piece(v % 10 * 10, 10, 10, x, base);
    }
}

/* The units FUN_08a09a30 puts after a number: -1 for a bare number, -2 for text. */
static int number_unit(int sub)
{
    switch (sub) {
    case 0x0D: case 0x0E: return 0x12;
    case 0x12: case 0x23: case 0x3A: return 8;
    case 0x16: case 0x19: case 0x1B: return 9;
    case 0x21: case 0x2D: return 0x10;
    case 0x25: case 0x26: return 6;
    case 0x2A: case 0x48: return 0xB;
    case 0x3B: return 0x11;
    case 0x22: case 0x37: case 0x3F: case 0x42: return -1;
    default: return -2;
    }
}

/* FUN_08a09a30: one value at (x, baseline). */
static void draw_value(int sub, int x, int base, int w)
{
    int32_t v = get(sub);
    if (sub == 0x35 || (sub == 0x36 && v == 8)) {
        draw_hundredths(x, base, sub == 0x35 ? v : get(0x35));
        return;
    }
    if (sub == 0x4C && p.chip.b[3] == 2) {
        draw_digits(x, base, get(0x12), 8);
        return;
    }
    int unit = number_unit(sub);
    if (unit >= -1) {
        if (sub == 0x22 || sub == 0x37)
            v++;
        if (sub == 0x42 && v < 0) { /* FUN_08a0521c: a 7-wide "-" */
            num_piece(120, 10, 7, x, base);
            x += 6;
        }
        draw_digits(x, base, v, unit);
        return;
    }
    char t[96];
    value_text(sub, t, sizeof t);
    TextStyle st = value_style();
    (void)w;
    ui_text(t, &st, x, base - st.height, 1.0f);
}

/* FUN_08a05a4c: the highlight, 15 high, white at 0.4 of `alpha`: clear at x, full from
 * 24 to 48, clear again at x + w. */
static void draw_highlight(int x, int y, int w, float alpha)
{
    typedef struct {
        uint32_t color;
        float x, y, z;
    } V;
    V *v = sceGuGetMemory(8 * (int)sizeof *v);
    if (!v)
        return;
    uint32_t on = (uint32_t)(alpha * 0.4f * 255.0f) << 24 | 0xFFFFFF, off = 0x00FFFFFF;
    float xs[4] = {(float)x, x + 24.0f, x + 48.0f, (float)(x + w)};
    uint32_t cs[4] = {off, on, on, off};
    for (int i = 0; i < 4; i++) {
        v[2 * i] = (V){cs[i], xs[i], (float)y, 0.0f};
        v[2 * i + 1] = (V){cs[i], xs[i], (float)(y + 15), 0.0f};
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 8, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
}

static bool is_picture_sub(int sub)
{
    return sub >= PGCHIP_SUB_RANGE && sub <= PGCHIP_SUB_ELEVATION;
}

static bool is_angle_sub(int sub)
{
    return sub == PGCHIP_SUB_DIRECTION || sub == PGCHIP_SUB_ELEVATION;
}

/* FUN_08a04788: (r sin a, -r cos a), a in whole degrees wrapped once into 0..360. */
static void polar(float r, int deg, float *x, float *y)
{
    if (deg < 0)
        deg += 360;
    else if (deg > 360)
        deg -= 360;
    float a = (float)deg * 0.017453292f;
    *x = r * SDL_sinf(a);
    *y = -(r * SDL_cosf(a));
}

/* The needle of FUN_08a070c4 / FUN_08a07a40: a strip 3 wide (1.5 each side) and 22.5
 * long from (cx, cy), both ends 0xFF417560 (DAT_08c1d918) at the window's alpha, added
 * to what is under it (sceGuBlendFunc(ADD, SRC_ALPHA, FIX 0xFFFFFFFF)). */
static void info_needle(float cx, float cy, int deg, float alpha)
{
    typedef struct {
        uint32_t color;
        float x, y, z;
    } V;
    V *v = sceGuGetMemory(4 * (int)sizeof *v);
    if (!v)
        return;
    float lx, ly, px, py;
    polar(22.5f, deg, &lx, &ly);
    polar(1.5f, deg + 90, &px, &py);
    uint32_t c = (uint32_t)(0xFF * alpha) << 24 | 0x417560;
    v[0] = (V){c, cx - px, cy - py, 0.0f};
    v[1] = (V){c, cx + lx - px, cy + ly - py, 0.0f};
    v[2] = (V){c, cx + px, cy + py, 0.0f};
    v[3] = (V){c, cx + lx + px, cy + ly + py, 0.0f};
    sceGuDisable(GU_TEXTURE_2D);
    sceGuBlendFunc(0, 2, 10, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, NULL, v);
    sceGuBlendFunc(0, 2, 3, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuEnable(GU_TEXTURE_2D);
}

/* FUN_08a04698: the direction and elevation pictures (sd_csys0 / sd_csys2, CSoftPicture
 * 0xB / 0xD, the second 8 pixels into the first) with their needles, then "Direct." and
 * "Elevat." (CSoftString 0xB / 0xC) on rows 0 and 1 right of them (FUN_08a03f88: the
 * pictures' widths - 8), the values after the wider label + 6 (FUN_08a04034 /
 * FUN_08a04e7c): whole degrees, a tenth when Move Reticle is in its 0.1-degree mode
 * (byte 2 = 1), then the degree mark (unit 0x11). A direction past 180 shows as
 * negative. Returns the labels' x. */
static int draw_angle_info(int ix, int iy, int base0, int base1, const int hl_item[2])
{
    Picture *dir_pic = soft_picture(0xB), *elev_pic = soft_picture(0xD);
    int dw = dir_pic ? picture_width(dir_pic) : 0x38, ew = elev_pic ? picture_width(elev_pic) : 0x20;
    int dir = 0, elev = 0;
    pgchip_angle_get(&p.chip, false, &dir);
    pgchip_angle_get(&p.chip, true, &elev);
    if (dir_pic)
        picture_draw(dir_pic, ix, iy, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    info_needle((float)ix + 23.5f, (float)iy + 23.5f + 1.0f, dir / 100, 1.0f);
    if (elev_pic)
        picture_draw(elev_pic, ix + dw - 8, iy, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    info_needle((float)(ix + dw - 8) + 1.5f, (float)iy + 23.5f + 1.0f, 90 - elev / 100, 1.0f);
    int lx = dw + ew - 8;
    TextStyle ls = label_style();
    const int base[2] = {base0, base1};
    for (int r = 0; r < 2; r++) {
        float a = hl_item[r] >= 0 ? tween_value(&p.hl[hl_item[r]]) : 0.0f;
        if (a > 0.0f)
            draw_highlight(ix + lx - 2, iy + base[r] - (13 + 15) / 2, (INFO_W - 2 * INFO_IN) / 2 - lx, a);
        ui_text(sstr(0xB + r), &ls, ix + lx, iy + base[r] - ls.height, 1.0f);
    }
    int vx = ix + lx + ui_text_width(sstr(0xB), &ls) + 0xC - 6;
    int tenths = type() == 0x2A && p.chip.b[2] == 1;
    const int32_t v[2] = {dir > 18000 ? dir - 36000 : dir, elev};
    for (int r = 0; r < 2; r++) {
        int x = vx, b = iy + base[r];
        int32_t a = v[r];
        if (a < 0) {
            num_piece(120, 10, 10, x, b); /* FUN_08a0584c */
            x += 9;
            a = -a;
        }
        x = draw_digits(x, b, a / 100, -1);
        if (tenths) {
            num_piece(100, 6, 6, x, b); /* FUN_08a0550c, then the tenth 5 on */
            num_piece(a / 10 % 10 * 10, 10, 10, x + 5, b);
            x += 0xE;
        }
        uint32_t ur = gamedata_word(T_UNIT + 4u * 0x11u, 0);
        draw_unit(0x11, x + 2, b - (int)(ur >> 24 & 0xFF)); /* FUN_08a05748 */
    }
    return lx;
}

/* The info window's range strip: through-mode vertices added on (ADD, SRC_ALPHA,
 * FIX white), both colours 0xFF417560 (DAT_08c1d918) at the window's alpha. */
static void info_strip(const float *xs, const float *ys, int n)
{
    typedef struct {
        uint32_t color;
        float x, y, z;
    } V;
    V *v = sceGuGetMemory(n * (int)sizeof *v);
    if (!v)
        return;
    for (int i = 0; i < n; i++)
        v[i] = (V){0xFF417560u, xs[i], ys[i], 0.0f};
    sceGuDisable(GU_TEXTURE_2D);
    sceGuBlendFunc(0, 2, 10, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, n, NULL, v);
    sceGuBlendFunc(0, 2, 3, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuEnable(GU_TEXTURE_2D);
}

/* FUN_08a08e78's edges: a side at 0 or crossing it sits 0.5 / 1.5 / 2.5 out, so the
 * box keeps a pixel of the picture's axis lines. */
static void box_edges(int a0, int a1, float *lo, float *hi_extra)
{
    *hi_extra = 0.5f;
    if (a0 * a1 < 1) {
        if (a0 * a1 < 0) {
            *hi_extra = 1.5f;
            *lo -= 1.5f;
        } else if (a0 == 0) {
            *lo -= 0.5f;
            if (a1 != 0)
                *hi_extra = 2.5f;
        } else
            *lo -= 2.5f;
    } else if (a0 < 0)
        *lo -= 2.5f;
    else {
        *hi_extra = 2.5f;
        *lo -= 0.5f;
    }
}

/* FUN_08a044d0 (CPgChipInfoWnd, the range): the picture (CSoftPicture 0xB sd_csys0
 * for a fan, 0xC for a box) at the window's corner with the range on it, the
 * highlight frame (picture 8 / 9 at (-2, -2)) while the cursor is on the range, then
 * four rows from x = picture 0xB's width - 8 (FUN_08a03f88, for both shapes): a fan's Long, Short,
 * Direct., Width (CSoftString 9, 10, 0xB, 0xD), a box's Breadth, Height, X Loc.,
 * Y Loc. (0xE-0x11), each value after "Direct." / "Breadth"'s width + 0xC
 * (FUN_08a04034): distances in m (unit 8), a fan's angles with the degree mark; X, Y
 * and the direction with a minus 6 before them (FUN_08a0521c). The fan
 * (FUN_08a08400): round (23.5, 23.5), the near step x 14.5 / 110 to the far step x
 * 14.5 / 110 + 8, every 12 degrees of its width (rounded up to 6), drawn only when
 * it has a width and the far side is past the near. The box (FUN_08a08e78): round
 * (23.5, 24.5), the distances x 22.5 / the largest step's, clipped to it. */
static void draw_range_info(int ix, int iy, const int base[4], int hl_item)
{
    const uint8_t *r = p.chip.b + 2;
    bool box = r[0] & 1;
    Picture *pic = soft_picture(box ? 0xC : 0xB);
    if (pic)
        picture_draw(pic, ix, iy, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    if (!box) {
        int nearst = r[0] >> 1;
        if (r[1] != 0 && r[2] != 0 && nearst < r[2]) {
            int w = r[1] < 0x5A ? r[1] + 5 : r[1];
            w = w / 6 * 6;
            float cx = (float)ix + 23.5f, cy = (float)iy + 23.5f;
            float in = (float)nearst * 14.5f / 110.0f, out = (float)r[2] * 14.5f / 110.0f + 8.0f;
            float xs[128], ys[128];
            int n = 0;
            for (int a = r[3] * 2 + w; a >= r[3] * 2 - w && n + 2 <= 128; a -= 12) {
                float x, y;
                polar(in, a, &x, &y);
                xs[n] = cx + x, ys[n++] = cy + y;
                polar(out, a, &x, &y);
                xs[n] = cx + x, ys[n++] = cy + y;
            }
            if (n == 2)
                xs[2] = xs[0], ys[2] = ys[0], n = 3;
            if (n >= 3)
                info_strip(xs, ys, n);
        }
    } else if (r[1] != 0 && (r[0] & 0xFE) != 0) {
        int lim = pgchip_range_distance(0x6E);
        float k = 22.5f / (float)lim;
        int x = pgchip_range_distance((int8_t)r[2]), y = pgchip_range_distance((int8_t)r[3]);
        int w = pgchip_range_distance(r[1]), d = pgchip_range_distance(r[0] >> 1);
        int x0 = SDL_max(x - w / 2, -lim), x1 = SDL_min(x + w / 2, lim);
        int z0 = SDL_max(-y - d / 2, -lim), z1 = SDL_min(-y + d / 2, lim);
        float left = (float)ix + 23.5f + (float)x0 * k, top = (float)iy + 24.5f + (float)z0 * k, ex, ey;
        box_edges(x0, x1, &left, &ex);
        box_edges(z0, z1, &top, &ey);
        float right = (float)ix + 23.5f + (float)x1 * k + ex, bottom = (float)iy + 24.5f + (float)z1 * k + ey;
        const float xs[4] = {right, right, left, left}, ys[4] = {bottom, top, bottom, top};
        info_strip(xs, ys, 4);
    }
    float a = hl_item >= 0 ? tween_value(&p.hl[hl_item]) : 0.0f;
    Picture *frame = soft_picture(box ? 9 : 8);
    if (a > 0.0f && frame)
        picture_draw(frame, ix - 2, iy - 2, 0, BLEND_ALPHA, (uint32_t)(0xFF * a) << 24 | 0xFFFFFF, 0, 0);
    Picture *fan_pic = soft_picture(0xB); /* FUN_08a03f88 measures picture 0xB for both */
    int lx = (fan_pic ? picture_width(fan_pic) : 0x38) - 8;
    TextStyle ls = label_style();
    static const int k_label[2][4] = {{9, 10, 0xB, 0xD}, {0xE, 0xF, 0x10, 0x11}};
    for (int i = 0; i < 4; i++)
        ui_text(sstr(k_label[box][i]), &ls, ix + lx, iy + base[i] - ls.height, 1.0f);
    int vx = ix + lx + ui_text_width(sstr(box ? 0xE : 0xB), &ls) + 0xC;
    int dir = r[3] * 2;
    if (dir > 180)
        dir -= 360;
    const int32_t v[2][4] = {
        {pgchip_range_distance(r[2]), pgchip_range_distance(r[0] >> 1), dir, r[1] * 2},
        {pgchip_range_distance(r[1]), pgchip_range_distance(r[0] >> 1), pgchip_range_distance((int8_t)r[2]),
         pgchip_range_distance((int8_t)r[3])},
    };
    for (int i = 0; i < 4; i++) {
        int b = iy + base[i];
        bool sign = box ? i >= 2 : i == 2;
        if (sign && v[box][i] < 0)
            num_piece(120, 10, 10, vx - 6, b); /* FUN_08a05618 */
        draw_digits(vx, b, v[box][i], !box && i >= 2 ? 0x11 : 8);
    }
}

static void draw_info(void)
{
    const int y = param_reference_y();
    ui_five_piece(0xCF, INFO_X, y, INFO_W, REF_H);
    const int ix = INFO_X + INFO_IN, iy = y + INFO_IN, iw = INFO_W - 2 * INFO_IN, ih = REF_H - 2 * INFO_IN;
    /* where each menu item goes */
    int col[PGCHIP_SUB_ITEMS], row[PGCHIP_SUB_ITEMS], total = 0;
    bool picture = false;
    for (int i = 0; i < p.count; i++) {
        col[i] = -1;
        if (is_picture_sub(p.subs[i]))
            picture = true;
        else if (p.subs[i] > 1)
            total++;
    }
    int k = 0, r0 = 0, r1 = 0, angle_hl[2] = {-1, -1};
    bool angle = false;
    for (int i = 0; i < p.count; i++)
        if (is_angle_sub(p.subs[i])) {
            angle = true;
            angle_hl[p.subs[i] == PGCHIP_SUB_ELEVATION] = i;
        }
    for (int i = 0; i < p.count; i++) {
        int sub = p.subs[i];
        if (sub <= 1)
            continue;
        if (picture) {
            if (is_picture_sub(sub))
                col[i] = 0, row[i] = 0;
            else
                col[i] = 1, row[i] = r1++;
        } else if (total < 5)
            col[i] = 0, row[i] = r0++;
        else {
            col[i] = k < total / 2 ? 0 : 1;
            row[i] = col[i] ? r1++ : r0++;
            k++;
        }
        if (row[i] > 3)
            col[i] = -1;
    }
    TextStyle ls = label_style();
    int lw[2] = {0, 0};
    for (int i = 0; i < p.count; i++)
        if (col[i] >= 0 && !is_picture_sub(p.subs[i])) {
            int w = ui_text_width(sstr(label(p.subs[i])), &ls);
            if (w > lw[col[i]])
                lw[col[i]] = w;
        }
    /* FUN_08a041d8: the rows' baselines spread over the height */
    const int rh = 13;
    for (int i = 0; i < p.count; i++) {
        if (col[i] < 0)
            continue;
        int sub = p.subs[i];
        int cx = col[i] ? iw / 2 : 0;
        int base = rh * (row[i] + 1) + row[i] * ((ih - 4 * rh) / 3);
        if (is_angle_sub(sub))
            continue; /* drawn once below */
        if (is_picture_sub(sub)) {
            int bases[4];
            for (int k2 = 0; k2 < 4; k2++)
                bases[k2] = rh * (k2 + 1) + k2 * ((ih - 4 * rh) / 3);
            draw_range_info(ix, iy, bases, i);
            continue;
        }
        float a = tween_value(&p.hl[i]);
        if (a > 0.0f)
            draw_highlight(ix + cx - 2, iy + base - (rh + 15) / 2, iw / 2, a);
        ui_text(sstr(label(sub)), &ls, ix + cx, iy + base - ls.height, 1.0f);
        int vx = cx + lw[col[i]] + 0xC;
        draw_value(sub, ix + vx, iy + base, iw - vx);
    }
    if (angle)
        draw_angle_info(ix, iy, rh, rh * 2 + (ih - 4 * rh) / 3, angle_hl);
}

/* ---- the value windows (SetupSubMenu FUN_08a8ddbc) ----
 * FUN_08a9578c puts a value window beside the menu item it is for: its left at the
 * selected item's right edge - 1, its top 2 above the item, pushed up so its bottom stays
 * within CPgChipInfoWnd's top + 1, and never above the title band + 4. Each one
 * then slides in from half its width to the right over 1/12 s while fading in
 * (FUN_08ae2e30, FUN_0893c5d0, FUN_0893c70c with DAT_08bfe660 / 664): not ported. */
#define VALUE_FRAME 0x99 /* bf_swnd2: borders 12, 4, 6, 6 (FUN_08ae2b28) */

static void value_window_place(int h, int *x, int *y)
{
    /* FUN_08896950: the item's selected picture (bf_menl2) as wide as it grows */
    Picture *b = ui_part(PART_BF_MENL2);
    int bw = b ? picture_width(b) : 127;
    *x = bw + (int)((float)bw / 20.0f * 2.0f) - 1;
    *y = MENU_Y + p.cursor * MENU_PITCH - 2;
    int bottom = param_reference_y() + 1;
    if (*y + h > bottom)
        *y = bottom - h;
    if (*y < 0x18 + 4)
        *y = 0x18 + 4;
}

/* The lists. A value list is a CListWnd (FUN_08a8b290: Create FUN_0893e3b4) and
 * Assign Button's a CPopupMenu (FUN_08a8c4bc: Create FUN_08a6fce8): both 0x8C wide
 * or as wide as their widest entry (style (0, 6, 12, 12, spacing 3): the text's
 * width + 0x17, + 0xC for the popup), showing as many rows as stay under 0x83 high
 * (8), in part 0x99. Both are drawn as UiPopup's rows (CSelectListWnd's look,
 * measured in PPSSPP: the cursor a dark bar with white text); a CListWnd's text
 * sits 2 nearer the left. Assign Button's checked buttons are its marked rows, in
 * the popup's colour 0xFFC79F83. The list scrolls with its bar (part 0x42). */
#define LIST_ROWS LIST_SHOWN

/* The value window's slide: its x moves from + w / 2 to + 0, rounded ((int)(value +
 * 0.5) in the CListWnd update). */
static int slide_offset(float s, int w)
{
    return (int)SDL_floorf(s * (float)(w / 2) + 0.5f);
}

static int window_slide(int w)
{
    return slide_offset(tween_value(&p.win_slide), w);
}

int param_slide_offset(int w, float t)
{
    Tween tw;
    tween_start(&tw, 1.0f, 0.0f, WINDOW_OPEN_TIME);
    tween_step(&tw, t);
    return slide_offset(tween_value(&tw), w);
}

static void draw_list(void)
{
    UiPopup *pop = &g_list_pop;
    bool check = p.win == W_CHECK;
    int w = 0x8C;
    for (int i = 0; i < p.n; i++) {
        char e[64];
        entry_text(p.sub, i, e, sizeof e);
        int tw = ui_text_width(e, style(12, 0)) + (check ? 0xC : 0x17);
        if (tw > w)
            w = tw;
    }
    int shown = p.n < LIST_ROWS ? p.n : LIST_ROWS;
    int x, y;
    value_window_place(15 * shown + 4, &x, &y);
    x += window_slide(w);
    ui_popup_init(pop, x, y, w);
    pop->frame_part = VALUE_FRAME;
    pop->max_h = 15 * LIST_ROWS + 7; /* FUN_08a6e478 / FUN_0893ca64 under 0x83 */
    if (check)
        pop->mark_color = 0xFFC79F83;
    else
        pop->text_dx = 5;
    static char text[LIST_MAX][64];
    for (int i = 0; i < p.n; i++) {
        entry_text(p.sub, i, text[i], sizeof text[i]);
        ui_popup_add(pop, text[i], -1);
        pop->mark[i] = check && (p.mask >> i & 1);
    }
    pop->cursor = p.sel;
    pop->top = p.top;
    /* the cursor slides (CListWnd FUN_0893e2ac; the checklist's CPopupMenu FUN_08a6fa7c,
     * the same +0x48 / +0x4c / +0x54 move) */
    pop->slide = true;
    pop->cursor_at = tween_value(&p.cur_row);
    draw_alpha_set(tween_value(&p.win_fade));
    ui_popup_draw(pop);
    draw_alpha_set(1.0f);
}

/* CNumListWnd (FUN_08a8c32c: Create FUN_089e10e0, draw FUN_089e1c20, layout
 * FUN_089e2b14): part 0x99, 0x8C wide, the number box's height + 0x1B high. The box
 * (FUN_089e2228 at (0x1C, 0xD), draw FUN_089e2724) is sd_wind4 (CSoftPicture 0x23):
 * 4 pixels of left edge, the middle (u 4, up to 0x23 wide, stretched past that) and
 * 4 of right edge (u 0x27), 0x12 high; it is (the maximum's digits) x 10 + 0xC wide,
 * + 10 when the minimum is negative. Its unit (sd_tani0) follows 1 pixel short of
 * the box's right edge, centred on it, and the box and unit are pushed right until
 * the unit ends 0x10 inside the window. The digits (FUN_089e2dac) are sd_num1
 * (CSoftPicture 0x11), 10 x 0xB, 10 apart from the box's left + 6 (+ 0x10 with a
 * minus), centred down it, without leading zeros, a minus before the first. Part
 * 0xA3 (up) sits 8 above the box while the number can go up, 0xA4 (down) under it
 * while it can go down, both at the box's middle less 0xB / 2 (FUN_089e1fac). */
#define NUM_BOX_H 0x12

static int digits_of(int32_t v)
{
    int n = 1;
    for (v = v < 0 ? -v : v; v >= 10; v /= 10)
        n++;
    return n;
}

static void num_box_piece(Picture *pic, int u, int uw, int x, int y, int w)
{
    picture_draw_ex(pic, x, y, 0, w, NUM_BOX_H, u, 0, uw, NUM_BOX_H, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

void param_num_box_layout(int32_t min, int32_t max, int unit_w, int *box_x, int *box_w)
{
    int ndig = digits_of(max) > digits_of(min) ? digits_of(max) : digits_of(min);
    int bw = ndig * 10 + 0xC + (min < 0 ? 10 : 0);
    int shift = 0x8C - (0x1C + bw - 1 + unit_w) - 0x10;
    *box_w = bw;
    *box_x = 0x1C + (shift > 0 ? shift : 0);
}

static void draw_dial(void)
{
    const Dial *d = p.dial;
    const int w = 0x8C, h = NUM_BOX_H + 0x1B;
    int x, y;
    value_window_place(h, &x, &y);
    x += window_slide(w);
    draw_alpha_set(tween_value(&p.win_fade));
    ui_popup_frame_part(VALUE_FRAME, x, y, w, h);
    int ndig = digits_of(d->max) > digits_of(d->min) ? digits_of(d->max) : digits_of(d->min);
    int uw = 0, uh = 0;
    if (d->unit >= 0 && d->unit < 0x17) {
        uint32_t r = gamedata_word(T_UNIT + 4u * (uint32_t)d->unit, 0);
        uw = r >> 16 & 0xFF;
        uh = r >> 24 & 0xFF;
    }
    int bx, bw, by = y + 0xD;
    param_num_box_layout(d->min, d->max, uw, &bx, &bw);
    bx += x;
    Picture *box = soft_picture(0x23);
    if (box) {
        num_box_piece(box, 0, 4, bx, by, 4);
        if (bw > 8)
            picture_draw_ex(box, bx + 4, by, 0, bw - 8, NUM_BOX_H, 4, 0, bw - 8 < 0x23 ? bw - 8 : 0x23, NUM_BOX_H,
                            BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        num_box_piece(box, 0x27, 4, bx + bw - 4, by, 4);
    }
    if (uw)
        draw_unit(d->unit, bx + bw - 1, by + (NUM_BOX_H - uh) / 2);
    /* the digits, right-aligned in the maximum's width */
    Picture *num = soft_picture(0x11);
    int32_t v = p.value;
    int dx = bx + (d->min < 0 ? 0x10 : 6), dy = by + (NUM_BOX_H - 0xB) / 2;
    int vd = digits_of(v);
    int first = dx + (ndig - vd) * 10;
    if (num) {
        if (v < 0)
            picture_draw_ex(num, first - 10, dy, 0, 10, 0xB, 120, 0, 10, 0xB, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        int32_t a = v < 0 ? -v : v;
        for (int k = vd - 1; k >= 0; k--, a /= 10)
            picture_draw_ex(num, first + k * 10, dy, 0, 10, 0xB, (int)(a % 10) * 10, 0, 10, 0xB, BLEND_ALPHA,
                            0xFFFFFFFF, 0, 0, 0, 0);
    }
    int ax = bx + (bw - 0xB) / 2;
    if (p.value < d->max)
        ui_pic(ui_part(0xA3), ax, by - 8, 1.0f, false);
    if (p.value > d->min)
        ui_pic(ui_part(0xA4), ax, by + NUM_BOX_H, 1.0f, false);
    /* The port's stand-in for the number pad: left / right pick the digit that up /
     * down move, underlined when the number has more than one */
    if (ndig > 1)
        ui_fill(dx + (ndig - 1 - p.digit) * 10, by + NUM_BOX_H - 3, 10, 1, 0xFFFFFFFF);
    draw_alpha_set(1.0f);
}

/* CSoftRangeWnd's value window (CInfoWnd: create FUN_08a9e18c / FUN_08a9e2d4, draw
 * FUN_08a9e418; placed at (0x1E0 - its width - 1, 4) by FUN_08a9ec84): a CStripeWnd
 * (parts 0xCF-0xD3) as wide as the widest row (FUN_08a9ebec: its unit's width + 0x61)
 * and 4 rows of (the text's height + 4) + 0xC high. Rows from y 8, then the text's
 * height + 0xC, + 4 after that: a fan's Long, Short (unit m), Direct., Width (unit
 * the degree mark); a box's Breadth, Height, X Loc., Y Loc. (all m) (CSoftString
 * 9, 10, 0xB, 0xD / 0xE-0x11, FUN_08aa12a8). The numbers (FUN_08aa1018,
 * FUN_08a9e5c8) from x 0x2E: a minus at +8 (FUN_08a9e7a4), the digits from +0xE, 9
 * apart, sd_num2 10 x 11 standing on the row's text line; the unit 2 after them,
 * on the same line (FUN_08a9e8dc). */
static void draw_range_box(void)
{
    const uint8_t *r = p.range;
    bool box = r[0] & 1;
    TextStyle ls = label_style();
    int th = ls.height;
    static const int k_label[2][4] = {{9, 10, 0xB, 0xD}, {0xE, 0xF, 0x10, 0x11}};
    int unit[4], value[4];
    if (!box) {
        int dir = r[3] * 2;
        if (dir > 180)
            dir -= 360;
        value[0] = pgchip_range_distance(r[2]);
        value[1] = pgchip_range_distance(r[0] >> 1);
        value[2] = dir;
        value[3] = r[1] * 2;
        unit[0] = unit[1] = 8;
        unit[2] = unit[3] = 0x11;
    } else {
        value[0] = pgchip_range_distance(r[1]);
        value[1] = pgchip_range_distance(r[0] >> 1);
        value[2] = pgchip_range_distance((int8_t)r[2]);
        value[3] = pgchip_range_distance((int8_t)r[3]);
        unit[0] = unit[1] = unit[2] = unit[3] = 8;
    }
    int w = 0x10;
    for (int i = 0; i < 4; i++) {
        uint32_t ur = gamedata_word(T_UNIT + 4u * (uint32_t)unit[i], 0);
        int rw = (int)(ur >> 16 & 0xFF) + 0x61;
        if (rw > w)
            w = rw;
    }
    int h = 4 * (th + 4) + 0xC, x = 0x1E0 - w - 1, y = 4;
    ui_five_piece(0xCF, x, y, w, h);
    int ry = 8;
    for (int i = 0; i < 4; i++) {
        ui_text(sstr(k_label[box][i]), &ls, x + 8, y + ry, 1.0f);
        int nx = x + 8 + 0x2E, base = y + ry + th - 0xB + 0xB, v = value[i];
        if (v < 0) {
            num_piece(120, 7, 7, nx, base);
            v = -v;
        }
        nx += 6;
        char d[16];
        int n = snprintf(d, sizeof d, "%d", v);
        for (int k = 0; k < n; k++, nx += 9)
            num_piece((d[k] - '0') * 10, 10, 10, nx, base);
        uint32_t ur = gamedata_word(T_UNIT + 4u * (uint32_t)unit[i], 0);
        draw_unit(unit[i], nx + 2, y + ry + th - (int)(ur >> 24 & 0xFF));
        ry += th + 4;
    }
}

/* The value window of CSoftDirectionWnd / CSoftElevationWnd (CInfoWnd, Create
 * FUN_08a9a01c / FUN_08a9bb1c, draw FUN_08a9a314 / FUN_08a9be14): a CStripeWnd (parts
 * 0xCF-0xD3) as wide as the degree mark (unit 0x11) + 9 a decimal + 99 (direction,
 * FUN_08a9aaf8) or + 0x5A (elevation, FUN_08a9c5e8), the text's height + 0x10 high;
 * the direction's at the top right (y 4, x 0x1E0 - its width - 1), the elevation's
 * at (0x8B, 0x62). Inside: "Direct." / "Elevat." (CSoftString 0xB / 0xC) at (8, 8) in
 * the labels' style; the number from x 0x38 (FUN_08a9a51c): a 7-wide minus there, the
 * digits from 6 on, 9 apart, sd_num2 10 x 11 on the text's line (y + 7 + its height
 * - 0xC); a decimal point 3 back and the tenth after it; the degree mark 2 on
 * (FUN_08a9a9e8). The direction past 180 shows as negative (FUN_08a9a370). */
static void draw_angle(void)
{
    uint32_t ur = gamedata_word(T_UNIT + 4u * 0x11u, 0);
    int unit_w = (int)(ur >> 16 & 0xFF), unit_h = (int)(ur >> 24 & 0xFF);
    bool tenths = p.angle_step < 100;
    TextStyle ls = label_style();
    int w = unit_w + (tenths ? 9 : 0) + (p.elevation ? 0x5A : 99), h = ls.height + 0x10;
    int x = p.elevation ? 0x8B : 0x1E0 - w - 1, y = p.elevation ? 0x62 : 4;
    ui_five_piece(0xCF, x, y, w, h);
    ui_text(sstr(p.elevation ? 0xC : 0xB), &ls, x + 8, y + 8, 1.0f);
    int32_t v = p.angle;
    if (!p.elevation && v > 18000)
        v -= 36000;
    int nx = x + 0x38, base = y + 7 + ls.height - 0xC + 0xB; /* num_piece draws up from the baseline */
    if (v < 0) {
        num_piece(120, 7, 7, nx, base);
        v = -v;
    }
    nx += 6;
    char d[16];
    int n = snprintf(d, sizeof d, "%d", (int)(v / 100));
    for (int i = 0; i < n; i++, nx += 9)
        num_piece((d[i] - '0') * 10, 10, 10, nx, base);
    if (tenths) {
        num_piece(100, 10, 10, nx - 3, base);
        nx += 3;
        num_piece(v / 10 % 10 * 10, 10, 10, nx, base);
        nx += 9;
    }
    draw_unit(0x11, nx + 2, y + 8 + ls.height - unit_h - 1);
}

bool param_full_screen(void)
{
    return p.win == W_ANGLE || p.win == W_RANGE;
}

float param_panel_alpha(void)
{
    return tween_value(&p.open_fade);
}

void param_draw(void)
{
    if (p.win == W_ANGLE) { /* the whole screen (CSoftDirectionWnd / CSoftElevationWnd) */
        soft_angle_draw(p.card, p.elevation, p.angle, p.angle_step < 100);
        draw_angle();
        return;
    }
    if (p.win == W_RANGE) { /* the whole screen (CSoftRangeWnd) */
        soft_range_draw(p.card, p.range);
        draw_range_box();
        return;
    }
    if (param_reference_shown()) {
        draw_alpha_set(param_panel_alpha());
        draw_info();
        draw_alpha_set(1.0f);
    }
    draw_menu();
    draw_alpha_set(tween_value(&p.info_fade));
    draw_info_list();
    draw_alpha_set(1.0f);
    switch (p.win) {
    case W_LIST:
    case W_CHECK: draw_list(); break;
    case W_DIAL: draw_dial(); break;
    case W_WARN: {
        ui_frame(ui_part(PART_BF_SWND2), 90, 100, 300, 50, 8, 1.0f);
        ui_text(sstr(0x18E), style(12, 0xFF303030), 104, 108, 1.0f);
        break;
    }
    default: break;
    }
}


/* UpdateKeyGuide (FUN_08a94ae4) for modes 0x13-0x19: the CSoftString of the guide,
 * -1 none. `right`: drawn right-aligned (x 0x1DE - its width; a value window
 * over a menu of 6 or more items, or Weapon / Option's list); `above_info`: on top of
 * CPgChipInfoWnd (modes 0x14 / 0x15) instead of the help window. */
int param_key_guide(bool *right, bool *above_info)
{
    *right = false;
    *above_info = false;
    switch (p.win) {
    case W_LIST:
    case W_DIAL:
    case W_CHECK: { /* mode 0x14 (0x15 for the number after "Value") */
        int sub = p.win == W_DIAL && p.then_sub >= 0 ? p.then_sub : p.sub;
        *above_info = true;
        *right = sub == 0x39 || p.count >= 6;
        if (p.win == W_DIAL && p.then_sub >= 0) /* mode 0x15: only 0x36's number */
            return p.then_sub == 0x36 ? 0x1A4 : -1;
        switch (sub) {
        case 0x22: return 0x1A5; /* FUN_08a87da4(0x22) holds */
        case 0x39: return 0x1A3;
        case 0x3F: return p.mask >> p.sel & 1 ? 0x1A7 : 0x1A6;
        case 0x47: return 0x1AA;
        case 0x0D: case 0x0E: case 0x16: case 0x1B: case 0x23: case 0x25: case 0x26: case 0x2A:
        case 0x35: case 0x3A: case 0x3B: case 0x42: return 0x1A4; /* FUN_08a87da4 */
        default: return -1;
        }
    }
    case W_RANGE: { /* mode 0x17: L and R pick the guide */
        bool cart = p.range[0] & 1, l = pad_held(PSP_CTRL_LTRIGGER), r = pad_held(PSP_CTRL_RTRIGGER);
        if (l && r)
            return cart ? 0x1B5 : 0x1B1;
        if (l)
            return cart ? 0x1B3 : 0x1AF;
        if (r)
            return cart ? 0x1B4 : 0x1B0;
        return cart ? 0x1B2 : 0x1AE;
    }
    case W_ANGLE: /* modes 0x18 / 0x19; 0x18 with L held: 0x1AC */
        if (p.elevation)
            return 0x1AD;
        return pad_held(PSP_CTRL_LTRIGGER) ? 0x1AC : 0x1AB;
    default:
        return -1;
    }
}

/* The title the editor's setup pushes over the chip's (CSoftString): the range 0x25
 * (FUN_08a7b620), direction 0x26 (FUN_08a7b748), elevation 0x27 (FUN_08a7b858); the
 * value windows keep the chip's title (FUN_08a8a284), -1. */
int param_title(void)
{
    if (p.win == W_RANGE)
        return 0x25;
    if (p.win == W_ANGLE)
        return p.elevation ? 0x27 : 0x26;
    return -1;
}

const char *param_help(bool *error)
{
    *error = false;
    switch (p.win) {
    case W_MENU: /* FUN_08a95424, mode 0x13: an endless Move / Rotate's processing mode */
        if (p.subs[p.cursor] == PGCHIP_SUB_PROCESSING && (type() == 0x1E || type() == 0x1F) &&
            !(p.chip.b[4] | p.chip.b[5])) {
            *error = true;
            return sstr(type() == 0x1E ? 0x292 : 0x293);
        }
        return NULL;
    default: return NULL;
    }
}
