/* See oke_notes.h. Hand-written from CCommentWnd (FUN_088a6a10 .. FUN_088af394) and
 * CKeyOskWnd (FUN_0891bb64 .. FUN_0891d2f4).
 *
 * A card keeps ten notes (COkeDataBase + 0x1A40, accessors FUN_089ee7c4 ..
 * FUN_089ee97c): each has a tag, up to 10 button symbols stored as the bytes 1..14
 * in an 11-byte field at + 11 * k, and a text of up to 100 characters at
 * + 0x6E + 0x65 * k. The battle menu lists them by their tags.
 *
 * The list (CCommentWnd state 0, FUN_088abb58): the cursor walks the ten rows and
 * the two columns (FUN_088a971c); circle on the tag opens CKeyOskWnd, on the text
 * the system keyboard ("Enter Comments", 100 characters, FUN_08b2552c); triangle
 * marks a cell and starts selecting (state 3); square opens the menu of Paste
 * Template File / Copy from Card / Delete All (state 4); cross closes.
 * Selecting (FUN_088a868c): triangle marks and unmarks, cross unmarks all, circle
 * opens Move / Copy / Delete / Save Template File (controlSelected FUN_088abe74).
 * Move and Copy (FUN_088a8838): the marked cells, packed from the first marked row
 * (FUN_088a7178), follow the cursor over a backup of the notes (FUN_088a7430 /
 * FUN_088a7470, pasted by FUN_088a7314); circle drops them, cross puts them back
 * where they started. Move clears the originals first (FUN_088a6e3c).
 *
 * Square's menu (+0x4A0, FUN_088ac188): Paste Template File opens the template list
 * (CCommentSelectWnd +0x5F0 at (0x8C, 0x1B)); a saved template is laid over the notes
 * from the cursor's row and follows the cursor (FUN_088a8f80 / FUN_088ac360) until
 * circle keeps it or cross takes it back to the list. Copy from Card opens +0x830 at
 * (0x8C, 0x2D): From other OKE Card shows the card grid (+0xCD0, FUN_088ac96c), From
 * Save Data loads another save's cards in place of this one's for the grid
 * (CCarryInSaveData, FUN_088ab508 / FUN_088acc1c); a card's notes then replace these
 * after the copy-notes question (FUN_088a9154 / FUN_088a93a8). Save Template File (the marking
 * menu's fourth item, FUN_088abe74) opens the template list at (0x8C, 0x54) and the
 * keyboard for the template's name (FUN_088a8b5c / FUN_088a8cdc). The templates are
 * in the shared block (savedata_note_template).
 *
 * Every change goes into the card in the save data at once. */
#include "oke_notes.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "key_prompt.h"
#include "oke_card.h"
#include "mouse.h"
#include "osk.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "save_files.h"
#include "savedata.h"
#include "sound.h"
#include "ui.h"

#define NOTES 10
#define TAG_SIZE 0xB    /* FUN_089ee7f0 takes fewer than 0xB bytes */
#define TAG_MAX 10      /* CKeyOskWnd FUN_0891bffc */
#define TEXT_OFF 0x6E
#define TEXT_SIZE 0x65  /* FUN_089ee8f8 takes fewer than 0x65 bytes */
#define TEXT_MAX 100

#define PART_BF_MENB2 0x08
#define PART_BF_MENL2 0x09

/* The window (FUN_088a6a10): from y 0x1B to 0xCB, the width of the screen less the
 * scroll bar's. The rows' constants (+0xD8 .. +0xE4, set with the pictures). */
#define WIN_Y 0x1B
#define WIN_BOTTOM 0xCB
#define WIN_W 0x1D0
#define ROW_TOP 9    /* +0xD8: the first row's top margin */
#define ROW_LAST 12  /* +0xE0 + +0xE4: below the last row */

/* EBOOT tables read at run time (file offsets). */
#define T_KEYS 0x0047B850u      /* CKeyOskWnd's 30 keys, 8 words: type, x, y, flags, up, down, left, right */
#define T_KEY_LOOK 0x0047B5F8u  /* per key type, 6 words: picture, picture selected, label u, v, w, h */
#define T_ICON 0x003F2698u      /* CKeyPicture's symbols, 4 bytes: u, v, w, h (0x08bf6698) */
#define S_ENTER_COMMENTS 0x003DCBD8u /* "Enter Comments" (0x08be0bd8) */
#define S_TEMPLATE_NAME 0x003DC7ECu  /* "Input Template File Name" (0x08be07ec) */
#define S_STORY_DATA 0x00437D58u     /* "Story Data" */
#define S_BATTLE_DATA 0x00437D64u    /* "Battle Data" */
#define KEY_COUNT 30
#define KEY_START 0xC /* FUN_0891bca4 */

typedef enum {
    ST_LIST,     /* state 0 */
    ST_TAG,      /* state 1: CKeyOskWnd */
    ST_TEXT,     /* state 2: the system keyboard */
    ST_SELECT,   /* state 3, +0x9C -1: marking */
    ST_MENU_SEL, /* state 3, +0x9C 0: Move / Copy / Delete / Save Template File */
    ST_MOVING,   /* state 3, +0x9C 1 / 2 */
    ST_MENU_ALL, /* state 4: Paste Template File / Copy from Card / Delete All */
    ST_ASK,      /* Delete all notes? */
    ST_TEMPLATE, /* state 4, +0xA0 0: the template list to paste from */
    ST_PLACING,  /* state 4, +0xA0 1: the template follows the cursor */
    ST_COPY_MENU,/* state 4, +0xA0 2, +0xA4 -1: From other OKE Card / From Save Data */
    ST_PICK,     /* +0xA4 0 (another card) or 4 (a save's card): the card grid */
    ST_PICK_ASK, /* +0xA4 1 / 5 the copy-notes question, 2 / 6 a notice */
    ST_LOAD_KIND,/* +0xA4 3, the port's stand-in for the system's load list: Story or Battle */
    ST_LOAD_LIST,/* ... its files */
    ST_LOAD_READ,/* ... the file read */
    ST_SAVE_PICK,/* state 3, +0x9C 4: the template to save to */
    ST_SAVE_NAME,/* +0x9C 5: the template's name */
} State;

/* CCommentSelectWnd (Create FUN_088a5770, input FUN_088a5b60, draw FUN_088a5d60): a
 * list window 0x8A wide and rows of 0xE + 0xF high on parts/bf/ce_wnd0 (corners 0xC);
 * the rows' text (0, 6, 12 x 12, spacing 0, 4) at (+0xB, +7 + 0xE row), each in its
 * own colour (the game's colour 8, or 9 for an empty template, FUN_088a6edc); the
 * cursor a 0x7F x 0xE bar at (+8, +6 + 0xE row) with its row's text in colour 0. */
#define SEL_W 0x8A
#define SEL_ROW 0xE
#define SEL_MAX NOTE_TEMPLATES
typedef struct {
    int x, y, count, cursor;
    const char *text[SEL_MAX];
    int color[SEL_MAX];
} SelWnd;

typedef struct {
    uint8_t tag[NOTES][TAG_SIZE];
    uint8_t text[NOTES][TEXT_SIZE];
    bool has_tag[NOTES], has_text[NOTES];
} Clip;

