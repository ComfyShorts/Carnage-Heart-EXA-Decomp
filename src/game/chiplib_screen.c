/* The Chip Grid Library's screen: see chiplib_screen.h. A PC port mod feature; the
 * look borrows the game's own pieces (the Match Card's header part 0x32 for the
 * grid cards, the list scroll bar, the help window, the key guide, the Yes / No
 * question and the popup menu), the layout is the port's. */
#include "chiplib_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "chiplib.h"
#include "mouse.h"
#include "osk.h"
#include "pad.h"
#include "pgchip_edit.h"
#include "picture.h"
#include "psp_shim.h"
#include "sound.h"
#include "ui.h"

/* ---- layout (PSP pixels, 480 x 272) ---- */
#define TAB_X 4
#define TAB_Y 27
#define TAB_W 42
#define TAB_H 14
#define TAB_GAP 2
#define LIST_X 4
#define LIST_Y 44
#define LIST_W 214
/* part 0x32's right 11 columns are its shadow and see-through edge: the card shows
 * LIST_W - 11 wide (measured on a cloud shot; the owner's showed the badge past it) */
#define CARD_W (LIST_W - 11)
#define ROW_H 0x1E  /* part 0x32's height: the green strip and the dark name band */
#define ROW_PITCH 32
#define ROWS 5
#define NOTE_X 238
#define NOTE_Y 27
#define NOTE_W 238
#define NOTE_H 177
#define NOTE_PAD 8
#define NOTE_PAD_X 15 /* clear of the window's blue left edge (owner's shot) */
#define PART_BF_SWND2 0x99 /* bf_swnd2, the white window */
#define LINE_H 14
#define TABS 5

enum { LS_LIST, LS_NAME, LS_NOTE, LS_NOTE_OSK, LS_MENU, LS_ASK };
enum { ASK_LOAD, ASK_OVERWRITE, ASK_DELETE };
enum { MENU_RENAME, MENU_NOTE, MENU_OVERWRITE, MENU_DELETE };

static const int k_tab_cap[TABS] = {0, 16, 36, 100, 323};
static const char *const k_tab_name[TABS] = {"All", "16c", "36c", "100c", "323c"};

/* The badge colours (ABGR) by tab: none, silver, cyan, purple, orange; chosen to stay
 * clear of the four chip colours below. */
static const uint32_t k_cap_color[TABS] = {0xFF707070, 0xFFC8C8C8, 0xFFC8A818, 0xFFB8508C, 0xFF1C7CE0};
static const uint32_t k_cap_text[TABS] = {0xFFFFFFFF, 0xFF303030, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};

/* The chip kinds' colours as the chips show them (ABGR), in the order the owner
 * asked for: Process gold, Dir-Order green, Act-Order blue, Cond-Branch red. */
static const struct { int kind; const char *label; uint32_t color; } k_kinds[CHIPLIB_KINDS] = {
    {CHIPLIB_PROCESS, "Process", 0xFF3E7A8C},
    {CHIPLIB_DIRECTION, "Dir-Order", 0xFF6E8A3E},
    {CHIPLIB_ACTION, "Act-Order", 0xFF9A553F},
    {CHIPLIB_BRANCH, "Cond-Branch", 0xFF44449A},
};

static struct {
    int state, ask_kind;
    SoftwareDataBase current;
    char oke_name[CHIPLIB_SOURCE_MAX + 1];
    int tab;
    int view[CHIPLIB_MAX], view_count;
    int cursor, top;         /* in view */
    int note_top;            /* the note's first line shown */
    bool renaming;           /* LS_NAME: a rename, not a new grid */
    int editing;             /* the library index whose note is open */
    char message[160];
    bool message_error;
    uint64_t message_until;
    UiAsk ask;
    UiPopup menu;
    /* the note being edited */
    char *text;
    size_t len, cap, caret;
    int want_col;            /* the column up / down keep */
    bool loaded;
    SoftwareDataBase load_sw;
    char load_name[CHIPLIB_NAME_MAX + 1];
} g;

/* ---- the note's lines ---- */

