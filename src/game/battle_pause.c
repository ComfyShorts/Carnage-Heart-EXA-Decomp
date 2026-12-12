/* See battle_pause.h. */
#include "battle_pause.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "mouse.h"
#include "netplay_lockstep.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "savedata.h"
#include "sound.h"
#include "ui.h"

/* CBattleDisplayString: 0x5F pointers (FUN_0882f45c). */
#define BD_STRINGS 0x00466EB8u
#define BD_STRING_COUNT 0x5F
/* Per menu type: the option count and the first option's string (FUN_08834eec /
 * FUN_08834f4c); the title is type + 2 (FUN_08834f18), the help 0x3A + type. */
#define MENU_OPTION_COUNT 0x003CBF30u
#define MENU_OPTION_BASE 0x003CBF7Cu
/* The rows each battle kind allows (FUN_0882c210). */
#define MENU_KIND_MASK 0x003CA418u
#define MENU_LIMIT_WORD 0x70 /* CMenuLimitDataBase +0x1c0 (FUN_0895e944) */

enum {
    STR_YES = 0x34,
    STR_NO = 0x35,
    STR_ASK_RESTART = 0x36,
    STR_ASK_END = 0x37,
    STR_ASK_QUIT = 0x38,
    STR_HELP = 0x3A,
    STR_HELP_COUNTER = 0x44,
    STR_NO_CAMERA = 0x58,
    STR_NO_REPLAY = 0x5C,
    STR_NO_RADAR = 0x5D,
};

/* Sounds: the window's cursor move (9), an option changed (FUN_0882d2ac(0x10)), a
 * command chosen (0xC), yes on a question (0xD); the pause window's 10 and 0xB. */
#define SE_OPTION 0x10

/* The menu's layout (FUN_0882d7fc, FUN_08835708, FUN_08836550). */
#define MENU_X 4
#define MENU_Y 4
#define ROW_PITCH 0xE
#define ROW_H 0xF
#define TITLE_W 0xA0
#define OPTIONS_W 0x140
#define TEXT_GRAY 0xFF8C8C8Cu /* FUN_08835b40 */
#define FADE_CURSOR (1.0f / 6.0f) /* DAT_08bcf888 */
#define FADE_OPEN 0.1f            /* DAT_08bcf890 */
#define FADE_PAUSE 0.1f           /* DAT_08bd72e0 */
#define PAUSE_X 0xA5
#define PAUSE_Y 0x54

/* Network Play (CNetBattlePauseInfoWnd, net_info_wnd.cpp: FUN_0896b588 / FUN_0896b644
 * show / FUN_0896b778 hide / FUN_0896bab0 draw). The battle HUD (FUN_08916a2c) shows it
 * at (0xF0, 0x70) while another player's frame has a flag: text 1 "Paused" for START,
 * 2 "Viewing the menu." for SELECT (the menu's wins); ids from the table at
 * 0x08c04fcc. */
#define NET_MENU_MASK 0x107Fu /* FUN_0882c210 with CBattleScene +0xd4b60 (a network battle) */
#define STR_NET_PAUSED 0x4D
#define STR_NET_MENU 0x4C
#define INFO_X 0xF0
#define INFO_Y 0x70
#define INFO_IN 0.15f  /* DAT_08c04f28 */
#define INFO_OUT 0.25f /* DAT_08c04f2c */
#define INFO_TEXT 0xFF80684Cu

/* ---- the pure rules ---- */

bool g_battle_fixed_step;

int battle_speed_steps(int speed, float dt, BattleSpeedClock *clock, float *step_dt)
{
    *step_dt = dt;
    switch (speed) {
    case BSPEED_FAST:
        clock->acc = 0.0f;
        *step_dt = 1.0f / 30.0f; /* 0.033333335 */
        return 30;
    case BSPEED_SLOW:
    case BSPEED_FRAME: {
        float wait = speed == BSPEED_SLOW ? 0.1f : 0.5f;
        clock->acc += dt;
        if (wait < clock->acc - 1e-05f) {
            clock->acc = 0.0f;
            return 1;
        }
        return 0;
    }
    default:
        if (g_battle_fixed_step) { /* port: see battle_pause.h */
            *step_dt = BATTLE_FIXED_STEP;
            clock->acc += dt;
            int n = (int)(clock->acc / BATTLE_FIXED_STEP + 1e-4f);
            if (n > BATTLE_FIXED_MAX) {
                n = BATTLE_FIXED_MAX;
                clock->acc = 0.0f;
            } else
                clock->acc = SDL_max(0.0f, clock->acc - (float)n * BATTLE_FIXED_STEP);
            return n;
        }
        clock->acc = 0.0f;
        return 1;
    }
}

