/* The battle's result screen: see battle_result.h. */
#include "battle_result.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_menu.h"
#include "battle_pause.h"
#include "battle_sim.h"
#include "font.h"
#include "gamedata.h"
#include "oke_card.h"
#include "picture.h"
#include "savedata.h"
#include "ui.h"

/* The interface parts (the parts cache's table) and CBsPicture's battle parts. */
#define PART_BACK 0x00      /* bf_back */
#define PART_ESCAPE 0x73    /* rs_escape */
#define PART_BROKEN 0x74    /* rs_broken */
#define PART_FRIEND 0x75    /* rs_friend */
#define PART_ENEMY 0x76     /* rs_enemy */
#define PART_OBI_RED 0x77   /* parts/bs/rs_obi_red */
#define PART_OBI_BLUE 0x78  /* parts/bs/rs_obi_blue */
#define PART_OBI_GRAY 0x79  /* parts/bs/rs_obi_gray */
#define PART_HP_BAR 0xC9    /* oc_hpbar */

#define DESIGN_DURABILITY 0xEC /* "Durability Percentage Average" */
#define DESIGN_RATING 0xEE     /* the rating's label (FUN_08878ac8) */

/* FUN_0887cb4c: the rows of cards; your team's (CBattleParam team 1) first at y 0x9D
 * + 2 (the offsets at 0x08bd894c), then the enemy's 0x7C higher; cards 0xA0 apart,
 * centred. */
#define ROW_Y_YOURS (0x9D + 2)
#define ROW_Y_ENEMY 0x21
#define CARD_PITCH 0xA0

/* FUN_0887a9c0: the window comes in from x -100 over 1/12 s (0x08bdc958). */
#define SLIDE_FROM (-100.0f)
#define SLIDE_TIME (1.0f / 12.0f)

typedef struct ResultOke {
    bool used;
    OkeDataBase rec;
    char label[48];
    float hp; /* +0xD8: the durability left, 0-1 (FUN_0883d774) */
    bool escaped; /* +0x1FC: FUN_0883e1bc, out of play but not destroyed */
} ResultOke;

static struct {
    ResultOke oke[2][SETUP_TEAM_MAX]; /* [0] yours, [1] the enemy's */
    float average[2];                 /* +0x278 / +0x27C: FUN_0885faf4 */
    int result;                       /* 0 you win, 1 you lose, 2 draw */
    int kind;                         /* CBattleParam +0x6c4 */
    char team[2][48];
    int team_card;                    /* your team's card (its emblem), -1 none */
    Picture *emblem;
    float slide_t;
    /* Matchmaking (kind 3): the sides' ratings before and after (CBattleSceneMngr
     * +0x2a0..+0x2ac), shown in place of the averages while +0x2b0 is set (square) */
    bool ratings, show_rating;
    int rating_before[2], rating_after[2];
} g;

void battle_result_capture(const Battle *b, const BattleSetup *setup)
{
    memset(g.oke, 0, sizeof g.oke);
    for (int side = 0; side < 2; side++) {
        float sum = 0.0f;
        int n = 0;
        for (int i = 0; i < b->count; i++) {
            const Oke *o = &b->oke[i];
            if (o->side != side || o->member < 0 || o->member >= SETUP_TEAM_MAX)
                continue;
            ResultOke *r = &g.oke[side][o->member];
            r->used = true;
            r->rec = o->rec;
            r->hp = o->hp > 0 && o->hp_max > 0 ? (float)o->hp / (float)o->hp_max : 0.0f;
            if (r->hp > 1.0f)
                r->hp = 1.0f;
            snprintf(r->label, sizeof r->label, "%s", setup->oke[side][o->member].label);
            r->escaped = o->escaped;
            sum += o->wrecked ? 0.0f : r->hp;
            n++;
        }
        g.average[side] = n ? sum / (float)n : 0.0f;
        snprintf(g.team[side], sizeof g.team[side], "%s", setup->team_label[side]);
    }
    g.result = b->result < 0 ? 2 : b->result;
    g.kind = setup->kind;
    g.ratings = g.show_rating = false; /* +0x2b0 = 0 as the screen opens */
    g.team_card = battle_menu_player_team();
    SDL_Log("[result] durability average %.1f%% (yours) / %.1f%% (enemy), %s", g.average[0] * 100.0f,
            g.average[1] * 100.0f, g.result == 0 ? "you win" : g.result == 1 ? "you lose" : "draw");
}

