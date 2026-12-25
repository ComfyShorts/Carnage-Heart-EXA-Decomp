/* The OKE data that OKE EDIT works on (COkeEdit +0x74B50): a body file held whole, read
 * from its text (FUN_0885bd14) and written out again (FUN_0885baa4, OKE EDIT's WRITE).
 *
 * Reading (FUN_0885bd14): the text's "\n" become line ends (a "\r" stays part of the
 * line, as in the game). Lines are read until "!END". "!PAINTCOLOR" (FUN_0885a010),
 * "!EQUIPMENT" (FUN_0885aa80), "!BODY" (FUN_0885cea0), each "!POSE" (FUN_0885aefc, the
 * next pose each time) and each "!SCRIPT" (FUN_0885b2e8, the next script) read their
 * own lines up to an "END"; any other line is passed over. In each part a keyword line
 * takes the line after it as its values (sscanf); a keyword that can be given more
 * than once fills the next entry each time:
 *   !PAINTCOLOR  MAINCOLOR / ACCENTCOLOR "%08X", SPECULAR "%d"
 *   !EQUIPMENT   WEAPON "%d", the first five kept
 *   !BODY        TURRET / BODYBONE "%d"; CENTER "%d"; SYMMETRY "%d %d";
 *                ATTACK "%d %f x6" (id, then floats +0x10..+0x18 and +0x20..+0x28 of
 *                each 0x30 entry); EARTH "%d %f %f %f";
 *                WEAPON2 "%d %d %f x6"; the older WEAPON "%d %f x6" fills the same
 *                entries and copies its number into the second; BBOX2 "%d %d %f x6";
 *                the older BBOX "%d %f x6" fills the same entries but not the second
 *                number; PARTS2 "%d %d %f x9" and the older PARTS (a twelfth "%d" read
 *                and dropped) add a part
 *   !POSE        TRANSLATE "%f %f %f"; ROTATE "%f %f %f" (the next bone; the pose's
 *                bone count is how many were read); FLAG "%d" (the next bone's flag, set
 *                when the number is 1)
 *   !SCRIPT      COMMAND "%d %d %d %d" (four shorts, missing numbers 0)
 * The game reads past an entry list's end without a check; the port drops the extra
 * entries. The game stops after the first pose when a switch (DAT_08c79100,
 * FUN_0885bfb8) is on: only a menu screen (FUN_088faa3c) turns it on, and off again
 * when it closes, so it is off in OKE EDIT and the port has no switch.
 *
 * Writing (FUN_0885baa4, 1 MiB buffer): "!PAINTCOLOR" (FUN_08859ec4), "!EQUIPMENT" (the
 * five WEAPON, FUN_0885a98c), "!BODY" (FUN_0885c56c: TURRET, BODYBONE, the 24 CENTER,
 * 8 SYMMETRY, 4 ATTACK, 4 EARTH, 6 WEAPON2, each BBOX2 whose first number isn't -1,
 * then one PARTS2 per part), all 512 "!POSE" (FUN_0885aca0: TRANSLATE, a ROTATE and a
 * FLAG "0" / "1" per bone, nothing for a pose without bones) and all 256 "!SCRIPT"
 * (FUN_0885b1c8: each COMMAND whose first number isn't 0x211), each part ending
 * "END", then "!END". Every line ends "\n"; floats are "%f". */
#include "oke_data.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "dmath.h"

#define OD_PI 3.1415927f
#define OD_NO_COMMAND 0x211

void oke_data_reset(OkeData *d, int body, int pattern, uint32_t main, uint32_t accent, int specular,
                    const int weapons[5])
{
    memset(d, 0, sizeof *d);
    d->body = body;
    d->pattern = pattern;
    d->main = main;
    d->accent = accent;
    d->specular = specular;
    for (int i = 0; i < 5; i++)
        d->weapons[i] = weapons[i];
    OkeDataBody *b = &d->b; /* FUN_0885a1c8 and its entries' ctors */
    b->turret = -1;
    for (int i = 0; i < OKE_DATA_CENTERS; i++)
        b->center[i] = -1;
    for (int i = 0; i < OKE_DATA_SYMMETRY; i++)
        b->symmetry[i][0] = b->symmetry[i][1] = -1;
    for (int i = 0; i < OKE_DATA_ATTACKS; i++)
        b->attack[i].id = -1; /* 0x0883a514 */
    for (int i = 0; i < OKE_DATA_EARTHS; i++)
        b->earth[i].id = -1; /* 0x08839e74 */
    for (int i = 0; i < OKE_DATA_PARTS; i++) /* 0x08b7d658: limits -pi..pi */
        for (int k = 0; k < 3; k++) {
            b->parts[i].v[3 + k] = -OD_PI;
            b->parts[i].v[6 + k] = OD_PI;
        }
    for (int i = 0; i < OKE_DATA_WEAPON2; i++)
        b->weapon2[i].a = b->weapon2[i].b = -1; /* 0x0883a2d8 */
    for (int i = 0; i < OKE_DATA_BOXES; i++) {  /* FUN_08a6c314 */
        b->box[i].a = -1;
        b->box[i].v[3] = b->box[i].v[4] = b->box[i].v[5] = 2.0f;
    }
}

