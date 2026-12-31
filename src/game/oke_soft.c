/* Software Setup: CSoftDesignMngr (the menu and its modes) driving CPgChipWnd (the
 * chip areas and their cursor), CPgChipSelectWnd (the chip list) and
 * CPgChipConnectWnd (the exit step). Hand-written from:
 *   CSoftDesignMngr: setupTopMenu FUN_08a79b8c, the mode table FUN_08a7a46c / the
 *     begin table FUN_08a83b64, UpdateModeTopMenu FUN_08a851f4, Edit Chips (mode 3)
 *     FUN_08a7d644, UpdateModeChipSelect FUN_08a7e454, UpdateModeEditConnection
 *     FUN_08a85770, the individual selection (mode 6) FUN_08a7d9ec, Move Start
 *     (mode 0xF), Delete All, Copy from Card, Change Counter Name.
 *   CPgChipWnd: Create FUN_08a25f84 (the three areas side by side: main, then sub 1
 *     over sub 2; cells 0x40 with 0x10 between, 0x20 of margin), the chip faces
 *     (FUN_08a0c008 tiles, FUN_08a13430 face routines, FUN_08a13468 exit arrows).
 *   CPgChipSelectWnd: Create FUN_08a16bc8 (5 pages of 9 x 7, titles CDesignString
 *     0xCF-0xD3), the page rule FUN_08a155f8.
 *   Macros: Save Macro (modes 0x1D from a range, 0x1E from chips picked one by one:
 *     the list FUN_08a891ec, the name FUN_08a89ef0, stored by FUN_08a94670) and Paste
 *     Macro (mode 0x1F: the list FUN_08a8955c, FUN_08a8983c lifts it to paste).
 * The parameter sub-menus are in oke_param.c, the rules in pgchip_edit.c. What isn't
 * ported (flipping and turning a pasted block) is listed in docs/screens.md. Pull and
 * Drag (square held, mode 0xD) are below update_edit, their rules in pgchip_deform.c. */
#include "oke_soft.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_menu.h"
#include "chip_help.h"
#include "chiplib.h"
#include "chiplib_screen.h"
#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "key_prompt.h"
#include "lesson.h"
#include "mouse.h"
#include "music.h"
#include "oke_card.h"
#include "oke_param.h"
#include "oke_snapshot.h"
#include "osk.h"
#include "pad.h"
#include "pgchip_deform.h"
#include "pgchip_edit.h"
#include "picture.h"
#include "psp_shim.h"
#include "save_files.h"
#include "savedata.h"
#include "soft_example.h"
#include "sound.h"
#include "ui.h"

/* ---- the game's tables, read from the EBOOT at run time (file offsets) ---- */

#define T_SOFT_STRING 0x00486BA0u  /* CSoftString, PTR_DAT_08c8aba0, 0x2A3 entries */
#define T_SOFT_PICTURE 0x00486AD8u /* CSoftPicture's names (sd_chip0, sd_cicn0, ...) */
#define T_CHIP_NAME 0x00481100u    /* PGCHIP::GetCommandName, PTR_DAT_08c85100 */
#define T_CHIP_SHORT 0x004811D8u   /* PGCHIP::GetCommandSh.. (FUN_089fd5fc), DAT_08c851d8: a title, or 0 */
#define T_COUNTER_NAME 0x004810B8u /* the default counter names CNT_A.., PTR_s_CNT_A_08c850b8 */
#define T_GLYPH 0x00419F90u        /* sd_cicn0's glyphs: u16 u, u16 v, u8 w, u8 h */
#define T_GLYPH_ASCII 0x0041A81Eu  /* a glyph per ASCII code, u16 */
#define T_ARROW 0x0041A91Eu        /* sd_cara0's arrows: u16 u, v, u8 w, h, s16 dx, dy */
#define T_ARROW_PICK 0x0041B228u   /* [processing mode][direction] -> arrow, s32 */
#define T_TILE_KIND 0x0041AA30u    /* sd_chip0 tiles [faded][kind], 6 bytes */
#define T_TILE_RETURN 0x0041AA60u
#define T_TILE_BLANK 0x0041AA6Cu
#define ADDR(a) ((a) - 0x08804000u) /* a table the face routines index, by its address */

#define SOFT_STRINGS 0x2A3
#define PART_BF_MENB2 0x08 /* the menu parts oke_menu.c uses (bf_menb2 / bf_menl2) */
#define PART_BF_MENL2 0x09
#define PART_BF_SWND2 0x99
enum { PIC_CHIP = 0, PIC_ICON = 1, PIC_START = 0x15 };

static uint8_t rd8(uint32_t a)
{
    return (uint8_t)(gamedata_word(a & ~3u, 0) >> ((a & 3) * 8));
}

static int rd16(uint32_t a)
{
    return rd8(a) | rd8(a + 1) << 8;
}

static int32_t rd32(uint32_t a)
{
    return (int32_t)gamedata_word(a, 0);
}

