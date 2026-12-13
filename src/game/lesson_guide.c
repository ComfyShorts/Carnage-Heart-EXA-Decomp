/* See lesson_guide.h. Hand-written from FUN_0893c16c, FUN_0895ea0c and the guide
 * draws of CBtnWnd (FUN_08897248), CTopMenuWndRoot's button (FUN_08899078) and
 * CMenuTitleWnd (FUN_089610ac). */
#include "lesson_guide.h"

#include <math.h>
#include <stddef.h>

#include "gamedata.h"
#include "picture.h"
#include "psp_shim.h"
#include "savedata.h"

#define GUIDE_TABLE 0x0047D5F8u /* 0x08c815f8: (group, item) words per entry */
#define GUIDE_ENTRIES 0xBE      /* op 0x2D takes 1..0xBE (FUN_088e6e30) */
#define BOB_TIME 0.4f           /* +0xf4 / +0x15c / +0x58c: 0x3ecccccd */

/* The first menu limit word of each group (FUN_0895e2fc .. FUN_0895e944). */
static const int k_group_word[GUIDE_GROUPS] = {0, 6, 0x13, 0x22, 0x30, 0x35, 0x5F, 0x67, 0x70};
/* The words the groups' item lists run to (the CLimitData builders' counts). */
static const int k_group_end[GUIDE_GROUPS] = {6, 0x13, 0x22, 0x30, 0x35, 0x5F, 0x67, 0x70, 0x83};

int lesson_guide_entry(void)
{
    return savedata_story_2b28();
}

bool lesson_guide_pair(int entry, int *group, int *item)
{
    if (entry < 0 || entry >= GUIDE_ENTRIES || !gamedata_available())
        return false;
    int g = (int)gamedata_word(GUIDE_TABLE + 8u * (uint32_t)entry, 0xFFFFFFFFu);
    int i = (int)gamedata_word(GUIDE_TABLE + 8u * (uint32_t)entry + 4u, 0xFFFFFFFFu);
    if (g == -1 || i == -1)
        return false;
    *group = g;
    *item = i;
    return true;
}

bool lesson_guide_item(int group, int item)
{
    int g, v;
    if (!lesson_guide_pair(lesson_guide_entry(), &g, &v))
        return false;
    bool on = false;
    /* the items on the way there: the hub's item for the group's screen, and the
     * screen's own item for its sub-screens */
    switch (g) {
    case 1: /* OKE Configuration */
        on = group == 0 && item == 1;
        break;
    case 2: /* Hardware: under OKE Configuration's item 1 */
        on = (group == 0 && item == 1) || (group == 1 && item == 1);
        break;
    case 3: /* Software: OKE Configuration's item 2 */
        on = (group == 0 && item == 1) || (group == 1 && item == 2);
        break;
    case 4: /* Team Formation */
        on = group == 0 && item == 2;
        break;
    case 5: /* Battle, and its screens by the item's range */
        on = group == 0 && item == 3;
        if (v >= 4 && v <= 12)
            on = on || (group == 5 && item == 0); /* Test Program */
        else if (v >= 13 && v <= 14)
            on = on || (group == 5 && item == 1); /* Mission */
        else if (v >= 15 && v <= 17)
            on = on || (group == 5 && item == 2); /* Battle Arena */
        else if (v >= 18 && v <= 41)
            on = on || (group == 5 && item == 3); /* Matchmaking */
        break;
    case 6: /* Shop */
        on = group == 0 && item == 4;
        break;
    case 7: /* System Menu */
        on = group == 0 && item == 5;
        break;
    default:
        break;
    }
    return on || (g == group && v == item);
}

bool lesson_guide_word(int word)
{
    if (word < 0)
        return false;
    for (int g = 0; g < GUIDE_GROUPS; g++)
        if (word >= k_group_word[g] && word < k_group_end[g])
            return lesson_guide_item(g, word - k_group_word[g]);
    return false;
}

bool lesson_guide_back(int screen, int arg)
{
    int k, v;
    if (!lesson_guide_pair(lesson_guide_entry(), &k, &v))
        return false;
    switch (screen) {
    case 1:
        return k != 0 || v != 0;
    case GUIDE_SCREEN_OKE_CONFIG:
        return !(k == 0 && v == 1) && k != 1 && k != 2 && k != 3;
    case GUIDE_SCREEN_CARD:
        return !(k == 1 && v == 0);
    case GUIDE_SCREEN_HARDWARE:
        return !(k == 1 && v == 1) && !(k == 2 && arg == -1) && !(k == 2 && arg == v);
    case GUIDE_SCREEN_SOFTWARE:
        return !(k == 1 && v == 2) && k != 3;
    case GUIDE_SCREEN_CUSTOMIZE:
        return !(k == 1 && (v == 3 || (v >= 8 && v <= 11)));
    case GUIDE_SCREEN_EMBLEM:
        return !(k == 1 && v == 4);
    case GUIDE_SCREEN_TEAM:
        return !(k == 0 && v == 2) && k != 4;
    case GUIDE_SCREEN_BATTLE:
        return !(k == 0 && v == 3) && k != 5;
    case GUIDE_SCREEN_TEST:
        return !(k == 5 && (v == 0 || (v >= 4 && v <= 12)));
    case GUIDE_SCREEN_MISSION:
        return !(k == 5 && (v == 1 || (v >= 13 && v <= 14)));
    case GUIDE_SCREEN_ARENA:
        return !(k == 5 && (v == 2 || (v >= 15 && v <= 17)));
    case GUIDE_SCREEN_MATCHMAKING:
        return !(k == 5 && (v == 3 || (v >= 18 && v <= 41)));
    case GUIDE_SCREEN_SHOP:
        return !(k == 0 && v == 4) && k != 6;
    case GUIDE_SCREEN_SYSTEM:
        return !(k == 0 && v == 5) && k != 7;
    default: /* 0: the hub */
        return false;
    }
}

int lesson_guide_bob(float from, float t)
{
    t = fmodf(t, BOB_TIME);
    if (t <= 0.0f) /* CTimeValue: the start value until time has run */
        return (int)from;
    /* CTimeValue's ease: from + (to - from) (1 + e^-4 - e^(-4 t / T)) */
    float v = from + (0.0f - from) * (1.0f + expf(-4.0f) - expf(-4.0f * t / BOB_TIME));
    int i = (int)v;
    return i < 0 ? 0 : i;
}

float lesson_guide_time(void)
{
    return (float)psp_display_frame_count() / 60.0f;
}

void lesson_guide_arrow(bool back, int x, int y, float alpha)
{
    static Picture *pic;
    static bool failed;
    if (!pic && !failed) {
        pic = picture_load("parts/bf/bf_u_arr0.gim");
        failed = !pic;
    }
    if (!pic)
        return;
    int w = picture_width(pic), h = picture_height(pic);
    uint32_t a = (uint32_t)(alpha * 255.0f) & 0xFF;
    if (back)
        picture_draw_rect(pic, x, y, 0, 0x25, 0, w - 0x25, h, BLEND_ALPHA, a << 24 | 0xFFFFFF, 0, 0);
    else
        picture_draw_rect(pic, x, y, 0, 0, 0, 0x25, h, BLEND_ALPHA, a << 24 | 0xFFFFFF, 0, 0);
}