int chiplib_wrap(const char *text, int cols, int *starts, int *lens, int max)
{
    int n = 0;
    size_t len = strlen(text), i = 0;
    if (cols < 1)
        cols = 1;
    for (;;) {
        size_t s = i, e = i, brk = (size_t)-1;
        while (e < len && text[e] != '\n' && (int)(e - s) < cols) {
            if (text[e] == ' ')
                brk = e;
            e++;
        }
        size_t next;
        if (e >= len || text[e] == '\n') {
            next = e + 1; /* the '\n' (or the end) ends the line */
        } else if (text[e] == ' ') {
            next = e + 1; /* a full line, then a space: it goes with this line */
        } else if (brk != (size_t)-1 && brk > s) {
            e = brk; /* break at the last space; it goes with this line */
            next = brk + 1;
        } else {
            next = e; /* one long word: split it */
        }
        if (n < max) {
            starts[n] = (int)s;
            lens[n] = (int)(e - s);
        }
        n++;
        if (next > len)
            break;
        i = next;
    }
    return n < max ? n : max;
}

#define MAX_LINES 16384
static int g_ls[MAX_LINES], g_ll[MAX_LINES];

static TextStyle note_style(void) { return text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0); }

static int note_cols(void)
{
    TextStyle st = note_style();
    int adv = ui_text_width("M", &st);
    return (NOTE_W - NOTE_PAD_X - NOTE_PAD - ui_scroll_bar_width()) / (adv > 0 ? adv : 6);
}

static int note_rows(void) { return (NOTE_H - 2 * NOTE_PAD) / LINE_H; }

static const char *shown_note(void);

static int lay_out(const char *text) { return chiplib_wrap(text ? text : "", note_cols(), g_ls, g_ll, MAX_LINES); }

/* The line the caret is on, and its column. */
static int caret_line(int lines, int *col)
{
    int p = (int)g.caret, line = 0;
    for (int i = 0; i < lines; i++)
        if (g_ls[i] <= p)
            line = i;
    if (col)
        *col = p - g_ls[line];
    return line;
}

/* ---- the list ---- */

int chiplib_tab_of_capacity(int capacity)
{
    for (int i = 1; i < TABS; i++)
        if (k_tab_cap[i] == capacity)
            return i;
    return 0;
}

static void build_view(void)
{
    g.view_count = 0;
    for (int i = 0; i < chiplib_count(); i++)
        if (g.tab == 0 || chiplib_get(i)->capacity == k_tab_cap[g.tab])
            g.view[g.view_count++] = i;
    if (g.cursor >= g.view_count)
        g.cursor = g.view_count ? g.view_count - 1 : 0;
    if (g.cursor < 0)
        g.cursor = 0;
}

static ChipLibEntry *selected(void)
{
    return g.view_count ? chiplib_get(g.view[g.cursor]) : NULL;
}

static int selected_index(void) { return g.view_count ? g.view[g.cursor] : -1; }

static void select_index(int lib)
{
    for (int i = 0; i < g.view_count; i++)
        if (g.view[i] == lib)
            g.cursor = i;
}

static void keep_in_view(void)
{
    if (g.cursor < g.top)
        g.top = g.cursor;
    if (g.cursor >= g.top + ROWS)
        g.top = g.cursor - ROWS + 1;
    if (g.top > g.view_count - ROWS)
        g.top = g.view_count - ROWS;
    if (g.top < 0)
        g.top = 0;
}

/* A line in the help window for a few seconds (then the grid's details again). */
static void say(const char *msg, bool error)
{
    snprintf(g.message, sizeof g.message, "%s", msg ? msg : "");
    g.message_error = error;
    g.message_until = SDL_GetTicks() + 3000;
}

void chiplib_screen_open(const SoftwareDataBase *current, const char *oke_name)
{
    SDL_free(g.text);
    memset(&g, 0, sizeof g);
    g.current = *current;
    snprintf(g.oke_name, sizeof g.oke_name, "%s", oke_name ? oke_name : "");
    chiplib_load();
    /* the tab of this OKE's Memory Capacity, when it has grids; else All */
    g.tab = chiplib_tab_of_capacity(chiplib_capacity(current));
    build_view();
    if (!g.view_count) {
        g.tab = 0;
        build_view();
    }
    g.state = LS_LIST;
    g.editing = -1;
    SDL_Log("[chiplib] library open: %d grid(s), this OKE %dc, tab %s", chiplib_count(), chiplib_capacity(current),
            k_tab_name[g.tab]);
}

const SoftwareDataBase *chiplib_screen_loaded(void) { return g.loaded ? &g.load_sw : NULL; }
const char *chiplib_screen_loaded_name(void) { return g.load_name; }

/* ---- the note editor ---- */

static void text_reserve(size_t extra)
{
    if (g.len + extra + 1 <= g.cap)
        return;
    size_t cap = g.cap ? g.cap : 256;
    while (g.len + extra + 1 > cap)
        cap *= 2;
    g.text = SDL_realloc(g.text, cap);
    g.cap = cap;
}