static const char *ptr_string(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

/* CSoftString::GetString (FUN_08aa14f8). */
static const char *sstr(int id)
{
    const char *s = id >= 0 && id < SOFT_STRINGS ? ptr_string(T_SOFT_STRING, id) : NULL;
    return s ? s : "";
}

static const char *chip_name(int type)
{
    const char *s = pgchip_valid_type(type) ? ptr_string(T_CHIP_NAME, type) : NULL;
    return s ? s : "";
}

/* The chip's line in the help strings: 0x258 for type 1 on to 0x28C for Return. */
static const char *chip_help(int type)
{
    return pgchip_valid_type(type) ? sstr(0x257 + type) : sstr(0x24A);
}

/* soft_draw_chip_blank's pictures: none found, so every one binds the game's texture
 * for a missing picture (FUN_08b581c4 with no picture: a call to the list at 0x08c8e0c4,
 * which points the texture at its own first word, 0xFFFFFFFF, size 1 x 1): white. */
static bool g_blank_pics;
static Picture *blank_pic(void)
{
    static Picture *p;
    if (!p) {
        uint8_t px[16 * 16] = {0};
        uint32_t pal[256] = {0xFFFFFFFFu};
        p = picture_from_pixels("(no picture)", 5, 16, 16, px, pal);
    }
    return p;
}

static Picture *soft_pic(int i)
{
    if (g_blank_pics)
        return blank_pic();
    static Picture *cache[0x32];
    static bool tried[0x32];
    if (i < 0 || i >= 0x32)
        return NULL;
    if (!tried[i]) {
        tried[i] = true;
        const char *name = ptr_string(T_SOFT_PICTURE, i);
        if (name && *name) {
            char path[64];
            snprintf(path, sizeof path, "parts/soft/%s.gim", name);
            cache[i] = picture_load(path);
        }
    }
    return cache[i];
}

static Picture *arrow_pic(void)
{
    if (g_blank_pics)
        return blank_pic();
    static Picture *p;
    static bool tried;
    if (!tried) {
        tried = true;
        p = picture_load("parts/soft/sd_cara0.gim");
    }
    return p;
}

static const TextStyle *style(int size, uint32_t color)
{
    static TextStyle st[4];
    static int n;
    TextStyle *s = &st[n++ & 3];
    *s = text_style(0, size / 2, size, size, 0, 4, color, 0);
    return s;
}

/* ---- state ---- */

typedef enum {
    M_MENU,       /* mode 0x10: the Software Setup menu */
    M_EDIT,       /* mode 3: Edit Chips */
    M_SELECT,     /* mode 0x12: the chip list */
    M_CONNECT,    /* mode 0x1A: the exits of the chip just placed */
    M_PARAM,      /* mode 0x13: the parameter sub-menu (oke_param.c) */
    M_PICK,       /* mode 6: chips selected one by one */
    M_RANGE,      /* Select Area: a rectangle */
    M_RANGE_MENU, /* mode 0x11: Move / Copy / Delete / Save Macro */
    M_PASTE,      /* where a moved or copied block goes */
    M_START,      /* mode 0xF: Move Start Location */
    M_DEFORM,     /* mode 0xD: square held, Pull / Drag (CPgChipWnd mode 6) */
    M_ASK,        /* a Yes / No question */
    M_COPY_MENU,  /* mode 0x20: Copy from Card's two ways (CSoftString 0x20 / 0x21) */
    M_CARDS,      /* modes 0x21 / 0x24: the card list, this save's or another's */
    M_LOAD_KIND,  /* mode 0x23: the port's stand-in for the system's load list: the kind */
    M_LOAD_LIST,  /* ... its files */
    M_LOAD_READ,  /* ... the file read */
    M_COUNTERS,   /* Change Counter Name: which counter */
    M_OSK,        /* ... and the keyboard */
    M_MACRO_SAVE, /* modes 0x1D / 0x1E: the macro to save to */
    M_MACRO_NAME, /* ... and its name on the keyboard */
    M_MACROS,     /* mode 0x1F: Paste Macro's list */
    M_LIBRARY,    /* the port's Chip Grid Library (chiplib_screen.c) */
    M_EXAMPLES,   /* mode 0x27: Example Solution's list */
} Mode;

enum { ASK_DELETE_ALL, ASK_COPY, ASK_TEST, ASK_EXAMPLE };

static struct {
    int card;
    SoftwareDataBase sw, undo;
    bool has_undo;
    Mode mode;
    UiMenu menu;
    int item_of[10];
    /* the cursor, in the cells of the three areas laid side by side */
    int cx, cy;
    float view_x, view_y; /* top-left of the view, in the areas' pixels */
    /* chip list */
    int page, list_cursor, list_top; /* list_top: the first row in view */
    int list[PGCHIP_TYPE_END], list_count;
    /* exit step */
    bool branch_step;
    Mode back_to;
    bool param_from_list; /* the sub-menu came from the chip list */
    /* selections */
    int ax, ay; /* Select Area's anchor */
    bool picked[PGCHIP_PROGRAM_MAX][PGCHIP_MAIN_CAP * PGCHIP_MAIN_CAP];
    int pick_program;
    int range_cursor;
    UiMenu range_menu; /* mode 0x11's CTopMenuWnd */
    bool range_from_pick;
    PgChipClip clip;
    bool moving;
    int src_program, sx0, sy0, sx1, sy1;
    /* questions and lists */
    UiAsk ask;
    int ask_kind;
    int card_cursor, counter_cursor;
    int macro_cursor, macro_help;
    bool macro_paste;     /* the block being pasted is a macro: back to the list after */
    const char *message;
    float t;
    /* the titles CSoftDesignMngr has pushed (menu_title.h), and the mode they're for */
    const char *title[MENU_TITLE_MAX];
    int title_count;
    Mode title_mode;
    int title_param; /* param_title() when the titles were last set */
    bool title_set;
    bool test_request; /* Start Test Program's Yes: soft_update returns SOFT_TEST once */
    /* Example Solution (mode 0x27): the list's rows (answers listed), the chosen one */
    UiPopup examples;
    int example_of[EXAMPLE_MAX];
    int example; /* the answer being asked about (modes 0x28-0x2A) */
    /* Copy from Card (modes 0x20-0x26): its menu, the save file chosen and this save's
     * cards kept aside while another save's are listed (CDataCarryInBackup +0x774) */
    UiPopup copy_menu, load_popup;
    SaveFiles files;
    bool from_save;
    OkeDataBase *own_cards;
} g;

/* ---- the areas' layout (CPgChipWnd::Create) ---- */

#define CELL 0x40
#define GAP 0x10
#define PITCH (CELL + GAP)
#define MARGIN 0x20
/* CPgChipWnd is at screen (0, 0) at zoom 1.0 (FUN_08a25f84): the areas at full size,
 * scrolled by moving the whole window (follow_cursor). The game never changes that
 * scale; the zoom levels below are the PC port's (docs/DESIGN.md, "zoom levels"). */
#define VIEW_X 0
#define VIEW_Y 0
#define CELL_IN (GAP + 0x1D) /* a cell's place in its area: 0x50 c + 0x2D (FUN_08a20840) */

static int area_w(int program)
{
    PgChipArea a = pgchip_area(&g.sw, program);
    return a.width;
}

/* An area's cell origin in the combined grid: sub 1 one column right of the main
 * area, sub 2 one row under sub 1 (CPgChipWnd::Create's FUN_08a1ef44 offsets). */
static void area_cell_origin(int program, int *x, int *y)
{
    *x = program ? area_w(0) + 1 : 0;
    *y = program == 2 ? area_w(1) + 1 : 0;
}

static int area_px(int program)
{
    int w = area_w(program);
    return w ? PITCH * w + GAP + 2 * MARGIN : 0;
}

static void area_px_origin(int program, int *x, int *y)
{
    *x = program ? area_px(0) : 0;
    *y = program == 2 ? area_px(1) : 0;
}

/* FUN_08a1da40: which area a combined cell is in, and its cell there. */
static int area_at(int gx, int gy, int *x, int *y)
{
    for (int p = 0; p < PGCHIP_PROGRAM_MAX; p++) {
        int w = area_w(p), ox, oy;
        if (!w)
            continue;
        area_cell_origin(p, &ox, &oy);
        if (gx >= ox && gy >= oy && gx < ox + w && gy < oy + w) {
            *x = gx - ox;
            *y = gy - oy;
            return p;
        }
    }
    return -1;
}

static int cursor_area(int *x, int *y)
{
    return area_at(g.cx, g.cy, x, y);
}

static PgChipCommand *cursor_chip(void)
{
    int x, y, p = cursor_area(&x, &y);
    if (p < 0)
        return NULL;
    PgChipArea a = pgchip_area(&g.sw, p);
    return pgchip_at(&a, x, y);
}

static void cell_px(int program, int x, int y, int *px, int *py)
{
    int ox, oy;
    area_px_origin(program, &ox, &oy);
    *px = ox + CELL_IN + PITCH * x;
    *py = oy + CELL_IN + PITCH * y;
}

/* The cursor moves a cell at a time and jumps the gap between areas; it stays put
 * when nothing lies that way. */
static bool move_cursor(int dx, int dy)
{
    int gw = area_w(0) + (area_w(1) ? area_w(1) + 1 : 0);
    int gh = area_w(0);
    if (area_w(2) && area_w(1) + 1 + area_w(2) > gh)
        gh = area_w(1) + 1 + area_w(2);
    int x = g.cx, y = g.cy, ax, ay;
    for (int i = 0; i < gw + gh; i++) {
        x += dx;
        y += dy;
        if (x < 0 || y < 0 || x >= gw || y >= gh)
            return false;
        if (area_at(x, y, &ax, &ay) >= 0) {
            g.cx = x;
            g.cy = y;
            return true;
        }
    }
    return false;
}

static void place_cursor(int program, int x, int y)
{
    int ox, oy;
    area_cell_origin(program, &ox, &oy);
    g.cx = ox + x;
    g.cy = oy + y;
}

/* ---- the mini-map's layout (CPgChipWnd::CInfoWnd::Create, FUN_08a2d4ec) ---- */

#define T_MINI_SIZE ADDR(0x08C20650u)   /* a cell's size by layout, s16 x, y */
#define T_MINI_OFFSET ADDR(0x08C206CEu) /* the first cell's offset in the map */
#define T_MINI_STEP ADDR(0x08C2074Cu)   /* the gap between cells */
#define T_MINI_START ADDR(0x08C205D0u)  /* where the layout's cells start in sd_minw0 */
#define T_MINI_DIR ADDR(0x08C204A0u)    /* an exit direction's column / row there, s32 */
#define T_MINI_KIND ADDR(0x08C20514u)   /* a chip kind's palette frame, s32 */
#define T_MINI_VIEW_IN ADDR(0x08C20D36u)  /* the visible frame's adjustments, s16 x, y */
#define T_MINI_VIEW_OUT ADDR(0x08C20D46u)
/* the game's CSoftPicture types are soft_pic's index + 4 (FUN_08a9d03c) */
#define SD(t) ((t) - 4)

static int rds16(uint32_t a)
{
    return (int16_t)rd16(a);
}

/* areaSizeToBaseType (FUN_08a1ff4c): a main area 4, 6 or 10 wide alone, or 15 with
 * two sub areas 7 wide; -1 for any other (the game asserts). */
static int minimap_base(int main, int sub1, int sub2)
{
    if (sub1 <= 0 && sub2 <= 0)
        return main == 4 ? 0 : main == 6 ? 1 : main == 10 ? 2 : -1;
    return main == 15 && sub1 == 7 && sub2 == 7 ? 3 : -1;
}

bool soft_minimap_layout(int main, int sub1, int sub2, int *base, int *x, int *y, int *w, int *h)
{
    int b = minimap_base(main, sub1, sub2);
    *base = b;
    if (b < 0)
        return false;
    int cols = sub1 > 0 ? main + 1 + sub1 : main, rows = sub2 > 0 ? sub1 + 1 + sub2 : main;
    uint32_t k = 4u * (uint32_t)b;
    *w = rds16(T_MINI_OFFSET + k) * 2 + (rds16(T_MINI_SIZE + k) + rds16(T_MINI_STEP + k)) * cols;
    *h = rds16(T_MINI_OFFSET + k + 2) * 2 + (rds16(T_MINI_SIZE + k + 2) + rds16(T_MINI_STEP + k + 2)) * rows;
    /* at least 0x40 square: a smaller map is centred in that */
    int fw = *w < 0x40 ? 0x40 - (0x40 - *w) / 2 : *w, fh = *h < 0x40 ? 0x40 - (0x40 - *h) / 2 : *h;
    *x = 0x1E0 - fw;
    *y = fh - *h;
    return true;
}

bool soft_minimap_back_size(int base, int *w, int *h)
{
    Picture *p = base >= 0 && base < 4 ? soft_pic(SD(39 + base)) : NULL;
    if (!p)
        return false;
    *w = picture_width(p);
    *h = picture_height(p);
    return true;
}

static bool minimap(int *base, int *x, int *y, int *w, int *h)
{
    return soft_minimap_layout(area_w(0), area_w(1), area_w(2), base, x, y, w, h);
}

/* FUN_08a2e854: the cursor's rectangle (at `cursor`, `size` long, on screen) is kept in
 * the box [lo, lo + len] by moving the window; returns the new scroll. */
int soft_scroll_box(int scroll, int cursor, int size, int lo, int len)
{
    int on_screen = cursor - scroll;
    if (on_screen < lo)
        return scroll - (lo - on_screen);
    if (on_screen + size > lo + len)
        return scroll + (on_screen + size - (lo + len));
    return scroll;
}

/* The box (CPgChipWnd::Create, for the cursor FUN_08a20494): 0x50 in from the left and
 * the top, to 0x10 short of the mini-map (at least 0x50 from the right), 0x70 high. */
static void scroll_box(int *x, int *w, int *y, int *h)
{
    int base, mx, my, mw, mh;
    if (!minimap(&base, &mx, &my, &mw, &mh))
        mx = 0x1E0;
    int right = 0x1F0 - mx;
    if (right < PITCH)
        right = PITCH;
    *x = PITCH;
    *w = 0x1E0 - PITCH - right;
    *y = PITCH;
    *h = 0x110 - 2 * PITCH;
}

static float zoom(void);
static bool g_zoom_home; /* back at 100 % from the port's zoom: scroll from (0, 0) */
/* The port's mini-map drag (docs/mod-features/minimap-drag.md): the view was moved
 * from the mini-map and stays there until the cursor moves (or the zoom changes). */
static struct {
    bool free;         /* the view is the mini-map's, not the cursor's */
    int cx, cy;        /* the cursor when it was moved */
    bool grab;         /* the left button is down on the mini-map */
    float dx, dy;      /* the pointer's place in the white frame, map pixels */
} g_mini;
static void grid_px(int *w, int *h);
static void fit_box(int *x, int *y, int *w, int *h);

static void follow_cursor(float dt)
{
    int x, y, p = cursor_area(&x, &y), from;
    if (p < 0)
        return;
    /* the port's mouse: the view holds still while the left button is down on a cell,
     * so the cells don't slide under the pointer (except while an area is dragged out,
     * where the view still follows its corner) */
    if (mouse_dragging(&g.cx, &from) && g.mode != M_RANGE)
        return;
    if (g_mini.free) { /* moved from the mini-map: held until the cursor moves */
        if (g.cx == g_mini.cx && g.cy == g_mini.cy)
            return;
        g_mini.free = false;
    }
    int px, py, bx, bw, by, bh;
    cell_px(p, x, y, &px, &py);
    scroll_box(&bx, &bw, &by, &bh);
    /* the game moves the window at once as its cursor glides to the cell; the port
     * moves the cursor at once and eases the window (a stand-in for the glide) */
    float tx, ty, s = zoom();
    if (s == 1.0f) { /* the game's view */
        if (g_zoom_home) { /* leaving the port's zoom: as if scrolled from (0, 0) */
            g.view_x = g.view_y = 0.0f;
            g_zoom_home = false;
        }
        tx = (float)soft_scroll_box((int)(g.view_x + 0.5f), px, CELL, bx, bw);
        ty = (float)soft_scroll_box((int)(g.view_y + 0.5f), py, CELL, by, bh);
    } else { /* zoomed out (the port's): the same box, in screen pixels */
        tx = (float)soft_scroll_box((int)(g.view_x * s + 0.5f), (int)(px * s), (int)(CELL * s + 0.5f), bx, bw) / s;
        ty = (float)soft_scroll_box((int)(g.view_y * s + 0.5f), (int)(py * s), (int)(CELL * s + 0.5f), by, bh) / s;
        /* a side that fits on screen is centred instead (always, under Fit) */
        int gw, gh, fx, fy, fw, fh;
        grid_px(&gw, &gh);
        fit_box(&fx, &fy, &fw, &fh);
        if (gw * s <= fw)
            tx = -(fx + (fw - gw * s) / 2) / s;
        if (gh * s <= fh)
            ty = -(fy + (fh - gh * s) / 2) / s;
    }
    float k = dt * 12.0f > 1.0f ? 1.0f : dt * 12.0f;
    g.view_x += (tx - g.view_x) * k;
    g.view_y += (ty - g.view_y) * k;
}

/* ---- the PC port's zoom levels (not in the game) ---- */

/* The fixed levels; SOFT_ZOOM_FIT is the whole grid. Level 0 is the game's view. */
static const float k_zoom[SOFT_ZOOM_FIT] = {1.0f, 0.75f, 0.5f, 1.0f / 3.0f};
static int g_zoom; /* outside g: kept while the game runs (soft_open clears g) */

/* Where Fit puts the grid: under the title band, over the help line (UI_HELP_Y),
 * left of x 304 and of the mini-map at the top right (304 is where the port's old
 * status box began; kept so Fit's sizes don't change). */
#define FIT_TOP 24
#define FIT_BOTTOM 226
#define FIT_RIGHT (480 - 172 - 4)

float soft_zoom_fit(int grid_w, int grid_h, int box_w, int box_h)
{
    if (grid_w <= 0 || grid_h <= 0 || box_w <= 0 || box_h <= 0)
        return 1.0f;
    float sx = (float)box_w / (float)grid_w, sy = (float)box_h / (float)grid_h;
    float s = sx < sy ? sx : sy;
    return s > 1.0f ? 1.0f : s;
}

float soft_zoom_scale(int level, float fit)
{
    if (level >= 0 && level < SOFT_ZOOM_FIT && k_zoom[level] > fit)
        return k_zoom[level];
    return fit;
}

int soft_zoom_next(int level, float fit)
{
    for (int i = 0; i < SOFT_ZOOM_LEVELS; i++) {
        level = (level + 1) % SOFT_ZOOM_LEVELS;
        if (level == SOFT_ZOOM_FIT || k_zoom[level] > fit)
            return level;
    }
    return 0;
}

/* The three areas' extent in the areas' pixels (sub 1 right of the main area, sub 2
 * under sub 1). */
static int width_px(int w)
{
    return w > 0 ? PITCH * w + GAP + 2 * MARGIN : 0; /* area_px's rule */
}

void soft_grid_px(int main, int sub1, int sub2, int *w, int *h)
{
    *w = width_px(main) + (sub1 > 0 ? width_px(sub1) : 0);
    int side = sub1 > 0 ? width_px(sub1) + width_px(sub2) : 0;
    *h = width_px(main) > side ? width_px(main) : side;
}

static void grid_px(int *w, int *h)
{
    soft_grid_px(area_w(0), area_w(1), area_w(2), w, h);
}

static void fit_box(int *x, int *y, int *w, int *h)
{
    int base, mx, my, mw, mh, right = FIT_RIGHT;
    if (minimap(&base, &mx, &my, &mw, &mh) && mx < right)
        right = mx;
    *x = 4;
    *y = FIT_TOP;
    *w = right - 4 - *x;
    *h = FIT_BOTTOM - *y;
}

static float zoom_fit(void)
{
    int gw, gh, bx, by, bw, bh;
    grid_px(&gw, &gh);
    fit_box(&bx, &by, &bw, &bh);
    return soft_zoom_fit(gw, gh, bw, bh);
}

static float zoom(void)
{
    return g_zoom ? soft_zoom_scale(g_zoom, zoom_fit()) : 1.0f;
}

/* The modes that show the grid with its cursor, where SELECT changes the zoom (no
 * Software Setup mode reads SELECT in the game). */
static bool zoom_mode(void)
{
    switch (g.mode) {
    case M_EDIT: case M_PICK: case M_RANGE: case M_PASTE: case M_START: return true;
    default: return false;
    }
}

/* ---- the PC port's mini-map drag (docs/mod-features/minimap-drag.md) ----
 * The white frame on the mini-map (draw_minimap) is the screen's part of the grid. A
 * left press inside it grabs it; a press elsewhere on the map centres it there; while
 * the button is held the view follows the pointer. The view can go as far as the
 * cursor alone could take it (first cell at the box's left / top edge, last cell at
 * its right / bottom: follow_cursor's scroll box), no further. */

/* The mapping draw_minimap uses: frame x = a + view_x * k (and y), frame size w, h. */
typedef struct MiniMap {
    float ax, kx, ay, ky, w, h;
} MiniMap;

static bool minimap_map(MiniMap *m)
{
    int base, mx, my, mw, mh;
    if (!minimap(&base, &mx, &my, &mw, &mh))
        return false;
    uint32_t k = 4u * (uint32_t)base;
    int ox = rds16(T_MINI_OFFSET + k), oy = rds16(T_MINI_OFFSET + k + 2);
    int gw = (area_w(1) ? area_px(0) + area_px(1) : area_px(0)) - 0x40;
    int gh = (area_w(2) ? area_px(1) + area_px(2) : area_px(0)) - 0x40;
    int iw = mw - 2 * ox, ih = mh - 2 * oy;
    if (gw <= 0 || gh <= 0)
        return false;
    float s = zoom();
    int ax0 = rds16(T_MINI_VIEW_IN + k), ay0 = rds16(T_MINI_VIEW_IN + k + 2);
    int ax1 = rds16(T_MINI_VIEW_OUT + k), ay1 = rds16(T_MINI_VIEW_OUT + k + 2);
    m->kx = (float)iw / (float)gw;
    m->ky = (float)ih / (float)gh;
    m->ax = (float)(mx + ox + ax0) - 0x1D * m->kx;
    m->ay = (float)(my + oy + ay0) - 0x1D * m->ky;
    m->w = (float)iw * (0x1E0 / s) / (float)gw - ax0 - ax1;
    m->h = (float)ih * (0x110 / s) / (float)gh - ay0 - ay1;
    return true;
}

/* The views the cursor can scroll to, in the areas' pixels, per side; false for a side
 * the zoom centres (it fits on screen). */
static bool view_range(bool vertical, float *lo, float *hi)
{
    float s = zoom();
    int bx, bw, by, bh;
    scroll_box(&bx, &bw, &by, &bh);
    if (s != 1.0f) {
        int gw, gh, fx, fy, fw, fh;
        grid_px(&gw, &gh);
        fit_box(&fx, &fy, &fw, &fh);
        if (vertical ? gh * s <= fh : gw * s <= fw)
            return false;
    }
    int cols = area_w(1) ? area_w(0) + 1 + area_w(1) : area_w(0);
    int rows = area_w(2) ? area_w(1) + 1 + area_w(2) : area_w(0);
    int first = 1 << 30, last = -(1 << 30);
    for (int gy = 0; gy < rows; gy++)
        for (int gx = 0; gx < cols; gx++) {
            int x, y, p = area_at(gx, gy, &x, &y), px, py;
            if (p < 0)
                continue;
            cell_px(p, x, y, &px, &py);
            int v = vertical ? py : px;
            first = v < first ? v : first;
            last = v > last ? v : last;
        }
    if (first > last)
        return false;
    float b0 = (float)(vertical ? by : bx), bl = (float)(vertical ? bh : bw), cell = CELL * s;
    float a = (first * s - b0) / s, b = (last * s + cell - b0 - bl) / s;
    *lo = a < b ? a : b;
    *hi = a < b ? b : a;
    return true;
}

static bool grid_mouse_mode(void);

static void minimap_drag(void)
{
    int i, px, py;
    MiniMap m;
    if (!grid_mouse_mode() || !mouse_dragging(&g_mini, &i) || !mouse_pos(&px, &py) || !minimap_map(&m)) {
        g_mini.grab = false;
        return;
    }
    if (!g_mini.grab) { /* the press: inside the frame grabs it, elsewhere centres it */
        float fx = m.ax + g.view_x * m.kx, fy = m.ay + g.view_y * m.ky;
        bool inside = px >= fx && py >= fy && px < fx + m.w && py < fy + m.h;
        g_mini.dx = inside ? px - fx : m.w / 2.0f;
        g_mini.dy = inside ? py - fy : m.h / 2.0f;
        g_mini.grab = true;
    }
    float lo, hi, vx = g.view_x, vy = g.view_y;
    if (view_range(false, &lo, &hi))
        vx = SDL_clamp(((float)px - g_mini.dx - m.ax) / m.kx, lo, hi);
    if (view_range(true, &lo, &hi))
        vy = SDL_clamp(((float)py - g_mini.dy - m.ay) / m.ky, lo, hi);
    if (vx != g.view_x || vy != g.view_y) {
        g.view_x = vx;
        g.view_y = vy;
        g_zoom_home = false;
    }
    g_mini.free = true;
    g_mini.cx = g.cx;
    g_mini.cy = g.cy;
}

/* ---- the PC port's mouse on the grid (docs/mod-features/mouse-chip-grid.md) ----
 * Each cell is a target (owner &g.cx, index gy * 256 + gx in the combined grid). A
 * press on another cell moves the cursor there; a click in place on the cursor's own
 * cell is circle (sent when the button comes up, so a press can start a drag); a
 * press on one cell let go over another is a drop. */

#define CELL_ID(gx, gy) ((gy) * 256 + (gx))
enum { GM_NONE, GM_CELL, GM_DROP };
static bool g_press_on_cursor;
static int g_drop_x, g_drop_y; /* GM_DROP: where the drag began */

static bool grid_mouse_mode(void);

static int grid_mouse(int *gx, int *gy)
{
    int id, from, to;
    if (mouse_take(&g.cx, &id)) {
        *gx = id % 256;
        *gy = id / 256;
        g_press_on_cursor = *gx == g.cx && *gy == g.cy;
        if (!g_press_on_cursor)
            return GM_CELL; /* (a quick click's release is in place: nothing more) */
    }
    if (mouse_release(&g.cx, &from, &to)) {
        bool confirm = from == to && g_press_on_cursor;
        g_press_on_cursor = false;
        if (confirm) {
            mouse_confirm();
        } else if (from != to) {
            g_drop_x = from % 256;
            g_drop_y = from / 256;
            *gx = to % 256;
            *gy = to / 256;
            return GM_DROP;
        }
    }
    return GM_NONE;
}

/* The modes whose grid cells take the port's mouse. */
static bool grid_mouse_mode(void)
{
    return zoom_mode() || g.mode == M_CONNECT || g.mode == M_DEFORM;
}

/* ---- edits ---- */

static void backup(void)
{
    g.undo = g.sw; /* CPgChipAreaBufferBackup: one step */
    g.has_undo = true;
}

static void error_se(void)
{
    sound_se(0xF, 1.0f);
}

/* ---- the menu (setupTopMenu) ---- */

enum {
    ITEM_EDIT, ITEM_UNDO, ITEM_AREA, ITEM_TEST, ITEM_START, ITEM_COUNTER, ITEM_MACRO, ITEM_COPY,
    ITEM_EXAMPLE, ITEM_DELETE_ALL, ITEMS,
    ITEM_LIBRARY = 100 /* the port's Chip Grid Library: not one of the game's items */
};
#define LIBRARY_HELP "Save chip grids to a library and load them into any OKE.\n(PC port feature)"

#define LIMIT_SOFTWARE 0x22 /* CMenuLimitDataBase word 0x22 + item (FUN_0895e554 at +0x88) */

/* FUN_08a83778's filter (FUN_08933538): the answers whose lesson card is open. */
/* The port's mouse: a chip dragged from (g_drop_x, g_drop_y) to the cell (gx, gy)
 * moves there, as Select Area + Move would move it (the exits are kept: they are
 * directions). An empty cell or a Return takes it (a Return is overwritten, as Move
 * overwrites it); onto a cell holding a chip it gives the error sound instead. */
static void drop_chip(int gx, int gy)
{
    int fx, fy, tx, ty;
    int fp = area_at(g_drop_x, g_drop_y, &fx, &fy), tp = area_at(gx, gy, &tx, &ty);
    if (fp < 0 || tp < 0)
        return;
    PgChipArea fa = pgchip_area(&g.sw, fp), ta = pgchip_area(&g.sw, tp);
    const PgChipCommand *c = pgchip_at(&fa, fx, fy), *d = pgchip_at(&ta, tx, ty);
    if (!c || !pgchip_is_chip(c)) { /* nothing to drag: the cursor goes where it ended */
        g.cx = gx;
        g.cy = gy;
        return;
    }
    if (!d || pgchip_is_chip(d)) { /* empty cells and Returns take it (Move's rule) */
        error_se();
        return;
    }
    backup();
    pgchip_clip_take(&g.clip, &fa, fx, fy, fx, fy);
    pgchip_erase_rect(&g.sw, fp, fx, fy, fx, fy);
    pgchip_clip_paste(&g.sw, tp, &g.clip, tx, ty);
    g.cx = gx;
    g.cy = gy;
    sound_se(SE_DECIDE, 1.0f);
    SDL_Log("[soft] mouse: chip dragged from %d (%d, %d) to %d (%d, %d)", fp, fx, fy, tp, tx, ty);
}

static int examples_listed(void)
{
    int n = 0;
    for (int i = 0; i < soft_example_count(); i++) {
        const SoftExample *e = soft_example_get(i);
        if (e->copy_type >= 0 && e->copy_type <= 2 && lesson_answer_open(lesson_card_numbered(e->lecture)))
            n++;
    }
    return n;
}

static void build_menu(void)
{
    UiMenu old = g.menu;
    ui_menu_init(&g.menu, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int id = 0; id < ITEMS; id++) {
        if (!savedata_menu_limit(LIMIT_SOFTWARE + id))
            continue;
        ui_menu_add(&g.menu, sstr(0x12 + id), id, 0x231 + id, PART_BF_MENB2, PART_BF_MENL2);
        g.menu.item[g.menu.count - 1].guide = LIMIT_SOFTWARE + id + 1; /* FUN_0893aca0: (3, id) */
        g.menu.item[g.menu.count - 1].is_new = savedata_menu_limit(LIMIT_SOFTWARE + id) == 2; /* FUN_08a79edc */
        if (id == ITEM_EXAMPLE && !examples_listed()) { /* FUN_08a83778: none to list */
            g.menu.item[g.menu.count - 1].disabled = true;
            g.menu.item[g.menu.count - 1].help = 0x2A2;
        }
    }
    /* The port's Chip Grid Library (docs/mod-features/chip-grid-library.md), last. With
     * eleven items the buttons go 18 apart, not 19, so the last stays above the help
     * window (the game never has more than ten). */
    ui_menu_add(&g.menu, chiplib_screen_title(), ITEM_LIBRARY, -1, PART_BF_MENB2, PART_BF_MENL2);
    if (g.menu.count > 10)
        g.menu.pitch = 18;
    ui_menu_keep(&g.menu, &old);
}

void soft_refresh(void) { build_menu(); }

/* Mode 0x11's menu: a CTopMenuWnd like the editor's own (parts 8 / 9 at (0, the title
 * band + 4), items 0x18 - 5 apart) holding Move, Copy, Delete and Save Macro
 * (CSoftString 0x1C-0x1F), as PPSSPP shows it. */
static void open_range_menu(bool from_pick)
{
    g.range_from_pick = from_pick;
    g.range_cursor = 0;
    ui_menu_init(&g.range_menu, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int i = 0; i < 4; i++)
        ui_menu_add(&g.range_menu, sstr(0x1C + i), i, -1, PART_BF_MENB2, PART_BF_MENL2);
    ui_menu_open(&g.range_menu);
    g.mode = M_RANGE_MENU;
}

/* ---- the title bands ---- */

/* The chip's title (FUN_08a8a284 -> FUN_08a8a220): its short name, else its name;
 * none for Return (0x35) and blanks. */
static const char *chip_title(int type)
{
    if (!pgchip_valid_type(type) || type == PGCHIP_RETURN)
        return NULL;
    const char *s = ptr_string(T_CHIP_SHORT, type);
    return s && *s ? s : chip_name(type);
}

/* CSoftDesignMngr::pushMenuTitle (FUN_08a8a11c): a title already in the stack pops
 * back to it, a new one is pushed. */
static void title_push(const char *t)
{
    if (!t || !*t)
        return;
    for (int i = g.title_count - 1; i >= 0; i--)
        if (strcmp(g.title[i], t) == 0) {
            g.title_count = i + 1;
            return;
        }
    if (g.title_count < MENU_TITLE_MAX)
        g.title[g.title_count++] = t;
}

/* What each mode's setup pushes, from the mode switch FUN_08a7a... (case n calls the
 * setup that pushes): 0x10 the menu and 0x1F the macro list "Software Setup" (8);
 * 3 Edit Chips, 6 the picked chips and 0x12 the chip list "Edit Chips" (0x12); 4 / 5
 * Select Area (0x14); 0x11 the range menu 0x14 after an area, else 0x12; 7 / 10 Move
 * (0x1C), 8 / 0xB Copy (0x1D); 0xE Paste Macro (0x18); 0xF Move Start Location
 * (0x16); 0x13 the parameters and 0x1A the exits the chip's title (FUN_08a8a284),
 * the range / direction / elevation editors 0x25 / 0x26 / 0x27 over it;
 * 0x1D / 0x1E saving a macro 0x14 / 0x12; the card list "From Another OKE Card"
 * (0x20) or another save's (0x21). The questions, counters and keyboards push nothing. */
static void title_for_mode(void)
{
    const PgChipCommand *c;
    switch (g.mode) {
    case M_MENU: case M_MACROS: title_push(sstr(8)); break;
    /* the card lists' cross sets "Software Setup" (8) as it goes back to mode 0x20
     * (FUN_08a7eed0 / FUN_08a7f154); mode 0x23 sets it too (FUN_08a7c3ac) */
    case M_COPY_MENU: case M_LOAD_KIND: case M_LOAD_LIST: case M_LOAD_READ: title_push(sstr(8)); break;
    case M_EDIT: case M_PICK: case M_SELECT: case M_DEFORM: title_push(sstr(0x12)); break;
    case M_RANGE: title_push(sstr(0x14)); break;
    case M_RANGE_MENU: case M_MACRO_SAVE: title_push(sstr(g.range_from_pick ? 0x12 : 0x14)); break;
    case M_PASTE: title_push(sstr(g.macro_paste ? 0x18 : g.moving ? 0x1C : 0x1D)); break;
    case M_START: title_push(sstr(0x16)); break;
    case M_CARDS: title_push(sstr(g.from_save ? 0x21 : 0x20)); break;
    case M_LIBRARY: title_push(chiplib_screen_title()); break;
    case M_PARAM:
        if (g.param_from_list && g.list_count > 0) {
            title_push(chip_title(g.list[g.list_cursor]));
            break;
        }
        /* fall through */
    case M_CONNECT:
        c = cursor_chip();
        if (c)
            title_push(chip_title(pgchip_type(c)));
        break;
    default: break;
    }
}

int soft_titles(MenuTitle *out, int max)
{
    int pt = g.mode == M_PARAM ? param_title() : -1;
    if (!g.title_set || g.title_mode != g.mode || g.title_param != pt) {
        g.title_set = true;
        g.title_mode = g.mode;
        g.title_param = pt;
        title_for_mode();
        if (pt >= 0) /* the editors' own titles (FUN_08a7b620 / b748 / b858) */
            title_push(sstr(pt));
    }
    int n = 0;
    for (int i = 0; i < g.title_count && n < max; i++)
        out[n++] = (MenuTitle){g.title[i], MTW_COLOR_OKE_DESIGN};
    return n;
}

void soft_open(int card)
{
    memset(&g, 0, sizeof g);
    memset(&g_mini, 0, sizeof g_mini);
    g.card = card;
    g.sw = savedata_card(card)->software;
    pgchip_normalize(&g.sw);
    place_cursor(0, g.sw.start[0] >= 0 && g.sw.start[0] < area_w(0) ? g.sw.start[0] : 0, 0);
    build_menu();
    ui_menu_open(&g.menu);
    g.mode = M_MENU;
    g.page = savedata_chip_page();
    /* a level kept from a bigger program that this one doesn't need becomes Fit */
    if (g_zoom > 0 && g_zoom < SOFT_ZOOM_FIT && soft_zoom_next(g_zoom - 1, zoom_fit()) != g_zoom)
        g_zoom = SOFT_ZOOM_FIT;
    SDL_Log("[soft] Software Setup (CSoftDesignMngr), card %d: main %d x %d, subs %d / %d", card + 1, area_w(0),
            area_w(0), area_w(1), area_w(2));
}

void soft_resume(void)
{
    music_design();
    g.message = NULL;
    ui_menu_open(&g.menu);
}

static void close_editor(void)
{
    OkeDataBase *card = savedata_card_edit(g.card);
    pgchip_normalize(&g.sw);
    if (card && memcmp(&card->software, &g.sw, sizeof g.sw)) {
        card->software = g.sw;
        SDL_Log("[soft] card %d: the edited program written back", g.card + 1);
    }
}

/* ---- the parameter sub-menu (mode 0x13, oke_param.c) ---- */

static void open_param(const PgChipCommand *chip, bool from_list)
{
    param_open(chip, &g.sw, savedata_card(g.card));
    g.param_from_list = from_list;
    g.mode = M_PARAM;
    battle_menu_field(0x21, pgchip_type(chip)); /* a lesson's script by chip (FUN_08a7d324) */
}

static void open_list(void);
static void enter_connect(void);

/* UpdateModeSubMenu's ends: Confirm puts the chip on the cell and goes on to its
 * exits; cross keeps the chip as the type's default and goes back, putting it on the
 * cell only when it came from one (FUN_08a854fc). */
static void update_param(float dt)
{
    ParamResult r = param_update(dt);
    if (r == PARAM_OPEN)
        return;
    const PgChipCommand *chip = param_chip();
    int x, y, p = cursor_area(&x, &y);
    if (r == PARAM_CANCEL && g.param_from_list) {
        savedata_set_chip_default(chip);
        g.mode = M_SELECT;
        return;
    }
    PgChipCommand *cell = cursor_chip();
    if (!g.param_from_list && cell && !memcmp(cell, chip, sizeof *cell)) {
        /* unchanged: nothing to undo */
    } else {
        backup();
        if (p < 0 || !pgchip_place(&g.sw, p, x, y, chip)) {
            error_se();
            g.mode = M_EDIT;
            return;
        }
        SDL_Log("[soft] %s (0x%02X) at %d (%d, %d): %02X %02X %02X %02X %02X %02X", chip_name(pgchip_type(chip)),
                pgchip_type(chip), p, x, y, chip->b[2], chip->b[3], chip->b[4], chip->b[5], chip->b[6], chip->b[7]);
    }
    if (r == PARAM_CANCEL) {
        savedata_set_chip_default(chip); /* FUN_08a1cbd8 */
        g.mode = M_EDIT;
        return;
    }
    /* Confirm (FUN_08a87894, item 0) pops the menu and pushes the exit step (0x1A)
     * whichever way the menu was opened: from the chip list or from a chip on the grid
     * (the owner's PPSSPP shot of Edit Chips after a Move Reticle edit is the step
     * after this one, circle on the exits). */
    enter_connect();
}

/* ---- the chip list (CPgChipSelectWnd) ---- */

/* CPgChipSelectWnd (FUN_08a16bc8, FUN_08a151f0): each page is a scrolling list of
 * 6 columns of chips at full size (0x40 a cell, FUN_08a0bd64 / FUN_08a0bd6c, zoom
 * 1.0), in a window 6 x 0x40 + 0x13 wide and 0xB6 high at y 0x16. Where the tabs
 * and the view sit inside it is the port's. */
#define LIST_COLS 6
#define LIST_CELL 0x40
#define LIST_W (LIST_COLS * LIST_CELL + 0x13)
#define LIST_H 0xB6
#define LIST_SHOWN 2 /* rows wholly in view */

/* FUN_08a155f8: types 1..0x34 the save has unlocked (FUN_0889ecdc: owned in Story
 * Mode, all of them outside it), on page 4 or their kind's page. */
static void build_list(void)
{
    g.list_count = 0;
    for (int t = 1; t < PGCHIP_RETURN; t++)
        if (savedata_chip_unlocked(t) && (g.page == 4 || pgchip_kind(t) == g.page))
            g.list[g.list_count++] = t;
    g.list_cursor = savedata_chip_page_cursor(g.page);
    if (g.list_cursor < 0 || g.list_cursor >= g.list_count)
        g.list_cursor = 0;
    g.list_top = SDL_max(0, g.list_cursor / LIST_COLS - (LIST_SHOWN - 1));
}

static void open_list(void)
{
    g.page = savedata_chip_page();
    build_list();
    g.mode = M_SELECT;
}

static void update_list(void)
{
    int old_page = g.page, old = g.list_cursor, hit;
    if (mouse_take(&g.page, &hit)) /* the port's mouse: a tab */
        g.page = hit;
    else if (pad_pressed(PSP_CTRL_RTRIGGER))
        g.page = (g.page + 1) % CHIP_PAGES;
    else if (pad_pressed(PSP_CTRL_LTRIGGER))
        g.page = (g.page + CHIP_PAGES - 1) % CHIP_PAGES;
    if (g.page != old_page) {
        savedata_set_chip_page(g.page);
        build_list();
        sound_se(SE_CURSOR, 1.0f);
        return;
    }
    if ((mouse_click(&g.list, &hit) || mouse_hover(&g.list, &hit)) && hit < g.list_count)
        g.list_cursor = hit; /* the port's mouse: a chip */
    int x = g.list_cursor % LIST_COLS, y = g.list_cursor / LIST_COLS;
    if (pad_repeat(PSP_CTRL_LEFT) && x > 0)
        x--;
    else if (pad_repeat(PSP_CTRL_RIGHT) && x < LIST_COLS - 1 && g.list_cursor + 1 < g.list_count)
        x++;
    else if (pad_repeat(PSP_CTRL_UP) && y > 0)
        y--;
    else if (pad_repeat(PSP_CTRL_DOWN) && (y + 1) * LIST_COLS + x < g.list_count)
        y++;
    g.list_cursor = y * LIST_COLS + x;
    if (y < g.list_top) /* the list scrolls to keep the cursor's row in view */
        g.list_top = y;
    else if (y >= g.list_top + LIST_SHOWN)
        g.list_top = y - LIST_SHOWN + 1;
    if (g.list_cursor != old) {
        savedata_set_chip_page_cursor(g.page, g.list_cursor);
        sound_se(SE_CURSOR, 1.0f);
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = M_EDIT;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || !g.list_count)
        return;
    /* The chip comes from the remembered defaults (the select window's area is
     * built on them) and goes straight onto the cell (BeginModeEditConnection). */
    int x0, y0, p = cursor_area(&x0, &y0);
    PgChipCommand chip = *savedata_chip_default(g.list[g.list_cursor]);
    if (p >= 0 && param_has(pgchip_type(&chip))) { /* its parameters first (mode 0x13) */
        sound_se(SE_DECIDE, 1.0f);
        open_param(&chip, true);
        return;
    }
    backup();
    if (p < 0 || !pgchip_place(&g.sw, p, x0, y0, &chip)) {
        error_se();
        g.mode = M_EDIT;
        return;
    }
    SDL_Log("[soft] placed %s (0x%02X) at %d (%d, %d)", chip_name(pgchip_type(&chip)), pgchip_type(&chip), p, x0, y0);
    sound_se(SE_DECIDE, 1.0f);
    enter_connect();
}

static void enter_connect(void)
{
    g.branch_step = false;
    g.back_to = M_EDIT;
    g.mode = M_CONNECT;
}

/* ---- the exit step (UpdateModeEditConnection) ---- */

/* FUN_08a809ac: a direction from the d-pad (two keys make a diagonal). */
static int pad_direction(void)
{
    int dx = 0, dy = 0;
    bool fresh = pad_repeat(PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
    if (!fresh)
        return -1;
    if (pad_held(PSP_CTRL_LEFT))
        dx--;
    if (pad_held(PSP_CTRL_RIGHT))
        dx++;
    if (pad_held(PSP_CTRL_UP))
        dy--;
    if (pad_held(PSP_CTRL_DOWN))
        dy++;
    for (int d = 0; d < PGCHIP_DIRS; d++)
        if (pgchip_dir_step[d][0] == dx && pgchip_dir_step[d][1] == dy)
            return d;
    return -1;
}

static void finish_connect(void)
{
    const PgChipCommand *c = cursor_chip();
    if (c && pgchip_is_chip(c))
        savedata_set_chip_default(c); /* FUN_08a1cbd8 */
    g.mode = g.back_to;
}

static void update_connect(void)
{
    int x, y, p = cursor_area(&x, &y);
    PgChipCommand *c = cursor_chip();
    if (p < 0 || !c || !pgchip_is_chip(c)) {
        g.mode = M_EDIT;
        return;
    }
    int mx, my; /* the port's mouse: the exit toward the cell clicked */
    if (grid_mouse(&mx, &my) == GM_CELL) {
        int dx = SDL_clamp(mx - g.cx, -1, 1), dy = SDL_clamp(my - g.cy, -1, 1);
        for (int d = 0; d < PGCHIP_DIRS; d++)
            if (pgchip_dir_step[d][0] == dx && pgchip_dir_step[d][1] == dy) {
                if (pgchip_set_exit(&g.sw, p, x, y, g.branch_step, d))
                    sound_se(0x10, 1.0f);
                break;
            }
        return;
    }
    bool judge = pgchip_kind(pgchip_type(c)) == 1;
    if (!g.branch_step) {
        if (pad_pressed(PSP_CTRL_CROSS)) {
            if (judge) { /* on to the branch */
                g.branch_step = true;
                sound_se(0xE, 1.0f);
            } else {
                sound_se(0xE, 1.0f);
                finish_connect();
            }
            return;
        }
        if (pad_pressed(PSP_CTRL_CIRCLE)) {
            sound_se(0x12, 1.0f);
            finish_connect();
            return;
        }
    } else {
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(0xE, 1.0f);
            finish_connect();
            return;
        }
        if (pad_pressed(PSP_CTRL_CIRCLE)) { /* back to the default exit */
            g.branch_step = false;
            sound_se(0x12, 1.0f);
            return;
        }
    }
    bool turned = false;
    if (pad_pressed(PSP_CTRL_RTRIGGER))
        turned = pgchip_turn_exit(&g.sw, p, x, y, g.branch_step, 1);
    else if (pad_pressed(PSP_CTRL_LTRIGGER))
        turned = pgchip_turn_exit(&g.sw, p, x, y, g.branch_step, -1);
    else {
        int d = pad_direction();
        if (d >= 0)
            turned = pgchip_set_exit(&g.sw, p, x, y, g.branch_step, d);
    }
    if (turned)
        sound_se(0x10, 1.0f);
}

/* ---- Pull and Drag (mode 0xD, CPgChipWnd mode 6) ----
 * Square held on a cell (FUN_08a7d644 -> FUN_08a7b1b4): arrows (CPgChipWnd's object at
 * +0x3B4, FUN_08a2429c / FUN_08a2432c, drawn by FUN_08a32bb8) show the directions
 * the deform allows (pgchip_deform.c). With an empty cell under the cursor it is Pull:
 * each arrow points from a chip next to the cursor in towards it. With a chip it is
 * Drag: the arrows point from the chip to the cells it can go to. A d-pad press (the
 * chord, so two keys make a diagonal) in an arrow's direction does it at once
 * (FUN_08a2ad48), with an undo step; the opposite direction, square still held, takes
 * it back. Letting go of square (FUN_08a7e048) keeps it and goes back to mode 3. */

/* CTimeValue: a value eased from a to b over T seconds (the game's exponential
 * curve, as in FUN_08a32bb8). */
typedef struct DeformTween {
    float a, b, t, T;
    bool on;
} DeformTween;

#define DEFORM_TIME (1.0f / 6.0f) /* DAT_08c1fa4c, DAT_08c1fa3c */

static void tw_set(DeformTween *w, float a, float b)
{
    *w = (DeformTween){a, b, 0.0f, DEFORM_TIME, true};
}

static float tw_val(const DeformTween *w)
{
    if (w->a == w->b || !(w->t > 0.0f))
        return w->a == w->b ? w->b : w->a;
    if (w->t < w->T)
        return ((expf(-4.0f) + 1.0f) - expf(-4.0f * w->t / w->T)) * (w->b - w->a) + w->a;
    return w->b;
}

static bool tw_done(const DeformTween *w)
{
    return !w->on || w->T <= w->t;
}

static void tw_step(DeformTween *w, float dt)
{
    if (!tw_done(w))
        w->t += dt;
}

static PgDeform g_deform;

static struct {
    int program, gx, gy; /* the area and the cursor's cell when square went down */
    bool drag;           /* the obj's +0x40: 1 Drag, 0 Pull */
    bool arrow[PGCHIP_DIRS], flag[PGCHIP_DIRS]; /* +0x4C, +0x6C */
    int chosen;                                 /* +0x8C: the direction done, -1 */
    DeformTween x[PGCHIP_DIRS], y[PGCHIP_DIRS], alpha[PGCHIP_DIRS]; /* +0x90, +0x168, +0x240 */
    DeformTween cx, cy, calpha;                                     /* +0x150, +0x228, +0x300 */
    DeformTween bright; /* the cursor's 1.0 / 0.6 (CPgChipCursor vtable +0x44, FUN_08a209e8) */
    bool bright_on;
    SoftwareDataBase before, undo_before; /* to take the step back */
    bool had_undo;
    bool middle;   /* the port's mouse: the middle button was down last frame */
    int mouse_dir; /* the port's mouse: where the pointer was, -2 unknown */
} g_pull = {.bright = {1.0f, 1.0f, 0.0f, 0.0f, false}, .bright_on = true};

/* A cell's place in the combined grid, in pixels (FUN_08a20840 / FUN_08a20888). */
static float grid_cell_px(int n)
{
    return (float)(PITCH * n + CELL_IN);
}

/* FUN_08a209e8: the cursor dims to 0.6 while a direction is done. */
static void cursor_bright(bool on)
{
    if (on == g_pull.bright_on)
        return;
    g_pull.bright_on = on;
    float from = tw_done(&g_pull.bright) ? (on ? 0.6f : 1.0f) : tw_val(&g_pull.bright);
    tw_set(&g_pull.bright, from, on ? 1.0f : 0.6f);
}

/* The port's mouse: the middle button holds square in Edit Chips (not in the game;
 * docs/mod-features/mouse-chip-grid.md). */
static bool middle_pressed(void)
{
    bool down = mouse_middle_held();
    bool pressed = down && !g_pull.middle;
    g_pull.middle = down;
    if (pressed) { /* on another cell: the cursor goes there first */
        int id;
        if (mouse_under(&g.cx, &id) && area_at(id % 256, id / 256, &(int){0}, &(int){0}) >= 0) {
            g.cx = id % 256;
            g.cy = id / 256;
        }
    }
    return pressed;
}

/* FUN_08a1c610 with FUN_08a2429c / FUN_08a2432c: scan and show the arrows. */
static void begin_deform(void)
{
    int x, y, p = cursor_area(&x, &y);
    g.mode = M_DEFORM;
    g_pull.program = p;
    g_pull.gx = g.cx;
    g_pull.gy = g.cy;
    g_pull.chosen = -1;
    g_pull.mouse_dir = -2;
    memset(g_pull.arrow, 0, sizeof g_pull.arrow);
    memset(g_pull.flag, 0, sizeof g_pull.flag);
    if (p < 0)
        return;
    PgChipArea a = pgchip_area(&g.sw, p);
    const PgChipCommand *c = pgchip_at(&a, x, y);
    g_pull.drag = c && pgchip_valid_type(pgchip_type(c)); /* FUN_089fcdf8: a Return drags too */
    int n = pgchip_deform_scan(&g_deform, &a, g_pull.drag ? 1 : 0, x, y);
    for (int k = 0; k < PGCHIP_DIRS && n > 0; k++) {
        if (!pgchip_deform_ok(&g_deform, k))
            continue;
        g_pull.arrow[k] = true;
        g_pull.flag[k] = pgchip_deform_flag(&g_deform, k);
        float x0 = grid_cell_px(g.cx), x1 = grid_cell_px(g.cx + pgchip_dir_step[k][0]);
        float y0 = grid_cell_px(g.cy), y1 = grid_cell_px(g.cy + pgchip_dir_step[k][1]);
        if (g_pull.drag) { /* in from the neighbour to the chip */
            tw_set(&g_pull.x[k], x1, x0);
            tw_set(&g_pull.y[k], y1, y0);
        } else { /* out from the cursor to the neighbour */
            tw_set(&g_pull.x[k], x0, x1);
            tw_set(&g_pull.y[k], y0, y1);
        }
        tw_set(&g_pull.alpha[k], 0.0f, 1.0f);
    }
    cursor_bright(true);
    SDL_Log("[soft] %s at (%d, %d) of area %d: %d direction(s)", g_pull.drag ? "drag" : "pull", x, y, p, n);
}

/* FUN_08a324a4: direction k done: its arrow slides with the chip, the others fade. */
static void choose_arrow(int k)
{
    float x0 = grid_cell_px(g_pull.gx), x1 = grid_cell_px(g_pull.gx + pgchip_dir_step[k][0]);
    float y0 = grid_cell_px(g_pull.gy), y1 = grid_cell_px(g_pull.gy + pgchip_dir_step[k][1]);
    if (g_pull.drag) {
        tw_set(&g_pull.cx, x0, x1);
        tw_set(&g_pull.cy, y0, y1);
    } else {
        tw_set(&g_pull.cx, x1, x0);
        tw_set(&g_pull.cy, y1, y0);
    }
    tw_set(&g_pull.calpha, 0.0f, 1.0f);
    for (int i = 0; i < PGCHIP_DIRS; i++)
        tw_set(&g_pull.alpha[i], tw_done(&g_pull.alpha[i]) ? 1.0f : tw_val(&g_pull.alpha[i]), 0.0f);
    g_pull.chosen = k;
}

/* FUN_08a32828: taken back: the arrows come back. */
static void unchoose_arrow(void)
{
    int k = g_pull.chosen;
    for (int i = 0; i < PGCHIP_DIRS; i++) {
        if (!g_pull.arrow[i])
            continue;
        if (i == k) {
            float x0 = grid_cell_px(g_pull.gx), x1 = grid_cell_px(g_pull.gx + pgchip_dir_step[i][0]);
            float y0 = grid_cell_px(g_pull.gy), y1 = grid_cell_px(g_pull.gy + pgchip_dir_step[i][1]);
            tw_set(&g_pull.x[i], g_pull.drag ? x1 : x0, g_pull.drag ? x0 : x1);
            tw_set(&g_pull.y[i], g_pull.drag ? y1 : y0, g_pull.drag ? y0 : y1);
        }
        tw_set(&g_pull.alpha[i], 0.0f, 1.0f);
    }
    tw_set(&g_pull.calpha, tw_done(&g_pull.calpha) ? 1.0f : tw_val(&g_pull.calpha), 0.0f);
    g_pull.chosen = -1;
}

/* The deform leaves the chips' own bits as they were; the port works out bit 6 (an
 * arrow comes in) and bit 7 (no error) again for the whole area, so the faces show
 * the new connections (the game redoes bit 6 on Drag's new cell, FUN_08a1e2ac). */
static void refresh_bits(int program)
{
    PgChipArea a = pgchip_area(&g.sw, program);
    bool subs = pgchip_has_subs(&g.sw);
    for (int y = 0; y < a.width; y++)
        for (int x = 0; x < a.width; x++) {
            pgchip_update_connected(&a, x, y);
            pgchip_update_enabled(&a, program, subs, x, y);
        }
}

/* FUN_08a2ad48: a direction while square is held. */
static void deform_press(int dir)
{
    if (dir < 0 || dir >= PGCHIP_DIRS || g_pull.program < 0)
        return;
    int k = g_pull.drag ? dir : (dir + 4) & 7; /* Pull: the arrow pointing that way */
    if (g_pull.chosen < 0) {
        if (!pgchip_deform_ok(&g_deform, k))
            return;
        SoftwareDataBase keep = g.sw;
        PgChipArea a = pgchip_area(&g.sw, g_pull.program);
        if (!pgchip_deform_apply(&g_deform, &a, k)) { /* (the game puts the undo step back) */
            g.sw = keep;
            SDL_Log("[soft] %s %d: the deform failed", g_pull.drag ? "drag" : "pull", k);
            return;
        }
        refresh_bits(g_pull.program);
        g_pull.before = keep;
        g_pull.undo_before = g.undo;
        g_pull.had_undo = g.has_undo;
        g.undo = keep; /* FUN_08a192c4: the undo step */
        g.has_undo = true;
        choose_arrow(k);
        if (g_pull.drag) { /* the cursor goes with the chip */
            g.cx = g_pull.gx + pgchip_dir_step[k][0];
            g.cy = g_pull.gy + pgchip_dir_step[k][1];
            sound_se(SE_CURSOR, 1.0f);
        }
        cursor_bright(false);
        SDL_Log("[soft] %s: direction %d done (kind %d)", g_pull.drag ? "drag" : "pull", k, g_deform.set[k].kind);
        return;
    }
    if (g_pull.chosen != ((k + 4) & 7)) /* only the way back */
        return;
    g.sw = g_pull.before; /* FUN_08a19318 */
    g.undo = g_pull.undo_before;
    g.has_undo = g_pull.had_undo;
    unchoose_arrow();
    if (g_pull.drag) {
        g.cx = g_pull.gx;
        g.cy = g_pull.gy;
        sound_se(SE_CURSOR, 1.0f);
    }
    cursor_bright(true);
    SDL_Log("[soft] %s: taken back", g_pull.drag ? "drag" : "pull");
}

/* The port's mouse while square (or the middle button) is held: pointing at a cell
 * next to where it began picks that arrow (Pull: the chip to pull in; Drag: where the
 * chip goes); pointing back at that first cell takes it back. */
static int pointer_dir(void)
{
    int id;
    if (!mouse_under(&g.cx, &id))
        return -2;
    int dx = id % 256 - g_pull.gx, dy = id / 256 - g_pull.gy;
    if (dx < -1 || dx > 1 || dy < -1 || dy > 1)
        return -2;
    if (!dx && !dy)
        return -1;
    for (int k = 0; k < PGCHIP_DIRS; k++)
        if (pgchip_dir_step[k][0] == dx && pgchip_dir_step[k][1] == dy)
            return k;
    return -2;
}

static void deform_mouse(void)
{
    int d = pointer_dir();
    if (d == g_pull.mouse_dir)
        return;
    bool first = g_pull.mouse_dir == -2 && g_pull.chosen < 0 && d == -1;
    g_pull.mouse_dir = d;
    if (d == -2 || first)
        return;
    /* d: the neighbour pointed at (-1 the first cell) -> the press that gets there */
    int want = d;
    if (g_pull.chosen >= 0 && g_pull.chosen != want) /* back first */
        deform_press(g_pull.drag ? (g_pull.chosen + 4) & 7 : g_pull.chosen);
    if (want >= 0 && g_pull.chosen < 0)
        deform_press(g_pull.drag ? want : (want + 4) & 7);
}

/* FUN_08a7e048 */
static void update_deform(void)
{
    bool held = pad_held(PSP_CTRL_SQUARE) || mouse_middle_held();
    g_pull.middle = mouse_middle_held();
    if (!held) { /* FUN_08a1c838 / FUN_08a1c8d0 */
        cursor_bright(true);
        if (g_pull.chosen < 0) {
            g.cx = g_pull.gx;
            g.cy = g_pull.gy;
        }
        g.mode = M_EDIT;
        return;
    }
    deform_mouse();
    deform_press(pad_chord_dir());
}

static void step_deform(float dt)
{
    for (int k = 0; k < PGCHIP_DIRS; k++) {
        tw_step(&g_pull.x[k], dt);
        tw_step(&g_pull.y[k], dt);
        tw_step(&g_pull.alpha[k], dt);
    }
    tw_step(&g_pull.cx, dt);
    tw_step(&g_pull.cy, dt);
    tw_step(&g_pull.calpha, dt);
    tw_step(&g_pull.bright, dt);
}

/* The help line in mode 0xD (FUN_08a95424): CSoftString 0x253-0x257, 0x294, 0x295. */
static const char *deform_help(void)
{
    bool any = false;
    for (int k = 0; k < PGCHIP_DIRS; k++)
        any |= g_pull.arrow[k];
    if (!g_pull.drag)
        return sstr(g_pull.chosen >= 0 ? 0x256 : any ? 0x253 : 0x294);
    if (!any)
        return sstr(0x295);
    if (g_pull.chosen >= 0)
        return sstr(0x257);
    const PgChipCommand *c = cursor_chip();
    if (!c || !pgchip_valid_type(pgchip_type(c)))
        return sstr(0x295);
    return sstr(pgchip_type(c) == PGCHIP_RETURN ? 0x255 : 0x254);
}

/* ---- Edit Chips (mode 3) ---- */

static void update_edit(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = M_MENU;
        return;
    }
    int mx, my; /* the port's mouse: a cell clicked, a chip dragged */
    switch (grid_mouse(&mx, &my)) {
    case GM_CELL:
        g.cx = mx;
        g.cy = my;
        sound_se(SE_CURSOR, 1.0f);
        return;
    case GM_DROP:
        drop_chip(mx, my);
        return;
    default:
        break;
    }
    int x, y, p = cursor_area(&x, &y);
    PgChipCommand *c = cursor_chip();
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (!c || !pgchip_is_chip(c)) {
            open_list();
        } else if (param_has(pgchip_type(c))) { /* its parameters (mode 0x13) */
            open_param(c, false);
        } else { /* a chip without parameters: its exits */
            g.branch_step = false;
            g.back_to = M_EDIT;
            g.mode = M_CONNECT;
        }
        return;
    }
    if (pad_pressed(PSP_CTRL_TRIANGLE)) { /* mode 6: select chips one by one */
        if (c && pgchip_is_chip(c)) {
            memset(g.picked, 0, sizeof g.picked);
            g.pick_program = p;
            g.picked[p][y * area_w(p) + x] = true;
            g.mode = M_PICK;
            sound_se(SE_DECIDE, 1.0f);
        } else {
            error_se();
        }
        return;
    }
    if (pad_pressed(PSP_CTRL_SQUARE) || middle_pressed()) { /* mode 0xD: Pull / Drag */
        sound_se(SE_DECIDE, 1.0f);
        begin_deform();
        return;
    }
    if (pad_pressed(PSP_CTRL_RTRIGGER) || pad_pressed(PSP_CTRL_LTRIGGER)) {
        bool branch = pad_pressed(PSP_CTRL_LTRIGGER);
        SoftwareDataBase keep = g.sw;
        if (p >= 0 && pgchip_turn_exit(&g.sw, p, x, y, branch, 1)) {
            g.undo = keep;
            g.has_undo = true;
            sound_se(0x10, 1.0f);
        }
        return;
    }
    int ox = g.cx, oy = g.cy;
    if (pad_repeat(PSP_CTRL_UP))
        move_cursor(0, -1);
    else if (pad_repeat(PSP_CTRL_DOWN))
        move_cursor(0, 1);
    else if (pad_repeat(PSP_CTRL_LEFT))
        move_cursor(-1, 0);
    else if (pad_repeat(PSP_CTRL_RIGHT))
        move_cursor(1, 0);
    if (g.cx != ox || g.cy != oy)
        sound_se(SE_CURSOR, 1.0f);
}