static struct {
    int card;
    bool read_only, closed;
    State state;
    int row, col;            /* +0x90, +0x8C */
    bool mark[2][NOTES];     /* +0xE8 (tags), +0x110 (texts) */
    int scroll;              /* how far the rows are pushed up */
    UiMenu menu;
    UiAsk ask;
    SelWnd sel;              /* +0x5F0 the templates, +0x830 Copy from Card's two rows */
    UiPopup load_popup;      /* the port's Story / Battle Data choice */
    SaveFiles files;
    bool from_save;          /* the grid holds a save's cards (+0xA4 4..6) */
    bool pick_copy;          /* ST_PICK_ASK: the copy-notes question (else a notice) */
    OkeCardGrid grid;        /* +0xCD0 */
    OkeDataBase *own_cards;  /* +0x3DA0: this save's cards while a save's are shown */
    int save_slot;           /* the template being saved to */
    const char *message;
    /* Move / Copy */
    bool moving_is_move;
    int move_start;          /* +0x3D9C */
    Clip clip;               /* +0x38E8 */
    uint8_t backup[0x460];   /* +0x3488 */
    /* CKeyOskWnd */
    uint8_t key_text[TAG_SIZE + 1];
    int key_pos, key_cursor;
    Picture *key_pic[9], *key_icons, *list_icons, *row_left, *row_right;
    /* the cursors' +0x114 breathing (FUN_0888f3d8 family): the notes cursor (+0x2B4,
     * switched by FUN_088b4284 as the list takes input or not) and the lists' (+0xD4
     * of each CCommentSelectWnd, started by its Create FUN_088a5770) */
    UiBreath cursor_breath, sel_breath;
    bool cursor_live;
} g;

static const char *dstr(int id)
{
    return design_string(id, 1);
}

static const char *nz(const char *s)
{
    return s ? s : "";
}

