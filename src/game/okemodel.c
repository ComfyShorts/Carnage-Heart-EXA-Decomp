/* See okemodel.h. */
#include "okemodel.h"

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "dmath.h"
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gamedata.h"
#include "gmo.h"
#include "gu.h"
#include "heap.h"
#include "oke_parts.h"
#include "paint_patterns.h"

#define MAX_POSES 512

/* COkeFile's table: 16-byte entries {txt path, gmo path, paint path list, paint count}. */
#define OKE_FILE_TABLE 0x0041666Cu
/* GetOkeFileSetName3's table (0x08c8486c): five set names per body. */
#define OKE_SET_TABLE 0x0048086Cu

typedef struct OkeBone {
    int parent, part; /* part: index among the model's intact parts */
    float pivot[3];
} OkeBone;

typedef struct OkePose {
    float root[3];
    float rot[OKE_MAX_BONES][3];
} OkePose;

struct OkeModel {
    Gmo *parts, *paint;
    int part_of[64]; /* intact part index -> model part */
    int broken_of[64]; /* intact part index -> its "_b" twin's model part, -1 none */
    int n_intact;
    OkeBone bones[OKE_MAX_BONES];
    int n_bones;
    /* COkeObject::SetBoneColor (FUN_08a6a914): a bone's colour, ABGR, 0 = none */
    uint32_t bone_color[OKE_MAX_BONES];
    OkePose *poses;
    int n_poses;
    float ground; /* lowest EARTH point below the root */
    /* COkeObject's paint colours: the colours last applied. */
    uint32_t paint_main, paint_accent;
    bool painted;
    int polish; /* the polish last applied, or -1 */
    int oke_id;
    int paint_no; /* the paint file loaded (0-3) */
    /* port (paint_patterns.c): the body whose pattern this one wears (-1 its own),
     * and the paint as loaded, to go back to */
    int worn;
    struct PaintSet *own_paint;
    /* COkeFile's weapon mounts: the WEAPON2 lines' bone per weapon slot (-1 none,
     * file +0x7F0, FUN_0885a470 -> COkeObject +0x5A4), and the !EQUIPMENT WEAPON
     * defaults (file +0x2C, FUN_0885aa80; 0x3C = none). */
    int weapon_bone[OKE_WEAPON_MOUNTS];
    int equipment[OKEMODEL_WEAPON_SLOTS];
    int n_weapon2;
    /* each slot's mount part as the PARTS2 lines give it, before any weapon goes on */
    int mount_part[OKEMODEL_WEAPON_SLOTS];
};

static const char *table_string(int oke_id, int field)
{
    if (oke_id < 0 || oke_id > OKE_ID_MAX)
        return NULL;
    uint32_t p = gamedata_word(OKE_FILE_TABLE + (uint32_t)oke_id * 16 + (uint32_t)field * 4, 0);
    return p ? gamedata_string(p) : NULL;
}

const char *okemodel_type_name(int oke_id)
{
    static char name[16];
    const char *gmo = table_string(oke_id, 1); /* "battle/xxx/part.gmo" */
    if (!gmo || strncmp(gmo, "battle/", 7))
        return "";
    const char *e = strchr(gmo + 7, '/');
    size_t n = e ? (size_t)(e - gmo - 7) : 0;
    if (n >= sizeof name)
        n = sizeof name - 1;
    memcpy(name, gmo + 7, n);
    name[n] = 0;
    return name;
}

/* A line-oriented reader over the text file. */
typedef struct Lines {
    char *p, *end;
} Lines;

static char *next_line(Lines *l)
{
    while (l->p < l->end) {
        char *s = l->p;
        char *e = memchr(s, '\n', (size_t)(l->end - s));
        if (!e)
            e = l->end;
        l->p = e < l->end ? e + 1 : l->end;
        *e = 0;
        if (e > s && e[-1] == '\r')
            e[-1] = 0;
        if (*s)
            return s;
    }
    return NULL;
}

