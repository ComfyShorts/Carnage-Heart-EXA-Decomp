/* The Chip Grid Library (a PC port mod feature, docs/mod-features/chip-grid-library.md):
 * its files and the note's line layout. Needs no game files. Checks:
 *   - Memory Capacity by the main program's width (4, 6, 10, 15 -> 16, 36, 100, 323);
 *   - a grid written as text reads back the same (number, name, date, source, the
 *     program's bytes, a note with blank lines and a line break at its end), also
 *     with Windows line ends;
 *   - adding, numbering, deleting and loading grids in a scratch folder;
 *   - the note's word wrap (a long word split, '\n' lines, the caret's empty line);
 *   - the tab for each capacity.
 *
 *   chexa-chiplib-test [-v] [scratch folder] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "chiplib.h"
#include "chiplib_screen.h"
#include "pgchip_edit.h"

static int failures, verbose;

/* cond is evaluated once: calls with side effects go in it safely */
#define CHECK(cond, ...)                \
    do {                                \
        int ok_ = (cond);               \
        if (!ok_) {                     \
            failures++;                 \
            printf("FAIL  ");           \
        } else if (verbose) {           \
            printf("ok    ");           \
        }                               \
        if (!ok_ || verbose) {          \
            printf(__VA_ARGS__);        \
            printf("\n");               \
        }                               \
    } while (0)

static void program(SoftwareDataBase *sw, int main_w, int subs)
{
    memset(sw, 0, sizeof *sw);
    sw->width[0] = main_w;
    sw->width[1] = sw->width[2] = subs;
    for (int i = 0; i < main_w * main_w; i++) { /* blank cells, then a few chips */
        sw->main[i].b[1] = 0x40;
        if (i % 3 == 0)
            sw->main[i].b[0] = (uint8_t)(1 + i % 0x30);
    }
    memcpy(sw->counter_name[0], "CNT-A", 5);
    pgchip_normalize(sw);
}

static void roundtrip(bool crlf)
{
    ChipLibEntry e = {0}, back;
    e.number = 42;
    snprintf(e.name, sizeof e.name, "Sniper loop: v2");
    snprintf(e.saved, sizeof e.saved, "2026-12-06 23:40");
    snprintf(e.source, sizeof e.source, "SAMPLE OKE");
    program(&e.sw, 10, 0);
    e.note = SDL_strdup("First line\n\nThird line: key: value\nprogram:\nnote:\n");
    char *text = chiplib_format(&e);
    if (crlf) { /* every "\n" as "\r\n", as a Windows editor may save it */
        size_t n = 0;
        for (char *p = text; *p; p++)
            n += *p == '\n';
        char *t = SDL_malloc(strlen(text) + n + 1), *o = t;
        for (char *p = text; *p; p++) {
            if (*p == '\n')
                *o++ = '\r';
            *o++ = *p;
        }
        *o = 0;
        SDL_free(text);
        text = t;
    }
    bool ok = chiplib_parse(text, &back);
    CHECK(ok, "%s: the text reads back", crlf ? "CRLF" : "LF");
    if (ok) {
        CHECK(back.number == 42 && !strcmp(back.name, e.name) && !strcmp(back.saved, e.saved) &&
                  !strcmp(back.source, e.source),
              "%s: number %d, name \"%s\", saved \"%s\", source \"%s\"", crlf ? "CRLF" : "LF", back.number, back.name,
              back.saved, back.source);
        CHECK(!memcmp(&back.sw, &e.sw, sizeof e.sw), "%s: the program's 0x%zx bytes are the same", crlf ? "CRLF" : "LF",
              sizeof e.sw);
        CHECK(!strcmp(back.note, e.note), "%s: the note is the same (\"%s\")", crlf ? "CRLF" : "LF", back.note);
        CHECK(back.capacity == 100, "%s: capacity %d (want 100)", crlf ? "CRLF" : "LF", back.capacity);
        chiplib_free_entry(&back);
    }
    SDL_free(text);
    chiplib_free_entry(&e);
    CHECK(!chiplib_parse("not a grid\n", &back), "a file that isn't a grid is refused");
}