uint32_t battle_menu_row_mask(int kind, const int limits[BMENU_TYPES])
{
    uint32_t allowed = 0;
    for (int t = 0; t < BMENU_TYPES; t++)
        if (limits[t] != 0)
            allowed |= 1u << t;
    uint32_t kind_mask = kind >= 0 && kind < 8 ? gamedata_word(MENU_KIND_MASK + 4u * (uint32_t)kind, 0xFFFF) : 0;
    return allowed & kind_mask;
}

uint32_t battle_menu_row_mask_net(uint32_t mask)
{
    return mask & NET_MENU_MASK;
}

/* ---- the windows ---- */

typedef struct Row {
    int type;
    int options;    /* 0 for a command */
    int choice;     /* the highlighted option */
    bool disabled;
    bool option_disabled[5];
    bool is_new;
    float choice_t; /* since the choice changed: bs_menl1 fades in */
} Row;

static struct {
    int kind;
    bool paused; /* pause flag 0: START */
    bool open;   /* pause flag 1: the menu */
    float pause_t;
    float open_t;
    bool manual;
    Row row[BMENU_TYPES];
    int rows, cursor;
    float cursor_t; /* since the cursor moved: bs_menl0 fades in */
    int ask;        /* 0, or the question's string while it is up */
    UiAsk dlg;
    /* Network Play: START / SELECT only ask (the flags this PC sends); the pause and the
     * menu follow this PC's own flags as the lockstep frames come back. */
    bool net;
    uint8_t want;    /* NETLOCK_FLAG_* this PC sends */
    int info_state;  /* 0 hidden, 1 coming in, 2 shown, 3 going out */
    int info_text;   /* 1 or 2 */
    float info_t;
    float info_y0, info_a0; /* where the going-out tween starts */
} m;

static const char *bd_string(int id)
{
    if (id < 0 || id >= BD_STRING_COUNT)
        return NULL;
    uint32_t p = gamedata_word(BD_STRINGS + 4u * (uint32_t)id, 0);
    return p ? gamedata_string(p) : NULL;
}

const char *battle_yes_no(bool yes) { return bd_string(yes ? STR_YES : STR_NO); }

static int option_count(int type)
{
    int n = (int)gamedata_word(MENU_OPTION_COUNT + 4u * (uint32_t)type, 0);
    return n >= 0 && n <= 5 ? n : 0;
}

static const char *option_string(int type, int i)
{
    return bd_string((int)gamedata_word(MENU_OPTION_BASE + 4u * (uint32_t)type, 0) + i);
}

static Row *row_of(int type)
{
    for (int i = 0; i < m.rows; i++)
        if (m.row[i].type == type)
            return &m.row[i];
    return NULL;
}

/* FUN_0882edcc: the radar level row follows the radar. With the Map radar only Auto
 * and Lv4 can be chosen; with no radar the row is off. */
static void radar_level_rules(void)
{
    Row *r = row_of(BMENU_RADAR_LEVEL);
    if (!r)
        return;
    int radar = savedata_display_setting(BMENU_RADAR), level = savedata_display_setting(BMENU_RADAR_LEVEL);
    r->disabled = radar == 2;
    for (int i = 1; i <= 3; i++)
        r->option_disabled[i] = radar == 1;
    r->choice = radar == 1 && level > 0 && level < 4 ? 0 : level;
}

/* FUN_0882cf78, as the menu closes: the Map radar keeps only Auto or Lv4. */
static void radar_level_fix(void)
{
    if (savedata_display_setting(BMENU_RADAR) == 1 && savedata_display_setting(BMENU_RADAR_LEVEL) < 4)
        savedata_set_display_setting(BMENU_RADAR_LEVEL, 0);
}

