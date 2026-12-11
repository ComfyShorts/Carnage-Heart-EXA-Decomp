/* See paint_patterns.h. A port feature: none of this is the game's. */
#include "paint_patterns.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "gmo.h"
#include "oke_parts.h"
#include "picture.h"

bool paint_patterns_enabled;

#define T_BODY_ORDER 0x003E4A80u /* the body list's order (0x08be8a80, FUN_088d95f8) */
#define HW_PLACES 0x254

/* ---- the card ---- */

int paint_extra_of_word(uint32_t word)
{
    int v = (int)((word & PAINT_EXTRA_MASK) >> PAINT_EXTRA_SHIFT);
    return v - 1;
}

uint32_t paint_extra_in_word(uint32_t word, int source_body)
{
    word &= ~PAINT_EXTRA_MASK;
    if (source_body >= 0 && source_body < 0xFF)
        word |= (uint32_t)(source_body + 1) << PAINT_EXTRA_SHIFT;
    return word;
}

static bool usable_source(int body, int source)
{
    return source >= 0 && source != body && source < OKE_BODIES && okemodel_paint_count(source) >= PAINT_OWN;
}

int paint_source_words(int body, uint32_t place_word)
{
    if (!paint_patterns_enabled)
        return -1;
    int s = paint_extra_of_word(place_word);
    return usable_source(body, s) ? s : -1;
}

int paint_source(const OkeDataBase *card)
{
    if (!card)
        return -1;
    return paint_source_words(hw_get(card, HW_BODY), (uint32_t)hw_get(card, HW_PLACES));
}

int paint_pattern_list(int body, int *list)
{
    int n = 0;
    for (int i = 0; i < PAINT_OWN; i++)
        list[n++] = -1;
    if (!paint_patterns_enabled)
        return n;
    for (int i = 0; i < OKE_BODIES && n < PAINT_PATTERNS_MAX; i++) {
        int b = (int)gamedata_word(T_BODY_ORDER + 4u * (uint32_t)i, (uint32_t)i);
        bool dup = false;
        for (int k = PAINT_OWN; k < n; k++)
            dup |= list[k] == b;
        if (!dup && usable_source(body, b))
            list[n++] = b;
    }
    return n;
}

int paint_pattern_index(const OkeDataBase *card)
{
    if (!card)
        return 0;
    int body = hw_get(card, HW_BODY), src = paint_source(card);
    if (src >= 0) {
        int list[PAINT_PATTERNS_MAX], n = paint_pattern_list(body, list);
        for (int i = PAINT_OWN; i < n; i++)
            if (list[i] == src)
                return i;
    }
    int own = hw_get(card, HW_PAINT);
    return own >= 0 && own < PAINT_OWN ? own : 0;
}

void paint_pattern_set(OkeDataBase *card, int index)
{
    if (!card)
        return;
    int list[PAINT_PATTERNS_MAX], n = paint_pattern_list(hw_get(card, HW_BODY), list);
    uint32_t w = (uint32_t)hw_get(card, HW_PLACES);
    if (index >= PAINT_OWN && index < n) {
        hw_set(card, HW_PLACES, (int32_t)paint_extra_in_word(w, list[index]));
        return;
    }
    if (index >= 0 && index < PAINT_OWN)
        hw_set(card, HW_PAINT, index);
    if (w & PAINT_EXTRA_MASK)
        hw_set(card, HW_PLACES, (int32_t)paint_extra_in_word(w, -1));
}

/* ---- a paint file's painted textures, copied ---- */

typedef struct PaintTex {
    bool used; /* painted (has main / accent entries), not the emblem */
    int w, h, np;
    uint8_t *idx;      /* w x h palette indices */
    uint32_t *d, *s, *k; /* np each: as drawn, source, mask */
} PaintTex;

struct PaintSet {
    int n;
    PaintTex *t;
};

void paint_set_free(PaintSet *s)
{
    if (!s)
        return;
    for (int i = 0; i < s->n; i++) {
        SDL_free(s->t[i].idx);
        SDL_free(s->t[i].d);
    }
    SDL_free(s->t);
    SDL_free(s);
}