/* ---- reading ---- */

typedef struct {
    char *p, *end;
} Lines;

static const char *next_line(Lines *l)
{
    if (l->p >= l->end)
        return NULL;
    char *s = l->p;
    l->p += strlen(s) + 1;
    return s;
}

/* sscanf "%08X": up to eight hex digits after spaces; unchanged when there are none */
static void scan_hex(const char *s, uint32_t *out)
{
    while (*s == ' ' || *s == '\t')
        s++;
    uint32_t v = 0;
    int n = 0;
    for (; n < 8; n++, s++) {
        int c = *s, h = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                       : c >= 'A' && c <= 'F'                 ? c - 'A' + 10
                                                              : -1;
        if (h < 0)
            break;
        v = v << 4 | (uint32_t)h;
    }
    if (n)
        *out = v;
}

/* the value line after a keyword ("" past the end) */
static const char *value(Lines *l)
{
    const char *v = next_line(l);
    return v ? v : "";
}

static void parse_paint(OkeData *d, Lines *l)
{
    const char *s;
    while ((s = next_line(l)) && strcmp(s, "END")) {
        if (!strcmp(s, "MAINCOLOR"))
            scan_hex(value(l), &d->main);
        else if (!strcmp(s, "ACCENTCOLOR"))
            scan_hex(value(l), &d->accent);
        else if (!strcmp(s, "SPECULAR"))
            dm_sscanf(value(l), "%d", &d->specular);
    }
}

static void parse_equipment(OkeData *d, Lines *l)
{
    const char *s;
    int n = 0;
    while ((s = next_line(l)) && strcmp(s, "END")) {
        if (!strcmp(s, "WEAPON")) {
            int w = 0;
            dm_sscanf(value(l), "%d", &w);
            if (n < 5)
                d->weapons[n] = w;
            n++;
        }
    }
}

static void parse_body(OkeDataBody *b, Lines *l)
{
    const char *s;
    int center = 0, sym = 0, attack = 0, earth = 0, weapon = 0, box = 0;
    b->n_parts = 0;
    while ((s = next_line(l)) && strcmp(s, "END")) {
        if (!strcmp(s, "TURRET")) {
            dm_sscanf(value(l), "%d", &b->turret);
        } else if (!strcmp(s, "BODYBONE")) {
            dm_sscanf(value(l), "%d", &b->body_bone);
        } else if (!strcmp(s, "CENTER")) {
            const char *v = value(l);
            if (center < OKE_DATA_CENTERS)
                dm_sscanf(v, "%d", &b->center[center]);
            center++;
        } else if (!strcmp(s, "SYMMETRY")) {
            const char *v = value(l);
            if (sym < OKE_DATA_SYMMETRY)
                dm_sscanf(v, "%d %d", &b->symmetry[sym][0], &b->symmetry[sym][1]);
            sym++;
        } else if (!strcmp(s, "ATTACK")) {
            const char *v = value(l);
            if (attack < OKE_DATA_ATTACKS) {
                float *f = b->attack[attack].v;
                dm_sscanf(v, "%d %f %f %f %f %f %f", &b->attack[attack].id, &f[0], &f[1], &f[2], &f[3], &f[4], &f[5]);
            }
            attack++;
        } else if (!strcmp(s, "EARTH")) {
            const char *v = value(l);
            if (earth < OKE_DATA_EARTHS) {
                float *f = b->earth[earth].v;
                dm_sscanf(v, "%d %f %f %f", &b->earth[earth].id, &f[0], &f[1], &f[2]);
            }
            earth++;
        } else if (!strcmp(s, "WEAPON")) {
            const char *v = value(l);
            if (weapon < OKE_DATA_WEAPON2) {
                float *f = b->weapon2[weapon].v;
                dm_sscanf(v, "%d %f %f %f %f %f %f", &b->weapon2[weapon].a, &f[0], &f[1], &f[2], &f[3], &f[4], &f[5]);
                b->weapon2[weapon].b = b->weapon2[weapon].a;
            }
            weapon++;
        } else if (!strcmp(s, "WEAPON2")) {
            const char *v = value(l);
            if (weapon < OKE_DATA_WEAPON2) {
                float *f = b->weapon2[weapon].v;
                dm_sscanf(v, "%d %d %f %f %f %f %f %f", &b->weapon2[weapon].a, &b->weapon2[weapon].b, &f[0], &f[1],
                          &f[2], &f[3], &f[4], &f[5]);
            }
            weapon++;
        } else if (!strcmp(s, "BBOX2")) {
            const char *v = value(l);
            if (box < OKE_DATA_BOXES) {
                float *f = b->box[box].v;
                dm_sscanf(v, "%d %d %f %f %f %f %f %f", &b->box[box].a, &b->box[box].b, &f[0], &f[1], &f[2], &f[3],
                          &f[4], &f[5]);
            }
            box++;
        } else if (!strcmp(s, "BBOX")) {
            const char *v = value(l);
            if (box < OKE_DATA_BOXES) {
                float *f = b->box[box].v;
                dm_sscanf(v, "%d %f %f %f %f %f %f", &b->box[box].a, &f[0], &f[1], &f[2], &f[3], &f[4], &f[5]);
            }
            box++;
        } else if (!strcmp(s, "PARTS2") || !strcmp(s, "PARTS")) {
            const char *v = value(l);
            if (b->n_parts < OKE_DATA_PARTS) {
                int drop = 0;
                float *f = b->parts[b->n_parts].v;
                dm_sscanf(v, s[5] ? "%d %d %f %f %f %f %f %f %f %f %f" : "%d %d %f %f %f %f %f %f %f %f %f %d",
                          &b->parts[b->n_parts].parent, &b->parts[b->n_parts].part, &f[0], &f[1], &f[2], &f[3], &f[4],
                          &f[5], &f[6], &f[7], &f[8], &drop);
                b->n_parts++;
            }
        }
    }
}