static void text_insert(const char *s, size_t n)
{
    text_reserve(n);
    memmove(g.text + g.caret + n, g.text + g.caret, g.len - g.caret + 1);
    memcpy(g.text + g.caret, s, n);
    g.len += n;
    g.caret += n;
}

static void text_erase(size_t at, size_t n)
{
    if (at >= g.len)
        return;
    if (at + n > g.len)
        n = g.len - at;
    memmove(g.text + at, g.text + at + n, g.len - at - n + 1);
    g.len -= n;
    if (g.caret > at + n)
        g.caret -= n;
    else if (g.caret > at)
        g.caret = at;
}

static void typing(bool on)
{
    if (on) { /* drop what was typed before the box opened */
        char drop[64];
        while (psp_text_take(drop, sizeof drop) > 0) {
        }
    }
    psp_text_input(on);
    psp_text_multiline(on);
}

static void open_note(int lib)
{
    ChipLibEntry *e = chiplib_get(lib);
    if (!e)
        return;
    g.editing = lib;
    g.len = 0;
    text_reserve(strlen(e->note));
    strcpy(g.text, e->note);
    g.len = strlen(e->note);
    g.caret = g.len; /* at the end: carry on writing */
    g.want_col = -1;
    g.state = LS_NOTE;
    say(NULL, false);
    typing(true);
    SDL_Log("[chiplib] note of #%d open (%d characters)", e->number, (int)g.len);
}

static void close_note(void)
{
    typing(false);
    if (g.editing >= 0) {
        chiplib_set_note(g.editing, g.text ? g.text : "");
        ChipLibEntry *e = chiplib_get(g.editing);
        if (chiplib_write(g.editing)) {
            char m[160];
            snprintf(m, sizeof m, "Saved #%d \"%s\".", e->number, e->name);
            say(m, false);
            SDL_Log("[chiplib] note of #%d saved (%d characters)", e->number, (int)strlen(e->note));
        } else {
            say("The note couldn't be saved (see the log).", true);
            sound_se(SE_ERROR, 1.0f);
        }
    }
    g.editing = -1;
    g.state = LS_LIST;
}

static void caret_vertical(int dy, int lines)
{
    int col, line = caret_line(lines, &col);
    if (g.want_col < 0)
        g.want_col = col;
    int to = SDL_clamp(line + dy, 0, lines - 1);
    if (to == line) {
        g.caret = dy < 0 ? 0 : g.len;
        return;
    }
    g.caret = (size_t)(g_ls[to] + SDL_min(g.want_col, g_ll[to]));
}

static void keep_caret_shown(int lines)
{
    int line = caret_line(lines, NULL), rows = note_rows();
    if (line < g.note_top)
        g.note_top = line;
    if (line >= g.note_top + rows)
        g.note_top = line - rows + 1;
}