static const char *yes_no(int id) /* CBattleTestString 0x1F / 0x20 */
{
    uint32_t p = gamedata_word(0x00466D50u + 4u * (uint32_t)id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static uint8_t *notes_rw(void)
{
    return savedata_card_edit(g.card)->comments;
}

static const uint8_t *notes_ro(void)
{
    return savedata_card(g.card)->comments;
}

static const uint8_t *tag_of(int k)
{
    return notes_ro() + TAG_SIZE * k;
}

static const char *text_of(int k)
{
    return (const char *)notes_ro() + TEXT_OFF + TEXT_SIZE * k;
}

static int tag_len(int k) /* FUN_089ee86c */
{
    return (int)strnlen((const char *)tag_of(k), TAG_SIZE - 1);
}

static void set_tag(int k, const uint8_t *t) /* FUN_089ee7f0 */
{
    size_t n = strnlen((const char *)t, TAG_SIZE);
    if (n < TAG_SIZE)
        memcpy(notes_rw() + TAG_SIZE * k, t, n + 1);
}

static void set_text(int k, const char *t) /* FUN_089ee8f8 */
{
    size_t n = strnlen(t, TEXT_SIZE);
    if (n < TEXT_SIZE)
        memcpy(notes_rw() + TEXT_OFF + TEXT_SIZE * k, t, n + 1);
}

static Picture *load(Picture **slot, const char *name)
{
    if (!*slot)
        *slot = picture_load(name);
    return *slot;
}

void notes_open(int card, bool read_only)
{
    Picture *keep[13];
    memcpy(keep, g.key_pic, sizeof g.key_pic);
    keep[9] = g.key_icons, keep[10] = g.list_icons, keep[11] = g.row_left, keep[12] = g.row_right;
    memset(&g, 0, sizeof g);
    memcpy(g.key_pic, keep, sizeof g.key_pic);
    g.key_icons = keep[9], g.list_icons = keep[10], g.row_left = keep[11], g.row_right = keep[12];
    g.card = card;
    g.read_only = read_only;
    g.state = ST_LIST;
    ui_breath_set(&g.cursor_breath, true); /* FUN_088aaa34: FUN_088b3cc0 starts it */
    g.cursor_live = true;
    static const char *const k_keys[9] = {
        "parts/hard/cm_bf01.gim",  "parts/hard/cm_bf01l.gim", "parts/hard/cm_bf02.gim",
        "parts/hard/cm_bf02l.gim", "parts/hard/cm_bf03.gim",  "parts/hard/cm_bf03l.gim",
        "parts/hard/cm_btn_b.gim", "parts/hard/cm_btn_l.gim", "parts/hard/cm_wnd_p.gim",
    };
    for (int i = 0; i < 9; i++)
        load(&g.key_pic[i], k_keys[i]);
    load(&g.key_icons, "parts/hard/cm_btn_p.gim");
    load(&g.list_icons, "parts/bf/cm_btn_p.gim");
    load(&g.row_left, "parts/hard/cm_wln0.gim");
    load(&g.row_right, "parts/hard/cm_wrn0.gim");
    SDL_Log("[notes] card %d%s", card + 1, read_only ? " (installed: view only)" : "");
}

/* ---- geometry (FUN_088aa304) ---- */

static int tag_width(int k)
{
    int n = tag_len(k);
    return 10 + (n < 1 ? 1 : n) * 0x18;
}

/* Half-width characters on a line: two for every 0xE pixels of the text cell. */
static int line_chars(int k)
{
    return ((WIN_W - tag_width(k) - 10) / 0xE) * 2;
}

static int text_lines(int k)
{
    int len = (int)strnlen(text_of(k), TEXT_SIZE - 1), per = line_chars(k);
    int n = per > 0 ? (len + per - 1) / per : 1;
    return n < 1 ? 1 : n;
}

static int row_height(int k)
{
    int h = text_lines(k) * 0xE + 10;
    return (h + 3) & ~3;
}

/* The top of row k, before scrolling. */
static int row_top(int k)
{
    int y = WIN_Y + ROW_TOP;
    for (int i = 0; i < k; i++)
        y += row_height(i);
    return y;
}

/* FUN_088ab724 keeps the cursor's row inside 0x1B .. 0xCB. */
static void follow_cursor(void)
{
    int top = row_top(g.row) - g.scroll, bottom = top + row_height(g.row) + (g.row == NOTES - 1 ? ROW_LAST : 0);
    if (g.row == 0)
        top -= ROW_TOP;
    if (top < WIN_Y)
        g.scroll -= WIN_Y - top;
    else if (bottom > WIN_BOTTOM)
        g.scroll += bottom - WIN_BOTTOM;
}

/* ---- the clipboard and the backup ---- */

static bool any_mark(void) /* FUN_088a6d74 */
{
    for (int c = 0; c < 2; c++)
        for (int k = 0; k < NOTES; k++)
            if (g.mark[c][k])
                return true;
    return false;
}

static int first_marked(void) /* FUN_088a6e00 */
{
    for (int k = 0; k < NOTES; k++)
        if (g.mark[0][k] || g.mark[1][k])
            return k;
    return -1;
}

static void unmark_all(void) /* FUN_088a6650 */
{
    memset(g.mark, 0, sizeof g.mark);
}

/* FUN_088a7178: the marked cells, from the first marked row on, keeping the gaps. */
static void gather(void)
{
    memset(&g.clip, 0, sizeof g.clip);
    int start = first_marked();
    if (start < 0)
        return;
    for (int k = start; k < NOTES; k++) {
        int to = k - start;
        if (g.mark[0][k]) {
            memcpy(g.clip.tag[to], tag_of(k), TAG_SIZE);
            g.clip.has_tag[to] = true;
        }
        if (g.mark[1][k]) {
            memcpy(g.clip.text[to], text_of(k), TEXT_SIZE);
            g.clip.has_text[to] = true;
        }
    }
}

static void delete_marked(void) /* FUN_088a6e3c with FUN_089ee754 / FUN_089ee788 */
{
    uint8_t *n = notes_rw();
    for (int k = 0; k < NOTES; k++) {
        if (g.mark[0][k])
            memset(n + TAG_SIZE * k, 0, TAG_SIZE);
        if (g.mark[1][k])
            memset(n + TEXT_OFF + TEXT_SIZE * k, 0, TEXT_SIZE);
    }
}

static void backup(void)
{
    memcpy(g.backup, notes_ro(), sizeof g.backup);
}

static void restore(void)
{
    memcpy(notes_rw(), g.backup, sizeof g.backup);
}

static void paste(int row) /* FUN_088a7314 */
{
    for (int k = row; k < NOTES; k++) {
        int from = k - row;
        if (g.clip.has_tag[from])
            set_tag(k, g.clip.tag[from]);
        if (g.clip.has_text[from])
            set_text(k, (const char *)g.clip.text[from]);
    }
}

/* ---- the templates (CCommentSceneDataBase) ---- */

/* FUN_088a4f7c's layout: a notes block, then "taken" words for the tags and texts. */
static void template_to_clip(int i)
{
    const uint8_t *t = savedata_note_template(i);
    memset(&g.clip, 0, sizeof g.clip);
    for (int k = 0; k < NOTES; k++) {
        uint32_t tag, text;
        memcpy(&tag, t + 0x460 + 4 * k, 4);
        memcpy(&text, t + 0x488 + 4 * k, 4);
        memcpy(g.clip.tag[k], t + TAG_SIZE * k, TAG_SIZE);
        memcpy(g.clip.text[k], t + TEXT_OFF + TEXT_SIZE * k, TEXT_SIZE);
        g.clip.tag[k][TAG_SIZE - 1] = 0;
        g.clip.text[k][TEXT_SIZE - 1] = 0;
        g.clip.has_tag[k] = tag != 0;
        g.clip.has_text[k] = text != 0;
    }
}

static void clip_to_template(int i)
{
    uint8_t *t = savedata_note_template(i);
    memset(t, 0, NOTE_TEMPLATE_SIZE);
    for (int k = 0; k < NOTES; k++) {
        uint32_t tag = g.clip.has_tag[k], text = g.clip.has_text[k];
        if (tag)
            memcpy(t + TAG_SIZE * k, g.clip.tag[k], TAG_SIZE);
        if (text)
            memcpy(t + TEXT_OFF + TEXT_SIZE * k, g.clip.text[k], TEXT_SIZE);
        memcpy(t + 0x460 + 4 * k, &tag, 4);
        memcpy(t + 0x488 + 4 * k, &text, 4);
    }
}

/* FUN_088a70fc: the first saved template, else the first; FUN_088a708c: the first
 * empty one, else the first. */
static int first_template(bool saved)
{
    for (int i = 0; i < NOTE_TEMPLATES; i++)
        if (savedata_note_template_saved(i) == saved)
            return i;
    return 0;
}

/* ---- the menus ---- */

static void sel_open(int x, int y, int cursor)
{
    g.sel.x = x;
    g.sel.y = y;
    g.sel.cursor = cursor;
    ui_breath_set(&g.sel_breath, true);
}

/* FUN_088a6edc: the templates' names, in colour 8 when saved and 9 when not. */
static void sel_templates(int x, int y, int cursor)
{
    g.sel.count = NOTE_TEMPLATES;
    for (int i = 0; i < NOTE_TEMPLATES; i++) {
        g.sel.text[i] = savedata_note_template_name(i);
        g.sel.color[i] = savedata_note_template_saved(i) ? 8 : 9;
    }
    sel_open(x, y, cursor);
}

/* FUN_088a5b60: up / down, a held key stops at the ends and a fresh press wraps;
 * sound 9 when the cursor moves. */
static void sel_input(void)
{
    int old = g.sel.cursor, hit;
    if ((mouse_click(&g.sel, &hit) || mouse_hover(&g.sel, &hit)) && hit < g.sel.count) {
        g.sel.cursor = hit; /* port: mouse */
    } else if (pad_repeat(PSP_CTRL_UP)) {
        if (g.sel.cursor > 0)
            g.sel.cursor--;
        else if (pad_trigger(PSP_CTRL_UP))
            g.sel.cursor = g.sel.count - 1;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (g.sel.cursor < g.sel.count - 1)
            g.sel.cursor++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            g.sel.cursor = 0;
    }
    if (g.sel.cursor != old)
        sound_se(SE_CURSOR, 1.0f);
}

static void sel_draw(void)
{
    static Picture *bg;
    if (!bg)
        bg = picture_load("parts/bf/ce_wnd0.gim");
    int h = g.sel.count * SEL_ROW + 0xF;
    if (bg)
        ui_frame(bg, g.sel.x, g.sel.y, SEL_W, h, 0xC, 1.0f);
    else
        ui_fill(g.sel.x, g.sel.y, SEL_W, h, 0xFFF0F0F0);
    ui_fill(g.sel.x + 8, g.sel.y + 6 + g.sel.cursor * SEL_ROW, 0x7F, SEL_ROW, ui_breath_bar(&g.sel_breath, 0xFF3F3F3F));
    for (int i = 0; i < g.sel.count; i++) {
        int c = i == g.sel.cursor ? 0 : g.sel.color[i];
        TextStyle st = text_style(0, 6, 12, 12, 0, 4, ui_game_color(c, 0xFF), 0);
        ui_text(nz(g.sel.text[i]), &st, g.sel.x + 0xB, g.sel.y + 7 + i * SEL_ROW, 1.0f);
        mouse_target(&g.sel, i, g.sel.x + 8, g.sel.y + 6 + i * SEL_ROW, 0x7F, SEL_ROW); /* port: mouse */
    }
}

/* Both menus are CTopMenuWnds made at (0, 0) in the window (FUN_088ab054: parts 8 / 9,
 * items 0x1D high overlapping 5), so under the title band down the screen's left as
 * PPSSPP shows them; placed as Software Setup's range menu is (oke_soft.c). */
static void open_menu(State st)
{
    TextStyle s = text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0);
    ui_menu_init(&g.menu, 0, 0x18 + 4, 24 - 5, 8, s);
    if (st == ST_MENU_SEL) /* the menu at +0x548: CDesignString 0x71 .. 0x74, help 0x12B .. */
        for (int i = 0; i < 4; i++)
            ui_menu_add(&g.menu, dstr(0x71 + i), i, 0x12B + i, PART_BF_MENB2, PART_BF_MENL2);
    else /* +0x4A0: 0x75 .. 0x77 with help 0x130 .. 0x132 (FUN_088a7f18) */
        for (int i = 0; i < 3; i++)
            ui_menu_add(&g.menu, dstr(0x75 + i), i, 0x130 + i, PART_BF_MENB2, PART_BF_MENL2);
    ui_menu_open(&g.menu);
    g.state = st;
}

/* ---- Copy from Card ---- */

/* FUN_088a74b4 / FUN_088a7658: this save's cards kept aside, the other save's put in
 * their place for the grid; FUN_088a75b0 puts them back. */
static void cards_swap_in(const GameDataBase *other)
{
    if (!g.own_cards)
        g.own_cards = SDL_malloc(sizeof g_save.db.card);
    if (!g.own_cards)
        return;
    memcpy(g.own_cards, g_save.db.card, sizeof g_save.db.card);
    memcpy(g_save.db.card, other->card, sizeof g_save.db.card);
}

static void cards_restore(void)
{
    if (!g.own_cards)
        return;
    memcpy(g_save.db.card, g.own_cards, sizeof g_save.db.card);
    SDL_free(g.own_cards);
    g.own_cards = NULL;
}

/* The grid (FUN_089ecc90(0)): from the first card; Story Mode shows only its own
 * cards (FUN_089e7020). */
static void open_pick(bool from_save)
{
    g.from_save = from_save;
    g.grid.count = savedata_cards_shown();
    oke_card_grid_set(&g.grid, 0);
    g.state = ST_PICK;
}

static void pick_notice(int id) /* CDialogWnd with one button (+0x84 1), sound 0xF */
{
    ui_ask_open(&g.ask, dstr(id), yes_no(0x1F), NULL, 0);
    sound_se(SE_ERROR, 1.0f);
    g.pick_copy = false;
    g.state = ST_PICK_ASK;
}

static void back_to_copy_menu(void)
{
    g.state = ST_COPY_MENU;
}

/* Done copying or placing: everything closed, back to the list (+0x88 0). */
static void back_to_list(void)
{
    follow_cursor();
    unmark_all();
    g.state = ST_LIST;
}

/* ---- input ---- */

/* FUN_088a971c: up / down over the rows and left / right over the columns; a held
 * key stops at the ends, a fresh press wraps. */
static bool move_cursor(void)
{
    int row = g.row, col = g.col, hit;
    /* port: a click on a cell moves the cursor there; on the cursor's own cell it is
     * circle (docs/mod-features/mouse-menus.md) */
    if (mouse_take(&g.row, &hit)) {
        if (hit / 2 == g.row && hit % 2 == g.col)
            mouse_confirm();
        g.row = hit / 2;
        g.col = hit % 2;
    } else if (pad_repeat(PSP_CTRL_UP)) {
        if (g.row > 0)
            g.row--;
        else if (pad_trigger(PSP_CTRL_UP))
            g.row = NOTES - 1;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (g.row < NOTES - 1)
            g.row++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            g.row = 0;
    } else if (pad_repeat(PSP_CTRL_LEFT)) {
        if (g.col == 1)
            g.col = 0;
        else if (pad_trigger(PSP_CTRL_LEFT))
            g.col = 1;
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        if (g.col == 0)
            g.col = 1;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            g.col = 0;
    }
    if (row == g.row && col == g.col)
        return false;
    sound_se(SE_CURSOR, 1.0f);
    follow_cursor();
    return true;
}

static void toggle_mark(void)
{
    bool *m = &g.mark[g.col][g.row];
    *m = !*m;
    sound_se(*m ? SE_DECIDE : 0xE, 1.0f);
}

/* CKeyOskWnd: FUN_0891bb64 sets the text with the caret at its end. */
static void key_open(void)
{
    memset(g.key_text, 0, sizeof g.key_text);
    memcpy(g.key_text, tag_of(g.row), (size_t)tag_len(g.row));
    g.key_pos = (int)strlen((const char *)g.key_text);
    g.key_cursor = KEY_START;
    g.state = ST_TAG;
}

static int key_word(int key, int field)
{
    return (int)gamedata_word(T_KEYS + 32u * (uint32_t)key + 4u * (uint32_t)field, 0);
}

static void key_insert(uint8_t c) /* FUN_0891bffc */
{
    int n = (int)strlen((const char *)g.key_text);
    if (n >= TAG_MAX)
        return;
    memmove(g.key_text + g.key_pos + 1, g.key_text + g.key_pos, (size_t)(n - g.key_pos + 1));
    g.key_text[g.key_pos++] = c;
}

static void key_backspace(void) /* FUN_0891c118 */
{
    if (g.key_pos <= 0)
        return;
    int n = (int)strlen((const char *)g.key_text);
    memmove(g.key_text + g.key_pos - 1, g.key_text + g.key_pos, (size_t)(n - g.key_pos + 1));
    g.key_pos--;
}

static void key_right(void) /* FUN_0891c1dc: past the end it types a blank */
{
    if (g.key_pos == (int)strlen((const char *)g.key_text))
        key_insert(0xE);
    else
        g.key_pos++;
}

static void key_left(void) /* FUN_0891c228 */
{
    if (g.key_pos > 0)
        g.key_pos--;
}

/* The byte each symbol key types (FUN_0891c7a8's switch). */
static int key_char(int type)
{
    static const int8_t k[13] = {1, 2, 4, 3, 5, 6, 0xC, 7, 8, 9, 10, 0xB, 0xD};
    return type >= 0 && type < 13 ? k[type] : -1;
}

/* The symbol drawn for a stored byte (FUN_088aa268 / FUN_0891c440). */
static int char_icon(int c)
{
    static const int8_t k[15] = {-1, 0, 1, 3, 2, 4, 5, 8, 9, 10, 11, 7, 6, 12, 14};
    return c >= 0 && c < 15 ? k[c] : -1;
}

/* 1 OK, 0 cancel, -1 still open. */
static int key_update(void)
{
    int cur = g.key_cursor, hit;
    if ((mouse_click(&g.key_cursor, &hit) || mouse_hover(&g.key_cursor, &hit)) && hit < KEY_COUNT)
        g.key_cursor = hit; /* port: mouse */
    static const struct { uint32_t pad; int field, flag; } dirs[4] = {
        {PSP_CTRL_UP, 4, 1}, {PSP_CTRL_DOWN, 5, 2}, {PSP_CTRL_LEFT, 6, 0x10}, {PSP_CTRL_RIGHT, 7, 0x20}};
    for (int d = 0; d < 4; d++)
        if (pad_repeat(dirs[d].pad)) {
            /* a flagged edge only moves on a fresh press */
            if (!(key_word(cur, 3) & dirs[d].flag) || pad_trigger(dirs[d].pad))
                g.key_cursor = key_word(cur, dirs[d].field) % KEY_COUNT;
            break;
        }
    if (g.key_cursor != cur)
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        int type = key_word(g.key_cursor, 0);
        if (key_char(type) > 0) {
            key_insert((uint8_t)key_char(type));
            sound_se(0x11, 1.0f);
        } else {
            switch (type) {
            case 0xF: g.key_pos = 0; break;
            case 0x10: g.key_pos = (int)strlen((const char *)g.key_text); break;
            case 0x11: key_left(); sound_se(SE_CURSOR, 1.0f); break;
            case 0x12: key_right(); sound_se(SE_CURSOR, 1.0f); break;
            case 0x13: key_backspace(); sound_se(0xE, 1.0f); break;
            case 0x14: key_insert(0xE); sound_se(0x11, 1.0f); break;
            case 0x15: return 1;
            case 0x16: return 0;
            default: break;
            }
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        return 0;
    } else if (pad_repeat(PSP_CTRL_TRIANGLE)) {
        key_insert(0xE);
        sound_se(0x11, 1.0f);
    } else if (pad_repeat(PSP_CTRL_SQUARE)) {
        key_backspace();
        sound_se(0xE, 1.0f);
    } else if (pad_repeat(PSP_CTRL_LTRIGGER)) {
        key_left();
        sound_se(SE_CURSOR, 1.0f);
    } else if (pad_repeat(PSP_CTRL_RTRIGGER)) {
        key_right();
        sound_se(SE_CURSOR, 1.0f);
    } else if (pad_pressed(PSP_CTRL_START)) {
        return 1;
    }
    return -1;
}

static void update_list(void)
{
    move_cursor();
    if (g.read_only) { /* FUN_088abb58 with +0x94 set: only cross */
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            g.closed = true;
        }
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (g.col == 0) {
            key_open();
        } else {
            osk_open(gamedata_string(S_ENTER_COMMENTS), text_of(g.row), TEXT_MAX);
            g.state = ST_TEXT;
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.closed = true;
    } else if (pad_pressed(PSP_CTRL_TRIANGLE)) {
        toggle_mark();
        g.state = ST_SELECT;
    } else if (pad_pressed(PSP_CTRL_SQUARE)) {
        sound_se(SE_DECIDE, 1.0f);
        unmark_all();
        open_menu(ST_MENU_ALL);
    }
}

static void update_select(void)
{
    move_cursor();
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        open_menu(ST_MENU_SEL);
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        unmark_all();
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_LIST;
    } else if (pad_pressed(PSP_CTRL_TRIANGLE)) {
        toggle_mark();
        if (!any_mark())
            g.state = ST_LIST;
    }
}