static PaintSet *paint_set_copy(const PaintSet *a)
{
    PaintSet *s = SDL_calloc(1, sizeof *s);
    s->n = a->n;
    s->t = SDL_calloc((size_t)SDL_max(a->n, 1), sizeof *s->t);
    for (int i = 0; i < a->n; i++) {
        const PaintTex *x = &a->t[i];
        PaintTex *y = &s->t[i];
        *y = *x;
        if (!x->used)
            continue;
        y->idx = SDL_malloc((size_t)x->w * (size_t)x->h);
        memcpy(y->idx, x->idx, (size_t)x->w * (size_t)x->h);
        y->d = SDL_malloc((size_t)x->np * 12);
        y->s = y->d + x->np, y->k = y->s + x->np;
        memcpy(y->d, x->d, (size_t)x->np * 12);
    }
    return s;
}

static bool is_emblem(Gmo *g, int i)
{
    int e = gmo_find_picture(g, "EMBLEM01");
    return e >= 0 && e == i;
}

static PaintSet *paint_set_from(OkeModel *m)
{
    Gmo *g = okemodel_paint_gmo(m);
    PaintSet *s = SDL_calloc(1, sizeof *s);
    s->n = okemodel_paint_texture_count(m);
    s->t = SDL_calloc((size_t)SDL_max(s->n, 1), sizeof *s->t);
    for (int i = 0; i < s->n; i++) {
        PaintTex *t = &s->t[i];
        Picture *p = gmo_picture(g, i);
        uint32_t *d, *sp, *k;
        int np = okemodel_paint_palette(m, i, &d, &sp, &k);
        if (!p || np <= 0 || !okemodel_paint_texture_painted(m, i) || is_emblem(g, i) ||
            picture_texel_index(p, 0, 0) < 0)
            continue;
        t->used = true;
        t->w = picture_width(p), t->h = picture_height(p), t->np = np;
        t->idx = SDL_malloc((size_t)t->w * (size_t)t->h);
        for (int y = 0; y < t->h; y++)
            for (int x = 0; x < t->w; x++)
                t->idx[y * t->w + x] = (uint8_t)picture_texel_index(p, x, y);
        t->d = SDL_malloc((size_t)np * 12);
        t->s = t->d + np, t->k = t->s + np;
        memcpy(t->d, d, (size_t)np * 4);
        memcpy(t->s, sp, (size_t)np * 4);
        memcpy(t->k, k, (size_t)np * 4);
    }
    return s;
}

/* Into the model's own pictures and palettes (only where the sizes agree). */
static void paint_set_apply(OkeModel *m, const PaintSet *s)
{
    Gmo *g = okemodel_paint_gmo(m);
    int n = SDL_min(s->n, okemodel_paint_texture_count(m));
    for (int i = 0; i < n; i++) {
        const PaintTex *t = &s->t[i];
        Picture *p = gmo_picture(g, i);
        uint32_t *d, *sp, *k;
        if (!t->used || !p || picture_width(p) != t->w || picture_height(p) != t->h ||
            okemodel_paint_palette(m, i, &d, &sp, &k) != t->np)
            continue;
        for (int y = 0; y < t->h; y++)
            for (int x = 0; x < t->w; x++)
                picture_set_texel_index(p, x, y, t->idx[y * t->w + x]);
        memcpy(d, t->d, (size_t)t->np * 4);
        memcpy(sp, t->s, (size_t)t->np * 4);
        memcpy(k, t->k, (size_t)t->np * 4);
    }
    okemodel_repaint(m);
}

/* ---- the bake ---- */

typedef struct Tri {
    int pic;
    float p[3][3], uv[3][2];
} Tri;

typedef struct Tris {
    Tri *t;
    int n, cap;
    float lo[3], hi[3];
} Tris;