static void update_note(void)
{
    int lines = lay_out(g.text);
    /* the PC keyboard */
    char typed[256];
    int n;
    while ((n = psp_text_take(typed, sizeof typed)) > 0)
        for (int i = 0; i < n; i++) {
            unsigned char ch = (unsigned char)typed[i];
            if (ch == 0x04 || ch == 0x1B) { /* Ctrl+Enter / Escape: done */
                sound_se(SE_DECIDE, 1.0f);
                close_note();
                return;
            }
            if (ch == '\r' || ch == '\n')
                text_insert("\n", 1);
            else if (ch == '\b') {
                if (g.caret > 0)
                    text_erase(g.caret - 1, 1);
            } else if (ch == 0x7F)
                text_erase(g.caret, 1);
            else if (ch == 0x01 || ch == 0x05) { /* Home / End: the line's ends */
                lines = lay_out(g.text);
                int line = caret_line(lines, NULL);
                g.caret = (size_t)(g_ls[line] + (ch == 0x05 ? g_ll[line] : 0));
            } else if (ch == 0x0B || ch == 0x0C) { /* Page Up / Down */
                lines = lay_out(g.text);
                caret_vertical(ch == 0x0B ? -note_rows() : note_rows(), lines);
                continue;
            } else if (ch == '\t')
                text_insert("    ", 4);
            else if (ch >= 0x20 && ch <= 0x7E) {
                char c = (char)ch;
                text_insert(&c, 1);
            } else if (ch >= 0xC0) /* a character the font doesn't have */
                sound_se(SE_ERROR, 1.0f);
            else
                continue;
            g.want_col = -1;
        }
    lines = lay_out(g.text);
    /* the pad (the keyboard's arrows press the d-pad) */
    if (pad_pressed(PSP_CTRL_START) || pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_DECIDE, 1.0f);
        close_note();
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) { /* type with the on-screen keyboard */
        typing(false);
        osk_open("Add to the note (inserted at the cursor)", "", OSK_TEXT_MAX);
        g.state = LS_NOTE_OSK;
        return;
    }
    if (pad_repeat(PSP_CTRL_TRIANGLE)) {
        text_insert("\n", 1);
        g.want_col = -1;
    }
    if (pad_repeat(PSP_CTRL_SQUARE) && g.caret > 0) {
        text_erase(g.caret - 1, 1);
        g.want_col = -1;
    }
    lines = lay_out(g.text);
    if (pad_repeat(PSP_CTRL_LEFT) && g.caret > 0) {
        g.caret--;
        g.want_col = -1;
    }
    if (pad_repeat(PSP_CTRL_RIGHT) && g.caret < g.len) {
        g.caret++;
        g.want_col = -1;
    }
    if (pad_repeat(PSP_CTRL_UP))
        caret_vertical(-1, lines);
    if (pad_repeat(PSP_CTRL_DOWN))
        caret_vertical(1, lines);
    if (pad_repeat(PSP_CTRL_LTRIGGER))
        caret_vertical(-note_rows(), lines);
    if (pad_repeat(PSP_CTRL_RTRIGGER))
        caret_vertical(note_rows(), lines);
    keep_caret_shown(lines);
}

static void update_note_osk(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    if (r == OSK_OK && osk_text()[0])
        text_insert(osk_text(), strlen(osk_text()));
    g.state = LS_NOTE;
    typing(true);
}

/* ---- naming ---- */

static void open_name(bool rename)
{
    g.renaming = rename;
    const ChipLibEntry *e = selected();
    osk_open(rename ? "Rename the chip grid" : "Name the chip grid", rename && e ? e->name : "", CHIPLIB_NAME_MAX);
    g.state = LS_NAME;
    say(NULL, false);
}

static void update_name(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    g.state = LS_LIST;
    if (r != OSK_OK)
        return;
    char name[CHIPLIB_NAME_MAX + 1];
    snprintf(name, sizeof name, "%s", osk_text());
    if (!name[0]) /* none typed: the OKE's name */
        snprintf(name, sizeof name, "%s", g.oke_name[0] ? g.oke_name : "Chip Grid");
    if (g.renaming) {
        int i = selected_index();
        chiplib_set_name(i, name);
        if (!chiplib_write(i)) {
            say("The grid couldn't be saved (see the log).", true);
            sound_se(SE_ERROR, 1.0f);
        }
        return;
    }
    int i = chiplib_add(&g.current, name, g.oke_name);
    if (i < 0) {
        say("The grid couldn't be saved (see the log).", true);
        sound_se(SE_ERROR, 1.0f);
        return;
    }
    /* show it where it belongs, then always offer the note */
    g.tab = chiplib_tab_of_capacity(chiplib_get(i)->capacity);
    build_view();
    select_index(i);
    keep_in_view();
    open_note(i);
}

/* ---- the menu and the questions ---- */

static void open_menu(void)
{
    UiPopup *p = &g.menu;
    int row = g.cursor - g.top;
    ui_popup_init(p, LIST_X + 120, LIST_Y + row * ROW_PITCH + 6, 100);
    ui_popup_add(p, "Rename", -1);
    ui_popup_add(p, "Edit Note", -1);
    ui_popup_add(p, "Overwrite", -1);
    ui_popup_add(p, "Delete", -1);
    int rows = ui_popup_rows(p), h = rows * 15 + 10;
    if (p->y + h > 0xCC)
        p->y = 0xCC - h;
    p->cursor = 0;
    g.state = LS_MENU;
}

static char g_question[256];

static void ask(int kind, const char *q)
{
    snprintf(g_question, sizeof g_question, "%s", q);
    g.ask_kind = kind;
    ui_ask_open(&g.ask, g_question, "Yes", "No", 1);
    g.state = LS_ASK;
}

