/* See pgchip_deform.h. Hand-written from the game's CPgChipDeform* classes; the
 * function each piece follows is named beside it. */
#include "pgchip_deform.h"

#include <string.h>

#define NONE 0x7FFF

/* The table of directions tried after a move in direction d, nearest first
 * (DAT_08c1d260): d, d - 1, d + 1, d - 2, d + 2, d - 3, d + 3, d + 4. */
static int near_dir(int d, int i)
{
    static const int k_off[8] = {0, -1, 1, -2, 2, -3, 3, 4};
    return (d + k_off[i] + 8) & 7;
}

/* ---- the element set's cells (CPgChipDeformElementSet) ---- */

static int wh(const PgDeform *d)
{
    return d->w * d->h;
}

/* FUN_08a01c40: the elements: the area, the ring round it and one spare. */
static int total(const PgDeform *d)
{
    return wh(d) + 2 * d->w + 2 * d->h + 5;
}

static PgDeformElem *elem(PgDeform *d, int i)
{
    return i >= 0 && i < total(d) ? &d->e[i] : NULL;
}

/* FUN_08a01230: a chip, Return included. */
static bool is_chip(const PgDeformElem *e)
{
    return e && e->type > 0 && e->type < PGCHIP_TYPE_END;
}

/* FUN_08a017d8 / FUN_08a019c0: a cell of the area / of the ring. */
static bool inside(const PgDeform *d, int i)
{
    return i >= 0 && i < wh(d);
}

static bool ring(const PgDeform *d, int i)
{
    return i >= wh(d) && i < wh(d) + 2 * d->w + 2 * d->h + 4;
}

/* FUN_08a01cf4: the area or its ring. */
static bool in_bounds(const PgDeform *d, int x, int y)
{
    return x >= -1 && y >= -1 && x <= d->w && y <= d->h;
}

/* FUN_08a01828: a ring cell. */
static bool ring_xy(const PgDeform *d, int x, int y)
{
    if (x == -1 || x == d->w)
        return y >= -1 && y <= d->h;
    if (y == -1 || y == d->h)
        return x >= -1 && x <= d->w;
    return false;
}

/* FUN_08a01dfc: a cell's index; the ring follows the area: the top row, the right
 * column, the bottom row, the left column, then the corners from the top left. */
static int index_of(const PgDeform *d, int x, int y)
{
    int w = d->w, h = d->h, n = wh(d);
    if (x >= 0 && x < w && y >= 0 && y < h)
        return y * w + x;
    if (x < 0)
        return y < 0 ? n + 2 * (w + h) : y < h ? n + 2 * w + h + y : n + 2 * (w + h) + 3;
    if (x < w)
        return y < 0 ? n + x : n + w + h + x; /* (y inside can't happen here) */
    return y < 0 ? n + 2 * (w + h) + 1 : y < h ? n + w + y : n + 2 * (w + h) + 2;
}

/* FUN_08a02118 / FUN_08a0234c: a cell's column and row (NONE for none). */
static int pos_x(const PgDeform *d, int i)
{
    int w = d->w, h = d->h;
    if (i < 0)
        return NONE;
    if (i < wh(d))
        return i % w;
    int r = i - wh(d);
    if (r < w)
        return r;
    if (r - w < h)
        return w;
    r -= w + h;
    if (r < w)
        return r;
    if (r - w < h)
        return -1;
    switch (r - w - h) {
    case 0: return -1;
    case 1: return w;
    case 2: return w;
    case 3: return -1;
    default: return NONE;
    }
}

static int pos_y(const PgDeform *d, int i)
{
    int w = d->w, h = d->h;
    if (i < 0)
        return NONE;
    if (i < wh(d))
        return i / w;
    int r = i - wh(d);
    if (r < w)
        return -1;
    r -= w;
    if (r < h)
        return r;
    r -= h;
    if (r < w)
        return h;
    r -= w;
    if (r < h)
        return r;
    switch (r - h) {
    case 0: return -1;
    case 1: return -1;
    case 2: return h;
    case 3: return h;
    default: return NONE;
    }
}