static void on_tri(void *user, int pic, const float pos[3][3], const float uv[3][2])
{
    Tris *c = user;
    if (c->n == c->cap) {
        c->cap = c->cap ? c->cap * 2 : 1024;
        c->t = SDL_realloc(c->t, (size_t)c->cap * sizeof *c->t);
    }
    Tri *t = &c->t[c->n++];
    t->pic = pic;
    memcpy(t->p, pos, sizeof t->p);
    memcpy(t->uv, uv, sizeof t->uv);
}

static void capture(OkeModel *m, Tris *c)
{
    okemodel_capture(m, on_tri, c);
    for (int i = 0; i < 3; i++)
        c->lo[i] = 1e30f, c->hi[i] = -1e30f;
    for (int k = 0; k < c->n; k++)
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 3; i++) {
                c->lo[i] = SDL_min(c->lo[i], c->t[k].p[j][i]);
                c->hi[i] = SDL_max(c->hi[i], c->t[k].p[j][i]);
            }
}

/* Squeezed into the unit box, axis by axis, so the two bodies line up. */
static void to_unit(float p[3], const Tris *c)
{
    for (int i = 0; i < 3; i++)
        p[i] = c->hi[i] > c->lo[i] ? (p[i] - c->lo[i]) / (c->hi[i] - c->lo[i]) : 0.5f;
}

static void tri_normal(const float p[3][3], float n[3])
{
    float a[3], b[3];
    for (int i = 0; i < 3; i++)
        a[i] = p[1][i] - p[0][i], b[i] = p[2][i] - p[0][i];
    n[0] = a[1] * b[2] - a[2] * b[1];
    n[1] = a[2] * b[0] - a[0] * b[2];
    n[2] = a[0] * b[1] - a[1] * b[0];
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l > 0)
        n[0] /= l, n[1] /= l, n[2] /= l;
}

/* fn for each texel centre of a w x h picture inside the triangle's UVs (wrapped),
 * with its barycentric weights; the centroid's texel when no centre is inside. */
typedef void (*TexelFn)(void *user, const Tri *t, int x, int y, const float bc[3]);

static void raster_uv(const Tri *t, int w, int h, TexelFn fn, void *user)
{
    float u[3], v[3];
    for (int j = 0; j < 3; j++)
        u[j] = t->uv[j][0] * (float)w, v[j] = t->uv[j][1] * (float)h;
    float den = (v[1] - v[2]) * (u[0] - u[2]) + (u[2] - u[1]) * (v[0] - v[2]);
    bool any = false;
    if (fabsf(den) > 1e-9f) {
        int x0 = (int)floorf(SDL_min(u[0], SDL_min(u[1], u[2])));
        int x1 = (int)ceilf(SDL_max(u[0], SDL_max(u[1], u[2])));
        int y0 = (int)floorf(SDL_min(v[0], SDL_min(v[1], v[2])));
        int y1 = (int)ceilf(SDL_max(v[0], SDL_max(v[1], v[2])));
        if (x1 - x0 > 4 * w || y1 - y0 > 4 * h) /* nonsense UVs */
            return;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                float px = (float)x + 0.5f, py = (float)y + 0.5f, bc[3];
                bc[0] = ((v[1] - v[2]) * (px - u[2]) + (u[2] - u[1]) * (py - v[2])) / den;
                bc[1] = ((v[2] - v[0]) * (px - u[2]) + (u[0] - u[2]) * (py - v[2])) / den;
                bc[2] = 1.0f - bc[0] - bc[1];
                if (bc[0] < -1e-4f || bc[1] < -1e-4f || bc[2] < -1e-4f)
                    continue;
                fn(user, t, ((x % w) + w) % w, ((y % h) + h) % h, bc);
                any = true;
            }
    }
    if (!any) {
        float bc[3] = {1.0f / 3, 1.0f / 3, 1.0f / 3};
        int cu = (int)floorf((u[0] + u[1] + u[2]) / 3), cv = (int)floorf((v[0] + v[1] + v[2]) / 3);
        fn(user, t, ((cu % w) + w) % w, ((cv % h) + h) % h, bc);
    }
}

static int role(uint32_t k)
{
    k &= 0xFFFFFF;
    return k == 0xFF ? 1 : k == 0xFF0000 ? 2 : 0;
}