static void ask_load(void)
{
    const ChipLibEntry *e = selected();
    if (!e)
        return;
    SoftwareDataBase test = g.current;
    bool lost = pgchip_copy_software(&test, &e->sw);
    char q[200];
    if (lost)
        snprintf(q, sizeof q, "This OKE's CPU is too small for \"%s\" (%dc).\nChips outside it will be lost. Load it?",
                 e->name, e->capacity);
    else
        snprintf(q, sizeof q, "Load \"%s\" into this OKE?\nIts program will be replaced (Undo brings it back).", e->name);
    ask(ASK_LOAD, q);
}

static void update_menu(void)
{
    int r = ui_popup_update(&g.menu);
    if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        g.state = LS_LIST;
        return;
    }
    if (r < 0)
        return;
    sound_se(SE_DECIDE, 1.0f);
    const ChipLibEntry *e = selected();
    char q[200];
    switch (r) {
    case MENU_RENAME:
        open_name(true);
        break;
    case MENU_NOTE:
        open_note(selected_index());
        break;
    case MENU_OVERWRITE:
        snprintf(q, sizeof q, "Replace \"%s\" with this OKE's program?\nThe name and note are kept.", e ? e->name : "");
        ask(ASK_OVERWRITE, q);
        break;
    case MENU_DELETE:
        snprintf(q, sizeof q, "Delete \"%s\" from the library?\nThis can't be undone.", e ? e->name : "");
        ask(ASK_DELETE, q);
        break;
    }
}

static int update_ask(float dt)
{
    int r = ui_ask_update(&g.ask, dt);
    if (r < 0)
        return CLS_RUNNING;
    g.state = LS_LIST;
    if (r != 1) {
        sound_se(SE_CANCEL, 1.0f);
        return CLS_RUNNING;
    }
    int i = selected_index();
    ChipLibEntry *e = chiplib_get(i);
    if (!e)
        return CLS_RUNNING;
    switch (g.ask_kind) {
    case ASK_LOAD:
        g.loaded = true;
        g.load_sw = e->sw;
        snprintf(g.load_name, sizeof g.load_name, "%s", e->name);
        SDL_Log("[chiplib] loading #%d \"%s\" (%dc)", e->number, e->name, e->capacity);
        sound_se(SE_OK, 1.0f);
        return CLS_LOAD;
    case ASK_OVERWRITE:
        if (!chiplib_overwrite(i, &g.current, g.oke_name)) {
            say("The grid couldn't be saved (see the log).", true);
            sound_se(SE_ERROR, 1.0f);
            return CLS_RUNNING;
        }
        sound_se(SE_OK, 1.0f);
        g.tab = g.tab ? chiplib_tab_of_capacity(e->capacity) : 0;
        build_view();
        select_index(i);
        keep_in_view();
        open_note(i); /* a save always offers the note */
        return CLS_RUNNING;
    case ASK_DELETE:
        if (!chiplib_remove(i)) {
            say("The grid couldn't be deleted (see the log).", true);
            sound_se(SE_ERROR, 1.0f);
            return CLS_RUNNING;
        }
        sound_se(SE_OK, 1.0f);
        build_view();
        keep_in_view();
        g.note_top = 0;
        return CLS_RUNNING;
    }
    return CLS_RUNNING;
}

static void scroll_note(int d)
{
    int lines = lay_out(shown_note());
    g.note_top = SDL_clamp(g.note_top + d, 0, SDL_max(0, lines - note_rows()));
}