static void parse_pose(OkeDataPose *p, Lines *l)
{
    const char *s;
    int rot = 0, flag = 0;
    while ((s = next_line(l)) && strcmp(s, "END")) {
        if (!strcmp(s, "TRANSLATE")) {
            dm_sscanf(value(l), "%f %f %f", &p->translate[0], &p->translate[1], &p->translate[2]);
        } else if (!strcmp(s, "ROTATE")) {
            const char *v = value(l);
            if (rot < OKE_DATA_POSE_BONES)
                dm_sscanf(v, "%f %f %f", &p->rotate[rot][0], &p->rotate[rot][1], &p->rotate[rot][2]);
            rot++;
        } else if (!strcmp(s, "FLAG")) {
            int f = 0;
            dm_sscanf(value(l), "%d", &f);
            if (flag < OKE_DATA_POSE_BONES)
                p->flag[flag] = f == 1;
            flag++;
        }
    }
    p->n_bones = rot < OKE_DATA_POSE_BONES ? rot : OKE_DATA_POSE_BONES;
}

static void parse_script(OkeDataScript *sc, Lines *l)
{
    const char *s;
    sc->n = 0;
    while ((s = next_line(l)) && strcmp(s, "END")) {
        if (!strcmp(s, "COMMAND")) {
            int v[4] = {0, 0, 0, 0};
            dm_sscanf(value(l), "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]);
            if (sc->n < OKE_DATA_COMMANDS) {
                for (int k = 0; k < 4; k++)
                    sc->cmd[sc->n][k] = (int16_t)v[k];
                sc->n++;
            }
        }
    }
}

void oke_data_parse(OkeData *d, char *text)
{
    Lines l = {text, text + strlen(text)};
    for (char *c = text; c < l.end; c++)
        if (*c == '\n')
            *c = 0;
    int pose = 0, script = 0;
    OkeDataPose spare_pose;
    OkeDataScript spare_script;
    const char *s;
    while ((s = next_line(&l)) && strcmp(s, "!END")) {
        if (!strcmp(s, "!PAINTCOLOR"))
            parse_paint(d, &l);
        else if (!strcmp(s, "!EQUIPMENT"))
            parse_equipment(d, &l);
        else if (!strcmp(s, "!BODY"))
            parse_body(&d->b, &l);
        else if (!strcmp(s, "!POSE")) {
            memset(&spare_pose, 0, sizeof spare_pose);
            parse_pose(pose < OKE_DATA_POSES ? &d->pose[pose] : &spare_pose, &l);
            pose++;
        } else if (!strcmp(s, "!SCRIPT")) {
            parse_script(script < OKE_DATA_SCRIPTS ? &d->script[script] : &spare_script, &l);
            script++;
        }
    }
}

/* ---- writing ---- */

typedef struct {
    char *buf;
    size_t len, cap;
} Out;

static void put(Out *o, const char *fmt, ...) SDL_PRINTF_VARARG_FUNC(2);
static void put(Out *o, const char *fmt, ...)
{
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if ((size_t)n >= sizeof line)
        n = (int)sizeof line - 1;
    if (o->len + (size_t)n + 1 > o->cap) {
        size_t cap = o->cap ? o->cap * 2 : 1 << 20;
        while (cap < o->len + (size_t)n + 1)
            cap *= 2;
        char *b = SDL_realloc(o->buf, cap);
        if (!b)
            return;
        o->buf = b;
        o->cap = cap;
    }
    memcpy(o->buf + o->len, line, (size_t)n + 1);
    o->len += (size_t)n;
}

#define F(x) (double)(x)

char *oke_data_write(const OkeData *d, size_t *len)
{
    Out o = {0};
    put(&o, "!PAINTCOLOR\n");
    put(&o, "MAINCOLOR\n%08X\nACCENTCOLOR\n%08X\n", (unsigned)d->main, (unsigned)d->accent);
    put(&o, "SPECULAR\n%d\nEND\n", d->specular);
    put(&o, "!EQUIPMENT\n");
    for (int i = 0; i < 5; i++)
        put(&o, "WEAPON\n%d\n", d->weapons[i]);
    put(&o, "END\n");
    const OkeDataBody *b = &d->b;
    put(&o, "!BODY\n");
    put(&o, "TURRET\n%d\nBODYBONE\n%d\n", b->turret, b->body_bone);
    for (int i = 0; i < OKE_DATA_CENTERS; i++)
        put(&o, "CENTER\n%d\n", b->center[i]);
    for (int i = 0; i < OKE_DATA_SYMMETRY; i++)
        put(&o, "SYMMETRY\n%d %d\n", b->symmetry[i][0], b->symmetry[i][1]);
    for (int i = 0; i < OKE_DATA_ATTACKS; i++) {
        const float *f = b->attack[i].v;
        put(&o, "ATTACK\n%d %f %f %f %f %f %f\n", b->attack[i].id, F(f[0]), F(f[1]), F(f[2]), F(f[3]), F(f[4]), F(f[5]));
    }
    for (int i = 0; i < OKE_DATA_EARTHS; i++) {
        const float *f = b->earth[i].v;
        put(&o, "EARTH\n%d %f %f %f\n", b->earth[i].id, F(f[0]), F(f[1]), F(f[2]));
    }
    for (int i = 0; i < OKE_DATA_WEAPON2; i++) {
        const float *f = b->weapon2[i].v;
        put(&o, "WEAPON2\n%d %d %f %f %f %f %f %f\n", b->weapon2[i].a, b->weapon2[i].b, F(f[0]), F(f[1]), F(f[2]),
            F(f[3]), F(f[4]), F(f[5]));
    }
    for (int i = 0; i < OKE_DATA_BOXES; i++) {
        if (b->box[i].a == -1)
            continue;
        const float *f = b->box[i].v;
        put(&o, "BBOX2\n%d %d %f %f %f %f %f %f\n", b->box[i].a, b->box[i].b, F(f[0]), F(f[1]), F(f[2]), F(f[3]),
            F(f[4]), F(f[5]));
    }
    for (int i = 0; i < b->n_parts && i < OKE_DATA_PARTS; i++) {
        const float *f = b->parts[i].v;
        put(&o, "PARTS2\n%d %d %f %f %f %f %f %f %f %f %f\n", b->parts[i].parent, b->parts[i].part, F(f[0]), F(f[1]),
            F(f[2]), F(f[3]), F(f[4]), F(f[5]), F(f[6]), F(f[7]), F(f[8]));
    }
    put(&o, "END\n");
    for (int i = 0; i < OKE_DATA_POSES; i++) {
        const OkeDataPose *p = &d->pose[i];
        put(&o, "!POSE\n");
        if (p->n_bones) {
            put(&o, "TRANSLATE\n%f %f %f\n", F(p->translate[0]), F(p->translate[1]), F(p->translate[2]));
            for (int k = 0; k < p->n_bones; k++)
                put(&o, "ROTATE\n%f %f %f\n", F(p->rotate[k][0]), F(p->rotate[k][1]), F(p->rotate[k][2]));
            for (int k = 0; k < p->n_bones; k++)
                put(&o, "FLAG\n%d\n", p->flag[k] ? 1 : 0);
        }
        put(&o, "END\n");
    }
    for (int i = 0; i < OKE_DATA_SCRIPTS; i++) {
        const OkeDataScript *sc = &d->script[i];
        put(&o, "!SCRIPT\n");
        for (int k = 0; k < sc->n; k++)
            if (sc->cmd[k][0] != OD_NO_COMMAND)
                put(&o, "COMMAND\n%d %d %d %d\n", sc->cmd[k][0], sc->cmd[k][1], sc->cmd[k][2], sc->cmd[k][3]);
        put(&o, "END\n");
    }
    put(&o, "!END\n");
    if (len)
        *len = o.len;
    return o.buf;
}