/* FUN_089f81a8: how far apart (the larger of the two steps). */
static int cheb(const PgDeform *d, int a, int b)
{
    int dx = pos_x(d, a) - pos_x(d, b), dy = pos_y(d, a) - pos_y(d, b);
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    return dx > dy ? dx : dy;
}

/* FUN_089f811c: the direction from a to b (by the signs), -1 for the same cell. */
static int dir_xy(int ax, int ay, int bx, int by)
{
    int sx = ax < bx ? 1 : bx < ax ? -1 : 0, sy = ay < by ? 1 : by < ay ? -1 : 0;
    for (int k = 0; k < PGCHIP_DIRS; k++)
        if (pgchip_dir_step[k][0] == sx && pgchip_dir_step[k][1] == sy)
            return k;
    return -1;
}

static int dir_between(const PgDeform *d, int a, int b)
{
    return dir_xy(pos_x(d, a), pos_y(d, a), pos_x(d, b), pos_y(d, b));
}

static void elem_reset(PgDeformElem *e)
{
    e->type = 0;
    e->exit[0] = e->exit[1] = -1;
    for (int i = 0; i < 8; i++)
        e->in[i] = -1;
    e->dist = NONE;
}

/* FUN_08a0110c: one more cell pointing in (8 at most). */
static void add_in(PgDeformElem *e, int from)
{
    for (int i = 0; i < 8; i++)
        if (e->in[i] == -1) {
            e->in[i] = (int16_t)from;
            return;
        }
}

/* FUN_08a0116c: the mark only goes down. */
static void mark(PgDeformElem *e, int v)
{
    if (v < e->dist)
        e->dist = (int16_t)v;
}

/* FUN_08a028b4: the elements from the area's chips. An exit pointing off the area
 * makes that ring cell a Return. */
static void build(PgDeform *d, const PgChipArea *a)
{
    for (int i = 0; i < PGCHIP_DEFORM_ELEMS; i++)
        elem_reset(&d->e[i]);
    for (int y = 0; y < d->h; y++)
        for (int x = 0; x < d->w; x++) {
            int idx = index_of(d, x, y);
            const PgChipCommand *c = pgchip_at(a, x, y);
            if (!c || !pgchip_valid_type(pgchip_type(c)))
                continue;
            PgDeformElem *el = &d->e[idx];
            if (pgchip_type(c) == PGCHIP_RETURN) {
                el->type = PGCHIP_RETURN;
                el->exit[0] = el->exit[1] = -1;
                continue;
            }
            int t[2] = {-1, -1}, dir[2] = {pgchip_exit_dir(c), pgchip_branch_dir(c)};
            for (int k = 0; k < 2; k++) {
                if (dir[k] < 0)
                    continue;
                int nx = x + pgchip_dir_step[dir[k]][0], ny = y + pgchip_dir_step[dir[k]][1];
                if (!in_bounds(d, nx, ny))
                    continue;
                t[k] = index_of(d, nx, ny);
                if (ring_xy(d, nx, ny)) {
                    d->e[t[k]].type = PGCHIP_RETURN;
                    d->e[t[k]].exit[0] = d->e[t[k]].exit[1] = -1;
                }
                add_in(&d->e[t[k]], idx);
            }
            el->type = (int8_t)pgchip_type(c);
            el->exit[0] = (int16_t)t[0];
            el->exit[1] = (int16_t)t[1];
        }
}

/* ---- one direction's deform (CPgChipDeformElement) ---- */

/* FUN_08a00178: the cell's entry in layer 0 or 1; layer -1 picks the layer holding a
 * chip (layer 0 if neither does). Off the map: a scratch entry reading -1. */
static int16_t *slot(PgDeformSet *s, PgDeform *d, int i, int layer)
{
    if (i < 0 || i > 0x120) {
        s->dummy = -1;
        return &s->dummy;
    }
    if (layer == 0 || layer == 1)
        return &s->map[layer][i];
    if (is_chip(elem(d, s->map[0][i])))
        return &s->map[0][i];
    if (is_chip(elem(d, s->map[1][i])))
        return &s->map[1][i];
    return &s->map[0][i];
}

