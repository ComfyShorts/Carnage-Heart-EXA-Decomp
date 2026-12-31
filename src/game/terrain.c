/* See terrain.h and docs/battle.md ("Terrain").
 *
 * The parameter file land/param/mapNN_a.mpp ("CHLG") holds the CLandGenerateParam
 * blocks the generator reads through FUN_08924eb0 .. FUN_08924f10:
 *
 *   0x40 block 0  u32 seed, f32 min x, f32 ?, f32 min z, f32 size x, f32 height,
 *                 f32 size z, u8 cells x, u8 cells z, u8 border height
 *   0x60 block 1  f32 roughness, u8 random corners, u8 corners[4], s8 merge weight
 *   0x70 block 2  u8 Voronoi feature points, s8 Voronoi merge weight
 *   0x80 block 3  u8 smoothing passes
 *   0x90 block 4  u8 erosion threshold, u8 erosion passes
 *   0xA0 block 5  u8 thermal threshold, u8 thermal passes (maps 05, 06, 08, 14)
 *   0xB0 block 6  u8 terrace step, u8 stretch
 *   0xF0         the global ambient colour (ABGR, FUN_08924f50)
 *   0x100        two lights (FUN_08924f60): u32 on x2, diffuse ABGR x2, then at 0x110
 *                and 0x120 their directions (f32 x3 each)
 *   0x130        fog: u32 on, u32 colour (ABGR), f32 near, f32 far (FUN_08924f70,
 *                read by CBattleScene's set-up FUN_0886936c)
 */
#include "terrain.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gamedata.h"
#include "gu.h"
#include "heap.h"
#include "picture.h"

/* ---- the random source: MT19937 (FUN_08b52254 seeds, FUN_08b469c0 steps) ---- */

static struct {
    uint32_t mt[624];
    int i;
} g_mt;

static void mt_seed(uint32_t s)
{
    g_mt.mt[0] = s;
    for (int i = 1; i < 624; i++)
        g_mt.mt[i] = (g_mt.mt[i - 1] ^ (g_mt.mt[i - 1] >> 30)) * 0x6C078965u + (uint32_t)i;
    g_mt.i = 0;
}

/* The game's step tempers the current word and then regenerates it in place; after
 * the 624 discarded steps of seeding that's the standard sequence. */
static uint32_t mt_next(void)
{
    int i = g_mt.i, j = i + 1 < 624 ? i + 1 : 0, k = i + 397 < 624 ? i + 397 : i - 227;
    uint32_t y = g_mt.mt[i];
    uint32_t t = y ^ (y >> 11);
    t ^= (t << 7) & 0x9D2C5680u;
    t ^= (t << 15) & 0xEFC60000u;
    t ^= t >> 18;
    uint32_t x = (y & 0x80000000u) | (g_mt.mt[j] & 0x7FFFFFFFu);
    g_mt.mt[i] = g_mt.mt[k] ^ (x >> 1) ^ ((g_mt.mt[j] & 1) ? 0x9908B0DFu : 0);
    g_mt.i = j;
    return t;
}

static void mt_start(uint32_t seed)
{
    mt_seed(seed);
    for (int n = 0; n < 624; n++)
        mt_next();
}

/* FUN_0891fcbc: a non-negative int. */
static int rnd(void)
{
    return (int)(mt_next() >> 1);
}

/* FUN_08b7f764: 0..r (r >= 1), else rnd % (r - 1). */
static int rnd_range(int r)
{
    return r < 1 ? rnd() % (r - 1) : rnd() % (r + 1);
}