static void files(const char *dir)
{
    chiplib_set_dir(dir);
    SDL_CreateDirectory(dir);
    char path[1100];
    for (int i = 1; i < 10; i++) { /* a clean folder */
        snprintf(path, sizeof path, "%s/grid-%04d.txt", dir, i);
        SDL_RemovePath(path);
    }
    CHECK(chiplib_load() == 0, "an empty folder has no grids");
    SoftwareDataBase a, b;
    program(&a, 6, 0);
    program(&b, 15, 7);
    int i1 = chiplib_add(&a, "One", "OKE A"), i2 = chiplib_add(&b, "Two", "OKE B");
    CHECK(i1 == 0 && i2 == 1 && chiplib_get(0)->number == 1 && chiplib_get(1)->number == 2,
          "two grids saved as #1 and #2");
    CHECK(chiplib_get(1)->capacity == 323, "the 15 x 15 + 7 + 7 grid is 323c (%d)", chiplib_get(1)->capacity);
    chiplib_set_note(0, "a note\nof two lines");
    CHECK(chiplib_write(0), "a note is written");
    CHECK(chiplib_remove(0), "#1 is deleted");
    snprintf(path, sizeof path, "%s/grid-0001.txt", dir);
    CHECK(!SDL_GetPathInfo(path, NULL), "#1's file is gone");
    int i3 = chiplib_add(&a, "Three", "OKE C");
    int n3 = i3 >= 0 ? chiplib_get(i3)->number : -1;
    CHECK(n3 == 3, "the next grid is #3 (%d), after the highest", n3);
    CHECK(chiplib_load() == 2, "loading the folder finds 2 grids");
    CHECK(chiplib_get(0)->number == 2 && chiplib_get(1)->number == 3 && !strcmp(chiplib_get(1)->name, "Three"),
          "in number order: #%d, #%d", chiplib_get(0)->number, chiplib_get(1)->number);
}

static void wrap(const char *text, int cols, const char *want)
{
    int s[32], l[32], n = chiplib_wrap(text, cols, s, l, 32);
    char got[256] = "";
    for (int i = 0; i < n; i++)
        snprintf(got + strlen(got), sizeof got - strlen(got), "%s[%.*s]", i ? " " : "", l[i], text + s[i]);
    CHECK(!strcmp(got, want), "wrap \"%s\" at %d: %s (want %s)", text, cols, got, want);
}

int main(int argc, char **argv)
{
    const char *dir = "chiplib-test-dir";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v"))
            verbose = 1;
        else
            dir = argv[i];
    }
    SoftwareDataBase sw;
    const int widths[5] = {4, 6, 10, 15, 7}, caps[5] = {16, 36, 100, 323, 0};
    for (int i = 0; i < 5; i++) {
        program(&sw, widths[i], widths[i] == 15 ? 7 : 0);
        CHECK(chiplib_capacity(&sw) == caps[i], "main %d x %d is %dc (got %d)", widths[i], widths[i], caps[i],
              chiplib_capacity(&sw));
    }
    roundtrip(false);
    roundtrip(true);
    files(dir);
    wrap("hello world", 5, "[hello] [world]");
    wrap("hello world", 8, "[hello] [world]");
    wrap("abcdefghij", 4, "[abcd] [efgh] [ij]");
    wrap("one\ntwo", 10, "[one] [two]");
    wrap("end\n", 10, "[end] []");
    wrap("", 10, "[]");
    CHECK(chiplib_tab_of_capacity(16) == 1 && chiplib_tab_of_capacity(323) == 4 && chiplib_tab_of_capacity(0) == 0,
          "tabs: 16c is 1, 323c is 4, anything else All");
    printf("%s: %d failure(s)\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
