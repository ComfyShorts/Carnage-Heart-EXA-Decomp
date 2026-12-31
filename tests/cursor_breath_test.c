/* chexa-cursor-breath-test [-v]
 *
 * The game's cursor breathing (a CCursorWnd's +0x114, FUN_0888f3d8 family) as
 * ui_breath_*: off or idle 1; once started (FUN_0888f474) a rise from 0.3 to 1, then a
 * loop of a 0.3 s fall and a 0.3 s rise between 0 and 1, read as min(1, v + 0.7); a bar
 * scales its alpha by it, a picture is tinted grey (0.5 + 0.5 v). Also the Damage
 * Settings box, which starts breathing when it opens, and the menus' chosen button
 * (ui_menu_breath): it breathes while the menu has the keys, a question's button
 * (ui_breath_at) and the cursors that are only drawn (ui_cursor_breath). Needs no disc. */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "damage_wnd.h"
#include "ui.h"

static int fails;
static bool verbose;

static void check(bool ok, const char *what, float v)
{
    if (!ok) {
        printf("FAIL %s (%.4f)\n", what, v);
        fails++;
    } else if (verbose) {
        printf("ok    %s (%.4f)\n", what, v);
    }
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            verbose = true;

    UiBreath b = {0};
    check(ui_breath_value(&b) == 1.0f, "idle is 1", ui_breath_value(&b));
    ui_breath_set(&b, true);
    check(ui_breath_value(&b) == 1.0f, "the start (0.3 + 0.7) is 1", ui_breath_value(&b));
    float lo = 2.0f, hi = 0.0f, t_lo = 0.0f;
    int first_dip = -1;
    for (int i = 1; i <= 120; i++) { /* 2 s at 60 fps */
        ui_breath_step(&b, 1.0f / 60.0f);
        float v = ui_breath_value(&b);
        if (v < 1.0f && first_dip < 0)
            first_dip = i;
        if (v < lo)
            lo = v, t_lo = (float)i / 60.0f;
        hi = v > hi ? v : hi;
    }
    check(lo > 0.699f && lo < 0.71f, "the lowest is 0.7", lo);
    check(hi == 1.0f, "the highest is 1", hi);
    check(first_dip >= 19 && first_dip <= 26, "it starts to dim after the 0.3 s rise and ~0.09 s of the fall",
          (float)first_dip);
    check(t_lo > 0.5f && t_lo < 2.0f, "the low is reached", t_lo);

    /* the period: two lows 0.6 s apart */
    UiBreath c = {0};
    ui_breath_set(&c, true);
    int lows[4], n = 0;
    float prev = 1.0f, prev2 = 1.0f;
    for (int i = 1; i <= 240 && n < 4; i++) {
        ui_breath_step(&c, 1.0f / 60.0f);
        float v = ui_breath_value(&c);
        if (prev < prev2 && prev <= v && prev < 0.75f)
            lows[n++] = i - 1;
        prev2 = prev, prev = v;
    }
    check(n >= 2 && lows[1] - lows[0] >= 35 && lows[1] - lows[0] <= 37, "one loop is 0.6 s (36 frames)",
          n >= 2 ? (float)(lows[1] - lows[0]) : -1.0f);

    ui_breath_set(&c, false);
    check(ui_breath_value(&c) == 1.0f, "off is 1", ui_breath_value(&c));
    ui_breath_step(&c, 0.2f);
    check(ui_breath_value(&c) == 1.0f, "and stays 1", ui_breath_value(&c));
    check(ui_breath_bar(&c, 0xFF3F3F3F) == 0xFF3F3F3F, "a steady bar keeps its colour", 0);
    check(ui_breath_tint(&c) == 0xFFFFFFFF, "a steady picture is white", 0);

    /* the low: bar alpha 0.7 of 0xFF, picture grey 0.85 */
    UiBreath d = {0};
    ui_breath_set(&d, true);
    float best = 2.0f;
    uint32_t bar = 0, tint = 0;
    for (int i = 0; i < 60; i++) {
        ui_breath_step(&d, 1.0f / 60.0f);
        if (ui_breath_value(&d) < best)
            best = ui_breath_value(&d), bar = ui_breath_bar(&d, 0xFF3F3F3F), tint = ui_breath_tint(&d);
    }
    check((bar >> 24) >= 0xB2 && (bar >> 24) <= 0xB4 && (bar & 0xFFFFFF) == 0x3F3F3F, "the bar dims to alpha 0xB2",
          (float)(bar >> 24));
    check((tint & 0xFF) >= 0xD8 && (tint & 0xFF) <= 0xDA && (tint >> 24) == 0xFF, "the picture greys to 0xD9",
          (float)(tint & 0xFF));

    /* Damage Settings: FUN_088b53a4 starts its box breathing on open */
    DamageWnd w;
    memset(&w, 0, sizeof w);
    bool on[DAMAGE_ROWS] = {true, true, true, true};
    damage_wnd_open(&w, 0, 0, on);
    float dlo = 2.0f;
    for (int i = 0; i < 60; i++) {
        ui_breath_step(&w.breath, 1.0f / 60.0f);
        float v = ui_breath_value(&w.breath);
        dlo = v < dlo ? v : dlo;
    }
    check(dlo < 0.71f, "the Damage Settings box breathes", dlo);

    /* A menu's chosen button: its own breathing from the open, not restarted by a cursor
     * move, steady while the menu is without the keys, then from the start again. */
    const float dt = 1.0f / 60.0f;
    for (int root = 0; root < 2; root++) {
        UiMenu m;
        if (root)
            ui_menu_init_root(&m, 0, 0);
        else
            ui_menu_init(&m, 0, 0, 19, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
        ui_menu_add(&m, "a", 0, 0, 0, 0);
        ui_menu_add(&m, "b", 1, 0, 0, 0);
        ui_menu_open(&m);
        UiBreath same;
        memset(&same, 0, sizeof same);
        ui_breath_set(&same, true);
        bool equal = true;
        float mlo = 2.0f;
        for (int i = 0; i < 100; i++) {
            if (i == 50) {
                m.cursor = 1;
                m.pulse_t = 0.0f;
            }
            ui_menu_update(&m, dt);
            ui_breath_step(&same, dt);
            float v = ui_menu_breath(&m);
            equal = equal && v == ui_breath_value(&same);
            mlo = v < mlo ? v : mlo;
        }
        check(equal && mlo < 0.71f, root ? "a root menu's button breathes" : "a menu's button breathes", mlo);
        UiMenu again = m;
        again.breath.t = 0.0f;
        ui_menu_keep(&again, &m);
        check(ui_menu_breath(&again) == ui_menu_breath(&m), "a rebuilt menu goes on", ui_menu_breath(&again));
        m.active = false;
        float alo = 2.0f;
        for (int i = 0; i < 60; i++) {
            float v = ui_menu_breath(&m);
            alo = v < alo ? v : alo;
            ui_menu_update(&m, dt);
        }
        if (root)
            check(alo < 0.71f, "a root menu's never stops", alo);
        else
            check(alo == 1.0f, "without the keys it is steady", alo);
        if (root)
            continue;
        m.active = true;
        ui_menu_update(&m, dt);
        ui_breath_set(&same, true);
        check(m.breath.phase == same.phase && m.breath.t == same.t && !m.breath.off,
              "with the keys back it starts again", m.breath.t);
    }

    /* ui_breath_at: the same curve from a time (questions, the page mark) */
    UiBreath e = {0};
    ui_breath_set(&e, true);
    float worst = 0.0f;
    for (int i = 1; i <= 170; i++) {
        ui_breath_step(&e, dt);
        float d1 = SDL_fabsf(ui_breath_value(&e) - ui_breath_at((float)i * dt));
        /* a phase's last frame may fall on either side of its end */
        float d2 = SDL_fabsf(ui_breath_value(&e) - ui_breath_at((float)(i - 1) * dt));
        d1 = d2 < d1 ? d2 : d1;
        worst = d1 > worst ? d1 : worst;
    }
    check(ui_breath_at(0.0f) == 1.0f && worst < 0.02f, "ui_breath_at follows the stepped breathing", worst);

    /* A question's button: from its opening; a cursor move doesn't restart it */
    UiAsk ask;
    ui_ask_open(&ask, "?", "Yes", "No", 1);
    for (int i = 0; i < 30; i++)
        ui_ask_update(&ask, dt);
    check(ask.pulse_t > 0.49f && ask.pulse_t < 0.51f && ui_breath_at(ask.pulse_t) < 1.0f,
          "a question's button breathes from its opening", ask.pulse_t);

    /* A drawn cursor: once a frame however often it is drawn, starts with the first
     * drawing, steady without the keys, and again from the start with them */
    int k1 = 0, k2 = 0;
    UiBreath want = {0};
    ui_breath_set(&want, true);
    bool follows = true;
    ui_clock_step(dt);
    ui_cursor_breath(&k1, true);
    for (int i = 0; i < 40; i++) {
        ui_clock_step(dt);
        ui_breath_step(&want, dt);
        ui_cursor_breath(&k1, true);
        follows = follows && ui_breath_value(ui_cursor_breath(&k1, true)) == ui_breath_value(&want);
        ui_cursor_breath(&k2, false);
    }
    check(follows && ui_breath_value(&want) < 1.0f, "a drawn cursor steps once a frame", ui_breath_value(&want));
    check(ui_cursor_bar(&k2, false, 0xFF3F3F3Fu) == 0xFF3F3F3Fu, "without the keys it is steady", 0);
    ui_clock_step(dt);
    const UiBreath *back = ui_cursor_breath(&k2, true);
    check(!back->off && back->phase == 2 && back->t == 0.0f, "with the keys it starts", back->t);
    ui_clock_step(dt);
    ui_clock_step(dt); /* a frame without it: its window was closed */
    back = ui_cursor_breath(&k1, true);
    check(back->phase == 2 && back->t == 0.0f, "shown again it starts again", back->t);

    printf("cursor_breath: %d failure(s)\n", fails);
    return fails ? 1 : 0;
}