/* FUN_08b7f708: a byte in 0..max. */
static int rnd_byte(int max)
{
    max &= 0xFF;
    return (max == 0 ? rnd() % -1 : rnd() % (max + 1)) & 0xFF;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* ---- the game's qsort (FUN_08b41288): Bentley-McIlroy, as in 4.4BSD ----
 * Its exact comparison order matters because the generator sorts with a random
 * comparator to shuffle, and the built maps' cluster list keeps the order it gives
 * clusters of equal size. Elements are `es` ints (1 for plain ints, 2 for the
 * cluster list's (label, count) pairs). */

typedef int (*IntCmp)(const int *a, const int *b);

static void ivecswap(int *a, int *b, int n)
{
    while (n-- > 0) {
        int t = *a;
        *a++ = *b;
        *b++ = t;
    }
}

static int *med3(int *a, int *b, int *c, IntCmp cmp)
{
    return cmp(a, b) < 0 ? (cmp(b, c) < 0 ? b : (cmp(a, c) < 0 ? c : a))
                         : (cmp(b, c) > 0 ? b : (cmp(a, c) < 0 ? a : c));
}

static void insertion_sort(int *a, int n, int es, IntCmp cmp)
{
    for (int *m = a + es; m < a + n * es; m += es)
        for (int *l = m; l > a && cmp(l - es, l) > 0; l -= es)
            ivecswap(l, l - es, es);
}

static void game_qsort_es(int *a, int n, int es, IntCmp cmp)
{
    for (;;) {
        int swapped = 0;
        if (n < 7) {
            insertion_sort(a, n, es, cmp);
            return;
        }
        int *pm = a + (n / 2) * es;
        if (n > 7) {
            int *pl = a, *pn = a + (n - 1) * es;
            if (n > 40) {
                int d = (n / 8) * es;
                pl = med3(pl, pl + d, pl + 2 * d, cmp);
                pm = med3(pm - d, pm, pm + d, cmp);
                pn = med3(pn - 2 * d, pn - d, pn, cmp);
            }
            pm = med3(pl, pm, pn, cmp);
        }
        ivecswap(a, pm, es);
        int *pa = a + es, *pb = a + es, *pc = a + (n - 1) * es, *pd = a + (n - 1) * es;
        for (;;) {
            int r;
            while (pb <= pc && (r = cmp(pb, a)) <= 0) {
                if (r == 0) {
                    swapped = 1;
                    ivecswap(pa, pb, es);
                    pa += es;
                }
                pb += es;
            }
            while (pb <= pc && (r = cmp(pc, a)) >= 0) {
                if (r == 0) {
                    swapped = 1;
                    ivecswap(pc, pd, es);
                    pd -= es;
                }
                pc -= es;
            }
            if (pb > pc)
                break;
            ivecswap(pb, pc, es);
            pb += es;
            pc -= es;
            swapped = 1;
        }
        if (!swapped) {
            insertion_sort(a, n, es, cmp);
            return;
        }
        int *pn = a + n * es;
        int r = (int)SDL_min(pa - a, pb - pa);
        ivecswap(a, pb - r, r);
        r = (int)SDL_min(pd - pc, pn - pd - es);
        ivecswap(pb, pn - r, r);
        if ((r = (int)(pb - pa)) > es)
            game_qsort_es(a, r / es, es, cmp);
        if ((r = (int)(pd - pc)) > es) {
            a = pn - r;
            n = r / es;
            continue;
        }
        return;
    }
}

static void game_qsort(int *a, int n, IntCmp cmp)
{
    game_qsort_es(a, n, 1, cmp);
}

static int cmp_random(const int *a, const int *b) /* FUN_0891fcfc */
{
    (void)a;
    (void)b;
    return rnd() % 3 - 1;
}

static int cmp_int(const int *a, const int *b)
{
    return *a < *b ? -1 : *a > *b;
}

/* ---- the LANDGEN passes (edge-constrained variants; edge 0 = free cell) ---- */

/* GenerateRandomMidpoint, FUN_08922e30. */
static void pass_midpoint(float coef, int n, int max, const uint8_t *edge, uint8_t *d, int corners)
{
    float factor = powf(2.0f, -coef);
    int last = n - 1;
    int range = max, half = max / 2;
    if (corners) {
        const int idx[4] = {0, last, n * last, n * n - 1};
        for (int k = 0; k < 4; k++)
            d[idx[k]] = edge[idx[k]] ? edge[idx[k]] : (uint8_t)rnd_byte(max);
    }
    float rf = (float)max;
    for (int step = last; step > 1; step /= 2) {
        int h = step / 2;
        for (int y = h; y < n; y += step)
            for (int x = h; x < n; x += step) {
                int i = y * n + x;
                if (edge[i]) {
                    d[i] = edge[i];
                    continue;
                }
                int s = (d[(y - h) * n + x - h] + d[(y - h) * n + x + h] + d[(y + h) * n + x - h] +
                         d[(y + h) * n + x + h]) >> 2;
                d[i] = (uint8_t)clampi(s + rnd_range(range) - half, 0, max);
            }
        for (int y = 0; y < n; y += step) {
            int vr = y < h ? y + h : y - h;
            for (int x = h; x < n; x += step) {
                int i = y * n + x;
                if (edge[i]) {
                    d[i] = edge[i];
                    continue;
                }
                int s = (d[vr * n + x] * 2 + d[y * n + x - h] + d[y * n + x + h]) >> 2;
                d[i] = (uint8_t)clampi(s + rnd_range(range) - half, 0, max);
            }
        }
        for (int y = h; y < n; y += step)
            for (int x = 0; x < n; x += step) {
                int i = y * n + x;
                if (edge[i]) {
                    d[i] = edge[i];
                    continue;
                }
                int s = d[(y - h) * n + x] * 2;
                if (x < h)
                    s = (s + d[y * n + x + h] * 2) >> 2;
                else if (x > last - h)
                    s = (s + d[y * n + x - h] * 2) >> 2;
                else
                    s = (s + d[y * n + x - h] + d[y * n + x + h]) >> 2;
                d[i] = (uint8_t)clampi(s + rnd_range(range) - half, 0, max);
            }
        rf *= factor;
        range = (int)(unsigned)rf;
        half = range / 2;
    }
}

/* FUN_08b7f81c: distance on a wrapping axis of length n. */
static int wrap_dist(int a, int b, int n)
{
    int d;
    if (a < b) {
        d = b - a;
        if (n <= d * 2)
            d = a + n - b;
        return d;
    }
    d = a - b;
    if (n <= d * 2)
        d = b + n - a;
    return d;
}

/* GenerateVoronoiDiagram, FUN_08920218 with FUN_0891fd28 for the points. */
static void pass_voronoi(int sx, int sy, int max, int points, const uint8_t *edge, uint8_t *d)
{
    int count = SDL_min(points, SDL_min(sx, sy));
    int *tmp = SDL_malloc(sizeof(int) * (size_t)SDL_max(sx, sy));
    int *px = SDL_malloc(sizeof(int) * (size_t)SDL_max(count, 1) * 2);
    int *dist = SDL_malloc(sizeof(int) * (size_t)SDL_max(count, 1));
    int *f = SDL_malloc(sizeof(int) * (size_t)(sx * sy));
    if (count >= 2) {
        for (int i = 0; i < sx; i++)
            tmp[i] = i;
        game_qsort(tmp, sx, cmp_random);
        for (int i = 0; i < count; i++)
            px[2 * i] = tmp[i];
        for (int i = 0; i < sy; i++)
            tmp[i] = i;
        game_qsort(tmp, sy, cmp_random);
        for (int i = 0; i < count; i++)
            px[2 * i + 1] = tmp[i];
    }
    if (count < 2) {
        for (int i = 0; i < sx * sy; i++)
            d[i] = edge[i] ? edge[i] : (uint8_t)((max & 0xFF) / 2);
    } else {
        int fmax = 0;
        for (int y = 0; y < sy; y++)
            for (int x = 0; x < sx; x++) {
                int i = y * sx + x;
                f[i] = 0;
                if (edge[i])
                    continue;
                for (int k = 0; k < count; k++) {
                    int dx = wrap_dist(x, px[2 * k], sx), dy = wrap_dist(y, px[2 * k + 1], sy);
                    dist[k] = dx * dx + dy * dy;
                }
                game_qsort(dist, count, cmp_int);
                f[i] = dist[1] - dist[0];
                if (fmax < f[i])
                    fmax = f[i];
            }
        for (int i = 0; i < sx * sy; i++)
            d[i] = edge[i] ? edge[i] : (uint8_t)(fmax ? (max & 0xFF) * f[i] / fmax : 0);
    }
    SDL_free(tmp);
    SDL_free(px);
    SDL_free(dist);
    SDL_free(f);
}

/* CLandGenerateData::Merge, FUN_0891d988: a weighted average; a negative weight
 * uses the inverted heights of that side. */
static void pass_merge(uint8_t *dst, const uint8_t *src, int count, int max, int wd, int ws)
{
    for (int i = 0; i < count; i++) {
        int a = wd < 0 ? max - dst[i] : dst[i];
        int b = ws < 0 ? max - src[i] : src[i];
        int fa = wd < 0 ? -wd : wd, fb = ws < 0 ? -ws : ws;
        if (fa + fb)
            dst[i] = (uint8_t)((a * fa + b * fb) / (fa + fb));
    }
}

/* GlobalSmoothing, FUN_0892347c: blends 2x2 cells over shrinking random offsets. */
static void pass_smoothing(int sx, int sy, int passes, const uint8_t *edge, uint8_t *d)
{
#define H(i) (edge[i] ? edge[i] : d[i])
    for (; passes > 0; passes--) {
        int ox = 0, oy = 0;
        for (int w = sx, hgt = sy; w > 0 && hgt > 0; hgt /= 2) {
            int rx = w / 8, ry = hgt / 8;
            for (int x = ox; x < sx;) {
                int x1 = (x + (w - 1) / 4) % sx;
                int xe = (x + w - 1) % sx;
                int x2 = (x1 + (w - 1) / 2) % sx;
                for (int y = oy; y < sy;) {
                    int y1 = (y + (hgt - 1) / 4) % sy;
                    int a = H(y * sx + x), b = H(y * sx + xe);
                    int ye = (y + hgt - 1) % sy;
                    int c = H(ye * sx + x), e = H(ye * sx + xe);
                    int i = y1 * sx + x1;
                    d[i] = edge[i] ? edge[i] : (uint8_t)((a * 9 + b * 3 + c * 3 + e) >> 4);
                    i = y1 * sx + x2;
                    d[i] = edge[i] ? edge[i] : (uint8_t)((a * 3 + b * 9 + c + e * 3) >> 4);
                    int y2 = (y1 + (hgt - 1) / 2) % sy;
                    i = y2 * sx + x1;
                    d[i] = edge[i] ? edge[i] : (uint8_t)((a * 3 + b + c * 9 + e * 3) >> 4);
                    i = y2 * sx + x2;
                    d[i] = edge[i] ? edge[i] : (uint8_t)((a + b * 3 + c * 3 + e * 9) >> 4);
                    y += hgt;
                }
                x += w;
            }
            ox = rx + rnd_range(rx) + (passes & 1);
            oy = ry + rnd_range(ry) + (passes & 1);
            w /= 2;
        }
    }
#undef H
}

/* HydraulicErosion, FUN_0892391c: material slides to the steepest lower neighbour
 * when the drop is below the threshold. Neighbour sets alternate per pass. */
static void pass_erosion(int sx, int sy, int threshold, int passes, const uint8_t *edge, uint8_t *d)
{
    static const int k_nb[2][4][2] = {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}, {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};
    int best_i = 0;
    for (; passes > 0; passes--) {
        const int (*nb)[2] = k_nb[passes & 1];
        for (int half = 0; half < 2; half++)
            for (int y = 0; y < sy; y++)
                for (int x = (y + half) & 1; x < sx; x++) {
                    int i = y * sx + x;
                    int h = edge[i] ? edge[i] : d[i];
                    int best = 0;
                    for (int k = 0; k < 4; k++) {
                        int j = (sx + nb[k][0] + x) % sx + ((sy + nb[k][1] + y) % sy) * sx;
                        int hn = edge[j] ? edge[j] : d[j];
                        if (best < h - hn) {
                            best = h - hn;
                            best_i = j;
                        }
                    }
                    if (best > 0 && best < threshold) {
                        d[i] = edge[i] ? edge[i] : (uint8_t)(h - best / 2);
                        d[best_i] = edge[best_i] ? edge[best_i] : (uint8_t)(d[best_i] + best / 2);
                    }
                }
    }
}

/* ThermalErosion, FUN_0891e790 (edge-constrained FUN_08923dc0; FUN_08920d3c without
 * the edge is the same with it all free): each cell's steepest lower neighbour (the
 * previous target kept on no larger drop) is raised by (drop - threshold) * drop over
 * twice the drops above the threshold, when the steepest is above it; the cell itself
 * keeps its height, as the game's does. Neighbour sets alternate per pass, as the
 * hydraulic pass's (the tables at 0x08bf74e0 / 0x08bf72e0 are the same). */
static void pass_thermal(int sx, int sy, int threshold, int passes, const uint8_t *edge, uint8_t *d)
{
    static const int k_nb[2][4][2] = {{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}, {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}};
    int target = 0;
    for (; passes > 0; passes--) {
        const int (*nb)[2] = k_nb[passes & 1];
        for (int half = 0; half < 2; half++)
            for (int y = 0; y < sy; y++)
                for (int x = (y + half) & 1; x < sx; x++) {
                    int i = y * sx + x;
                    int h = edge[i] ? edge[i] : d[i];
                    int best = 0, sum = 0;
                    for (int k = 0; k < 4; k++) {
                        int j = (sx + nb[k][0] + x) % sx + ((sy + nb[k][1] + y) % sy) * sx;
                        int drop = h - (edge[j] ? edge[j] : d[j]);
                        if (best < drop) {
                            best = drop;
                            target = j;
                        }
                        if (drop > threshold)
                            sum += drop;
                    }
                    if (best > threshold)
                        d[target] = edge[target] ? edge[target]
                                                 : (uint8_t)(d[target] + (int8_t)((best - threshold) * best / (sum * 2)));
                }
    }
}

/* Aliasing, FUN_08921180: rounds heights down to multiples of the step (terraces). */
static void pass_aliasing(int count, int step, const uint8_t *edge, uint8_t *d)
{
    for (int i = 0; i < count; i++)
        d[i] = edge[i] ? edge[i] : (uint8_t)(step * (d[i] / step));
}

/* ---- the terrain ---- */

typedef struct TVertex {
    float u, v;
    uint32_t color;
    float x, y, z;
} TVertex;

struct Terrain {
    int map;
    int size, off_x, off_z, cells_x, cells_z;
    uint8_t *h;
    uint8_t *shade; /* make_shade: each grid point's grey */
    float min_x, min_z, size_x, size_z, height;
    TerrainLights lights;
    TerrainFog fog;
    TVertex *verts; /* (cells_x + 1) * 2 per row strip, cells_z strips */
    Picture *tex;
    /* CLandTexture (see paint_tiles and paint_built): the tile byte of each grid
     * point (set << 4 | variant), NULL when the map has no painter; `built` when the
     * built-map painter made it (one tile per cell, no blending); each cell's tile
     * for the three passes (set << 4 | variant, -1 none); the tile pictures (sets
     * a-d, up to 12 variants). */
    uint8_t *tile;
    bool built;
    int8_t (*pass)[3];
    TVertex *cell_verts; /* 4 per cell, its corners; alpha per blend pass below */
    uint8_t (*corner_alpha)[2][4];
    Picture *tiles[4][12];
    TerrainProp *props; /* CStageGenerator's scenery (place_props) */
    int n_props;
    /* CDistantLandGridMngr (the map's _distant.dlg): the heights of the land round the
     * field, a grid of nx x nz points over a larger square; far NULL without one. */
    float *far;
    int far_nx, far_nz;
    float far_cell[2], far_min[2], far_size[2];
    float far_base; /* added to its heights (FUN_08aa4dd0) */
};

const TerrainLights *terrain_lights(const Terrain *t)
{
    return t ? &t->lights : NULL;
}

const TerrainFog *terrain_fog(const Terrain *t)
{
    return t && t->fog.on ? &t->fog : NULL;
}

static float rdf(const uint8_t *p)
{
    float f;
    memcpy(&f, p, 4);
    return f;
}

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint8_t *paint_tiles(const Terrain *t, const uint8_t *p);
static uint8_t *paint_built(Terrain *t, const uint8_t *p, const uint8_t *edge);
static void place_props(Terrain *t, const uint8_t *p);

/* The parameter file's ambient, lights and fog (0xF0 on). */
static void read_lights(Terrain *t, const uint8_t *p)
{
    t->lights.ambient = rd32(p + 0xF0);
    for (int l = 0; l < 2; l++) {
        t->lights.on[l] = rd32(p + 0x100 + 4 * l) != 0;
        t->lights.diffuse[l] = rd32(p + 0x108 + 4 * l);
        for (int k = 0; k < 3; k++)
            t->lights.dir[l][k] = rdf(p + 0x110 + 0x10 * l + 4 * k);
    }
    t->fog.on = rd32(p + 0x130) != 0;
    t->fog.color = rd32(p + 0x134);
    t->fog.near = rdf(p + 0x138);
    t->fog.far = rdf(p + 0x13C);
}

/* CStageGenerator, FUN_08aa610c. */
static bool generate(Terrain *t, const uint8_t *p, const uint32_t *seed)
{
    const uint8_t *b0 = p + 0x40, *b1 = p + 0x60, *b2 = p + 0x70, *b3 = p + 0x80, *b4 = p + 0x90,
                  *b5 = p + 0xA0, *b6 = p + 0xB0;
    mt_start(seed ? *seed : rd32(b0));
    int cx = b0[0x1C], cz = b0[0x1D], cmax = SDL_max(cx, cz), n = 0;
    if (cmax < 2)
        n = 2;
    else
        for (int s = 2; s < 0x401; s *= 2)
            if (cmax <= s) {
                n = s + 1;
                break;
            }
    if (!n)
        return false;
    t->size = n;
    t->cells_x = cx;
    t->cells_z = cz;
    t->off_x = (n - cx) / 2;
    t->off_z = (n - cz) / 2;
    uint8_t *edge = SDL_calloc(1, (size_t)(n * n)), *vor = SDL_calloc(1, (size_t)(n * n));
    t->h = SDL_calloc(1, (size_t)(n * n));
    if (b0[0x1E]) {
        /* FUN_0891d838: four border strips at the border height. */
        const int r[4][4] = {{0, 0, t->off_x + 2, n},
                             {t->off_x + cx - 1, 0, n, n},
                             {0, 0, n, t->off_z + 2},
                             {0, t->off_z + cz - 1, n, n}};
        for (int k = 0; k < 4; k++) {
            int x0 = clampi(r[k][0], 0, n - 1), y0 = clampi(r[k][1], 0, n - 1);
            int x1 = clampi(r[k][2], x0, n), y1 = clampi(r[k][3], y0, n);
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++)
                    edge[y * n + x] = b0[0x1E];
        }
    }
    uint8_t *d = t->h;
    if (!b1[4]) { /* fixed corners: (0,0), (0,last), (last,0), (last,last) as (x,y) */
        d[0] = b1[5];
        d[(n - 1) * n] = b1[6];
        d[n - 1] = b1[7];
        d[n * n - 1] = b1[8];
    }
    pass_midpoint(rdf(b1), n, 0xFF, edge, d, b1[4]);
    pass_voronoi(n, n, 0xFF, b2[0], edge, vor);
    if (b1[9] || b2[1])
        pass_merge(d, vor, n * n, 0xFF, (int8_t)b1[9], (int8_t)b2[1]);
    if (b3[0])
        pass_smoothing(n, n, b3[0], edge, d);
    if (b4[1])
        pass_erosion(n, n, b4[0], b4[1], edge, d);
    if (b5[1]) /* FUN_0891e790 only asserts the threshold is above 0 */
        pass_thermal(n, n, b5[0], b5[1], edge, d);
    if (b6[0] > 1)
        pass_aliasing(n * n, b6[0], edge, d);
    if (b6[1] > 1) {
        /* CLandGenerateData::StretchCopy, FUN_0891dc64: magnify the middle of the
         * map by the factor, then put the border back. */
        int k = b6[1], o = (n - n / k) / 2;
        uint8_t *copy = SDL_malloc((size_t)(n * n));
        memcpy(copy, d, (size_t)(n * n));
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
                d[y * n + x] = copy[clampi(o + y / k, 0, n - 1) * n + clampi(o + x / k, 0, n - 1)];
        SDL_free(copy);
        for (int i = 0; i < n * n; i++)
            if (edge[i])
                d[i] = edge[i];
    }
    SDL_free(vor);

    t->min_x = rdf(b0 + 4);
    t->min_z = rdf(b0 + 12);
    t->size_x = rdf(b0 + 16);
    t->height = rdf(b0 + 20);
    t->size_z = rdf(b0 + 24);
    /* FUN_08aa4dd0: the height of the land's border, 0.6 lower on a painted land */
    t->far_base = b0[0x1E] ? rdf(b0 + 8) + t->height * (float)b0[0x1E] / 255.0f - (b0[0x1F] ? 0.0f : 0.6f) : 0.0f;
    read_lights(t, p);
    SDL_Log("[terrain] map %02d lights: ambient 0x%08X, light 0 %s 0x%08X, light 1 %s 0x%08X", t->map,
            (unsigned)t->lights.ambient, t->lights.on[0] ? "on" : "off", (unsigned)t->lights.diffuse[0],
            t->lights.on[1] ? "on" : "off", (unsigned)t->lights.diffuse[1]);
    SDL_Log("[terrain] map %02d fog: %s, colour 0x%08X, %.0f..%.0f", t->map, t->fog.on ? "on" : "off",
            (unsigned)t->fog.color, t->fog.near, t->fog.far);
    /* FUN_08aa49b4: byte 0x1F = 0 paints with FUN_08aa69d0 and scatters rocks; 1 is a
     * built map: clusters (FUN_08aa5240), the painter FUN_08aa6ee0 and the pieces
     * (FUN_08aa77f8). The game keeps the edge map only when byte 0x1E
     * is set; an all-zero one changes nothing below. */
    if (b0[0x1F] == 0) {
        t->tile = paint_tiles(t, p);
        place_props(t, p);
    } else if (b0[0x1F] == 1) {
        t->tile = paint_built(t, p, edge);
        t->built = t->tile != NULL;
    }
    SDL_free(edge);
    return true;
}

/* LANDGEN::RandomWalk (FUN_0892137c, called through FUN_0891f48c with no mask): from
 * (sx, sy) on a w x h wrapping grid, `count` x (int)(log10(count) + 1.5) walks at
 * most, until `count` cells are marked. Each walk takes 1..dist steps, each a random
 * direction of the eight at 0x08bf7320 ({dx, dy} ints); a step straight back the way
 * the last one came becomes a jump of `dist` cells onward instead. The cell a walk
 * ends on counts up (a new one is marked 1). Returns false without the table. */
#define WALK_DIRS 0x003F3320u /* 0x08bf7320 */
static bool random_walk(int w, int h, int sx, int sy, int dist, int count, uint8_t *grid)
{
    int dir[8][2];
    if (!gamedata_available())
        return false;
    for (int k = 0; k < 8; k++)
        for (int c = 0; c < 2; c++)
            dir[k][c] = (int32_t)gamedata_word(WALK_DIRS + 8u * (uint32_t)k + 4u * (uint32_t)c, 0);
    memset(grid, 0, (size_t)(w * h));
    int placed = 1, x = sx, y = sy;
    grid[y * w + x] = 1;
    int walks = count * (int)(log10f((float)count) + 1.5f), back = 8;
    for (int n = 0; n < walks && placed < count; n++) {
        for (int steps = rnd_range(dist - 1) + 1; steps > 0; steps--) {
            int d = rnd_range(7), dx, dy, next = d + 4;
            if (d == back) {
                next &= 7;
                dx = dir[next][0] * dist;
                dy = dir[next][1] * dist;
                next += 4;
            } else {
                dx = dir[d][0];
                dy = dir[d][1];
            }
            x = (x + dx + w) % w;
            y = (y + dy + h) % h;
            back = next & 7;
        }
        uint8_t *c = &grid[y * w + x];
        if (*c == 0) {
            placed++;
            *c = 1;
        } else if (*c != 0xFF) {
            (*c)++;
        }
    }
    return true;
}

/* CStageGenerator's scenery, for maps whose block 0 byte 0x1F is 0 (FUN_08aa53cc,
 * after FUN_08aa5014, make_shade). A random walk on a (cells x 2) square grid from its
 * middle, block 9 (file 0xE0) bytes 0 and 1 the distance and count; every marked
 * cell (row by row) gets ((random % 3) + 1) << 4 | (random & 15) (FUN_08aacebc): the
 * model, nature00..02, and a turn of 2 pi - turn x pi / 8 about the vertical. The
 * stage model's set-up (FUN_08aad64c) stands each at its cell's middle on the ground
 * (FUN_08926d04). The other painter's maps (byte 0x1F = 1) place pieces instead
 * (FUN_08aa77f8, not ported). */
/* CastShadow (FUN_0891f014): how much lower a grid point is than the points on both
 * sides of it, along the two axes (b8[0] = 0) or also the two diagonals (table
 * 0x08bf6ec0; the grid wraps). Per direction the two height differences are added; one
 * side that isn't higher makes it 0. The biggest sum darkens the point from 255 down
 * to b8[1], which it reaches at b8[2]. */
static void cast_shadow(int n, const uint8_t *b8, const uint8_t *h, uint8_t *out)
{
    static const int k_side[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
    int low = b8[1], diff = b8[2], dirs = b8[0] ? 4 : 2;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int at = h[y * n + x], best = 0;
            for (int k = 0; k < dirs; k++) {
                int dx = k_side[k][0], dy = k_side[k][1];
                int a = h[(y - dy + n) % n * n + (x - dx + n) % n] - at;
                int b = h[(y + dy + n) % n * n + (x + dx) % n] - at;
                if (a > 0 && b > 0)
                    best = SDL_max(best, a + b);
            }
            out[y * n + x] = (uint8_t)(best == 0 ? 255 : best >= diff ? low : low + (255 - low) * (diff - best) / diff);
        }
}

/* FUN_08aa5014, the land's shadow map: CastShadow, GlobalSmoothing (block 8 byte 3
 * passes, which draws random numbers) and ThermalErosion (bytes 4 and 5). It runs between
 * the painter and the scenery on both kinds of map. */
static bool make_shade(Terrain *t, const uint8_t *p)
{
    const uint8_t *b8 = p + 0xD0;
    int n = t->size;
    uint8_t *no_edge = SDL_calloc(1, (size_t)(n * n));
    t->shade = SDL_calloc(1, (size_t)(n * n));
    if (!no_edge || !t->shade) {
        SDL_free(no_edge);
        return false;
    }
    cast_shadow(n, b8, t->h, t->shade);
    if (b8[3])
        pass_smoothing(n, n, b8[3], no_edge, t->shade);
    if (b8[5])
        pass_thermal(n, n, b8[4], b8[5], no_edge, t->shade);
    SDL_free(no_edge);
    int lo = 255, hi = 0, sum = 0;
    for (int z = 0; z < t->cells_z; z++)
        for (int x = 0; x < t->cells_x; x++) {
            int v = t->shade[(t->off_z + z) * n + t->off_x + x];
            lo = SDL_min(lo, v);
            hi = SDL_max(hi, v);
            sum += v;
        }
    SDL_Log("[terrain] map %02d shading: %d..%d, mean %d", t->map, lo, hi, sum / (t->cells_x * t->cells_z));
    return true;
}

static void place_props(Terrain *t, const uint8_t *p)
{
    const uint8_t *b9 = p + 0xE0;
    if (!make_shade(t, p))
        return;
    int g = t->cells_x * 2, dist = b9[0], count = b9[1];
    if (g < 1 || dist < 1 || count < 1)
        return;
    uint8_t *grid = SDL_malloc((size_t)(g * g));
    if (!grid || !random_walk(g, g, g / 2, g / 2, dist, count, grid)) {
        SDL_free(grid);
        return;
    }
    int marked = 0;
    for (int i = 0; i < g * g; i++)
        marked += grid[i] != 0;
    t->props = SDL_calloc((size_t)SDL_max(marked, 1), sizeof *t->props);
    if (!t->props) {
        SDL_free(grid);
        return;
    }
    float cw = t->size_x / (float)g, ch = t->size_z / (float)g;
    for (int y = 0; y < g; y++)
        for (int x = 0; x < g; x++) {
            if (!grid[y * g + x])
                continue;
            int type = rnd() % 3, turn = rnd() & 15;
            TerrainProp *pr = &t->props[t->n_props++];
            pr->model = type % 3;
            pr->turn = turn;
            pr->x = t->min_x + (float)x * cw + cw * 0.5f;
            pr->z = t->min_z + (float)y * ch + ch * 0.5f;
        }
    SDL_free(grid);
    SDL_Log("[terrain] map %02d scenery: %d pieces (walk %d x %d, distance %d, count %d)", t->map, t->n_props, g, g,
            dist, count);
    if (t->n_props) /* checked against the game's memory in a PPSSPP save state (test desert_seed) */
        SDL_Log("[terrain] map %02d scenery: first at (%.1f, %.1f), height %.3f", t->map, t->props[0].x,
                t->props[0].z, terrain_height(t, t->props[0].x, t->props[0].z));
}

const TerrainProp *terrain_props(const Terrain *t, int *count)
{
    *count = t ? t->n_props : 0;
    return t ? t->props : NULL;
}

/* FUN_0891eb80: each inner point's biggest height difference to its left, upper, right
 * and lower neighbour (table 0x08bf6da8), times 8 and cut to a byte; the outermost
 * points copy the one inside. */
static uint8_t *slope_map(const uint8_t *h, int n)
{
    uint8_t *d = n > 2 ? SDL_calloc(1, (size_t)(n * n)) : NULL;
    if (!d)
        return NULL;
    for (int y = 1; y < n - 1; y++)
        for (int x = 1; x < n - 1; x++) {
            int i = y * n + x, best = 0;
            const int nb[4] = {i - 1, i - n, i + 1, i + n};
            for (int k = 0; k < 4; k++)
                best = SDL_max(best, SDL_abs(h[i] - h[nb[k]]));
            d[i] = (uint8_t)(best << 3);
        }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            d[y * n + x] = d[clampi(y, 1, n - 2) * n + clampi(x, 1, n - 2)];
    return d;
}

/* CStageGenerator's tile painter (FUN_08aa69d0), for maps whose block 0 byte 0x1F
 * is 0. Block 7 (file 0xC0): b7[0] picks the source (0 the heights, else the slope
 * map of FUN_0891eb80: maps 16-19, 22 and 23), b7[1..3] set the bands. Over the
 * used grid (cells + 1 points from the clip corner) the mean, low and high of the source (FUN_0891ed68, mean rounded); the middle moves from the
 * mean towards the low (b7[2] < 0x80) or the high by (0x80 - b7[2]) / 0x7F of the way;
 * then layer 0 up to middle - (middle - low) x (255 - b7[1]) / 255, layer 1 up to
 * middle + (high - middle) x (255 - b7[3]) / 255, layer 2 above (FUN_08921204: the
 * first band whose top is >= the value). Every point then gets a variant
 * random % 5 (FUN_08924fec), after all the generator's other random numbers. */
static uint8_t *paint_tiles(const Terrain *t, const uint8_t *p)
{
    const uint8_t *b7 = p + 0xC0;
    int n = t->size;
    const uint8_t *src = t->h;
    uint8_t *slope = NULL;
    int w = t->cells_x + 1, hgt = t->cells_z + 1;
    if (t->off_x + w > n || t->off_z + hgt > n)
        return NULL;
    if (b7[0]) {
        src = slope = slope_map(t->h, n);
        if (!slope)
            return NULL;
    }
    int lo = 0xFF, hi = 0, sum = 0;
    for (int y = t->off_z; y < t->off_z + hgt; y++)
        for (int x = t->off_x; x < t->off_x + w; x++) {
            int v = src[y * n + x];
            sum += v;
            lo = SDL_min(lo, v);
            hi = SDL_max(hi, v);
        }
    int mean = ((sum + w * hgt / 2) / (w * hgt)) & 0xFF, adj;
    if (b7[2] < 0x80)
        adj = -(((0x80 - b7[2]) * (mean - lo)) / 0x7F);
    else
        adj = ((b7[2] - 0x80) * (hi - mean)) / 0x7F;
    int mid = (mean + adj) & 0xFF;
    uint8_t band[3];
    band[0] = (uint8_t)((int8_t)(mean + adj) - (int8_t)(((mid - lo) * (0xFF - b7[1])) / 0xFF));
    band[1] = (uint8_t)((int8_t)(mean + adj) + (int8_t)(((hi - mid) * (0xFF - b7[3])) / 0xFF));
    band[2] = 0xFF;
    uint8_t *tile = SDL_calloc(1, (size_t)(n * n));
    if (!tile) {
        SDL_free(slope);
        return NULL;
    }
    for (int i = 0; i < n * n; i++)
        for (int k = 0; k < 3; k++)
            if (src[i] <= band[k]) {
                tile[i] = (uint8_t)(k << 4);
                break;
            }
    SDL_free(slope);
    for (int i = 0; i < n * n; i++)
        tile[i] |= (uint8_t)(rnd() % 5);
    SDL_Log("[terrain] map %02d tiles: mean %d, low %d, high %d, bands %d / %d", t->map, mean, lo, hi, band[0],
            band[1]);
    return tile;
}

/* ---- built maps (block 0 byte 0x1F == 1): clusters, corner codes, roads ---- */

/* Direction tables of LANDGEN, read from the EBOOT ({dx, dy} ints). */
#define DIRS_LABEL 0x003F3520u /* 0x08bf7520: left, up, right, down */
#define QUADS_LABEL 0x003F3540u /* 0x08bf7540: the four (+-1, +-1) */
#define DIRS_MERGE 0x003F33A0u /* 0x08bf73a0 */
#define OFFS_FLAT 0x003F33C0u  /* 0x08bf73c0: (1,0) (0,1) (1,1) */
#define QUADS_CENTRE 0x003F33E0u /* 0x08bf73e0 */
#define DIRS_ROAD 0x003F3480u  /* 0x08bf7480: left, down, right, up */
#define PAINTER_CODE 0x002A2EE0u /* FUN_08aa6ee0 */
#define TILE_ID_CALL 0x0C04854Eu /* jal FUN_08925538 */

typedef struct BuiltDirs {
    int label[4][2], quad[4][2], merge[4][2], flat[3][2], centre[4][2], road[4][2];
} BuiltDirs;

static bool read_dirs(uint32_t addr, int count, int (*out)[2])
{
    for (int k = 0; k < count; k++)
        for (int c = 0; c < 2; c++) {
            uint32_t w = gamedata_word(addr + 8u * (uint32_t)k + 4u * (uint32_t)c, 0x80000000u);
            if (w == 0x80000000u)
                return false;
            out[k][c] = (int32_t)w;
        }
    return true;
}

static bool in_grid(int x, int y, int w, int h)
{
    return x >= 0 && y >= 0 && x < w && y < h;
}

/* FUN_0892422c: label cells of equal height. Seeds go out from the middle in rings
 * (ring r: (cx + i * qx, cy + (r - i) * qy) for i = 0..r and the four quadrant
 * signs q); an unlabelled seed takes the label of its one neighbour in direction q
 * when that has the same height, else a new label. Each seed then floods ring by
 * ring around itself (same rings), giving its label to unlabelled cells of its
 * height that touch it, until a ring adds nothing. The game doesn't bounds-check
 * the flood's neighbour reads; here one off the grid never matches. */
static int label_cells(int w, int h, const uint8_t *ht, int *lab, const BuiltDirs *dd)
{
    for (int i = 0; i < w * h; i++)
        lab[i] = -1;
    int m = SDL_max(w, h), next = 0, cx = w / 2, cy = h / 2;
    for (int r = 1; r < m; r++)
        for (int i = 0; i <= r; i++)
            for (int q = 0; q < 4; q++) {
                int x = cx + i * dd->quad[q][0], y = cy + (r - i) * dd->quad[q][1];
                if (!in_grid(x, y, w, h))
                    continue;
                int c = y * w + x;
                if (lab[c] < 0) {
                    int nx = x + dd->label[q][0], ny = y + dd->label[q][1];
                    if (in_grid(nx, ny, w, h) && lab[ny * w + nx] >= 0 && ht[c] == ht[ny * w + nx])
                        lab[c] = lab[ny * w + nx];
                    if (lab[c] < 0)
                        lab[c] = next++;
                }
                for (int s = 1; s < m; s++) {
                    int added = 0;
                    for (int j = 0; j <= s; j++)
                        for (int q2 = 0; q2 < 4; q2++) {
                            int x2 = x + j * dd->quad[q2][0], y2 = y + (s - j) * dd->quad[q2][1];
                            if (!in_grid(x2, y2, w, h))
                                continue;
                            int c2 = y2 * w + x2;
                            if (lab[c2] >= 0 || ht[c2] != ht[c])
                                continue;
                            bool touch = false;
                            for (int k = 0; k < 4 && !touch; k++) {
                                int idx = (y2 + dd->label[k][1]) * w + x2 + dd->label[k][0];
                                touch = idx >= 0 && idx < w * h && lab[idx] == lab[c];
                            }
                            if (touch) {
                                lab[c2] = lab[c];
                                added++;
                                break;
                            }
                        }
                    if (!added)
                        break;
                }
            }
    return next;
}

/* FUN_0892189c: join touching labels of equal height (relabel the whole grid), then
 * keep a label only on cells whose right, lower and lower-right neighbours carry it
 * too (a flat cell); the rest become -1. */
static void merge_labels(int w, int h, const uint8_t *ht, int *lab, const BuiltDirs *dd)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int c = y * w + x, l = lab[c];
            for (int k = 0; k < 4; k++) {
                int nx = x + dd->merge[k][0], ny = y + dd->merge[k][1];
                if (!in_grid(nx, ny, w, h))
                    continue;
                int nl = lab[ny * w + nx];
                if (l != nl && ht[ny * w + nx] == ht[c])
                    for (int i = 0; i < w * h; i++)
                        if (lab[i] == nl)
                            lab[i] = l;
            }
        }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int *c = &lab[y * w + x];
            for (int k = 0; k < 3; k++) {
                int nx = x + dd->flat[k][0], ny = y + dd->flat[k][1];
                if (nx >= w || ny >= h || lab[ny * w + nx] != *c) {
                    *c = -1;
                    break;
                }
            }
        }
}