typedef struct Pt {
    float p[3], n[3];
    uint32_t d, s, k;
} Pt;

typedef struct Points {
    Pt *pt;
    int n, cap;
    int *kd, n_kd;
    const Tris *tris;
    const PaintSet *set;
} Points;

static void src_texel(void *user, const Tri *t, int x, int y, const float bc[3])
{
    Points *s = user;
    const PaintTex *tx = &s->set->t[t->pic];
    int e = tx->idx[y * tx->w + x];
    if (e >= tx->np || !role(tx->k[e]))
        return; /* only the painted texels carry the pattern */
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 65536;
        s->pt = SDL_realloc(s->pt, (size_t)s->cap * sizeof *s->pt);
    }
    Pt *p = &s->pt[s->n++];
    for (int i = 0; i < 3; i++)
        p->p[i] = bc[0] * t->p[0][i] + bc[1] * t->p[1][i] + bc[2] * t->p[2][i];
    to_unit(p->p, s->tris);
    tri_normal(t->p, p->n);
    p->d = tx->d[e], p->s = tx->s[e], p->k = tx->k[e];
}

/* A k-d tree (median splits on x, y, z in turn) over the kept points. */
typedef struct KdSort {
    const Pt *pt;
    int axis;
} KdSort;

static KdSort g_kd; /* only the bake thread sorts */

static int kd_cmp(const void *a, const void *b)
{
    float x = g_kd.pt[*(const int *)a].p[g_kd.axis], y = g_kd.pt[*(const int *)b].p[g_kd.axis];
    return x < y ? -1 : x > y;
}

static void kd_build(const Pt *pt, int *idx, int n, int depth)
{
    if (n <= 1)
        return;
    g_kd.pt = pt;
    g_kd.axis = depth % 3;
    qsort(idx, (size_t)n, sizeof *idx, kd_cmp);
    int m = n / 2;
    kd_build(pt, idx, m, depth + 1);
    kd_build(pt, idx + m + 1, n - m - 1, depth + 1);
}

/* The nearest by distance plus a small cost for facing the other way (so a thin
 * plate's back doesn't take the front's colours); pruned by plain distance, which
 * the cost only adds to. */
static void kd_near(const Pt *pt, const int *idx, int n, int depth, const float p[3], const float nr[3],
                    const Pt **best, float *bd)
{
    if (n <= 0)
        return;
    int m = n / 2, ax = depth % 3;
    const Pt *q = &pt[idx[m]];
    float dx = q->p[0] - p[0], dy = q->p[1] - p[1], dz = q->p[2] - p[2];
    float cost = sqrtf(dx * dx + dy * dy + dz * dz) +
                 0.04f * (1.0f - (q->n[0] * nr[0] + q->n[1] * nr[1] + q->n[2] * nr[2]));
    if (cost < *bd)
        *bd = cost, *best = q;
    float diff = p[ax] - q->p[ax];
    const int *lo = idx, *hi = idx + m + 1;
    int nlo = m, nhi = n - m - 1;
    if (diff < 0) { /* the near side first, the far one only if it can still win */
        kd_near(pt, lo, nlo, depth + 1, p, nr, best, bd);
        if (-diff < *bd)
            kd_near(pt, hi, nhi, depth + 1, p, nr, best, bd);
    } else {
        kd_near(pt, hi, nhi, depth + 1, p, nr, best, bd);
        if (diff < *bd)
            kd_near(pt, lo, nlo, depth + 1, p, nr, best, bd);
    }
}

/* Thins the points to one per small cube (1/128 of the box, front and back apart),
 * so a part with a big texture in a small space doesn't crowd the search. */