static void parse_description(OkeModel *m, char *text, int32_t size)
{
    Lines l = {text, text + size};
    char *s;
    int section = 0; /* 1 body, 2 pose, 3 equipment */
    int n_equip = 0;
    OkePose *pose = NULL;
    int rot = 0;
    m->ground = 0.0f;
    while ((s = next_line(&l))) {
        if (s[0] == '!') {
            section = !strcmp(s, "!BODY") ? 1 : !strcmp(s, "!POSE") ? 2 : !strcmp(s, "!EQUIPMENT") ? 3 : 0;
            pose = NULL;
            if (section == 2 && m->n_poses < MAX_POSES) {
                pose = &m->poses[m->n_poses++];
                memset(pose, 0, sizeof *pose);
                rot = 0;
            }
            continue;
        }
        if (section == 1 && !strcmp(s, "PARTS2") && m->n_bones < OKE_MAX_BONES) {
            char *v = next_line(&l);
            OkeBone *b = &m->bones[m->n_bones];
            if (v && dm_sscanf(v, "%d %d %f %f %f", &b->parent, &b->part, &b->pivot[0], &b->pivot[1],
                            &b->pivot[2]) == 5)
                m->n_bones++;
        } else if (section == 3 && !strcmp(s, "WEAPON")) {
            /* FUN_0885aa80: up to five "WEAPON" / number pairs */
            char *v = next_line(&l);
            int w;
            if (v && dm_sscanf(v, "%d", &w) == 1 && n_equip < OKEMODEL_WEAPON_SLOTS)
                m->equipment[n_equip] = w;
            n_equip++;
        } else if (section == 1 && !strcmp(s, "WEAPON2")) {
            /* FUN_0885cea0: "%d %d %f %f %f %f %f %f", the first number the slot's bone */
            char *v = next_line(&l);
            int bone, part;
            if (v && dm_sscanf(v, "%d %d", &bone, &part) == 2 && m->n_weapon2 < OKE_WEAPON_MOUNTS)
                m->weapon_bone[m->n_weapon2] = bone;
            m->n_weapon2++;
        } else if (section == 1 && !strcmp(s, "EARTH")) {
            char *v = next_line(&l);
            int bone;
            float x, y, z;
            if (v && dm_sscanf(v, "%d %f %f %f", &bone, &x, &y, &z) == 4 && bone >= 0 && y < m->ground)
                m->ground = y;
        } else if (pose && !strcmp(s, "TRANSLATE")) {
            char *v = next_line(&l);
            if (v)
                dm_sscanf(v, "%f %f %f", &pose->root[0], &pose->root[1], &pose->root[2]);
        } else if (pose && !strcmp(s, "ROTATE")) {
            char *v = next_line(&l);
            if (v && rot < OKE_MAX_BONES)
                dm_sscanf(v, "%f %f %f", &pose->rot[rot][0], &pose->rot[rot][1], &pose->rot[rot][2]);
            rot++;
        }
    }
    /* Poses without their own data (the short "!POSE END" entries) reuse the first. */
    for (int i = 1; i < m->n_poses; i++)
        if (m->poses[i].root[1] == 0.0f && m->poses[0].root[1] != 0.0f)
            m->poses[i] = m->poses[0];
}

static void *read_whole(const char *path, int32_t *size)
{
    *size = fileio_file_size(path);
    if (*size <= 0)
        return NULL;
    char *buf = heap_alloc(&g_default_heap, (uint32_t)*size + 1, 16, "okefile", 0);
    if (!buf)
        return NULL;
    if (fileio_read_file(path, buf, (uint32_t)*size) != *size) {
        heap_free(&g_default_heap, buf);
        return NULL;
    }
    buf[*size] = 0;
    return buf;
}

const char *okemodel_set_name(int oke_id, int paint)
{
    if (oke_id < 0 || oke_id > OKE_ID_MAX || paint < 0 || paint > 4)
        return NULL;
    uint32_t p = gamedata_word(OKE_SET_TABLE + (uint32_t)(oke_id * 5 + paint) * 4, 0);
    return p ? gamedata_string(p) : NULL;
}

OkeModel *okemodel_load(int oke_id, int paint)
{
    const char *txt = table_string(oke_id, 0), *gmo = table_string(oke_id, 1);
    if (!txt || !gmo) {
        SDL_Log("[okemodel] no files for OKE id %d", oke_id);
        return NULL;
    }
    int n_paint = (int)gamedata_word(OKE_FILE_TABLE + (uint32_t)oke_id * 16 + 12, 0);
    uint32_t paint_list = gamedata_word(OKE_FILE_TABLE + (uint32_t)oke_id * 16 + 8, 0);
    if (paint < 0 || paint >= n_paint)
        paint = 0;
    const char *paint_path = paint_list ? gamedata_string(gamedata_word(paint_list + (uint32_t)paint * 4, 0)) : NULL;

    /* FUN_089f3064: the body's set for this paint (from the top of the default heap,
     * as the game's call); the models are copied out of it, so it is closed after. */
    const char *set_name = okemodel_set_name(oke_id, paint);
    int set = set_name ? fileset_open(set_name, &g_default_heap, 1, 0) : -1;
    OkeModel *m = SDL_calloc(1, sizeof *m);
    m->poses = SDL_calloc(MAX_POSES, sizeof *m->poses);
    m->polish = -1;
    m->oke_id = oke_id;
    m->paint_no = paint;
    m->worn = -1;
    for (int i = 0; i < OKE_WEAPON_MOUNTS; i++)
        m->weapon_bone[i] = -1;
    for (int i = 0; i < OKEMODEL_WEAPON_SLOTS; i++)
        m->equipment[i] = OKE_WEAPONS; /* FUN_0885a858 */
    m->parts = gmo_load(gmo);
    if (paint_path)
        m->paint = gmo_load(paint_path);
    if (set >= 0)
        fileset_close(set);
    if (!m->parts) {
        okemodel_free(m);
        return NULL;
    }
    gmo_use_textures_from(m->parts, m->paint);
    /* The PARTS2 part numbers count the intact parts; each has a "_b" (broken) twin. */
    for (int i = 0; i < gmo_part_count(m->parts) && m->n_intact < 64; i++) {
        const char *n = gmo_part_name(m->parts, i);
        size_t len = strlen(n);
        if (len < 2 || strcmp(n + len - 2, "_b"))
            m->part_of[m->n_intact++] = i;
    }
    for (int k = 0; k < m->n_intact; k++) {
        char twin[96];
        snprintf(twin, sizeof twin, "%s_b", gmo_part_name(m->parts, m->part_of[k]));
        m->broken_of[k] = -1;
        for (int i = 0; i < gmo_part_count(m->parts); i++)
            if (!SDL_strcasecmp(gmo_part_name(m->parts, i), twin)) {
                m->broken_of[k] = i;
                break;
            }
    }
    int32_t size;
    char *text = read_whole(txt, &size);
    if (text) {
        parse_description(m, text, size);
        heap_free(&g_default_heap, text);
    }
    /* CBattleOkeSetupBody (FUN_0885b794): the file's default weapons go on the mounts
     * whenever the body is set up; the design viewer then puts the card's on. */
    for (int slot = 0; slot < OKEMODEL_WEAPON_SLOTS; slot++) {
        int bone = m->weapon_bone[slot];
        m->mount_part[slot] = bone >= 0 && bone < m->n_bones ? m->bones[bone].part : -1;
    }
    okemodel_set_weapons(m, m->equipment);
    int twins = 0;
    for (int k = 0; k < m->n_intact; k++)
        twins += m->broken_of[k] >= 0;
    SDL_Log("[okemodel] id %d (%s): %d parts (%d with a broken twin), %d bones, %d poses, paint %s", oke_id,
            okemodel_type_name(oke_id), m->n_intact, twins, m->n_bones, m->n_poses, paint_path ? paint_path : "-");
    return m;
}

