/* See gmo.h and docs/battle.md ("GMO notes").
 *
 * Chunks: u16 type, u16 header size, u32 chunk size, then for the structural types
 * (2 file, 3 model, 4 bone, 5 part, 6 mesh, 7 arrays, 8 material, 9 texture,
 * 0x0A image file, 0x0B motion) u32 child offset, u32 data offset and a name.
 * Data chunks (types 0x8000 and up) hold their values after the 8-byte header.
 * References are (type << 16) | flags | index.
 *
 * Motions (0x0B, the effects' animations): 0x80B1 the frame range (start, end),
 * 0x80B2 the frame rate, 0x80B4 the repeat mode (0 plays once; without it the
 * motion loops, as the thrusters do), and one 0x80B3 per animated value: the target
 * (a bone 0x41000 | n or a material 0x81000 | n), the channel (a bone's translate
 * 0x48, rotate 0x49 in x y z angles or 0x4B as a quaternion, scale 0x4C; a
 * material's diffuse 0x82 or ambient 0x85), and its curve (0xC0000 | n, the n-th
 * 0x0C of the motion). A curve (0x0C) holds its format (1 linear), the number of
 * values, the number of keys, a word that is 0, then each key's frame and values. */
#include "gmo.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gu.h"
#include "heap.h"
#include "picture.h"

typedef struct Arrays {
    uint32_t fmt;
    int count, stride;
    const uint8_t *verts;
} Arrays;

typedef struct Draw {
    int arrays; /* global index */
    int prim, n, count;
    const uint8_t *idx; /* n * count u16 indices (a patch: ucount * vcount) */
    bool patch;         /* 0x806A: a Bezier patch grid of ucount x vcount */
    int ucount, vcount;
} Draw;

typedef struct Mesh {
    int material;
    int first_draw, draws;
} Mesh;

typedef struct Part {
    char name[32];
    int first_mesh, meshes;
} Part;

#define BONE_PARTS 8

/* A bone can draw several parts: one 0x804E record each, drawn in order (the hardware
 * screen's part models, parts/hard/gmo/, have two on one bone). */
typedef struct Bone {
    int parent, n_draw;
    int part[BONE_PARTS];
    bool has_matrix;
    float m[16];
    /* The bone's own translate (0x8048), rotate (0x8049 angles or 0x804B a
     * quaternion) and scale (0x804C), used when it has no 0x8047 matrix. The effects'
     * motions change them. */
    bool has_trs;
    int rot_kind; /* 0 none, 1 angles x y z (radians), 2 quaternion x y z w */
    float t[3], r[4], s[3];
} Bone;

typedef struct Fcurve {
    int fmt, dims, keys;
    const uint8_t *data; /* keys x (frame, dims values), floats */
} Fcurve;

typedef struct Anim {
    int target_type, target; /* 4 bone or 8 material, and its index */
    int channel;             /* 0x48 0x49 0x4B 0x4C 0x82 0x85 */
    int curve;               /* global index into fcurves */
} Anim;

typedef struct Material {
    uint32_t diffuse; /* ABGR */
    /* The lit colours (used only while GU_LIGHTING is on): ambient 0x8085, specular
     * 0x8083 with its power, emission 0x8084. */
    uint32_t ambient, specular, emission;
    float power;
    int file;         /* image index, or -1 */
    bool hidden;      /* gmo_set_material_hidden */
    bool blend;       /* a layer's 0x8094 blend function */
    int blend_op, blend_src, blend_dst;
    bool no_depth_write; /* 0x8081 render state 5 (depth write) set to 0 */
} Material;

