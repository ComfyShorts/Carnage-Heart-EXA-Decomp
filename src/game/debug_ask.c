/* See debug_ask.h. */
#include "debug_ask.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "psp_shim.h"
#include "font.h"
#include "ui.h"

void debug_ask(DebugAsk *q, const char *text, int start_no)
{
    *q = (DebugAsk){.up = true, .cursor = start_no, .text = text};
}

void debug_notice(DebugAsk *q, const char *text)
{
    *q = (DebugAsk){.up = true, .notice = true, .text = text};
}

int debug_ask_step(DebugAsk *q, const DebugPad *pad)
{
    if (!q->up)
        return q->result;
    if (!q->notice && (pad->pressed & (PSP_CTRL_LEFT | PSP_CTRL_RIGHT)))
        q->cursor ^= 1;
    if (pad->pressed & PSP_CTRL_CIRCLE)
        q->result = q->cursor ? 2 : 1;
    else if (pad->pressed & PSP_CTRL_CROSS)
        q->result = 3;
    if (q->result)
        q->up = false;
    return 0;
}

void debug_ask_draw(const DebugAsk *q, void (*print)(int x, int y, const char *s))
{
    if (!q->up)
        return;
    ui_fill(24, 80, 432, 112, 0xFF303030u);
    ui_fill(24, 80, 432, 1, 0xFFFFFFFFu);
    ui_fill(24, 191, 432, 1, 0xFFFFFFFFu);
    char line[64];
    int y = 96;
    const char *c = q->text ? q->text : "";
    bool wide = false;
    for (const unsigned char *u = (const unsigned char *)c; *u; u++)
        wide |= *u >= 0x80;
    if (wide) {
        /* WRITE's question is Japanese (Shift-JIS), which the debug font can't show:
         * the game's own font draws it (lines 18 apart). */
        TextStyle st = text_style_native(0, 0, 2, 0xFFFFFFFFu, 0);
        text_draw(c, &st, 40, 92, 0, NULL, NULL);
        c = "";
    }
    while (*c && y < 152) {
        size_t n = strcspn(c, "\n");
        if (n > 50)
            n = 50;
        snprintf(line, sizeof line, "%.*s", (int)n, c);
        print(40, y, line);
        y += 12;
        c += n;
        if (*c == '\n')
            c++;
    }
    print(40, 168, q->notice ? " [OK]" : q->cursor ? "  YES  [NO]" : " [YES]  NO");
}

void debug_make_folders(const char *path)
{
    char buf[1100];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *c = buf + 1; *c; c++)
        if (*c == '/' || *c == '\\') {
            char keep = *c;
            *c = 0;
            if (!SDL_GetPathInfo(buf, NULL))
                SDL_CreateDirectory(buf);
            *c = keep;
        }
}