static void update_menu_sel(void)
{
    ui_menu_input(&g.menu);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_SELECT;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    switch (ui_menu_id(&g.menu)) {
    case 0: /* Move */
        g.move_start = first_marked();
        gather();
        delete_marked();
        backup();
        g.row = g.move_start;
        restore();
        paste(g.row);
        g.moving_is_move = true;
        break;
    case 1: /* Copy */
        backup();
        gather();
        g.move_start = g.row = first_marked();
        restore();
        paste(g.row);
        g.moving_is_move = false;
        break;
    case 2: /* Delete */
        delete_marked();
        unmark_all();
        SDL_Log("[notes] card %d: deleted the selected notes", g.card + 1);
        sound_se(SE_DECIDE, 1.0f);
        g.state = ST_LIST;
        return;
    default: /* Save Template File: the list at (0x8C, 0x54) on the first empty one */
        sound_se(SE_DECIDE, 1.0f);
        sel_templates(0x8C, 0x54, first_template(false));
        g.state = ST_SAVE_PICK;
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    follow_cursor();
    g.state = ST_MOVING;
}

static void update_moving(void)
{
    if (move_cursor()) {
        restore();
        paste(g.row);
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        restore();
        paste(g.row);
        unmark_all();
        SDL_Log("[notes] card %d: %s the selected notes to note %d", g.card + 1, g.moving_is_move ? "moved" : "copied",
                g.row + 1);
        sound_se(SE_DECIDE, 1.0f);
        g.state = ST_LIST;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        restore();
        paste(g.move_start);
        g.row = g.move_start;
        follow_cursor();
        sound_se(SE_CANCEL, 1.0f);
        open_menu(ST_MENU_SEL);
    }
}

static void update_menu_all(void)
{
    ui_menu_input(&g.menu);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_LIST;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    sound_se(SE_DECIDE, 1.0f);
    switch (ui_menu_id(&g.menu)) {
    case 0: /* Paste Template File: the list at (0x8C, 0x1B) on the first saved one */
        sel_templates(0x8C, 0x1B, first_template(true));
        g.state = ST_TEMPLATE;
        break;
    case 1: /* Copy from Card: +0x830 at (0x8C, 0x2D), strings 0x121 / 0x122 */
        g.sel.count = 2;
        g.sel.text[0] = dstr(0x121), g.sel.color[0] = 8;
        g.sel.text[1] = dstr(0x122), g.sel.color[1] = 8;
        sel_open(0x8C, 0x2D, 0);
        g.state = ST_COPY_MENU;
        break;
    default: /* Delete All: CDesignString 0x123, on No */
        ui_ask_open(&g.ask, dstr(0x123), yes_no(0x1F), yes_no(0x20), 1);
        g.state = ST_ASK;
        break;
    }
}

/* +0xA0 0 (FUN_088a8f80): an empty template plays the error sound; a saved one is laid
 * over the notes from the cursor's row (kept in the backup) and follows the cursor. */
static void update_template(void)
{
    sel_input();
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_MENU_ALL;
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        if (!savedata_note_template_saved(g.sel.cursor)) {
            sound_se(SE_ERROR, 1.0f);
            return;
        }
        backup();
        template_to_clip(g.sel.cursor);
        restore();
        paste(g.row);
        follow_cursor();
        sound_se(SE_DECIDE, 1.0f);
        g.state = ST_PLACING;
    }
}