static void thin_points(Points *s)
{
    s->kd = SDL_malloc(sizeof(int) * (size_t)SDL_max(s->n, 1));
    int cap = 1 << 20;
    uint32_t *seen = SDL_calloc((size_t)cap, sizeof *seen);
    for (int i = 0; i < s->n; i++) {
        uint32_t key = 0;
        for (int a = 0; a < 3; a++) {
            int v = (int)(s->pt[i].p[a] * 128.0f);
            key = key * 131u + (uint32_t)(v < 0 ? 0 : v > 128 ? 128 : v);
        }
        key = key * 4u + (s->pt[i].n[0] > 0) + 2u * (s->pt[i].n[2] > 0);
        uint32_t h = (key * 2654435761u) & (uint32_t)(cap - 1);
        bool dup = false;
        while (seen[h]) {
            if (seen[h] == key + 1) {
                dup = true;
                break;
            }
            h = (h + 1) & (uint32_t)(cap - 1);
        }
        if (dup)
            continue;
        seen[h] = key + 1;
        s->kd[s->n_kd++] = i;
    }
    SDL_free(seen);
}

/* Per texel of each wearer texture: the colours it takes (k == 0xFFFFFFFF keeps
 * its own). */
typedef struct Took {
    uint32_t *d, *s, *k;
} Took;

typedef struct Wearer {
    const Points *src;
    const Tris *tris;
    const PaintSet *set;
    Took *took;
} Wearer;

static void dst_texel(void *user, const Tri *t, int x, int y, const float bc[3])
{
    Wearer *w = user;
    const PaintTex *tx = &w->set->t[t->pic];
    int e = tx->idx[y * tx->w + x];
    if (e >= tx->np || !role(tx->k[e]))
        return; /* metal, lights, eyes: the wearer's own */
    float p[3], n[3];
    for (int i = 0; i < 3; i++)
        p[i] = bc[0] * t->p[0][i] + bc[1] * t->p[1][i] + bc[2] * t->p[2][i];
    to_unit(p, w->tris);
    tri_normal(t->p, n);
    const Pt *best = NULL;
    float bd = 1e30f;
    kd_near(w->src->pt, w->src->kd, w->src->n_kd, 0, p, n, &best, &bd);
    if (!best)
        return;
    Took *o = &w->took[t->pic];
    size_t at = (size_t)y * (size_t)tx->w + (size_t)x;
    o->d[at] = best->d, o->s[at] = best->s, o->k[at] = best->k;
}

static float col_dist(uint32_t a, uint32_t b)
{
    float s = 0;
    for (int i = 0; i < 24; i += 8) {
        float d = (float)((a >> i) & 0xFF) - (float)((b >> i) & 0xFF);
        s += d * d;
    }
    return s;
}

/* The texture's texels as (drawn, source, mask) colours, merged into its palette
 * size: the rarest goes into its nearest (same mask first) until they fit. The
 * wearer's own unpainted colours (metal, lights) are merged last, so they stay. */