/* ---- weapons on the mounts (FUN_0885a8bc, COkeObject FUN_08a6af0c) ---- */

/* COkeObject's weapon parts (FUN_08a6a1f4): the model's parts named in the table at
 * 0x08c8a038, 5 mounts x 10 shapes ("part-WA01" .. "part-WE10"), each as its part
 * number / 2, i.e. the intact part (parts come in intact / broken pairs). */
#define WEAPON_PART_NAMES 0x00486038u /* 0x08c8a038 */
/* FUN_088565f4 / FUN_08856634: per body (0xDC), weapon type (10) and slot (2) the
 * mount row and shape column, signed bytes, -1 for none. */
#define WEAPON_SHAPES 0x003CEFE0u /* 0x08bd2fe0 */

static int8_t eboot_s8(uint32_t addr)
{
    uint32_t w = gamedata_word(addr & ~3u, 0);
    return (int8_t)(w >> (8 * (addr & 3)));
}

int okemodel_weapon_part(const OkeModel *m, int row, int col)
{
    if (!m || row < 0 || row >= 5 || col < 0 || col >= 10)
        return -1;
    uint32_t p = gamedata_word(WEAPON_PART_NAMES + (uint32_t)(row * 10 + col) * 4, 0);
    const char *name = p ? gamedata_string(p) : NULL;
    if (!name)
        return -1;
    for (int k = 0; k < m->n_intact; k++)
        if (!SDL_strcasecmp(gmo_part_name(m->parts, m->part_of[k]), name)) /* FUN_08b0993c ignores case */
            return k;
    return -1;
}

bool okemodel_weapon_shape(int body, int slot, int weapon, int *row, int *col)
{
    *row = *col = -1;
    if (body < 0 || body > OKE_ID_MAX || slot < 0 || slot >= OKEMODEL_WEAPON_SLOTS || weapon < 0 ||
        weapon >= OKE_WEAPONS)
        return false;
    int type = weapon_type(weapon); /* FUN_08855f54 */
    if (type < 0 || type >= OKE_WEAPON_TYPES)
        return false;
    uint32_t a = WEAPON_SHAPES + (uint32_t)(body * 0xDC + type * 10 + slot * 2);
    *row = eboot_s8(a);
    *col = eboot_s8(a + 1);
    return *col >= 0;
}

void okemodel_set_weapons(OkeModel *m, const int weapons[OKEMODEL_WEAPON_SLOTS])
{
    if (!m || !weapons)
        return;
    for (int slot = 0; slot < OKEMODEL_WEAPON_SLOTS; slot++) {
        int row, col;
        /* an empty slot (0x3C) changes nothing: the mount keeps the shape it had */
        if (weapons[slot] == OKE_WEAPONS || !okemodel_weapon_shape(m->oke_id, slot, weapons[slot], &row, &col))
            continue;
        int bone = m->weapon_bone[slot], part = okemodel_weapon_part(m, row, col);
        /* FUN_08a6af0c -> FUN_08a6ac8c: the mount bone now draws that part */
        if (bone >= 0 && bone < m->n_bones && part >= 0)
            m->bones[bone].part = part;
    }
}

void okemodel_set_battle_weapons(OkeModel *m, const int weapons[OKEMODEL_WEAPON_SLOTS])
{
    if (!m || !weapons)
        return;
    /* CBattleOkeSetupBody: FUN_0885b938 overwrites the body file's weapon list
     * (+0x2C) with the card's (hardware +0x258, FUN_089ed2dc) before FUN_0885b794
     * puts it on the new model, so the file's defaults never reach a battle OKE: a
     * mount whose slot is empty keeps the part its PARTS2 line gives it. */
    for (int slot = 0; slot < OKEMODEL_WEAPON_SLOTS; slot++) {
        int bone = m->weapon_bone[slot];
        if (bone >= 0 && bone < m->n_bones)
            m->bones[bone].part = m->mount_part[slot];
    }
    okemodel_set_weapons(m, weapons);
}

