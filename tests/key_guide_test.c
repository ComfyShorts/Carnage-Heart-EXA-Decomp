/* The button guide's layout (key_guide.c, CKeyGuideWnd). Checks, without the game
 * files (every button 21 x 21 then):
 *   - the letters name the game's key types (FUN_08919c04), in both cases;
 *   - "#aRotate Camera  #h#jChange Menu" (CHardString 0xC2): the stick at (x, y),
 *     its text right after it 5 px lower, then Left and Right one after the other
 *     (each "#x" is a group of one), then their text;
 *   - "#2hj": a group of two, the last button first at the group's right, the first
 *     2/3 of a button to its left and 2 px higher (a tenth of 21);
 *   - "#!" greys the text.
 * Those are the PSP look (g_key_prompts = KEY_PROMPTS_PSP). Then the port's keyboard
 * and mouse prompts with the default bindings:
 *   - labels: circle "Z", select "RShift", the D-pad the four arrows, the stick "IJKL";
 *   - "#oOK#xBack": key caps side by side, a mouse picture after Z and X, the text
 *     3 px after its key; no mouse pictures with KEY_PROMPTS_KEYS, nor when the
 *     guide would run off the screen;
 *   - the English game's menus swap circle and cross: a guide's x and the text's
 *     "press the × button" are Z (bound to circle), "the ○ button to cancel" is X; held
 *     or battle buttons ("○ button to fire", Assign Button) aren't swapped;
 *   - help text: "directional\nbuttons"
 *     -> "arrow\nkeys", "L and R buttons" -> "Q and W keys", a lone × kept.
 *
 *   chexa-key-guide-test [-v] */
#include <stdio.h>
#include <string.h>

#include "key_guide.h"
#include "key_prompt.h"
#include "ui.h"

static int failures, verbose;

#define CHECK(cond, ...)                \
    do {                                \
        if (!(cond)) {                  \
            failures++;                 \
            printf("FAIL  ");           \
        } else if (verbose) {           \
            printf("ok    ");           \
        }                               \
        if (!(cond) || verbose) {       \
            printf(__VA_ARGS__);        \
            printf("\n");               \
        }                               \
    } while (0)