void battle_result_set_ratings(const int before[2], const int after[2])
{
    for (int side = 0; side < 2; side++) {
        g.rating_before[side] = before[side];
        g.rating_after[side] = after[side];
    }
    g.ratings = true;
}

bool battle_result_toggle_rating(void)
{
    if (g.kind != 3 || !g.ratings)
        return false;
    g.show_rating = !g.show_rating;
    return true;
}

void battle_result_open(void)
{
    g.slide_t = 0.0f;
}

void battle_result_update(float dt)
{
    if (g.slide_t < SLIDE_TIME)
        g.slide_t += dt;
}

static float slide_x(void)
{
    if (g.slide_t >= SLIDE_TIME)
        return 0.0f;
    float k = 1.0f + expf(-4.0f) - expf(-4.0f * g.slide_t / SLIDE_TIME);
    return SLIDE_FROM + (0.0f - SLIDE_FROM) * k;
}

static Picture *bs_part(const char *name)
{
    return picture_load(name); /* CBsPicture's parts, cached after the first load */
}

/* FUN_088c04f4 with mode 1: the card (dark when broken), the durability bar
 * (oc_hpbar's 0x71 x 0xB in the game's colour 0, 10 when broken) filled to the
 * percent (1-100 while alive) in 0xFF1FC3BF, 4 high, BROKEN on a wreck and ESCAPE on an
 * OKE that left the field (its card and bar stay as they are). */