int okemodel_bone_count(const OkeModel *m)
{
    return m ? m->n_bones : 0;
}

void okemodel_set_bones(OkeModel *m, int n, const int *parent, const int *part, const float (*pivot)[3])
{
    if (!m)
        return;
    if (n < 0)
        n = 0;
    if (n > OKE_MAX_BONES)
        n = OKE_MAX_BONES;
    m->n_bones = n;
    for (int i = 0; i < n; i++) {
        m->bones[i].parent = parent[i];
        m->bones[i].part = part[i];
        memcpy(m->bones[i].pivot, pivot[i], sizeof m->bones[i].pivot);
    }
    /* as a load of these PARTS2 lines would set them */
    for (int slot = 0; slot < OKEMODEL_WEAPON_SLOTS; slot++) {
        int bone = m->weapon_bone[slot];
        m->mount_part[slot] = bone >= 0 && bone < m->n_bones ? m->bones[bone].part : -1;
    }
}


void okemodel_set_bone_color(OkeModel *m, int bone, uint32_t abgr)
{
    if (!m)
        return;
    if (bone < 0) { /* FUN_08a6aa2c: every bone */
        for (int i = 0; i < OKE_MAX_BONES; i++)
            m->bone_color[i] = abgr == 0xFFFFFFFFu ? 0 : abgr;
    } else if (bone < OKE_MAX_BONES) {
        m->bone_color[bone] = abgr == 0xFFFFFFFFu ? 0 : abgr;
    }
}

int okemodel_model_parts(const OkeModel *m)
{
    return m && m->parts ? gmo_part_count(m->parts) : 0;
}

int okemodel_bone_part(const OkeModel *m, int bone)
{
    return m && bone >= 0 && bone < m->n_bones ? m->bones[bone].part : -1;
}

int okemodel_weapon_bone(const OkeModel *m, int slot)
{
    return m && slot >= 0 && slot < OKEMODEL_WEAPON_SLOTS ? m->weapon_bone[slot] : -1;
}

const char *okemodel_part_name(const OkeModel *m, int part)
{
    return m && part >= 0 && part < m->n_intact ? gmo_part_name(m->parts, m->part_of[part]) : "";
}

/* ---- paint colours (COkeObject::UpdatePaintColor, FUN_08a6c3f0) ---- */

/* A paint file holds its n textures (image + palette), then n palette-only GIMs in
 * the same order and with the same names: frame 0 the colours as drawn, frame 1 the
 * mask (0x0000FF marks a main-colour entry, 0xFF0000 an accent one). They are
 * COkeObject's source textures (+0x49c) and the drawn ones its destination (+0x498):
 * UpdatePaintColor reads the source and mask, and writes the destination's palette.
 * Texture i's entries, or 0 when it has no twin of the same size. */
static int paint_palette(const OkeModel *m, int i, uint32_t **dst, uint32_t **src, uint32_t **mask)
{
    int n = gmo_picture_count(m->paint);
    if (n % 2 || i < 0 || i >= n / 2)
        return 0;
    int nd = 0, ns = 0, nm = 0;
    *dst = picture_palette_entries(gmo_picture(m->paint, i), 0, &nd);
    *src = picture_palette_entries(gmo_picture(m->paint, i + n / 2), 0, &ns);
    *mask = picture_palette_entries(gmo_picture(m->paint, i + n / 2), 1, &nm);
    return *dst && *src && *mask && nd == ns && ns == nm ? nd : 0;
}

static int paint_textures(const OkeModel *m)
{
    return gmo_picture_count(m->paint) / 2;
}

/* CBattleOkeSetupBody (FUN_08859da8): each channel of a card colour becomes c x 2 +
 * 0x1B, alpha 0xFF (the products ORed together, as the game does). */
uint32_t okemodel_paint_color(uint32_t c)
{
    return (((c >> 8 & 0xFF) * 2 + 0x1B) * 0x100) | ((c & 0xFF) * 2 + 0x1B) |
           (((c >> 16 & 0xFF) * 2 + 0x1B) * 0x10000) | 0xFF000000u;
}

static float luma(uint32_t c)
{
    return (float)(c & 0xFF) * 0.299f + (float)(c >> 8 & 0xFF) * 0.587f + (float)(c >> 16 & 0xFF) * 0.114f;
}

static uint32_t channel(float v)
{
    if (v < 0.0f)
        return 0;
    return v < 255.0f ? (uint32_t)v : 255;
}