/* +0xA0 1 (FUN_088ac360): circle keeps the template where it is; cross takes it away
 * and goes back to the list. */
static void update_placing(void)
{
    if (move_cursor()) {
        restore();
        paste(g.row);
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        restore();
        paste(g.row);
        SDL_Log("[notes] card %d: pasted \"%s\" at note %d", g.card + 1, savedata_note_template_name(g.sel.cursor),
                g.row + 1);
        sound_se(SE_DECIDE, 1.0f);
        back_to_list();
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        restore();
        follow_cursor();
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_TEMPLATE;
    }
}

/* +0xA4 -1 (FUN_088ac564's default): From other OKE Card pushes its title and shows
 * the grid; From Save Data starts the load. */
static void update_copy_menu(void)
{
    sel_input();
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_MENU_ALL;
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (g.sel.cursor == 0) {
            open_pick(false);
        } else {
            /* CCarryInSaveData is the system's load list; the port asks for the kind,
             * then lists that kind's files (as Load Game does) */
            ui_popup_init(&g.load_popup, 0x8C + SEL_W, 0x2D + SEL_ROW, 0x6E);
            ui_popup_add(&g.load_popup, gamedata_string(S_STORY_DATA), 0x134);
            ui_popup_add(&g.load_popup, gamedata_string(S_BATTLE_DATA), 0x134);
            g.load_popup.cursor = 1;
            g.state = ST_LOAD_KIND;
        }
    }
}

static void update_load(float dt)
{
    if (g.state == ST_LOAD_KIND) {
        int r = ui_popup_update(&g.load_popup);
        if (r >= 0) {
            sound_se(SE_DECIDE, 1.0f);
            save_files_open(&g.files, r == 0 ? SAVE_STORY : SAVE_BATTLE, false);
            g.state = ST_LOAD_LIST;
        } else if (r == -2) {
            sound_se(SE_CANCEL, 1.0f);
            back_to_copy_menu();
        }
        return;
    }
    if (g.state == ST_LOAD_LIST) {
        int r = save_files_update(&g.files, dt);
        if (r == SAVE_FILES_CANCEL) {
            g.state = ST_LOAD_KIND;
        } else if (r == SAVE_FILES_CHOSEN) {
            savedata_peek_start(g.files.kind, g.files.chosen);
            g.state = ST_LOAD_READ;
        }
        return;
    }
    /* FUN_088ab508: read (1) shows the save's cards with title 0x122; failed (2) goes
     * back to the two choices */
    if (savedata_io_update())
        return;
    if (savedata_result() != 0 || !savedata_peeked()) {
        SDL_Log("[notes] couldn't read %s", g.files.chosen);
        sound_se(SE_ERROR, 1.0f);
        back_to_copy_menu();
        return;
    }
    cards_swap_in(savedata_peeked());
    SDL_Log("[notes] the cards of %s", g.files.chosen);
    open_pick(true);
}

/* +0xA4 0 (FUN_088ac96c) / 4 (FUN_088acc1c): this card ("Currently editing", 0x124:
 * only from this save) or a blank one (0x125) gets a notice; another asks "Copy
 * notes?" (0x127) on No. Cross goes back to the two choices. */
static void update_pick(void)
{
    oke_card_grid_move(&g.grid);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        cards_restore();
        back_to_copy_menu();
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    int c = g.grid.cursor;
    if (!g.from_save && c == g.card) {
        pick_notice(0x124);
    } else if (!savedata_card_used(c)) {
        pick_notice(0x125);
    } else {
        ui_ask_open(&g.ask, dstr(0x127), yes_no(0x1F), yes_no(0x20), 1);
        sound_se(SE_START, 1.0f); /* FUN_08ae329c(10) */
        g.pick_copy = true;
        g.state = ST_PICK_ASK;
    }
}

