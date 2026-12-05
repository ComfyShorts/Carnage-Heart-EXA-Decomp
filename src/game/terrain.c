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
 *   0x110        light direction (f32 x3)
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
 * comparator to shuffle. Only int arrays are needed here. */

typedef int (*IntCmp)(const int *a, const int *b);

static void iswap(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}

static void ivecswap(int *a, int *b, int n)
{
    while (n-- > 0)
        iswap(a++, b++);
}

static int *med3(int *a, int *b, int *c, IntCmp cmp)
{
    return cmp(a, b) < 0 ? (cmp(b, c) < 0 ? b : (cmp(a, c) < 0 ? c : a))
                         : (cmp(b, c) > 0 ? b : (cmp(a, c) < 0 ? a : c));
}

static void game_qsort(int *a, int n, IntCmp cmp)
{
    for (;;) {
        int swapped = 0;
        if (n < 7) {
            for (int *m = a + 1; m < a + n; m++)
                for (int *l = m; l > a && cmp(l - 1, l) > 0; l--)
                    iswap(l, l - 1);
            return;
        }
        int *pm = a + n / 2;
        if (n > 7) {
            int *pl = a, *pn = a + n - 1;
            if (n > 40) {
                int d = n / 8;
                pl = med3(pl, pl + d, pl + 2 * d, cmp);
                pm = med3(pm - d, pm, pm + d, cmp);
                pn = med3(pn - 2 * d, pn - d, pn, cmp);
            }
            pm = med3(pl, pm, pn, cmp);
        }
        iswap(a, pm);
        int *pa = a + 1, *pb = a + 1, *pc = a + n - 1, *pd = a + n - 1;
        for (;;) {
            int r;
            while (pb <= pc && (r = cmp(pb, a)) <= 0) {
                if (r == 0) {
                    swapped = 1;
                    iswap(pa++, pb);
                }
                pb++;
            }
            while (pb <= pc && (r = cmp(pc, a)) >= 0) {
                if (r == 0) {
                    swapped = 1;
                    iswap(pc, pd--);
                }
                pc--;
            }
            if (pb > pc)
                break;
            iswap(pb++, pc--);
            swapped = 1;
        }
        if (!swapped) {
            for (int *m = a + 1; m < a + n; m++)
                for (int *l = m; l > a && cmp(l - 1, l) > 0; l--)
                    iswap(l, l - 1);
            return;
        }
        int *pn = a + n;
        int r = (int)SDL_min(pa - a, pb - pa);
        ivecswap(a, pb - r, r);
        r = (int)SDL_min(pd - pc, pn - pd - 1);
        ivecswap(pb, pn - r, r);
        if ((r = (int)(pb - pa)) > 1)
            game_qsort(a, r, cmp);
        if ((r = (int)(pd - pc)) > 1) {
            a = pn - r;
            n = r;
            continue;
        }
        return;
    }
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
    float min_x, min_z, size_x, size_z, height;
    float light[3];
    TerrainFog fog;
    TVertex *verts; /* (cells_x + 1) * 2 per row strip, cells_z strips */
    Picture *tex;
    /* CLandTexture (see paint_tiles): the tile byte of each grid point (layer << 4 |
     * variant), NULL when the map doesn't use the painter; each cell's tile for the
     * three passes (layer * 5 + variant, -1 none); the tile pictures. */
    uint8_t *tile;
    int8_t (*pass)[3];
    TVertex *cell_verts; /* 4 per cell, its corners; alpha per blend pass below */
    uint8_t (*corner_alpha)[2][4];
    Picture *tiles[3][5];
    TerrainProp *props; /* CStageGenerator's scenery (place_props) */
    int n_props;
};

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
static void place_props(Terrain *t, const uint8_t *p);

/* CStageGenerator, FUN_08aa610c. */
static bool generate(Terrain *t, const uint8_t *p)
{
    const uint8_t *b0 = p + 0x40, *b1 = p + 0x60, *b2 = p + 0x70, *b3 = p + 0x80, *b4 = p + 0x90,
                  *b5 = p + 0xA0, *b6 = p + 0xB0;
    mt_start(rd32(b0));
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
    SDL_free(edge);
    SDL_free(vor);

    t->min_x = rdf(b0 + 4);
    t->min_z = rdf(b0 + 12);
    t->size_x = rdf(b0 + 16);
    t->height = rdf(b0 + 20);
    t->size_z = rdf(b0 + 24);
    for (int k = 0; k < 3; k++)
        t->light[k] = rdf(p + 0x110 + 4 * k);
    t->fog.on = rd32(p + 0x130) != 0;
    t->fog.color = rd32(p + 0x134);
    t->fog.near = rdf(p + 0x138);
    t->fog.far = rdf(p + 0x13C);
    SDL_Log("[terrain] map %02d fog: %s, colour 0x%08X, %.0f..%.0f", t->map, t->fog.on ? "on" : "off",
            (unsigned)t->fog.color, t->fog.near, t->fog.far);
    if (b0[0x1F] == 0) { /* FUN_08aa49b4: this painter; byte 0x1F = 1 uses FUN_08aa6ee0 (not ported) */
        t->tile = paint_tiles(t, p);
        place_props(t, p);
    }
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
 * after FUN_08aa5014). FUN_08aa5014 builds a shadow map (CastShadow, then
 * GlobalSmoothing for block 8 byte 3 passes, then ThermalErosion) that nothing here
 * uses, but its smoothing draws random numbers, so the same passes run on a blank
 * map to keep the sequence. Then a random walk on a (cells x 2) square grid from its
 * middle, block 9 (file 0xE0) bytes 0 and 1 the distance and count; every marked
 * cell (row by row) gets ((random % 3) + 1) << 4 | (random & 15) (FUN_08aacebc): the
 * model, nature00..02, and a turn of 2 pi - turn x pi / 8 about the vertical. The
 * stage model's set-up (FUN_08aad64c) stands each at its cell's middle on the ground
 * (FUN_08926d04). The other painter's maps (byte 0x1F = 1) place pieces instead
 * (FUN_08aa77f8, not ported). */