/* FUN_08a002d4: swap two cells' entries (one off the map: the other is cleared). */
static void swap(PgDeformSet *s, PgDeform *d, int a, int b, int la, int lb)
{
    bool ain = a >= 0 && a <= 0x120, bin = b >= 0 && b <= 0x120;
    if (!ain) {
        if (bin)
            *slot(s, d, b, lb) = -1;
    } else if (!bin) {
        *slot(s, d, a, la) = -1;
    } else {
        int16_t *p = slot(s, d, a, la), *q = slot(s, d, b, lb), t = *p;
        *p = *q;
        *q = t;
    }
}

/* FUN_08a00408: where element `id` is now, looking `r` cells round (x, y). */
static int find_xy(PgDeformSet *s, PgDeform *d, int id, int x, int y, int r)
{
    int x0 = x - r, x1 = x + r + 1, y0 = y - r, y1 = y + r + 1;
    if (x0 < -1) x0 = -1;
    if (x1 > d->w + 1) x1 = d->w + 1;
    if (y0 < -1) y0 = -1;
    if (y1 > d->h + 1) y1 = d->h + 1;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
            int i = index_of(d, xx, yy);
            if (*slot(s, d, i, 0) == id || *slot(s, d, i, 1) == id)
                return i;
        }
    return -1;
}

/* FUN_08a00380 */
static int find(PgDeformSet *s, PgDeform *d, int id, int around, int r)
{
    return find_xy(s, d, id, pos_x(d, around), pos_y(d, around), r);
}

/* A chip that isn't a Return can't go into the ring (the pattern repeated in
 * FUN_089fe8e0, FUN_089feeac and FUN_089ff964). */
static bool may_enter(const PgDeform *d, const PgDeformElem *e, int to)
{
    return !ring(d, to) || !(e->type >= 1 && e->type < PGCHIP_TYPE_END && e->type != PGCHIP_RETURN);
}

/* The chip at the start cell keeps to the top row (FUN_089fe8e0, FUN_089feeac,
 * FUN_089ffbac): `orig` is where it was, (tx, ty) where it would go. */
static bool keeps_start(const PgDeform *d, int orig, int tx, int ty)
{
    if (pos_y(d, orig) != 0 || pos_x(d, orig) != d->start)
        return true;
    return ty == 0 && tx >= 0 && tx < d->w;
}

static bool enqueue(PgDeform *d, PgDeformNode n)
{
    if (d->qcount >= PGCHIP_DEFORM_QUEUE)
        return false;
    d->queue[(d->qhead + d->qcount) % PGCHIP_DEFORM_QUEUE] = n;
    d->qcount++;
    return true;
}

/* FUN_089feab0: element `orig` (e) moved from cell `old` to `now`: queue its
 * neighbours (the cells it points into and those pointing into it), nearest to the
 * move's direction first. */
static bool queue_neighbours(PgDeformSet *s, PgDeform *d, int orig, int old, int now, const PgDeformElem *e)
{
    int movedir = dir_between(d, old, now);
    PgDeformNode slots[8];
    for (int k = 0; k < 8; k++)
        slots[k] = (PgDeformNode){-1, -1, -1, -1, NONE};
    for (int k = 0; k < 2; k++) {
        int t = e->exit[k];
        if (t == -1)
            continue;
        int p = find(s, d, t, now, 2);
        if (p < 0)
            return false;
        int dir = dir_between(d, old, p);
        if (dir < 0 || dir > 7)
            return false;
        slots[dir] = (PgDeformNode){(int16_t)now, (int8_t)movedir, (int16_t)orig, (int16_t)t, (int16_t)(e->dist + 1)};
    }
    for (int k = 0; k < 8; k++) {
        int t = e->in[k];
        if (t == -1)
            break;
        int p = find(s, d, t, now, 2);
        if (p < 0)
            return false;
        int dir = dir_between(d, old, p);
        if (dir < 0 || dir > 7)
            return false;
        if (slots[dir].orig == -1)
            slots[dir] = (PgDeformNode){(int16_t)now, (int8_t)movedir, (int16_t)orig, (int16_t)t, (int16_t)(e->dist + 1)};
    }
    if (movedir < 0) /* (never: old and now differ) */
        return false;
    for (int i = 0; i < 8; i++) {
        int dir = near_dir(movedir, i);
        if (slots[dir].orig != -1 && !enqueue(d, slots[dir]))
            return false;
    }
    return true;
}