/* +0xA4 1 / 5 (FUN_088a9154 / FUN_088a93a8): yes copies the card's notes (0x460
 * bytes) over this card's, puts this save's cards back and closes everything; no and
 * the notices go back to the grid. */
static void update_pick_ask(float dt)
{
    int r = ui_ask_update(&g.ask, dt);
    if (r < 0)
        return;
    if (r == 1 && g.pick_copy) {
        uint8_t notes[sizeof g.backup];
        memcpy(notes, savedata_card(g.grid.cursor)->comments, sizeof notes);
        cards_restore();
        memcpy(notes_rw(), notes, sizeof notes);
        SDL_Log("[notes] card %d: notes copied from %scard %d", g.card + 1, g.from_save ? "the save's " : "",
                g.grid.cursor + 1);
        back_to_list();
        return;
    }
    g.state = ST_PICK;
}

/* +0x9C 4 (FUN_088a8b5c): circle opens the keyboard on the template's name (0x14
 * characters); cross goes back to the marking menu. */
static void update_save_pick(void)
{
    sel_input();
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_MENU_SEL;
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        g.save_slot = g.sel.cursor;
        osk_open(gamedata_string(S_TEMPLATE_NAME), savedata_note_template_name(g.save_slot), NOTE_TEMPLATE_NAME - 1);
        g.state = ST_SAVE_NAME;
    }
}

/* +0x9C 5 (FUN_088a8cdc): OK names the template, marks it saved and stores the marked
 * cells (packed from the first marked row, FUN_088a7178), then back to the list with
 * nothing marked; cancel goes back to the template list. */
static void update_save_name(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    if (r != OSK_OK) {
        g.state = ST_SAVE_PICK;
        return;
    }
    char name[NOTE_TEMPLATE_NAME];
    snprintf(name, sizeof name, "%s", osk_text());
    savedata_set_note_template_name(g.save_slot, name);
    savedata_set_note_template_saved(g.save_slot, true);
    gather();
    clip_to_template(g.save_slot);
    SDL_Log("[notes] card %d: saved the selected notes as template %d \"%s\"", g.card + 1, g.save_slot + 1, name);
    back_to_list();
}

/* The notes cursor breathes while the list takes input, steady under the menus and
 * the keyboard (FUN_088a84e0 / FUN_088abb58 -> FUN_088b4284). */
static bool cursor_live(void)
{
    return g.state == ST_LIST || g.state == ST_SELECT || g.state == ST_MOVING || g.state == ST_PLACING;
}

static void cursor_live_check(void)
{
    if (cursor_live() != g.cursor_live) {
        g.cursor_live = cursor_live();
        ui_breath_set(&g.cursor_breath, g.cursor_live);
    }
}

int notes_update(float dt)
{
    ui_breath_step(&g.cursor_breath, dt);
    ui_breath_step(&g.sel_breath, dt);
    ui_menu_update(&g.menu, dt);
    g.menu.active = g.state == ST_MENU_SEL || g.state == ST_MENU_ALL; /* a window over it takes the keys */
    g.message = g.state == ST_MENU_SEL || g.state == ST_MENU_ALL ? g.message : NULL;
    switch (g.state) {
    case ST_LIST: update_list(); break;
    case ST_SELECT: update_select(); break;
    case ST_MENU_SEL: update_menu_sel(); break;
    case ST_MOVING: update_moving(); break;
    case ST_MENU_ALL: update_menu_all(); break;
    case ST_TEMPLATE: update_template(); break;
    case ST_PLACING: update_placing(); break;
    case ST_COPY_MENU: update_copy_menu(); break;
    case ST_PICK: update_pick(); break;
    case ST_PICK_ASK: update_pick_ask(dt); break;
    case ST_LOAD_KIND:
    case ST_LOAD_LIST:
    case ST_LOAD_READ: update_load(dt); break;
    case ST_SAVE_PICK: update_save_pick(); break;
    case ST_SAVE_NAME: update_save_name(); break;
    case ST_ASK: {
        int r = ui_ask_update(&g.ask, dt);
        if (r == 1) {
            memset(notes_rw(), 0, sizeof g.backup); /* FUN_089ee718 */
            SDL_Log("[notes] card %d: deleted all notes", g.card + 1);
        }
        if (r >= 0)
            g.state = ST_LIST;
        break;
    }
    case ST_TAG: {
        int r = key_update();
        if (r < 0)
            break;
        if (r == 1) { /* FUN_088a7968: the tag goes in, sound 0x12 */
            set_tag(g.row, g.key_text);
            SDL_Log("[notes] card %d: note %d tag of %d buttons", g.card + 1, g.row + 1, (int)strlen((char *)g.key_text));
            sound_se(0x12, 1.0f);
        } else {
            sound_se(SE_CANCEL, 1.0f);
        }
        follow_cursor();
        g.state = ST_LIST;
        break;
    }
    case ST_TEXT: {
        int r = osk_update();
        if (r == OSK_RUNNING)
            break;
        if (r == OSK_OK) { /* FUN_088a84e0: up to 0x65 bytes back into the note */
            char t[TEXT_SIZE];
            snprintf(t, sizeof t, "%s", osk_text());
            set_text(g.row, t);
            SDL_Log("[notes] card %d: note %d \"%s\"", g.card + 1, g.row + 1, t);
        }
        follow_cursor();
        g.state = ST_LIST;
        break;
    }
    }
    cursor_live_check();
    return g.closed ? 0 : 1;
}

/* ---- drawing ---- */

static const TextStyle *text_dark(void)
{
    static TextStyle s;
    static bool init;
    if (!init) {
        s = text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0);
        init = true;
    }
    return &s;
}

/* CKeyPicture::Draw (FUN_0891d2f4): symbol `icon` from the 4-byte rectangles. */
static void draw_icon(Picture *sheet, int icon, int x, int y, float alpha)
{
    if (!sheet || icon < 0 || icon > 14)
        return;
    uint32_t r = gamedata_word(T_ICON + 4u * (uint32_t)icon, 0);
    int u = r & 0xFF, v = r >> 8 & 0xFF, w = r >> 16 & 0xFF, h = r >> 24 & 0xFF;
    /* the port's keyboard prompts (key_prompt.h): the button's key in its place */
    if (icon < KEY_TYPES - 1 && key_prompt_pc() && key_prompt_draw_fit(icon, x, y, w ? w : 21, h ? h : 21, alpha))
        return;
    if (w && h)
        picture_draw_rect(sheet, x, y, 0, u, v, w, h, BLEND_ALPHA, (uint32_t)(alpha * 255) << 24 | 0xFFFFFF, 0, 0);
}

/* One slice of a row picture: (x, y) w x h on screen from (u, v) uw x vh. */
static void slice(Picture *p, int x, int y, int w, int h, int u, int v, int uw, int vh)
{
    if (p && w > 0 && h > 0)
        picture_draw_ex(p, x, y, 0, w, h, u, v, uw, vh, BLEND_ALPHA, ui_game_color(0, 0xFF), 0, 0, 0, 0);
}

/* FUN_088ace40: row k's part of the window's one panel. The tag column is cm_wln0, the
 * text column cm_wrn0, each cut into a 10-pixel left edge, a stretched middle and a
 * 10-pixel right edge. Row 0 adds the pictures' top ROW_TOP rows above it, the last
 * row their bottom ROW_LAST rows below it; every row stretches the 0xC rows from
 * ROW_TOP down to its height, so the rows join with no line between them. */