static void build_palette(PaintTex *t, const Took *o)
{
    int total = t->w * t->h;
    int cap = 256, nu = 0;
    uint32_t(*u)[3] = SDL_malloc((size_t)cap * sizeof *u);
    int *cnt = SDL_malloc((size_t)cap * sizeof *cnt);
    bool *keep = SDL_malloc((size_t)cap * sizeof *keep);
    int *of = SDL_malloc((size_t)total * sizeof *of);
    int last = -1;
    for (int i = 0; i < total; i++) {
        uint32_t c[3];
        bool own = o->k[i] == 0xFFFFFFFFu;
        if (!own) {
            c[0] = o->d[i], c[1] = o->s[i], c[2] = o->k[i];
        } else {
            int e = t->idx[i] < t->np ? t->idx[i] : 0;
            c[0] = t->d[e], c[1] = t->s[e], c[2] = t->k[e];
        }
        int j = -1;
        if (last >= 0 && u[last][0] == c[0] && u[last][1] == c[1] && u[last][2] == c[2])
            j = last;
        for (int q = 0; j < 0 && q < nu; q++)
            if (u[q][0] == c[0] && u[q][1] == c[1] && u[q][2] == c[2])
                j = q;
        if (j < 0) {
            if (nu == cap) {
                cap *= 2;
                u = SDL_realloc(u, (size_t)cap * sizeof *u);
                cnt = SDL_realloc(cnt, (size_t)cap * sizeof *cnt);
                keep = SDL_realloc(keep, (size_t)cap * sizeof *keep);
            }
            memcpy(u[nu], c, sizeof c);
            cnt[nu] = 0;
            keep[nu] = false;
            j = nu++;
        }
        cnt[j]++;
        keep[j] |= own && !role(c[2]);
        of[i] = last = j;
    }
    int *to = SDL_malloc((size_t)nu * sizeof *to), alive = nu;
    for (int j = 0; j < nu; j++)
        to[j] = j;
    while (alive > t->np) {
        int r = -1;
        for (int pass = 0; pass < 2 && r < 0; pass++)
            for (int j = 0; j < nu; j++)
                if (to[j] == j && (pass || !keep[j]) && (r < 0 || cnt[j] < cnt[r]))
                    r = j;
        int best = -1;
        float bd = 1e30f;
        for (int j = 0; j < nu; j++) {
            if (j == r || to[j] != j)
                continue;
            float dd = col_dist(u[j][1], u[r][1]) + (role(u[j][2]) != role(u[r][2]) ? 1e6f : 0.0f);
            if (dd < bd)
                bd = dd, best = j;
        }
        to[r] = best;
        cnt[best] += cnt[r];
        alive--;
    }
    int *slot = SDL_malloc((size_t)nu * sizeof *slot), ns = 0;
    for (int j = 0; j < nu; j++) {
        slot[j] = -1;
        if (to[j] == j) {
            slot[j] = ns;
            t->d[ns] = u[j][0], t->s[ns] = u[j][1], t->k[ns] = u[j][2];
            ns++;
        }
    }
    for (int e = ns; e < t->np; e++)
        t->d[e] = t->d[0], t->s[e] = t->s[0], t->k[e] = 0;
    for (int i = 0; i < total; i++) {
        int j = of[i];
        while (to[j] != j)
            j = to[j];
        t->idx[i] = (uint8_t)slot[j];
    }
    SDL_free(slot);
    SDL_free(to);
    SDL_free(of);
    SDL_free(cnt);
    SDL_free(keep);
    SDL_free(u);
}

/* One bake: everything copied in, the result out; runs on its own thread. */
typedef struct Job {
    int body, paint, source; /* the key: wearer body + its paint file, source body */
    Tris src_tris, dst_tris;
    PaintSet *src, *dst; /* dst becomes the result */
    SDL_Thread *thread;
    SDL_AtomicInt done;
    Uint64 ms;
} Job;

static int bake(void *arg)
{
    Job *j = arg;
    Uint64 t0 = SDL_GetTicks();
    Points s = {0};
    s.tris = &j->src_tris;
    s.set = j->src;
    for (int i = 0; i < j->src_tris.n; i++) {
        const Tri *t = &j->src_tris.t[i];
        if (t->pic >= 0 && t->pic < j->src->n && j->src->t[t->pic].used)
            raster_uv(t, j->src->t[t->pic].w, j->src->t[t->pic].h, src_texel, &s);
    }
    thin_points(&s);
    kd_build(s.pt, s.kd, s.n_kd, 0);
    PaintSet *d = j->dst;
    Took *took = SDL_calloc((size_t)SDL_max(d->n, 1), sizeof *took);
    for (int i = 0; i < d->n; i++)
        if (d->t[i].used) {
            size_t n = (size_t)d->t[i].w * (size_t)d->t[i].h;
            took[i].d = SDL_malloc(n * 12);
            took[i].s = took[i].d + n, took[i].k = took[i].s + n;
            memset(took[i].k, 0xFF, n * 4);
        }
    Wearer w = {&s, &j->dst_tris, d, took};
    if (s.n_kd > 0)
        for (int i = 0; i < j->dst_tris.n; i++) {
            const Tri *t = &j->dst_tris.t[i];
            if (t->pic >= 0 && t->pic < d->n && d->t[t->pic].used)
                raster_uv(t, d->t[t->pic].w, d->t[t->pic].h, dst_texel, &w);
        }
    for (int i = 0; i < d->n; i++)
        if (d->t[i].used) {
            build_palette(&d->t[i], &took[i]);
            SDL_free(took[i].d);
        }
    SDL_free(took);
    SDL_free(s.pt);
    SDL_free(s.kd);
    j->ms = SDL_GetTicks() - t0;
    SDL_SetAtomicInt(&j->done, 1);
    return 0;
}