/* FUN_089feeac: move what is in cell p into the empty cell q, at search depth `depth`. */
static bool move_elem(PgDeformSet *s, PgDeform *d, int p, int q, int depth)
{
    int ef = *slot(s, d, p, -1);
    if (ef == -1)
        return false;
    int eq = *slot(s, d, q, -1);
    if (eq == -1)
        return false;
    PgDeformElem *e3 = elem(d, ef), *e4 = elem(d, eq);
    if (!e3 || !e4 || is_chip(e4))
        return false;
    if (!may_enter(d, e3, q))
        return false;
    if (!keeps_start(d, ef, pos_x(d, q), pos_y(d, q)))
        return false;
    if (is_chip(e3)) {
        if (e3->dist < depth)
            return false;
        mark(e3, depth);
    }
    swap(s, d, p, q, -1, -1);
    return queue_neighbours(s, d, ef, p, q, e3);
}

/* FUN_089ff0d0 */
static bool move_to(PgDeformSet *s, PgDeform *d, int p, int x, int y, int depth)
{
    if (!in_bounds(d, x, y))
        return false;
    return move_elem(s, d, p, index_of(d, x, y), depth);
}

/* FUN_08a00720: one queued neighbour. If it is now two cells from the chip that
 * moved, it moves a cell closer (the nearest of up to three cells); if it is next to
 * it, the kinds 1-3 may push it along the move (kind 1 any direction, 2 straight
 * only, 3 diagonal only); otherwise it stays and is marked. */
static bool follow(PgDeformSet *s, PgDeform *d, const PgDeformNode *n)
{
    int p2 = find(s, d, n->orig, n->pos, 2);
    if (p2 < 0)
        return false;
    PgDeformElem *e3 = elem(d, n->t);
    if (!e3)
        return false;
    if (e3->dist < n->depth)
        return true;
    int p4 = find(s, d, n->t, p2, 2);
    if (p4 < 0)
        return false;
    int dist = cheb(d, p2, p4);
    if (dist > 2 || dist < 1)
        return false;
    int x6 = pos_x(d, p2), y2 = pos_y(d, p2), x7 = pos_x(d, p4), y8 = pos_y(d, p4);
    int depth = n->depth;
    if (dist != 1) {
        if (x7 != x6) {
            if (y8 != y2) { /* off both ways: diagonally closer, else straight */
                int dx = x6 < x7 ? x7 - x6 : x6 - x7, dy = y2 < y8 ? y8 - y2 : y2 - y8;
                int x5 = x6 <= x7 ? x6 + 1 : x6 - 1, yy = y2 <= y8 ? y2 + 1 : y2 - 1;
                if (dx <= dy)
                    return move_to(s, d, p4, x5, yy, depth) || move_to(s, d, p4, x6, yy, depth);
                return move_to(s, d, p4, x5, yy, depth) || move_to(s, d, p4, x5, y2, depth);
            }
            if (x6 <= x7)
                return move_to(s, d, p4, x6 + 1, y2, depth) || move_to(s, d, p4, x6 + 1, y2 + 1, depth) ||
                       move_to(s, d, p4, x6 + 1, y2 - 1, depth);
            return move_to(s, d, p4, x6 - 1, y2, depth) || move_to(s, d, p4, x6 - 1, y2 - 1, depth) ||
                   move_to(s, d, p4, x6 - 1, y2 + 1, depth);
        }
        if (y8 < y2)
            return move_to(s, d, p4, x6, y2 - 1, depth) || move_to(s, d, p4, x6 - 1, y2 - 1, depth) ||
                   move_to(s, d, p4, x6 + 1, y2 - 1, depth);
        return move_to(s, d, p4, x6, y2 + 1, depth) || move_to(s, d, p4, x6 + 1, y2 + 1, depth) ||
               move_to(s, d, p4, x6 - 1, y2 + 1, depth);
    }
    int md = n->dir;
    if (md >= 0 && md <= 7) {
        bool push = s->kind == 1 || (s->kind == 2 && (md & 1) == 0) || (s->kind == 3 && (md & 1) == 1);
        if (push && move_to(s, d, p4, x7 + pgchip_dir_step[md][0], y8 + pgchip_dir_step[md][1], depth))
            return true;
    }
    mark(e3, depth);
    return true;
}