struct Gmo {
    uint8_t *data;
    float bounds[6];
    bool has_offset;
    float offset[3], scale[3];
    Arrays *arrays; int n_arrays;
    Draw *draws; int n_draws;
    Mesh *meshes; int n_meshes;
    Part *parts; int n_parts;
    Bone *bones; int n_bones;
    Material *materials; int n_materials;
    Picture **files; int n_files;
    const char **file_names; int n_file_names; /* each image's 0x8012 name, in data */
    const Gmo *tex_src;
    uint32_t tint; /* the model's colour, ABGR (CGmo +0x40); 0 = white */
    /* The first motion (the effects have one). */
    bool has_motion, motion_loops;
    float motion_start, motion_end, motion_rate;
    int motion_curve_base;
    Fcurve *fcurves; int n_fcurves;
    Anim *anims; int n_anims;
};

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static float rdf(const uint8_t *p)
{
    uint32_t u = rd32(p);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

#define PUSH(arr, n, item) \
    do { (arr) = SDL_realloc((arr), (size_t)((n) + 1) * sizeof *(arr)); (arr)[(n)++] = (item); } while (0)

static uint8_t to8(float f)
{
    return f <= 0.0f ? 0 : f >= 1.0f ? 255 : (uint8_t)(f * 255.0f + 0.5f);
}

typedef struct Ctx {
    Gmo *g;
    int part_arrays_base; /* global index of the current part's first arrays */
    int cur_mesh, cur_material, cur_bone;
    const char *path;
    int want_model, models_seen; /* gmo_load_model: only that model block (-1 all) */
} Ctx;

static void parse(Ctx *c, const uint8_t *p, const uint8_t *end, int parent_type);


/* A TIM2 image (the format's PSP form, which Sony's GMO runtime also takes): the
 * Software Setup models (parts/soft/gmo/) carry their labels this way. Header 16
 * bytes ("TIM2", version, format, u16 picture count); the first picture's header:
 * u32 total, CLUT and image sizes, u16 header size, u16 colours, u8 format, mipmaps,
 * CLUT type, image type, u16 width, height; then the pixels, then the CLUT. Only
 * what these files use is read: 4- or 8-bit indexes (types 4 / 5), one level, a
 * 32-bit CLUT (type 3, R G B A). The CLUT's alpha runs to 0x80 = opaque, as on the PS2:
 * the runtime makes it a * 255 / 128, at most 255 (FUN_08b5a658), and puts a
 * 256-colour CLUT back in order unless its type has bit 7 (FUN_08b5a888: in each group
 * of 32 the second and third 8 change places). */
static Picture *tim2_picture(const char *name, const uint8_t *d, int32_t size, const uint8_t *end)
{
    if (size < 16 + 48 || d + size > end)
        return NULL;
    const uint8_t *h = d + 16;
    uint32_t clut = rd32(h + 4), img = rd32(h + 8);
    uint16_t hs = rd16(h + 12), colours = rd16(h + 14);
    int clut_type = h[18], type = h[19], w = rd16(h + 20), ht = rd16(h + 22);
    if ((type != 4 && type != 5) || (clut_type & 0x3F) != 3 || w <= 0 || ht <= 0 ||
        16 + (int64_t)hs + img + clut > size || colours > 256 || clut < 4u * colours)
        return NULL;
    uint32_t pal[256] = {0};
    memcpy(pal, h + hs + img, 4u * colours);
    for (int i = 0; i < colours; i++) {
        uint32_t a = (pal[i] >> 24) * 255u >> 7;
        pal[i] = (pal[i] & 0xFFFFFFu) | (a < 255u ? a : 255u) << 24;
    }
    if (colours == 256 && !(clut_type & 0x80))
        for (int i = 8; i < 256; i += (i & 7) == 7 ? 25 : 1) {
            uint32_t t = pal[i];
            pal[i] = pal[i + 8];
            pal[i + 8] = t;
        }
    return picture_from_pixels(name, type, w, ht, h + hs, pal);
}

static void structural(Ctx *c, int type, const uint8_t *p, uint32_t size)
{
    Gmo *g = c->g;
    uint32_t child = rd32(p + 8);
    const char *name = (const char *)(p + 16);
    switch (type) {
    case 4: { /* bone */
        Bone b = {.parent = -1, .s = {1.0f, 1.0f, 1.0f}, .r = {0.0f, 0.0f, 0.0f, 1.0f}};
        PUSH(g->bones, g->n_bones, b);
        c->cur_bone = g->n_bones - 1;
        break;
    }
    case 5: { /* part */
        Part pt = {.first_mesh = g->n_meshes};
        SDL_strlcpy(pt.name, name, sizeof pt.name);
        PUSH(g->parts, g->n_parts, pt);
        /* The part's arrays come after its meshes, so they start at the current count;
         * the meshes' references are local to the part. */
        c->part_arrays_base = g->n_arrays;
        break;
    }
    case 6: { /* mesh */
        Mesh m = {.material = -1, .first_draw = g->n_draws};
        PUSH(g->meshes, g->n_meshes, m);
        g->parts[g->n_parts - 1].meshes++;
        c->cur_mesh = g->n_meshes - 1;
        break;
    }
    case 7: { /* arrays: format, count, morphs, flags, then the vertices */
        uint32_t data = rd32(p + 12);
        Arrays a = {rd32(p + data - 16), (int)rd32(p + data - 12), 0, p + data};
        if (a.count > 0)
            a.stride = (int)((size - data) / (uint32_t)a.count);
        PUSH(g->arrays, g->n_arrays, a);
        return;
    }
    case 8: { /* material */
        Material m = {.diffuse = 0xFFFFFFFF, .ambient = 0xFFFFFFFF, .specular = 0xFF000000u,
                      .emission = 0xFF000000u, .file = -1};
        PUSH(g->materials, g->n_materials, m);
        c->cur_material = g->n_materials - 1;
        break;
    }
    case 0x0A: { /* image file: 0x8012 name, 0x8013 u32 size + GIM */
        const uint8_t *q = p + child, *e = p + size;
        Picture *pic = NULL;
        const char *name = "";
        while (q + 8 <= e) {
            uint32_t sz = rd32(q + 4);
            if (sz < 8 || q + sz > e)
                break;
            if (rd16(q) == 0x8012 && sz > 8 && memchr(q + 8, 0, sz - 8))
                name = (const char *)q + 8;
            if (rd16(q) == 0x8013 && sz > 12 && sz >= 12 + 4 && !memcmp(q + 12, "TIM2", 4))
                pic = tim2_picture(c->path, q + 12, (int32_t)rd32(q + 8), q + sz);
            else if (rd16(q) == 0x8013 && sz > 12)
                /* palette-only GIMs too: an OKE paint file's second half */
                pic = picture_from_memory_any(c->path, q + 12, (int32_t)rd32(q + 8));
            q += sz;
        }
        PUSH(g->files, g->n_files, pic);
        PUSH(g->file_names, g->n_file_names, name);
        return;
    }
    case 0x0B: /* motion: only the first */
        if (g->has_motion)
            return;
        g->has_motion = true;
        g->motion_loops = true; /* no 0x80B4: repeat */
        g->motion_rate = 30.0f;
        g->motion_curve_base = g->n_fcurves;
        break;
    case 0x0C: { /* curve: after the header, format, values, keys, a 0, then the keys */
        uint32_t data = rd16(p + 2);
        Fcurve f = {0, 0, 0, NULL};
        if (data + 16 <= size) {
            f.fmt = (int)rd32(p + data);
            f.dims = (int)rd32(p + data + 4);
            f.keys = (int)rd32(p + data + 8);
            f.data = p + data + 16; /* after a fourth word, 0 in every file */
            if (f.dims < 1 || f.dims > 4 || f.keys < 0 ||
                (uint64_t)f.keys * (uint64_t)(f.dims + 1) * 4u > size - data - 16)
                f.keys = 0;
        }
        PUSH(g->fcurves, g->n_fcurves, f);
        return;
    }
    default:
        break;
    }
    parse(c, p + child, p + size, type);
}

static void value(Ctx *c, int type, const uint8_t *v, uint32_t len, int parent_type)
{
    Gmo *g = c->g;
    switch (type) {
    case 0x8014: /* bounding box */
        if (parent_type == 3 && len >= 24)
            for (int i = 0; i < 6; i++)
                g->bounds[i] = rdf(v + 4 * i);
        break;
    case 0x8015: /* vertex offset: mask, offset xyz, scale xyz */
        if (len >= 28 && (rd32(v) & 0x180)) {
            g->has_offset = true;
            for (int i = 0; i < 3; i++) {
                g->offset[i] = rdf(v + 4 + 4 * i);
                g->scale[i] = rdf(v + 16 + 4 * i);
            }
        }
        break;
    case 0x8041: /* bone: parent */
        if (parent_type == 4)
            g->bones[c->cur_bone].parent = (int)(rd32(v) & 0xFFF);
        break;
    case 0x8047: /* bone: local matrix */
        if (parent_type == 4 && len >= 64) {
            Bone *b = &g->bones[c->cur_bone];
            for (int i = 0; i < 16; i++)
                b->m[i] = rdf(v + 4 * i);
            b->has_matrix = true;
        }
        break;
    case 0x8048: /* bone: translate */
    case 0x804C: /* bone: scale */
        if (parent_type == 4 && len >= 12) {
            Bone *b = &g->bones[c->cur_bone];
            float *dst = type == 0x8048 ? b->t : b->s;
            for (int i = 0; i < 3; i++)
                dst[i] = rdf(v + 4 * i);
            b->has_trs = true;
        }
        break;
    case 0x8049: /* bone: rotate, x y z angles */
    case 0x804B: /* bone: rotate, a quaternion */
        if (parent_type == 4 && len >= (type == 0x804B ? 16u : 12u)) {
            Bone *b = &g->bones[c->cur_bone];
            b->rot_kind = type == 0x804B ? 2 : 1;
            for (int i = 0; i < (type == 0x804B ? 4 : 3); i++)
                b->r[i] = rdf(v + 4 * i);
            b->has_trs = true;
        }
        break;
    case 0x80B1: /* motion: frame range */
        if (parent_type == 0x0B && len >= 8 && g->motion_curve_base == g->n_fcurves) {
            g->motion_start = rdf(v);
            g->motion_end = rdf(v + 4);
        }
        break;
    case 0x80B2: /* motion: frame rate */
        if (parent_type == 0x0B && len >= 4 && rdf(v) > 0.0f && g->motion_curve_base == g->n_fcurves)
            g->motion_rate = rdf(v);
        break;
    case 0x80B4: /* motion: repeat mode (0 once) */
        if (parent_type == 0x0B && len >= 4 && g->motion_curve_base == g->n_fcurves)
            g->motion_loops = rd32(v) != 0;
        break;
    case 0x80B3: /* motion: animate (target, channel, 0, curve) */
        if (parent_type == 0x0B && len >= 16 && g->motion_curve_base == g->n_fcurves) {
            uint32_t tgt = rd32(v), crv = rd32(v + 12);
            Anim a = {(int)(tgt >> 16) & 0xFF, (int)(tgt & 0xFFF), (int)rd32(v + 4),
                      g->motion_curve_base + (int)(crv & 0xFFF)};
            PUSH(g->anims, g->n_anims, a);
        }
        break;
    case 0x804E: /* bone: draws a part */
        if (parent_type == 4 && g->bones[c->cur_bone].n_draw < BONE_PARTS) {
            Bone *b = &g->bones[c->cur_bone];
            b->part[b->n_draw++] = (int)(rd32(v) & 0xFFF);
        }
        break;
    case 0x8061: /* mesh: material */
        if (parent_type == 6)
            g->meshes[c->cur_mesh].material = (int)(rd32(v) & 0xFFF);
        break;
    case 0x8066: { /* mesh: draw arrays (arrays ref, primitive, n, count, indices) */
        if (parent_type != 6 || len < 16)
            break;
        Draw d = {c->part_arrays_base + (int)(rd32(v) & 0xFFF), (int)rd32(v + 4), (int)rd32(v + 8),
                  (int)rd32(v + 12), v + 16, false, 0, 0};
        if ((uint32_t)(d.n * d.count * 2) + 16 > len)
            break;
        PUSH(g->draws, g->n_draws, d);
        g->meshes[c->cur_mesh].draws++;
        break;
    }
    case 0x806A: { /* mesh: draw a Bezier patch (arrays ref, a word the GMO runtime
                    * doesn't send, ucount, vcount, then the control points' indices);
                    * the runtime copies the points by index and sends BEZIER with the
                    * two counts (FUN_08b67d90's draw list, the 0x6A case) */
        if (parent_type != 6 || len < 16)
            break;
        Draw d = {c->part_arrays_base + (int)(rd32(v) & 0xFFF), 0, 0, 1, v + 16, true, (int)rd32(v + 8),
                  (int)rd32(v + 12)};
        if (d.ucount < 4 || d.vcount < 4 || d.ucount > 64 || d.vcount > 64 ||
            (uint32_t)(d.ucount * d.vcount * 2) + 16 > len)
            break;
        PUSH(g->draws, g->n_draws, d);
        g->meshes[c->cur_mesh].draws++;
        break;
    }
    case 0x8082: /* material: diffuse RGBA */
        if (parent_type == 8 && len >= 16)
            g->materials[c->cur_material].diffuse = (uint32_t)to8(rdf(v + 12)) << 24 |
                                                    (uint32_t)to8(rdf(v + 8)) << 16 |
                                                    (uint32_t)to8(rdf(v + 4)) << 8 | to8(rdf(v));
        break;
    case 0x8083: /* material: specular RGBA, then the power */
    case 0x8084: /* material: emission RGBA */
    case 0x8085: /* material: ambient RGBA */
        if (parent_type == 8 && c->cur_material >= 0 && len >= 16) {
            Material *m = &g->materials[c->cur_material];
            uint32_t col = (uint32_t)to8(rdf(v + 12)) << 24 | (uint32_t)to8(rdf(v + 8)) << 16 |
                           (uint32_t)to8(rdf(v + 4)) << 8 | to8(rdf(v));
            if (type == 0x8083) {
                m->specular = col;
                if (len >= 20)
                    m->power = rdf(v + 16);
            } else if (type == 0x8084) {
                m->emission = col;
            } else {
                m->ambient = col;
            }
        }
        break;
    case 0x8081: /* material: render state (state, value); 5 is the depth write (assumed:
                  * it comes only with the 0x8094 blends, as on a glow) */
        if (parent_type == 8 && c->cur_material >= 0 && len >= 8 && rd32(v) == 5)
            g->materials[c->cur_material].no_depth_write = rd32(v + 4) == 0;
        break;
    case 0x8094: /* texture layer: blend function (op, source, destination) */
        if (parent_type == 9 && c->cur_material >= 0 && len >= 12) {
            Material *m = &g->materials[c->cur_material];
            m->blend = true;
            m->blend_op = (int)rd32(v);
            m->blend_src = (int)rd32(v + 4);
            m->blend_dst = (int)rd32(v + 8);
        }
        break;
    case 0x8091: /* texture: image file */
        if (parent_type == 9 && c->cur_material >= 0)
            g->materials[c->cur_material].file = (int)(rd32(v) & 0xFFF);
        break;
    default:
        break;
    }
}

static void parse(Ctx *c, const uint8_t *p, const uint8_t *end, int parent_type)
{
    while (p + 8 <= end) {
        int type = rd16(p);
        uint32_t size = rd32(p + 4);
        if (size < 8 || p + size > end)
            return;
        if (type == 3 && c->want_model >= 0 && c->models_seen++ != c->want_model) {
            p += size; /* another model block */
            continue;
        }
        if (type & 0x8000)
            value(c, type, p + 8, size - 8, parent_type);
        else if (type >= 2 && type <= 0x0C)
            structural(c, type, p, size);
        p += size;
    }
}

static Gmo *load(const char *path, int model);

Gmo *gmo_load(const char *path)
{
    return load(path, -1);
}

Gmo *gmo_load_model(const char *path, int model)
{
    return model < 0 ? NULL : load(path, model);
}

static Gmo *load(const char *path, int model)
{
    if (!path)
        return NULL;
    int32_t size = fileio_file_size(path);
    if (size < 32) {
        SDL_Log("[gmo] %s not found", path);
        return NULL;
    }
    Gmo *g = SDL_calloc(1, sizeof *g);
    g->data = heap_alloc(&g_default_heap, (uint32_t)size, 16, "model", 0);
    if (!g->data || fileio_read_file(path, g->data, (uint32_t)size) != size ||
        memcmp(g->data, "OMG.00.1PSP", 11) != 0) {
        SDL_Log("[gmo] %s: can't read or not a GMO file", path);
        gmo_free(g);
        return NULL;
    }
    Ctx c = {g, 0, -1, -1, -1, path, model, 0};
    parse(&c, g->data + 16, g->data + size, 0);
    if (model >= 0 && c.models_seen <= model) {
        SDL_Log("[gmo] %s has no model %d", path, model);
        gmo_free(g);
        return NULL;
    }
    SDL_Log("[gmo] %s: %d bones, %d parts, %d meshes, %d arrays, %d materials, %d images", path, g->n_bones,
            g->n_parts, g->n_meshes, g->n_arrays, g->n_materials, g->n_files);
    return g;
}

void gmo_free(Gmo *g)
{
    if (!g)
        return;
    for (int i = 0; i < g->n_files; i++)
        picture_release(g->files[i]);
    SDL_free(g->arrays);
    SDL_free(g->draws);
    SDL_free(g->meshes);
    SDL_free(g->parts);
    SDL_free(g->bones);
    SDL_free(g->materials);
    SDL_free(g->files);
    SDL_free(g->file_names);
    SDL_free(g->fcurves);
    SDL_free(g->anims);
    if (g->data)
        heap_free(&g_default_heap, g->data);
    SDL_free(g);
}

void gmo_use_textures_from(Gmo *g, const Gmo *textures)
{
    if (g)
        g->tex_src = textures;
}

int gmo_part_count(const Gmo *g)
{
    return g ? g->n_parts : 0;
}

int gmo_find_picture(const Gmo *g, const char *name)
{
    size_t len = strlen(name);
    for (int i = 0; g && i < g->n_file_names; i++) {
        const char *n = g->file_names[i];
        /* "EMBLEM01" names "EMBLEM01.bmp": the name up to its extension */
        if (g->files[i] && SDL_strncasecmp(n, name, len) == 0 && (n[len] == 0 || n[len] == '.'))
            return i;
    }
    return -1;
}

int gmo_material_count(const Gmo *g)
{
    return g ? g->n_materials : 0;
}

int gmo_material_file(const Gmo *g, int material)
{
    return g && material >= 0 && material < g->n_materials ? g->materials[material].file : -1;
}

void gmo_set_material_hidden(Gmo *g, int material, bool hidden)
{
    if (g && material >= 0 && material < g->n_materials)
        g->materials[material].hidden = hidden;
}

uint32_t gmo_tint(const Gmo *g)
{
    return g && g->tint ? g->tint : 0xFFFFFFFFu;
}

void gmo_set_tint(Gmo *g, uint32_t abgr)
{
    if (g)
        g->tint = abgr == 0xFFFFFFFF ? 0 : abgr;
}

void gmo_set_material_color(Gmo *g, int material, uint32_t abgr)
{
    if (g && material >= 0 && material < g->n_materials)
        g->materials[material].diffuse = abgr;
}

void gmo_set_material_specular(Gmo *g, int material, uint32_t abgr, float power)
{
    if (g && material >= 0 && material < g->n_materials) {
        g->materials[material].specular = abgr;
        g->materials[material].power = power;
    }
}

uint32_t gmo_material_specular(const Gmo *g, int material)
{
    return g && material >= 0 && material < g->n_materials ? g->materials[material].specular : 0;
}

uint32_t gmo_material_color(const Gmo *g, int material)
{
    return g && material >= 0 && material < g->n_materials ? g->materials[material].diffuse : 0;
}

bool gmo_material_hidden(const Gmo *g, int material)
{
    return g && material >= 0 && material < g->n_materials && g->materials[material].hidden;
}

int gmo_picture_count(const Gmo *g)
{
    return g ? g->n_files : 0;
}

Picture *gmo_picture(const Gmo *g, int i)
{
    return g && i >= 0 && i < g->n_files ? g->files[i] : NULL;
}

const char *gmo_part_name(const Gmo *g, int part)
{
    return g && part >= 0 && part < g->n_parts ? g->parts[part].name : "";
}

int gmo_find_part(const Gmo *g, const char *name)
{
    for (int i = 0; g && i < g->n_parts; i++)
        if (!SDL_strcasecmp(g->parts[i].name, name))
            return i;
    return -1;
}

void gmo_bounds(const Gmo *g, float out[6])
{
    memcpy(out, g->bounds, sizeof g->bounds);
}

static Picture *material_picture(const Gmo *g, const Material *m)
{
    if (m->file < 0)
        return NULL;
    if (m->file < g->n_files && g->files[m->file])
        return g->files[m->file];
    const Gmo *t = g->tex_src;
    if (t && m->file < t->n_files)
        return t->files[m->file];
    return NULL;
}

/* A GMO blend factor (0 zero, 1 one, 2/3 source colour and its inverse, 4/5
 * destination colour, 6/7 source alpha, 8/9 destination alpha: the order seen on the
 * disc's glows, 0 / 6 / 1, an additive blend; the numbering is assumed) as the GE's
 * source or destination factor; ONE and ZERO are the fixed colour. */
static int blend_factor(int f, bool dst, uint32_t *fix)
{
    switch (f) {
    case 0: *fix = 0; return 10;
    case 1: *fix = 0xFFFFFFFF; return 10;
    case 2: case 3: return dst ? f - 2 : (*fix = 0xFFFFFFFF, 10);
    case 4: case 5: return dst ? (*fix = 0xFFFFFFFF, 10) : f - 4;
    case 6: case 7: case 8: case 9: return f - 4;
    default: *fix = 0xFFFFFFFF; return 10;
    }
}

static void material_blend_on(const Material *m, int *was_blend, int *was_mask)
{
    *was_blend = sceGuGetStatus(GU_BLEND);
    *was_mask = gu_depth_mask();
    uint32_t fa = 0xFFFFFFFF, fb = 0xFFFFFFFF;
    int src = blend_factor(m->blend_src, false, &fa), dst = blend_factor(m->blend_dst, true, &fb);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(m->blend_op, src, dst, fa, fb);
    if (m->no_depth_write)
        sceGuDepthMask(1);
}

static void material_blend_off(int was_blend, int was_mask)
{
    sceGuBlendFunc(0, 2, 3, 0xFFFFFFFF, 0xFFFFFFFF); /* back to the alpha blend (CPicture mode 1) */
    if (!was_blend)
        sceGuDisable(GU_BLEND);
    sceGuDepthMask(was_mask);
}

static uint32_t mul_abgr(uint32_t a, uint32_t b)
{
    uint32_t r = 0;
    for (int sh = 0; sh < 32; sh += 8)
        r |= ((a >> sh & 0xFF) * (b >> sh & 0xFF) / 255) << sh;
    return r;
}

/* The GMO runtime's texture set-up (FUN_08b58d64): the GE takes only power-of-two
 * texture sizes, so a picture of another size (the Hades body's 144 x 48 and
 * 192 x 80 panels, the 48-pixel-wide ones) is bound as the next power of two up, and
 * the runtime scales the model's UVs (0 to 1 across the picture) by width / that
 * power of two and height / its own, so they stay on the picture. Without it the far
 * part of the face samples past the picture's right and bottom edges. */
static int next_pow2(int v)
{
    int p = 1;
    while (p < v)
        p <<= 1;
    return p;
}

void gmo_texture_scale(const Picture *pic, float *su, float *sv)
{
    int w = picture_width(pic), h = picture_height(pic);
    *su = w > 0 ? (float)w / (float)next_pow2(w) : 1.0f;
    *sv = h > 0 ? (float)h / (float)next_pow2(h) : 1.0f;
}


/* ---- capturing the triangles instead of drawing them (port: the paint bake) ---- */

static GmoCaptureFn g_capture;
static void *g_capture_user;

void gmo_set_capture(GmoCaptureFn fn, void *user)
{
    g_capture = fn;
    g_capture_user = user;
}

static int align_up(int v, int a)
{
    return (v + a - 1) & -a;
}

static float vcomp(const uint8_t *p, int fmt, int i, bool is_signed)
{
    switch (fmt) {
    case 1: return is_signed ? ((const int8_t *)p)[i] / 127.0f : p[i] / 128.0f;
    case 2: return is_signed ? ((const int16_t *)p)[i] / 32767.0f : ((const uint16_t *)p)[i] / 32768.0f;
    case 3: { float f; memcpy(&f, p + 4 * i, 4); return f; }
    default: return 0.0f;
    }
}

/* A GE vertex (the layout the GE reads, vertex type bits): its texture coordinates
 * and position, both as stored. */
static void capture_vertex(uint32_t t, const uint8_t *base, int index, float uv[2], float pos[3])
{
    static const int sz[] = {0, 1, 2, 4}, csz[] = {0, 0, 0, 0, 2, 2, 2, 4};
    int tc = t & 3, col = (t >> 2) & 7, nrm = (t >> 5) & 3, ps = (t >> 7) & 3, wgt = (t >> 9) & 3;
    int wcount = ((t >> 14) & 7) + 1;
    int off = 0, maxa = 1, tc_off = 0, pos_off = 0;
    if (wgt) {
        off = align_up(off, sz[wgt]) + sz[wgt] * wcount;
        maxa = SDL_max(maxa, sz[wgt]);
    }
    if (tc) {
        off = align_up(off, sz[tc]);
        tc_off = off;
        off += sz[tc] * 2;
        maxa = SDL_max(maxa, sz[tc]);
    }
    if (col) {
        off = align_up(off, csz[col]) + csz[col];
        maxa = SDL_max(maxa, csz[col]);
    }
    if (nrm) {
        off = align_up(off, sz[nrm]) + sz[nrm] * 3;
        maxa = SDL_max(maxa, sz[nrm]);
    }
    off = align_up(off, sz[ps]);
    pos_off = off;
    off += sz[ps] * 3;
    maxa = SDL_max(maxa, sz[ps]);
    int size = align_up(off, maxa);
    const uint8_t *v = base + (size_t)index * (size_t)size;
    uv[0] = tc ? vcomp(v + tc_off, tc, 0, false) : 0.0f;
    uv[1] = tc ? vcomp(v + tc_off, tc, 1, false) : 0.0f;
    for (int i = 0; i < 3; i++)
        pos[i] = vcomp(v + pos_off, ps, i, true);
}

static void capture_mesh(const Gmo *g, const Mesh *m)
{
    if (m->material < 0 || m->material >= g->n_materials || g->materials[m->material].hidden)
        return;
    int file = g->materials[m->material].file;
    ScePspFMatrix4 mm;
    sceGumMatrixMode(GU_MODEL);
    sceGumStoreMatrix(&mm);
    const float *M = (const float *)&mm; /* column-major */
    for (int di = 0; di < m->draws; di++) {
        const Draw *d = &g->draws[m->first_draw + di];
        if (d->arrays < 0 || d->arrays >= g->n_arrays || d->patch || (d->prim != 3 && d->prim != 4))
            continue;
        const Arrays *a = &g->arrays[d->arrays];
        for (int s = 0; s < d->count; s++) {
            const uint8_t *ix = d->idx + (size_t)s * (size_t)d->n * 2;
            float uv[3][2], p[3][3], w[3][3];
            for (int k = 0; k + 2 < d->n; k += d->prim == 3 ? 3 : 1) {
                int id[3] = {rd16(ix + 2 * k), rd16(ix + 2 * (k + 1)), rd16(ix + 2 * (k + 2))};
                if (d->prim == 4 && (k & 1)) { int t = id[0]; id[0] = id[1]; id[1] = t; }
                for (int j = 0; j < 3; j++) {
                    capture_vertex(a->fmt, a->verts, id[j], uv[j], p[j]);
                    for (int r = 0; r < 3; r++)
                        w[j][r] = M[r] * p[j][0] + M[4 + r] * p[j][1] + M[8 + r] * p[j][2] + M[12 + r];
                }
                g_capture(g_capture_user, file, w, uv);
            }
        }
    }
}

static void draw_part_now(const Gmo *g, int part)
{
    const Part *pt = &g->parts[part];
    if (g_capture) {
        for (int mi = 0; mi < pt->meshes; mi++)
            capture_mesh(g, &g->meshes[pt->first_mesh + mi]);
        return;
    }
    for (int mi = 0; mi < pt->meshes; mi++) {
        const Mesh *m = &g->meshes[pt->first_mesh + mi];
        uint32_t color = 0xFFFFFFFF;
        Picture *pic = NULL;
        const Material *mat = NULL;
        if (m->material >= 0 && m->material < g->n_materials) {
            mat = &g->materials[m->material];
            if (mat->hidden)
                continue;
            color = mat->diffuse;
            pic = material_picture(g, mat);
        }
        int was_blend = 0, was_mask = 0;
        if (mat && mat->blend)
            material_blend_on(mat, &was_blend, &was_mask);
        if (pic) {
            sceGuEnable(GU_TEXTURE_2D);
            picture_bind(pic);
            float su, sv;
            gmo_texture_scale(pic, &su, &sv);
            sceGuTexScale(su, sv);
            sceGuTexOffset(0.0f, 0.0f);
            sceGuTexWrap(0, 0);
        } else {
            sceGuDisable(GU_TEXTURE_2D);
        }
        bool tint_blend = false;
        if (g->tint) {
            color = mul_abgr(color, g->tint);
            if ((color >> 24) < 0xFF && !(mat && mat->blend) && !sceGuGetStatus(GU_BLEND)) {
                sceGuEnable(GU_BLEND);
                sceGuBlendFunc(0, 2, 3, 0xFFFFFFFF, 0xFFFFFFFF);
                tint_blend = true;
            }
        }
        sceGuColor(color);
        if (mat && sceGuGetStatus(GU_LIGHTING)) {
            /* Lit, the material's colours as the GMO runtime sends them (FUN_08b64170:
             * diffuse, specular, ambient, the power, and the separate specular mode for
             * a textured layer). The alpha stays the diffuse's, which the port's own
             * emblem and fade changes set. */
            uint32_t amb = g->tint ? mul_abgr(mat->ambient, g->tint) : mat->ambient; /* the tint too */
            sceGuModelColor(mat->emission, amb, color, mat->specular);
            sceGuMaterial(GU_AMBIENT, (amb & 0xFFFFFF) | (color & 0xFF000000u));
            sceGuSpecular(mat->power);
            sceGuLightMode(pic ? 1 : 0);
        }
        for (int di = 0; di < m->draws; di++) {
            const Draw *d = &g->draws[m->first_draw + di];
            if (d->arrays < 0 || d->arrays >= g->n_arrays)
                continue;
            const Arrays *a = &g->arrays[d->arrays];
            int vtype = (int)(a->fmt & 0x007FFFFF);
            if (d->patch) /* the patch division is the caller's (sceGuPatchDivision) */
                sceGuDrawBezier(vtype, d->ucount, d->vcount, d->idx, a->verts);
            else
                for (int s = 0; s < d->count; s++)
                    sceGuDrawArray(d->prim, vtype, d->n, d->idx + (size_t)s * (size_t)d->n * 2, a->verts);
        }
        if (mat && mat->blend)
            material_blend_off(was_blend, was_mask);
        if (tint_blend)
            sceGuDisable(GU_BLEND);
    }
}

static void with_offset(const Gmo *g)
{
    if (!g->has_offset)
        return;
    ScePspFVector3 t = {g->offset[0], g->offset[1], g->offset[2]};
    ScePspFVector3 s = {g->scale[0], g->scale[1], g->scale[2]};
    sceGumTranslate(&t);
    sceGumScale(&s);
}

void gmo_draw_part(const Gmo *g, int part)
{
    if (!g || part < 0 || part >= g->n_parts)
        return;
    sceGumPushMatrix();
    with_offset(g);
    sceGumUpdateMatrix();
    draw_part_now(g, part);
    sceGumPopMatrix();
}

/* translate x rotate x scale, column-major. Angles: z, then y, then x, as libgum's
 * RotateZYX multiplies them in (M = Rz Ry Rx). */
static void bone_trs_matrix(const Bone *b, float m[16])
{
    float r[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; /* columns */
    if (b->rot_kind == 1) {
        float cx = cosf(b->r[0]), sx = sinf(b->r[0]), cy = cosf(b->r[1]), sy = sinf(b->r[1]);
        float cz = cosf(b->r[2]), sz = sinf(b->r[2]);
        /* Rz Ry Rx, by columns */
        r[0] = cz * cy;  r[1] = sz * cy;  r[2] = -sy;
        r[3] = cz * sy * sx - sz * cx;  r[4] = sz * sy * sx + cz * cx;  r[5] = cy * sx;
        r[6] = cz * sy * cx + sz * sx;  r[7] = sz * sy * cx - cz * sx;  r[8] = cy * cx;
    } else if (b->rot_kind == 2) {
        float x = b->r[0], y = b->r[1], z = b->r[2], w = b->r[3];
        float n = x * x + y * y + z * z + w * w;
        if (n > 1e-8f) {
            float k = 2.0f / n;
            r[0] = 1 - k * (y * y + z * z);  r[1] = k * (x * y + z * w);  r[2] = k * (x * z - y * w);
            r[3] = k * (x * y - z * w);  r[4] = 1 - k * (x * x + z * z);  r[5] = k * (y * z + x * w);
            r[6] = k * (x * z + y * w);  r[7] = k * (y * z - x * w);  r[8] = 1 - k * (x * x + y * y);
        }
    }
    for (int c = 0; c < 3; c++) {
        for (int i = 0; i < 3; i++)
            m[c * 4 + i] = r[c * 3 + i] * b->s[c];
        m[c * 4 + 3] = 0.0f;
    }
    m[12] = b->t[0];
    m[13] = b->t[1];
    m[14] = b->t[2];
    m[15] = 1.0f;
}

static void draw_bone(const Gmo *g, int bone, int depth)
{
    const Bone *b = &g->bones[bone];
    sceGumPushMatrix();
    if (b->has_matrix) {
        sceGumMultMatrix((const ScePspFMatrix4 *)b->m);
    } else if (b->has_trs) {
        ScePspFMatrix4 m;
        bone_trs_matrix(b, m.m);
        sceGumMultMatrix(&m);
    }
    for (int i = 0; i < b->n_draw; i++)
        if (b->part[i] >= 0 && b->part[i] < g->n_parts)
            gmo_draw_part(g, b->part[i]);
    for (int i = 0; i < g->n_bones && depth < 32; i++)
        if (g->bones[i].parent == bone && i != bone)
            draw_bone(g, i, depth + 1);
    sceGumPopMatrix();
}

static bool bone_draws_part(const Bone *b, int part)
{
    for (int i = 0; i < b->n_draw; i++)
        if (b->part[i] == part)
            return true;
    return false;
}

/* draw_bone for gmo_draw_scenery: `hide` bones draw nothing (their children still
 * do), `as` >= 0 replaces every part a bone draws. */
static void draw_bone_as(const Gmo *g, int bone, int depth, int as, bool hide_not0)
{
    const Bone *b = &g->bones[bone];
    sceGumPushMatrix();
    if (b->has_matrix) {
        sceGumMultMatrix((const ScePspFMatrix4 *)b->m);
    } else if (b->has_trs) {
        ScePspFMatrix4 m;
        bone_trs_matrix(b, m.m);
        sceGumMultMatrix(&m);
    }
    if (!(hide_not0 && !bone_draws_part(b, 0)))
        for (int i = 0; i < b->n_draw; i++) {
            int p = as >= 0 ? as : b->part[i];
            if (b->part[i] >= 0 && p < g->n_parts)
                gmo_draw_part(g, p);
        }
    for (int i = 0; i < g->n_bones && depth < 32; i++)
        if (g->bones[i].parent == bone && i != bone)
            draw_bone_as(g, i, depth + 1, as, hide_not0);
    sceGumPopMatrix();
}

void gmo_draw_scenery(const Gmo *g, int state)
{
    if (!g)
        return;
    if (g->n_parts <= 1 || g->n_bones == 0) {
        gmo_draw(g);
        return;
    }
    int c[3] = {0, 0, 0};
    for (int i = 0; i < g->n_bones; i++)
        for (int k = 0; k < 3; k++)
            c[k] += bone_draws_part(&g->bones[i], k);
    bool all_to0 = c[0] < 1 && c[1] > 0, hide_not0 = c[0] >= 1 && c[1] > 0;
    int as = state >= 1 ? 1 : all_to0 ? 0 : -1;
    for (int i = 0; i < g->n_bones; i++)
        if (g->bones[i].parent < 0)
            draw_bone_as(g, i, 0, as, hide_not0);
}

int gmo_bone_draws(const Gmo *g, int bone)
{
    return g && bone >= 0 && bone < g->n_bones ? g->bones[bone].n_draw : 0;
}

void gmo_draw(const Gmo *g)
{
    if (!g)
        return;
    if (g->n_bones == 0) {
        for (int i = 0; i < g->n_parts; i++)
            gmo_draw_part(g, i);
        return;
    }
    for (int i = 0; i < g->n_bones; i++)
        if (g->bones[i].parent < 0)
            draw_bone(g, i, 0);
}

bool gmo_has_motion(const Gmo *g)
{
    return g && g->has_motion;
}

float gmo_motion_length(const Gmo *g)
{
    return g && g->has_motion ? (g->motion_end - g->motion_start) / g->motion_rate : 0.0f;
}

bool gmo_motion_loops(const Gmo *g)
{
    return g && g->has_motion && g->motion_loops;
}

/* A curve's values at `frame`: linear between keys, held before the first and
 * after the last. Formats other than linear are taken as linear (none of the
 * battle effects use another). */
static void curve_at(const Fcurve *f, float frame, float out[4])
{
    int stride = f->dims + 1;
    for (int d = 0; d < f->dims; d++)
        out[d] = 0.0f;
    if (f->keys <= 0)
        return;
    const uint8_t *k0 = f->data, *k1 = f->data;
    for (int k = 0; k < f->keys; k++) {
        const uint8_t *kk = f->data + (size_t)k * (size_t)stride * 4;
        if (rdf(kk) <= frame)
            k0 = k1 = kk;
        if (rdf(kk) > frame) {
            k1 = kk;
            if (k == 0)
                k0 = kk;
            break;
        }
    }
    float f0 = rdf(k0), f1 = rdf(k1), t = f1 > f0 ? (frame - f0) / (f1 - f0) : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    for (int d = 0; d < f->dims; d++) {
        float a = rdf(k0 + 4 + 4 * d), b = rdf(k1 + 4 + 4 * d);
        out[d] = a + (b - a) * t;
    }
}

static uint32_t abgr_of(const float c[4])
{
    return (uint32_t)to8(c[3]) << 24 | (uint32_t)to8(c[2]) << 16 | (uint32_t)to8(c[1]) << 8 | to8(c[0]);
}

void gmo_set_motion_time(Gmo *g, float seconds)
{
    if (!g || !g->has_motion)
        return;
    float len = g->motion_end - g->motion_start, frame = seconds * g->motion_rate;
    if (g->motion_loops && len > 0.0f)
        frame = fmodf(frame, len);
    else if (frame > len)
        frame = len;
    frame += g->motion_start;
    for (int i = 0; i < g->n_anims; i++) {
        const Anim *a = &g->anims[i];
        if (a->curve < 0 || a->curve >= g->n_fcurves)
            continue;
        float v[4];
        const Fcurve *f = &g->fcurves[a->curve];
        curve_at(f, frame, v);
        if (a->target_type == 4 && a->target < g->n_bones) {
            Bone *b = &g->bones[a->target];
            if (a->channel == 0x48 && f->dims >= 3)
                memcpy(b->t, v, sizeof b->t);
            else if (a->channel == 0x4C && f->dims >= 3)
                memcpy(b->s, v, sizeof b->s);
            else if ((a->channel == 0x49 && f->dims >= 3) || (a->channel == 0x4B && f->dims >= 4)) {
                b->rot_kind = a->channel == 0x4B ? 2 : 1;
                memcpy(b->r, v, sizeof b->r);
            }
        } else if (a->target_type == 8 && a->target < g->n_materials && f->dims >= 4) {
            Material *m = &g->materials[a->target];
            if (a->channel == 0x82)
                m->diffuse = abgr_of(v);
            else if (a->channel == 0x85)
                m->ambient = abgr_of(v);
        }
    }
}

bool gmo_bone_trs(const Gmo *g, int bone, float t[3], float r[4], float s[3])
{
    if (!g || bone < 0 || bone >= g->n_bones)
        return false;
    const Bone *b = &g->bones[bone];
    memcpy(t, b->t, sizeof b->t);
    memcpy(r, b->r, sizeof b->r);
    memcpy(s, b->s, sizeof b->s);
    return true;
}

