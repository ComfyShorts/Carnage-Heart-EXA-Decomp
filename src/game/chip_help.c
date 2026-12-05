/* The sentence the help line shows for a program chip, built from its settings:
 * CSoftDesignMngr's MakePgChipHelp (FUN_08a96f9c). Hand-written from the export.
 *
 * Each chip type has a format in CSoftString (0x1B8 "Nothing will happen." on to
 * 0x230), filled with the chip's numbers (FUN_08a8da14: plain digits; FUN_08a8db18:
 * hundredths with one or two decimals) and with texts picked by its bytes from the
 * same CSoftString lists the parameter windows show (the small getters
 * FUN_08aa16f0..FUN_08aa2cd0, each a table of CSoftString ids), the counters' names
 * (FUN_089fb5c8) and the OKE types (COkeName, FUN_089f3620).
 *
 * The caller (FUN_08a95424) builds it in Edit Chips (mode 3) for the chip under the
 * cursor and in the parameter modes (0x13-0x19, 0x34) for the chip being edited;
 * Move and Rotate add a third line ("Specify the travel distance to 0 ...") only in
 * the parameter modes. The formats, lists and names are read from the EBOOT. */
#include "chip_help.h"

#include <stdio.h>
#include <string.h>

#include "gamedata.h"

#define ADDR(a) ((a) - 0x08804000u)
#define T_SOFT_STRING 0x00486BA0u /* CSoftString */
#define SOFT_STRINGS 0x2A3
#define T_ABILITY ADDR(0x08C7B3B0u)      /* CEquipmentName: weapon abilities */
#define T_OKE_TYPE ADDR(0x08C8508Cu)     /* COkeName: Two Legged, ... (6) */
#define T_COUNTER_DEFAULT ADDR(0x08C850DCu) /* FUN_089fb034: CNT_A .. CNT_H */
#define T_COUNTER_OTHER ADDR(0x08C850FCu)   /* .. and COUNT past them */

/* The getters' tables (CSoftString ids), by their addresses, and their sizes. */
enum {
    L_DIR = 0x08C352D0,       /* FUN_08aa1808, 10 */
    L_FIGHT = 0x08C352F8,     /* FUN_08aa1894, 4 */
    L_DEFENSE = 0x08C35308,   /* FUN_08aa1920, 2 */
    L_SPECIAL = 0x08C35310,   /* FUN_08aa19ac, 3 */
    L_SHOOT = 0x08C35348,     /* FUN_08aa1b50, 3 */
    L_ALTITUDE = 0x08C35354,  /* FUN_08aa1bdc, 3 */
    L_BRANCH = 0x08C35370,    /* FUN_08aa1cf4, 3 */
    L_UNIT = 0x08C3537C,      /* FUN_08aa1d80, 4 */
    L_SHOT = 0x08C3538C,      /* FUN_08aa1e0c, 12 */
    L_STATUS = 0x08C353BC,    /* FUN_08aa1e98, 3 */
    L_ACTION = 0x08C353C8,    /* FUN_08aa1f24, 21 */
    L_TARGET_ACT = 0x08C3541C, /* FUN_08aa1fb0, 12 */
    L_PRIORITY = 0x08C3544C,  /* FUN_08aa203c, 3 */
    L_BASE_TIME = 0x08C35458, /* FUN_08aa20c8, 2 */
    L_SITE = 0x08C35460,      /* FUN_08aa2154, 2 */
    L_AUTO_TURN = 0x08C35470, /* FUN_08aa226c, 2 */
    L_AIM = 0x08C35478,       /* FUN_08aa22f8, 6 */
    L_OBSTACLE = 0x08C35490,  /* FUN_08aa2384, 4 */
    L_INPUT = 0x08C354A0,     /* FUN_08aa2410, 44 */
    L_CANCEL = 0x08C3563C,    /* FUN_08aa2758, 4 */
    L_VIEW = 0x08C3564C,      /* FUN_08aa27e4, 8 */
    L_VIEW_DIST = 0x08C3566C, /* FUN_08aa2870, 3 */
    L_BUTTON_IF = 0x08C356A0, /* FUN_08aa2988, 5 */
    L_AXIS = 0x08C356B4,      /* FUN_08aa2a14, 2 */
    L_SIGHT = 0x08C356BC,     /* FUN_08aa2aa0, 7 */
    L_SIGHT_SHOOT = 0x08C356D8, /* FUN_08aa2b2c, 6 */
    L_ORIGIN = 0x08C356F0,    /* FUN_08aa2bb8, 6 */
    L_ALERT_SHOW = 0x08C356F8, /* FUN_08aa2c44, 6 */
    L_ALERT_SOUND = 0x08C35710, /* FUN_08aa2cd0, 6 */
};

