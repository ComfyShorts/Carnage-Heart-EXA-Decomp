/* See oke_card.h. Hand-written from COkeCard (0x089e4000 .. 0x089e7000):
 *   Initialize (FUN_089e5dcc) loads parts/bf/oc_wbg0..4, oc_stbg0/1, oc_hdbg,
 *   oc_hdbg1, oc_bso_0, bf_cover0 and the equipment icons bf_icon0;
 *   Draw (FUN_089e4b50) stacks drawWeightLine (FUN_089e4cf0), drawType (FUN_089e4f48)
 *   and drawHardware (FUN_089e6324), each band as high as its picture.
 *
 * The weight band is oc_wbg0..3 by the weight state (FUN_089edf40: under 70 %,
 * to 100 %, under 130 %, over), oc_wbg1 for an empty card and oc_wbg4 selected. The
 * name band is oc_stbg0, or oc_stbg1 for card states 2 and 3, with the name at
 * x + 7. The hardware band (oc_hdbg, oc_hdbg1 selected) has the OKE's picture
 * (CreatePicture FUN_089e431c: 48 x 48 index8 at hardware + 0x2B0, its 256 colours at
 * + 0xBB0) at (4, 2), the emblem (FUN_089e447c: 32 x 32 index4 at hardware + 0, its
 * 16 colours at + 0x200) at (0x7A, 0x13), both over a half-dark square, oc_bso_0 at
 * (0x35, 5), then CEquipmentIcon (FUN_088d88a4) 16 x 16 cells of bf_icon0: the
 * weapons 0xE apart from (0x3F, 3), the armour at (0x3F, 0x13), the extra armour at
 * (0x4D, 0x13), the options 0xE apart from (0x3F, 0x23).
 * The weight band of a used card names the program's kind at x + 0x76
 * (drawWeightLine): CHardString 0xFE "Manual" when a program holds a chip read
 * from the pad (FUN_089ee26c / FUN_089f85b0), else 0xFD "Auto" when the programs
 * hold any chip (FUN_089e4608), else nothing. */
#include "oke_card.h"

#include <stdio.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "numeric.h"
#include "mouse.h"
#include "pad.h"
#include "psp_shim.h"
#include "sound.h"
#include "oke_parts.h"
#include "pgchip.h"
#include "pgchip_edit.h"
#include "picture.h"
#include "savedata.h"
#include "ui.h"

#define HW_PICTURE 0x2B0
#define HW_PICTURE_PALETTE (HW_PICTURE + 0x900)
#define HW_EMBLEM 0x000
#define HW_EMBLEM_PALETTE 0x200

enum { P_WBG0, P_WBG1, P_WBG2, P_WBG3, P_WBG4, P_STBG0, P_STBG1, P_HDBG, P_HDBG1, P_BSO, P_ICON, P_COUNT };
static const char *const k_names[P_COUNT] = {
    "parts/bf/oc_wbg0.gim",  "parts/bf/oc_wbg1.gim",  "parts/bf/oc_wbg2.gim", "parts/bf/oc_wbg3.gim",
    "parts/bf/oc_wbg4.gim",  "parts/bf/oc_stbg0.gim", "parts/bf/oc_stbg1.gim", "parts/bf/oc_hdbg.gim",
    "parts/bf/oc_hdbg1.gim", "parts/bf/oc_bso_0.gim", "parts/bf/bf_icon0.gim",
};
static Picture *g_parts[P_COUNT];
/* A picture and an emblem per card, refilled from the card on every draw: the draws
 * of one frame read the pixels when the list runs, so cards can't share one. */
#define REC_SLOTS 6 /* oke_card_draw_record's slots, after the cards' */
/* Slots: the cards and common cards, one shared, the records', Network Play's cards. */
#define NET_SLOT0 (ALL_CARDS + 1 + REC_SLOTS)
static Picture *g_picture[NET_SLOT0 + NET_TEAMS * TEAM_MEMBERS], *g_emblem[NET_SLOT0 + NET_TEAMS * TEAM_MEMBERS];

static int pic_slot(int number)
{
    if (number >= NET_CARD(0, 0) && number < NET_CARD_END)
        return NET_SLOT0 + number - NET_CARD(0, 0);
    return number >= 0 && number < ALL_CARDS ? number : ALL_CARDS;
}

static Picture *part(int i)
{
    if (!g_parts[i])
        g_parts[i] = picture_load(k_names[i]);
    return g_parts[i];
}

static int height(Picture *p)
{
    return p ? picture_height(p) : 0;
}