/* FUN_08921ab4: a cluster's centre: the mean cell, or when that isn't in the cluster
 * the first cell of it on rings around the mean. */
static bool cluster_centre(int w, int h, int id, const int *lab, const BuiltDirs *dd, int *ox, int *oy)
{
    int sx = 0, sy = 0, cnt = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (lab[y * w + x] == id) {
                sx += x;
                sy += y;
                cnt++;
            }
    if (cnt < 1)
        return false;
    int mx = sx / cnt, my = sy / cnt;
    if (lab[my * w + mx] == id) {
        *ox = mx;
        *oy = my;
        return true;
    }
    int m = SDL_max(w, h);
    for (int r = 1; r < m; r++)
        for (int i = 0; i <= r; i++)
            for (int q = 0; q < 4; q++) {
                int x = mx + i * dd->centre[q][0], y = my + (r - i) * dd->centre[q][1];
                if (in_grid(x, y, w, h) && lab[y * w + x] == id) {
                    *ox = x;
                    *oy = y;
                    return true;
                }
            }
    return false;
}

static int cmp_count_desc(const int *a, const int *b) /* LAB_08921a80 */
{
    return b[1] < a[1] ? -1 : a[1] < b[1] ? 1 : 0;
}

typedef struct Cluster {
    int index, x, y, count, height;
} Cluster;