/* ---- selections: one by one (mode 6) and Select Area ---- */

static void cursor_moves(void)
{
    int ox = g.cx, oy = g.cy;
    if (pad_repeat(PSP_CTRL_UP))
        move_cursor(0, -1);
    else if (pad_repeat(PSP_CTRL_DOWN))
        move_cursor(0, 1);
    else if (pad_repeat(PSP_CTRL_LEFT))
        move_cursor(-1, 0);
    else if (pad_repeat(PSP_CTRL_RIGHT))
        move_cursor(1, 0);
    if (g.cx != ox || g.cy != oy)
        sound_se(SE_CURSOR, 1.0f);
}

static int pick_count(void)
{
    int n = 0, w = area_w(g.pick_program);
    for (int i = 0; i < w * w; i++)
        n += g.picked[g.pick_program][i];
    return n;
}

/* The picked chips as a block: their bounding box, other cells blank. */
static void clip_picked(int *x0, int *y0, int *x1, int *y1)
{
    int w = area_w(g.pick_program);
    *x0 = *y0 = w;
    *x1 = *y1 = -1;
    for (int i = 0; i < w * w; i++)
        if (g.picked[g.pick_program][i]) {
            int x = i % w, y = i / w;
            *x0 = x < *x0 ? x : *x0;
            *y0 = y < *y0 ? y : *y0;
            *x1 = x > *x1 ? x : *x1;
            *y1 = y > *y1 ? y : *y1;
        }
    PgChipArea a = pgchip_area(&g.sw, g.pick_program);
    pgchip_clip_take(&g.clip, &a, *x0, *y0, *x1, *y1);
    for (int y = *y0; y <= *y1; y++)
        for (int x = *x0; x <= *x1; x++)
            if (!g.picked[g.pick_program][y * w + x])
                memset(&g.clip.chips[(y - *y0) * g.clip.w + (x - *x0)], 0, sizeof(PgChipCommand));
}