static void build_rows(void)
{
    int limits[BMENU_TYPES];
    for (int t = 0; t < BMENU_TYPES; t++)
        limits[t] = savedata_menu_limit(MENU_LIMIT_WORD + t);
    uint32_t mask = battle_menu_row_mask(m.kind, limits);
    if (m.net)
        mask = battle_menu_row_mask_net(mask);
    m.rows = 0;
    for (int t = 0; t < BMENU_TYPES; t++) {
        if (!(mask & 1u << t))
            continue;
        Row *r = &m.row[m.rows++];
        memset(r, 0, sizeof *r);
        r->type = t;
        r->options = option_count(t);
        r->is_new = limits[t] == 2;
        r->choice_t = FADE_CURSOR;
    }
}

void battle_pause_reset(int kind)
{
    memset(&m, 0, sizeof m);
    m.kind = kind;
    build_rows();
    SDL_Log("[battle] battle kind %d: %d menu rows", kind, m.rows);
}

bool battle_pause_holds(void) { return m.paused || m.open; }
bool battle_pause_menu_open(void) { return m.open; }

/* FUN_0882dd18: the rows take the saved choices. */
static void open_menu(void)
{
    build_rows();
    if (m.cursor >= m.rows)
        m.cursor = 0;
    for (int i = 0; i < m.rows; i++) {
        Row *r = &m.row[i];
        if (r->type <= BMENU_SPEED)
            r->choice = savedata_display_setting(r->type);
        if (r->choice < 0 || r->choice >= r->options)
            r->choice = 0;
        /* Commands the port doesn't have: the notes window, the replay camera (no
         * replays). The game turns the replay camera off outside replays too. */
        r->disabled = r->type == BMENU_NOTES || r->type == BMENU_REPLAY_CAMERA;
    }
    Row *cam = row_of(BMENU_CAMERA);
    if (cam && m.manual) { /* "You can't change the camera mode while controlling an OKE." */
        cam->disabled = true;
        cam->choice = 1;
        if (m.cursor == (int)(cam - m.row) && m.rows > 1)
            m.cursor = (m.cursor + 1) % m.rows;
    }
    radar_level_rules();
    m.open = true;
    m.open_t = 0.0f;
    m.cursor_t = 0.0f;
}

static void close_menu(void)
{
    radar_level_fix();
    m.open = false;
    m.ask = 0;
}

/* FUN_0882e6b8's left and right: held repeats, a fresh press past either end wraps. */
static int step_input(uint32_t minus, uint32_t plus, int at, int count)
{
    int d = 0;
    if (pad_repeat(minus))
        d = at > 0 || pad_trigger(minus) ? -1 : 0;
    else if (pad_repeat(plus))
        d = at < count - 1 || pad_trigger(plus) ? 1 : 0;
    return d;
}

static void change_option(Row *r, int d)
{
    if (r->type == BMENU_RADAR_LEVEL && savedata_display_setting(BMENU_RADAR) == 1) {
        r->choice = r->choice < 4 ? 4 : 0; /* FUN_0882d010 */
    } else {
        r->choice = ((r->choice + d) % r->options + r->options) % r->options;
    }
    r->choice_t = 0.0f;
    if (r->is_new) { /* FUN_0893c0b4: seen */
        r->is_new = false;
        if (savedata_menu_limit(MENU_LIMIT_WORD + r->type) == 2)
            savedata_set_menu_limit(MENU_LIMIT_WORD + r->type, 1);
    }
    if (r->type <= BMENU_SPEED)
        savedata_set_display_setting(r->type, r->choice);
    sound_se(SE_OPTION, 1.0f);
    radar_level_rules();
    if (r->type == BMENU_SPEED)
        SDL_Log("[battle] battle speed: %s", option_string(BMENU_SPEED, r->choice));
}

