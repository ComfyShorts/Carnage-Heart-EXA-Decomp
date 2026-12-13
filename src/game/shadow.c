/* OKE shadows: see shadow.h. */
#include "shadow.h"

#include <math.h>
#include <string.h>

#include "gamedata.h"
#include "picture.h"
#include "terrain.h"

#define SHADOW_TABLE 0x00486120u /* 0x08c8a120 */
#define SHADOW_BODIES 37

static float table_float(uint32_t addr)
{
    uint32_t w = gamedata_word(addr, 0);
    float f;
    memcpy(&f, &w, sizeof f);
    return f;
}

bool shadow_body(int body, ShadowBody *out)
{
    if (body < 0 || body >= SHADOW_BODIES || !gamedata_available())
        return false;
    uint32_t row = SHADOW_TABLE + (uint32_t)body * 0x1c;
    out->type = (int)gamedata_word(row, 0) ? 1 : 0;
    out->min[0] = table_float(row + 4); /* +8 is the box's y: unused */
    out->min[1] = table_float(row + 0xc);
    out->max[0] = table_float(row + 0x10);
    out->max[1] = table_float(row + 0x18);
    return true;
}

bool shadow_spot(int body, const ScePspFMatrix4 *m, ShadowSpot *out)
{
    ShadowBody sb;
    if (!shadow_body(body, &sb))
        return false;
    /* Setup (FUN_08a711a8): the spot is twice the box, centred on the box's middle:
     * d = max - min, size = 2 d, offset = d / 2 - max + size / 2. */
    float size[2], ofs[2];
    for (int k = 0; k < 2; k++) {
        float d = sb.max[k] - sb.min[k];
        size[k] = 2.0f * d;
        ofs[k] = d * 0.5f - sb.max[k] + size[k] * 0.5f;
    }
    /* (m[8..10] the z axis, m[4..6] the y axis, m[12..14] the place, as the game's
     * matrix at CShadowObj +0x50.) The draw (FUN_08a718e0): the facing is bone 0's z axis across the ground; when
     * that is upright, its y axis (signed so it points the same way), normalised. */
    float dx = m->m[8], dz = m->m[10];
    if (fabsf(dz) < 0.0001f && fabsf(dx) < 0.0001f) {
        if (m->m[9] < 0.0f) {
            dx = m->m[4];
            dz = m->m[6];
        } else {
            dx = -m->m[4];
            dz = -m->m[6];
        }
    }
    float len = sqrtf(dx * dx + dz * dz);
    if (len < 1e-6f) {
        dx = 0.0f;
        dz = 1.0f;
    } else {
        dx /= len;
        dz /= len;
    }
    float px = m->m[12], pz = m->m[14];
    /* FUN_08a713cc: the picture's unit square scaled by size, moved by -offset, then
     * turned so local x lies along (dz, -dx) and local z along the facing (dx, dz),
     * and moved to bone 0. Its inverse is the world-to-picture map. */
    static const float k_unit[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}}; /* 0x08c8a530 */
    for (int c = 0; c < 4; c++) {
        float lx = k_unit[c][0] * size[0] - ofs[0], lz = k_unit[c][1] * size[1] - ofs[1];
        out->corners[c][0] = px + lx * dz + lz * dx;
        out->corners[c][1] = pz - lx * dx + lz * dz;
    }
    /* u = (lx + ofs x) / size x with lx = (x - px) dz - (z - pz) dx; v likewise with
     * lz = (x - px) dx + (z - pz) dz. */
    out->tex[0] = dz / size[0];
    out->tex[1] = -dx / size[0];
    out->tex[2] = (-px * dz + pz * dx + ofs[0]) / size[0];
    out->tex[3] = dx / size[1];
    out->tex[4] = dz / size[1];
    out->tex[5] = (-px * dx - pz * dz + ofs[1]) / size[1];
    out->type = sb.type;
    return true;
}

static int clamp_cell(int i, int n) { return i < 0 ? 0 : i > n ? n : i; }