/* FUN_08921cd0 / FUN_08921f8c (with the edge mask: edge cells lose their label):
 * label, merge, sort the labels by cell count (largest first, the game's qsort),
 * then for up to `max` of them in that order: its centre, count and height, and its
 * index in `map` (0xFF elsewhere). Stops at the first label with no cells. */
static int find_clusters(int w, int h, int max, const uint8_t *ht, const uint8_t *edge, uint8_t *map,
                         Cluster *out, const BuiltDirs *dd)
{
    int *lab = SDL_malloc(sizeof *lab * (size_t)(w * h));
    if (!lab)
        return 0;
    int nlab = label_cells(w, h, ht, lab, dd);
    merge_labels(w, h, ht, lab, dd);
    if (edge)
        for (int i = 0; i < w * h; i++)
            if (edge[i])
                lab[i] = -1;
    int *pair = SDL_malloc(sizeof *pair * 2 * (size_t)SDL_max(nlab, 1));
    if (!pair) {
        SDL_free(lab);
        return 0;
    }
    for (int k = 0; k < nlab; k++) {
        pair[2 * k] = k;
        pair[2 * k + 1] = 0;
    }
    for (int i = 0; i < w * h; i++)
        if (lab[i] >= 0 && lab[i] < nlab)
            pair[2 * lab[i] + 1]++;
    game_qsort_es(pair, nlab, 2, cmp_count_desc);
    memset(map, 0xFF, (size_t)(w * h));
    int k = 0;
    for (; k < max && k < nlab; k++) {
        Cluster *c = &out[k];
        if (!cluster_centre(w, h, pair[2 * k], lab, dd, &c->x, &c->y)) {
            c->index = -1;
            c->count = 0;
            break;
        }
        c->index = k;
        c->count = pair[2 * k + 1];
        c->height = ht[c->y * w + c->x];
        for (int i = 0; i < w * h; i++)
            if (lab[i] == pair[2 * k])
                map[i] = (uint8_t)k;
    }
    SDL_free(pair);
    SDL_free(lab);
    return k;
}

/* FUN_08922284: the shape of a cell from its corners' heights, a = (x, y),
 * b = (x+1, y), c = (x+1, y+1), d = (x, y+1): 0 flat; 1-8 three corners level
 * (the odd one low or high); 9-14 two level pairs (edges or diagonal); 15-38 one
 * level pair and two others; 39-54 all different, by which corners are above
 * their mean. */
static int corner_code(int a, int b, int c, int d)
{
    if (a == b && b == c && c == d)
        return 0;
    if (a == b && b == c)
        return d < c ? 1 : 5;
    if (b == c && c == d)
        return a < d ? 2 : 6;
    if (c == d && a == d)
        return b < a ? 3 : 7;
    if (a == d && a == b)
        return c < b ? 4 : 8;
    if (a == b && c == d)
        return c < a ? 9 : 10;
    if (b == c && a == d)
        return d < b ? 11 : 12;
    if (a == c && b == d)
        return b < a ? 13 : 14;
    if (a == b)
        return a < c ? (a < d ? 15 : 16) : (a < d ? 17 : 18);
    if (b == c)
        return b < d ? (b < a ? 19 : 20) : (b < a ? 21 : 22);
    if (c == d)
        return c < a ? (c < b ? 23 : 24) : (c < b ? 25 : 26);
    if (a == d)
        return d < b ? (d < c ? 27 : 28) : (d < c ? 29 : 30);
    if (a == c)
        return a < b ? (a < d ? 31 : 32) : (a < d ? 33 : 34);
    if (b == d)
        return b < a ? (b < c ? 35 : 36) : (b < c ? 37 : 38);
    int sum = a + b + c + d, mean = sum / 4; /* rounds towards 0, as the game's shift */
    int low_c = c <= mean, high_d = mean < d;
    int code;
    if (mean < a) {
        if (b <= mean)
            code = low_c ? 46 : 44;
        else
            code = low_c ? 42 : 40;
    } else {
        if (b <= mean)
            code = low_c ? 54 : 52;
        else
            code = low_c ? 50 : 48;
    }
    return high_d ? code - 1 : code;
}

/* FUN_08922678: may a road cross a cell of this corner code in direction d? */
static bool road_passes(int code, int d)
{
    if (code == 0)
        return true;
    if (code == 9 || code == 10)
        return d == 3 || d == 1;
    if (code == 11 || code == 12)
        return d == 2 || d == 0;
    return false;
}

/* FUN_089226fc: from a cluster's centre, a road in each of the four directions,
 * cell by cell while the next cell stays off the grid's outer ring and both cells
 * either carry a road already or let one pass; each cell gets the bit of the way
 * out (1 << d) and the next the bit back (1 << opposite). */
static void lay_roads(int w, int h, int x0, int y0, const uint8_t *corner, uint8_t *road, const BuiltDirs *dd)
{
    for (int d = 0; d < 4; d++) {
        int back = (d + 2) & 3, x = x0, y = y0;
        int nx = x + dd->road[d][0], ny = y + dd->road[d][1];
        while (nx > 0 && ny > 0 && nx < w - 1 && ny < h - 1) {
            uint8_t *cur = &road[y * w + x], *nxt = &road[ny * w + nx];
            if ((*cur == 0 && !road_passes(corner[y * w + x], d)) ||
                (*nxt == 0 && !road_passes(corner[ny * w + nx], back)))
                break;
            *cur |= (uint8_t)(1 << d);
            *nxt |= (uint8_t)(1 << back);
            x = nx;
            y = ny;
            nx += dd->road[d][0];
            ny += dd->road[d][1];
        }
    }
}

/* The painter's two tile tables (DAT_08ca4b68, 55 by corner code; DAT_08ca4b9f, 16
 * by road bits), which FUN_08aa6ee0 fills on first use with FUN_08925538(set,
 * variant) calls. The numbers are immediates in its machine code, so they're taken
 * from there: each `jal FUN_08925538` with the set from the last `ori $a0, $zero,
 * n` / `move $a0, $zero` before it and the variant in its delay slot. */
static bool painter_tables(uint8_t corner_tile[55], uint8_t road_tile[16])
{
    int found = 0, a0 = -1;
    for (uint32_t off = 0; off < 0x800 && found < 71; off += 4) {
        uint32_t w = gamedata_word(PAINTER_CODE + off, 0);
        if ((w >> 16) == 0x3404u)
            a0 = (int)(w & 0xFFFF);
        else if (w == 0x00002025u || w == 0x00002021u)
            a0 = 0;
        else if (w == TILE_ID_CALL) {
            uint32_t s = gamedata_word(PAINTER_CODE + off + 4, 0);
            int a1 = (s >> 16) == 0x3405u ? (int)(s & 0xFFFF) : (s == 0x00002825u || s == 0x00002821u) ? 0 : -1;
            if (a0 < 0 || a1 < 0)
                return false;
            uint8_t id = (uint8_t)((a0 & 15) << 4 | (a1 & 15));
            if (found < 55)
                corner_tile[found] = id;
            else
                road_tile[found - 55] = id;
            found++;
        }
    }
    return found == 71;
}

/* ---- built maps' pieces (CStageGenerator FUN_08aa77f8) ----
 * A grid of (cells x 2) squares (+0x1498), each 0 or a piece byte ((model % 7) + 1)
 * << 4 | turn (FUN_08aacf40), filled cluster by cluster by four placers. Their tables
 * are read from the EBOOT. */