static void update_pick(void)
{
    if (pick_count() < 1) { /* FUN_08a1b43c < 1: back to Edit Chips */
        g.mode = M_EDIT;
        return;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(0xE, 1.0f);
        g.mode = M_EDIT;
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        open_range_menu(true);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    int mx, my; /* the port's mouse: the cursor to the cell clicked */
    if (grid_mouse(&mx, &my) != GM_NONE) {
        g.cx = mx;
        g.cy = my;
        sound_se(SE_CURSOR, 1.0f);
        return;
    }
    int x, y, p = cursor_area(&x, &y);
    if (pad_pressed(PSP_CTRL_TRIANGLE)) {
        PgChipCommand *c = cursor_chip();
        if (p != g.pick_program || !c || !pgchip_is_chip(c)) {
            error_se();
            return;
        }
        bool *b = &g.picked[p][y * area_w(p) + x];
        *b = !*b;
        sound_se(*b ? SE_DECIDE : 0xE, 1.0f);
        return;
    }
    if (pad_pressed(PSP_CTRL_SQUARE)) { /* mode 0xC: delete the picked chips */
        backup();
        int w = area_w(g.pick_program);
        for (int i = 0; i < w * w; i++)
            if (g.picked[g.pick_program][i])
                pgchip_erase_rect(&g.sw, g.pick_program, i % w, i / w, i % w, i / w);
        sound_se(SE_DECIDE, 1.0f);
        g.mode = M_EDIT;
        return;
    }
    cursor_moves();
}

static void update_range(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = M_MENU;
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        open_range_menu(false);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    /* The rectangle stays in the anchor's area. */
    int ox = g.cx, oy = g.cy, x, y;
    /* The port's mouse: press on a cell to start the area there, drag to its other
     * corner (it keeps to the area it began in), let go for the Move / Copy / Delete /
     * Save Macro menu, as circle. A click without dragging takes that one cell. */
    int id, from, to, ax0, ay0;
    bool pressed = mouse_take(&g.cx, &id);
    if (pressed && area_at(id % 256, id / 256, &x, &y) >= 0) {
        g.ax = g.cx = id % 256;
        g.ay = g.cy = id / 256;
        sound_se(SE_CURSOR, 1.0f);
    }
    if (mouse_dragging(&g.cx, &from) && mouse_hover(&g.cx, &id) &&
        area_at(id % 256, id / 256, &x, &y) == area_at(g.ax, g.ay, &ax0, &ay0) && (g.cx != id % 256 || g.cy != id / 256)) {
        g.cx = id % 256;
        g.cy = id / 256;
        sound_se(SE_CURSOR, 1.0f);
    }
    if (mouse_release(&g.cx, &from, &to)) {
        if (area_at(to % 256, to / 256, &x, &y) == area_at(g.ax, g.ay, &ax0, &ay0)) {
            g.cx = to % 256;
            g.cy = to / 256;
        }
        open_range_menu(false);
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    if (pressed)
        return;
    cursor_moves();
    int ax, ay;
    if (area_at(g.cx, g.cy, &x, &y) != area_at(g.ax, g.ay, &ax, &ay)) {
        g.cx = ox;
        g.cy = oy;
    }
}

static void range_rect(int *p, int *x0, int *y0, int *x1, int *y1)
{
    *p = area_at(g.ax, g.ay, x0, y0);
    area_at(g.cx, g.cy, x1, y1);
}

/* ---- macros (PGCHIP::tagMACRO, savedata_macro) ---- */

#define MACRO_CHIPS 4
#define MACRO_W 0x70C
#define MACRO_H 0x710
#define MACRO_NAME 0x714
#define MACRO_NAME_MAX 0x14 /* FUN_08a0bc24 */
#define MACRO_NAME_INPUT 10 /* FUN_08a89ef0's keyboard */

static uint32_t rd_le32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static void wr_le32(uint8_t *p, uint32_t v)
{
    memcpy(p, &v, 4);
}

static bool macro_used(int i)
{
    const uint8_t *m = savedata_macro(i);
    return m && rd_le32(m) != 0;
}

static void macro_name(int i, char *out, size_t n)
{
    const uint8_t *m = savedata_macro(i);
    snprintf(out, n, "%.*s", MACRO_NAME_MAX, m ? (const char *)m + MACRO_NAME : "");
    if (!out[0]) /* a save made before the port built the macros */
        snprintf(out, n, "Macro%d", (i + 1) % 10);
}


/* FUN_08a891ec / FUN_08a8955c: the 8 macros; Save Macro's cursor starts on the first
 * empty one, Paste Macro's on the first saved one. */
static void open_macros(Mode mode)
{
    g.macro_cursor = 0;
    for (int i = 0; i < MACROS; i++)
        if (macro_used(i) == (mode == M_MACROS)) {
            g.macro_cursor = i;
            break;
        }
    g.mode = mode;
}

static bool macro_move(void)
{
    int old = g.macro_cursor, hit;
    if (mouse_click(&g.macro_cursor, &hit) || mouse_hover(&g.macro_cursor, &hit)) /* the port's mouse */
        g.macro_cursor = hit;
    else if (pad_repeat(PSP_CTRL_UP))
        g.macro_cursor = g.macro_cursor > 0 ? g.macro_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? MACROS - 1 : 0;
    else if (pad_repeat(PSP_CTRL_DOWN))
        g.macro_cursor = g.macro_cursor < MACROS - 1 ? g.macro_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.macro_cursor;
    if (old != g.macro_cursor)
        sound_se(SE_CURSOR, 1.0f);
    return old != g.macro_cursor;
}

/* Modes 0x1D / 0x1E: circle names the macro (FUN_08a89ef0: "Macro Name", 10
 * characters, on its old name); cross goes back to the range menu. */
static void update_macro_save(void)
{
    macro_move();
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = M_RANGE_MENU;
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        char name[MACRO_NAME_MAX + 1];
        macro_name(g.macro_cursor, name, sizeof name);
        osk_open(sstr(0x17E), name, MACRO_NAME_INPUT);
        g.mode = M_MACRO_NAME;
        sound_se(SE_DECIDE, 1.0f);
    }
}

/* FUN_08a94670 (0x1D / 0x1E): the selection's chips into the macro (FUN_08a0ba70: w
 * and h 1-15, then the range copied, FUN_08a1aedc; or the picked chips over cells
 * cleared and marked, FUN_08a1b574), its name; then Select Area again (mode 4) or,
 * for picked chips, Edit Chips with the picks let go (mode 3). */
static void update_macro_name(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    if (r != OSK_OK) {
        g.mode = M_MACRO_SAVE;
        return;
    }
    uint8_t *m = savedata_macro(g.macro_cursor);
    if (!m || g.clip.w < 1 || g.clip.w > 15 || g.clip.h < 1 || g.clip.h > 15) {
        error_se();
        g.mode = M_MACRO_SAVE;
        return;
    }
    memset(m, 0, MACRO_NAME); /* FUN_08a0bb28 */
    for (int i = 0; i < 15 * 15; i++) {
        PgChipCommand blank;
        pgchip_default(&blank, 0);
        memcpy(m + MACRO_CHIPS + 8 * i, blank.b, 8);
    }
    wr_le32(m, 1);
    wr_le32(m + MACRO_W, (uint32_t)g.clip.w);
    wr_le32(m + MACRO_H, (uint32_t)g.clip.h);
    memset(m + MACRO_NAME, 0, MACRO_SIZE - MACRO_NAME);
    snprintf((char *)m + MACRO_NAME, MACRO_NAME_MAX + 1, "%s", osk_text()); /* 0x18 bytes there */
    for (int i = 0; i < g.clip.w * g.clip.h; i++) {
        PgChipCommand c = g.clip.chips[i];
        if (g.range_from_pick && !pgchip_valid_type(pgchip_type(&c))) {
            pgchip_default(&c, 0); /* a cell not picked: cleared, byte 2 marked */
            c.b[2] = 1;
        }
        memcpy(m + MACRO_CHIPS + 8 * i, c.b, 8);
    }
    SDL_Log("[soft] macro %d \"%s\": %d x %d chips", g.macro_cursor + 1, osk_text(), g.clip.w, g.clip.h);
    sound_se(SE_DECIDE, 1.0f);
    if (g.range_from_pick) {
        memset(g.picked, 0, sizeof g.picked); /* FUN_08a1b140 */
        g.mode = M_EDIT;
    } else {
        g.mode = M_RANGE;
    }
}

/* Mode 0x1F (FUN_08a7edc8): circle lifts the macro to be pasted at the cursor
 * (FUN_08a8983c; an empty one gives the error sound); cross goes back to the menu. */
static void update_macros(void)
{
    if (macro_move())
        g.message = NULL;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.macro_paste = false;
        g.mode = M_MENU;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    const uint8_t *m = savedata_macro(g.macro_cursor);
    int w = m ? (int)rd_le32(m + MACRO_W) : 0, h = m ? (int)rd_le32(m + MACRO_H) : 0;
    if (!macro_used(g.macro_cursor) || w < 1 || w > 15 || h < 1 || h > 15 || w * h > PGCHIP_CLIP_MAX) {
        error_se();
        return;
    }
    g.clip.w = w;
    g.clip.h = h;
    for (int i = 0; i < w * h; i++) {
        memcpy(g.clip.chips[i].b, m + MACRO_CHIPS + 8 * i, 8);
        if (!pgchip_valid_type(pgchip_type(&g.clip.chips[i])))
            memset(&g.clip.chips[i], 0, sizeof(PgChipCommand)); /* blanks leave what's there */
    }
    int x, y;
    if (cursor_area(&x, &y) < 0)
        place_cursor(0, 0, 0);
    g.moving = false;
    g.range_from_pick = false;
    g.macro_paste = true;
    g.mode = M_PASTE;
    sound_se(SE_DECIDE, 1.0f);
}

/* The menu of mode 0x11: Move, Copy, Delete, Save Macro (CSoftString 0x1C-0x1F). */
static void update_range_menu(void)
{
    ui_menu_input(&g.range_menu);
    g.range_cursor = g.range_menu.cursor;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = g.range_from_pick ? M_PICK : M_RANGE;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    int p, x0, y0, x1, y1;
    if (g.range_from_pick) {
        p = g.pick_program;
        clip_picked(&x0, &y0, &x1, &y1);
    } else {
        range_rect(&p, &x0, &y0, &x1, &y1);
        PgChipArea a = pgchip_area(&g.sw, p);
        pgchip_clip_take(&g.clip, &a, x0, y0, x1, y1);
    }
    switch (g.range_cursor) {
    case 0: /* Move */
    case 1: /* Copy */
        g.moving = g.range_cursor == 0;
        g.macro_paste = false;
        g.src_program = p;
        g.sx0 = x0 < x1 ? x0 : x1;
        g.sy0 = y0 < y1 ? y0 : y1;
        g.sx1 = x0 < x1 ? x1 : x0;
        g.sy1 = y0 < y1 ? y1 : y0;
        place_cursor(p, g.sx0, g.sy0);
        g.mode = M_PASTE;
        sound_se(SE_DECIDE, 1.0f);
        break;
    case 2: /* Delete */
        backup();
        if (g.range_from_pick) {
            int w = area_w(p);
            for (int i = 0; i < w * w; i++)
                if (g.picked[p][i])
                    pgchip_erase_rect(&g.sw, p, i % w, i / w, i % w, i / w);
        } else {
            pgchip_erase_rect(&g.sw, p, x0, y0, x1, y1);
        }
        sound_se(SE_DECIDE, 1.0f);
        g.mode = M_EDIT;
        break;
    default: /* Save Macro -> mode 0x1D (a range) or 0x1E (picked chips) */
        open_macros(M_MACRO_SAVE);
        sound_se(SE_DECIDE, 1.0f);
        break;
    }
}

static void update_paste(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = g.macro_paste ? M_MACROS : M_EDIT; /* mode 0xE begun with 0x1F */
        return;
    }
    int mx, my; /* the port's mouse: the block's corner to the cell clicked */
    if (grid_mouse(&mx, &my) != GM_NONE) {
        g.cx = mx;
        g.cy = my;
        sound_se(SE_CURSOR, 1.0f);
        return;
    }
    int x, y, p = cursor_area(&x, &y);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        backup();
        if (g.moving) {
            if (g.range_from_pick) {
                int w = area_w(g.src_program);
                for (int i = 0; i < w * w; i++)
                    if (g.picked[g.src_program][i])
                        pgchip_erase_rect(&g.sw, g.src_program, i % w, i / w, i % w, i / w);
            } else {
                pgchip_erase_rect(&g.sw, g.src_program, g.sx0, g.sy0, g.sx1, g.sy1);
            }
        }
        pgchip_clip_paste(&g.sw, p, &g.clip, x, y);
        SDL_Log("[soft] %s %d x %d chips to %d (%d, %d)", g.macro_paste ? "pasted" : g.moving ? "moved" : "copied",
                g.clip.w, g.clip.h, p, x, y);
        sound_se(SE_DECIDE, 1.0f);
        g.mode = g.macro_paste ? M_MACROS : M_EDIT;
        return;
    }
    if (pad_pressed(PSP_CTRL_TRIANGLE) || pad_pressed(PSP_CTRL_SQUARE) || pad_pressed(PSP_CTRL_LTRIGGER) ||
        pad_pressed(PSP_CTRL_RTRIGGER)) {
        SDL_Log("[soft] flipping and turning a block isn't ported");
        error_se();
        return;
    }
    cursor_moves();
}

/* ---- Move Start Location (mode 0xF) ---- */

static void update_start(void)
{
    int x, y, p = cursor_area(&x, &y);
    if (p < 0)
        p = 0;
    int mx, my; /* the port's mouse: START to the column clicked, step by step */
    if (grid_mouse(&mx, &my) == GM_CELL) {
        int n = area_at(mx, my, &x, &y);
        if (n < 0)
            return;
        SoftwareDataBase keep = g.sw;
        bool moved = false;
        for (int i = 0; i < 64 && g.sw.start[n] != x; i++) {
            if (!pgchip_move_start(&g.sw, n, x > g.sw.start[n] ? 1 : -1))
                break;
            moved = true;
        }
        if (moved) {
            g.undo = keep;
            g.has_undo = true;
        }
        place_cursor(n, g.sw.start[n], 0);
        sound_se(SE_CURSOR, 1.0f);
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE) || pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(pad_pressed(PSP_CTRL_CIRCLE) ? SE_DECIDE : SE_CANCEL, 1.0f);
        g.mode = M_MENU;
        return;
    }
    if (pad_pressed(PSP_CTRL_RTRIGGER) || pad_pressed(PSP_CTRL_LTRIGGER)) { /* the next area */
        int n = p;
        do
            n = (n + (pad_pressed(PSP_CTRL_RTRIGGER) ? 1 : PGCHIP_PROGRAM_MAX - 1)) % PGCHIP_PROGRAM_MAX;
        while (!area_w(n) && n != p);
        if (n != p) {
            place_cursor(n, g.sw.start[n], 0);
            sound_se(SE_CURSOR, 1.0f);
        }
        return;
    }
    int step = pad_repeat(PSP_CTRL_LEFT) ? -1 : pad_repeat(PSP_CTRL_RIGHT) ? 1 : 0;
    if (!step)
        return;
    SoftwareDataBase keep = g.sw;
    if (pgchip_move_start(&g.sw, p, step)) {
        g.undo = keep;
        g.has_undo = true;
        place_cursor(p, g.sw.start[p], 0);
        sound_se(SE_CURSOR, 1.0f);
    }
}

/* ---- Copy from Card ---- */

static bool card_private(int card)
{
    int32_t v;
    memcpy(&v, savedata_card(card)->header + 0x20, sizeof v);
    return v == 1;
}

/* FUN_088b6124 / FUN_088b6774 (CDataCarryInBackup): while another save's cards are
 * listed (mode 0x24) they stand in this save's place, this save's kept aside; they go
 * back when the list closes. */
static void cards_swap_in(const GameDataBase *other)
{
    if (!g.own_cards)
        g.own_cards = SDL_malloc(sizeof g_save.db.card);
    if (!g.own_cards)
        return;
    memcpy(g.own_cards, g_save.db.card, sizeof g_save.db.card);
    memcpy(g_save.db.card, other->card, sizeof g_save.db.card);
    g.from_save = true;
}

static void cards_restore(void)
{
    g.from_save = false;
    if (!g.own_cards)
        return;
    memcpy(g_save.db.card, g.own_cards, sizeof g_save.db.card);
    SDL_free(g.own_cards);
    g.own_cards = NULL;
}

/* Mode 0x20 (FUN_08a7c200 / FUN_08a89a44): a list of CSoftString 0x20 "From Another OKE
 * Card" and 0x21 (another save file), help 0x244 + row, on the frame of part 0x99 beside
 * the menu, at least 0x8C wide. */
static void open_copy_menu(void)
{
    UiPopup *p = &g.copy_menu;
    int w = 0x8C;
    TextStyle st = text_style(0, 6, 12, 12, 0, 3, 0xFFFFFFFF, 0);
    for (int i = 0; i < 2; i++) {
        int tw = ui_text_width(sstr(0x20 + i), &st) + 0x17;
        if (tw > w)
            w = tw;
    }
    Picture *b = ui_part(PART_BF_MENL2);
    int bw = b ? picture_width(b) : 127;
    int x = bw + (int)((float)bw / 20.0f * 2.0f) - 1;
    int y = g.menu.y + g.menu.cursor * g.menu.pitch - 2;
    ui_popup_init(p, x, y, w);
    p->frame_part = 0x99;
    p->text_dx = 5;
    for (int i = 0; i < 2; i++)
        ui_popup_add(p, sstr(0x20 + i), -1);
    p->cursor = 0;
    g.mode = M_COPY_MENU;
}

/* The list of this save's cards from the card being edited (mode 0x21, FUN_08a7c270,
 * FUN_08a81d3c(0)) or another save's from the first (mode 0x24, FUN_08a7c498). */
static void open_card_list(void)
{
    g.card_cursor = g.from_save ? 0 : g.card;
    g.message = NULL;
    g.mode = M_CARDS;
}

static void update_copy_menu(void)
{
    int r = ui_popup_update(&g.copy_menu);
    if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = M_MENU;
        return;
    }
    if (r < 0)
        return;
    sound_se(SE_DECIDE, 1.0f);
    if (r == 0) {
        open_card_list();
        return;
    }
    /* mode 0x23: CSaveMngr's load list (FUN_088b6cb0); the port asks for the kind, then
     * lists that kind's files, as Load Game and Notes' Copy from Card do */
    ui_popup_init(&g.load_popup, g.copy_menu.x + g.copy_menu.w, g.copy_menu.y + 15, 0x6E);
    ui_popup_add(&g.load_popup, gamedata_string(0x00437D58u), -1); /* "Story Data" */
    ui_popup_add(&g.load_popup, gamedata_string(0x00437D64u), -1); /* "Battle Data" */
    g.load_popup.cursor = 1;
    g.mode = M_LOAD_KIND;
}

/* Mode 0x23 to 0x24 (FUN_08a86448): the file read, its cards listed; a failed read
 * goes back to the menu of the two ways. */
static void update_load(float dt)
{
    if (g.mode == M_LOAD_KIND) {
        int r = ui_popup_update(&g.load_popup);
        if (r >= 0) {
            sound_se(SE_DECIDE, 1.0f);
            save_files_open(&g.files, r == 0 ? SAVE_STORY : SAVE_BATTLE, false);
            g.mode = M_LOAD_LIST;
        } else if (r == -2) {
            sound_se(SE_CANCEL, 1.0f);
            g.mode = M_COPY_MENU;
        }
        return;
    }
    if (g.mode == M_LOAD_LIST) {
        int r = save_files_update(&g.files, dt);
        if (r == SAVE_FILES_CANCEL) {
            g.mode = M_LOAD_KIND;
        } else if (r == SAVE_FILES_CHOSEN) {
            savedata_peek_start(g.files.kind, g.files.chosen);
            g.mode = M_LOAD_READ;
        }
        return;
    }
    if (savedata_io_update())
        return;
    if (savedata_result() != 0 || !savedata_peeked()) {
        SDL_Log("[soft] Copy from Card: couldn't read %s", g.files.chosen);
        sound_se(SE_ERROR, 1.0f);
        g.mode = M_COPY_MENU;
        return;
    }
    cards_swap_in(savedata_peeked());
    SDL_Log("[soft] Copy from Card: the cards of %s", g.files.chosen);
    open_card_list();
}