static void draw_row_panel(int k, int y)
{
    Picture *l = g.row_left, *r = g.row_right;
    if (!l || !r) {
        ui_fill(0, y, WIN_W, row_height(k), 0xFFF0F0F0);
        return;
    }
    int tw = tag_width(k), h = row_height(k);
    int lw = picture_width(l), rw = picture_width(r), lh = picture_height(l);
    if (k == 0) {
        int ty = y - ROW_TOP;
        slice(l, 0, ty, 10, ROW_TOP, 0, 0, 10, ROW_TOP);
        slice(l, 10, ty, tw - 10, ROW_TOP, 10, 0, lw - 10, ROW_TOP);
        slice(r, tw, ty, WIN_W - tw - 10, ROW_TOP, 1, 0, rw - 10, ROW_TOP);
        slice(r, WIN_W - 10, ty, 10, ROW_TOP, rw - 10, 0, 10, ROW_TOP);
    }
    slice(l, 0, y, 10, h, 0, ROW_TOP, 10, 0xC);
    slice(l, 10, y, tw - 10, h, 10, ROW_TOP, lw - 10, 0xC);
    slice(r, tw, y, WIN_W - tw - 10, h, 1, ROW_TOP, rw - 10, 0xC);
    slice(r, WIN_W - 10, y, 10, h, rw - 10, ROW_TOP, 10, 0xC);
    if (k == NOTES - 1) {
        int by = y + h, v = lh - ROW_LAST;
        slice(l, 0, by, 10, ROW_LAST, 0, v, 10, ROW_LAST);
        slice(l, 10, by, tw - 10, ROW_LAST, 10, v, lw - 10, ROW_LAST);
        slice(r, tw, by, WIN_W - tw - 10, ROW_LAST, 1, v, rw - 10, ROW_LAST);
        slice(r, WIN_W - 10, by, 10, ROW_LAST, rw - 10, v, 10, ROW_LAST);
    }
}

static void draw_row(int k, int y)
{
    int tw = tag_width(k), h = row_height(k);
    draw_row_panel(k, y);
    /* FUN_088aef1c: a marked cell is tinted, steadily, in colour 10 at 127; the cells
     * waiting to be dropped in colour 5 at 64 */
    uint32_t marked = ui_game_color(10, 127), moving = ui_game_color(5, 64);
    if (g.mark[0][k] && g.state != ST_MOVING)
        ui_fill(3, y, tw - 6, h, marked);
    if (g.mark[1][k] && g.state != ST_MOVING)
        ui_fill(tw, y, WIN_W - tw - 5, h, marked);
    if (g.state == ST_MOVING && k >= g.row) {
        if (g.clip.has_tag[k - g.row])
            ui_fill(3, y, tw - 6, h, moving);
        if (g.clip.has_text[k - g.row])
            ui_fill(tw, y, WIN_W - tw - 5, h, moving);
    }
    /* FUN_088af394: the tag's symbols 0x18 apart from (6, 1), the text from (tw + 5, 5) */
    const uint8_t *t = tag_of(k);
    for (int i = 0; i < tag_len(k); i++)
        draw_icon(g.list_icons, char_icon(t[i]), 6 + i * 0x18, y + 1, 1.0f);
    const char *s = text_of(k);
    int len = (int)strnlen(s, TEXT_SIZE - 1), per = line_chars(k), ly = y + 5;
    for (int at = 0; at < len && per > 0; ly += 0xE) {
        char line[TEXT_SIZE];
        int n = 0;
        while (at + n < len && n < per) {
            unsigned char c = (unsigned char)s[at + n];
            int step = ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) ? 2 : 1; /* Shift-JIS */
            if (n + step > per)
                break;
            n += step;
        }
        if (n == 0)
            break;
        memcpy(line, s + at, (size_t)n);
        line[n] = 0;
        ui_text(line, text_dark(), tw + 5, ly, 1.0f);
        at += n;
    }
}