static const char *ptr_string(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

/* CSoftString::GetString (FUN_08aa14f8). */
static const char *sstr(int id)
{
    const char *s = id >= 0 && id < SOFT_STRINGS ? ptr_string(T_SOFT_STRING, id) : NULL;
    return s ? s : "";
}

/* A getter: the list's CSoftString id for `i`, its text. */
static const char *pick(uint32_t list, int i, int n)
{
    if (i < 0 || i >= n)
        return "";
    return sstr((int)gamedata_word(ADDR(list) + 4u * (uint32_t)i, 0));
}

static const char *oke_type(int i)
{
    const char *s = i >= 0 && i < 6 ? ptr_string(T_OKE_TYPE, i) : NULL;
    return s ? s : "";
}

/* FUN_08aa15a8: an OKE type, 5 "All" (0x178), 6 the last type. */
static const char *oke_type_or_all(int i)
{
    if (i < 0 || i > 6)
        return sstr(1);
    return i == 5 ? sstr(0x178) : oke_type(i == 6 ? 5 : i);
}

/* FUN_08aa1644: a weapon ability, then two of the list's own. */
static const char *ability(int i)
{
    if (i < 0 || i > 0x10)
        return sstr(1);
    if (i >= 15)
        return sstr(0x179 + i - 15);
    const char *s = ptr_string(T_ABILITY, i);
    return s ? s : "";
}

/* FUN_089fb5c8: the counter's own name, five characters at most, else the default. */
static void counter(const SoftwareDataBase *sw, int i, char out[8])
{
    out[0] = 0;
    if (sw && i >= 0 && i < 8 && sw->counter_name[i][0]) {
        memcpy(out, sw->counter_name[i], 5);
        out[5] = 0;
        return;
    }
    const char *d = i >= 0 && i < 8 ? ptr_string(T_COUNTER_DEFAULT, i) : ptr_string(T_COUNTER_OTHER, 0);
    snprintf(out, 8, "%s", d ? d : "");
}

/* FUN_08a8da14: the digits, a minus first. */
static void num(int v, char out[16])
{
    snprintf(out, 16, "%d", v);
}

/* FUN_08a8db18: hundredths: the whole part, then "." and one or two decimals. */
static void hundredths(int v, char out[16])
{
    int a = v < 0 ? -v : v;
    if (a % 100 == 0)
        snprintf(out, 16, "%s%d", v < 0 ? "-" : "", a / 100);
    else if (a % 10 == 0)
        snprintf(out, 16, "%s%d.%d", v < 0 ? "-" : "", a / 100, a / 10 % 10);
    else
        snprintf(out, 16, "%s%d.%02d", v < 0 ? "-" : "", a / 100, a % 100);
}

static int s16(const uint8_t *b) { return (int16_t)(b[0] | b[1] << 8); }
static int u16(const uint8_t *b) { return b[0] | b[1] << 8; }
static int s32(const uint8_t *b) { return (int)(uint32_t)(b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24); }

/* The counter operations' formats with three places (dest, dest, source); the rest
 * take two (dest, source). */
static bool three_places(int op)
{
    switch (op) {
    case 1: case 2: case 3: case 4: case 6: case 8: case 9: case 0x10: case 0x11: case 0x12:
        return true;
    default:
        return false;
    }
}

bool chip_help_text(const PgChipCommand *c, bool edit, const SoftwareDataBase *sw, char *out, size_t n)
{
    if (!out || n < 2)
        return false;
    out[0] = 0;
    if (!c)
        return false;
    const uint8_t *b = c->b;
    char n1[16], n2[16], c1[8], c2[8];
    switch (b[0] & 0x3F) {
    case 0x01: snprintf(out, n, sstr(0x1B8), ""); break;
    case 0x02: num(b[2], n1); snprintf(out, n, sstr(0x1B9), n1); break;
    case 0x03: snprintf(out, n, sstr(0x1BA), ""); break;
    case 0x04: num(b[2] + 1, n1); snprintf(out, n, sstr(0x1DA), n1); break;
    case 0x05:
        counter(sw, b[2], c1);
        snprintf(out, n, sstr(0x1E6), pick(L_INPUT, b[3], 44), c1);
        break;
    case 0x06: {
        int op = b[7];
        const char *src, *f;
        counter(sw, b[6] & 0xF, c1);
        if ((b[6] & 0xF0) == 0x80) {
            int v = s32(b + 2);
            f = sstr((v < 0 ? 0x21E : 0x20B) + op);
            hundredths(v, n1);
            src = n1;
        } else {
            f = sstr(0x1F8 + op);
            counter(sw, b[6] >> 4, c2);
            src = c2;
        }
        if (op >= 0x13)
            break;
        if (three_places(op))
            snprintf(out, n, f, c1, c1, src);
        else
            snprintf(out, n, f, c1, src);
        break;
    }
    case 0x07: case 0x08:
        num(b[3] + 1, n1);
        counter(sw, b[2], c1);
        snprintf(out, n, sstr((b[0] & 0x3F) == 0x07 ? 0x1EB : 0x1EC), c1, n1);
        break;
    case 0x09: snprintf(out, n, sstr(0x1EF), ""); break;
    case 0x0A: {
        int u = b[4];
        num(u16(b + 2), n2);
        if (u == 0)
            snprintf(out, n, sstr(0x1D1), pick(L_BRANCH, b[5], 3), n2);
        else if (u < 6) {
            num(u, n1);
            snprintf(out, n, sstr(0x1CF), n1, pick(L_BRANCH, b[5], 3), n2);
        } else if (u < 10) {
            num(u - 5, n1);
            snprintf(out, n, sstr(0x1D0), n1, pick(L_BRANCH, b[5], 3), n2);
        }
        break;
    }
    case 0x0B: snprintf(out, n, sstr(0x1D2), ""); break;
    case 0x0C: {
        num(b[7] & 0xF, n1);
        int unit = b[6] & 0xF, kind = b[6] >> 4;
        snprintf(out, n, sstr(0x1D3), pick(L_BRANCH, b[7] >> 4, 3), n1, unit == 2 ? "" : pick(L_UNIT, unit, 4),
                 kind < 5 ? oke_type(kind) : "");
        break;
    }
    case 0x0D: num(b[6], n1); snprintf(out, n, sstr(0x1D4), pick(L_BRANCH, b[7], 3), n1); break;
    case 0x0E:
        num(b[7] & 0xF, n1);
        snprintf(out, n, sstr(0x1D5), pick(L_BRANCH, b[7] >> 4, 3), n1, pick(L_SHOT, b[6], 12));
        break;
    case 0x0F:
        num(b[3], n1);
        snprintf(out, n, sstr(0x1D6), pick(L_STATUS, b[2], 3), pick(L_BRANCH, b[4], 3), n1);
        break;
    case 0x10: snprintf(out, n, sstr(0x1D7), pick(L_ACTION, b[2], 21)); break;
    case 0x11: num(b[2], n1); snprintf(out, n, sstr(0x1D8), n1); break;
    case 0x12:
        num(u16(b + 2), n1);
        snprintf(out, n, sstr(0x1D9), n1, pick(L_BRANCH, b[5], 3), pick(L_BASE_TIME, b[4], 2));
        break;
    case 0x13: snprintf(out, n, sstr(0x1DD), ""); break;
    case 0x14: snprintf(out, n, sstr(0x1DE), pick(L_SITE, b[6], 2)); break;
    case 0x15: snprintf(out, n, sstr(0x1DF), pick(L_TARGET_ACT, b[2], 12)); break;
    case 0x16: num((int8_t)b[2] + 1, n1); snprintf(out, n, sstr(0x1E0), n1); break;
    case 0x17: num(b[2], n1); snprintf(out, n, sstr(0x1E1), n1); break;
    case 0x18: num(b[2] + 1, n1); snprintf(out, n, sstr(0x1E2), n1, ability(b[3])); break;
    case 0x19: snprintf(out, n, sstr(0x1E5), pick(L_OBSTACLE, b[2], 4)); break;
    case 0x1A: {
        counter(sw, b[6] & 0xF, c1);
        const char *cmp = b[7] < 2 ? pick(L_BRANCH, b[7], 3) : "";
        if ((b[6] & 0xF0) == 0x80) {
            hundredths(s32(b + 2), n1);
            snprintf(out, n, sstr(0x1EA), c1, cmp, n1);
        } else {
            counter(sw, b[6] >> 4, c2);
            snprintf(out, n, sstr(0x1EA), c1, cmp, c2);
        }
        break;
    }
    case 0x1B: snprintf(out, n, sstr(0x1EE), pick(L_BUTTON_IF, b[4], 5)); break;
    case 0x1C:
        num((int8_t)b[3], n1);
        snprintf(out, n, sstr(0x1F0), pick(L_AXIS, b[2], 2), b[4] < 2 ? pick(L_BRANCH, b[4], 3) : "", n1);
        break;
    case 0x1D: snprintf(out, n, sstr(0x1BB), pick(L_CANCEL, b[2], 4)); break;
    case 0x1E: case 0x1F: {
        bool move = (b[0] & 0x3F) == 0x1E;
        const char *third = edit ? "" : sstr(move ? 0x1BE : 0x1C1);
        if (s16(b + 4) == 0)
            snprintf(out, n, sstr(move ? 0x1BD : 0x1C0), pick(L_DIR, b[2], 10), third);
        else {
            num(s16(b + 4), n1);
            snprintf(out, n, sstr(move ? 0x1BC : 0x1BF), n1, pick(L_DIR, b[2], 10), third);
        }
        break;
    }
    case 0x20: snprintf(out, n, sstr(0x1C2), pick(L_DIR, b[2], 10)); break;
    case 0x21: snprintf(out, n, sstr(0x1C3), pick(L_DIR, b[2], 10)); break;
    case 0x22: snprintf(out, n, sstr(0x1C4), pick(L_DIR, b[2], 10)); break;
    case 0x23: snprintf(out, n, sstr(0x1C5), pick(L_FIGHT, b[2], 4)); break;
    case 0x24: num(b[3], n1); snprintf(out, n, sstr(0x1C6), n1, pick(L_DEFENSE, b[2], 2)); break;
    case 0x25: snprintf(out, n, sstr(0x1C7), pick(L_SPECIAL, b[2], 3)); break;
    case 0x26: {
        int weapon = b[6] & 7;
        num((b[6] & 0xF8) >> 3, n2);
        if (weapon == 0)
            snprintf(out, n, sstr(0x1CB), n2, pick(L_SHOOT, b[7] & 0xF, 3));
        else {
            num(weapon, n1);
            snprintf(out, n, sstr(0x1CA), n2, pick(L_SHOOT, b[7] & 0xF, 3), n1);
        }
        break;
    }
    case 0x27:
        num(b[5], n2);
        if (b[4] == 0)
            snprintf(out, n, sstr(0x1CD), n2);
        else {
            num((int8_t)b[4], n1);
            snprintf(out, n, sstr(0x1CC), n2, n1);
        }
        break;
    case 0x28:
        counter(sw, b[2], c1);
        counter(sw, b[3], c2);
        snprintf(out, n, sstr(0x1E9), pick(L_ORIGIN, b[4], 6), c1, c2);
        break;
    case 0x29:
        if (b[2] == 5)
            snprintf(out, n, sstr(0x1F2), "");
        else
            snprintf(out, n, sstr(0x1F1), pick(L_SIGHT, b[2], 7));
        break;
    case 0x2A: {
        int d = u16(b + 4), e = s16(b + 6);
        if (d > 18000)
            d -= 36000;
        if (b[2] == 0) {
            num(d / 100, n1);
            num(e / 100, n2);
        } else {
            hundredths(d, n1);
            hundredths(e, n2);
        }
        snprintf(out, n, sstr(0x1F3), pick(L_ORIGIN, b[2], 6), n1, n2);
        break;
    }
    case 0x2B:
        num((int8_t)b[4], n1);
        snprintf(out, n, sstr(0x1F4), n1, pick(L_SIGHT_SHOOT, b[2], 6), pick(L_SHOOT, b[3], 3));
        break;
    case 0x2C:
        if (b[3] == 2) {
            num(b[2], n1);
            snprintf(out, n, sstr(0x1C9), n1);
        } else
            snprintf(out, n, sstr(0x1C8), pick(L_ALTITUDE, b[3], 3));
        break;
    case 0x2D: num(b[2] + 1, n1); snprintf(out, n, sstr(0x1CE), n1); break;
    case 0x2E: {
        int lo = b[6] & 0xF, hi = b[6] >> 4;
        const char *unit = hi < 2 ? pick(L_UNIT, hi, 4) : "";
        const char *type = b[7] < 6 ? oke_type_or_all(b[7]) : "";
        if (lo == 2)
            snprintf(out, n, sstr(0x1DC), unit, type, pick(L_PRIORITY, lo, 3));
        else
            snprintf(out, n, sstr(0x1DB), pick(L_PRIORITY, lo, 3), unit, type);
        break;
    }
    case 0x2F: snprintf(out, n, sstr(0x1E3), pick(L_AUTO_TURN, b[6], 2)); break;
    case 0x30: snprintf(out, n, sstr(0x1E4), pick(L_AIM, b[2], 6)); break;
    case 0x31: counter(sw, b[2], c1); snprintf(out, n, sstr(0x1E8), c1); break;
    case 0x32: snprintf(out, n, sstr(0x1F5), ""); break;
    case 0x33: snprintf(out, n, sstr(0x1ED), pick(L_VIEW, b[2], 8), pick(L_VIEW_DIST, b[3], 3)); break;
    case 0x34:
        num((int8_t)b[4], n1);
        snprintf(out, n, sstr(0x1F6), pick(L_ALERT_SOUND, b[2], 6), pick(L_ALERT_SHOW, b[3], 6), n1);
        break;
    default:
        return false;
    }
    return out[0] != 0;
}