static void place_props(Terrain *t, const uint8_t *p)
{
    const uint8_t *b8 = p + 0xD0, *b9 = p + 0xE0;
    int n = t->size;
    if (b8[3]) {
        uint8_t *blank = SDL_calloc(2, (size_t)(n * n));
        if (!blank)
            return;
        pass_smoothing(n, n, b8[3], blank + n * n, blank);
        SDL_free(blank);
    }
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
}

const TerrainProp *terrain_props(const Terrain *t, int *count)
{
    *count = t ? t->n_props : 0;
    return t ? t->props : NULL;
}

/* CStageGenerator's tile painter (FUN_08aa69d0), for maps whose block 0 byte 0x1F
 * is 0. Block 7 (file 0xC0): b7[0] picks the source (0 the heights, else the slope
 * map of FUN_0891eb80, which the maps checked don't use and isn't ported), b7[1..3]
 * set the bands. Over the used grid (cells + 1 points from the clip corner) the mean,
 * low and high of the source (FUN_0891ed68, mean rounded); the middle moves from the
 * mean towards the low (b7[2] < 0x80) or the high by (0x80 - b7[2]) / 0x7F of the way;
 * then layer 0 up to middle - (middle - low) x (255 - b7[1]) / 255, layer 1 up to
 * middle + (high - middle) x (255 - b7[3]) / 255, layer 2 above (FUN_08921204: the
 * first band whose top is >= the value). Every point then gets a variant
 * random % 5 (FUN_08924fec), after all the generator's other random numbers. */