static void draw_keyboard(void)
{
    ui_fill(0, 0, 480, 272, 0x80000000); /* +0x178, alpha 0x80 */
    const UiBreath *b = ui_cursor_breath(&g.key_cursor, true); /* +0x84 */
    uint32_t glow = ui_breath_bar(b, 0xFFFFFFFF), glow_wide = ui_breath_bar(b, ui_game_color(2, 0x7F));
    for (int i = 0; i < KEY_COUNT; i++) { /* FUN_0891ce30 */
        int type = key_word(i, 0), x = key_word(i, 1), y = key_word(i, 2);
        uint32_t look = T_KEY_LOOK + 24u * (uint32_t)type;
        bool sel = i == g.key_cursor;
        int pic = (int)gamedata_word(look, 0), pic_sel = (int)gamedata_word(look + 4, 0);
        int u = (int)gamedata_word(look + 8, 0), v = (int)gamedata_word(look + 12, 0);
        int w = (int)gamedata_word(look + 16, 0), h = (int)gamedata_word(look + 20, 0);
        if (pic >= 0 && pic < 6 && g.key_pic[pic]) {
            picture_draw(g.key_pic[pic], x, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
            mouse_target(&g.key_cursor, i, x, y, picture_width(g.key_pic[pic]), /* port: mouse */
                         picture_height(g.key_pic[pic]));
        }
        if (sel && pic_sel >= 0 && pic_sel < 6 && g.key_pic[pic_sel])
            picture_draw(g.key_pic[pic_sel], x, y, 0, BLEND_ALPHA, type == 0xD || type == 0x17 ? glow_wide : glow, 0, 0);
        Picture *label = g.key_pic[sel ? 7 : 6];
        /* the port's keyboard prompts (key_prompt.h): a button's key written on its key */
        int icon = char_icon(key_char(type));
        char name[48];
        if (key_prompt_pc() && icon >= 0 && icon < KEY_TYPES - 1 && w > 0 && h > 0 &&
            key_prompt_label(icon, name, sizeof name)) {
            TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0);
            int nw = ui_text_width(name, &st);
            if (nw <= w - 2) { /* else the game's picture stays */
                ui_text(name, &st, x + (w - nw) / 2, y + (h - 12) / 2, 1.0f);
                continue;
            }
        }
        if (label && w > 0 && h > 0)
            picture_draw_rect(label, x, y, 0, u, v, w, h, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    if (g.key_pic[8])
        picture_draw(g.key_pic[8], 0xF6, 0x28, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    int n = (int)strlen((const char *)g.key_text);
    for (int i = 0; i < n; i++)
        draw_icon(g.key_icons, char_icon(g.key_text[i]), 0xFB + i * 0x15, 0x2D, 1.0f);
    ui_fill(0xFB + g.key_pos * 0x15, 0x2D, 2, 0x15, 0xFF00007F);
}

/* The key guide (+0x420, FUN_08919ec8 at (1, 0xCE) on parts/bf/cm_btn_p): CDesignString
 * 0x136 on the list (FUN_088a7900, kept under the button keyboard), 0x138 / 0x137
 * while marking on an unmarked / marked cell (FUN_088a7bac), 0x139 moving or placing
 * a template, 0x13A copying (FUN_088a7d44 / FUN_088a7dac / FUN_088a8014). The menus
 * hide it (FUN_0891a324 in FUN_088a7c60 / FUN_088a7f18), as PPSSPP shows. */
static int guide_id(void)
{
    switch (g.state) {
    case ST_LIST:
    case ST_TAG: return 0x136;
    case ST_SELECT: return g.mark[g.col][g.row] ? 0x137 : 0x138;
    case ST_MOVING: return g.moving_is_move ? 0x139 : 0x13A;
    case ST_PLACING: return 0x139;
    default: return -1;
    }
}

/* FUN_088aa55c: the band under the guide, the game's colour 1 at 55% of its alpha from
 * x 0 to 190, fading out by 235, 21 high. */
static void draw_guide(void)
{
    int id = guide_id();
    const char *s = id >= 0 ? dstr(id) : NULL;
    if (!s || !*s)
        return;
    uint32_t c = ui_game_color(1, 0xFF), rgb = c & 0xFFFFFF;
    uint32_t a = (uint32_t)((float)(c >> 24) * 0.55f);
    ui_fill(0, 0xCE, 190, 21, a << 24 | rgb);
    for (int x = 190; x < 235; x++) /* the fade, a column at a time */
        ui_fill(x, 0xCE, 1, 21, (uint32_t)(a * (uint32_t)(235 - x) / 45u) << 24 | rgb);
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(s, g.list_icons, &st, 1, 0xCE, 1.0f);
}

/* The menus' states, and the windows each shows (FUN_088a9e94 and the draws it picks). */
static bool menu_all_shown(void)
{
    return g.state == ST_MENU_ALL || g.state == ST_ASK || g.state == ST_TEMPLATE || g.state == ST_COPY_MENU ||
           g.state == ST_LOAD_KIND;
}

static bool picking(void)
{
    return g.state == ST_PICK || g.state == ST_PICK_ASK;
}

/* CCommentWnd's own drawing (FUN_088a9aac): the rows, the cursor, the scroll bar and
 * the key guide. The help window is drawn by oke_menu.c after this. */
static void draw_list(void)
{
    /* the window moves up as it scrolls; what's above its top is under the title band */
    sceGuScissor(0, WIN_Y, 480, 272 - WIN_Y);
    sceGuEnable(GU_SCISSOR_TEST);
    for (int k = 0; k < NOTES; k++) {
        int y = row_top(k) - g.scroll;
        if (y > 272 || y + row_height(k) + ROW_LAST < WIN_Y)
            continue;
        draw_row(k, y);
        /* port: the mouse's cells, cut to the window */
        int tw = tag_width(k), top = SDL_max(y - 2, WIN_Y), bottom = SDL_min(y + row_height(k) + 2, WIN_BOTTOM);
        if (bottom > top) {
            mouse_target(&g.row, k * 2, 3, top, tw - 6, bottom - top);
            mouse_target(&g.row, k * 2 + 1, tw, top, WIN_W - tw - 5, bottom - top);
        }
    }
    /* the cursor (+0x2B4, FUN_088ab724) on the cell: the tag (3, row - 2) tw - 6 wide,
     * the text (tw, row - 2) to 5 short of the window's right; rows + 4 high. It stays
     * under the menus and the keyboard (still, FUN_088b4284(0): drawn steady). The
     * picture is tinted grey (0.5 + 0.5 v) by its breathing (FUN_088b4e84). */
    int y = row_top(g.row) - g.scroll, tw = tag_width(g.row);
    uint32_t tint = ui_breath_tint(&g.cursor_breath);
    if (g.col == 0)
        ui_frame_color(ui_part(PART_BF_CUR0), 3, y - 2, tw - 6, row_height(g.row) + 4, 6, tint);
    else
        ui_frame_color(ui_part(PART_BF_CUR0), tw, y - 2, WIN_W - tw - 5, row_height(g.row) + 4, 6, tint);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    /* the scroll bar (+0x32D0, FUN_088b28d0 at the window's right, 0xCA high), in pixels:
     * the rows' height against the window's 0xB0 */
    int total = row_top(NOTES - 1) + row_height(NOTES - 1) + ROW_LAST - WIN_Y;
    ui_scroll_bar(WIN_W, WIN_Y, 0xCA, total, WIN_BOTTOM - WIN_Y, g.scroll);
    draw_guide();
}

void notes_draw(void)
{
    /* the card grid (FUN_088aa07c / FUN_088aa178) takes the window's place; the save
     * list (the system's, FUN_088aa140) is drawn over everything by notes_draw_over */
    if (picking()) {
        oke_card_grid_draw(&g.grid, NULL, true);
        return;
    }
    if (g.state == ST_LOAD_LIST || g.state == ST_LOAD_READ)
        return;
    draw_list();
    if (g.state == ST_MENU_SEL || g.state == ST_SAVE_PICK || menu_all_shown())
        ui_menu_draw(&g.menu);
    if (g.state == ST_TEMPLATE || g.state == ST_COPY_MENU || g.state == ST_SAVE_PICK || g.state == ST_LOAD_KIND)
        sel_draw();
    if (g.state == ST_LOAD_KIND)
        ui_popup_draw(&g.load_popup);
    if (g.state == ST_ASK)
        ui_ask_draw(&g.ask);
}

/* Over the help window: the button keyboard (FUN_088a9cc8: the list, its help and
 * guide, then the dim +0x178 and CKeyOskWnd over them), the dialogs over the grid
 * (FUN_088aa0c0..), the save list. */
void notes_draw_over(void)
{
    if (g.state == ST_TAG)
        draw_keyboard();
    if (g.state == ST_PICK_ASK)
        ui_ask_draw(&g.ask);
    if (g.state == ST_LOAD_LIST)
        save_files_draw(&g.files);
}

/* The title band of the card grid (FUN_0895ef54 with 0x121 / 0x122, FUN_088ac564 /
 * FUN_088ab508), else none of Notes' own. */
const char *notes_title(void)
{
    return picking() ? dstr(g.from_save ? 0x122 : 0x121) : NULL;
}

/* Opening a keyboard hides CDesignMngr's window, the title bands (FUN_088abb58 /
 * FUN_088a8b5c); closing shows it again (FUN_088a7968). */
bool notes_title_hidden(void)
{
    return g.state == ST_TAG || g.state == ST_TEXT || g.state == ST_SAVE_NAME;
}

/* The help window (+0x41C, set by the state's update): 0x128 / 0x12A on the list,
 * kept under the button keyboard; the menus' items (FUN_088a7c60 / FUN_088a7f18);
 * 0x130 on the template list, 0x12F saving to it; 0x129 moving or placing; 0x133 /
 * 0x134 on Copy from Card's rows (FUN_088a807c); 0x135 pick-a-card help in the
 * grid's own help window (+0xBCC). PPSSPP shows 0x128 under the delete-all-notes question. */
const char *notes_help(void)
{
    if (g.message)
        return g.message;
    switch (g.state) {
    case ST_LIST:
    case ST_SELECT:
    case ST_TAG: return g.mark[g.col][g.row] ? dstr(0x12A) : dstr(0x128);
    case ST_ASK: return dstr(0x128);
    case ST_MOVING:
    case ST_PLACING: return dstr(0x129);
    case ST_MENU_SEL:
    case ST_MENU_ALL: return dstr(g.menu.item[g.menu.cursor].help);
    case ST_TEMPLATE: return dstr(0x130);
    case ST_SAVE_PICK: return dstr(0x12F);
    case ST_COPY_MENU:
    case ST_LOAD_KIND: return dstr(g.sel.cursor == 0 ? 0x133 : 0x134);
    case ST_PICK:
    case ST_PICK_ASK: return dstr(0x135);
    default: return NULL;
    }
}

/* The system keyboards and the save list cover the screen; the help window isn't
 * drawn under them. */
bool notes_help_hidden(void)
{
    return g.state == ST_TEXT || g.state == ST_SAVE_NAME || g.state == ST_LOAD_LIST || g.state == ST_LOAD_READ;
}