#define PIECE_SUB 0x0043426Cu       /* 0x08c3826c: a cell's 4 squares, {dx, dy} */
#define PIECE_EDGE_TURN 0x0043428Cu /* 0x08c3828c: 8 turn bytes */
#define PIECE_EDGE_SLOT 0x00434294u /* 0x08c38294: [mask 16][square 4] turn slot, -1 none */
#define PIECE_EDGE_PROB 0x00434394u /* 0x08c38394: [mask 16] percent */
#define PIECE_LINE_TURN 0x004343D4u /* 0x08c383d4: 8 turn bytes */
#define PIECE_LINE_SLOT 0x004343DCu /* 0x08c383dc: [first 2][direction 8][square 4] */
#define PIECE_LINE_PROB 0x004344DCu /* 0x08c384dc: [direction 8] percent */
#define PIECE_RING_ROAD 0x004344FCu /* 0x08c384fc: 4 ring quadrants */
#define PIECE_DIR8 0x0043451Cu      /* 0x08c3851c: 8 directions */
#define PIECE_RING_EDGE 0x004346ACu /* 0x08c386ac: 4 ring quadrants */
#define PIECE_PATTERNS 0x00433D2Cu  /* 0x08c37d2c: 21 patterns, 8 x 8 signed bytes */
#define PIECE_ROUNDS 0x004876B0u    /* 0x08c8b6b0: passes of step 1, rounds of step 2 */
#define NEIGHBOUR_DIRS 0x003F314Cu  /* 0x08bf714c */

typedef struct PieceGen {
    const Terrain *t;
    const uint8_t *cmap, *road; /* n x n: cluster index (0xFF none), road bits */
    const Cluster *cl;
    int count, g;
    uint8_t *grid; /* g x g */
    int sub[4][2], nb[4][2], dir8[8][2], ring_road[4][2], ring_edge[4][2];
    int edge_slot[64], edge_prob[16], line_slot[64], line_prob[8];
    uint8_t edge_turn[8], line_turn[8];
    int8_t pattern[21 * 64];
    int passes, rounds;
} PieceGen;

static bool read_ints(uint32_t addr, int count, int *out)
{
    for (int k = 0; k < count; k++) {
        uint32_t w = gamedata_word(addr + 4u * (uint32_t)k, 0x7FFFFFFFu);
        if (w == 0x7FFFFFFFu)
            return false;
        out[k] = (int32_t)w;
    }
    return true;
}

static bool read_bytes(uint32_t addr, int count, uint8_t *out)
{
    for (int k = 0; k < count; k += 4) {
        uint32_t w = gamedata_word(addr + (uint32_t)k, 0x7FFFFFFFu);
        if (w == 0x7FFFFFFFu)
            return false;
        for (int b = 0; b < 4 && k + b < count; b++)
            out[k + b] = (uint8_t)(w >> (8 * b));
    }
    return true;
}

static uint8_t piece_byte(int model, int turn) /* FUN_08aacf40 */
{
    return (uint8_t)((((model & 0xFF) % 7) + 1) << 4 | (turn & 15));
}

/* FUN_08aa5858: put a cell's four squares (buf, 0 = none) on the grid where free. */
static int put_squares(PieceGen *s, int cx, int cy, const uint8_t buf[4])
{
    int placed = 0;
    for (int k = 0; k < 4; k++) {
        if (!buf[k])
            continue;
        int gx = cx * 2 + s->sub[k][0], gy = cy * 2 + s->sub[k][1];
        if (gx < s->g && gy < s->g && !s->grid[gy * s->g + gx]) {
            s->grid[gy * s->g + gx] = buf[k];
            placed++;
        }
    }
    return placed;
}

/* FUN_0891f9b8 with one map: -1 when the cell is blocked (a road there, or outside
 * any cluster); else a bit per neighbour (0x08bf714c) on a road / in another cluster. */
static int neighbour_mask(const PieceGen *s, int x, int y, const uint8_t *clusters, const uint8_t *roads)
{
    int n = s->t->size, i = y * n + x, mask = 0;
    int c = clusters ? (int8_t)clusters[i] : -1;
    if (clusters && c == -1)
        return -1;
    if (roads && roads[i])
        return -1;
    for (int k = 0; k < 4; k++) {
        int nx = x + s->nb[k][0], ny = y + s->nb[k][1];
        if (!in_grid(nx, ny, n, n))
            continue;
        int j = ny * n + nx;
        if ((clusters && (int8_t)clusters[j] != c) || (roads && roads[j]))
            mask |= 1 << k;
    }
    return mask;
}

/* FUN_08aa5974: a cell's squares from its neighbour mask, each with the mask's chance. */
static int edge_squares(PieceGen *s, int mask, int model, uint8_t buf[4])
{
    int got = 0;
    for (int k = 0; k < 4; k++) {
        int slot = s->edge_slot[mask * 4 + k];
        buf[k] = 0;
        if (slot == -1 || s->edge_prob[mask] < rnd() % 100)
            continue;
        buf[k] = piece_byte(model, s->edge_turn[slot & 7]);
        got++;
    }
    return got;
}

/* FUN_08aa5a78: a line's squares, by its direction (and whether it's the first cell). */
static int line_squares(PieceGen *s, int dir, int model, bool first, uint8_t buf[4])
{
    int got = 0;
    for (int k = 0; k < 4; k++) {
        int slot = s->line_slot[(first ? 32 : 0) + dir * 4 + k];
        buf[k] = 0;
        if (slot == -1 || s->line_prob[dir] < rnd() % 100)
            continue;
        buf[k] = piece_byte(model, s->line_turn[slot & 7]);
        got++;
    }
    return got;
}

/* FUN_08aa5b88 (along roads) and FUN_08aa8304 (along the cluster's edge): rings
 * of growing size around the cluster's centre, in the four quadrants; a cell of the
 * cluster with no road on it whose neighbour mask (roads, or other clusters) gives
 * squares gets them. */
static int ring_pieces(PieceGen *s, int idx, int model, int want, bool along_road)
{
    const Terrain *t = s->t;
    if (idx < 0 || idx >= s->count || want < 1)
        return 0;
    int n = t->size, cells = t->cells_x, placed = 0;
    const Cluster *c = &s->cl[idx];
    const int (*ring)[2] = along_road ? s->ring_road : s->ring_edge;
    for (int r = 0; r < cells && placed < want; r++)
        for (int q = 0; q < 4 && placed < want; q++)
            for (int i = 0; i < r && placed < want; i++) {
                int a = r - i, b = i;
                if (q & 1) {
                    a = i;
                    b = r - i;
                }
                int x = c->x + a * ring[q][0], y = c->y + b * ring[q][1];
                if (x < t->off_x || y < t->off_z || x >= cells + t->off_x || y >= cells + t->off_z)
                    continue;
                if (s->cmap[y * n + x] != (uint8_t)idx)
                    continue;
                int mask;
                if (along_road) {
                    mask = neighbour_mask(s, x, y, NULL, s->road);
                } else {
                    if (s->road[y * n + x])
                        continue;
                    mask = neighbour_mask(s, x, y, s->cmap, NULL);
                }
                if (mask == -1)
                    continue;
                uint8_t buf[4];
                if (edge_squares(s, mask, model, buf) < 1)
                    continue;
                placed += put_squares(s, x - t->off_x, y - t->off_z, buf);
            }
    return placed;
}

/* FUN_08aa5ea4: two lines out of the cluster's centre, in two of the diagonals
 * (1, 3, 5, 7 shuffled with the random comparator), over the cluster's road-free
 * cells. */
static int line_pieces(PieceGen *s, int idx, int model, int want)
{
    const Terrain *t = s->t;
    if (idx < 0 || idx >= s->count || want < 1)
        return 0;
    int dirs[4] = {1, 3, 5, 7}, n = t->size, cells = t->cells_x, placed = 0;
    game_qsort(dirs, 4, cmp_random);
    for (int l = 0; l < 2 && placed < want; l++) {
        int d = dirs[l], x = s->cl[idx].x - t->off_x, y = s->cl[idx].y - t->off_z;
        bool first = true;
        while (x >= 0 && y >= 0 && x < cells && y < cells && placed < want) {
            int i = (y + t->off_z) * n + x + t->off_x;
            if (!s->road[i] && s->cmap[i] == (uint8_t)idx) {
                uint8_t buf[4];
                line_squares(s, d, model, first, buf);
                placed += put_squares(s, x, y, buf);
            }
            first = false;
            x += s->dir8[d][0];
            y += s->dir8[d][1];
        }
    }
    return placed;
}

/* FUN_08aa7d00: one of the 21 8 x 8 patterns at the cluster's centre (in squares),
 * flipped by a random quarter and maybe transposed, shifted by a random amount that
 * grows with `spread`; each square of the cluster, off the roads and free, takes the
 * pattern's model (>= 0) with the given turn. */
static int pattern_pieces(PieceGen *s, int idx, int pat, int want, int turn, int spread)
{
    const Terrain *t = s->t;
    if (idx < 0 || idx >= s->count || want < 1)
        return 0;
    int r = rnd() & 7, q = r / 2, transpose = r & 1;
    int c0 = (q & 1) ? 7 : 0, c1 = (q & 1) ? -1 : 8, cs = (q & 1) ? -1 : 1;
    int r0 = (q & 2) ? 7 : 0, r1 = (q & 2) ? -1 : 8, rs = (q & 2) ? -1 : 1;
    int ox = 0, oy = 0;
    if (spread > 0) {
        int a = ((rnd() & 7) + spread * 8 - 8) / 2;
        int b = ((rnd() & 7) + spread * 8 - 8) / 2;
        int side = rnd() & 3;
        ox = side >= 2 ? a : -a;
        oy = side == 1 || side == 3 ? b : -b;
    }
    int n = t->size, placed = 0;
    const Cluster *c = &s->cl[idx];
    const int8_t *p = &s->pattern[pat * 64];
    for (int row = r0, rc = 0; row != r1 && rc < 8 && placed < want; row += rs, rc++)
        for (int col = c0, cc = 0; col != c1 && cc < 8 && placed < want; col += cs, cc++) {
            int gx = ox + col + (c->x - t->off_x) * 2, gy = oy + row + (c->y - t->off_z) * 2;
            if (gx < 0 || gy < 0 || gx >= s->g || gy >= s->g)
                continue;
            int i = (t->off_z + gy / 2) * n + t->off_x + gx / 2;
            if (s->cmap[i] != (uint8_t)idx || s->road[i] || s->grid[gy * s->g + gx])
                continue;
            int v = transpose ? p[rc + 8 * cc] : p[rc * 8 + cc];
            if (v >= 0) {
                s->grid[gy * s->g + gx] = piece_byte(v, turn);
                placed++;
            }
        }
    return placed;
}

/* The list sorts (FUN_08aa5820 with LAB_08aa5670 / 560c / 56c8): clusters with no
 * cells last; else by size, by height (both largest first) or by distance from
 * grid cell (16, 16) (nearest first). */
static const Cluster *g_sort_cl;
static int cmp_cl_guard(const Cluster *a, const Cluster *b)
{
    return a->count <= 0 ? 1 : b->count <= 0 ? -1 : 0;
}
static int cmp_cl_count(const int *a, const int *b)
{
    const Cluster *x = &g_sort_cl[*a], *y = &g_sort_cl[*b];
    int gd = cmp_cl_guard(x, y);
    return gd ? gd : y->count < x->count ? -1 : x->count < y->count ? 1 : 0;
}
static int cmp_cl_height(const int *a, const int *b)
{
    const Cluster *x = &g_sort_cl[*a], *y = &g_sort_cl[*b];
    int gd = cmp_cl_guard(x, y);
    return gd ? gd : y->height < x->height ? -1 : x->height < y->height ? 1 : 0;
}
static int cmp_cl_middle(const int *a, const int *b)
{
    const Cluster *x = &g_sort_cl[*a], *y = &g_sort_cl[*b];
    int gd = cmp_cl_guard(x, y);
    if (gd)
        return gd;
    int dx = (16 - x->x) * (16 - x->x) + (16 - x->y) * (16 - x->y);
    int dy = (16 - y->x) * (16 - y->x) + (16 - y->y) * (16 - y->y);
    return dx < dy ? -1 : dy < dx ? 1 : 0;
}

static int round_log2(int v) /* (int)(logf(v) / logf(2) +- 0.5) */
{
    float f = logf((float)v) / logf(2.0f);
    return (int)(f >= 0.0f ? f + 0.5f : f - 0.5f);
}

static bool piece_tables(PieceGen *s)
{
    int rounds[2], pat[21 * 16];
    if (!read_dirs(PIECE_SUB, 4, s->sub) || !read_dirs(NEIGHBOUR_DIRS, 4, s->nb) ||
        !read_dirs(PIECE_DIR8, 8, s->dir8) || !read_dirs(PIECE_RING_ROAD, 4, s->ring_road) ||
        !read_dirs(PIECE_RING_EDGE, 4, s->ring_edge) || !read_ints(PIECE_EDGE_SLOT, 64, s->edge_slot) ||
        !read_ints(PIECE_EDGE_PROB, 16, s->edge_prob) || !read_ints(PIECE_LINE_SLOT, 64, s->line_slot) ||
        !read_ints(PIECE_LINE_PROB, 8, s->line_prob) || !read_bytes(PIECE_EDGE_TURN, 8, s->edge_turn) ||
        !read_bytes(PIECE_LINE_TURN, 8, s->line_turn) || !read_ints(PIECE_ROUNDS, 2, rounds) ||
        !read_ints(PIECE_PATTERNS, 21 * 16, pat))
        return false;
    memcpy(s->pattern, pat, sizeof s->pattern);
    s->passes = rounds[0];
    s->rounds = rounds[1];
    return true;
}