void okemodel_set_paint_colors(OkeModel *m, uint32_t main_card, uint32_t accent_card)
{
    if (!m || !m->paint || (m->painted && m->paint_main == main_card && m->paint_accent == accent_card))
        return;
    uint32_t main = okemodel_paint_color(main_card), accent = okemodel_paint_color(accent_card);
    uint32_t *d, *s, *k;
    /* The brightest source entry the mask marks, over every texture (from 1). */
    float top = 1.0f;
    for (int i = 0; i < paint_textures(m); i++) {
        int n = paint_palette(m, i, &d, &s, &k);
        for (int e = 0; e < n; e++)
            if ((k[e] & 0xFF) == 0xFF || (k[e] & 0xFF0000) == 0xFF0000)
                top = SDL_max(top, luma(s[e]));
    }
    float scale = 255.0f / top;
    /* Each marked entry: the source's brightness x 1.5 x scale, times the colour. */
    for (int i = 0; i < paint_textures(m); i++) {
        int n = paint_palette(m, i, &d, &s, &k);
        for (int e = 0; e < n; e++) {
            uint32_t mk = k[e] & 0xFFFFFF, col;
            if (mk == 0xFF)
                col = main;
            else if (mk == 0xFF0000)
                col = accent;
            else
                continue;
            float f = luma(s[e]) * 1.5f * scale;
            d[e] = (col & 0xFF000000u) | channel(f * (float)(col >> 16 & 0xFF) / 255.0f) << 16 |
                   channel(f * (float)(col >> 8 & 0xFF) / 255.0f) << 8 | channel(f * (float)(col & 0xFF) / 255.0f);
        }
    }
    m->paint_main = main_card;
    m->paint_accent = accent_card;
    m->painted = true;
}

/* CBattleOkeSetupBody's polish tables (FUN_08859da8): the specular power (0x08bd6d10,
 * 50 at every level) and colour (0x08bd6d24, black, 0x40, 0x80, 0xC0 grey and white)
 * per level 0-4. */
#define POLISH_POWER_TABLE 0x003D2D10u
#define POLISH_COLOR_TABLE 0x003D2D24u

/* Texture i has entries the mask marks (UpdatePaintColor's bit for it). */
static bool texture_painted(const OkeModel *m, int i)
{
    uint32_t *d, *s, *k;
    int n = paint_palette(m, i, &d, &s, &k);
    for (int e = 0; e < n; e++)
        if ((k[e] & 0xFFFFFF) == 0xFF || (k[e] & 0xFFFFFF) == 0xFF0000)
            return true;
    return false;
}

void okemodel_set_polish(OkeModel *m, int polish)
{
    if (!m || !m->parts || polish < 0 || polish > 4 || m->polish == polish)
        return;
    uint32_t color = gamedata_word(POLISH_COLOR_TABLE + 4u * (uint32_t)polish, 0xFF000000u);
    uint32_t pw = gamedata_word(POLISH_POWER_TABLE + 4u * (uint32_t)polish, 0x42480000u);
    float power;
    memcpy(&power, &pw, sizeof power);
    /* The end of UpdatePaintColor (FUN_08a6c3f0): every material drawn with a painted
     * texture gets COkeObject's specular colour and power (+0x5c0 / +0x5c4,
     * FUN_08b09204); the others keep the file's. */
    int n = gmo_material_count(m->parts);
    for (int i = 0; i < n; i++) {
        int f = gmo_material_file(m->parts, i);
        if (f >= 0 && f < paint_textures(m) && texture_painted(m, f))
            gmo_set_material_specular(m->parts, i, color, power);
    }
    m->polish = polish;
}

int okemodel_polish_materials(const OkeModel *m, uint32_t *specular)
{
    int count = 0;
    for (int i = 0; m && m->parts && i < gmo_material_count(m->parts); i++) {
        int f = gmo_material_file(m->parts, i);
        if (f >= 0 && f < paint_textures(m) && texture_painted(m, f)) {
            if (specular && !count)
                *specular = gmo_material_specular(m->parts, i);
            count++;
        }
    }
    return count;
}

int okemodel_paint_entries(const OkeModel *m, uint32_t *main_n, uint32_t *accent_n)
{
    int n_main = 0, n_accent = 0, tex = 0;
    uint32_t *d, *s, *k;
    for (int i = 0; m && i < paint_textures(m); i++) {
        int n = paint_palette(m, i, &d, &s, &k);
        tex += n > 0;
        for (int e = 0; e < n; e++) {
            n_main += (k[e] & 0xFFFFFF) == 0xFF;
            n_accent += (k[e] & 0xFFFFFF) == 0xFF0000;
        }
    }
    if (main_n)
        *main_n = (uint32_t)n_main;
    if (accent_n)
        *accent_n = (uint32_t)n_accent;
    return m ? paint_textures(m) : 0;
}

uint32_t okemodel_paint_entry(const OkeModel *m, int texture, int entry, bool source)
{
    uint32_t *d, *s, *k;
    int n = m ? paint_palette(m, texture, &d, &s, &k) : 0;
    return entry >= 0 && entry < n ? (source ? s[entry] : d[entry]) : 0;
}

uint32_t okemodel_paint_mask(const OkeModel *m, int texture, int entry)
{
    uint32_t *d, *s, *k;
    int n = m ? paint_palette(m, texture, &d, &s, &k) : 0;
    return entry >= 0 && entry < n ? k[entry] : 0;
}

/* COkeObject's emblem slots (FUN_08a6b288 finds them, FUN_08a6b050 updates them):
 * the paint's EMBLEM01 image takes the card's emblem (hardware +0 pixels, +0x200
 * palette: FUN_0885b938), and of the materials drawn with it, slot i shows only when
 * bit i of hardware +0x254 is set. For the bodies in the table at 0x08c2b65e (key =
 * body id, then three lists of up to 14 material numbers ending at -1, FUN_08a6b33c
 * / FUN_08a6b464), slot i is list i; for any other body, slot i is the i-th material
 * using the image. A hidden slot's colour is set to 0 (FUN_08b091e8), drawing nothing;
 * a shown slot's to 0xFFFFFFFF. That matters: on some bodies (the type-5 biped's
 * part-dh / part-master, for one) the file gives the emblem materials colour
 * 0x00FFFFFF, alpha 0, so without it they never show. */
