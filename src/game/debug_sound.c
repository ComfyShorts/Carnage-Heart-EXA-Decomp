/* See debug_sound.h. Hand-written from the three updates named there.
 *
 * All three share one layout and the same buttons. The text is the debug print at
 * x 0x1E: the master volume (percent) at y 10, a header at y 0x1E, then 20 rows from
 * y 0x28, 10 px apart, with "*" at x 10 on the cursor's row. The window shows ids
 * top+1 .. top+20 (BGM, SE) or top .. top+19 (VOICE) of a fixed count (0x36 BGM rows,
 * 0xF2 SE rows, 0x1D voice files).
 *   up / down (repeat): the cursor, scrolling at the ends; the first press at the top
 *     or the bottom wraps to the other end
 *   L / R (repeat): 20 rows up / down
 *   left / right (repeat): the master volume -/+ 0.01, wrapping 0 <-> 1 on a first press
 *   circle: play the id (BGM: FUN_0888c648(id, 0, 1); SE: FUN_08b36b6c at 1.0; VOICE:
 *     FUN_08b3761c with the file's path)
 *   square: stop (BGM and VOICE fade out in 0.2 s; SE: every effect, FUN_08b27a60)
 *   cross: the master volume back to 1, stop, end
 *   select: BGM / SE reload their table (sound/sound_bgm_tbl.bin, sound_se_tbl.bin)
 *   triangle (SE only): changes something of the playing effect (FUN_08b280b0 with 0.25
 *     or 0; which setting wasn't read): not ported
 * SE TEST also opens banks 1 and 2 when it starts and closes them when it ends.
 *
 * The game's master volumes are CSoundDriver's own (CSound +0x4194, its methods
 * +0x58..+0x8C). The port has only its category volumes, so it uses those (music,
 * effects, voice) and puts back on cross the value it had on open (the game puts 1,
 * the value its master volumes always have outside this tool: an assumption). */
#include "debug_sound.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "music.h"
#include "psp_shim.h"
#include "sound.h"
#include "voice.h"

#define S(a) ((a) - 0x08804000u)

/* The texts (the EBOOT's): per tool its volume line, header, header words, row line. */
#define STR_STAR S(0x08c379b4u)
#define BGM_VOL S(0x08c37a08u)
#define BGM_HEAD S(0x08c37a1cu)
#define BGM_ROW S(0x08c37a50u)
#define BGM_CUSTOM S(0x08c37a4cu)
#define SE_VOL S(0x08c3794cu)
#define SE_HEAD S(0x08c3795cu)
#define SE_ROWF S(0x08c379b8u)
#define SE_BANKS S(0x08c8b630u) /* 3 pointers: the banks' names */
#define VOICE_VOL S(0x08c37a7cu)
#define VOICE_HEAD S(0x08c37a90u)
#define VOICE_ROWF S(0x08c37ab4u)
#define VOICE_FILES S(0x08c8b63cu) /* 0x1D pointers: "voice/<who>/<id>.at3" */
static const uint32_t k_words[] = {
    S(0x08c37980u), S(0x08c37a30u), S(0x08c37a38u), S(0x08c37a3cu),            /* BGM 0-3 */
    S(0x08c37984u), S(0x08c37988u), S(0x08c3798cu), S(0x08c37998u), S(0x08c3799cu), /* SE 4-8 */
    S(0x08c379a0u), S(0x08c379a4u), S(0x08c379acu),                             /* SE 9-11 */
    S(0x08c37aa0u), S(0x08c37aa8u),                                             /* VOICE 12-13 */
    S(0x08c379e0u), S(0x08c379e4u), S(0x08c379e8u), S(0x08c379ecu),             /* F, L, ON, blank */
};
#define W(i) gamedata_string(k_words[i])

#define ROWS 20
#define LINES (2 + ROWS)

static struct {
    int kind;
    int id;        /* +0x18 */
    int count;     /* +0x1C */
    int top, row;  /* +0x20, +0x24 */
    float volume_on_open;
    char line[LINES][128];
} g;

static const int k_counts[3] = {0x36, 0xF2, 0x1D};

/* The game's format strings are read from the EBOOT; each is checked to hold the
 * conversions this code passes (d = int, s = string, f = double) before use. */
static bool format_is(const char *fmt, const char *types)
{
    if (!fmt || !*fmt)
        return false;
    for (const char *p = fmt; *p; p++) {
        if (*p != '%')
            continue;
        p++;
        if (*p == '%')
            continue;
        while (*p && strchr("-+ #0123456789.", *p))
            p++;
        char t = *p == 'd' ? 'd' : *p == 's' ? 's' : *p == 'f' ? 'f' : '?';
        if (t != *types++ || t == '?')
            return false;
        if (!*p)
            return false;
    }
    return *types == 0;
}