static uint8_t *paint_tiles(const Terrain *t, const uint8_t *p)
{
    const uint8_t *b7 = p + 0xC0;
    int n = t->size;
    if (b7[0]) {
        SDL_Log("[terrain] map %02d: tile bands from the slope map aren't ported", t->map);
        return NULL;
    }
    const uint8_t *src = t->h;
    int w = t->cells_x + 1, hgt = t->cells_z + 1;
    if (t->off_x + w > n || t->off_z + hgt > n)
        return NULL;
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
    if (!tile)
        return NULL;
    for (int i = 0; i < n * n; i++)
        for (int k = 0; k < 3; k++)
            if (src[i] <= band[k]) {
                tile[i] = (uint8_t)(k << 4);
                break;
            }
    for (int i = 0; i < n * n; i++)
        tile[i] |= (uint8_t)(rnd() % 5);
    SDL_Log("[terrain] map %02d tiles: mean %d, low %d, high %d, bands %d / %d", t->map, mean, lo, hi, band[0],
            band[1]);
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
                        ps[0] = (int8_t)(L * 5 + var[L]);
                    } else {
                        ps[L] = (int8_t)(L * 5 + var[L]);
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

static void build_mesh(Terrain *t)
{
    int w = t->cells_x + 1;
    float dx = t->size_x / (float)t->cells_x, dz = t->size_z / (float)t->cells_z;
    float ll = sqrtf(t->light[0] * t->light[0] + t->light[1] * t->light[1] + t->light[2] * t->light[2]);
    if (ll < 1e-3f) {
        t->light[1] = 1.0f;
        ll = 1.0f;
    }
    /* In the PSP heap: the GE reads vertices through PSP addresses. */
    t->verts = heap_alloc(&g_default_heap, (uint32_t)(sizeof(TVertex) * (size_t)(w * 2 * t->cells_z)), 16, "land", 0);
    if (!t->verts)
        return;
    for (int row = 0; row < t->cells_z; row++)
        for (int i = 0; i < w; i++)
            for (int k = 0; k < 2; k++) {
                int u = t->off_x + i, v = t->off_z + row + k;
                TVertex *o = &t->verts[(row * w + i) * 2 + k];
                /* Shade from the map's light direction, as a stand-in for the GE's
                 * lighting the port doesn't do yet. */
                float nx = (cell_h(t, u - 1, v) - cell_h(t, u + 1, v)) / (2 * dx);
                float nz = (cell_h(t, u, v - 1) - cell_h(t, u, v + 1)) / (2 * dz);
                float nl = sqrtf(nx * nx + 1 + nz * nz);
                float lam = (nx * t->light[0] + t->light[1] + nz * t->light[2]) / (nl * ll);
                int c = clampi((int)(255 * (0.45f + 0.55f * SDL_max(lam, 0.0f))), 0, 255);
                o->color = 0xFF000000u | (uint32_t)c << 16 | (uint32_t)c << 8 | (uint32_t)c;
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
                const TVertex *g = &t->verts[(z * w + x + k % 2) * 2 + k / 2];
                TVertex *o = &t->cell_verts[(z * t->cells_x + x) * 4 + k];
                *o = *g;
                o->u = (float)(k % 2);
                o->v = (float)(k / 2);
            }
}

Terrain *terrain_load(int map)
{
    char path[64];
    SDL_snprintf(path, sizeof path, "land/param/map%02d_a.mpp", map);
    uint8_t p[0x140];
    if (fileio_file_size(path) < (int32_t)sizeof p || fileio_read_file(path, p, sizeof p) < (int32_t)sizeof p ||
        memcmp(p, "CHLG", 4)) {
        SDL_Log("[terrain] %s: missing or not a CHLG file", path);
        return NULL;
    }
    Terrain *t = SDL_calloc(1, sizeof *t);
    t->map = map;
    if (!generate(t, p)) {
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
    SDL_snprintf(path, sizeof path, "land/map%02d/map%02d_a00.gim", map, map);
    t->tex = picture_load(path);
    if (t->tile && t->cell_verts) {
        static const char k_layer[3] = {'a', 'b', 'c'};
        for (int L = 0; L < 3; L++)
            for (int v = 0; v < 5; v++) {
                SDL_snprintf(path, sizeof path, "land/map%02d/map%02d_%c%02d.gim", map, map, k_layer[L], v);
                t->tiles[L][v] = picture_load(path);
            }
        SDL_snprintf(path, sizeof path, "land/map%02d/map%02d_a00.gim", map, map);
    }
    SDL_Log("[terrain] map %02d: %dx%d grid (%dx%d cells), %.0fx%.0f units, height %.0f, texture %s", map, t->size,
            t->size, t->cells_x, t->cells_z, t->size_x, t->size_z, t->height, t->tex ? path : "none");
    SDL_Log("[terrain] map %02d: gravity %.1f", map, terrain_gravity(map, 117.6f));
    return t;
}

/* CBattleScene's gravity (FUN_0885ecd4 -> FUN_088619e0): the CHLG file's word +8 is a
 * CStageSetup row (0x08c39138, 16 bytes), whose first word picks one of three
 * gravities (0x08c392c8, FUN_08ab1508: kinds 0-2). */
#define STAGE_SETUP 0x00435138u /* 0x08c39138 */
#define GRAVITIES 0x004352C8u   /* 0x08c392c8 */

float terrain_gravity(int map, float fallback)
{
    char path[64];
    SDL_snprintf(path, sizeof path, "land/param/map%02d_a.mpp", map);
    uint8_t p[0x140]; /* read as terrain_load does (a short read isn't allowed) */
    if (fileio_file_size(path) < (int32_t)sizeof p || fileio_read_file(path, p, sizeof p) < (int32_t)sizeof p ||
        memcmp(p, "CHLG", 4))
        return fallback;
    int32_t row;
    memcpy(&row, p + 8, 4);
    if (row < 0 || row > 0xFF)
        return fallback;
    int kind = (int)gamedata_word(STAGE_SETUP + 16u * (uint32_t)row, 0xFFFFFFFFu);
    if (kind < 0 || kind > 2)
        return fallback;
    uint32_t w = gamedata_word(GRAVITIES + 4u * (uint32_t)kind, 0);
    float g;
    memcpy(&g, &w, sizeof g);
    return g > 0.0f ? g : fallback;
}

void terrain_free(Terrain *t)
{
    if (!t)
        return;
    if (t->tex)
        picture_release(t->tex);
    for (int L = 0; L < 3; L++)
        for (int v = 0; v < 5; v++)
            if (t->tiles[L][v])
                picture_release(t->tiles[L][v]);
    if (t->cell_verts)
        heap_free(&g_default_heap, t->cell_verts);
    SDL_free(t->tile);
    SDL_free(t->props);
    SDL_free(t->pass);
    SDL_free(t->corner_alpha);
    SDL_free(t->h);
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
    return (h00 * (1 - a) + h10 * a) * (1 - b) + (h01 * (1 - a) + h11 * a) * b;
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
            const Picture *pic = t->tiles[tile / 5][tile % 5];
            if (!pic)
                pic = t->tiles[tile / 5][0] ? t->tiles[tile / 5][0] : t->tex;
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