/* ---- the results kept, and the one bake running ---- */

#define CACHE_MAX 64

typedef struct Cached {
    int body, paint, source;
    PaintSet *set;
} Cached;

static Cached g_cache[CACHE_MAX];
static int g_cached, g_cache_next;
static Job *g_job;

static PaintSet *cache_find(int body, int paint, int source)
{
    for (int i = 0; i < g_cached; i++)
        if (g_cache[i].body == body && g_cache[i].paint == paint && g_cache[i].source == source)
            return g_cache[i].set;
    return NULL;
}

static void cache_put(int body, int paint, int source, PaintSet *set)
{
    Cached *c;
    if (g_cached < CACHE_MAX) {
        c = &g_cache[g_cached++];
    } else { /* full: the oldest goes */
        c = &g_cache[g_cache_next];
        g_cache_next = (g_cache_next + 1) % CACHE_MAX;
        paint_set_free(c->set);
    }
    *c = (Cached){body, paint, source, set};
}

static void job_finish(void)
{
    if (!g_job)
        return;
    SDL_WaitThread(g_job->thread, NULL);
    SDL_Log("[paint] body %d (paint %d) wears body %d's pattern 4: baked in %u ms", g_job->body, g_job->paint + 1,
            g_job->source, (unsigned)g_job->ms);
    cache_put(g_job->body, g_job->paint, g_job->source, g_job->dst);
    paint_set_free(g_job->src);
    SDL_free(g_job->src_tris.t);
    SDL_free(g_job->dst_tris.t);
    SDL_free(g_job);
    g_job = NULL;
}

static void job_poll(void)
{
    if (g_job && SDL_GetAtomicInt(&g_job->done))
        job_finish();
}

/* Starts (or, wait, runs) a bake for this model wearing source. */
static void job_start(OkeModel *m, int source, bool wait)
{
    OkeModel *src = okemodel_load(source, PAINT_OWN - 1);
    if (!src)
        return;
    Job *j = SDL_calloc(1, sizeof *j);
    j->body = okemodel_body(m), j->paint = okemodel_paint_no(m), j->source = source;
    capture(src, &j->src_tris);
    capture(m, &j->dst_tris);
    j->src = paint_set_from(src);
    PaintSet **own = okemodel_own_paint(m);
    j->dst = paint_set_copy(*own);
    okemodel_free(src);
    g_job = j;
    if (wait) {
        bake(j);
        j->thread = NULL;
        job_finish();
        return;
    }
    j->thread = SDL_CreateThread(bake, "paint bake", j);
    if (!j->thread) /* no thread: now */
        bake(j);
}

bool paint_wear(OkeModel *m, int source, bool wait)
{
    if (!m)
        return false;
    job_poll();
    int *worn = okemodel_worn(m);
    if (*worn == source)
        return true;
    PaintSet **own = okemodel_own_paint(m);
    if (source < 0) { /* back to its own */
        if (*own)
            paint_set_apply(m, *own);
        *worn = -1;
        return true;
    }
    if (!*own)
        *own = paint_set_from(m);
    int body = okemodel_body(m), paint = okemodel_paint_no(m);
    PaintSet *done = cache_find(body, paint, source);
    if (!done) {
        bool mine = g_job && g_job->body == body && g_job->paint == paint && g_job->source == source;
        if (g_job && !mine) { /* one bake at a time; a later frame asks again */
            if (!wait)
                return false;
            job_finish();
        }
        if (!g_job)
            job_start(m, source, wait);
        else if (wait)
            job_finish();
        done = cache_find(body, paint, source);
    }
    if (!done)
        return false;
    paint_set_apply(m, done);
    *worn = source;
    return true;
}

void paint_patterns_reset(void)
{
    if (g_job)
        job_finish();
    for (int i = 0; i < g_cached; i++)
        paint_set_free(g_cache[i].set);
    g_cached = g_cache_next = 0;
}