static int cat_of(int kind) { return kind == DEBUG_SOUND_BGM ? SOUND_CAT_MUSIC : kind == DEBUG_SOUND_SE ? SOUND_CAT_SE : SOUND_CAT_VOICE; }

static float volume_get(void) { return sound_category_volume(cat_of(g.kind)); }

static void volume_set(float v)
{
    if (g.kind == DEBUG_SOUND_SE) {
        for (int c = SOUND_CAT_SE; c < SOUND_CATS; c++)
            sound_set_category_volume(c, v);
    } else {
        sound_set_category_volume(cat_of(g.kind), v);
    }
}

static const char *voice_file(int i)
{
    if (i < 0 || i >= k_counts[DEBUG_SOUND_VOICE])
        return "";
    uint32_t p = gamedata_word(VOICE_FILES + 4u * (uint32_t)i, 0);
    return p ? gamedata_string(p) : "";
}

void debug_sound_open(int kind)
{
    memset(&g, 0, sizeof g);
    g.kind = kind < 0 || kind > 2 ? 0 : kind;
    g.count = k_counts[g.kind];
    g.id = g.kind == DEBUG_SOUND_VOICE ? 0 : 1;
    g.volume_on_open = volume_get();
    if (g.kind == DEBUG_SOUND_SE) { /* state 0: FUN_08b26998 for banks 1 and 2 */
        sound_bank_open(SE_BANK_BATTLE);
        sound_bank_open(SE_BANK_ADV);
    }
}

static int round_pct(float v)
{
    float f = v * 100.0f;
    return (int)(f >= 0.0f ? f + 0.5f : f - 0.5f);
}

/* The text of this frame (the game draws it before reading the buttons). */
static void build(void)
{
    for (int i = 0; i < LINES; i++)
        g.line[i][0] = 0;
    int pct = round_pct(volume_get());
    const char *f;
    switch (g.kind) {
    case DEBUG_SOUND_BGM:
        if (format_is(f = gamedata_string(BGM_VOL), "d"))
            snprintf(g.line[0], sizeof g.line[0], f, pct);
        if (format_is(f = gamedata_string(BGM_HEAD), "ssss"))
            snprintf(g.line[1], sizeof g.line[1], f, W(0), W(1), W(2), W(3));
        for (int i = 0; i < ROWS; i++) {
            int id = g.top + i + 1;
            const char *title = NULL;
            int file = -1, vol = 0;
            if (!music_row(id, &title, &file, &vol))
                continue;
            char name[0x21], custom[16] = "";
            snprintf(name, sizeof name, "%.32s", title);
            if (file >= 0 && format_is(f = gamedata_string(BGM_CUSTOM), "d"))
                snprintf(custom, sizeof custom, f, file);
            if (format_is(f = gamedata_string(BGM_ROW), "dsds"))
                snprintf(g.line[2 + i], sizeof g.line[0], f, id, name, vol, custom);
        }
        break;
    case DEBUG_SOUND_SE:
        if (format_is(f = gamedata_string(SE_VOL), "d"))
            snprintf(g.line[0], sizeof g.line[0], f, pct);
        if (format_is(f = gamedata_string(SE_HEAD), "sssssssss"))
            snprintf(g.line[1], sizeof g.line[1], f, W(0), W(4), W(5), W(6), W(7), W(8), W(9), W(10), W(11));
        for (int i = 0; i < ROWS; i++) {
            int id = g.top + i + 1;
            const uint8_t *r = sound_se_row(id);
            if (!r)
                continue;
            int bank = (int16_t)(r[0x10] | r[0x11] << 8), program = (int16_t)(r[0x12] | r[0x13] << 8);
            int guard = (int16_t)(r[0x32] | r[0x33] << 8), delay = (int16_t)(r[0x36] | r[0x37] << 8);
            float a, b;
            memcpy(&a, r + 0x28, 4);
            memcpy(&b, r + 0x2C, 4);
            uint32_t bp = bank >= 0 && bank < 3 ? gamedata_word(SE_BANKS + 4u * (uint32_t)bank, 0) : 0;
            if (format_is(f = gamedata_string(SE_ROWF), "dsdffssdd"))
                snprintf(g.line[2 + i], sizeof g.line[0], f, id, bp ? gamedata_string(bp) : "", program,
                         (double)a, (double)b, r[0x30] ? W(15) : W(14), r[0x31] ? W(16) : W(17), guard, delay);
        }
        break;
    default:
        if (format_is(f = gamedata_string(VOICE_VOL), "d"))
            snprintf(g.line[0], sizeof g.line[0], f, pct);
        if (format_is(f = gamedata_string(VOICE_HEAD), "sss"))
            snprintf(g.line[1], sizeof g.line[1], f, W(5), W(12), W(13));
        for (int i = 0; i < ROWS; i++) {
            int id = g.top + i;
            const char *path = voice_file(id);
            if (format_is(f = gamedata_string(VOICE_ROWF), "dsd"))
                snprintf(g.line[2 + i], sizeof g.line[0], f, id, path, round_pct(voice_volume(path)));
        }
        break;
    }
}