/* FUN_08aa77f8. Block 9 (file 0xE0) bytes 2 and 3: how many squares step 1 and
 * step 2 place. Step 1 (passes of 0x08c8b6b0, 1): every cluster in the sorted list
 * (by size, then height, then nearest the middle) gets about log2(size) squares
 * from a placer picked by random % 5: 0-1 the cluster's edge, 2-3 along roads, 4
 * two lines (each with random model 0 / 1). Step 2 (rounds of 0x08c8b6b0 + 4, 8;
 * clusters by height): a random pattern at each cluster, spread by log2(round) + 1,
 * turned by a random even turn. */
static void place_pieces(Terrain *t, const uint8_t *p, const uint8_t *cmap, const uint8_t *road, const Cluster *cl,
                         int count)
{
    const uint8_t *b9 = p + 0xE0;
    int want1 = b9[2], want2 = b9[3];
    PieceGen s = {.t = t, .cmap = cmap, .road = road, .cl = cl, .count = count, .g = t->cells_x * 2};
    if (s.g < 1 || count < 1 || !piece_tables(&s))
        return;
    s.grid = SDL_calloc(1, (size_t)(s.g * s.g));
    int *list = SDL_malloc(sizeof *list * (size_t)count);
    if (!s.grid || !list) {
        SDL_free(s.grid);
        SDL_free(list);
        return;
    }
    for (int k = 0; k < count; k++)
        list[k] = k;
    g_sort_cl = cl;
    game_qsort(list, count, cmp_cl_count);
    game_qsort(list, count, cmp_cl_height);
    game_qsort(list, count, cmp_cl_middle);
    int placed = 0;
    for (int pass = 0; pass < s.passes && placed < want1; pass++)
        for (int k = 0; k < count && placed < want1; k++) {
            const Cluster *c = &cl[list[k]];
            int want = SDL_min(round_log2(c->count), want1 - placed);
            int pick = rnd() % 5, model = (rnd() & 1) == 0;
            if (pick < 2)
                placed += ring_pieces(&s, c->index, model, want, false);
            else if (pick < 4)
                placed += ring_pieces(&s, c->index, model, want, true);
            else
                placed += line_pieces(&s, c->index, model, want);
        }
    int step1 = placed;
    game_qsort(list, count, cmp_cl_height);
    placed = 0;
    for (int round = 1; round <= s.rounds && placed < want2; round++)
        for (int k = 0; k < count && placed < want2; k++) {
            int spread = round_log2(round);
            int pat = rnd() % 21, turn = (rnd() & 7) * 2;
            placed += pattern_pieces(&s, cl[list[k]].index, pat, want2 - placed, turn, spread + 1);
        }
    SDL_free(list);
    int marked = 0;
    for (int i = 0; i < s.g * s.g; i++)
        marked += s.grid[i] != 0;
    t->props = SDL_calloc((size_t)SDL_max(marked, 1), sizeof *t->props);
    if (t->props) {
        /* FUN_08aadaec: each square's piece at its middle, as the scenery. */
        float cw = t->size_x / (float)s.g, ch = t->size_z / (float)s.g;
        for (int y = 0; y < s.g; y++)
            for (int x = 0; x < s.g; x++) {
                uint8_t b = s.grid[y * s.g + x];
                if (!b)
                    continue;
                TerrainProp *pr = &t->props[t->n_props++];
                pr->model = (uint8_t)(TERRAIN_BUILD_MODEL + ((b >> 4) - 1) % 7);
                pr->turn = b & 15;
                pr->x = t->min_x + (float)x * cw + cw * 0.5f;
                pr->z = t->min_z + (float)y * ch + ch * 0.5f;
            }
    }
    SDL_free(s.grid);
    SDL_Log("[terrain] map %02d pieces: %d (step 1 %d of %d, step 2 %d of %d)", t->map, t->n_props, step1, want1,
            placed, want2);
    if (t->n_props)
        SDL_Log("[terrain] map %02d pieces: first at (%.1f, %.1f)", t->map, t->props[0].x, t->props[0].z);
}

/* CStageGenerator's built-map steps: clusters (FUN_08aa5240: up to 256, of the whole
 * n x n height grid) and the painter (FUN_08aa6ee0). Every cell gets its corner
 * code (FUN_0891f7c8) and roads run out from the three biggest clusters
 * (FUN_0891f8e0); on the field's top and bottom rows a vertical road (bits 10)
 * ends there (2 / 8), on its left and right columns a horizontal one (5) does
 * (4 / 1). Then every grid cell, in order: a road's tile, else a slope's tile by
 * corner code, else a flat tile, set b on odd clusters (and outside any) and c on
 * even ones, variant random % 3. */
static uint8_t *paint_built(Terrain *t, const uint8_t *p, const uint8_t *edge)
{
    BuiltDirs dd;
    uint8_t corner_tile[55], road_tile[16];
    if (!gamedata_available() || !read_dirs(DIRS_LABEL, 4, dd.label) || !read_dirs(QUADS_LABEL, 4, dd.quad) ||
        !read_dirs(DIRS_MERGE, 4, dd.merge) || !read_dirs(OFFS_FLAT, 3, dd.flat) ||
        !read_dirs(QUADS_CENTRE, 4, dd.centre) || !read_dirs(DIRS_ROAD, 4, dd.road) ||
        !painter_tables(corner_tile, road_tile)) {
        SDL_Log("[terrain] map %02d: built-map painter needs the EBOOT's tables", t->map);
        return NULL;
    }
    int n = t->size, nn = n * n;
    uint8_t *cmap = SDL_malloc((size_t)nn), *corner = SDL_calloc(1, (size_t)nn), *road = SDL_calloc(1, (size_t)nn);
    uint8_t *tile = SDL_calloc(1, (size_t)nn);
    Cluster *cl = SDL_calloc(256, sizeof *cl);
    if (!cmap || !corner || !road || !tile || !cl) {
        SDL_free(cmap);
        SDL_free(corner);
        SDL_free(road);
        SDL_free(tile);
        SDL_free(cl);
        return NULL;
    }
    int count = find_clusters(n, n, 256, t->h, edge, cmap, cl, &dd);
    for (int y = 0; y + 1 < n; y++)
        for (int x = 0; x + 1 < n; x++)
            corner[y * n + x] = (uint8_t)corner_code(t->h[y * n + x], t->h[y * n + x + 1], t->h[(y + 1) * n + x + 1],
                                                     t->h[(y + 1) * n + x]);
    for (int k = 0; k < SDL_min(3, count); k++)
        lay_roads(n, n, cl[k].x, cl[k].y, corner, road, &dd);
    for (int x = t->off_x; x < t->off_x + t->cells_x; x++) {
        uint8_t *top = &road[t->off_z * n + x], *bottom = &road[(t->off_z + t->cells_z - 1) * n + x];
        if (*top == 10)
            *top = 2;
        if (*bottom == 10)
            *bottom = 8;
    }
    for (int y = t->off_z; y < t->off_z + t->cells_z; y++) {
        uint8_t *left = &road[y * n + t->off_x], *right = &road[y * n + t->off_x + t->cells_x - 1];
        if (*left == 5)
            *left = 4;
        if (*right == 5)
            *right = 1;
    }
    int roads = 0;
    for (int i = 0; i < nn; i++) {
        if (road[i]) {
            tile[i] = road_tile[road[i] & 15];
            roads++;
        } else if (corner[i]) {
            tile[i] = corner_tile[SDL_min(corner[i], 54)];
        } else {
            int set = (cmap[i] & 1) ? 1 : 2;
            tile[i] = (uint8_t)(set << 4 | (rnd() % 3));
        }
    }
    SDL_Log("[terrain] map %02d built tiles: %d clusters (biggest %d cells), %d road cells", t->map, count,
            count ? cl[0].count : 0, roads);
    if (make_shade(t, p))
        place_pieces(t, p, cmap, road, cl, count);
    SDL_free(cmap);
    SDL_free(corner);
    SDL_free(road);
    SDL_free(cl);
    return tile;
}

/* The cells' tiles (CLand FUN_0892783c, the blended build used when block 0 byte
 * 0x1F is 0). For each cell, its four corners' layers (3 and up count as 0) and the
 * last variant seen for each: pass 0 gets layer 0's tile when a corner has it; then
 * layers 1 and 2 in turn while fewer than four corners are counted: a layer on all
 * four corners replaces pass 0; otherwise it goes on its own pass, blended by the
 * corners' alpha (255 on a corner of that layer, else 0; 0 all along the field's
 * edge), with tile (0, 0) in pass 0 when nothing is under it yet. */
static void build_passes(Terrain *t)
{
    int n = t->size, cx = t->cells_x, cz = t->cells_z;
    t->pass = SDL_malloc(sizeof *t->pass * (size_t)(cx * cz));
    t->corner_alpha = SDL_calloc((size_t)(cx * cz), sizeof *t->corner_alpha);
    if (!t->pass || !t->corner_alpha)
        return;
    if (t->built) {
        /* FUN_08926f54, the built maps' land: cell (x, z) of the field gets the tile
         * of grid cell (off_x + x, off_z + z), one pass, no rotation. */
        for (int z = 0; z < cz; z++)
            for (int x = 0; x < cx; x++) {
                int8_t *ps = t->pass[z * cx + x];
                ps[0] = (int8_t)t->tile[(t->off_z + z) * n + t->off_x + x];
                ps[1] = ps[2] = -1;
            }
        return;
    }
    static const int k_corner[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
    for (int z = 0; z < cz; z++)
        for (int x = 0; x < cx; x++) {
            int cell = z * cx + x, count[3] = {0, 0, 0}, var[3] = {0, 0, 0};
            int8_t *ps = t->pass[cell];
            ps[0] = ps[1] = ps[2] = -1;
            for (int k = 0; k < 4; k++) {
                int px = x + k_corner[k][0], pz = z + k_corner[k][1];
                uint8_t b = t->tile[(t->off_z + pz) * n + t->off_x + px];
                int layer = b >> 4, v = b & 15;
                count[layer < 3 ? layer : 0]++;
                if (v < 5 && layer < 3)
                    var[layer] = v;
                for (int L = 1; L < 3; L++) { /* FUN_08b85f58: the blend meshes' alpha */
                    bool edge = px == 0 || pz == 0 || px == cx || pz == cz;
                    t->corner_alpha[cell][L - 1][k] = !edge && layer == L ? 0xFF : 0;
                }
            }
            if (count[0] > 0)
                ps[0] = (int8_t)var[0];
            int seen = count[0];
            for (int L = 1; L < 3 && seen < 4; L++) {
                if (count[L]) {
                    if (count[L] == 4) {
                        ps[0] = (int8_t)(L << 4 | var[L]);
                    } else {
                        ps[L] = (int8_t)(L << 4 | var[L]);
                        if (seen == 0)
                            ps[0] = 0;
                    }
                }
                seen += count[L];
            }
        }
}

static float cell_h(const Terrain *t, int u, int v)
{
    u = clampi(u, 0, t->size - 1);
    v = clampi(v, 0, t->size - 1);
    return t->h[v * t->size + u] * t->height / 255.0f;
}

/* The game draws the land with the GE's lighting on (FUN_08927090: vertices with
 * normals, the stage's ambient and lights). Lit here per vertex the same way: ambient +
 * diffuse x max(N.L, 0) per light, both times the vertex colour (the game's only
 * sceGuColorMaterial is ambient and diffuse). That colour is the shadow map's grey
 * (make_shade, set by FUN_089262c4), except on the last row and column, which its loops
 * leave white. A painted land's outermost points have alpha 0 (the end of FUN_0892783c),
 * so its edge fades out; a built one's don't (FUN_08926f54).
 * The game's grid has twice the points; the ones between are the averages along the
 * cell's sides and its (1, 0) - (0, 1) diagonal, so a cell's two triangles here have the
 * same places and greys. Its normals are of the finer grid, the port's are not. */
static uint32_t light_vertex(const Terrain *t, int u, int v)
{
    float dx = t->size_x / (float)t->cells_x, dz = t->size_z / (float)t->cells_z;
    float nx = (cell_h(t, u - 1, v) - cell_h(t, u + 1, v)) / (2 * dx);
    float nz = (cell_h(t, u, v - 1) - cell_h(t, u, v + 1)) / (2 * dz);
    float nl = sqrtf(nx * nx + 1 + nz * nz);
    float rgb[3];
    for (int ch = 0; ch < 3; ch++)
        rgb[ch] = (float)((t->lights.ambient >> (8 * ch)) & 0xFF);
    for (int l = 0; l < 2; l++) {
        if (!t->lights.on[l])
            continue;
        const float *d = t->lights.dir[l];
        float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dl < 1e-6f)
            continue;
        float lam = SDL_max((nx * d[0] + d[1] + nz * d[2]) / (nl * dl), 0.0f);
        for (int ch = 0; ch < 3; ch++)
            rgb[ch] += lam * (float)((t->lights.diffuse[l] >> (8 * ch)) & 0xFF);
    }
    int x = u - t->off_x, z = v - t->off_z;
    float grey = t->shade && x < t->cells_x && z < t->cells_z ? (float)t->shade[v * t->size + u] / 255.0f : 1.0f;
    bool faded = t->tile && !t->built && (x == 0 || z == 0 || x == t->cells_x || z == t->cells_z);
    uint32_t c = faded ? 0 : 0xFF000000u;
    for (int ch = 0; ch < 3; ch++)
        c |= (uint32_t)clampi((int)(rgb[ch] * grey), 0, 255) << (8 * ch);
    return c;
}