static int update_list(float dt)
{
    int old_tab = g.tab, old = g.cursor, hit;
    if (mouse_take(&g.tab, &hit)) /* the port's mouse: a tab */
        g.tab = hit;
    else if (pad_pressed(PSP_CTRL_RTRIGGER))
        g.tab = (g.tab + 1) % TABS;
    else if (pad_pressed(PSP_CTRL_LTRIGGER))
        g.tab = (g.tab + TABS - 1) % TABS;
    if (g.tab != old_tab) {
        int keep = selected_index();
        build_view();
        g.cursor = 0;
        select_index(keep);
        g.top = 0;
        keep_in_view();
        g.note_top = 0;
        sound_se(SE_CURSOR, 1.0f);
        say(NULL, false);
        return CLS_RUNNING;
    }
    /* SELECT held: up / down scroll the note instead (the stick moves the d-pad by
     * default, so it can't be the note's) */
    if (pad_held(PSP_CTRL_SELECT)) {
        if (pad_repeat(PSP_CTRL_UP) || pad_repeat(PSP_CTRL_DOWN))
            scroll_note(pad_repeat(PSP_CTRL_UP) ? -1 : 1);
    } else if ((mouse_click(&g.cursor, &hit) || mouse_hover(&g.cursor, &hit)) && hit < g.view_count)
        g.cursor = hit;
    else if (g.view_count && pad_repeat(PSP_CTRL_UP))
        g.cursor = g.cursor > 0 ? g.cursor - 1 : pad_pressed(PSP_CTRL_UP) ? g.view_count - 1 : 0;
    else if (g.view_count && pad_repeat(PSP_CTRL_DOWN))
        g.cursor = g.cursor < g.view_count - 1 ? g.cursor + 1 : pad_pressed(PSP_CTRL_DOWN) ? 0 : g.cursor;
    if (g.cursor != old) {
        sound_se(SE_CURSOR, 1.0f);
        g.note_top = 0;
        say(NULL, false);
    }
    keep_in_view();
    /* the note: the mouse wheel over it */
    int wheel = mouse_wheel(&g.note_top);
    if (wheel)
        scroll_note(-wheel);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        return CLS_CLOSED;
    }
    if (pad_pressed(PSP_CTRL_SQUARE)) {
        if (chiplib_count() >= CHIPLIB_MAX || !chiplib_capacity(&g.current)) {
            sound_se(SE_ERROR, 1.0f);
            return CLS_RUNNING;
        }
        sound_se(SE_DECIDE, 1.0f);
        open_name(false);
        return CLS_RUNNING;
    }
    if (!selected())
        return CLS_RUNNING;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        ask_load();
    } else if (pad_pressed(PSP_CTRL_TRIANGLE)) {
        sound_se(SE_DECIDE, 1.0f);
        open_menu();
    }
    return CLS_RUNNING;
}

int chiplib_screen_update(float dt)
{
    int r = CLS_RUNNING;
    switch (g.state) {
    case LS_LIST: r = update_list(dt); break;
    case LS_NAME: update_name(); break;
    case LS_NOTE: update_note(); break;
    case LS_NOTE_OSK: update_note_osk(); break;
    case LS_MENU: update_menu(); break;
    case LS_ASK: r = update_ask(dt); break;
    }
    if (r != CLS_RUNNING)
        typing(false);
    return r;
}

/* ---- drawing ---- */