static void draw_card(const ResultOke *r, int slot, int x, int y)
{
    bool broken = r->hp <= 0.0f;
    oke_card_draw_record(&r->rec, slot, r->label, x, y, broken);
    Picture *bar = ui_part(PART_HP_BAR);
    if (bar)
        picture_draw_ex(bar, x + 4, y + 4, 0, 0x71, 0xB, 0, 0, 0x71, 0xB, BLEND_ALPHA,
                        ui_game_color(broken ? 10 : 0, 0xFF), 0, 0, 0, 0);
    int pct = (int)(r->hp * 100.0f);
    if (!broken)
        pct = pct < 1 ? 1 : pct > 100 ? 100 : pct;
    if (pct > 0) /* FUN_088c085c: a sprite from (x, y) to (x + w, y + h - 1) */
        ui_fill(x + 0x10, y + 7, pct, 4, 0xFF1FC3BFu);
    if (broken) {
        Picture *p = ui_part(PART_BROKEN);
        if (p)
            picture_draw(p, x + 0x18, y + 0x24, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    } else if (r->escaped) {
        Picture *p = ui_part(PART_ESCAPE);
        if (p)
            picture_draw(p, x + 0x12, y + 0x1E, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
}

static void draw_emblem(int x, int y)
{
    const uint8_t *e = g.team_card >= 0 ? savedata_team_emblem(g.team_card) : NULL;
    if (!e)
        return;
    if (!g.emblem)
        g.emblem = picture_from_pixels("result emblem", 4, 32, 32, e, e + 0x200);
    else
        picture_set_pixels(g.emblem, e, e + 0x200);
    if (g.emblem)
        picture_draw(g.emblem, x, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* FUN_08878828: "Durability Percentage Average", the whole percent ("%3d.") at +0xCD
 * and the tenth ("%d%%") at +0xE5, grey; the enemy's at y 0x12, yours 0x7E lower;
 * left out at 0 (and 0.0 shows as 0.1). */
static void draw_average(int side, int x, int y)
{
    float v = g.average[side] * 100.0f;
    if (v <= 0.0f)
        return;
    int whole = (int)v, tenth = (int)((v - (float)whole) * 10.0f);
    if (whole == 0 && tenth == 0)
        tenth = 1;
    TextStyle st = text_style(0, 7, 11, 11, 0, 4, 0xFF8E8E8Eu, 0); /* +0x240 */
    char a[16], b[16];
    snprintf(a, sizeof a, "%3d.", whole);
    snprintf(b, sizeof b, "%d%%", tenth);
    const char *label = design_string(DESIGN_DURABILITY, 1);
    if (label)
        ui_text(label, &st, x, y, 1.0f);
    ui_text(a, &st, x + 0xCD, y, 1.0f);
    ui_text(b, &st, x + 0xE5, y, 1.0f);
}

/* FUN_08878ac8: the label, the rating ("%5d") at +0x65 and the change ("(+%d)" /
 * "(-%d)", none at 0) at +0x90; the battle's slot 0 (the port's side 1) at y, the
 * other 0x7E lower. */
static void draw_rating(int x, int y)
{
    TextStyle st = text_style(0, 7, 11, 11, 0, 4, 0xFF8E8E8Eu, 0); /* +0x240 */
    const char *label = design_string(DESIGN_RATING, 1);
    for (int row = 0; row < 2; row++) {
        int side = row == 0 ? 1 : 0, yy = y + row * 0x7E, d = g.rating_after[side] - g.rating_before[side];
        char t[32];
        if (label)
            ui_text(label, &st, x, yy, 1.0f);
        if (d) {
            snprintf(t, sizeof t, d > 0 ? "(+%d)" : "(-%d)", d > 0 ? d : -d);
            ui_text(t, &st, x + 0x90, yy, 1.0f);
        }
        snprintf(t, sizeof t, "%5d", g.rating_after[side]);
        ui_text(t, &st, x + 0x65, yy, 1.0f);
    }
}

void battle_result_draw(void)
{
    /* FUN_08878508: the background and the bands (31 x 31 of each, 480 wide) */
    Picture *back = ui_part(PART_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    static const int k_obi[3] = {PART_OBI_RED, PART_OBI_BLUE, PART_OBI_GRAY};
    for (int i = 0; i < 3; i++) {
        Picture *p = ui_part(k_obi[i]);
        if (p)
            picture_draw_ex(p, 0, i * 0x7E, 0, 0x1E0, 0x1F, 0, 0, 0x1F, 0x1F, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    }
    bool test = g.kind == BKIND_TEST;
    bool labelled = g.kind == BKIND_ARENA || g.kind == BKIND_MISSION || g.kind == 7;
    if (test || labelled) { /* ENEMY over the top band; FRIEND over the middle in a Test Program */
        Picture *e = ui_part(PART_ENEMY);
        if (e)
            picture_draw(e, 0, 0, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        Picture *f = test ? ui_part(PART_FRIEND) : NULL;
        if (f)
            picture_draw(f, 0, 0x7E, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    /* FUN_0887cb4c: the rows, yours first */
    for (int row = 0; row < 2; row++) {
        int side = row == 0 ? 0 : 1, y = row == 0 ? ROW_Y_YOURS : ROW_Y_ENEMY, n = 0;
        for (int m = 0; m < SETUP_TEAM_MAX; m++)
            n += g.oke[side][m].used;
        int x = (0x1E0 - n * CARD_PITCH) / 2;
        for (int m = 0; m < SETUP_TEAM_MAX; m++) {
            if (!g.oke[side][m].used)
                continue;
            draw_card(&g.oke[side][m], side * SETUP_TEAM_MAX + m, x, y);
            x += CARD_PITCH;
        }
        /* the team's emblem and name over its band: yours unless in a Test Program,
         * the enemy's only in the kinds without the ENEMY label */
        if (!test && (side == 0 || !labelled)) {
            if (side == 0)
                draw_emblem(0, y - 0x21);
            TextStyle st = text_style(0, 7, 11, 11, 0, 4, 0xFFFFFFFFu, 0); /* +0x220 */
            ui_text(g.team[side], &st, 0x22, y - 0x1C + (row == 0), 1.0f);
        }
    }
    /* FUN_0887cf74 */
    int sx = test ? 7 : 0x29;
    if (g.kind == 3 && g.show_rating) {
        draw_rating(sx, 0x12);
    } else {
        draw_average(1, sx, 0x12);
        draw_average(0, sx, 0x12 + 0x7E);
    }
    int wx = (int)slide_x();
    Picture *win = bs_part("parts/bs/rs_vict0.gim"), *lose = bs_part("parts/bs/rs_lose0.gim");
    if (g.result == 0) {
        if (win)
            picture_draw(win, wx + 0x119, 0x7F, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        if (lose)
            picture_draw(lose, wx + 0x13B, 1, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    } else if (g.result == 1) {
        if (win)
            picture_draw(win, wx + 0x119, 1, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        if (lose)
            picture_draw(lose, wx + 0x13B, 0x7F, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    } else {
        Picture *draw = bs_part("parts/bs/rs_drow0.gim");
        if (draw)
            picture_draw(draw, wx + 0x13B, 0x7E, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
}