int main(int argc, char **argv)
{
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    CHECK(key_guide_type('o') == KEY_CIRCLE && key_guide_type('X') == KEY_CROSS, "o / X");
    CHECK(key_guide_type('a') == KEY_ANALOG && key_guide_type('h') == KEY_LEFT && key_guide_type('j') == KEY_RIGHT,
          "a h j");
    CHECK(key_guide_type('k') == KEY_UP && key_guide_type('g') == KEY_DOWN && key_guide_type('q') == -1, "k g q");

    g_key_prompts = KEY_PROMPTS_PSP;
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    KeyGuideItem it[16];
    const char *text = "#aRotate Camera\x81\x40#h#jChange Menu";
    int n = key_guide_layout(text, &st, 1, 0xCE, it, 16);
    CHECK(n == 5, "0xC2: %d items (stick, text, left, right, text)", n);
    if (n == 5) {
        char first[64];
        snprintf(first, sizeof first, "%.*s", it[1].len, it[1].text);
        int tw = ui_text_width(first, &st);
        CHECK(it[0].key == KEY_ANALOG && it[0].x == 1 && it[0].y == 0xCE, "stick at (%d, %d)", it[0].x, it[0].y);
        CHECK(it[1].key == -1 && it[1].x == 1 + 21 && it[1].y == 0xCE + 5 && !strcmp(first, "Rotate Camera\x81\x40"),
              "text at (%d, %d)", it[1].x, it[1].y);
        CHECK(it[2].key == KEY_LEFT && it[2].x == 1 + 21 + tw && it[2].y == 0xCE, "left at (%d, %d)", it[2].x, it[2].y);
        CHECK(it[3].key == KEY_RIGHT && it[3].x == 1 + 21 + tw + 21, "right at %d", it[3].x);
        CHECK(it[4].key == -1 && it[4].x == 1 + 21 + tw + 42 && it[4].len == 11, "Change Menu at %d", it[4].x);
    }

    n = key_guide_layout("#2hjBoth", &st, 0, 0, it, 16);
    CHECK(n == 3, "#2hj: %d items", n);
    if (n == 3) {
        int gw = 21 * 2 / 3 + 21;
        CHECK(it[0].key == KEY_RIGHT && it[0].x == gw - 21 && it[0].y == 0, "right first at (%d, %d)", it[0].x,
              it[0].y);
        CHECK(it[1].key == KEY_LEFT && it[1].x == gw - 21 - 14 && it[1].y == -2, "left at (%d, %d)", it[1].x,
              it[1].y);
        CHECK(it[2].x == gw, "text at %d", it[2].x);
    }

    n = key_guide_layout("#!oNo", &st, 0, 0, it, 16);
    CHECK(n == 2 && it[1].greyed && !it[0].greyed, "#! greys the text");

    /* ---- the port's keyboard and mouse prompts (default bindings) ---- */
    g_key_prompts = KEY_PROMPTS_MOUSE;
    char l[48];
    CHECK(key_prompt_label(KEY_CIRCLE, l, sizeof l) && !strcmp(l, "Z"), "circle label %s", l);
    CHECK(key_prompt_label(KEY_SELECT2, l, sizeof l) && !strcmp(l, "RShift"), "select label %s", l);
    CHECK(key_prompt_label(KEY_DPAD, l, sizeof l) && !strcmp(l, "\x81\xaa\x81\xab\x81\xa9\x81\xa8"), "d-pad arrows");
    CHECK(key_prompt_label(KEY_ANALOG, l, sizeof l) && !strcmp(l, "IJKL"), "stick label %s", l);
    CHECK(key_prompt_mouse(KEY_CIRCLE) == PROMPT_MOUSE_LEFT && key_prompt_mouse(KEY_CROSS) == PROMPT_MOUSE_RIGHT &&
              key_prompt_mouse(KEY_UP) == PROMPT_MOUSE_WHEEL && key_prompt_mouse(KEY_L) == PROMPT_MOUSE_NONE,
          "mouse: left, right, wheel, none");

    n = key_guide_layout("#oOK#xBack", &st, 1, 0xCE, it, 16);
    CHECK(n == 4 && it[0].pc && it[0].mouse && it[2].pc && it[2].mouse, "#oOK#xBack: %d items, caps + mouse", n);
    if (n == 4) {
        int ow = key_prompt_width(KEY_CIRCLE, true);
        CHECK(it[0].x == 1 && it[1].x == 1 + ow + 3, "OK text at %d (cap %d wide)", it[1].x, ow);
        CHECK(it[1].y == 0xCE + 5, "text height unchanged (%d)", it[1].y);
        CHECK(key_guide_width("#oOK#xBack", &st) == it[3].x - 1 + ui_text_width("Back", &st), "width agrees");
    }
    g_key_prompts = KEY_PROMPTS_KEYS;
    n = key_guide_layout("#oOK", &st, 1, 0xCE, it, 16);
    CHECK(n == 2 && it[0].pc && !it[0].mouse, "keys only: no mouse picture");
    g_key_prompts = KEY_PROMPTS_MOUSE;
    n = key_guide_layout("#oOK", &st, 470, 0xCE, it, 16);
    CHECK(n == 2 && it[0].pc && !it[0].mouse, "no mouse picture when it would run off the screen");
    n = key_guide_layout("#2kgMove", &st, 0, 0, it, 16);
    CHECK(n == 3 && it[0].mouse != it[1].mouse && it[1].x > it[0].x, "#2kg: side by side, one wheel");

    n = key_guide_layout("#k#gChange Team", &st, 0, 0, it, 16);
    CHECK(n == 3 && !it[0].mouse && it[1].mouse, "#k#g: one wheel, after Down");

    /* the English game's menus: x confirms (the key bound to circle), o goes back */
    const char *t = key_prompt_text("Press the \x81\x9b button to cancel.");
    CHECK(!strcmp(t, "Press the X key to cancel."), "help: %s", t);
    t = key_prompt_text("Go ahead and press the \x81\x7e button.");
    CHECK(!strcmp(t, "Go ahead and press the Z key."), "help: %s", t);
    t = key_prompt_text("Press the \x81\x9b button to fire.");
    CHECK(!strcmp(t, "Press the Z key to fire."), "battle: not swapped: %s", t);
    t = key_prompt_text_raw("\x81\x9b button");
    CHECK(!strcmp(t, "Z key"), "Assign Button: not swapped: %s", t);
    n = key_guide_layout("#xPaste", &st, 1, 0xCE, it, 16);
    CHECK(n == 2 && it[0].pc && it[0].mouse, "#xPaste: a key cap with a mouse picture");
    {
        char lab[48];
        CHECK(key_prompt_label(key_prompt_menu(KEY_CROSS), lab, sizeof lab) && !strcmp(lab, "Z") &&
                  key_prompt_mouse(key_prompt_menu(KEY_CROSS)) == PROMPT_MOUSE_LEFT,
              "a guide's x is Z and a left click");
    }
    t = key_prompt_text("Move the point using the\ndirectional buttons.");
    CHECK(!strcmp(t, "Move the point using the\narrow keys."), "help: %s", t);
    t = key_prompt_text("Use the directional\nbuttons.");
    CHECK(!strcmp(t, "Use the arrow\nkeys."), "help: %s", t);
    t = key_prompt_text("Rotate the OKE using the L and R buttons.");
    CHECK(!strcmp(t, "Rotate the OKE using the Q and W keys."), "help: %s", t);
    t = key_prompt_text("Keep the \x81\x7e button held down; 2 \x81\x7e 3");
    CHECK(!strcmp(t, "Keep the X key held down; 2 \x81\x7e 3"), "help: lone x kept: %s", t);
    t = key_prompt_text("Press the SELECT button to");
    CHECK(!strcmp(t, "Press the RShift key to"), "help: %s", t);
    t = key_prompt_text("Press \x81\xa2 to switch. Use the right and left buttons |or the L or R button.");
    CHECK(!strcmp(t, "Press S to switch. Use the \x81\xa8 and \x81\xa9 keys |or the Q or W key."), "help: %s", t);
    t = key_prompt_text("When the Analog stick\nis tilted");
    CHECK(!strcmp(t, "When the Analog stick\n (IJKL)is tilted") || !strcmp(t, "When the Analog stick (IJKL)\nis tilted"),
          "help: %s", t);
    const char *same = "ALL buttons";
    CHECK(key_prompt_text(same) == same, "no match inside a word");
    g_key_prompts = KEY_PROMPTS_PSP;
    same = "Press the \x81\x9b button";
    CHECK(key_prompt_text(same) == same, "PSP: text unchanged");

    printf("%s\n", failures ? "FAILED" : "all ok");
    return failures != 0;
}