static int menu_update(void)
{
    if (m.ask) { /* FUN_0882cbdc / FUN_0882ccc0 */
        int yes = ui_ask_update(&m.dlg, 1.0f / 60.0f);
        if (yes < 0)
            return BPAUSE_NONE;
        int ask = m.ask;
        m.ask = 0;
        if (!yes)
            return BPAUSE_NONE;
        close_menu();
        return ask == STR_ASK_RESTART ? BPAUSE_RESTART : BPAUSE_END;
    }
    if (pad_pressed(PSP_CTRL_SELECT) || pad_pressed(PSP_CTRL_CROSS)) {
        if (m.net) /* FUN_088620b8: the flag goes off; the menu closes when it comes back */
            m.want &= (uint8_t)~NETLOCK_FLAG_MENU;
        else
            close_menu();
        return BPAUSE_NONE;
    }
    if (m.rows <= 0)
        return BPAUSE_NONE;
    /* The port's mouse (mouse.h): a row's title moves the cursor (a click picks it, as
     * circle); a click on one of a row's choices picks that choice. Targets are
     * row * 16 + 0 for the title, + 1 + n for choice n. */
    int hit;
    bool clicked = mouse_click(&m, &hit);
    if (clicked || mouse_hover(&m, &hit)) {
        int row = hit / 16, opt = hit % 16 - 1;
        if (row < m.rows && row != m.cursor) {
            m.cursor = row;
            m.cursor_t = 0.0f;
            sound_se(SE_CURSOR, 1.0f);
        }
        Row *hr = row < m.rows ? &m.row[row] : NULL;
        if (clicked && hr && opt >= 0 && opt < hr->options && opt < 5 && opt != hr->choice && !hr->disabled &&
            !hr->option_disabled[opt])
            change_option(hr, opt - hr->choice);
    }
    int d = step_input(PSP_CTRL_UP, PSP_CTRL_DOWN, m.cursor, m.rows);
    if (d) { /* FUN_0883522c */
        m.cursor = (m.cursor + d + m.rows) % m.rows;
        m.cursor_t = 0.0f;
        sound_se(SE_CURSOR, 1.0f);
        return BPAUSE_NONE;
    }
    Row *r = &m.row[m.cursor];
    if (r->options > 0) {
        d = step_input(PSP_CTRL_LEFT, PSP_CTRL_RIGHT, r->choice, r->options);
        if (d && !r->disabled)
            change_option(r, d);
        return BPAUSE_NONE;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || r->disabled)
        return BPAUSE_NONE;
    int ask = r->type == BMENU_RESTART ? STR_ASK_RESTART
              : r->type == BMENU_END   ? STR_ASK_END
              : r->type == BMENU_QUIT  ? STR_ASK_QUIT
                                       : 0;
    if (ask) {
        sound_se(SE_DECIDE, 1.0f);
        m.ask = ask;
        ui_ask_open(&m.dlg, bd_string(ask), bd_string(STR_YES), bd_string(STR_NO), 1);
    }
    return BPAUSE_NONE;
}

int battle_pause_update(float dt, bool manual_watched)
{
    m.manual = manual_watched;
    m.pause_t += dt;
    m.open_t += dt;
    m.cursor_t += dt;
    for (int i = 0; i < m.rows; i++)
        m.row[i].choice_t += dt;
    if (m.net)
        m.info_t += dt;
    /* Network Play: START and SELECT set or clear this PC's flag (FUN_08863fc4 /
     * FUN_088620b8); a second press while the last one is on its way does nothing. */
    if (m.net && pad_pressed(PSP_CTRL_START)) {
        bool on = m.want & NETLOCK_FLAG_PAUSE;
        if (on == m.paused) {
            m.want ^= NETLOCK_FLAG_PAUSE;
            SDL_Log("[battle] network: %s asked", on ? "resume" : "pause");
        }
        return BPAUSE_NONE;
    }
    if (m.net && !m.open) {
        if (pad_pressed(PSP_CTRL_SELECT) && !(m.want & NETLOCK_FLAG_MENU)) {
            m.want |= NETLOCK_FLAG_MENU;
            SDL_Log("[battle] network: battle menu asked");
        }
        return BPAUSE_NONE;
    }
    /* START flips pause flag 0, with the menu open or not (FUN_08863fc4). */
    if (!m.net && pad_pressed(PSP_CTRL_START)) {
        m.paused = !m.paused;
        m.pause_t = 0.0f;
        sound_se(m.paused ? SE_START : SE_CANCEL, 1.0f); /* the window's 10 / 0xB */
        SDL_Log("[battle] %s", m.paused ? "paused" : "resumed");
        return BPAUSE_NONE;
    }
    if (!m.open) {
        if (pad_pressed(PSP_CTRL_SELECT))
            open_menu();
        return BPAUSE_NONE;
    }
    return menu_update();
}