void shadow_cells(const Terrain *t, const ShadowSpot *s, int *u0, int *u1, int *v0, int *v1)
{
    float e[4];
    int nx, nz;
    terrain_extent(t, e);
    terrain_cells(t, &nx, &nz);
    float lo_x = 3.4028235e38f, lo_z = 3.4028235e38f, hi_x = -3.4028235e38f, hi_z = -3.4028235e38f;
    for (int c = 0; c < 4; c++) {
        lo_x = fminf(lo_x, s->corners[c][0]);
        hi_x = fmaxf(hi_x, s->corners[c][0]);
        lo_z = fminf(lo_z, s->corners[c][1]);
        hi_z = fmaxf(hi_z, s->corners[c][1]);
    }
    /* the casts truncate toward zero as the game's do; then kept to 0..cells */
    *u0 = clamp_cell((int)((lo_x - e[0]) * (float)nx / e[2]), nx);
    *u1 = clamp_cell((int)((hi_x - e[0]) * (float)nx / e[2]) + 1, nx);
    *v0 = clamp_cell((int)((lo_z - e[1]) * (float)nz / e[3]), nz);
    *v1 = clamp_cell((int)((hi_z - e[1]) * (float)nz / e[3]) + 1, nz);
}

typedef struct SVertex {
    float u, v;
    float x, y, z;
} SVertex;

static Picture *g_kage[2];
static bool g_kage_tried;

void shadow_draw(const Terrain *t, int body, const ScePspFMatrix4 *m)
{
    ShadowSpot s;
    if (!t || !m || !shadow_spot(body, m, &s))
        return;
    if (!g_kage_tried) { /* CShadowMgr::LoadTexture (FUN_08a70f1c) */
        g_kage_tried = true;
        g_kage[0] = picture_load("shadow/kage00.gim");
        g_kage[1] = picture_load("shadow/kage01.gim");
    }
    const Picture *pic = g_kage[s.type];
    if (!pic)
        return;
    int u0, u1, v0, v1;
    shadow_cells(t, &s, &u0, &u1, &v0, &v1);
    if (u0 >= u1 || v0 >= v1)
        return;
    /* FUN_08a71828: no depth writes, dither, fog and lighting off, texture on with the
     * picture, modulate with its alpha, clamped at the edges, white, model matrix
     * identity (the vertices are in world units). The blend is left as the scene has
     * it: the port's normal alpha blend. */
    sceGuDepthMask(1);
    sceGuDisable(GU_DITHER);
    bool fog = sceGuGetStatus(GU_FOG);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_LIGHTING);
    sceGuEnable(GU_TEXTURE_2D);
    picture_bind(pic);
    sceGuTexFunc(0, 1);
    sceGuTexWrap(1, 1);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);
    sceGuColor(0xFFFFFFFFu);
    sceGuEnable(GU_BLEND);
    picture_set_blend(BLEND_ALPHA);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    for (int iu = u0; iu < u1; iu++)
        for (int iv = v0; iv < v1; iv++) {
            float q[4][3];
            if (!terrain_cell_quad(t, iu, iv, q))
                continue;
            SVertex *vx = sceGuGetMemory(4 * (int)sizeof *vx);
            if (!vx)
                return;
            for (int k = 0; k < 4; k++) {
                vx[k].x = q[k][0];
                vx[k].y = q[k][1];
                vx[k].z = q[k][2];
                vx[k].u = s.tex[0] * q[k][0] + s.tex[1] * q[k][2] + s.tex[2];
                vx[k].v = s.tex[3] * q[k][0] + s.tex[4] * q[k][2] + s.tex[5];
            }
            sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_VERTEX_32BITF, 4, NULL, vx);
        }
    /* FUN_08a718bc: depth writes and dither back on. The game leaves fog off; the
     * port puts it back as it found it (a guess: the next things drawn set their own). */
    sceGuDepthMask(0);
    sceGuEnable(GU_DITHER);
    if (fog)
        sceGuEnable(GU_FOG);
    sceGuTexWrap(0, 0);
}