static void update_cards(void)
{
    int old = g.card_cursor, hit;
    if (mouse_click(&g.card_cursor, &hit) || mouse_hover(&g.card_cursor, &hit)) /* the port's mouse */
        g.card_cursor = hit;
    else if (pad_repeat(PSP_CTRL_UP))
        g.card_cursor = (g.card_cursor + SAVE_CARDS - 1) % SAVE_CARDS;
    else if (pad_repeat(PSP_CTRL_DOWN))
        g.card_cursor = (g.card_cursor + 1) % SAVE_CARDS;
    if (old != g.card_cursor) {
        sound_se(SE_CURSOR, 1.0f);
        g.message = NULL;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.message = NULL;
        cards_restore();
        g.mode = M_COPY_MENU;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    int c = g.card_cursor;
    int st = savedata_card_status(c);
    if (!g.from_save && c == g.card) {
        g.message = sstr(0x186);
    } else if (!savedata_card_used(c)) {
        g.message = sstr(0x184);
    } else if (st >= 4 || ((st == 2 || st == 3) && card_private(c))) {
        g.message = sstr(0x185);
    } else {
        SoftwareDataBase test = g.sw;
        bool lost = pgchip_copy_software(&test, &savedata_card(c)->software);
        g.ask_kind = ASK_COPY;
        ui_ask_open(&g.ask, sstr(lost ? 0x183 : 0x182), sstr(0x17F), sstr(0x180), 1);
        g.mode = M_ASK;
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    error_se();
}

/* ---- Change Counter Name ---- */

static void counter_name(int i, char *out, size_t n)
{
    char name[7] = {0};
    memcpy(name, g.sw.counter_name[i], 6);
    if (!name[0]) {
        const char *d = ptr_string(T_COUNTER_NAME, i);
        snprintf(out, n, "%s", d ? d : "");
        return;
    }
    snprintf(out, n, "%s", name);
}

/* Counter names take A-Z and 0-9 (CSoftString 0x189 otherwise). */
static bool counter_name_ok(const char *s)
{
    for (const char *q = s; *q; q++)
        if (!((*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9')))
            return false;
    return true;
}

static void update_counters(void)
{
    int old = g.counter_cursor, hit;
    if (mouse_click(&g.counter_cursor, &hit) || mouse_hover(&g.counter_cursor, &hit)) /* the port's mouse */
        g.counter_cursor = hit;
    else if (pad_repeat(PSP_CTRL_UP))
        g.counter_cursor = (g.counter_cursor + 7) % 8;
    else if (pad_repeat(PSP_CTRL_DOWN))
        g.counter_cursor = (g.counter_cursor + 1) % 8;
    if (old != g.counter_cursor)
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.message = NULL;
        g.mode = M_MENU;
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        /* The keyboard starts on the counter's name, or empty when the name couldn't be
         * OK'd: the default names (CNT-A.., also stored in cards) hold a '-', which the
         * check in update_osk refuses, so starting on one left five full characters
         * that could never be OK'd (the owner's test, 2026-12-06). Where the game's
         * keyboard starts isn't traced: a guess. */
        char name[16];
        counter_name(g.counter_cursor, name, sizeof name);
        if (!counter_name_ok(name))
            name[0] = '\0';
        osk_open(sstr(0x17D), name, 5);
        g.mode = M_OSK;
        sound_se(SE_DECIDE, 1.0f);
    }
}

/* Counter names take A-Z and 0-9 (0x189 otherwise). */
static void update_osk(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    g.mode = M_COUNTERS;
    if (r != OSK_OK)
        return;
    /* The port's: lower-case letters (the PC keyboard types them) count as capitals */
    char s[8];
    snprintf(s, sizeof s, "%s", osk_text());
    for (char *q = s; *q; q++)
        if (*q >= 'a' && *q <= 'z')
            *q = (char)(*q - 'a' + 'A');
    if (!counter_name_ok(s)) {
        g.message = sstr(0x189);
        error_se();
        return;
    }
    backup();
    memset(g.sw.counter_name[g.counter_cursor], 0, 6);
    memcpy(g.sw.counter_name[g.counter_cursor], s, SDL_min(strlen(s), (size_t)5));
    g.message = NULL;
    SDL_Log("[soft] counter %d named \"%s\"", g.counter_cursor + 1, s);
}

/* ---- Example Solution (modes 0x27-0x2A) ----
 * An answer's "lecture" is taken as a lesson number: the card whose record holds that
 * number (card + 2). That names them as PPSSPP lists them (lecture 5 "Manual OKE
 * Setup", 13 "8-Directional Movement", 20 "Reticle Overview"); the slot table at
 * 0x08c7d190 would not (13 -> Dodge Maneuvers). The part of the .conf reader that
 * stores it (FUN_08933064's end) is cut off in the Ghidra export, so how the game
 * turns it into a card isn't seen. */

/* FUN_08a83778 / FUN_08a7c6f4: a CListWnd of the open answers by their lesson card's
 * title, 0x8C wide or as wide as the widest title (style 0, 6, 12, 12, spacing 3:
 * + 0x17), as many rows as stay under 0xCB high, part 0x99; placed beside the menu
 * item like a value window (FUN_08a9578c: its left at the item's right edge - 1, top 2
 * above the item, kept above the help window's top + 1). The slide-in isn't ported. */
#define EXAMPLE_FRAME 0x99
#define EXAMPLE_BOTTOM 223 /* measured (see open_examples) */

static bool open_examples(void)
{
    UiPopup *p = &g.examples;
    int n = 0, w = 0x8C;
    static char names[EXAMPLE_MAX][64];
    for (int i = 0; i < soft_example_count() && n < EXAMPLE_MAX; i++) {
        const SoftExample *e = soft_example_get(i);
        if (e->copy_type < 0 || e->copy_type > 2 || !lesson_answer_open(lesson_card_numbered(e->lecture)))
            continue;
        snprintf(names[n], sizeof names[n], "%s", lesson_title(lesson_card_numbered(e->lecture)));
        TextStyle st = text_style(0, 6, 12, 12, 0, 3, 0xFFFFFFFF, 0);
        int tw = ui_text_width(names[n], &st) + 0x17;
        if (tw > w)
            w = tw;
        g.example_of[n++] = i;
    }
    if (!n)
        return false;
    int rows = n;
    while (rows > 1 && 15 * rows + 7 >= 0xCB) /* FUN_08a6e478(rows) < 0xCB */
        rows--;
    int h = 15 * rows + 4;
    Picture *b = ui_part(PART_BF_MENL2);
    int bw = b ? picture_width(b) : 127;
    int x = bw + (int)((float)bw / 20.0f * 2.0f) - 1;
    int y = g.menu.y + g.menu.cursor * g.menu.pitch - 2;
    /* the bound: the help window's top + 1. The port draws that panel at UI_HELP_Y;
     * the owner's PPSSPP shot puts the list's bottom at 223 (a window top of 222). */
    if (y + h > EXAMPLE_BOTTOM)
        y = EXAMPLE_BOTTOM - h;
    if (y < 0x18 + 4)
        y = 0x18 + 4;
    ui_popup_init(p, x, y, w);
    p->frame_part = EXAMPLE_FRAME;
    p->text_dx = 5;
    if (rows < n)
        p->max_h = 15 * rows + 7;
    for (int r = 0; r < n; r++)
        ui_popup_add(p, names[r], -1);
    p->cursor = 0;
    g.mode = M_EXAMPLES;
    return true;
}

static const SoftExample *example_row(int row)
{
    return row >= 0 && row < g.examples.count ? soft_example_get(g.example_of[row]) : NULL;
}

/* FUN_08a7f4ec: circle asks by the answer's copy type (modes 0x28 / 0x29 / 0x2A). */
static void update_examples(void)
{
    int r = ui_popup_update(&g.examples);
    if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = M_MENU;
        return;
    }
    if (r < 0)
        return;
    const SoftExample *e = example_row(r);
    static OkeDataBase card;
    if (!e || !soft_example_card(e, &card)) { /* FUN_08a81338 failed: back to the menu */
        g.mode = M_MENU;
        return;
    }
    g.example = g.example_of[r];
    int q = 0x18C + (e->copy_type - EXAMPLE_HARDWARE);
    if (e->copy_type == EXAMPLE_PROGRAM) { /* FUN_08a84e78: 0x18B when chips would be cut */
        SoftwareDataBase tmp = g.sw;
        q = pgchip_copy_software(&tmp, &card.software) ? 0x18B : 0x18A;
    }
    g.ask_kind = ASK_EXAMPLE;
    ui_ask_open(&g.ask, sstr(q), sstr(0x17F), sstr(0x180), 1);
    g.mode = M_ASK;
    sound_se(SE_DECIDE, 1.0f);
}

/* Yes: FUN_08a81360 (the program, cut to the areas being edited, as Copy from Card),
 * FUN_08a86870 (the whole program and the hardware: body, weapons and their ammo, the
 * words at +0x280-0x288 (the CPU's at +0x288), options, +0x29C / +0x2A0, the 0xD00 from
 * +0x2B0 (the card picture among them); the colour block reset to colour 1), or
 * FUN_08a86dfc (that and the notes, +0x1A40). The card's name and the hardware before
 * +0x240 stay. */
static void paste_example(void)
{
    const SoftExample *e = soft_example_get(g.example);
    static OkeDataBase ex;
    if (!e || !soft_example_card(e, &ex))
        return;
    if (e->copy_type == EXAMPLE_PROGRAM) {
        backup();
        pgchip_copy_software(&g.sw, &ex.software);
        SDL_Log("[soft] example solution \"%s\" pasted (program)", lesson_title(lesson_card_numbered(e->lecture)));
        return;
    }
    OkeDataBase *card = savedata_card_edit(g.card);
    if (!card)
        return;
    card->software = ex.software;
    static const struct { uint32_t off, len; } k_hw[] = {
        {0x240, 4}, {0x258, 5 * 4}, {0x26C, 5 * 4}, {0x280, 4}, {0x284, 4}, {0x288, 4}, {0x28C, 4 * 4},
        {0x29C, 4}, {0x2A0, 4}, {0x2B0, 0xD00},
    };
    for (size_t i = 0; i < sizeof k_hw / sizeof k_hw[0]; i++)
        memcpy(card->hardware + k_hw[i].off, ex.hardware + k_hw[i].off, k_hw[i].len);
    memset(card->color_block, 0, sizeof card->color_block); /* FUN_08a77378 */
    card->color_block[6] = 1;
    if (e->copy_type == EXAMPLE_NOTES)
        memcpy(card->comments, ex.comments, sizeof card->comments);
    /* the editor starts again on the card (CPgChipWnd made anew); undo is gone */
    g.sw = card->software;
    pgchip_normalize(&g.sw);
    g.has_undo = false;
    place_cursor(0, g.sw.start[0] >= 0 && g.sw.start[0] < area_w(0) ? g.sw.start[0] : 0, 0);
    oke_snapshot_queue(g.card); /* readySnapShot (FUN_08a8164c): the card's picture */
    SDL_Log("[soft] example solution \"%s\" pasted (copy type %d)", lesson_title(lesson_card_numbered(e->lecture)), e->copy_type);
}

/* ---- the port's Chip Grid Library ---- */

static void update_library(float dt)
{
    int r = chiplib_screen_update(dt);
    if (r == CLS_RUNNING)
        return;
    g.mode = M_MENU;
    ui_menu_open(&g.menu);
    if (r != CLS_LOAD || !chiplib_screen_loaded())
        return;
    backup(); /* Undo takes it back */
    bool lost = pgchip_copy_software(&g.sw, chiplib_screen_loaded());
    place_cursor(0, g.sw.start[0] >= 0 && g.sw.start[0] < area_w(0) ? g.sw.start[0] : 0, 0);
    static char msg[128]; /* two lines: the help window wraps by characters */
    snprintf(msg, sizeof msg, "Loaded \"%s\".\n%sUndo takes it back.", chiplib_screen_loaded_name(),
             lost ? "Chips outside this CPU were cut. " : "");
    g.message = msg;
    SDL_Log("[soft] chip grid \"%s\" loaded from the library%s", chiplib_screen_loaded_name(), lost ? ", chips cut" : "");
}

/* ---- the menu ---- */

static void update_menu(void)
{
    if (ui_menu_input(&g.menu))
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        close_editor();
        g.mode = -1;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || !g.menu.count)
        return;
    g.message = NULL;
    int x, y;
    switch (ui_menu_id(&g.menu)) {
    case ITEM_EDIT:
        g.mode = M_EDIT;
        break;
    case ITEM_UNDO: /* CPgChipWnd FUN_08a18c50: back one step */
        if (!g.has_undo) {
            error_se();
            return;
        }
        g.sw = g.undo;
        g.has_undo = false;
        break;
    case ITEM_AREA:
        if (cursor_area(&x, &y) < 0)
            place_cursor(0, 0, 0);
        g.ax = g.cx;
        g.ay = g.cy;
        g.mode = M_RANGE;
        break;
    case ITEM_START:
        place_cursor(0, g.sw.start[0], 0);
        g.mode = M_START;
        break;
    case ITEM_COUNTER:
        g.counter_cursor = 0;
        g.mode = M_COUNTERS;
        break;
    case ITEM_COPY:
        open_copy_menu();
        break;
    case ITEM_DELETE_ALL:
        g.ask_kind = ASK_DELETE_ALL;
        ui_ask_open(&g.ask, sstr(0x181), sstr(0x17F), sstr(0x180), 1);
        g.mode = M_ASK;
        break;
    case ITEM_EXAMPLE: /* mode 0x27; a disabled item only sounds (FUN_08ad7b4c) */
        if (g.menu.item[g.menu.cursor].disabled || !open_examples()) {
            error_se();
            return;
        }
        break;
    case ITEM_LIBRARY: { /* the port's */
        char name[32];
        savedata_card_name(g.card, name, sizeof name);
        pgchip_normalize(&g.sw);
        chiplib_screen_open(&g.sw, name);
        g.mode = M_LIBRARY;
        break;
    }
    case ITEM_MACRO: /* -> mode 0x1F */
        g.macro_help = g.menu.item[g.menu.cursor].help;
        open_macros(M_MACROS);
        break;
    case ITEM_TEST: { /* mode 0x2D (FUN_08a7cbe8): 0x187 when the card is in a test team.
                       * With the port's option on the card always fights, so 0x187. */
        const char *why = battle_menu_test_missing(g.card);
        if (why) { /* the port's: the game builds the battle anyway (not traced further) */
            g.message = why;
            error_se();
            return;
        }
        g.ask_kind = ASK_TEST;
        ui_ask_open(&g.ask, sstr(battle_menu_test_uses_card(g.card) ? 0x187 : 0x188), sstr(0x17F), sstr(0x180), 1);
        g.mode = M_ASK;
        break;
    }
    default:
        SDL_Log("[soft] \"%s\" isn't ported", sstr(0x12 + ui_menu_id(&g.menu)));
        error_se();
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
}

static void update_ask(float dt)
{
    int r = ui_ask_update(&g.ask, dt);
    if (r < 0)
        return;
    if (g.ask_kind == ASK_EXAMPLE) { /* FUN_08a7f660 / 7b0 / 91c: back to the menu */
        if (r == 1) {
            const SoftExample *e = soft_example_get(g.example);
            paste_example();
            sound_se(SE_DECIDE, 1.0f);
            /* mode 0x35: the lesson's word on its sample (menu 0x5A), when the sample
             * pasted is the lesson being taken's own */
            if (e && e->lecture == savedata_lesson_current())
                battle_menu_field(0x5A, 0);
        } else {
            sound_se(SE_CANCEL, 1.0f);
        }
        g.mode = M_MENU;
        return;
    }
    if (r == 1 && g.ask_kind == ASK_TEST) {
        /* FUN_08a7fb44: the start locations into the card (FUN_08a7a170), state 3: the
         * flow (CSoftDesignFlow FUN_08a78cb4) runs the test battle, then comes back */
        close_editor();
        battle_menu_test_from_soft(g.card);
        g.test_request = true;
        g.mode = M_MENU;
        sound_se(SE_DECIDE, 1.0f);
        SDL_Log("[soft] Start Test Program");
        return;
    }
    if (r == 1) {
        backup();
        if (g.ask_kind == ASK_DELETE_ALL) {
            pgchip_clear(&g.sw);
            SDL_Log("[soft] Delete All");
        } else {
            pgchip_copy_software(&g.sw, &savedata_card(g.card_cursor)->software);
            SDL_Log("[soft] software copied from card %d%s%s", g.card_cursor + 1, g.from_save ? " of " : "",
                    g.from_save ? g.files.chosen : "");
            cards_restore(); /* mode 0x25's yes puts this save's cards back */
        }
        sound_se(SE_DECIDE, 1.0f);
    } else {
        sound_se(SE_CANCEL, 1.0f);
    }
    g.mode = g.ask_kind == ASK_COPY && r != 1 ? M_CARDS : M_MENU;
}

/* The questions opened from the menu (modes 0x2C Delete All, 0x2D Start Test Program,
 * FUN_08a7cae4 / FUN_08a7cbe8) only open the dialog (CDialogWnd at +0x7F8): the menu
 * stays on screen with its cursor and its help line, as PPSSPP shows them. Copy from
 * Card's is over its card list. */
static bool ask_over_menu(void)
{
    return (g.mode == M_ASK && g.ask_kind != ASK_COPY) || g.mode == M_EXAMPLES;
}

int soft_update(float dt)
{
    g.t += dt;
    step_deform(dt);
    ui_menu_update(&g.menu, dt);
    ui_menu_update(&g.range_menu, dt);
    g.menu.active = g.mode == M_MENU; /* a question over it takes the keys */
    g.range_menu.active = g.mode == M_RANGE_MENU;
    switch (g.mode) {
    case M_MENU: update_menu(); break;
    case M_EDIT: update_edit(); break;
    case M_SELECT: update_list(); break;
    case M_CONNECT: update_connect(); break;
    case M_PARAM: update_param(dt); break;
    case M_PICK: update_pick(); break;
    case M_DEFORM: update_deform(); break;
    case M_RANGE: update_range(); break;
    case M_RANGE_MENU: update_range_menu(); break;
    case M_PASTE: update_paste(); break;
    case M_START: update_start(); break;
    case M_ASK: update_ask(dt); break;
    case M_COPY_MENU: update_copy_menu(); break;
    case M_LOAD_KIND: case M_LOAD_LIST: case M_LOAD_READ: update_load(dt); break;
    case M_CARDS: update_cards(); break;
    case M_COUNTERS: update_counters(); break;
    case M_OSK: update_osk(); break;
    case M_MACRO_SAVE: update_macro_save(); break;
    case M_MACRO_NAME: update_macro_name(); break;
    case M_MACROS: update_macros(); break;
    case M_EXAMPLES: update_examples(); break;
    case M_LIBRARY: update_library(dt); break;
    default: return 0;
    }
    if ((int)g.mode < 0)
        return 0;
    if (g.test_request) {
        g.test_request = false;
        return SOFT_TEST;
    }
    if (zoom_mode() && pad_pressed(PSP_CTRL_SELECT)) { /* the port's zoom levels */
        g_zoom = soft_zoom_next(g_zoom, zoom_fit());
        g_zoom_home = g_zoom == 0;
        g_mini.free = false;
        sound_se(SE_CURSOR, 1.0f);
        SDL_Log("[soft] zoom: %s (scale %.2f)", soft_zoom_label(g_zoom), zoom());
    }
    minimap_drag();
    follow_cursor(dt);
    return 1;
}

/* ---- drawing the chips ---- */

typedef struct Sprite {
    int u, v, w, h;
} Sprite;

static Sprite glyph(int i)
{
    uint32_t a = T_GLYPH + 6u * (uint32_t)i;
    return (Sprite){rd16(a), rd16(a + 2), rd8(a + 4), rd8(a + 5)};
}

/* The 12 placements behind PTR_FUN_08c1ea78 (FUN_08a0caa8 ...), inside the 0x3E
 * square of a chip: centred, then upper-half and lower-half variants. */
static void glyph_pos(int layout, Sprite s, int *x, int *y)
{
    int h0 = glyph(0xAC).h;
    *x = (0x3E - s.w) / 2;
    switch (layout) {
    case 0: *y = (0x3E - s.h) / 2; break;
    case 1: *y = (0x1F - s.h) / 2; break;
    case 2: *y = 0x1F - s.h; break;
    case 3: *y = 0x1F - s.h + (s.h >> 3); break;
    case 4: *y = 0x1F - s.h + (s.h >> 2); break;
    case 5: case 10: *y = (0x1F - s.h) / 2 + 0x1F; break;
    case 6: *y = 0x1F; break;
    case 7: *y = 0x1F - (s.h >> 3); break;
    case 8: *y = 0x1F - (s.h >> 2); break;
    case 9: *y = (0x1F - s.h) / 3 + 0x1F; break;
    default: *y = (0x1F - h0) * 2 / 3 + 0x1F; break;
    }
}

/* Drawing in the areas' pixels: everything goes through the view's scale. */
/* g_px: the chip list draws its chips in screen pixels at full size instead. */
static bool g_px;
/* g_scale: the zoom for this frame (soft_draw sets it; 1.0 is the game's). */
static float g_scale = 1.0f;
/* In double: in float, x - view_x can round up to the next whole pixel for one tile and
 * not its neighbour, leaving a 1-pixel seam where the background shows (the owner's
 * white lines across the grid). */
static int sx(float x) { return g_px ? (int)x : VIEW_X + (int)SDL_floor(((double)x - g.view_x) * g_scale); }
static int sy(float y) { return g_px ? (int)y : VIEW_Y + (int)SDL_floor(((double)y - g.view_y) * g_scale); }
static int sl(int len) { return g_px ? len : (int)(len * g_scale + 0.5f); }

static void draw_sprite(Picture *pic, Sprite s, float x, float y, uint32_t color)
{
    if (!pic || s.w <= 0 || s.h <= 0)
        return;
    /* to where the next tile starts, so neighbouring tiles always meet */
    int x0 = sx(x), y0 = sy(y), w = g_px ? s.w : sx(x + s.w) - x0, h = g_px ? s.h : sy(y + s.h) - y0;
    picture_draw_ex(pic, x0, y0, 0, w, h, s.u, s.v, s.w, s.h, BLEND_ALPHA, color, 0, 0, 0, 0);
}

static void draw_glyph(int layout, int index, float x, float y, uint32_t color)
{
    if (index < 0)
        return;
    Sprite s = glyph(index);
    int gx, gy;
    glyph_pos(layout, s, &gx, &gy);
    draw_sprite(soft_pic(PIC_ICON), s, x + 1 + gx, y + 1 + gy, color);
}

/* A face table's s32 word (FUN_08a0d2b0 splits it): the low half is the glyph, byte 2
 * the sprite's flip bits (1 mirrors left-right: Rotate left's arrow), byte 3 its
 * corner (a quarter turn: Move's sideways arrows), passed on to the sprite
 * (FUN_08a0c9f8 -> FUN_08b76808). The sprite keeps the glyph's own width and height. */
static void draw_glyph_word(int layout, int32_t word, float x, float y, uint32_t color)
{
    if (word < 0)
        return;
    Sprite s = glyph(word & 0xFFFF);
    Picture *pic = soft_pic(PIC_ICON);
    if (!pic || s.w <= 0 || s.h <= 0)
        return;
    int gx, gy;
    glyph_pos(layout, s, &gx, &gy);
    picture_draw_ex(pic, sx(x + 1 + gx), sy(y + 1 + gy), 0, sl(s.w), sl(s.h), s.u, s.v, s.w, s.h, BLEND_ALPHA,
                    color, 0, 0, word >> 16 & 0xFF, word >> 24 & 0xFF);
}

/* The main glyph of each type's face routine (the table at 0x08C1F150): a fixed
 * glyph, or one picked from a table by a parameter byte. The numbers and smaller
 * marks the routines add are face_extra's. */
typedef struct Face {
    int8_t layout;
    int16_t glyph;     /* -1: from the table */
    uint32_t table;    /* s32 glyphs by parameter */
    int8_t byte, shift; /* the parameter: (b[byte] >> shift) & 0xF, or the whole byte */
} Face;

static const Face k_face[PGCHIP_TYPE_END] = {
    [0x01] = {0, 0, 0, 0, 0},
    [0x02] = {0, 1, 0, 0, 0},
    [0x03] = {4, 2, 0, 0, 0},
    [0x04] = {3, 71, 0, 0, 0},
    [0x09] = {0, 34, 0, 0, 0},
    [0x0A] = {1, 48, 0, 0, 0},
    [0x0B] = {3, 22, 0, 0, 0},
    [0x0C] = {1, -1, ADDR(0x08C1EF84u), 6, 4},
    [0x0D] = {1, 109, 0, 0, 0},
    [0x0E] = {1, -1, ADDR(0x08C1EFACu), 6, -1},
    [0x0F] = {1, 68, 0, 0, 0},
    [0x10] = {3, 68, 0, 0, 0},
    [0x11] = {3, 69, 0, 0, 0},
    [0x12] = {1, 70, 0, 0, 0},
    [0x13] = {2, 73, 0, 0, 0},
    [0x14] = {1, 74, 0, 0, 0},
    [0x15] = {3, 72, 0, 0, 0},
    [0x16] = {3, 72, 0, 0, 0},
    [0x17] = {3, 75, 0, 0, 0},
    [0x18] = {3, 72, 0, 0, 0},
    [0x19] = {0, -1, ADDR(0x08C1F0F4u), 2, -1},
    [0x1C] = {0, 0x7B, 0, 0, 0},
    [0x1D] = {3, 3, 0, 0, 0},
    [0x1E] = {3, -1, ADDR(0x08C1EEF8u), 2, -1},
    [0x1F] = {3, -1, ADDR(0x08C1EF18u), 2, -1},
    [0x20] = {0, -1, ADDR(0x08C1EF20u), 2, -1},
    [0x21] = {0, -1, ADDR(0x08C1EF44u), 2, -1},
    [0x22] = {0, -1, ADDR(0x08C1EF64u), 2, -1},
    [0x23] = {0, -1, ADDR(0x08C1EF6Cu), 2, -1},
    [0x24] = {3, -1, ADDR(0x08C1EF7Cu), 2, -1},
    [0x25] = {4, 19, 0, 0, 0},
    [0x26] = {1, 49, 0, 0, 0},
    [0x27] = {1, 53, 0, 0, 0},
    [0x28] = {2, 125, 0, 0, 0},
    [0x29] = {2, 125, 0, 0, 0},
    [0x2A] = {2, 125, 0, 0, 0},
    [0x2B] = {2, 126, 0, 0, 0},
    [0x2C] = {3, 21, 0, 0, 0},
    [0x2D] = {4, 20, 0, 0, 0},
    [0x2E] = {1, 110, 0, 0, 0},
    [0x2F] = {3, 23, 0, 0, 0},
    [0x30] = {3, 93, 0, 0, 0},
    [0x32] = {0, 110, 0, 0, 0},
    [0x33] = {3, 127, 0, 0, 0},
    [0x34] = {0, 26, 0, 0, 0},
};

static int face_glyph(const PgChipCommand *c, int *layout)
{
    const Face *f = &k_face[pgchip_type(c)];
    *layout = f->layout;
    if (f->glyph >= 0)
        return f->glyph || f->layout || pgchip_type(c) == 1 ? f->glyph : -1;
    int v = c->b[f->byte];
    if (f->shift >= 0)
        v = (v >> f->shift) & 0xF;
    /* The tables hold s32 words, but the face routines pass them on as a u16
     * (FUN_08a0d2b0 takes the glyph as a halfword): Rotate's 0x00010005 is glyph 5.
     * The upper half (0x0001, 0x0002, 0x0100: which way the picture faces) isn't
     * read on this path. */
    int32_t g = rd32(f->table + 4u * (uint32_t)v);
    return g < 0 ? -1 : (int)(g & 0xFFFF);
}

/* The whole table word (the glyph and its flip / turn bytes), or the fixed glyph. */
static int32_t face_word(const PgChipCommand *c, int *layout)
{
    const Face *f = &k_face[pgchip_type(c)];
    if (f->glyph >= 0) {
        *layout = f->layout;
        return face_glyph(c, layout);
    }
    *layout = f->layout;
    int v = c->b[f->byte];
    if (f->shift >= 0)
        v = (v >> f->shift) & 0xF;
    return (int32_t)rd32(f->table + 4u * (uint32_t)v);
}

int soft_face_glyph(const PgChipCommand *c)
{
    int layout;
    return pgchip_valid_type(pgchip_type(c)) ? face_glyph(c, &layout) : -1;
}

/* ---- the smaller marks of the face routines (0x08C1F150's routines) ----
 * Each routine gets the chip's corner plus one (X, Y below); the helpers here are
 * the game's own, by their addresses, the range pictures (FUN_08a0eea8) and the
 * angle dials (FUN_08a0e3ac / e5d4) among them. */

static int gw(int g) { return glyph(g).w; }
static int gh(int g) { return glyph(g).h; }

/* FUN_08a0ca88: a glyph at (X, Y) as it is. */
static void put(int g, int X, int Y, uint32_t color)
{
    if (g >= 0)
        draw_sprite(soft_pic(PIC_ICON), glyph(g), (float)X, (float)Y, color);
}

/* FUN_08a0dc74: (r sin a, -r cos a), a in degrees wrapped once into 0..360. */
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

/* Untextured primitives in face coordinates (the routines' through-mode vertices:
 * colour 8888, float x y z), mapped onto the grid view like the sprites. */
static void flat_draw(int prim, int n, const float *xs, const float *ys, uint32_t color)
{
    typedef struct {
        uint32_t color;
        float x, y, z;
    } V;
    V *v = sceGuGetMemory(n * (int)sizeof *v);
    if (!v)
        return;
    for (int i = 0; i < n; i++) {
        float X = g_px ? xs[i] : VIEW_X + (float)(((double)xs[i] - g.view_x) * g_scale);
        float Y = g_px ? ys[i] : VIEW_Y + (float)(((double)ys[i] - g.view_y) * g_scale);
        v[i] = (V){color, X, Y, 0.0f};
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(prim, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, n, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
}

/* The needle of FUN_08a0e3ac / FUN_08a0e5d4: a strip 2 wide (1 each side) and 7
 * long from (cx, cy) at `deg`, in the chip's colour (DAT_08c852d8, white). */
static void needle(float cx, float cy, int deg, uint32_t color)
{
    float lx, ly, px, py;
    polar(7.0f, deg, &lx, &ly);
    polar(1.0f, deg + 90, &px, &py);
    float xs[4] = {cx - px, cx + lx - px, cx + px, cx + lx + px};
    float ys[4] = {cy - py, cy + ly - py, cy + py, cy + ly + py};
    flat_draw(GU_TRIANGLE_STRIP, 4, xs, ys, color);
}

/* FUN_08a0e3ac: the direction dial (glyph 0x6F) at (X, Y), its needle from the middle
 * (+ 0.5); FUN_08a0e5d4: the elevation half dial (0x75), the needle from 2 left of its
 * middle, 0 pointing right. Both take whole degrees / 2 and double them (FUN_089fc4d4). */
static void dial_direction(int half, int X, int Y, uint32_t color)
{
    put(0x6F, X, Y, color);
    needle((float)(X + gw(0x6F) / 2) + 0.5f, (float)(Y + gh(0x6F) / 2) + 0.5f, half * 2, color);
}

static void dial_elevation(int half, int X, int Y, uint32_t color)
{
    put(0x75, X, Y, color);
    needle((float)(X + gw(0x75) / 2 - 2), (float)(Y + gh(0x75) / 2) + 0.5f, 90 - half * 2, color);
}

/* The pair under Select and Fire / Move Reticle (FUN_08a11018 / FUN_08a13044). */
static void dial_pair(int dir_half, int elev_half, int X, int Y, uint32_t color)
{
    int w = gw(0x6F);
    X += (-w - w / 2 + 0x3A) / 2;
    dial_direction(dir_half, X, Y, color);
    dial_elevation(elev_half, X + w / 2 + 4, Y, color);
}

/* ---- the range pictures (FUN_08a0eea8: the routine table at 0x08c1ed68, three by
 * the range's kind, bit 0 of its first byte: 0 a fan round the OKE, 1 a box) ----
 * The range's bytes: [0] the near / depth step << 1 | kind, [1] the width,
 * [2] the far step (box: x), [3] the direction in 2 degrees (box: y). */
static void int_right(int v, int slots, int X, int Y, uint32_t color);
#define RANGE_COLOR 0xFFFFFFFFu /* DAT_08c852d8: the fans and boxes are white */

/* PolarDraw (FUN_08a0dd10): glyph 0x6F in the chip's colour, then the fan between the near and far
 * distances as a triangle strip, 36 degrees a step. */
static void range_fan(const uint8_t *r, int X, int Y, uint32_t color)
{
    put(0x6F, X, Y, color);
    if (r[1] == 0)
        return;
    int w = r[1] < 0x5A ? r[1] + 0x11 : r[1];
    w = w / 18 * 18;
    float cx = (float)(X + gw(0x6F) / 2) + 0.5f, cy = (float)(Y + gh(0x6F) / 2) + 0.5f;
    int hi = (int8_t)r[3] * 2 + w, lo = (int8_t)r[3] * 2 - w;
    int far = pgchip_range_distance(r[2]);
    if (far <= 0)
        return;
    float inner = (float)pgchip_range_distance(r[0] >> 1) / (float)far * 7.0f;
    float xs[64], ys[64];
    int n = 0;
    for (int a = hi; a >= lo && n + 2 <= 64; a -= 36) {
        polar(inner, a, &xs[n], &ys[n]);
        polar(7.0f, a, &xs[n + 1], &ys[n + 1]);
        n += 2;
    }
    for (int i = 0; i < n; i++)
        xs[i] += cx, ys[i] += cy;
    if (n == 2) { /* one edge: the inner point again, a line-thin triangle */
        xs[2] = xs[0], ys[2] = ys[0];
        n = 3;
    }
    flat_draw(GU_TRIANGLE_STRIP, n, xs, ys, RANGE_COLOR);
}

/* FUN_08a0e0a8: glyph 0x70, then the box (x, y) +/- half its width and depth, in
 * steps scaled by 8/110 and clipped to +/-110, as one sprite 1.5 wider each side. */
static void range_box(const uint8_t *r, int X, int Y, uint32_t color)
{
    put(0x70, X, Y, color);
    if (r[1] == 0 || (r[0] & 0xFE) == 0)
        return;
    const float k = 0.07272727f;
    float cx = (float)(X + gw(0x70) / 2) + 0.5f, cy = (float)(Y + gh(0x70) / 2) + 0.5f;
    int full = pgchip_range_distance(0x6E);
    if (full == 0)
        return;
    int hw = pgchip_range_distance(r[1]) * 0x6E / full, hd = pgchip_range_distance(r[0] >> 1) * 0x6E / full;
    hw = (hw + 1) / 2;
    hd = (hd + 1) / 2;
    int x = (int8_t)r[2], y = -(int8_t)r[3];
    int x0 = SDL_max(x - hw, -0x6E), x1 = SDL_min(x + hw, 0x6E);
    int y0 = SDL_max(y - hd, -0x6E), y1 = SDL_min(y + hd, 0x6E);
    float xs[2] = {cx + (float)x0 * k - 1.5f, cx + (float)x1 * k + 1.5f};
    float ys[2] = {cy + (float)y0 * k - 1.5f, cy + (float)y1 * k + 1.5f};
    flat_draw(GU_SPRITES, 2, xs, ys, RANGE_COLOR);
}

/* FUN_08a0db64: a distance right-aligned in 3 digits, then "M" (glyph 0xD0). */
static void range_metres(int v, int X, int Y, uint32_t color)
{
    int_right(v, 3, X, Y, color);
    put(0xD0, X + gw(0xAC) * 3 + 1, Y, color);
}

/* FUN_08a0eea8 with routine 1 (FUN_08a0e8c8 / ec10: the picture's middle 0x23
 * down) or 2 (FUN_08a0ea04 / ed4c: 3/8 of the glyph lower); with `labels`, the two
 * distances to its right: far over near (a box: x over y). */
static void range_picture(int routine, const uint8_t *r, bool labels, int X, int Y, uint32_t color)
{
    bool box = r[0] & 1;
    int w = gw(0x6F), h = gh(0x6F);
    X += (w >> 2) - 2;
    Y += routine == 1 ? 0x23 : (h * 3 >> 3) + (box ? 0x1F : 0x21);
    if (box)
        range_box(r, X, Y - h / 2, color);
    else
        range_fan(r, X, Y - h / 2, color);
    X += w + 3;
    if (!labels)
        return;
    int top = box ? pgchip_range_distance((int8_t)r[2]) : pgchip_range_distance(r[2]);
    int bottom = box ? pgchip_range_distance((int8_t)r[3]) : pgchip_range_distance(r[0] >> 1);
    range_metres(top, X, Y - gh(0xAC) - 1, color);
    range_metres(bottom, X, Y, color);
}

/* FUN_08a0d26c with an explicit corner: a placement from (X, Y). */
static void place(int layout, int32_t word, int X, int Y, uint32_t color)
{
    draw_glyph_word(layout, word, (float)(X - 1), (float)(Y - 1), color);
}

/* The rows under the main glyph: FUN_08a0c844 / c88c / c8d8 / c924. */
static int row_a(int Y) { return Y + (0x1F - gh(0xAC)) / 3 + 0x1F; }
static int row_b(int Y) { return Y + (0x1F - gh(0xAC)) / 2 + 0x1F; }
static int row_c(int Y) { return Y + (0x1F - gh(0xAC)) * 2 / 3 + 0x1F; }
static int row_d(int Y) { return Y + (0x1F - gh(0xAC)) * 5 / 6 + 0x1E; }

static int digit_count(int v)
{
    int n = 1;
    while ((v /= 10) != 0)
        n++;
    return n;
}

/* IntegerDraw (FUN_08a0d2d8): `digits` digits (leading zeros), a minus before X. */
static void int_draw(int v, int digits, int X, int Y, uint32_t color)
{
    if (v < 0) {
        v = -v;
        put(0xF8, X - gw(0xF8), Y, color);
    }
    int div = 1;
    for (int i = 1; i < digits; i++)
        div *= 10;
    v %= div * 10;
    for (; div; div /= 10) {
        int g = 0xAC + v / div;
        put(g, X, Y, color);
        X += gw(g);
        v %= div;
    }
}

/* IntegerCentring (FUN_08a0d43c): centred in `slots` digit widths; `*end` gets
 * where the digits end, from X (the routines' local pair, offset + width). */
static void int_centre(int v, int slots, int X, int Y, uint32_t color, int *end)
{
    int n = digit_count(v), dw = gw(0xAC), off = (slots - n) * dw / 2;
    if (end)
        *end = off + n * dw;
    int_draw(v, n, X + off, Y, color);
}

/* IntegerRightDraw (FUN_08a0d524). */
static void int_right(int v, int slots, int X, int Y, uint32_t color)
{
    int n = digit_count(v);
    int_draw(v, n, X + (slots - n) * gw(0xAC), Y, color);
}

/* FixedPointCentring (FUN_08a0d744 / FUN_08a0d5dc): hundredths, the whole part then
 * a point (glyph 0xFB) and one or two decimals, centred in 6 digits and a minus. */
static void fixed_centre(int v, int X, int Y, uint32_t color, int *end)
{
    int ip = v / 100, fp = v % 100, n = digit_count(ip), dw = gw(0xAC), mw = gw(0xF8);
    int full = dw * 6 + mw + 1, wd = n * dw, off;
    if (fp) {
        wd += dw + 1;
        if (fp % 10)
            wd += dw;
    }
    if ((fp | ip) < 0) {
        wd += mw;
        off = (full - wd) / 2 - 1;
    } else
        off = (full - wd) / 2;
    if (end)
        *end = off + wd;
    X += off;
    if ((fp | ip) < 0) {
        put(0xF8, X, Y, color);
        X += mw;
        ip = ip < 0 ? -ip : ip;
        fp = fp < 0 ? -fp : fp;
    }
    int_draw(ip, n, X, Y, color);
    X += n * dw;
    if (fp > 0) {
        put(0xFB, X - 1, Y, color);
        put(0xAC + fp / 10, X + 2, Y, color);
        if (fp % 10)
            put(0xAC + fp % 10, X + dw + 2, Y, color);
    }
}

/* FUN_08a0f5f0: a branch's unit mark (0x08c1ed8c by the comparison), one after X. */
#define T_FACE_UNIT ADDR(0x08C1ED8Cu)
static void unit_mark(int i, int X, int Y, uint32_t color)
{
    if (i >= 0 && i < 3 && rd32(T_FACE_UNIT + 4u * (uint32_t)i) != -1)
        put(rd32(T_FACE_UNIT + 4u * (uint32_t)i), X + 1, Y, color);
}

/* FUN_08a0d94c: `n` characters by the ASCII glyph table. */
static void ascii_draw(const char *s, int n, int X, int Y, uint32_t color)
{
    for (int i = 0; i < n && s[i]; i++) {
        int g = rd16(T_GLYPH_ASCII + 2u * (uint8_t)(s[i] & 0x7F));
        put(g, X, Y, color);
        X += gw(g);
    }
}

/* FUN_089fb55c: a counter's name, the default (CNT_A.., COUNT) when it has none;
 * the faces show five characters at most (FUN_08a0d914). */
#define T_COUNTER_OTHER ADDR(0x08C850FCu)
static int face_counter(int i, char *out, size_t n)
{
    if (i >= 0 && i < 8)
        counter_name(i, out, n);
    else {
        const char *d = ptr_string(T_COUNTER_OTHER, 0);
        snprintf(out, n, "%s", d ? d : "");
    }
    return (int)SDL_min(strlen(out), 5);
}

/* FUN_08a0da58: centred in 5 character widths (glyph 0x121's). */
static void name_centred(int counter, int X, int Y, uint32_t color)
{
    char name[16];
    int n = face_counter(counter, name, sizeof name);
    ascii_draw(name, n, X + (5 - n) * gw(0x121) / 2, Y, color);
}

/* FUN_08a0f660: the counter's name across the upper half. */
static void counter_title(int counter, int X, int Y, uint32_t color)
{
    name_centred(counter, X - gw(0x121) * 5 / 2 + 0x1F, Y + 0x10, color);
}

/* A table of s32 glyphs the routines index; -1 past its end. */
static int tab(uint32_t addr, int i, int n)
{
    return i >= 0 && i < n ? rd32(ADDR(addr) + 4u * (uint32_t)i) : -1;
}

static int centred_x(int g, int X) { return X + (0x3E - gw(g)) / 2; }

/* Two glyphs stacked from the row above the lower row (FUN_08a0f9a8). */
static void stack2(int a, int b, int X, int Y, uint32_t color)
{
    int r = row_a(Y) - 6;
    put(a, centred_x(a, X), r, color);
    put(b, centred_x(b, X), r + gh(a), color);
}

/* The weapon / shots pair (FUN_08a0efc4 on row c, FUN_08a0f2b4 on row a): "W", the
 * weapon's number (glyph 0xB8 for none), then the count in 2 digit places. */
static void weapon_count(int weapon, int count, int X, int Yr, uint32_t color)
{
    int w = gw(0xCC);
    X += 0x1F;
    put(0xCC, X - w * 5 / 2, Yr, color);
    if (weapon == 0)
        put(0xB8, X - w * 3 / 2, Yr, color);
    else
        int_draw(weapon, 1, X - w * 3 / 2, Yr, color);
    int_centre(count, 2, X + w / 2, Yr, color, NULL);
}

/* Counter Input's source (FUN_08a106f8, the 44 routines of 0x08c1ee28). */
static void counter_input(int kind, int X, int Y, uint32_t color)
{
    static const struct {
        uint8_t how; /* 0 placement 9, 1 placement 6, 2 two stacked, 3 with 0x10D,
                      * 4 with "W" and a digit, 5 0x14 over a glyph, 6 a glyph over a
                      * pair ending 0xEE, 7 three stacked, 8 0x46 and 199, 9 0x79 */
        int16_t a, b, c;
    } k[] = {
        {0, 0x108, 0, 0}, {0, 0x109, 0, 0}, {1, 0x46, 0, 0}, {1, 0x45, 0, 0}, {2, 0x10A, 0x105, 0}, {2, 0x10A, 0x106, 0},
        {2, 0x10A, 0x107, 0}, {2, 0x10A, 0x10B, 0}, {3, 0x10C, 0, 0}, {2, 0x10C, 0x112, 0}, {2, 0x10C, 0x10E, 0},
        {2, 0x10C, 0x105, 0}, {2, 0x10C, 0x106, 0}, {2, 0x10C, 0x107, 0}, {2, 0x10C, 0x10B, 0},
        {6, 0x10C, 0x110, 0}, {6, 0x10C, 0x111, 0}, {2, 0x10C, 0xDB, 0}, {7, 0x10C, 0xDB, 0xDD}, {8, 0, 0, 0},
        {3, 0x10A, 0, 0}, {6, 0x10A, 0x111, 0}, {2, 0x10A, 0xE1, 0}, {2, 0x10A, 0xDE, 0}, {2, 0x10A, 0xDF, 0},
        {2, 0x10A, 0x113, 0}, {2, 0x10C, 0x113, 0}, {4, 1, 0, 0}, {4, 2, 0, 0}, {4, 3, 0, 0}, {4, 4, 0, 0}, {4, 5, 0, 0},
        {5, 0, 0, 0}, {5, 1, 0, 0}, {5, 2, 0, 0}, {5, 3, 0, 0}, {2, 0x10A, 0x114, 0}, {9, 0x79, 0, 0}, {0, 0x118, 0, 0},
        {2, 0x119, 0xCD, 0}, {2, 0x119, 0xCE, 0}, {2, 0x117, 0x10B, 0}, {2, 0x117, 0x10E, 0}, {3, 0x117, 0, 0},
    };
    if (kind < 0 || kind >= (int)(sizeof k / sizeof k[0]))
        return;
    int a = k[kind].a, b = k[kind].b, r = row_a(Y);
    switch (k[kind].how) {
    case 0: place(9, a, X, Y, color); break;
    case 1: place(6, a, X, Y, color); break;
    case 2: stack2(a, b, X, Y, color); break;
    case 3: /* FUN_08a0fb88 */
        put(a, centred_x(a, X), r - 6, color);
        put(0x10D, X - gw(0xAC) + 0x1F, r - 6 + gh(a), color);
        break;
    case 4: /* FUN_08a0fda0 */
        put(0xCC, X - gw(0xCC) + 0x1F, r, color);
        put(0xAC + a, X - gw(0xCC) + 0x1F + gw(0xCC), r, color);
        break;
    case 5: /* FUN_08a0fe44 */
        put(0x14, centred_x(0x14, X), r - 0x11, color);
        put(0x160 + a, centred_x(0x160 + a, X), r + gh(0x160 + a) - 7, color);
        break;
    case 6: { /* FUN_08a0fa7c */
        put(a, centred_x(a, X), r - 6, color);
        int y2 = r - 6 + gh(a), x2 = X + (0x3E - gw(b) - gw(0xEE)) / 2;
        put(b, x2, y2, color);
        put(0xEE, x2 + gw(b), y2, color);
        break;
    }
    case 7: { /* FUN_08a0fc4c */
        int y2 = r - 8;
        put(a, centred_x(a, X), y2, color);
        y2 += gh(a);
        put(b, centred_x(b, X), y2, color);
        put(k[kind].c, centred_x(k[kind].c, X), y2 + gh(b), color);
        break;
    }
    case 8: /* FUN_08a10254 */
        place(6, 0x46, X, Y, color);
        put(199, centred_x(0x46, X) + gw(0x46) - 1, Y + gh(0x46) / 2 + 0x22, color);
        break;
    case 9: place(6, a, X, Y - 3, color); break;
    }
}

/* A counter's value (bytes 2-5, hundredths) or another counter's name (FUN_08a1260c,
 * FUN_08a12978 with the comparison 2). */
static void value_or_counter(const PgChipCommand *c, int X, int Y, uint32_t color)
{
    int r = row_a(Y);
    if ((c->b[6] & 0xF0) == 0x80) {
        int v = (int)(uint32_t)(c->b[2] | c->b[3] << 8 | c->b[4] << 16 | (uint32_t)c->b[5] << 24);
        fixed_centre(v, X - (gw(0xAC) * 6 + gw(0xF8) + 1) / 2 + 0x1F, r, color, NULL);
    } else
        name_centred(c->b[6] >> 4, X - gw(0x121) * 5 / 2 + 0x1F, r, color);
}

/* The types whose main glyph the routine places itself (an offset corner, or a
 * glyph by a parameter outside k_face's rule). */
static bool face_custom(int t)
{
    switch (t) {
    case 0x05: case 0x06: case 0x07: case 0x08: case 0x10: case 0x1A: case 0x1B:
    case 0x1C: case 0x31: case 0x32: case 0x33: case 0x34:
        return true;
    default:
        return false;
    }
}

static void face_extra(const PgChipCommand *c, int X, int Y, uint32_t color)
{
    const uint8_t *b = c->b;
    int t = pgchip_type(c), end;
    switch (t) {
    case 0x02: { /* Halt (FUN_08a10760): the time right-aligned, "s" after STOP */
        int w1 = gw(1);
        int_right(b[2], 3, X + 0xF, Y + 0x20, color);
        put(0x16A, w1 + (0x3E - w1) / 2 + X + 2, Y + 0x20, color);
        break;
    }
    case 0x03: /* Wait (FUN_08a10820) */
        place(9, tab(0x08C1EED8u, b[2], 4), X, Y, color);
        break;
    case 0x04: case 0x25: case 0x2D: /* FUN_08a11cd8 / 10d9c / 1112c: the number */
        place(9, b[2] + 1 + 0x15F, X, Y, color);
        break;
    case 0x17: /* FUN_08a12110 */
        place(9, b[2] + 0x15F, X, Y, color);
        break;
    case 0x05: /* FUN_08a125ac */
        counter_title(b[2], X, Y, color);
        counter_input(b[3], X, Y, color);
        break;
    case 0x06: { /* FUN_08a1260c: the counter, the operation, the value */
        counter_title(b[6] & 0xF, X, Y, color);
        int op = b[7], g = tab(0x08C1F104u, op, 19);
        place(0, g, op == 0 ? X - 1 : op == 9 ? X + 2 : X, Y - 1, color);
        value_or_counter(c, X, Y, color);
        break;
    }
    case 0x07: case 0x08: { /* FUN_08a12bf4 / 12ce4: counter, mark, operator */
        counter_title(b[2], X, Y, color);
        place(0, t == 0x07 ? 0xD8 : 0xD7, X + 1, Y, color);
        int g = b[3] + 0xAD;
        place(7, 0x19, X - gw(g) / 2, Y, color);
        put(g, X + gw(g) * 5 / 2 + 0x1F, row_a(Y), color);
        break;
    }
    case 0x09: break;
    case 0x0B: /* FUN_08a113d8 */
    case 0x13: /* FUN_08a11e9c */
        range_picture(2, b + 2, true, X, Y, color);
        break;
    case 0x0A: { /* FUN_08a1119c: the weapon / option, then the count and its unit */
        int u = b[4], nx = X, ny = Y;
        if (u <= 9) {
            int g = u < 6 ? 0xCC : 0xC4, x2 = X + 0x1F, yr = Y + (0x3E - gw(g)) / 2 + 1;
            put(g, x2 - gw(g), yr, color);
            if (u == 0)
                put(0xB8, x2, yr, color);
            else
                int_draw(u < 6 ? u : u - 5, 1, x2, yr, color);
            nx = x2 - 2 * gw(g);
            ny = row_b(Y);
        }
        int_centre(b[2] | b[3] << 8, 3, nx, ny, color, &end);
        unit_mark(b[5], nx + end, ny, color);
        break;
    }
    case 0x0C: { /* FUN_08a1144c */
        range_picture(1, b + 2, true, X, Y, color);
        int g = tab(0x08C1EF9Cu, b[6] & 0xF, 4), x2 = X + 0x1F, yc = row_c(Y);
        put(g, x2 - gw(g) * 3 / 2, yc, color);
        int_draw(b[7] & 0xF, 1, x2 - gw(g) / 2, yc, color);
        unit_mark(b[7] >> 4, x2 + gw(g) / 2, yc, color);
        break;
    }
    case 0x0D: { /* FUN_08a115a8 */
        range_picture(1, b + 2, true, X, Y, color);
        int x4 = X - gw(0xBD) * 3 / 2 + 0x1F, yc = row_c(Y), off = (2 - digit_count(b[6])) * gw(0xAC) / 2;
        int_centre(b[6], 2, x4, yc, color, &end);
        put(0xBD, x4 - gw(0xBD) + off, yc, color);
        int x5 = x4 + end + 1;
        put(0xD0, x5, yc, color);
        unit_mark(b[7], x5 + gw(0xBD), yc, color);
        break;
    }
    case 0x0E: { /* FUN_08a116e4 */
        range_picture(1, b + 2, true, X, Y, color);
        int yc = row_c(Y);
        int_draw(b[7] & 0xF, 1, X + 0x1F - gw(0xAC), yc, color);
        unit_mark(b[7] >> 4, X + 0x1F, yc, color);
        break;
    }
    case 0x0F: { /* FUN_08a117cc */
        place(0, tab(0x08C1EFDCu, b[2], 3), X + 1, Y, color);
        int x4 = X - gw(0xAC) * 5 / 2 + 0x1F, yb = row_b(Y);
        int_centre(b[3], 3, x4, yb, color, &end);
        put(0xD6, x4 + end + 1, yb, color);
        unit_mark(b[4], x4 + end + 1 + gw(0xAC), yb, color);
        break;
    }
    case 0x10: { /* FUN_08a11900 */
        place(3, 0x44, X, Y - 2, color);
        int u = b[2];
        if (u == 9)
            stack2(0x10C, 0xF0, X, Y, color);
        else if (u >= 10 && u <= 13)
            counter_input(32 + u - 10, X, Y, color); /* FUN_08a0fe44 */
        else if (u == 15)
            stack2(0xD9, 0xE4, X, Y, color);
        else if (u >= 16 && u <= 20) {
            int r = row_a(Y) - 6, g = u + 0x150;
            put(0x15E, centred_x(0x15E, X), r, color);
            put(g, centred_x(g, X), r + gh(g) - 1, color);
        } else
            place(9, tab(0x08C1EFE8u, u, 21), X, Y, color);
        break;
    }
    case 0x11: { /* FUN_08a11ac8 */
        int x4 = X - 2 * gw(0xAC) + 0x1F, r = row_a(Y);
        int_centre(b[2], 3, x4, r, color, &end);
        put(0xD6, x4 + end + 1, r, color);
        break;
    }
    case 0x12: { /* FUN_08a11b8c */
        place(0, tab(0x08C1F03Cu, b[4], 2), X, Y, color);
        int x4 = X + (0x3E - gw(0xAC)) / 2 - 2 * gw(0xAC), yb = row_b(Y);
        int_centre(b[2] | b[3] << 8, 3, x4, yb, color, &end);
        put(0x16A, x4 + end + 1, yb, color);
        unit_mark(b[5], x4 + end + gw(0xAC) + 1, yb, color);
        break;
    }
    case 0x14: /* FUN_08a11f10 */
        range_picture(1, b + 2, true, X, Y, color);
        place(11, tab(0x08C1F078u, b[6], 2), X, Y, color);
        break;
    case 0x15: /* FUN_08a11fb8 */
        place(9, tab(0x08C1F080u, b[2], 12), X, Y, color);
        break;
    case 0x16: { /* FUN_08a12044 */
        int r = row_a(Y);
        put(0xEE, X + 0x1F - 3 * gw(0xAC), r, color);
        int_centre((int8_t)b[2] + 1, 2, X + 0x1F + gw(0xAC) + 1, r, color, NULL);
        break;
    }
    case 0x18: { /* FUN_08a1217c */
        int xs = X - gw(0xCC) / 2, r = row_a(Y), wc = gw(0xCC);
        put(0xCC, xs + 0x1F - 2 * wc, r, color);
        int_draw(b[2] + 1, 1, xs + 0x1F - wc, r, color);
        int ym = r + gh(0xCC) / 2;
        if (b[3] == 0x10) {
            put(0xCC, xs + 0x26, ym - gh(0xCC) / 2, color);
            put(0xB7, xs + 0x26 + wc, ym - gh(0xB7) / 2, color);
        } else {
            int g = tab(0x08C1F0B0u, b[3], 17);
            put(g, xs + 0x20, ym - gh(g) / 2, color);
        }
        break;
    }
    case 0x1A: /* FUN_08a12978 */
        counter_title(b[6] & 0xF, X, Y, color);
        if (b[7] == 2)
            value_or_counter(c, X, Y, color);
        else if ((b[6] & 0xF0) == 0x80) {
            int x4 = X - 4 * gw(0xAC) + 0x1F, r = row_a(Y);
            int v = (int)(uint32_t)(b[2] | b[3] << 8 | b[4] << 16 | (uint32_t)b[5] << 24);
            fixed_centre(v, x4, r, color, &end);
            unit_mark(b[7], x4 + end + 1, r, color);
        } else {
            char name[16];
            int n = face_counter(b[6] >> 4, name, sizeof name), r = row_a(Y);
            int xn = X + (0x3E - (n + 1) * gw(0x121)) / 2;
            ascii_draw(name, n, xn, r, color);
            unit_mark(b[7], xn + gw(0x121) * n + 1, r, color);
        }
        break;
    case 0x1C: { /* FUN_08a12f0c: the stick (FUN_08a0f8f4), the value, its unit */
        int g = b[2] == 0 ? 0x7B : 0x7C, x4 = X - 4 * gw(0xAC) + 0x1F, r = row_a(Y);
        put(g, centred_x(g, X), Y + 7, color);
        fixed_centre((int8_t)b[3] * 100, x4, r, color, &end);
        unit_mark(b[4], x4 + end + 1, r, color);
        break;
    }
    case 0x1D: /* FUN_08a108ac */
        place(9, tab(0x08C1EEE8u, b[2], 4), X, Y, color);
        break;
    case 0x1E: case 0x1F: { /* Move / Rotate: infinity, or the number and its unit */
        int16_t v = (int16_t)(b[4] | b[5] << 8);
        int r = row_a(Y);
        if (v == 0) {
            put(0xE0, X + (0x3E - gw(0xE0)) / 2, r, color);
            break;
        }
        int cw = gw(0xC4), nx = t == 0x1E ? X - 2 * cw + 0x1F : X - cw - cw / 2 + 0x1F;
        int_centre(v, 3, nx, r, color, &end); /* FUN_08a0daf8 / FUN_08a0dbec */
        put(t == 0x1E ? 0xD0 : 0x104, nx + end + 1, r, color);
        break;
    }
    case 0x24: { /* FUN_08a10c84: the time "nn/30 s" */
        int r = row_a(Y), xs = X - gw(0xAC) / 2;
        int_right(b[3], 2, xs - 2 * gw(0xAC) + 0x1F, r, color);
        put(0x169, xs + 0x1D, r - 1, color);
        put(0x16A, xs + gw(0x169) + 0x1F, r, color);
        break;
    }
    case 0x26: { /* FUN_08a10f6c: the mode mark, weapon and count, the range */
        int g = tab(0x08C1ED80u, b[7] & 0xF, 3);
        if (g != 0x16B)
            put(g, X - gw(g) / 2 + 0x2E, Y + 0xF, color);
        weapon_count(b[6] & 7, (b[6] & 0xF8) >> 3, X, row_c(Y), color);
        range_picture(1, b + 2, true, X, Y, color);
        break;
    }
    case 0x27: /* FUN_08a11018 */
        weapon_count(b[4], b[5], X, row_c(Y), color);
        dial_pair(b[2], (int8_t)b[3], X, Y - gh(0x6F) / 2 + 0x23, color);
        break;
    case 0x28: { /* FUN_08a12840: the mark, then the two counters' names */
        int g = b[4] == 0 ? 0xBB : 0xC3, aw = gw(0xAC), x4 = X - aw + 0x1D, y2 = Y + 0x23, y3;
        char name[16];
        put(g, gw(g) / 2 + X + 0x1F, Y - gh(g) + 0x1F, color);
        put(0xB9, x4 - 2 * aw, y2, color);
        ascii_draw(name, face_counter(b[2], name, sizeof name), x4, y2, color);
        y3 = gh(0xAC) + y2 + 3;
        put(0xBA, x4 - 2 * aw, y3, color);
        ascii_draw(name, face_counter(b[3], name, sizeof name), x4, y3, color);
        break;
    }
    case 0x29: { /* Start Reticle (FUN_08a0f128 from X + 1) */
        int x1 = X + 1;
        if (b[2] == 5) {
            put(0xA8, (gw(0xA8) >> 3) + x1 + 0x1F, Y - gh(0xA8) + 0x1F, color);
            break;
        }
        put(0xA7, (gw(0xA7) >> 3) + x1 + 0x1F, Y - gh(0xA7) + 0x1F, color);
        if (b[2] == 6)
            put(0x9F, x1 + (0x3E - gw(0x9F)) / 2, row_a(Y), color);
        else {
            put(0xCC, x1 + 0x1F - gw(0xCC), row_a(Y), color);
            int_draw(b[2] + 1, 1, x1 + 0x1F, row_a(Y), color);
        }
        break;
    }
    case 0x2A: { /* Move Reticle (FUN_08a13044: FUN_08a0f418, then the dials) */
        int g = b[2] == 0 ? 0xBB : 0xC3;
        put(g, gw(g) / 2 + X + 0x1F, Y - gh(g) + 0x1F, color);
        dial_pair((b[4] | b[5] << 8) / 200, (int16_t)(b[6] | b[7] << 8) / 200, X, Y + 0x1F, color);
        break;
    }
    case 0x2B: { /* Shoot Reticle (FUN_08a0ef3c from (X + 1, Y + 8), FUN_08a0f2b4) */
        int g = tab(0x08C1ED80u, b[3], 3);
        if (g != 0x16B)
            put(g, X + 1 - gw(g) / 2 + 0x2E, Y + 8 + 0xF, color);
        weapon_count(b[2], b[4], X, row_a(Y), color);
        break;
    }
    case 0x2C: { /* FUN_08a10e0c: the altitude */
        int x6 = X - 2 * gw(0xC4) + 0x1F, r = row_a(Y);
        if (b[3] == 2) {
            int_centre(b[2], 3, x6, r, color, &end);
            put(0xD0, x6 + end + 1, r, color);
        } else {
            int_centre(10, 2, x6, r, color, &end);
            put(0xD0, x6 + end + 1, r, color);
            put(b[3] == 0 ? 0xD4 : 0xD3, x6 + 3 * gw(0xC4) + 2, r, color);
        }
        break;
    }
    case 0x2E: { /* FUN_08a11d48 */
        put(tab(0x08C1F044u, b[6] & 0xF, 3), X + 0x21, Y + 0x11, color);
        range_picture(1, b + 2, true, X, Y, color);
        int g4 = tab(0x08C1F050u, b[6] >> 4, 3), yd = row_d(Y);
        put(g4, X + 0x1F - 2 * gw(g4), yd, color);
        put(tab(0x08C1F05Cu, b[7], 7), X + 0x1F - gw(g4) / 2, yd + gh(g4) - 0x12, color);
        break;
    }
    case 0x2F: { /* FUN_08a12334 */
        int r = row_a(Y), w = gw(0xC4);
        if (b[6] == 1) {
            range_picture(2, b + 2, false, X + 2, Y, color);
            put(0xC4, X + 0x1F + w, r, color);
            put(0xC3, X + 0x1F + 2 * w, r, color);
        } else {
            int x4 = X - w + 0x1D;
            put(0xC4, x4, r, color);
            put(0xBB, x4 + w, r, color);
            put(0xBB, x4 + 2 * w, r, color);
        }
        break;
    }
    case 0x30: { /* FUN_08a12490 */
        int x2 = X + 0x1F, r = row_a(Y);
        if (b[2] == 0)
            put(0x110, x2 - gw(0x110) / 2, r, color);
        else {
            put(0xCC, x2 - gw(0xCC), r, color);
            int_draw(b[2], 1, x2, r, color);
        }
        break;
    }
    case 0x31: /* FUN_08a127e0 */
        counter_title(b[2], X, Y, color);
        place(7, 0x48, X, Y, color);
        break;
    case 0x32: /* FUN_08a131fc */
        place(0, 0x6E, X, Y - 3, color);
        place(0, 0xA8, X + gw(0x6E) / 2 + 2, Y + 4, color);
        break;
    case 0x33: { /* FUN_08a12dd4: the view (FUN_08a0f6f4), the distance (FUN_08a0f78c) */
        place(3, 0x7F, X - 2, Y - 6, color);
        place(9, tab(0x08C1ED98u, b[2], 8), X, Y - 6, color);
        place(9, 0xA2, X, Y + gh(0xA2) - 6, color);
        int g = tab(0x08C1EDB8u, b[3], 3);
        put(g, X + gw(g) + 0x1C, Y + gh(g) + 0xB, color);
        break;
    }
    case 0x34: { /* Alert (FUN_08a1328c) */
        place(0, b[3] == 5 ? 0x21 : 0x1A, X, Y - 0xC, color);
        if (b[3] != 5) { /* FUN_08a0f4d4: the alert's arrow */
            static const int16_t k_arrow[4][3] = {{0x82, 0x14, -9}, {0x80, -0x14, -9}, {0x81, 0, -0x14}, {0x83, 0, 1}};
            if (b[3] < 4) {
                int g = k_arrow[b[3]][0];
                put(g, k_arrow[b[3]][1] + X + (0x3E - gw(g)) / 2, k_arrow[b[3]][2] + Y - 4 + (0x3E - gh(g)) / 2, color);
            }
        }
        int r = row_a(Y);
        if (b[2] != 5) {
            int_centre(b[2] + 1, 1, X + gw(0x84) - 1, r, color, NULL);
            put(0x84, X + 2, r - gh(0x84) / 3, color);
        }
        int x3 = gw(0x16A) + X + 0x1D;
        int_centre(b[4], 1, x3, r, color, &end);
        put(0x16A, x3 + end + 1, r, color);
        break;
    }
    default:
        break;
    }
}

/* Button Assignment's face (FUN_08a12e5c): the pad, then the mode's label.
 * FUN_08a0f800: for each of the 10 buttons (bit i of the chip's u16 at +2, masked
 * 0x3FF by FUN_089faa78; FUN_089fab90 / FUN_089fac58), the table at 0x08c1edc4 gives
 * 8 bytes: the glyph when the bit is clear, the glyph when it is set, and its place
 * in the chip (u16 x, u16 y), drawn there as is (FUN_08a0ca88). FUN_08a0f8b0: the
 * label is glyph s32 0x08c1ee14[byte +4] in placement 11 (lower half), one pixel right. */
#define T_PAD_FACE ADDR(0x08C1EDC4u)
#define T_PAD_LABEL ADDR(0x08C1EE14u)
#define PAD_FACE_BUTTONS 10

static bool pad_face(const PgChipCommand *c, float x, float y, uint32_t color)
{
    if (pgchip_type(c) != 0x1B)
        return false;
    int mask = (c->b[2] | c->b[3] << 8) & 0x3FF;
    for (int i = 0; i < PAD_FACE_BUTTONS; i++) {
        uint32_t a = T_PAD_FACE + 8u * (uint32_t)i;
        int lit = mask >> i & 1;
        Sprite s = glyph(rd16(a + 2u * (uint32_t)lit));
        draw_sprite(soft_pic(PIC_ICON), s, x + 1 + rd16(a + 4), y + 1 + rd16(a + 6), color);
    }
    if (c->b[4] < 5) /* the table's 5 modes */
        draw_glyph(11, rd32(T_PAD_LABEL + 4u * c->b[4]), x + 1, y, color);
    return true;
}

static Sprite tile_rec(uint32_t a)
{
    return (Sprite){rd16(a), rd16(a + 2), rd8(a + 4), rd8(a + 5)};
}

/* FUN_08a0c008: the chip's tile (blue / green / red / yellow by kind, the Return
 * tile), the faded row when it's switched off (bit 7 clear). */
static bool g_no_face; /* soft_draw_chip_px(.., false): the tile alone */
/* FUN_08a0c008's mode 1: the tile from the second set (sd_chip0's pale tiles), the
 * face as usual. CPgChipWnd's draw (FUN_08a2b9c0) uses it for the cells being
 * selected, as PPSSPP shows them (grey-white chips). */
static bool g_tile_pale;
static void draw_tile(const PgChipCommand *c, float x, float y)
{
    int t = pgchip_type(c);
    if (!pgchip_valid_type(t))
        return;
    int faded = !(c->b[0] & 0x80) && t != PGCHIP_RETURN;
    int set = faded || g_tile_pale;
    Sprite s = t == PGCHIP_RETURN ? tile_rec(T_TILE_RETURN + 6u * (uint32_t)set)
                                  : tile_rec(T_TILE_KIND + 0x18u * (uint32_t)set + 6u * (uint32_t)pgchip_kind(t));
    draw_sprite(soft_pic(PIC_CHIP), s, x, y, 0xFFFFFFFF);
    if (t == PGCHIP_RETURN || g_no_face)
        return;
    uint32_t color = faded ? 0x80FFFFFF : 0xFFFFFFFF;
    if (pad_face(c, x, y, color))
        return;
    if (!face_custom(t)) {
        int layout;
        int32_t word = face_word(c, &layout);
        if (word >= 0 && (word & 0xFFFF) == 0 && !layout && t != 1)
            word = -1; /* face_glyph's rule: glyph 0 in placement 0 is only NOP's */
        draw_glyph_word(layout, word, x, y, color);
    }
    face_extra(c, (int)x + 1, (int)y + 1, color);
}

/* FUN_08a13468: an exit's arrow, from sd_cara0 by the processing mode and the
 * direction; the branch's arrows are the row 0x80 down, the faded ones 0x100 right. */

void soft_draw_chip_px(const PgChipCommand *c, int x, int y, bool face)
{
    bool keep = g_px;
    g_px = true;
    g_no_face = !face;
    draw_tile(c, (float)x, (float)y);
    g_no_face = false;
    g_px = keep;
}

static void draw_arrow(const PgChipCommand *c, int dir, bool branch, float x, float y, bool faded)
{
    if (dir < 0)
        return;
    int attr = pgchip_attribute(c) ? 1 : 0;
    int k = rd32(T_ARROW_PICK + 0x20u * (uint32_t)attr + 4u * (uint32_t)dir);
    uint32_t a = T_ARROW + 10u * (uint32_t)k;
    Sprite s = {rd16(a) + (faded ? 0x100 : 0), rd16(a + 2) + (branch ? 0x80 : 0), rd8(a + 4), rd8(a + 5)};
    int dx = (int16_t)rd16(a + 6), dy = (int16_t)rd16(a + 8);
    draw_sprite(arrow_pic(), s, x + dx, y + dy, 0xFFFFFFFF);
}

/* FUN_08a0be68 (the debug menu's SYSTEM > CHIP, FUN_08bbd124): the tile (FUN_08a0c008
 * mode 0), the face (FUN_08a13430), the exit's and the branch's arrows (FUN_08a0c1d0 /
 * FUN_08a0c37c -> FUN_08a13468 mode 0) and, when FUN_089fd378 says so (not a chip type,
 * or bit 6 or 7 clear on anything but a Return), sd_qest0 as a 0x40 x 0x40 sprite at the
 * chip's corner (FUN_08a0c718). The pictures it is given (parts/test/sd_chip0, sd_cicn0,
 * sd_qest0, sd_cara0) aren't on the disc, so all are drawn blank (g_blank_pics). Blank,
 * the tile's row (faded or not) and the arrows' look change only which texels are
 * read, so mode 0 and this editor's own drawing agree. */
void soft_draw_chip_blank(const PgChipCommand *c, int x, int y)
{
    bool keep = g_px, keep_blank = g_blank_pics;
    g_px = true;
    g_blank_pics = true;
    int t = pgchip_type(c);
    draw_tile(c, (float)x, (float)y);
    if (pgchip_valid_type(t)) {
        draw_arrow(c, pgchip_exit_dir(c), false, (float)x, (float)y, false);
        draw_arrow(c, pgchip_branch_dir(c), true, (float)x, (float)y, false);
    }
    if (!pgchip_valid_type(t) || ((!(c->b[0] & 0x40) || !(c->b[0] & 0x80)) && t != PGCHIP_RETURN)) {
        draw_sprite(blank_pic(), (Sprite){0, 0, 0x40, 0x40}, (float)x, (float)y, 0xFFFFFFFF);
    }
    g_blank_pics = keep_blank;
    g_px = keep;
}

/* CAreaWnd's floor (FUN_08a2c7d4): sd_soct0-3 (CSoftPicture 0x15-0x18) tiled on the
 * cells' 0x50 pitch: soct0 (0x40 x 0x40) on every cell from -1 to the width, soct1
 * (0x10 wide) in the column gaps, soct2 (0x10 high) in the row gaps, soct3 where the
 * gaps cross; the gaps start at the window + 0x1D. Clipped to the window. */
static void draw_floor(int program, int ox, int oy, int w, int n)
{
    int x0 = ox + 0x1D, y0 = oy + 0x1D;
    sceGuScissor(SDL_max(sx(ox), 0), SDL_max(sy(oy), 0), SDL_min(sx(ox) + sl(w), 480) - SDL_max(sx(ox), 0),
                 SDL_min(sy(oy) + sl(w), 272) - SDL_max(sy(oy), 0));
    for (int j = -1; j <= n; j++)
        for (int k = -1; k <= n; k++) {
            int cx = x0 + GAP + PITCH * k, cy = y0 + GAP + PITCH * j, gx = x0 + PITCH * k, gy = y0 + PITCH * j;
            draw_sprite(soft_pic(SD(0x15)), (Sprite){0, 0, CELL, CELL}, cx, cy, 0xFFFFFFFF);
            if (k >= 0)
                draw_sprite(soft_pic(SD(0x16)), (Sprite){0, 0, GAP, CELL}, gx, cy, 0xFFFFFFFF);
            if (j >= 0)
                draw_sprite(soft_pic(SD(0x17)), (Sprite){0, 0, CELL, GAP}, cx, gy, 0xFFFFFFFF);
            if (j >= 0 && k >= 0)
                draw_sprite(soft_pic(SD(0x18)), (Sprite){0, 0, GAP, GAP}, gx, gy, 0xFFFFFFFF);
        }
    sceGuScissor(0, 0, 480, 272);
    (void)program;
}

/* CAreaWnd's frame (FUN_08a2cddc), drawn over the floor and chips: sd_wind1
 * (CSoftPicture 0x21, W x H) cut 0x25 from the top and left and 0x2B from the right and
 * bottom; the corners, then the edges' middles (W - 0x50 wide, H - 0x50 high) repeated
 * from the corner on while they start before the far corner. */
static void draw_frame(int ox, int oy, int w, int h)
{
    Picture *p = soft_pic(SD(0x21));
    if (!p)
        return;
    int W = picture_width(p), H = picture_height(p), ew = W - 0x50, eh = H - 0x50;
    int rx = ox + w - 0x2B, by = oy + h - 0x2B;
    draw_sprite(p, (Sprite){0, 0, 0x25, 0x25}, ox, oy, 0xFFFFFFFF);
    draw_sprite(p, (Sprite){W - 0x2B, 0, 0x2B, 0x25}, rx, oy, 0xFFFFFFFF);
    draw_sprite(p, (Sprite){0, H - 0x2B, 0x25, 0x2B}, ox, by, 0xFFFFFFFF);
    draw_sprite(p, (Sprite){W - 0x2B, H - 0x2B, 0x2B, 0x2B}, rx, by, 0xFFFFFFFF);
    for (int x = ox + 0x25; ew > 0 && x < rx; x += ew) {
        draw_sprite(p, (Sprite){0x25, 0, ew, 0x25}, x, oy, 0xFFFFFFFF);
        draw_sprite(p, (Sprite){0x25, H - 0x2B, ew, 0x2B}, x, by, 0xFFFFFFFF);
    }
    for (int y = oy + 0x25; eh > 0 && y < by; y += eh) {
        draw_sprite(p, (Sprite){0, 0x25, 0x25, eh}, ox, y, 0xFFFFFFFF);
        draw_sprite(p, (Sprite){W - 0x2B, 0x25, 0x2B, eh}, rx, y, 0xFFFFFFFF);
    }
}

/* The cells being selected in `program`: a range (Select Area, mode 4 and its menu)
 * as x0..x1, y0..y1; false when none. */
static bool range_in(int program, int *x0, int *y0, int *x1, int *y1)
{
    int ax, ay, bx, by;
    if (!(g.mode == M_RANGE || (g.mode == M_RANGE_MENU && !g.range_from_pick)) ||
        area_at(g.ax, g.ay, &ax, &ay) != program)
        return false;
    area_at(g.cx, g.cy, &bx, &by);
    *x0 = ax < bx ? ax : bx;
    *x1 = ax < bx ? bx : ax;
    *y0 = ay < by ? ay : by;
    *y1 = ay < by ? by : ay;
    return true;
}

/* Picked one by one (mode 0x10 and its menu) */
static bool picking(int program)
{
    return (g.mode == M_PICK || (g.mode == M_RANGE_MENU && g.range_from_pick)) && program == g.pick_program;
}

static bool cell_selected(int program, int x, int y)
{
    int x0, y0, x1, y1;
    if (range_in(program, &x0, &y0, &x1, &y1))
        return x >= x0 && x <= x1 && y >= y0 && y <= y1;
    return picking(program) && g.picked[program][y * area_w(program) + x];
}

static void draw_area(int program)
{
    PgChipArea a = pgchip_area(&g.sw, program);
    if (!a.width)
        return;
    int ox, oy;
    area_px_origin(program, &ox, &oy);
    int w = area_px(program);
    draw_floor(program, ox, oy, w, a.width);
    /* the chips (FUN_08a2b3d8: only cells holding a chip, FUN_089fcdf8; an empty cell
     * shows the floor) */
    for (int y = 0; y < a.width; y++)
        for (int x = 0; x < a.width; x++) {
            int px, py;
            cell_px(program, x, y, &px, &py);
            const PgChipCommand *c = pgchip_at(&a, x, y);
            if (grid_mouse_mode()) { /* the port's mouse: the cell and half the gaps round it */
                int gx, gy;
                area_cell_origin(program, &gx, &gy);
                mouse_target(&g.cx, CELL_ID(gx + x, gy + y), sx(px - GAP / 2), sy(py - GAP / 2), sl(PITCH), sl(PITCH));
            }
            if (pgchip_valid_type(pgchip_type(c))) {
                int gx, gy, from;
                area_cell_origin(program, &gx, &gy);
                g_tile_pale = cell_selected(program, x, y) ||
                              (g.mode == M_EDIT && mouse_drag_moved() && mouse_dragging(&g.cx, &from) &&
                               from == CELL_ID(gx + x, gy + y)); /* the port's: a chip being dragged */
                draw_tile(c, px, py);
                g_tile_pale = false;
            }
        }
    /* the arrows over the chips */
    for (int y = 0; y < a.width; y++)
        for (int x = 0; x < a.width; x++) {
            const PgChipCommand *c = pgchip_at(&a, x, y);
            if (!pgchip_is_chip(c))
                continue;
            int px, py;
            cell_px(program, x, y, &px, &py);
            bool faded = !(c->b[0] & 0x80);
            draw_arrow(c, pgchip_exit_dir(c), false, px, py, faded);
            draw_arrow(c, pgchip_branch_dir(c), true, px, py, faded);
        }
    draw_frame(ox, oy, w, w);
    /* START over the start column (sd_start, CSoftPicture 0x15) */
    int px, py;
    cell_px(program, *a.start, 0, &px, &py);
    Picture *start = soft_pic(PIC_START);
    if (start)
        picture_draw_ex(start, sx(px), sy(py - 0x20), 0, sl(0x40), sl(0x20), 0, 0, picture_width(start),
                        picture_height(start), BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    /* The selection's outline (CPgChipWnd::CRectCursor): the cursor's frame round the
     * range, or round the picked chips' bounds, as PPSSPP shows it */
    int x0, y0, x1, y1;
    bool any = range_in(program, &x0, &y0, &x1, &y1);
    if (!any && picking(program)) {
        x0 = y0 = a.width;
        x1 = y1 = -1;
        for (int i = 0; i < a.width * a.width; i++)
            if (g.picked[program][i]) {
                int cx = i % a.width, cy = i / a.width;
                x0 = cx < x0 ? cx : x0;
                x1 = cx > x1 ? cx : x1;
                y0 = cy < y0 ? cy : y0;
                y1 = cy > y1 ? cy : y1;
                any = true;
            }
    }
    if (any) {
        int qx, qy;
        cell_px(program, x0, y0, &qx, &qy);
        ui_frame(ui_part(PART_BF_CUR0), sx(qx) - 3, sy(qy) - 3, sl(PITCH * (x1 - x0) + CELL) + 6,
                 sl(PITCH * (y1 - y0) + CELL) + 6, 6, 1.0f);
    }
}

/* The block being moved or copied, where it would go. */
static void draw_paste(void)
{
    int x, y, p = cursor_area(&x, &y);
    if (p < 0)
        return;
    PgChipArea a = pgchip_area(&g.sw, p);
    for (int cy = 0; cy < g.clip.h; cy++)
        for (int cx = 0; cx < g.clip.w; cx++) {
            const PgChipCommand *c = &g.clip.chips[cy * g.clip.w + cx];
            if (!pgchip_is_chip(c) || !pgchip_in_area(&a, x + cx, y + cy))
                continue;
            int px, py;
            cell_px(p, x + cx, y + cy, &px, &py);
            draw_tile(c, px, py);
            ui_fill(sx(px), sy(py), sl(CELL), sl(CELL), 0x4000FF00);
        }
}

static void draw_cursor_box(int x, int y, int w, int h)
{
    ui_cursor_frame(&g, true, ui_part(PART_BF_CUR0), x, y, w, h, 6);
}

/* The chip grid's cursor (CPgChipCursor's draw, FUN_08a20bb0): the picture sd_crsl0
 * (soft picture type 6) whole at the cell's corner, tinted gray by its brightness:
 * 1.0, or 0.6 while Pull / Drag has a direction done (FUN_08a209e8). */
static void draw_grid_cursor(int px, int py)
{
    Picture *pic = soft_pic(SD(6));
    if (!pic) {
        draw_cursor_box(sx(px) - 3, sy(py) - 3, sl(CELL) + 6, sl(CELL) + 6);
        return;
    }
    uint32_t b = (uint32_t)(tw_val(&g_pull.bright) * 255.0f) & 0xFF;
    int w = picture_width(pic), h = picture_height(pic);
    picture_draw_ex(pic, sx(px), sy(py), 0, sl(w), sl(h), 0, 0, w, h, BLEND_ALPHA,
                    0xFF000000u | b << 16 | b << 8 | b, 0, 0, 0, 0);
}

/* A nine-slice of `pic` with `border` pixels kept (CWnd's FUN_08ae4308), blended. */
static void nine_slice(Picture *pic, int x, int y, int w, int h, int border, uint32_t color, int blend)
{
    if (!pic || w <= 0 || h <= 0)
        return;
    int pw = picture_width(pic), ph = picture_height(pic), b = border;
    if (w < 2 * b) w = 2 * b;
    if (h < 2 * b) h = 2 * b;
    int xs[3] = {x, x + b, x + w - b}, ws[3] = {b, w - 2 * b, b};
    int ys[3] = {y, y + b, y + h - b}, hs[3] = {b, h - 2 * b, b};
    int us[3] = {0, b, pw - b}, uw[3] = {b, pw - 2 * b, b};
    int vs[3] = {0, b, ph - b}, vh[3] = {b, ph - 2 * b, b};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (ws[i] > 0 && hs[j] > 0)
                picture_draw_ex(pic, xs[i], ys[j], 0, ws[i], hs[j], us[i], vs[j], uw[i], vh[j], blend, color, 0, 0, 0, 0);
}

/* CPgChipWnd::CInfoWnd's draw (FUN_08a1fbd4): the layout's background (FUN_08a1fd00,
 * picture type 39 + layout), the chips (FUN_08a2d814), the cursor (FUN_08a2de88) and
 * the part of the grid on screen (FUN_08a2dab8). */
static void draw_minimap(bool cursor)
{
    int base, mx, my, mw, mh;
    if (!minimap(&base, &mx, &my, &mw, &mh))
        return;
    uint32_t k = 4u * (uint32_t)base;
    int sw = rds16(T_MINI_SIZE + k), sh = rds16(T_MINI_SIZE + k + 2);
    int ox = rds16(T_MINI_OFFSET + k), oy = rds16(T_MINI_OFFSET + k + 2);
    int tx = rds16(T_MINI_STEP + k), ty = rds16(T_MINI_STEP + k + 2);
    int u0 = rds16(T_MINI_START + k), v0 = rds16(T_MINI_START + k + 2);
    Picture *back = soft_pic(SD(39 + base));
    if (back)
        picture_draw(back, mx, my, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    /* the chips, a pass per kind with that kind's palette (0x08c20514) */
    Picture *cells = soft_pic(SD(0x25));
    int cols = area_w(1) ? area_w(0) + 1 + area_w(1) : area_w(0);
    int rows = area_w(2) ? area_w(1) + 1 + area_w(2) : area_w(0);
    for (int kind = 0; cells && kind < 4; kind++) {
        picture_set_palette(cells, rd32(T_MINI_KIND + 4u * (uint32_t)kind));
        for (int gy = 0; gy < rows; gy++)
            for (int gx = 0; gx < cols; gx++) {
                int ax, ay, p = area_at(gx, gy, &ax, &ay);
                if (p < 0)
                    continue;
                PgChipArea a = pgchip_area(&g.sw, p);
                const PgChipCommand *c = pgchip_at(&a, ax, ay);
                int exit = pgchip_is_chip(c) ? pgchip_exit_dir(c) : -1;
                if (exit < 0 || pgchip_kind(pgchip_type(c)) != kind)
                    continue; /* FUN_08a1fdf4: a chip, not a Return, with an exit */
                int branch = pgchip_branch_dir(c);
                if (branch < 0)
                    branch = exit;
                int u = u0 + sw * rd32(T_MINI_DIR + 4u * (uint32_t)branch);
                int v = v0 + sh * rd32(T_MINI_DIR + 4u * (uint32_t)exit);
                picture_draw_ex(cells, mx + ox + gx * (sw + tx), my + oy + gy * (sh + ty), 0, sw, sh, u, v, sw, sh,
                                BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
            }
    }
    if (cells)
        picture_set_palette(cells, -1);
    Picture *frame = soft_pic(SD(0x26));
    /* the cursor's cell, colour FC 7F 6A, a 2-pixel border, added */
    if (cursor)
        nine_slice(frame, mx + ox + g.cx * (sw + tx), my + oy + g.cy * (sh + ty), sw, sh, 2, 0xFF6A7FFC, BLEND_ADD);
    /* the screen's part of the grid, scaled to the map, a 4-pixel border, added */
    int gw = (area_w(1) ? area_px(0) + area_px(1) : area_px(0)) - 0x40;
    int gh = (area_w(2) ? area_px(1) + area_px(2) : area_px(0)) - 0x40;
    int iw = mw - 2 * ox, ih = mh - 2 * oy;
    int main_x = -(int)SDL_floorf(g.view_x + 0.5f), main_y = -(int)SDL_floorf(g.view_y + 0.5f);
    /* the screen in the areas' pixels: 0x1E0 x 0x110 at the game's 1.0, more when the
     * port's zoom is out */
    int vw = (int)(0x1E0 / g_scale + 0.5f), vh = (int)(0x110 / g_scale + 0.5f);
    int ax0 = rds16(T_MINI_VIEW_IN + k), ay0 = rds16(T_MINI_VIEW_IN + k + 2);
    int ax1 = rds16(T_MINI_VIEW_OUT + k), ay1 = rds16(T_MINI_VIEW_OUT + k + 2);
    if (gw > 0 && gh > 0)
        nine_slice(frame, mx + ox - ((main_x + 0x1D) * iw + gw / 2) / gw + ax0,
                   my + oy - ((main_y + 0x1D) * ih + gh / 2) / gh + ay0, (iw * vw + gw / 2) / gw - ax0 - ax1,
                   (ih * vh + gh / 2) / gh - ay0 - ay1, 4, 0xFFFFFFFF, BLEND_ADD);
}

/* The port's mouse: a chip being dragged in Edit Chips follows the pointer (its own
 * cell drawn pale), with the cursor's frame on the cell it would go to. */
static void draw_dragged_chip(void)
{
    int from, mx, my, fx, fy;
    if (g.mode != M_EDIT || !mouse_drag_moved() || !mouse_dragging(&g.cx, &from) || !mouse_pos(&mx, &my))
        return;
    int fp = area_at(from % 256, from / 256, &fx, &fy);
    if (fp < 0)
        return;
    PgChipArea a = pgchip_area(&g.sw, fp);
    const PgChipCommand *c = pgchip_at(&a, fx, fy);
    if (!c || !pgchip_is_chip(c))
        return;
    int id, tx, ty, tp;
    if (mouse_under(&g.cx, &id) && (tp = area_at(id % 256, id / 256, &tx, &ty)) >= 0) {
        int px, py;
        cell_px(tp, tx, ty, &px, &py);
        draw_grid_cursor(px, py);
    }
    float ax = g.view_x + (float)(mx - VIEW_X) / g_scale - CELL / 2.0f;
    float ay = g.view_y + (float)(my - VIEW_Y) / g_scale - CELL / 2.0f;
    draw_tile(c, ax, ay);
}

/* Pull / Drag's arrows (FUN_08a0c544 -> FUN_08a13538): sd_cara2 (straight) or
 * sd_cara3 (diagonal), the rectangle and offset from the table at 0x08C1E9E0 by
 * direction, turned by quarters (0x08C1F268), palette 1 for a chip landing on a
 * Return, added onto the picture, faded by `alpha`. (x, y) is the cell's top left. */
#define T_DEFORM_ARROW ADDR(0x08C1E9E0u) /* u16 u, v, u8 w, h, s16 dx, dy */
#define T_DEFORM_TURN ADDR(0x08C1F268u)  /* s32 quarter turns */

static Picture *cara_pic(bool diagonal)
{
    static Picture *p[2];
    static bool tried[2];
    if (!tried[diagonal]) {
        tried[diagonal] = true;
        p[diagonal] = picture_load(diagonal ? "parts/soft/sd_cara3.gim" : "parts/soft/sd_cara2.gim");
    }
    return p[diagonal];
}

static void draw_deform_arrow(bool flag, int dir, float x, float y, float alpha)
{
    Picture *pic = cara_pic(dir & 1);
    if (!pic || alpha <= 0.0f)
        return;
    uint32_t a = T_DEFORM_ARROW + 10u * (uint32_t)dir;
    int u = rd16(a), v = rd16(a + 2), w = rd8(a + 4), h = rd8(a + 5);
    int dx = (int16_t)rd16(a + 6), dy = (int16_t)rd16(a + 8);
    int turn = rd32(T_DEFORM_TURN + 4u * (uint32_t)dir) & 3;
    int dw = turn & 1 ? h : w, dh = turn & 1 ? w : h;
    int px = (int)x - 1 + dx, py = (int)y - 1 + dy;
    uint32_t color = (uint32_t)(alpha * 255.0f) << 24 | 0xFFFFFFu;
    picture_set_palette(pic, flag ? 1 : 0);
    picture_draw_ex(pic, sx((float)px), sy((float)py), 0, sl(dw), sl(dh), u, v, w, h, BLEND_ADD, color, 0, 0, 0, turn);
    picture_set_palette(pic, -1);
}

/* FUN_08a32bb8: every arrow, then the one done (Pull: pointing back out, the way to
 * take it back; Drag: pointing back in). */
static void draw_deform(void)
{
    for (int k = 0; k < PGCHIP_DIRS; k++)
        if (g_pull.arrow[k])
            draw_deform_arrow(g_pull.flag[k], g_pull.drag ? k : (k + 4) & 7, tw_val(&g_pull.x[k]),
                              tw_val(&g_pull.y[k]), tw_val(&g_pull.alpha[k]));
    int c = g_pull.chosen;
    if (c >= 0 && c < PGCHIP_DIRS)
        draw_deform_arrow(g_pull.flag[c], g_pull.drag ? (c + 4) & 7 : c, tw_val(&g_pull.cx), tw_val(&g_pull.cy),
                          tw_val(&g_pull.calpha));
}

static void draw_areas(void)
{
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    for (int p = 0; p < PGCHIP_PROGRAM_MAX; p++)
        draw_area(p);
    if (g.mode == M_PASTE)
        draw_paste();
    if (g.mode == M_DEFORM)
        draw_deform();
    int x, y, p = cursor_area(&x, &y);
    if (p >= 0 && g.mode != M_MENU && g.mode != M_CARDS && g.mode != M_COUNTERS && g.mode != M_OSK) {
        int px, py;
        cell_px(p, x, y, &px, &py);
        draw_grid_cursor(px, py);
    }
    draw_dragged_chip();
    sceGuDisable(GU_SCISSOR_TEST);
    draw_minimap(p >= 0 && g.mode != M_MENU && g.mode != M_CARDS && g.mode != M_COUNTERS && g.mode != M_OSK);
    /* the port's mouse: the windows over the grid keep their clicks (the title band,
     * the key guide and help line, the mini-map) */
    int base, mx, my, mw, mh;
    mouse_block(0, 0, 480, FIT_TOP);
    mouse_block(0, 0xCE, 480, 272 - 0xCE);
    if (minimap(&base, &mx, &my, &mw, &mh)) { /* the port's mini-map drag in the grid's modes */
        if (grid_mouse_mode())
            mouse_target(&g_mini, 0, mx, my, mw, mh);
        else
            mouse_block(mx, my, mw, mh);
    }
}

/* ---- the windows over the areas ---- */

/* CPgChipSelectWnd: the page's title (CDesignString 0xCF + page), its chips 9 to a
 * row, the cursor and the chip's name. */
/* CPgChipSelectWnd's draw (FUN_08a1736c), made by FUN_08a16bc8 from FUN_08a7f0d0's
 * call at (0x28, 0x16), 6 x 0x40 + 0x13 by 0xB6, a five-piece window of
 * CDesignPicture 0xCF-0xD3:
 *   - the tabs (FUN_08a14e28): page i's picture (+0xB8 + 4 i: sd_tag3a "Process",
 *     tag1a, tag0a, tag2a, tag4a "All Sorts") whole at (x + 4 + 0x48 i, y - its
 *     height), the others from the last back at half brightness, the current one
 *     last at full;
 *   - the page, clipped to (x + 8, y + 6, w - 0x11, h - 0xD), its chips from (9, 7);
 *   - the name window (+0xE0, FUN_08a16870: 0xD8 x 0x14 at (0, h), CDesignPicture
 *     0xCF-0xD3) with the chip's name at (+9, middle) in colour 8 (FUN_08a16a74);
 *   - the scroll bar (+0xE4: CCtrlScrollBarList, part 0x42, at (w - 2, 0), h + 1 tall).
 * The game scrolls the page by pixels (FUN_08a14d24); the port by rows. */
static const int k_tab_pic[CHIP_PAGES] = {0x1E, 0x1C, 0x1B, 0x1D, 0x1F};
static void draw_list(void)
{
    const int x = 0x28, y = 0x16, w = LIST_W, h = LIST_H;
    ui_five_piece(0xCF, x, y, w, h);
    for (int k = CHIP_PAGES - 1; k >= -1; k--) {
        int p = k < 0 ? g.page : k;
        if (k >= 0 && p == g.page)
            continue;
        Picture *tab = soft_pic(SD(k_tab_pic[p]));
        if (tab)
            picture_draw(tab, x + 4 + 0x48 * p, y - picture_height(tab), 0, BLEND_ALPHA,
                         p == g.page ? 0xFFFFFFFF : 0xFF808080, 0, 0);
    }
    /* the port's mouse: the window and its name line keep their clicks, the tabs and
     * the chips in full view take them */
    mouse_block(x, y, w, h + 0x14);
    for (int k = 0; k < CHIP_PAGES; k++) {
        Picture *tab = soft_pic(SD(k_tab_pic[k]));
        if (tab)
            mouse_target(&g.page, k, x + 4 + 0x48 * k, y - picture_height(tab), picture_width(tab),
                         picture_height(tab));
    }
    /* the chips at full size, as the editor's own tiles (FUN_08a0c008), clipped */
    const int vx = x + 9, vy = y + 7;
    sceGuScissor(x + 8, y + 6, w - 0x11, h - 0xD);
    sceGuEnable(GU_SCISSOR_TEST);
    g_px = true;
    int cur_x = -1, cur_y = -1;
    for (int i = 0; i < g.list_count; i++) {
        int row = i / LIST_COLS - g.list_top;
        if (row < 0 || row > LIST_SHOWN)
            continue;
        int cx = vx + (i % LIST_COLS) * LIST_CELL, cy = vy + row * LIST_CELL;
        PgChipCommand c = *savedata_chip_default(g.list[i]);
        c.b[0] |= 0x80;
        draw_tile(&c, (float)cx, (float)cy);
        if (i == g.list_cursor)
            cur_x = cx, cur_y = cy;
        if (row < LIST_SHOWN)
            mouse_target(&g.list, i, cx, cy, LIST_CELL, LIST_CELL);
    }
    g_px = false;
    if (cur_x >= 0)
        draw_cursor_box(cur_x - 1, cur_y - 1, LIST_CELL + 1, LIST_CELL + 1);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    /* the name window */
    ui_five_piece(0xCF, x, y + h, 0xD8, 0x14);
    if (g.list_count) {
        TextStyle st = text_style(0, 6, 12, 12, 0, 0, ui_game_color(8, 0xFF), 0);
        ui_text(chip_name(g.list[g.list_cursor]), &st, x + 9, y + h + (0x14 - 12) / 2, 1.0f);
    }
    int rows = (g.list_count + LIST_COLS - 1) / LIST_COLS;
    ui_scroll_bar(x + w - 2, y, h + 1, rows, LIST_SHOWN, g.list_top);
}

static void draw_range_menu(void)
{
    ui_menu_draw(&g.range_menu);
}

static void draw_cards(void)
{
    const int x = 8, y = 26;
    ui_frame(ui_part(PART_BF_SWND4), x, y, 190, 196, 8, 1.0f);
    int first = g.card_cursor - 6 < 0 ? 0 : g.card_cursor - 6;
    if (first > SAVE_CARDS - 13)
        first = SAVE_CARDS - 13;
    for (int i = 0; i < 13; i++) {
        int c = first + i;
        char name[40], line[56];
        savedata_card_name(c, name, sizeof name);
        snprintf(line, sizeof line, "%02d %s", c + 1, savedata_card_used(c) ? name : "----");
        ui_text(line, style(10, 0xFF303030), x + 12, y + 8 + i * 14, 1.0f);
        if (g.mode == M_CARDS)
            mouse_target(&g.card_cursor, c, x + 6, y + 6 + i * 14, 178, 14);
        if (c == g.card_cursor)
            draw_cursor_box(x + 6, y + 6 + i * 14, 178, 14);
    }
    oke_card_draw(g.card_cursor, 205, 22, true);
}

static void draw_counters(void)
{
    const int x = 150, y = 40;
    ui_frame(ui_part(PART_BF_SWND2), x, y, 150, 8 * 14 + 12, 8, 1.0f);
    for (int i = 0; i < 8; i++) {
        char name[16];
        counter_name(i, name, sizeof name);
        ui_text(sstr(0x12A + i), style(10, 0xFF606060), x + 12, y + 7 + i * 14, 1.0f);
        ui_text(name, style(12, 0xFF303030), x + 90, y + 6 + i * 14, 1.0f);
        if (g.mode == M_COUNTERS)
            mouse_target(&g.counter_cursor, i, x + 6, y + 5 + i * 14, 138, 14);
    }
    draw_cursor_box(x + 6, y + 5 + g.counter_cursor * 14, 138, 14);
}

/* The macro list (the game's is a CTopMenuWnd-like list at the menu's place): the
 * names, the saved ones in dark text, the empty ones greyed. */
static void draw_macros(void)
{
    const int x = 150, y = 40;
    ui_frame(ui_part(PART_BF_SWND2), x, y, 170, MACROS * 14 + 12, 8, 1.0f);
    for (int i = 0; i < MACROS; i++) {
        char name[MACRO_NAME_MAX + 1];
        macro_name(i, name, sizeof name);
        ui_text(name, style(12, macro_used(i) ? 0xFF303030 : 0xFF909090), x + 12, y + 6 + i * 14, 1.0f);
        if (g.mode == M_MACROS || g.mode == M_MACRO_SAVE)
            mouse_target(&g.macro_cursor, i, x + 6, y + 5 + i * 14, 158, 14);
    }
    draw_cursor_box(x + 6, y + 5 + g.macro_cursor * 14, 158, 14);
}

/* Windows the game puts in front of the title band: the chip list's tabs stand on top
 * of it in PPSSPP (the owner's screenshot). */
void soft_draw_over_help(void)
{
    if (g.mode == M_LIBRARY)
        chiplib_screen_draw_over_help();
}

void soft_draw_over(void)
{
    if (g.mode == M_SELECT)
        draw_list();
}

const char *soft_zoom_label(int level)
{
    static const char *const k_label[SOFT_ZOOM_LEVELS] = {"100%", "75%", "50%", "33%", "Fit"};
    return level >= 0 && level < SOFT_ZOOM_LEVELS ? k_label[level] : "?";
}

/* The button guide over the help line (CKeyGuideWnd at +0x48, text from
 * UpdateKeyGuide FUN_08a94ae4: a CSoftString per mode, picture type 0 cm_btn_p from
 * parts/soft/; style (0, 6, 12, 12)). It sits on the help window, its height above it
 * (0xCE), at x 2, or right-aligned at 0x1DE - width in the chip list (mode 0x12).
 * Only the modes the port has are listed; the paste modes' flip / turn guides
 * (0x198-0x19D) are left out because the port can't flip or turn a block yet. */
static bool g_guide_right, g_guide_above_info; /* where key_guide_string's guide goes */

static int key_guide_string(void)
{
    g_guide_right = g.mode == M_SELECT;
    g_guide_above_info = false;
    switch (g.mode) {
    case M_PARAM:
        return param_key_guide(&g_guide_right, &g_guide_above_info);
    case M_EDIT: { /* mode 3 */
        const PgChipCommand *c = cursor_chip();
        if (!c)
            return 0x192;
        int type = pgchip_type(c);
        if (!pgchip_valid_type(type))
            return 0x193; /* an empty cell: Select Individually, Pull */
        if (type == PGCHIP_RETURN)
            return 0x194;
        return pgchip_kind(type) == 1 ? 0x196 : 0x195; /* FUN_089fd528: judges turn the branch too */
    }
    case M_SELECT:
        return 0x19E;
    case M_PICK: { /* mode 6: FUN_08a1b368, the chip under the cursor is picked */
        int x, y, p = cursor_area(&x, &y);
        return p >= 0 && p == g.pick_program && g.picked[p][y * area_w(p) + x] ? 0x1A2 : 0x1A1;
    }
    case M_START: /* mode 0xF: only with a sub-program */
        return area_w(1) > 0 || area_w(2) > 0 ? 0x197 : -1;
    case M_CONNECT: /* mode 0x1A */
        return g.branch_step ? 0x1B7 : 0x1B6;
    default:
        return -1;
    }
}

static void draw_key_guide(void)
{
    static Picture *sheet;
    static bool tried;
    int id = key_guide_string();
    const char *text = g.mode == M_LIBRARY ? chiplib_screen_guide() : id >= 0 ? sstr(id) : NULL;
    /* the port's zoom label only while zoomed out: at 100 % the screen is the game's */
    bool zoom = zoom_mode() && g_zoom != 0;
    if ((!text || !*text) && !zoom)
        return;
    if (!tried) {
        tried = true;
        const char *name = ptr_string(T_SOFT_PICTURE - 0x10, 0); /* 0x08c8aac8: "cm_btn_p" */
        char path[64];
        snprintf(path, sizeof path, "parts/soft/%s.gim", name && *name ? name : "cm_btn_p");
        sheet = picture_load(path);
    }
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    int x = g_guide_right ? 0x1DE - key_guide_width(text, &st) : 2;
    /* on the help window, or (value windows) on CPgChipInfoWnd: its top - the guide's
     * height (FUN_08a94ae4's ends) */
    int y = g_guide_above_info ? param_reference_y() - (UI_HELP_Y - 0xCE) : 0xCE;
    int right = 0; /* where the game's guide ends */
    if (text && *text) {
        key_guide_draw(text, sheet, &st, x, y, 1.0f);
        right = x + key_guide_width(text, &st);
    }
    if (!zoom)
        return;
    /* The port's zoom (not in the game, docs/mod-features/chip-grid-zoom.md), drawn as
     * the guide's text: "SELECT Zoom 100%" at the right end of the strip, or a line
     * higher when the game's guide reaches it. cm_btn_p has no SELECT button picture,
     * so SELECT is written out; with the port's keyboard prompts (key_prompt.h) it is
     * SELECT's key cap. */
    char z[48];
    char sel[48];
    if (key_prompt_pc() && key_prompt_label(KEY_SELECT2, sel, sizeof sel))
        snprintf(z, sizeof z, "#mZoom %s", soft_zoom_label(g_zoom));
    else
        snprintf(z, sizeof z, "SELECT Zoom %s", soft_zoom_label(g_zoom));
    int zw = key_guide_width(z, &st), zx = 0x1DE - zw, zy = 0xCE;
    if (right + 8 > zx)
        zy -= 0x15; /* a key guide line is as tall as a button (21) */
    key_guide_draw(z, sheet, &st, zx, zy, 1.0f);
}

/* CPgChipRefWnd (Create FUN_08a13b08, draw FUN_08a13dc4): a CStripeWnd (parts
 * 0xCF-0xD3) the chip's size + (0x12, 10), on the help window's top at x -4; sd_wind6
 * nine-sliced (8) at (10, 4), the chip's size + 2; the chip as it is being edited at
 * (12, 6). */
static void draw_param_ref(void)
{
    const int x = param_reference_x(), y = param_reference_y();
    ui_five_piece(0xCF, x, y, CELL + 0x12, CELL + 10);
    nine_slice(soft_pic(SD(0x24)), x + 10, y + 4, CELL + 2, CELL + 2, 8, 0xFFFFFFFF, BLEND_ALPHA);
    PgChipCommand c = *param_chip();
    c.b[0] |= 0x80;
    g_px = true;
    draw_tile(&c, (float)(x + 12), (float)(y + 6));
    g_px = false;
}

void soft_draw(void)
{
    g_scale = zoom();
    if (g.mode == M_LIBRARY) { /* the port's library covers the grid */
        chiplib_screen_draw();
        draw_key_guide();
        return;
    }
    if (g.mode != M_PARAM || !param_full_screen())
        draw_areas();
    else
        param_draw(); /* under the key guide */
    draw_key_guide();
    switch (g.mode) {
    case M_MENU:
        ui_menu_draw(&g.menu);
        break;
    case M_SELECT: /* soft_draw_over: over the title band */
        break;
    case M_PARAM:
        if (param_full_screen())
            break; /* drawn above */
        if (param_reference_shown()) {
            draw_alpha_set(param_panel_alpha());
            draw_param_ref();
            draw_alpha_set(1.0f);
        }
        param_draw();
        break;
    case M_RANGE_MENU:
        draw_range_menu();
        break;
    case M_ASK:
        if (g.ask_kind == ASK_COPY)
            draw_cards();
        else
            ui_menu_draw(&g.menu);
        ui_ask_draw(&g.ask);
        break;
    case M_EXAMPLES:
        ui_menu_draw(&g.menu);
        ui_popup_draw(&g.examples);
        break;
    case M_CARDS:
        draw_cards();
        break;
    case M_COPY_MENU:
        ui_menu_draw(&g.menu);
        ui_popup_draw(&g.copy_menu);
        break;
    case M_LOAD_KIND:
        ui_menu_draw(&g.menu);
        g.copy_menu.steady = true; /* the keys are the next window's */
        ui_popup_draw(&g.copy_menu);
        g.copy_menu.steady = false;
        ui_popup_draw(&g.load_popup);
        break;
    case M_LOAD_LIST:
    case M_LOAD_READ:
        save_files_draw(&g.files);
        break;
    case M_COUNTERS:
    case M_OSK:
        draw_counters();
        break;
    case M_MACROS:
    case M_MACRO_SAVE:
    case M_MACRO_NAME:
        draw_macros();
        break;
    default:
        break;
    }
}

/* Edit Chips' line (FUN_08a95424, mode 3): the place-a-chip help on a blank cell or
 * a Return chip, the chip's error in red (CSoftString 0x28D on), else the sentence
 * built from the chip's settings (chip_help.c). */
static const char *edit_help(bool *error)
{
    static char text[256];
    int x, y, p = cursor_area(&x, &y);
    const PgChipCommand *c = cursor_chip();
    *error = false;
    if (!c || !pgchip_valid_type(pgchip_type(c)) || pgchip_type(c) == PGCHIP_RETURN)
        return sstr(0x24A);
    PgChipArea a = pgchip_area(&g.sw, p);
    int err = pgchip_error(&a, p, pgchip_has_subs(&g.sw), x, y);
    if (err >= 0) {
        *error = true;
        return sstr(0x28D + err);
    }
    return chip_help_text(c, true, &g.sw, text, sizeof text) ? text : NULL;
}

/* The parameter modes' line: the window's guide, else the edited chip's sentence. */
static const char *param_line(bool *error)
{
    static char text[256];
    const char *h = param_help(error);
    if (h)
        return h;
    return chip_help_text(param_chip(), false, &g.sw, text, sizeof text) ? text : NULL;
}

bool soft_help_error(void)
{
    bool error = false;
    if (g.message)
        return false;
    if (g.mode == M_EDIT)
        edit_help(&error);
    else if (g.mode == M_PARAM)
        param_line(&error);
    return error;
}

/* The help line: the menu item's, else the mode's (CSoftString 0x24A-0x257), the chip
 * under the cursor's in Edit Chips. */
const char *soft_help(void)
{
    if (g.message)
        return g.message;
    bool error;
    switch (g.mode) {
    case M_MENU:
        if (g.menu.count && g.menu.item[g.menu.cursor].id == ITEM_LIBRARY)
            return LIBRARY_HELP;
        return g.menu.count ? sstr(g.menu.item[g.menu.cursor].help) : NULL;
    case M_LIBRARY: return chiplib_screen_help();
    case M_ASK: return ask_over_menu() && g.menu.count ? sstr(g.menu.item[g.menu.cursor].help) : NULL;
    case M_EXAMPLES: { /* the answer's comment (FUN_08a83778 keeps it with the row) */
        const SoftExample *e = example_row(g.examples.cursor);
        return e ? e->comment : NULL;
    }
    case M_EDIT: return edit_help(&error);
    case M_SELECT: return g.list_count ? chip_help(g.list[g.list_cursor]) : sstr(0x24E);
    case M_CONNECT: return sstr(g.branch_step ? 0x252 : 0x251);
    case M_PARAM: return param_line(&error);
    case M_PICK: return sstr(0x24D);
    case M_DEFORM: return deform_help();
    case M_RANGE: return sstr(0x24C);
    case M_RANGE_MENU:
        return sstr((g.range_from_pick ? 0x240 : 0x23C) + g.range_cursor);
    case M_PASTE: return sstr(0x24B);
    case M_START: return sstr(0x235);
    case M_COPY_MENU: case M_LOAD_KIND: return sstr(0x244 + g.copy_menu.cursor);
    case M_CARDS: return sstr(0x246);
    case M_COUNTERS: case M_OSK: return sstr(0x236);
    case M_MACRO_SAVE: case M_MACRO_NAME: return sstr(0x243);
    case M_MACROS: return sstr(g.macro_help);
    default: return NULL;
    }
}