void battle_pause_set_net(bool on)
{
    m.net = on;
    m.want = 0;
    m.info_state = 0;
    build_rows();
}

uint8_t battle_pause_net_flags(void)
{
    return m.net ? m.want : 0;
}

static float info_y(void);
static float info_alpha(void);

void battle_pause_net_frame(uint8_t own, uint8_t others)
{
    if (!m.net)
        return;
    bool paused = own & NETLOCK_FLAG_PAUSE; /* FUN_08863fc4's param_3: this port's flag */
    if (paused != m.paused) {
        m.paused = paused;
        m.pause_t = 0.0f;
        sound_se(m.paused ? SE_START : SE_CANCEL, 1.0f);
        SDL_Log("[battle] network: %s", m.paused ? "paused" : "resumed");
    }
    bool menu = own & NETLOCK_FLAG_MENU; /* FUN_088620b8 / FUN_088b003c(.., 2) */
    if (menu && !m.open)
        open_menu();
    else if (!menu && m.open)
        close_menu();
    /* FUN_08916a2c: another player's menu, else their pause, else hide */
    int text = others & NETLOCK_FLAG_MENU ? 2 : others & NETLOCK_FLAG_PAUSE ? 1 : 0;
    if (text && (text != m.info_text || m.info_state == 0 || m.info_state == 3)) {
        m.info_text = text;
        m.info_state = 1;
        m.info_t = 0.0f;
    } else if (!text && (m.info_state == 1 || m.info_state == 2)) {
        m.info_y0 = info_y();
        m.info_a0 = info_alpha();
        m.info_state = 3;
        m.info_t = 0.0f;
    }
}

/* ---- drawing ---- */

static Picture *bs(const char *name)
{
    char path[64];
    SDL_snprintf(path, sizeof path, "parts/bs/%s.gim", name);
    return picture_load(path);
}

static uint32_t white(float a)
{
    return (uint32_t)(SDL_clamp(a, 0.0f, 1.0f) * 255.0f) << 24 | 0xFFFFFF;
}

static float ease(float t, float duration) /* the CTimeValue tween, 0 to 1 */
{
    if (t >= duration)
        return 1.0f;
    return (1.0f + expf(-4.0f)) - expf(-4.0f * t / duration);
}

static void fill(int x, int y, int w, int h, uint32_t abgr)
{
    ui_fill(x, y, w, h, abgr);
}

/* An option cell (FUN_088343f0): 4 px ends from u 0 and 0x1C, the 0x18 px middle
 * from u 4 stretched between them. */
static void cell(Picture *p, int x, int y, int w, uint32_t color)
{
    if (!p)
        return;
    picture_draw_ex(p, x, y, 0, 4, 16, 0, 0, 4, 16, BLEND_ALPHA, color, 0, 0, 0, 0);
    picture_draw_ex(p, x + w - 4, y, 0, 4, 16, 0x1C, 0, 4, 16, BLEND_ALPHA, color, 0, 0, 0, 0);
    picture_draw_ex(p, x + 4, y, 0, w - 8, 16, 4, 0, 0x18, 16, BLEND_ALPHA, color, 0, 0, 0, 0);
}

static TextStyle menu_style(uint32_t color)
{
    return text_style(0, 6, 12, 12, 0, 0, color, 0);
}

static void option_rect(const Row *r, int i, int y, int *x, int *w)
{
    int cw = OPTIONS_W / r->options;
    *x = MENU_X + TITLE_W + cw * i;
    *w = cw;
    (void)y;
}

static int help_id(const Row *r)
{
    if (r->type == BMENU_CAMERA && r->disabled)
        return STR_NO_CAMERA;
    if (r->type == BMENU_REPLAY_CAMERA)
        return STR_NO_REPLAY;
    if (r->type == BMENU_RADAR_LEVEL && savedata_display_setting(BMENU_RADAR) == 2)
        return STR_NO_RADAR;
    if (r->type == BMENU_COUNTER)
        return STR_HELP_COUNTER;
    return STR_HELP + r->type;
}

