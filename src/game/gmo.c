/* See gmo.h and docs/battle.md ("GMO notes").
 *
 * Chunks: u16 type, u16 header size, u32 chunk size, then for the structural types
 * (2 file, 3 model, 4 bone, 5 part, 6 mesh, 7 arrays, 8 material, 9 texture,
 * 0x0A image file, 0x0B motion) u32 child offset, u32 data offset and a name.
 * Data chunks (types 0x8000 and up) hold their values after the 8-byte header.
 * References are (type << 16) | flags | index. */
#include "gmo.h"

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
    const uint8_t *idx; /* n * count u16 indices */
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
} Bone;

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
} Ctx;

static void parse(Ctx *c, const uint8_t *p, const uint8_t *end, int parent_type);


/* A TIM2 image (the format's PSP form, which Sony's GMO runtime also takes): the
 * Software Setup models (parts/soft/gmo/) carry their labels this way. Header 16
 * bytes ("TIM2", version, format, u16 picture count); the first picture's header:
 * u32 total, CLUT and image sizes, u16 header size, u16 colours, u8 format, mipmaps,
 * CLUT type, image type, u16 width, height; then the pixels, then the CLUT. Only
 * what these files use is read: 4- or 8-bit indexes (types 4 / 5), one level, a
 * 32-bit CLUT (type 3, R G B A with A 0-255) in order. */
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
    return picture_from_pixels(name, type, w, ht, h + hs, pal);
}

static void structural(Ctx *c, int type, const uint8_t *p, uint32_t size)
{
    Gmo *g = c->g;
    uint32_t child = rd32(p + 8);
    const char *name = (const char *)(p + 16);
    switch (type) {
    case 4: { /* bone */
        Bone b = {.parent = -1};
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
    case 0x0B: /* motion: not used yet */
        return;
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
                  (int)rd32(v + 12), v + 16};
        if ((uint32_t)(d.n * d.count * 2) + 16 > len)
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
        if (type & 0x8000)
            value(c, type, p + 8, size - 8, parent_type);
        else if (type >= 2 && type <= 0x0B)
            structural(c, type, p, size);
        p += size;
    }
}

Gmo *gmo_load(const char *path)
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
    Ctx c = {g, 0, -1, -1, -1, path};
    parse(&c, g->data + 16, g->data + size, 0);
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

static void draw_part_now(const Gmo *g, int part)
{
    const Part *pt = &g->parts[part];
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

static void draw_bone(const Gmo *g, int bone, int depth)
{
    const Bone *b = &g->bones[bone];
    sceGumPushMatrix();
    if (b->has_matrix)
        sceGumMultMatrix((const ScePspFMatrix4 *)b->m);
    for (int i = 0; i < b->n_draw; i++)
        if (b->part[i] >= 0 && b->part[i] < g->n_parts)
            gmo_draw_part(g, b->part[i]);
    for (int i = 0; i < g->n_bones && depth < 32; i++)
        if (g->bones[i].parent == bone && i != bone)
            draw_bone(g, i, depth + 1);
    sceGumPopMatrix();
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