/* FUN_089fe8e0: the chip at `from` goes to `to` (a chip there: into layer 1). */
static bool start_move(PgDeformSet *s, PgDeform *d)
{
    PgDeformElem *e1 = elem(d, s->from), *e2 = elem(d, s->to);
    if (!e1 || !e2)
        return false;
    if (!may_enter(d, e1, s->to))
        return false;
    if (!keeps_start(d, s->from, pos_x(d, s->to), pos_y(d, s->to)))
        return false;
    if (is_chip(e1))
        mark(e1, 0);
    swap(s, d, s->from, s->to, 0, is_chip(e2) ? 1 : 0);
    return queue_neighbours(s, d, s->from, s->from, s->to, e1);
}

/* FUN_089ff18c: two things in one cell: a chip over a Return keeps layer 0 (the arrow
 * gets the other palette); two chips that aren't Returns fail. */
static bool settle(PgDeformSet *s, PgDeform *d)
{
    s->flag = 0;
    for (int i = 0; i < total(d); i++) {
        int s1 = *slot(s, d, i, 0), s2 = *slot(s, d, i, 1);
        if (s1 == -1 && s2 == -1)
            continue;
        PgDeformElem *e1 = elem(d, s1), *e2 = elem(d, s2);
        if (!is_chip(e1)) {
            if (is_chip(e2))
                swap(s, d, i, i, 0, 1);
        } else if (is_chip(e2)) {
            if (e1->type == PGCHIP_RETURN)
                swap(s, d, i, i, 0, 1);
            else if (e2->type != PGCHIP_RETURN)
                return false;
            if (e1->type != PGCHIP_RETURN || e2->type != PGCHIP_RETURN)
                s->flag = 1;
        }
    }
    return true;
}

/* FUN_089ff384: every chip moved at most a cell, and each exit still finds its chip
 * next to it (the two exits never on one cell). */
static bool check(PgDeformSet *s, PgDeform *d)
{
    for (int i = 0; i < total(d); i++) {
        int id = *slot(s, d, i, -1);
        if (id == -1)
            continue;
        PgDeformElem *e = elem(d, id);
        if (!e)
            return false;
        if (!is_chip(e))
            continue;
        if (cheb(d, i, id) > 1)
            return false;
        if (e->type == PGCHIP_RETURN)
            continue;
        int out[2];
        for (int k = 0; k < 2; k++) {
            if (e->exit[k] == -1) {
                out[k] = -1;
            } else if ((out[k] = find(s, d, e->exit[k], i, 1)) < 0) {
                return false;
            }
        }
        if (out[0] == out[1])
            return false;
    }
    return true;
}

/* FUN_089fe7a0: kinds 1-4. */
static bool run_follow(PgDeformSet *s, PgDeform *d)
{
    if (!start_move(s, d))
        return false;
    while (d->qcount > 0) {
        PgDeformNode n = d->queue[d->qhead];
        d->qhead = (d->qhead + 1) % PGCHIP_DEFORM_QUEUE;
        d->qcount--;
        if (!follow(s, d, &n))
            return false;
    }
    return settle(s, d) && check(s, d);
}