#define EMBLEM_BODIES 0x0042765Eu /* 0x08c2b65e */
#define EMBLEM_BODY_SIZE 0x56
#define EMBLEM_BODY_COUNT 4

static int16_t eboot_s16(uint32_t addr)
{
    uint32_t w = gamedata_word(addr & ~3u, 0);
    return (int16_t)(addr & 2 ? w >> 16 : w & 0xFFFF);
}

static bool uses_emblem(const OkeModel *m, int material, int image)
{
    return image >= 0 && gmo_material_file(m->parts, material) == image;
}

/* FUN_08a6b33c hides (colour 0) and FUN_08a6b464 shows (colour 0xFFFFFFFF) a slot. */
static void show_emblem(OkeModel *m, int material, bool shown)
{
    gmo_set_material_hidden(m->parts, material, !shown);
    if (shown)
        gmo_set_material_color(m->parts, material, 0xFFFFFFFFu);
}

void okemodel_set_emblem(OkeModel *m, const uint8_t *pixels, const uint32_t *palette, uint32_t slots)
{
    if (!m || !m->paint)
        return;
    int image = gmo_find_picture(m->paint, "EMBLEM01");
    if (image < 0)
        return;
    Picture *pic = gmo_picture(m->paint, image);
    int bytes = 0, entries = 0;
    uint8_t *dst = picture_image_bytes(pic, &bytes);
    uint32_t *pal = picture_palette_entries(pic, 0, &entries);
    if (dst && pixels)
        memcpy(dst, pixels, (size_t)bytes); /* FUN_08a6b050: w * h / 2 bytes */
    if (pal && palette)
        memcpy(pal, palette, (size_t)entries * 4);
    int n = gmo_material_count(m->parts);
    for (int k = 0; k < EMBLEM_BODY_COUNT; k++) {
        uint32_t rec = EMBLEM_BODIES + (uint32_t)k * EMBLEM_BODY_SIZE;
        if ((uint16_t)eboot_s16(rec) != (uint32_t)m->oke_id)
            continue;
        for (int s = 0; s < 3; s++)
            for (int j = 0; j < 14; j++) {
                int mat = eboot_s16(rec + 2 + (uint32_t)s * 0x1C + (uint32_t)j * 2);
                if (mat == -1)
                    break;
                show_emblem(m, mat, slots >> s & 1);
            }
        return;
    }
    int slot = 0;
    for (int mi = 0; mi < n; mi++)
        if (uses_emblem(m, mi, image)) {
            show_emblem(m, mi, slot < 3 && (slots >> slot & 1));
            slot++;
        }
}

int okemodel_emblem_materials(const OkeModel *m, int *hidden)
{
    int image = m && m->paint ? gmo_find_picture(m->paint, "EMBLEM01") : -1, n = 0;
    if (hidden)
        *hidden = 0;
    for (int mi = 0; m && mi < gmo_material_count(m->parts); mi++)
        if (uses_emblem(m, mi, image)) {
            n++;
            if (hidden)
                *hidden += gmo_material_hidden(m->parts, mi);
        }
    return n;
}

int okemodel_emblem_clear(const OkeModel *m)
{
    int image = m && m->paint ? gmo_find_picture(m->paint, "EMBLEM01") : -1, n = 0;
    for (int mi = 0; m && mi < gmo_material_count(m->parts); mi++)
        if (uses_emblem(m, mi, image) && !gmo_material_hidden(m->parts, mi) && !(gmo_material_color(m->parts, mi) >> 24))
            n++;
    return n;
}

void okemodel_free(OkeModel *m)
{
    if (!m)
        return;
    paint_set_free(m->own_paint);
    gmo_free(m->parts);
    gmo_free(m->paint);
    SDL_free(m->poses);
    SDL_free(m);
}

int okemodel_pose_count(const OkeModel *m)
{
    return m ? m->n_poses : 0;
}

/* A bone's own turn: the pose's angles, or a motion's quaternion. */
typedef struct BoneTurns {
    const OkePose *pose;
    const float (*q)[4];
    int n;
} BoneTurns;

static void bone_local(const OkeModel *m, const BoneTurns *t, int bone)
{
    const OkeBone *b = &m->bones[bone];
    ScePspFVector3 v = {b->pivot[0], b->pivot[1], b->pivot[2]};
    sceGumTranslate(&v);
    if (t->pose) {
        sceGumRotateY(t->pose->rot[bone][1]);
        sceGumRotateX(t->pose->rot[bone][0]);
        sceGumRotateZ(t->pose->rot[bone][2]);
    } else if (t->q && bone < t->n) {
        float x = t->q[bone][0], y = t->q[bone][1], z = t->q[bone][2], w = t->q[bone][3];
        ScePspFMatrix4 r = {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0,
                             2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0,
                             2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0,
                             0, 0, 0, 1}};
        sceGumMultMatrix(&r);
    }
}