/* A part stretched to w x h, its l / r edge columns kept (as matchmake.c's hslice). */
static void hslice(int part, int x, int y, int w, int h, int l, int r)
{
    Picture *p = ui_part(part);
    if (!p)
        return;
    int pw = picture_width(p), ph = picture_height(p);
    picture_draw_ex(p, x, y, 0, l, h, 0, 0, l, ph, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_ex(p, x + l, y, 0, w - l - r, h, l, 0, pw - l - r, ph, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_ex(p, x + w - r, y, 0, r, h, pw - r, 0, r, ph, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

static TextStyle st(uint32_t color) { return text_style(0, 6, 12, 12, 0, 0, color, 0); }

static void text_centered(const char *s, uint32_t color, int x, int y, int w)
{
    TextStyle t = st(color);
    ui_text(s, &t, x + (w - ui_text_width(s, &t)) / 2, y, 1.0f);
}

static void badge(int capacity, int x, int y, int w, int h)
{
    int tab = chiplib_tab_of_capacity(capacity);
    char s[8];
    snprintf(s, sizeof s, "%dc", capacity);
    ui_fill(x, y, w, h, k_cap_color[tab]);
    text_centered(s, k_cap_text[tab], x, y + (h - 12) / 2, w);
}

static void draw_tabs(void)
{
    for (int i = 0; i < TABS; i++) {
        int x = TAB_X + i * (TAB_W + TAB_GAP);
        bool on = i == g.tab;
        uint32_t c = k_cap_color[i];
        if (!on) /* the other tabs at half brightness, as the chip picker's */
            c = 0xFF000000 | (c >> 1 & 0x7F7F7F);
        ui_fill(x, TAB_Y, TAB_W, TAB_H, c);
        if (on)
            ui_line_box(x, TAB_Y, TAB_W - 1, TAB_H - 1, 0xFFFFFFFF);
        text_centered(k_tab_name[i], on ? k_cap_text[i] : 0xFFB0B0B0, x, TAB_Y + 1, TAB_W);
        if (g.state == LS_LIST)
            mouse_target(&g.tab, i, x, TAB_Y, TAB_W, TAB_H);
    }
}

/* `s` cut to `max_w` pixels, "..." at the end when cut. */
static void fit_text(const char *s, const TextStyle *t, int max_w, char *out, size_t n)
{
    snprintf(out, n, "%s", s);
    if (ui_text_width(out, t) <= max_w)
        return;
    for (size_t len = strlen(out); len > 0; len--) {
        snprintf(out + len, n - len, "...");
        if (ui_text_width(out, t) <= max_w)
            return;
        out[len - 1] = 0;
    }
}

static void draw_row(const ChipLibEntry *e, int x, int y)
{
    hslice(0x32, x, y, LIST_W, ROW_H, 0xC, 0xC);
    TextStyle w = text_style(0, 6, 12, 12, 0, 2, ui_game_color(0, 0xFF), 0);
    char s[16];
    snprintf(s, sizeof s, "%d", e->number);
    ui_text(s, &w, x + 8, y + 2, 1.0f);
    char name[CHIPLIB_NAME_MAX + 4];
    fit_text(e->name, &w, CARD_W - 16, name, sizeof name);
    ui_text(name, &w, x + 8, y + 0x11, 1.0f);
    badge(e->capacity, x + CARD_W - 6 - 38, y + 2, 38, 12);
}

static void draw_list(void)
{
    if (!g.view_count) {
        TextStyle t = st(0xFF404040);
        const char *s = chiplib_count() ? "No grids of this size yet." : "The library is empty.";
        ui_text(s, &t, LIST_X + 6, LIST_Y + 8, 1.0f);
        ui_text("Press SQUARE to save this", &t, LIST_X + 6, LIST_Y + 30, 1.0f);
        ui_text("OKE's chip grid.", &t, LIST_X + 6, LIST_Y + 44, 1.0f);
    }
    for (int r = 0; r < ROWS && g.top + r < g.view_count; r++) {
        int y = LIST_Y + r * ROW_PITCH;
        draw_row(chiplib_get(g.view[g.top + r]), LIST_X, y);
        if (g.state == LS_LIST)
            mouse_target(&g.cursor, g.top + r, LIST_X, y, CARD_W, ROW_H);
    }
    if (g.view_count)
        ui_frame(ui_part(0xB6), LIST_X - 1, LIST_Y + (g.cursor - g.top) * ROW_PITCH - 1, CARD_W + 2, ROW_H + 2, 6,
                 g.state == LS_LIST ? ui_pulse(SDL_GetTicks() / 1000.0f) : 1.0f);
    ui_scroll_bar(LIST_X + LIST_W + 2, LIST_Y - 2, ROWS * ROW_PITCH, g.view_count, ROWS, g.top);
}

static const char *shown_note(void)
{
    if (g.state == LS_NOTE || g.state == LS_NOTE_OSK)
        return g.text ? g.text : "";
    const ChipLibEntry *e = selected();
    return e && e->note ? e->note : "";
}

static void draw_note(void)
{
    bool edit = g.state == LS_NOTE || g.state == LS_NOTE_OSK;
    ui_frame(ui_part(PART_BF_SWND2), NOTE_X, NOTE_Y, NOTE_W, NOTE_H, 8, 1.0f);
    /* bf_swnd2's inside darkens towards its blue left edge (x + 8 .. x + 24); the
     * owner asked for the note to be white there like the rest (cloud shot: the
     * gradient runs from x + 8 to x + 24, the inside's white is about 0xF3) */
    if (!edit)
        ui_fill(NOTE_X + 8, NOTE_Y + 2, 17, NOTE_H - 6, 0xFFF3F3F3); /* not the bottom edge */
    if (edit) /* the box being typed in: a pale yellow inside */
        ui_fill(NOTE_X + 5, NOTE_Y + 5, NOTE_W - 10 - ui_scroll_bar_width(), NOTE_H - 10, 0xFFD8F4FF);
    const char *text = shown_note();
    int lines = lay_out(text), rows = note_rows();
    if (!edit && g.note_top > SDL_max(0, lines - rows))
        g.note_top = SDL_max(0, lines - rows);
    TextStyle t = note_style();
    int x = NOTE_X + NOTE_PAD_X, y0 = NOTE_Y + NOTE_PAD;
    if (!edit && !*text && selected()) {
        TextStyle grey = st(0xFF909090);
        ui_text("(no note)", &grey, x, y0, 1.0f);
    }
    char line[256];
    for (int r = 0; r < rows && g.note_top + r < lines; r++) {
        int i = g.note_top + r, n = SDL_min(g_ll[i], (int)sizeof line - 1);
        memcpy(line, text + g_ls[i], (size_t)n);
        line[n] = 0;
        ui_text(line, &t, x, y0 + r * LINE_H, 1.0f);
    }
    if (edit && g.state == LS_NOTE && (SDL_GetTicks() / 500) % 2 == 0) {
        int col, cl = caret_line(lines, &col);
        if (cl >= g.note_top && cl < g.note_top + rows) {
            int adv = ui_text_width("M", &t);
            ui_fill(x + col * adv, y0 + (cl - g.note_top) * LINE_H - 1, 1, 13, 0xFF202020);
        }
    }
    int bw = ui_scroll_bar_width();
    ui_scroll_bar(NOTE_X + NOTE_W - bw - 2, NOTE_Y + 2, NOTE_H - 4, lines, rows, g.note_top);
    if (!edit)
        mouse_target_all(&g.note_top, 0, NOTE_X, NOTE_Y, NOTE_W, NOTE_H);
}

void chiplib_screen_draw(void)
{
    draw_tabs();
    draw_list();
    draw_note();
    if (g.state == LS_MENU)
        ui_popup_draw(&g.menu);
    if (g.state == LS_ASK)
        ui_ask_draw(&g.ask);
}

const char *chiplib_screen_help(void)
{
    switch (g.state) {
    case LS_NOTE:
        /* the help window wraps by characters at about 58 a line: lines split by hand */
        return "Type the note. Enter: new line. Ctrl+Enter/Esc/START: done\n"
               "Pad: CIRCLE keyboard, TRIANGLE new line, SQUARE delete";
    case LS_NOTE_OSK: return "Type the text to add at the cursor.";
    case LS_NAME: return g.renaming ? "Type the grid's new name." : "Type a name for this chip grid.";
    case LS_MENU: return "Rename, edit the note, replace the grid with this OKE's\nprogram (Overwrite), or delete it.";
    default: break;
    }
    if (g.message[0] && SDL_GetTicks() < g.message_until)
        return g.message;
    if (!selected())
        return chiplib_count() ? "No grids of this size. L / R: other sizes.\nSQUARE: save this OKE's chip grid."
                               : "SQUARE: save this OKE's chip grid,\nto load it into any OKE later.";
    return NULL;
}

void chiplib_screen_draw_over_help(void)
{
    const ChipLibEntry *e = selected();
    if (chiplib_screen_help() || !e)
        return;
    int y = UI_HELP_Y + 4;
    TextStyle label = st(0xFF505050), value = st(0xFF202020);
    ui_text("Memory Capacity", &label, 8, y, 1.0f);
    badge(e->capacity, 104, y, 38, 12);
    int here = chiplib_capacity(&g.current);
    const char *fit = e->capacity <= here ? "fits" : "too big";
    TextStyle fitst = st(e->capacity > here ? 0xFF3030C0 : 0xFF307030);
    ui_text(fit, &fitst, 148, y, 1.0f);
    ui_text("Saved", &label, 8, y + 14, 1.0f);
    ui_text(e->saved[0] ? e->saved : "-", &value, 50, y + 14, 1.0f);
    ui_text("From", &label, 8, y + 28, 1.0f);
    char src[CHIPLIB_SOURCE_MAX + 4];
    fit_text(e->source[0] ? e->source : "-", &value, 176, src, sizeof src);
    ui_text(src, &value, 50, y + 28, 1.0f);
    /* the counts, two a row, in the chips' colours */
    for (int k = 0; k < CHIPLIB_KINDS; k++) {
        int bx = 232 + (k % 2) * 122, by = y + (k / 2) * 14;
        ui_fill(bx, by - 1, 118, 13, k_kinds[k].color);
        TextStyle wst = st(0xFFFFFFFF);
        ui_text(k_kinds[k].label, &wst, bx + 3, by, 1.0f);
        char n[8];
        snprintf(n, sizeof n, "%d", e->counts[k_kinds[k].kind]);
        ui_text(n, &wst, bx + 115 - ui_text_width(n, &wst), by, 1.0f);
    }
    char s[64];
    snprintf(s, sizeof s, "Total %d chips%s", e->total, e->capacity == 323 ? (e->subs_used ? ", subs used" : ", subs empty") : "");
    ui_text(s, &value, 232, y + 28, 1.0f);
}

const char *chiplib_screen_guide(void)
{
    switch (g.state) {
    case LS_LIST:
        return selected() ? "#sSave  #oLoad  #tMenu  #l #rSize" : "#sSave  #l #rSize";
    default:
        return NULL;
    }
}

const char *chiplib_screen_title(void) { return "Chip Grid Library"; }