/* FUN_089ffbac: mark element i and everything connected to it to move a cell in
 * direction dir (the mark is where it goes). */
static bool shift_all(PgDeformSet *s, PgDeform *d, int dir, int i)
{
    PgDeformElem *e = elem(d, i);
    if (!e)
        return false;
    if (e->dist != NONE)
        return true;
    int x = pos_x(d, i), y = pos_y(d, i), nx = x + pgchip_dir_step[dir][0], ny = y + pgchip_dir_step[dir][1];
    if (!in_bounds(d, nx, ny))
        return false;
    if (!keeps_start(d, i, nx, ny))
        return false;
    mark(e, index_of(d, nx, ny));
    for (int k = 0; k < 2; k++)
        if (e->exit[k] != -1 && !shift_all(s, d, dir, e->exit[k]))
            return false;
    for (int k = 0; k < 8; k++) {
        if (e->in[k] == -1)
            return true;
        if (!shift_all(s, d, dir, e->in[k]))
            return false;
    }
    return true;
}

/* FUN_089ff964: kind 0, everything connected moves a cell. */
static bool run_shift(PgDeformSet *s, PgDeform *d)
{
    if (!shift_all(s, d, dir_between(d, s->from, s->to), s->from))
        return false;
    for (int i = 0; i < total(d); i++) {
        PgDeformElem *e = elem(d, i);
        if (!e || e->dist == NONE)
            continue;
        int to = e->dist;
        if (!may_enter(d, e, to))
            return false;
        PgDeformElem *et = elem(d, to);
        if (!et)
            return false;
        if (et->dist == NONE && is_chip(et))
            return false;
        *slot(s, d, to, -1) = (int16_t)i;
    }
    for (int i = 0; i < total(d); i++) {
        PgDeformElem *e = elem(d, i);
        if (e && e->dist != NONE && *slot(s, d, i, -1) == i)
            *slot(s, d, i, -1) = -1;
    }
    return true;
}

/* FUN_089fe3a8: a fresh try (the marks, the queue and the map reset). */
static bool setup(PgDeformSet *s, PgDeform *d)
{
    if (s->from == s->to)
        return false;
    if (!in_bounds(d, pos_x(d, s->from), pos_y(d, s->from)) || !in_bounds(d, pos_x(d, s->to), pos_y(d, s->to)))
        return false;
    if (cheb(d, s->from, s->to) != 1)
        return false;
    for (int i = 0; i < PGCHIP_DEFORM_ELEMS; i++)
        d->e[i].dist = NONE;
    d->qhead = d->qcount = 0;
    for (int i = 0; i < total(d); i++) {
        *slot(s, d, i, 0) = elem(d, i) ? (int16_t)i : -1;
        *slot(s, d, i, 1) = inside(d, i) ? -1 : (int16_t)(total(d) - 1);
    }
    return true;
}

/* FUN_089fe1cc */
static bool try_kind(PgDeformSet *s, PgDeform *d, int kind)
{
    if (s->state == 0 && s->kind == kind)
        return false;
    if (s->state == 1 && s->kind == kind)
        return true;
    s->kind = kind;
    if (!setup(s, d))
        return false;
    bool ok = kind == 0 ? run_shift(s, d) : run_follow(s, d);
    s->state = ok ? 1 : 0;
    return ok;
}

static void set_none(PgDeformSet *s)
{
    s->state = s->kind = s->flag = -1;
    s->from = s->to = -1;
}

static void set_init(PgDeformSet *s, int from, int to)
{
    set_none(s);
    s->from = (int16_t)from;
    s->to = (int16_t)to;
}