/* Draws a bone and its children. Each part is drawn under one pushed matrix that
 * walks the whole chain from the root (chain[0..depth]), not one push per level:
 * the model stack holds 8 matrices (CRender, render.c), and a deep chain such as
 * body > turret > arm > forearm > hand > gun used to run past it, so the push did
 * nothing and the later pop dropped the turret's place: Moonlight's right arm, its
 * Weapon 1 gun and its Weapon 3 launcher sat 0.64 too low (inside the dome). */
/* The model part a bone draws: its intact part, or with `broken` its "_b" twin
 * (COkeObject::SetBoneStatus FUN_08a6a7ac with 1 moves the bone's draw entries to
 * the odd, broken one of each pair); -1 none. */
static int bone_draw_part(const OkeModel *m, int bone, bool broken)
{
    const OkeBone *b = &m->bones[bone];
    if (b->part < 0 || b->part >= m->n_intact)
        return -1;
    return broken ? m->broken_of[b->part] : m->part_of[b->part];
}

static void draw_bone(const OkeModel *m, const BoneTurns *t, int bone, int *chain, int depth, uint32_t broken)
{
    chain[depth] = bone;
    int part = bone_draw_part(m, bone, bone < 32 && ((broken >> bone) & 1));
    if (part >= 0) {
        sceGumPushMatrix();
        for (int i = 0; i <= depth; i++)
            bone_local(m, t, chain[i]);
        uint32_t color = m->bone_color[bone], was = 0;
        if (color) { /* drawn as the model's colour (gmo tint) for this part */
            was = gmo_tint(m->parts);
            gmo_set_tint(m->parts, color);
        }
        gmo_draw_part(m->parts, part);
        if (color)
            gmo_set_tint(m->parts, was);
        sceGumPopMatrix();
    }
    for (int i = 0; i < m->n_bones && depth + 1 < OKE_MAX_BONES; i++)
        if (m->bones[i].parent == bone && i != bone)
            draw_bone(m, t, i, chain, depth + 1, broken);
}

/* The game draws OKE bodies with back faces culled: the render state every packet
 * starts from (CRender FUN_08b20770, render.c reset_state) turns GU_CULL_FACE on with
 * counter-clockwise front faces, and the GMO runtime (FUN_08b64170) changes culling
 * only for a material with its own render state 3. So one-sided pieces show from the
 * front only: the Agrios (body 31) has two such plates on top of its torso (part-dh,
 * material dh06), which PPSSPP never shows from behind (nor the small clear pieces
 * a Windows run saw at the ends of its shoulder wings, likely the same cause). The
 * port's screens turn culling off for their 3D, so it is turned on here around the
 * body and put back after. Not ported: a material's own render state 3 (none seen on
 * the OKE bodies checked). */
static void draw_bones(const OkeModel *m, const BoneTurns *t, uint32_t hidden)
{
    int chain[OKE_MAX_BONES];
    int was_cull = sceGuGetStatus(GU_CULL_FACE);
    sceGuEnable(GU_CULL_FACE);
    sceGuFrontFace(1); /* GU_CCW, as reset_state */
    for (int i = 0; i < m->n_bones; i++)
        if (m->bones[i].parent < 0)
            draw_bone(m, t, i, chain, 0, hidden);
    if (!was_cull)
        sceGuDisable(GU_CULL_FACE);
}

void okemodel_draw(const OkeModel *m, int pose)
{
    okemodel_draw_hiding(m, pose, 0);
}

void okemodel_draw_hiding(const OkeModel *m, int pose, uint32_t hidden)
{
    if (!m)
        return;
    const OkePose *p = pose >= 0 && pose < m->n_poses ? &m->poses[pose] : NULL;
    sceGumPushMatrix();
    ScePspFVector3 root = {p ? p->root[0] : 0, p ? p->root[1] : -m->ground, p ? p->root[2] : 0};
    sceGumTranslate(&root);
    BoneTurns t = {p, NULL, 0};
    draw_bones(m, &t, hidden);
    sceGumPopMatrix();
}

/* ---- a bone's place (as draw_bone builds it) ---- */

typedef float Mat3x4[3][4]; /* rows; column 3 the translation */

static void mat_mul(Mat3x4 a, const Mat3x4 b)
{
    Mat3x4 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++) {
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (j == 3 ? a[i][3] : 0.0f);
        }
    memcpy(a, r, sizeof r);
}

static void mat_translate(Mat3x4 a, const float t[3])
{
    Mat3x4 b = {{1, 0, 0, t[0]}, {0, 1, 0, t[1]}, {0, 0, 1, t[2]}};
    mat_mul(a, b);
}

static void mat_rotate(Mat3x4 a, int axis, float r)
{
    float c = cosf(r), s = sinf(r);
    Mat3x4 b = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    int i = (axis + 1) % 3, j = (axis + 2) % 3;
    b[i][i] = c;
    b[i][j] = -s;
    b[j][i] = s;
    b[j][j] = c;
    mat_mul(a, b);
}