static void stop(void)
{
    switch (g.kind) {
    case DEBUG_SOUND_BGM:
        music_set_fade(0.2f); /* FUN_0888c7cc(0.2): BGM stop with a 0.2 s fade */
        music_stop();
        break;
    case DEBUG_SOUND_SE:
        sound_se_stop_all();
        break;
    default:
        voice_stop(); /* FUN_08b37828(0.2) (the port's voice stops at once) */
        break;
    }
}

bool debug_sound_step(const DebugPad *pad)
{
    g.id = g.top + g.row + (g.kind == DEBUG_SOUND_VOICE ? 0 : 1);
    build();
    unsigned rep = pad->repeat, trig = pad->trigger, press = pad->pressed;

    /* left / right: the master volume */
    if (rep & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
        float v = volume_get();
        if (rep & PSP_CTRL_LEFT) {
            v -= 0.01f;
            if (v < 0.0f)
                v = (trig & PSP_CTRL_LEFT) ? 1.0f : 0.0f;
        }
        if (rep & PSP_CTRL_RIGHT) {
            v += 0.01f;
            if (v > 1.0f)
                v = (trig & PSP_CTRL_RIGHT) ? 0.0f : 1.0f;
        }
        volume_set(v);
    }
    /* up / down */
    if ((rep & PSP_CTRL_UP) && --g.row < 0) {
        g.row = 0;
        if (--g.top < 0) {
            g.top = 0;
            if (trig & PSP_CTRL_UP) {
                g.top = g.count - ROWS;
                g.row = ROWS - 1;
            }
        }
    }
    if ((rep & PSP_CTRL_DOWN) && ++g.row > ROWS - 1) {
        g.row = ROWS - 1;
        if (++g.top > g.count - ROWS) {
            g.top = g.count - ROWS;
            if (trig & PSP_CTRL_DOWN)
                g.top = g.row = 0;
        }
    }
    /* L / R: a page */
    if ((rep & PSP_CTRL_LTRIGGER) && (g.top -= ROWS) < 0)
        g.top = g.row = 0;
    if ((rep & PSP_CTRL_RTRIGGER) && (g.top += ROWS) > g.count - ROWS) {
        g.top = g.count - ROWS;
        g.row = ROWS - 1;
    }
    if (press & PSP_CTRL_CIRCLE) {
        switch (g.kind) {
        case DEBUG_SOUND_BGM:
            music_play(g.id, MUSIC_TITLE, true);
            break;
        case DEBUG_SOUND_SE:
            sound_se(g.id, 1.0f);
            break;
        default:
            voice_play(voice_file(g.id));
            break;
        }
        SDL_Log("[debug] %s TEST: play %d", g.kind == 0 ? "BGM" : g.kind == 1 ? "SE" : "VOICE", g.id);
    }
    if (press & PSP_CTRL_SQUARE)
        stop();
    if ((press & PSP_CTRL_TRIANGLE) && g.kind == DEBUG_SOUND_SE)
        SDL_Log("[debug] SE TEST: triangle (FUN_08b280b0 on the playing effect) isn't ported");
    if (press & PSP_CTRL_CROSS) {
        volume_set(g.volume_on_open);
        stop();
        if (g.kind == DEBUG_SOUND_SE) { /* state 1: the banks released */
            sound_bank_close(SE_BANK_BATTLE);
            sound_bank_close(SE_BANK_ADV);
        }
        return false;
    }
    if (press & PSP_CTRL_SELECT)
        SDL_Log("[debug] %s TEST: select reloads the table in the game; the port's is already loaded",
                g.kind == 0 ? "BGM" : "SE");
    return true;
}

void debug_sound_draw(void (*print)(int x, int y, const char *s))
{
    print(0x1E, 10, g.line[0]);
    print(0x1E, 0x1E, g.line[1]);
    print(10, g.row * 10 + 0x28, gamedata_string(STR_STAR));
    for (int i = 0; i < ROWS; i++)
        print(0x1E, 0x28 + 10 * i, g.line[2 + i]);
}

int debug_sound_top(void) { return g.top; }
int debug_sound_row(void) { return g.row; }
int debug_sound_id(void) { return g.top + g.row + (g.kind == DEBUG_SOUND_VOICE ? 0 : 1); }
int debug_sound_count(void) { return g.count; }
float debug_sound_volume(void) { return volume_get(); }
const char *debug_sound_line(int i) { return i >= 0 && i < LINES ? g.line[i] : NULL; }