static void draw_menu(void)
{
    float a = ease(m.open_t, FADE_OPEN);
    fill(0, 0, 480, 272, (uint32_t)(a * 0xC0) << 24); /* the +0x60 window: black, 0xC0 */
    Picture *title = bs("bs_menb0"), *option = bs("bs_menb1");
    Picture *title_hi = bs("bs_menl0"), *option_hi = bs("bs_menl1");
    Picture *badge = picture_load("parts/bf/bf_new00.gim");
    sceGuEnable(GU_TEXTURE_2D);
    for (int i = 0; i < m.rows; i++) {
        const Row *r = &m.row[i];
        int y = MENU_Y + ROW_PITCH * i;
        if (title)
            picture_draw_ex(title, MENU_X, y, 0, TITLE_W, ROW_H, 0, 0, TITLE_W, ROW_H, BLEND_ALPHA, white(a), 0, 0,
                            0, 0);
        mouse_target(&m, i * 16, MENU_X, y, TITLE_W, ROW_H);
        for (int o = 0; o < r->options && o < 15; o++) {
            int x, w;
            option_rect(r, o, y, &x, &w);
            mouse_target(&m, i * 16 + 1 + o, x, y, w, ROW_H);
            cell(option, x, y, w, r->option_disabled[o] ? 0xFF404040u : white(a));
        }
    }
    for (int i = 0; i < m.rows; i++) { /* the gray text */
        const Row *r = &m.row[i];
        int y = MENU_Y + ROW_PITCH * i;
        TextStyle st = menu_style(TEXT_GRAY);
        ui_text(bd_string(r->type + 2), &st, MENU_X + 3, y + 1, a);
        for (int o = 0; o < r->options; o++) {
            int x, w;
            option_rect(r, o, y, &x, &w);
            const char *s = option_string(r->type, o);
            TextStyle os = menu_style(r->option_disabled[o] ? 0xFF404040u : TEXT_GRAY);
            ui_text(s, &os, x + (w - ui_text_width(s, &os)) / 2 + 3, y + 1, a);
        }
    }
    /* the cursor's title (FUN_0883393c) and each row's choice (FUN_08834784), white */
    for (int i = 0; i < m.rows; i++) {
        const Row *r = &m.row[i];
        int y = MENU_Y + ROW_PITCH * i;
        TextStyle st = menu_style(0xFFFFFFFF);
        if (i == m.cursor) {
            float k = a * ease(m.cursor_t, FADE_CURSOR);
            if (title_hi)
                picture_draw_ex(title_hi, MENU_X, y, 0, TITLE_W, ROW_H, 0, 0, TITLE_W, ROW_H, BLEND_ALPHA, white(k),
                                0, 0, 0, 0);
            ui_text(bd_string(r->type + 2), &st, MENU_X + 3, y + 1, k);
        }
        if (r->options > 0) {
            float k = a * ease(r->choice_t, FADE_CURSOR);
            int x, w;
            option_rect(r, r->choice, y, &x, &w);
            cell(option_hi, x, y, w, white(k));
            const char *s = option_string(r->type, r->choice);
            ui_text(s, &st, x + (w - ui_text_width(s, &st)) / 2 + 3, y + 1, k);
        }
    }
    /* the shadow right of the titles, down the rows that have options; then a 50%
     * black cover on every disabled row */
    int with_options = 0;
    while (with_options < m.rows && m.row[with_options].options > 0)
        with_options++;
    fill(MENU_X + TITLE_W, MENU_Y, 3, ROW_PITCH * with_options, (uint32_t)(a * 0x40) << 24);
    for (int i = 0; i < m.rows; i++) {
        const Row *r = &m.row[i];
        if (!r->disabled)
            continue;
        int y = MENU_Y + ROW_PITCH * i;
        fill(MENU_X, y, TITLE_W, ROW_H, (uint32_t)(a * 0x80) << 24);
        for (int o = 0; o < r->options; o++) {
            int x, w;
            option_rect(r, o, y, &x, &w);
            fill(x, y, w, ROW_H, (uint32_t)(a * 0x80) << 24);
        }
    }
    sceGuEnable(GU_TEXTURE_2D);
    for (int i = 0; i < m.rows; i++)
        if (m.row[i].is_new && badge)
            picture_draw_ex(badge, MENU_X + 0x90, MENU_Y + ROW_PITCH * i + 2, 0, 0x18, 10, 0, 0, 0x18, 10,
                            BLEND_ALPHA, white(a), 0, 0, 0, 0);
    if (m.rows > 0)
        ui_help_draw(bd_string(help_id(&m.row[m.cursor])));
    if (m.ask)
        ui_ask_draw(&m.dlg);
}