static void blit(Picture *p, int x, int y)
{
    if (p)
        picture_draw(p, x, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* FUN_088d8770: a weapon's icon from its ability and category; -1 for none. */
static int weapon_icon(int w)
{
    int a = weapon_ability(w), c = weapon_category(w);
    if ((a >= 1 && a <= 10) || (a >= 0xD && a <= 0x12))
        return a;
    if (a == 0xB)
        return c == 0xB ? 0x15 : c == 0xC ? 0x14 : c == 0xD ? 0x13 : -1;
    if (a == 0xC)
        return c == 0xE ? 0x18 : c == 0xF ? 0x17 : c == 0x10 ? 0x16 : -1;
    return -1;
}

/* CEquipmentIcon::Draw: cell n - 1 of the sheet, 8 to a row, from row `base`. */
static void icon(int n, int base, int x, int y)
{
    Picture *p = part(P_ICON);
    if (!p || n <= 0)
        return;
    picture_draw_rect(p, x, y, 0, ((n - 1) & 7) * 16, base + ((n - 1) >> 3) * 16, 16, 16, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

static Picture *card_picture(Picture **slot, const char *name, int format, int size, const uint8_t *pix,
                             const uint8_t *pal)
{
    if (!*slot)
        *slot = picture_from_pixels(name, format, size, size, pix, pal);
    else
        picture_set_pixels(*slot, pix, pal);
    return *slot;
}

#define HARD_STRINGS 0x0047AE48u /* CHardString::GetString's table, 0x08c7ee48 */

/* FUN_089f85b0: a chip that reads the pad: Button Input (9), Button Assignment
 * (0x1B), Analog (0x1C), or Input Counter (5) on the inputs 0x26-0x28. */
static bool manual_chip(const PgChipCommand *c)
{
    int t = pgchip_type(c);
    return t == 9 || t == 0x1B || t == 0x1C || (t == 5 && c->b[3] >= 0x26 && c->b[3] <= 0x28);
}

/* drawWeightLine's mark: 0xFE Manual, 0xFD Auto, 0 none. Every cell of the three
 * programs' areas counts (FUN_089f81e8 / FUN_089f82a4); blanks and Returns don't
 * (FUN_089fcdf8 / FUN_089fd2d0). */
static int program_mark(const OkeDataBase *card)
{
    bool any = false;
    for (int p = 0; p < 3; p++) {
        PgChipArea a = pgchip_area((SoftwareDataBase *)&card->software, p);
        for (int i = 0; i < a.width * a.width; i++) {
            const PgChipCommand *c = &a.chips[i];
            int t = pgchip_type(c);
            if (!pgchip_valid_type(t) || t == PGCHIP_RETURN)
                continue;
            if (manual_chip(c))
                return 0xFE;
            any = true;
        }
    }
    return any ? 0xFD : 0;
}

int oke_card_program_mark(int number)
{
    const OkeDataBase *card = savedata_card(number);
    return card && card->header[0] ? program_mark(card) : 0;
}

void oke_card_label(int number, char *out, size_t n)
{
    const OkeDataBase *card = savedata_card(number);
    if (n)
        out[0] = 0;
    if (!card || !card->header[0])
        return;
    savedata_card_name(number, out, n);
    if (!out[0]) {
        const char *body = oke_body_name(hw_get(card, HW_BODY));
        snprintf(out, n, "%s", body ? body : "");
    }
}

static int draw_card(const OkeDataBase *card, int slot, const char *label, int x, int y, bool selected)
{
    int state = card ? (int)card->header[0] : 0, top = y;
    /* the weight band */
    Picture *wbg = part(!state ? P_WBG1 : selected ? P_WBG4 : P_WBG0 + oke_weight_state(card));
    blit(wbg, x, y);
    int mark = state ? program_mark(card) : 0, mark_y = y + (height(wbg) - 12) / 2 + 1;
    y += height(wbg);
    /* the name band */
    Picture *st = part(state >= 2 && state <= 3 ? P_STBG1 : P_STBG0);
    blit(st, x, y);
    const char *name = state && label ? label : "";
    /* the text at +0x3C (FUN_089e5dcc: font 0, 6, 12 x 12, spacing 4) */
    TextStyle ts = text_style(0, 6, 12, 12, 0, 4, 0xFFFFFFFF, 0); /* colour 0 */
    ui_text(name, &ts, x + 7, y + (height(st) - 12) / 2, 1.0f);
    y += height(st);
    /* the weight band's mark, drawn once the name band is down: its 12-pixel line
     * runs over the band's edge (the game's text goes out after the pictures) */
    if (mark) {
        uint32_t p = gamedata_word(HARD_STRINGS + 4u * (uint32_t)mark, 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u;
        const char *text = p ? gamedata_string(p) : NULL;
        TextStyle ms = text_style(0, 6, 12, 12, 0, 4, 0xFFFFFFFF, 0);
        if (text)
            ui_text(text, &ms, x + 0x76, mark_y, 1.0f);
    }
    /* the hardware band */
    Picture *hd = part(selected ? P_HDBG1 : P_HDBG);
    blit(hd, x, y);
    if (state) {
        ui_fill(x + 4, y + 2, 0x30, 0x30, 0x7F000000);
        ui_fill(x + 0x7A, y + 0x13, 0x20, 0x20, 0x7F000000);
        blit(card_picture(&g_picture[slot], "card picture", 5, 48, card->hardware + HW_PICTURE,
                          card->hardware + HW_PICTURE_PALETTE), x + 4, y + 2);
        blit(card_picture(&g_emblem[slot], "card emblem", 4, 32, card->hardware + HW_EMBLEM,
                          card->hardware + HW_EMBLEM_PALETTE), x + 0x7A, y + 0x13);
        blit(part(P_BSO), x + 0x35, y + 5);
        int body = hw_get(card, HW_BODY), ix = 0x3F;
        for (int s = 0; s < body_weapons(body) && s < OKE_WEAPON_SLOTS; s++) {
            int w = hw_get(card, HW_WEAPON + 4 * s);
            if (w) {
                icon(weapon_icon(w), 0, x + ix, y + 3);
                ix += 0xE;
            }
        }
        icon(hw_get(card, HW_ARMOR) + 1, 0x30, x + 0x3F, y + 0x13);
        icon(hw_get(card, HW_ADD_ARMOR), 0x50, x + 0x4D, y + 0x13);
        ix = 0x3F;
        for (int s = 0; s < body_options(body) && s < OKE_OPTION_SLOTS; s++) {
            int o = hw_get(card, HW_OPTION + 4 * s);
            if (o) {
                icon(o, 0x60, x + ix, y + 0x23);
                ix += 0xE;
            }
        }
    }
    y += height(hd);
    return y - top;
}

int oke_card_draw(int number, int x, int y, bool selected)
{
    char name[32] = "";
    oke_card_label(number, name, sizeof name);
    return draw_card(savedata_card(number), pic_slot(number), name, x, y, selected);
}

int oke_card_draw_record(const OkeDataBase *rec, int slot, const char *label, int x, int y, bool selected)
{
    if (slot < 0 || slot >= REC_SLOTS)
        slot = REC_SLOTS - 1;
    return draw_card(rec, ALL_CARDS + 1 + slot, label, x, y, selected);
}

void oke_card_draw_picture(int number, int x, int y, int w, int h, uint32_t color)
{
    const OkeDataBase *card = savedata_card(number);
    if (!card || !card->header[0])
        return;
    Picture *p = card_picture(&g_picture[pic_slot(number)], "card picture", 5, 48, card->hardware + HW_PICTURE,
                              card->hardware + HW_PICTURE_PALETTE);
    if (p)
        picture_draw_ex(p, x, y, 0, w, h, 0, 0, 0x30, 0x30, BLEND_ALPHA, color, 0, 0, 0, 0);
}

static bool g_net_numbers;

void oke_card_set_net(bool net)
{
    g_net_numbers = net;
}

int oke_card_draw_numbered(int number, int x, int y, bool selected)
{
    int h = oke_card_draw(number, x, y, selected);
    NumericStyle ns = numeric_style(2, 0); /* FUN_089e67a4: 2 digits, leading zeros */
    ns.zeros = true;
    ns.selected = true; /* drawn with the white pictures (FUN_088c4814 with 1) */
    /* the simulation OKEs follow the 32 cards in the Test Program's list: 33, 34 (the
     * owner's PPSSPP shot of Select OKE to Test shows Target Drone as 33). In Network
     * Play the game's list has its six network cards after the 32 (FUN_089e9618): they
     * show 33-38, in the port the room's OKEs in order, and the simulation OKEs 39, 40
     * (a guess from the list's order). */
    /* Story Mode numbers them after its own cards (FUN_08b7d018, FUN_08ac9fd4) */
    int shown = number >= SIM_CARD_FIRST ? savedata_cards_shown() + number - SIM_CARD_FIRST + 1 : number + 1;
    bool net_card = number >= NET_CARD(0, 0) && number < NET_CARD_END;
    if (net_card) {
        shown = SAVE_CARDS + 1;
        for (int c = NET_CARD(0, 0); c < number; c++)
            shown += savedata_net_card_owner(c) >= 0;
    } else if (g_net_numbers && number >= SIM_CARD_FIRST && number < SIM_CARD_FIRST + SIM_CARDS) {
        shown = SAVE_CARDS + 6 + number - SIM_CARD_FIRST + 1;
    }
    numeric_draw(&ns, (float)shown, 0, 0, x + 3, y + 3, 1.0f);
    if (net_card) { /* FUN_089e6a28: a network card's mark (bf_neticon) at (+0x18, +1) */
        static Picture *mark;
        static bool tried;
        if (!tried) {
            tried = true;
            mark = picture_load("parts/bf/bf_neticon.gim");
        }
        if (mark)
            picture_draw(mark, x + 0x18, y + 1, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    return h;
}

/* ---- COkeCardSelectMngr's grid ---- */

#define GRID_X 0x91
#define GRID_Y 0x30
#define GRID_DX 0xA0
#define GRID_DY 0x58
#define GRID_ROWS 2
#define PART_LC_CUR 0xB6
#define PART_SCROLL 0x42

static int grid_rows(const OkeCardGrid *g)
{
    return (g->count + 1) / 2;
}

static void grid_show(OkeCardGrid *g)
{
    int row = g->cursor / 2, last = grid_rows(g) - GRID_ROWS;
    if (row < g->top)
        g->top = row;
    if (row >= g->top + GRID_ROWS)
        g->top = row - GRID_ROWS + 1;
    if (g->top > last)
        g->top = last;
    if (g->top < 0)
        g->top = 0;
}

void oke_card_grid_set(OkeCardGrid *g, int card)
{
    g->cursor = card < 0 ? 0 : card >= g->count ? g->count - 1 : card;
    grid_show(g);
}

bool oke_card_grid_move(OkeCardGrid *g)
{
    int old = g->cursor, hit;
    /* The port's mouse (mouse.h): the card under the pointer */
    if ((mouse_click(g, &hit) || mouse_hover(g, &hit)) && hit < g->count)
        g->cursor = hit;
    int col = g->cursor % 2, row = g->cursor / 2, rows = grid_rows(g);
    if (pad_repeat(PSP_CTRL_UP)) {
        if (row > 0)
            row--;
        else if (pad_trigger(PSP_CTRL_UP))
            row = rows - 1;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (row < rows - 1)
            row++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            row = 0;
    } else if (pad_repeat(PSP_CTRL_LEFT)) {
        if (col > 0)
            col--;
        else if (pad_trigger(PSP_CTRL_LEFT))
            col = 1;
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        if (col < 1)
            col++;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            col = 0;
    }
    int c = row * 2 + col;
    if (c >= g->count)
        c = g->count - 1;
    g->cursor = c;
    grid_show(g);
    if (c != old)
        sound_se(SE_CURSOR, 1.0f);
    return c != old;
}

void oke_card_grid_draw(const OkeCardGrid *g, int (*number_of)(int cell), bool keys)
{
    /* the rows in view and the one below them (the game's carousel bends the others
     * away; see docs/screens.md) */
    for (int r = 0; r <= GRID_ROWS; r++)
        for (int col = 0; col < 2; col++) {
            int i = (g->top + r) * 2 + col;
            if (i >= g->count)
                continue;
            oke_card_draw_numbered(number_of ? number_of(i) : i, GRID_X + col * GRID_DX, GRID_Y + r * GRID_DY, false);
            if (r < GRID_ROWS) /* the port's mouse; the row below is under the help window */
                mouse_target(g, i, GRID_X + col * GRID_DX, GRID_Y + r * GRID_DY, 0x9E, 0x57);
        }
    int row = g->cursor / 2 - g->top, col = g->cursor % 2;
    /* +0x31C, steady under a question (FUN_089e7840, FUN_089e7954) */
    ui_cursor_frame(g, keys, ui_part(PART_LC_CUR), GRID_X + col * GRID_DX, GRID_Y + row * GRID_DY, 0x9E, 0x57, 6);
    Picture *bar = ui_part(PART_SCROLL);
    int bw = bar ? picture_width(bar) : 0x10;
    ui_scroll_bar(0x1E0 - bw, 2, 0xE0, grid_rows(g), GRID_ROWS, g->top);
}