/* Vertex k (0, 1) of point i of strip `row` in t->verts, and corner k of cell (x, z) */
static TVertex *strip_vertex(const Terrain *t, int row, int i, int k)
{
    return &t->verts[(row * (t->cells_x + 1) + i) * 2 + k];
}

static const TVertex *cell_corner(const Terrain *t, int x, int z, int k)
{
    return strip_vertex(t, z, x + k % 2, k / 2);
}

static void build_mesh(Terrain *t)
{
    int w = t->cells_x + 1;
    float dx = t->size_x / (float)t->cells_x, dz = t->size_z / (float)t->cells_z;
    /* In the PSP heap: the GE reads vertices through PSP addresses. */
    t->verts = heap_alloc(&g_default_heap, (uint32_t)(sizeof(TVertex) * (size_t)(w * 2 * t->cells_z)), 16, "land", 0);
    if (!t->verts)
        return;
    for (int row = 0; row < t->cells_z; row++)
        for (int i = 0; i < w; i++)
            for (int k = 0; k < 2; k++) {
                int u = t->off_x + i, v = t->off_z + row + k;
                TVertex *o = strip_vertex(t, row, i, k);
                o->color = light_vertex(t, u, v);
                o->u = (float)i;
                o->v = (float)(row + k);
                o->x = t->min_x + (float)i * dx;
                o->z = t->min_z + (float)(row + k) * dz;
                o->y = cell_h(t, u, v);
            }
    if (!t->tile)
        return;
    /* The tiled ground: each cell's four corners (as a strip: 0,0 1,0 0,1 1,1), one
     * tile per cell, as the game's grid mesh maps them. */
    build_passes(t);
    t->cell_verts = heap_alloc(&g_default_heap, (uint32_t)(sizeof(TVertex) * 4u * (size_t)(t->cells_x * t->cells_z)),
                               16, "land", 0);
    if (!t->cell_verts || !t->pass)
        return;
    for (int z = 0; z < t->cells_z; z++)
        for (int x = 0; x < t->cells_x; x++)
            for (int k = 0; k < 4; k++) {
                const TVertex *g = cell_corner(t, x, z, k);
                TVertex *o = &t->cell_verts[(z * t->cells_x + x) * 4 + k];
                *o = *g;
                o->u = (float)(k % 2);
                o->v = (float)(k / 2);
            }
}

/* CStageModel's file names (FUN_08aab128 nature, FUN_08aab1fc build, FUN_08aab330
 * pieces) swap the map number before the sprintf: 12 -> 2, 13 -> 9, 17 and 23 -> 16.
 * Those maps have their own land/param/mapNN_a.mpp (the generator, lights and fog)
 * but no land/mapNN folder; the floor pictures' pointer table (0x08c7fc10, 0xC0 a
 * map) points them at the same folders. Map 12 is the training area most story
 * missions, the arena and many Test Program stages use: without the swap its floor
 * had no pictures and drew black. */
int terrain_files_map(int map)
{
    if (map == 12)
        return 2;
    if (map == 13)
        return 9;
    if (map == 17 || map == 23)
        return 16;
    return map;
}

#define FAR_TABLE 0x00476EE8u /* 25 pointers to the _distant.dlg paths, 0x08c7aee8 (FUN_088c3ddc) */

/* CDistantLandGridMngr's file (FUN_088c318c): "DLGD", 0, 0x40, then +0xc the size of the
 * grid's head and +0x10 where it starts: points across x and z, a cell's two sizes, the
 * low corner and the size (x, height, z), then the heights as floats, row by row. */
static void far_load(Terrain *t)
{
    if (t->map < 0 || t->map > 24)
        return;
    uint32_t name = gamedata_word(FAR_TABLE + 4u * (uint32_t)t->map, 0);
    const char *path = name ? gamedata_string(name >= 0x08804000u ? name - 0x08804000u : name) : NULL;
    int32_t size = path ? fileio_file_size(path) : 0;
    uint8_t *b = size > 0x40 ? SDL_malloc((size_t)size) : NULL;
    if (b && fileio_read_file(path, b, (uint32_t)size) == size && !memcmp(b, "DLGD", 4) && rd32(b + 4) == 0 &&
        rd32(b + 8) == 0x40) {
        uint32_t at = rd32(b + 0x10), room = (uint32_t)size;
        const uint8_t *q = b + at;
        uint32_t nx = at <= room - 40 ? rd32(q) : 0, nz = nx ? rd32(q + 4) : 0;
        if (nx >= 2 && nz >= 2 && nx < 4096 && nz < 4096 && nx * nz <= (room - at - 40) / 4 && rdf(q + 8) > 0.0f &&
            rdf(q + 12) > 0.0f)
            t->far = SDL_malloc((size_t)(nx * nz) * sizeof *t->far);
        if (t->far) {
            t->far_nx = (int)nx;
            t->far_nz = (int)nz;
            for (int k = 0; k < 2; k++) {
                t->far_cell[k] = rdf(q + 8 + 4 * k);
                t->far_min[k] = rdf(q + 16 + 8 * k);
                t->far_size[k] = rdf(q + 28 + 8 * k);
            }
            for (uint32_t i = 0; i < nx * nz; i++)
                t->far[i] = rdf(q + 40 + 4 * i);
        }
    }
    SDL_free(b);
    if (t->far)
        SDL_Log("[terrain] map %02d: land round the field %dx%d points, %.0fx%.0f units, base %.2f", t->map, t->far_nx,
                t->far_nz, t->far_size[0], t->far_size[1], t->far_base);
    else
        SDL_Log("[terrain] map %02d: no land round the field", t->map);
}

/* The land of parameter block p with map `map`'s pictures. */
static Terrain *build(int map, const uint8_t *p, const uint32_t *seed)
{
    char path[64];
    Terrain *t = SDL_calloc(1, sizeof *t);
    if (!t)
        return NULL;
    t->map = map;
    if (!generate(t, p, seed)) {
        terrain_free(t);
        return NULL;
    }
    int lo = 255, hi = 0;
    long sum = 0;
    for (int v = 0; v <= t->cells_z; v++)
        for (int u = 0; u <= t->cells_x; u++) {
            int h = t->h[(t->off_z + v) * t->size + t->off_x + u];
            lo = SDL_min(lo, h);
            hi = SDL_max(hi, h);
            sum += h;
        }
    SDL_Log("[terrain] map %02d heights: %d..%d, mean %ld", map, lo, hi, sum / ((t->cells_x + 1) * (t->cells_z + 1)));
    build_mesh(t);
    far_load(t);
    int fm = terrain_files_map(map);
    SDL_snprintf(path, sizeof path, "land/map%02d/map%02d_a00.gim", fm, fm);
    t->tex = picture_load(path);
    if (t->tile && t->cell_verts) {
        /* Blended maps use sets a-c with 5 variants; built maps a-d, a and d with 12. */
        for (int L = 0; L < (t->built ? 4 : 3); L++)
            for (int v = 0; v < (t->built && (L == 0 || L == 3) ? 12 : 5); v++) {
                SDL_snprintf(path, sizeof path, "land/map%02d/map%02d_%c%02d.gim", fm, fm, 'a' + L, v);
                t->tiles[L][v] = picture_load(path);
            }
        SDL_snprintf(path, sizeof path, "land/map%02d/map%02d_a00.gim", fm, fm);
    }
    SDL_Log("[terrain] map %02d: %dx%d grid (%dx%d cells), %.0fx%.0f units, height %.0f, texture %s", map, t->size,
            t->size, t->cells_x, t->cells_z, t->size_x, t->size_z, t->height, t->tex ? path : "none");
    SDL_Log("[terrain] map %02d: gravity %.1f", map, terrain_gravity(map, 117.6f));
    return t;
}

Terrain *terrain_load(int map)
{
    return terrain_load_seeded(map, NULL);
}

Terrain *terrain_load_seeded(int map, const uint32_t *seed)
{
    char path[64];
    SDL_snprintf(path, sizeof path, "land/param/map%02d_a.mpp", map);
    uint8_t p[TERRAIN_PARAMS];
    if (fileio_file_size(path) < (int32_t)sizeof p || fileio_read_file(path, p, sizeof p) < (int32_t)sizeof p ||
        memcmp(p, "CHLG", 4)) {
        SDL_Log("[terrain] %s: missing or not a CHLG file", path);
        return NULL;
    }
    if (seed)
        SDL_Log("[terrain] map %02d: the battle's seed 0x%08X (the file's 0x%08X)", map, (unsigned)*seed,
                (unsigned)rd32(p + 0x40));
    return build(map, p, seed);
}

Terrain *terrain_load_params(int map, const uint8_t p[TERRAIN_PARAMS])
{
    /* the game takes any block; these would divide by zero below */
    if (memcmp(p, "CHLG", 4) || p[0x5C] < 1 || p[0x5D] < 1 || !(rdf(p + 0x50) > 0.0f) || !(rdf(p + 0x58) > 0.0f)) {
        SDL_Log("[terrain] map %02d: not a usable parameter block", map);
        return NULL;
    }
    return build(map, p, NULL);
}

void terrain_relight(Terrain *t, const uint8_t p[TERRAIN_PARAMS])
{
    if (!t || !t->verts)
        return;
    read_lights(t, p);
    for (int row = 0; row < t->cells_z; row++)
        for (int i = 0; i <= t->cells_x; i++)
            for (int k = 0; k < 2; k++)
                strip_vertex(t, row, i, k)->color = light_vertex(t, t->off_x + i, t->off_z + row + k);
    if (t->cell_verts)
        for (int z = 0; z < t->cells_z; z++)
            for (int x = 0; x < t->cells_x; x++)
                for (int k = 0; k < 4; k++)
                    t->cell_verts[(z * t->cells_x + x) * 4 + k].color = cell_corner(t, x, z, k)->color;
}

/* CBattleScene's gravity (FUN_0885ecd4 -> FUN_088619e0): the CHLG file's word +8 is a
 * CStageSetup row (0x08c39138, 16 bytes), whose first word picks one of three
 * gravities (0x08c392c8, FUN_08ab1508: kinds 0-2). */
#define STAGE_SETUP 0x00435138u /* 0x08c39138 */
#define GRAVITIES 0x004352C8u   /* 0x08c392c8 */

int terrain_gravity_kind(int map)
{
    char path[64];
    SDL_snprintf(path, sizeof path, "land/param/map%02d_a.mpp", map);
    uint8_t p[TERRAIN_PARAMS]; /* read as terrain_load does (a short read isn't allowed) */
    if (fileio_file_size(path) < (int32_t)sizeof p || fileio_read_file(path, p, sizeof p) < (int32_t)sizeof p ||
        memcmp(p, "CHLG", 4))
        return -1;
    int32_t row;
    memcpy(&row, p + 8, 4);
    if (row < 0 || row > 0xFF)
        return -1;
    int kind = (int)gamedata_word(STAGE_SETUP + 16u * (uint32_t)row, 0xFFFFFFFFu);
    return kind >= 0 && kind <= 2 ? kind : -1;
}

int terrain_radiation(int map)
{
    char path[64];
    SDL_snprintf(path, sizeof path, "land/param/map%02d_a.mpp", map);
    uint8_t p[TERRAIN_PARAMS];
    if (fileio_file_size(path) < (int32_t)sizeof p || fileio_read_file(path, p, sizeof p) < (int32_t)sizeof p ||
        memcmp(p, "CHLG", 4))
        return 0;
    int32_t row;
    memcpy(&row, p + 8, 4);
    if (row < 0 || row > 0xFF)
        return 0;
    int level = (int)gamedata_word(STAGE_SETUP + 16u * (uint32_t)row + 4u, 0);
    if (level < 0 || level > 4)
        return 0;
    return (int)gamedata_word(0x004352D4u + 4u * (uint32_t)level, 0); /* 0x08c392d4 */
}