int pgchip_deform_scan(PgDeform *d, const PgChipArea *a, int mode, int x, int y)
{
    if (!a || !a->chips || a->width <= 0 || mode < 0 || mode > 1 || !pgchip_in_area(a, x, y))
        return -1;
    d->w = d->h = a->width;
    d->start = *a->start;
    build(d, a);
    int cur = index_of(d, x, y), count = 0;
    for (int k = 0; k < PGCHIP_DIRS; k++) {
        PgDeformSet *s = &d->set[k];
        int nx = x + pgchip_dir_step[k][0], ny = y + pgchip_dir_step[k][1];
        if (!in_bounds(d, nx, ny)) {
            set_none(s);
            continue;
        }
        int ni = index_of(d, nx, ny);
        if (mode == 0) { /* Pull: a chip next to the cursor comes in */
            if (!is_chip(elem(d, ni))) {
                set_none(s);
                continue;
            }
            set_init(s, ni, cur);
        } else { /* Drag: the cursor's chip goes out (never along one of its arrows) */
            PgDeformElem *ec = elem(d, cur), *et = elem(d, ni);
            bool b = false;
            if (ec && et && ec->exit[0] != ni && ec->exit[1] != ni && et->exit[0] != cur && et->exit[1] != cur) {
                if (!is_chip(ec) || !is_chip(et))
                    b = true;
                else
                    b = ec->type == PGCHIP_RETURN || et->type == PGCHIP_RETURN;
            }
            if (!b) {
                set_none(s);
                continue;
            }
            set_init(s, cur, ni);
        }
        if (try_kind(s, d, 4) || try_kind(s, d, 2) || try_kind(s, d, 3) || try_kind(s, d, 1) || try_kind(s, d, 0))
            count++;
    }
    d->mode = mode;
    d->x = x;
    d->y = y;
    return count;
}

bool pgchip_deform_ok(const PgDeform *d, int k)
{
    return k >= 0 && k < PGCHIP_DIRS && d->set[k].state == 1;
}

bool pgchip_deform_flag(const PgDeform *d, int k)
{
    return pgchip_deform_ok(d, k) && d->set[k].flag == 1;
}

/* FUN_08a0006c: the start column follows the chip that was at the start. */
static bool fix_start(PgDeformSet *s, PgDeform *d, int32_t *start)
{
    int sx = *start, idx = index_of(d, sx, 0);
    if (*slot(s, d, idx, -1) != idx) {
        int p = find_xy(s, d, idx, sx, 0, 1);
        if (p == -1)
            return false;
        int x = pos_x(d, p);
        *start = x >= 0 && x < d->w ? x : -1;
    }
    return true;
}

bool pgchip_deform_apply(PgDeform *d, PgChipArea *a, int k)
{
    if (!pgchip_deform_ok(d, k) || !a || a->width != d->w)
        return false;
    PgDeformSet *s = &d->set[k];
    PgChipCommand out[PGCHIP_MAIN_CAP * PGCHIP_MAIN_CAP];
    memset(out, 0, sizeof out); /* a cell nothing lands on: blank (FUN_089fcd38) */
    for (int i = 0; i < wh(d); i++) {
        int id = *slot(s, d, i, -1);
        if (id == -1)
            continue;
        PgDeformElem *e = elem(d, id);
        if (!e)
            return false;
        if (!inside(d, id)) { /* from the ring: a Return, or nothing */
            pgchip_default(&out[i], e->type == PGCHIP_RETURN ? PGCHIP_RETURN : 0);
            continue;
        }
        const PgChipCommand *src = &a->chips[id];
        pgchip_copy(&out[i], src);
        if (s->kind == 0) /* FUN_089ffda8: a shift keeps every exit as it was */
            continue;
        /* FUN_089ff534: the exits point at where their chips went */
        for (int j = 0; j < 2; j++) {
            if (e->exit[j] == -1)
                continue;
            int p = find(s, d, e->exit[j], i, 1);
            if (p < 0)
                return false;
            int dir = dir_between(d, i, p) & 0xF;
            if (j == 0)
                out[i].b[1] = (uint8_t)((out[i].b[1] & 0xF0) | dir);
            else
                out[i].b[1] = (uint8_t)((out[i].b[1] & 0x0F) | dir << 4);
        }
    }
    int32_t start = *a->start;
    if (!fix_start(s, d, &start))
        return false;
    memcpy(a->chips, out, sizeof(PgChipCommand) * (size_t)wh(d));
    *a->start = start;
    return true;
}