/* The info window's tweens (FUN_0896b644 / FUN_0896b778): coming in, y from -1 to 0
 * (eased) and alpha 0 to 1 (straight) in 0.15 s; going out, y to 4 and alpha to 0 in
 * 0.25 s. */
static float info_y(void)
{
    if (m.info_state == 1)
        return -1.0f + ease(m.info_t, INFO_IN);
    if (m.info_state == 3)
        return m.info_y0 + (4.0f - m.info_y0) * ease(m.info_t, INFO_OUT);
    return 0.0f;
}

static float info_alpha(void)
{
    if (m.info_state == 1)
        return SDL_min(m.info_t / INFO_IN, 1.0f);
    if (m.info_state == 3)
        return m.info_a0 * (1.0f - SDL_min(m.info_t / INFO_OUT, 1.0f));
    return m.info_state == 2 ? 1.0f : 0.0f;
}

/* FUN_0896bab0: bs_tsu_winall (picture 0x3F) in three parts, 0x20 high: the 0x1C px
 * left end, the 4 px at u 0x1C stretched, the 0xE px right end from u 0x20; the window
 * is the text's width + 0x2A (at least 0xA0) around x 0xF0, at y 0x70 - 0x10; the text
 * (12 px, 0xFF80684C) at the text's centre + 0xE, 8 below the top. */
static void draw_net_info(void)
{
    if (m.info_state == 1 && m.info_t >= INFO_IN)
        m.info_state = 2;
    if (m.info_state == 3 && m.info_t >= INFO_OUT)
        m.info_state = 0;
    if (m.info_state == 0)
        return;
    const char *text = bd_string(m.info_text == 2 ? STR_NET_MENU : STR_NET_PAUSED);
    if (!text)
        return;
    TextStyle st = menu_style(INFO_TEXT);
    int tw = ui_text_width(text, &st);
    int w = SDL_max(tw + 0x2A, 0xA0);
    int x = INFO_X - w / 2;
    int y = (int)((float)(INFO_Y - 0x10) + info_y());
    float a = info_alpha();
    Picture *p = bs("bs_tsu_winall");
    sceGuEnable(GU_TEXTURE_2D);
    if (p) {
        uint32_t c = white(a);
        picture_draw_ex(p, x, y, 0, 0x1C, 0x20, 0, 0, 0x1C, 0x20, BLEND_ALPHA, c, 0, 0, 0, 0);
        picture_draw_ex(p, x + 0x1C, y, 0, w - 0x2A, 0x20, 0x1C, 0, 4, 0x20, BLEND_ALPHA, c, 0, 0, 0, 0);
        picture_draw_ex(p, x + 0x1C + w - 0x2A, y, 0, 0xE, 0x20, 0x20, 0, 0xE, 0x20, BLEND_ALPHA, c, 0, 0, 0, 0);
    }
    ui_text(text, &st, INFO_X - tw / 2 + 0xE, y + 8, a);
}

void battle_pause_draw(void)
{
    if (m.net)
        draw_net_info();
    if (!m.open && !m.paused)
        return;
    if (m.open)
        draw_menu();
    if (m.paused) {
        Picture *p = bs("bd_pause");
        sceGuEnable(GU_TEXTURE_2D);
        if (p)
            picture_draw(p, PAUSE_X, PAUSE_Y, 0, BLEND_ALPHA, white(ease(m.pause_t, FADE_PAUSE)), 0, 0);
    }
}