bool okemodel_bone_position(const OkeModel *m, int pose, int bone, float out[3])
{
    if (!m || bone < 0 || bone >= m->n_bones)
        return false;
    const OkePose *p = pose >= 0 && pose < m->n_poses ? &m->poses[pose] : NULL;
    int chain[OKE_MAX_BONES], n = 0;
    for (int b = bone; b >= 0 && n < OKE_MAX_BONES; b = m->bones[b].parent) {
        chain[n++] = b;
        if (m->bones[b].parent == b)
            break;
    }
    Mat3x4 a = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    float root[3] = {p ? p->root[0] : 0, p ? p->root[1] : -m->ground, p ? p->root[2] : 0};
    mat_translate(a, root);
    while (n-- > 0) {
        const OkeBone *b = &m->bones[chain[n]];
        mat_translate(a, b->pivot);
        if (n > 0 && p) {
            mat_rotate(a, 1, p->rot[chain[n]][1]);
            mat_rotate(a, 0, p->rot[chain[n]][0]);
            mat_rotate(a, 2, p->rot[chain[n]][2]);
        }
    }
    for (int i = 0; i < 3; i++)
        out[i] = a[i][3];
    return true;
}

/* A bone's place in a blended skeleton, multiplied onto the current model matrix
 * (as draw_bone builds it: the root's offset, then each bone of the chain). */
bool okemodel_skel_bone_matrix(const OkeModel *m, const float root[3], const float (*q)[4], int n, int bone,
                               ScePspFMatrix4 *out)
{
    if (!m || bone < 0 || bone >= m->n_bones)
        return false;
    int chain[OKE_MAX_BONES], depth = 0;
    for (int k = bone; k >= 0 && depth < OKE_MAX_BONES; k = m->bones[k].parent) {
        chain[depth++] = k;
        if (m->bones[k].parent == k)
            break;
    }
    BoneTurns t = {NULL, q, n};
    sceGumMatrixMode(GU_MODEL);
    sceGumPushMatrix();
    ScePspFVector3 r = {root[0], root[1], root[2]};
    sceGumTranslate(&r);
    for (int i = depth - 1; i >= 0; i--)
        bone_local(m, &t, chain[i]);
    sceGumStoreMatrix(out);
    sceGumPopMatrix();
    return true;
}

bool okemodel_draw_bone_part(const OkeModel *m, int bone, bool broken)
{
    if (!m || bone < 0 || bone >= m->n_bones)
        return false;
    int part = bone_draw_part(m, bone, broken);
    if (part < 0)
        part = bone_draw_part(m, bone, false);
    if (part < 0)
        return false;
    gmo_draw_part(m->parts, part);
    return true;
}

void okemodel_set_tint(OkeModel *m, uint32_t abgr)
{
    if (m && m->parts)
        gmo_set_tint(m->parts, abgr);
}

void okemodel_draw_skel(const OkeModel *m, const float root[3], const float (*q)[4], int n, uint32_t hidden)
{
    if (!m)
        return;
    sceGumPushMatrix();
    ScePspFVector3 r = {root[0], root[1], root[2]};
    sceGumTranslate(&r);
    BoneTurns t = {NULL, q, n};
    draw_bones(m, &t, hidden);
    sceGumPopMatrix();
}

/* ---- port: what paint_patterns.c needs (wearing another body's pattern) ---- */

int okemodel_paint_count(int oke_id)
{
    if (oke_id < 0 || oke_id > OKE_ID_MAX)
        return 0;
    return (int)gamedata_word(OKE_FILE_TABLE + (uint32_t)oke_id * 16 + 12, 0);
}

int okemodel_body(const OkeModel *m)
{
    return m ? m->oke_id : -1;
}

int okemodel_paint_no(const OkeModel *m)
{
    return m ? m->paint_no : 0;
}

Gmo *okemodel_paint_gmo(OkeModel *m)
{
    return m ? m->paint : NULL;
}

Gmo *okemodel_parts_gmo(OkeModel *m)
{
    return m ? m->parts : NULL;
}

int okemodel_paint_texture_count(const OkeModel *m)
{
    return m && m->paint ? paint_textures(m) : 0;
}

int okemodel_paint_palette(const OkeModel *m, int texture, uint32_t **drawn, uint32_t **source, uint32_t **mask)
{
    return m && m->paint ? paint_palette(m, texture, drawn, source, mask) : 0;
}

bool okemodel_paint_texture_painted(const OkeModel *m, int texture)
{
    return m && m->paint && texture_painted(m, texture);
}

void okemodel_capture(const OkeModel *m, GmoCaptureFn fn, void *user)
{
    if (!m)
        return;
    /* the model matrix kept by hand, not pushed: CRender's stack is only 8 deep and
     * this may run from inside a screen's drawing */
    ScePspFMatrix4 keep;
    gmo_set_capture(fn, user);
    sceGumMatrixMode(GU_MODEL);
    sceGumStoreMatrix(&keep);
    sceGumLoadIdentity();
    okemodel_draw(m, 0);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(&keep);
    gmo_set_capture(NULL, NULL);
}

void okemodel_repaint(OkeModel *m)
{
    if (m)
        m->painted = false;
}

int *okemodel_worn(OkeModel *m)
{
    return m ? &m->worn : NULL;
}

struct PaintSet **okemodel_own_paint(OkeModel *m)
{
    return m ? &m->own_paint : NULL;
}