/* How fast the battle's visibility (CBattleScene +0xd4b88, 500 at the start) comes
 * back after a Jamming Fog, per second: 0x08bd7614 by the stage-setup row (the
 * parameter file's +8, as for the gravity), added each frame and capped at 500 by
 * the scene's update (FUN_088689c8, after the bullets). The table
 * is read for rows 0-23 (12, 6 or 30 a second); past that the next data starts. */
float terrain_visibility_rate(int map, float fallback)
{
    char path[64];
    SDL_snprintf(path, sizeof path, "land/param/map%02d_a.mpp", map);
    uint8_t p[TERRAIN_PARAMS];
    if (fileio_file_size(path) < (int32_t)sizeof p || fileio_read_file(path, p, sizeof p) < (int32_t)sizeof p ||
        memcmp(p, "CHLG", 4))
        return fallback;
    int32_t row;
    memcpy(&row, p + 8, 4);
    if (row < 0 || row >= 24)
        return fallback;
    uint32_t w = gamedata_word(0x003D3614u + 4u * (uint32_t)row, 0); /* 0x08bd7614 */
    float r;
    memcpy(&r, &w, sizeof r);
    return r > 0.0f && r < 1000.0f ? r : fallback;
}

float terrain_gravity(int map, float fallback)
{
    int kind = terrain_gravity_kind(map);
    if (kind < 0)
        return fallback;
    uint32_t w = gamedata_word(GRAVITIES + 4u * (uint32_t)kind, 0);
    float g;
    memcpy(&g, &w, sizeof g);
    return g > 0.0f ? g : fallback;
}

/* CStageSetup's fragment gravity (FUN_08ab15c8: 0x08c392e8 by the gravity kind),
 * which CFragmentMgr pulls its pieces down with (FUN_088f0288 / FUN_088ef87c). */
float terrain_fragment_gravity(int map, float fallback)
{
    int kind = terrain_gravity_kind(map);
    if (kind < 0 || kind > 2)
        return fallback;
    uint32_t w = gamedata_word(0x004352E8u + 4u * (uint32_t)kind, 0);
    float g;
    memcpy(&g, &w, sizeof g);
    return g > 0.0f && g < 10000.0f ? g : fallback;
}

void terrain_free(Terrain *t)
{
    if (!t)
        return;
    if (t->tex)
        picture_release(t->tex);
    for (int L = 0; L < 4; L++)
        for (int v = 0; v < 12; v++)
            if (t->tiles[L][v])
                picture_release(t->tiles[L][v]);
    if (t->cell_verts)
        heap_free(&g_default_heap, t->cell_verts);
    SDL_free(t->tile);
    SDL_free(t->props);
    SDL_free(t->far);
    SDL_free(t->pass);
    SDL_free(t->corner_alpha);
    SDL_free(t->h);
    SDL_free(t->shade);
    if (t->verts)
        heap_free(&g_default_heap, t->verts);
    SDL_free(t);
}

void terrain_extent(const Terrain *t, float out[4])
{
    out[0] = t->min_x;
    out[1] = t->min_z;
    out[2] = t->size_x;
    out[3] = t->size_z;
}

void terrain_cells(const Terrain *t, int *cells_x, int *cells_z)
{
    *cells_x = t ? t->cells_x : 0;
    *cells_z = t ? t->cells_z : 0;
}

bool terrain_cell_quad(const Terrain *t, int iu, int iv, float out[4][3])
{
    if (!t || !t->verts || iu < 0 || iv < 0 || iu >= t->cells_x || iv >= t->cells_z)
        return false;
    for (int k = 0; k < 4; k++) {
        /* the same vertices terrain_draw uses (and cell_verts copies) */
        const TVertex *g = cell_corner(t, iu, iv, k);
        out[k][0] = g->x;
        out[k][1] = g->y;
        out[k][2] = g->z;
    }
    return true;
}

/* CBattleScene +0xd4b84 (FUN_08862ce4): the highest point of the land grid's cell
 * boxes, the top of any cell corner. */
float terrain_max_height(const Terrain *t)
{
    float top = 0.0f;
    for (int v = t->off_z; v <= t->off_z + t->cells_z; v++)
        for (int u = t->off_x; u <= t->off_x + t->cells_x; u++)
            top = fmaxf(top, cell_h(t, u, v));
    return top;
}

/* CLandGridMngr's height (FUN_08926d04): the plane of the cell's triangle under the
 * point. Each cell is split along the diagonal from its (u + 1, v) corner to its
 * (u, v + 1) one, as the land is drawn: the far triangle when the offsets across the
 * cell add up to the cell's width or more. */
float terrain_height(const Terrain *t, float x, float z)
{
    float fu = (x - t->min_x) * (float)t->cells_x / t->size_x;
    float fv = (z - t->min_z) * (float)t->cells_z / t->size_z;
    fu = SDL_clamp(fu, 0.0f, (float)t->cells_x - 0.001f);
    fv = SDL_clamp(fv, 0.0f, (float)t->cells_z - 0.001f);
    int iu = (int)fu, iv = (int)fv;
    float a = fu - (float)iu, b = fv - (float)iv;
    int u = t->off_x + iu, v = t->off_z + iv;
    float h00 = cell_h(t, u, v), h10 = cell_h(t, u + 1, v), h01 = cell_h(t, u, v + 1), h11 = cell_h(t, u + 1, v + 1);
    if (a + b < 1.0f)
        return h00 + (h10 - h00) * a + (h01 - h00) * b;
    return h11 + (h01 - h11) * (1.0f - a) + (h10 - h11) * (1.0f - b);
}

/* The ground's up direction at x, z (FUN_08926c38): the normal of the
 * same cell triangle terrain_height uses (the grid keeps each triangle's plane). */
void terrain_normal(const Terrain *t, float x, float z, float n[3])
{
    float cw = t->size_x / (float)t->cells_x, cd = t->size_z / (float)t->cells_z;
    float fu = (x - t->min_x) * (float)t->cells_x / t->size_x;
    float fv = (z - t->min_z) * (float)t->cells_z / t->size_z;
    fu = SDL_clamp(fu, 0.0f, (float)t->cells_x - 0.001f);
    fv = SDL_clamp(fv, 0.0f, (float)t->cells_z - 0.001f);
    int iu = (int)fu, iv = (int)fv;
    float a = fu - (float)iu, b = fv - (float)iv;
    int u = t->off_x + iu, v = t->off_z + iv;
    float h00 = cell_h(t, u, v), h10 = cell_h(t, u + 1, v), h01 = cell_h(t, u, v + 1), h11 = cell_h(t, u + 1, v + 1);
    float dx, dz; /* the plane's slope along x and z */
    if (a + b < 1.0f) {
        dx = (h10 - h00) / cw;
        dz = (h01 - h00) / cd;
    } else {
        dx = (h11 - h01) / cw;
        dz = (h11 - h10) / cd;
    }
    float l = sqrtf(dx * dx + 1.0f + dz * dz);
    n[0] = -dx / l;
    n[1] = 1.0f / l;
    n[2] = -dz / l;
}

/* FUN_08ae6e28 (CWorldGridMngr): the field's own grid holds from its second cell to its
 * last but one; its outermost ring of cells and everything beyond is the land round it. */
static bool in_field(const Terrain *t, float x, float z)
{
    if (!t->far)
        return true;
    const float p[2] = {x, z}, lo[2] = {t->min_x, t->min_z};
    const int cells[2] = {t->cells_x, t->cells_z};
    for (int k = 0; k < 2; k++) { /* the game counts in cells of 30 whatever the grid's are */
        int i = (int)((p[k] - t->far_min[k]) / 30.0f), first = (int)((lo[k] - t->far_min[k] + 1.0f) / 30.0f);
        if (i <= first || i >= first + cells[k] - 1)
            return false;
    }
    return true;
}

/* Inside the whole world (FUN_0885ff0c, FUN_08860018)? Its edge is outside. */
static bool in_world(const Terrain *t, float x, float z)
{
    if (!t->far)
        return x > t->min_x && x < t->min_x + t->size_x && z > t->min_z && z < t->min_z + t->size_z;
    return x > t->far_min[0] && x < t->far_min[0] + t->far_size[0] && z > t->far_min[1] &&
           z < t->far_min[1] + t->far_size[1];
}

/* The land round the field at x, z: height and slope (FUN_088c2d60, FUN_088c2bd4). */
static float far_height(const Terrain *t, float x, float z, float *dx, float *dz)
{
    float fu = (x - t->far_min[0]) / t->far_cell[0], fv = (z - t->far_min[1]) / t->far_cell[1];
    int u = clampi((int)fu, 0, t->far_nx - 2), v = clampi((int)fv, 0, t->far_nz - 2);
    float a = fu - (float)u, b = fv - (float)v;
    const float *h = t->far + v * t->far_nx + u, *g = h + t->far_nx;
    bool first = a * t->far_cell[0] + b * t->far_cell[1] < t->far_cell[0];
    float sx = first ? h[1] - h[0] : g[1] - g[0], sz = first ? g[0] - h[0] : g[1] - h[1];
    *dx = sx / t->far_cell[0];
    *dz = sz / t->far_cell[1];
    return t->far_base + (first ? h[0] + sx * a + sz * b : g[1] - sx * (1.0f - a) - sz * (1.0f - b));
}

float terrain_ground(const Terrain *t, float x, float z)
{
    float dx, dz;
    if (!in_world(t, x, z))
        return 0.0f;
    return in_field(t, x, z) ? terrain_height(t, x, z) : far_height(t, x, z, &dx, &dz);
}

void terrain_ground_normal(const Terrain *t, float x, float z, float n[3])
{
    n[0] = n[2] = 0.0f;
    n[1] = 1.0f;
    if (!in_world(t, x, z))
        return;
    if (in_field(t, x, z)) {
        terrain_normal(t, x, z, n);
        return;
    }
    float dx, dz;
    far_height(t, x, z, &dx, &dz);
    float l = sqrtf(dx * dx + 1.0f + dz * dz);
    n[0] = -dx / l;
    n[1] = 1.0f / l;
    n[2] = -dz / l;
}

/* CLand's draw (FUN_08927090): pass 0 cell by cell in its tile, then the two blend
 * passes over it with the corners' alpha. The game groups the cells by tile; the
 * order inside a pass doesn't change the picture. */
static void draw_tiled(const Terrain *t)
{
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexWrap(0, 0);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);
    sceGuTexFunc(0, 1);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    int cells = t->cells_x * t->cells_z;
    for (int pass = 0; pass < 3; pass++) {
        if (pass == 1) {
            sceGuEnable(GU_BLEND);
            sceGuBlendFunc(0, 2, 3, 0, 0); /* add, source alpha, 1 - source alpha */
            sceGuDepthMask(1); /* the overlays don't write depth (same surface, GEQUAL passes) */
        }
        const Picture *bound = NULL;
        for (int c = 0; c < cells; c++) {
            int tile = t->pass[c][pass];
            if (tile < 0)
                continue;
            const Picture *pic = (tile & 15) < 12 ? t->tiles[(tile >> 4) & 3][tile & 15] : NULL;
            if (!pic)
                pic = t->tiles[(tile >> 4) & 3][0] ? t->tiles[(tile >> 4) & 3][0] : t->tex;
            if (!pic)
                continue;
            if (pic != bound) {
                picture_bind(pic);
                bound = pic;
            }
            TVertex *v = &t->cell_verts[c * 4];
            if (pass > 0) {
                TVertex *o = sceGuGetMemory(4 * (int)sizeof *o);
                if (!o)
                    continue;
                for (int k = 0; k < 4; k++) {
                    o[k] = v[k];
                    o[k].color = (v[k].color & 0x00FFFFFFu) | (uint32_t)t->corner_alpha[c][pass - 1][k] << 24;
                }
                v = o;
            }
            sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF, 4, NULL, v);
        }
    }
    sceGuDepthMask(0);
}

void terrain_draw(const Terrain *t)
{
    if (!t || !t->verts)
        return;
    if (t->tile && t->cell_verts && t->pass) {
        draw_tiled(t);
        return;
    }
    if (t->tex) {
        sceGuEnable(GU_TEXTURE_2D);
        picture_bind(t->tex);
        sceGuTexWrap(0, 0);
        sceGuTexScale(1.0f, 1.0f);
        sceGuTexOffset(0.0f, 0.0f);
        sceGuTexFunc(0, 1);
    } else {
        sceGuDisable(GU_TEXTURE_2D);
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    int w = t->cells_x + 1;
    for (int row = 0; row < t->cells_z; row++)
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF, w * 2, NULL,
                       &t->verts[row * w * 2]);
}

const uint8_t *terrain_heights(const Terrain *t, int *size)
{
    *size = t ? t->size : 0;
    return t ? t->h : NULL;
}
