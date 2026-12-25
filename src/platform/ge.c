/* GE emulation: the sceGe imports, a display-list interpreter and a software
 * rasterizer writing into emulated video memory. See ge.h for the addressing rules.
 *
 * Supported: through-mode and transformed vertices (world/view/projection, viewport,
 * near-plane clipping), points as 1-pixel sprites, lines, triangles, strips, fans and
 * sprites, flat and Gouraud shading, the 565/5551/4444/8888 frame buffers and
 * textures, CLUT4/8/16/32 textures, swizzling, nearest and bilinear filtering,
 * repeat/clamp, the five texture functions, alpha/stencil/depth tests, stencil
 * operations, blending, pixel masks, clear mode, and block transfers.
 *
 * Mipmaps: TMODE's level count, each level's TBP/TBW/TSIZE, the minifying filter's
 * mipmap modes (4-7) and TLEVEL's auto, constant and slope modes with its bias. The
 * level of detail is log2 of the largest texel step per pixel, worked out per pixel
 * of a triangle (per sprite for sprites). The hardware's exact rounding isn't known.
 *
 * Fog: per vertex from the view-space depth, (z + FOG1) x FOG2 clamped to 0..1 (1
 * is clear), interpolated across the primitive and mixed with FC after texturing.
 *
 * Lighting: per vertex, as the PSP does it: the emissive colour, the global ambient
 * times the material's, and for each of the four lights its ambient, its diffuse
 * (N.L, or (N.L)^power for the powered kind) and its specular ((N.H)^power with H =
 * L + (0, 0, 1), only on the side the light reaches), with attenuation and the spot
 * cone, worked out in world space from the world-transformed normal. The colour
 * material bits (0x53) take the vertex colour for ambient / diffuse / specular. In the
 * separate-specular mode (LMODE 1) the specular sum is a second colour, interpolated
 * and added after texturing (before fog); otherwise it joins the primary colour.
 *
 * Bezier patches are cut into triangles (do_bezier).
 *
 * Not yet: skinning and morphing (the first position is used), spline
 * patches, DXT textures, a CLUT per mipmap level, color test, logic ops,
 * texture projection/environment mapping. Each logs once when met.
 *
 * Internal resolution (the settings menu, off by default): see "internal resolution"
 * below. The 1x picture in VRAM is always drawn exactly as before. */
#include "ge.h"
#include "gpu.h"
#include "psp_imports.h"
#include "psp_shim.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>
#ifdef _WIN32
#include <windows.h>
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2 /* GetMappedFileNameA from kernel32 (K32...), no psapi.dll */
#endif
#include <psapi.h>
#endif
#ifdef __SSE2__
#include <emmintrin.h>
#endif

#ifdef PCPORT_M32
_Static_assert(sizeof(void *) == 4, "GE lists carry 32-bit host addresses");
#endif

/* The rasterizer's per-pixel helpers: GCC otherwise keeps some of them as calls. */
#if defined(__GNUC__)
#define HOT inline __attribute__((always_inline))
#else
#define HOT inline
#endif

static _Alignas(64) uint8_t g_vram[PSP_EDRAM_SIZE];

uint8_t *psp_ge_vram(void)
{
    return g_vram;
}

bool psp_ge_reserve_vram_window(void)
{
#ifdef _WIN32
    /* Before the game's big allocations: a 32-bit Windows heap can otherwise grow over it. */
    if (!VirtualAlloc((void *)0x04000000, PSP_EDRAM_SIZE, MEM_RESERVE, PAGE_NOACCESS)) {
        SDL_Log("[ge] warning: can't reserve 0x04000000-0x041FFFFF (in use), so host memory there "
                "would be read as VRAM");
        /* What holds it: Windows lays memory out at random each run (ASLR), so this comes and
         * goes. Each block in the window: its state, kind, and for a DLL or file its name. */
        uintptr_t a = 0x04000000u, end = a + PSP_EDRAM_SIZE;
        while (a < end) {
            MEMORY_BASIC_INFORMATION mbi;
            if (!VirtualQuery((void *)a, &mbi, sizeof mbi) || !mbi.RegionSize)
                break;
            const char *state = mbi.State == MEM_FREE ? "free" : mbi.State == MEM_RESERVE ? "reserved" : "committed";
            const char *type = mbi.State == MEM_FREE ? "-" : mbi.Type == MEM_IMAGE ? "image (exe/DLL)"
                             : mbi.Type == MEM_MAPPED ? "mapped file" : "private (heap, stack or VirtualAlloc)";
            char name[MAX_PATH] = "";
            if (mbi.State != MEM_FREE && mbi.Type == MEM_IMAGE)
                GetModuleFileNameA((HMODULE)mbi.AllocationBase, name, sizeof name);
            else if (mbi.State != MEM_FREE && mbi.Type == MEM_MAPPED)
                GetMappedFileNameA(GetCurrentProcess(), (void *)a, name, sizeof name);
            SDL_Log("[ge]   0x%08x-0x%08x %s, %s, allocation at 0x%08x%s%s", (unsigned)(uintptr_t)mbi.BaseAddress,
                    (unsigned)((uintptr_t)mbi.BaseAddress + mbi.RegionSize - 1), state, type,
                    (unsigned)(uintptr_t)mbi.AllocationBase, name[0] ? ", " : "", name);
            a = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        }
        return false;
    }
#endif
    return true;
}

uint8_t *psp_ge_ptr(uint32_t addr)
{
    /* The PSP's own VRAM addresses. No host memory is ever there: nothing is mapped so low
     * on Linux, and on Windows the window is reserved at start-up (psp_ge_reserve_vram_window).
     * Frame and depth buffers are VRAM offsets and don't come through here; small addresses
     * aren't taken as offsets either, since Windows keeps its stacks and heap below 2 MB. */
    if ((addr & 0xFFE00000u) == 0x04000000u)
        return g_vram + (addr & (PSP_EDRAM_SIZE - 1));
    return (uint8_t *)(uintptr_t)addr;
}

/* ---- state ---- */

enum {
    CMD_NOP = 0x00, CMD_VADDR = 0x01, CMD_IADDR = 0x02, CMD_PRIM = 0x04, CMD_BEZIER = 0x05,
    CMD_SPLINE = 0x06, CMD_BBOX = 0x07, CMD_JUMP = 0x08, CMD_BJUMP = 0x09, CMD_CALL = 0x0A,
    CMD_RET = 0x0B, CMD_END = 0x0C, CMD_SIGNAL = 0x0E, CMD_FINISH = 0x0F, CMD_BASE = 0x10,
    CMD_VTYPE = 0x12, CMD_OFFSETADDR = 0x13, CMD_ORIGIN = 0x14, CMD_LTE = 0x17, CMD_BCE = 0x1D,
    CMD_TME = 0x1E, CMD_FGE = 0x1F, CMD_DTE = 0x20, CMD_ABE = 0x21, CMD_ATE = 0x22, CMD_ZTE = 0x23,
    CMD_STE = 0x24, CMD_CTE = 0x27, CMD_LOE = 0x28, CMD_PSUB = 0x36, CMD_PPRIM = 0x37, CMD_WMS = 0x3A, CMD_WORLD = 0x3B,
    CMD_VMS = 0x3C, CMD_VIEW = 0x3D, CMD_PMS = 0x3E, CMD_PROJ = 0x3F, CMD_TMS = 0x40,
    CMD_TMATRIX = 0x41, CMD_SX = 0x42, CMD_SY = 0x43, CMD_SZ = 0x44, CMD_TX = 0x45, CMD_TY = 0x46,
    CMD_TZ = 0x47, CMD_SU = 0x48, CMD_SV = 0x49, CMD_TU = 0x4A, CMD_TV = 0x4B, CMD_OFFSETX = 0x4C,
    CMD_OFFSETY = 0x4D, CMD_SHADE = 0x50, CMD_RNORM = 0x51, CMD_CMAT = 0x53, CMD_EMC = 0x54,
    CMD_AMC = 0x55, CMD_DMC = 0x56, CMD_SMC = 0x57, CMD_AMA = 0x58, CMD_SPOW = 0x5B, CMD_ALC = 0x5C,
    CMD_ALA = 0x5D, CMD_LMODE = 0x5E, CMD_LT0 = 0x5F, CMD_LXP0 = 0x63, CMD_LXD0 = 0x6F, CMD_LCA0 = 0x7B,
    CMD_SPOTEXP0 = 0x87, CMD_SPOTCUT0 = 0x8B, CMD_LAC0 = 0x8F, CMD_LTE0 = 0x18, CMD_FFACE = 0x9B,
    CMD_FBP = 0x9C, CMD_FBW = 0x9D, CMD_ZBP = 0x9E, CMD_ZBW = 0x9F, CMD_TBP0 = 0xA0, CMD_TBW0 = 0xA8,
    CMD_CBP = 0xB0, CMD_CBPH = 0xB1, CMD_TRXSBP = 0xB2, CMD_TRXSBW = 0xB3, CMD_TRXDBP = 0xB4,
    CMD_TRXDBW = 0xB5, CMD_TSIZE0 = 0xB8, CMD_TMAP = 0xC0, CMD_TMODE = 0xC2, CMD_TPF = 0xC3,
    CMD_CLOAD = 0xC4, CMD_CLUT = 0xC5, CMD_TFLT = 0xC6, CMD_TWRAP = 0xC7, CMD_TLEVEL = 0xC8, CMD_TFUNC = 0xC9,
    CMD_TEC = 0xCA, CMD_FOG1 = 0xCD, CMD_FOG2 = 0xCE, CMD_FC = 0xCF, CMD_FPF = 0xD2, CMD_CMODE = 0xD3, CMD_SCISSOR1 = 0xD4, CMD_SCISSOR2 = 0xD5,
    CMD_MINZ = 0xD6, CMD_MAXZ = 0xD7, CMD_ATST = 0xDB, CMD_STST = 0xDC, CMD_SOP = 0xDD,
    CMD_ZTST = 0xDE, CMD_ALPHA = 0xDF, CMD_SFIX = 0xE0, CMD_DFIX = 0xE1, CMD_ZMSK = 0xE7,
    CMD_PMSKC = 0xE8, CMD_PMSKA = 0xE9, CMD_TRXKICK = 0xEA, CMD_TRXSPOS = 0xEB, CMD_TRXDPOS = 0xEC,
    CMD_TRXSIZE = 0xEE,
};

typedef struct Ge {
    uint32_t reg[256];
    float world[12], view[12], proj[16], tmat[12];
    int world_i, view_i, proj_i, tmat_i;
    uint32_t vaddr, iaddr;
    uint8_t clut[1024];
    uint32_t prims, pixels;
} Ge;

static Ge g_ge;

/* The settings menu's picture options (psp_ge_set_enhancements), set from the main
 * thread and read as each primitive starts. The defaults draw what the game asks for. */
static SDL_AtomicInt g_enh_filter;    /* 0 the game's, 1 always nearest, 2 always bilinear */
static SDL_AtomicInt g_enh_trilinear; /* blend between mipmap levels wherever there are some */
static SDL_AtomicInt g_enh_no_dither; /* leave out the PSP's dithering */
static SDL_AtomicInt g_enh_aniso;     /* anisotropic filtering: most samples a pixel (0/1 = off) */
static SDL_AtomicInt g_dither_seen;

void psp_ge_set_enhancements(int tex_filter, bool trilinear, bool dither)
{
    SDL_SetAtomicInt(&g_enh_filter, tex_filter);
    SDL_SetAtomicInt(&g_enh_trilinear, trilinear);
    SDL_SetAtomicInt(&g_enh_no_dither, !dither);
}

void psp_ge_set_anisotropy(int samples)
{
    SDL_SetAtomicInt(&g_enh_aniso, samples < 1 ? 1 : samples > 16 ? 16 : samples);
}
static SDL_Mutex *g_ge_lock;
static bool g_ge_trace;

/* Primitive counts per frame-buffer offset, for the screenshot's "first frame drawn". */
static struct { uint32_t fbp, prims; } g_fb_prims[4];

void psp_ge_set_trace(bool on)
{
    g_ge_trace = on;
}

uint32_t psp_ge_prims_into(uint32_t fb_offset)
{
    for (int i = 0; i < 4; i++)
        if (g_fb_prims[i].prims && g_fb_prims[i].fbp == fb_offset)
            return g_fb_prims[i].prims;
    return 0;
}

static void count_prim_into(uint32_t fbp)
{
    for (int i = 0; i < 4; i++)
        if (g_fb_prims[i].prims && g_fb_prims[i].fbp == fbp) {
            g_fb_prims[i].prims++;
            return;
        }
    for (int i = 0; i < 4; i++)
        if (!g_fb_prims[i].prims) {
            g_fb_prims[i].fbp = fbp;
            g_fb_prims[i].prims = 1;
            return;
        }
}

static float f24(uint32_t v)
{
    uint32_t bits = v << 8;
    float f;
    memcpy(&f, &bits, 4);
    return f;
}

static uint32_t arg(int cmd)
{
    return g_ge.reg[cmd] & 0xFFFFFF;
}

static void unsupported(const char *what)
{
    static const char *seen[32];
    for (int i = 0; i < 32; i++) {
        if (seen[i] == what)
            return;
        if (!seen[i]) {
            seen[i] = what;
            SDL_Log("[ge] not implemented yet: %s", what);
            return;
        }
    }
}

/* ---- colors (PSP order: R in the low bits) ---- */

static HOT uint32_t decode16(uint16_t c, int fmt)
{
    uint32_t r, g, b, a;
    switch (fmt) {
    case 0: /* 565 */
        r = c & 31; g = (c >> 5) & 63; b = c >> 11;
        r = r << 3 | r >> 2; g = g << 2 | g >> 4; b = b << 3 | b >> 2; a = 255;
        break;
    case 1: /* 5551 */
        r = c & 31; g = (c >> 5) & 31; b = (c >> 10) & 31;
        r = r << 3 | r >> 2; g = g << 3 | g >> 2; b = b << 3 | b >> 2; a = (c >> 15) ? 255 : 0;
        break;
    default: /* 4444 */
        r = (c & 15) * 17; g = ((c >> 4) & 15) * 17; b = ((c >> 8) & 15) * 17; a = (c >> 12) * 17;
        break;
    }
    return r | g << 8 | b << 16 | a << 24;
}

static HOT uint16_t encode16(uint32_t c, int fmt)
{
    uint32_t r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, a = c >> 24;
    switch (fmt) {
    case 0: return (uint16_t)(r >> 3 | (g >> 2) << 5 | (b >> 3) << 11);
    case 1: return (uint16_t)(r >> 3 | (g >> 3) << 5 | (b >> 3) << 10 | (a >= 128) << 15);
    default: return (uint16_t)(r >> 4 | (g >> 4) << 4 | (b >> 4) << 8 | (a >> 4) << 12);
    }
}

/* ---- textures ---- */

/* One primitive's texture state, decoded from the registers once (tex_setup) instead
 * of for every texel. */
typedef struct TexLevel {
    const uint8_t *base;
    int stride, w, h;
    uint32_t row_blocks;  /* swizzled: 16-byte blocks per row of the buffer */
    float su, sv;         /* this level's size over level 0's */
} TexLevel;

typedef struct Tex {
    int tpf, bpp;
    bool swizzle;
    TexLevel lv[8];
    int levels;           /* TMODE's maximum level + 1 */
    int cu, cv;           /* clamp (1) or wrap (0) */
    int filter_min, filter_mag;
    int mip;              /* the minifying filter's mipmap part: 0 none, 1 nearest level, 2 between two */
    int lod_mode;         /* TLEVEL: 0 auto, 1 constant, 2 slope */
    float lod_bias;       /* TLEVEL's signed 4.4 bias */
    int clut_shift, clut_mask, clut_offset;
    const uint32_t *clut; /* 512 entries as RGBA, for the CLUT formats */
} Tex;

static uint32_t tex_addr(int level)
{
    return arg(CMD_TBP0 + level) | (g_ge.reg[CMD_TBW0 + level] & 0xFF0000) << 8;
}

static int bits_per_texel(int tpf)
{
    static const int bpp[] = {16, 16, 16, 32, 4, 8, 16, 32, 4, 8, 8};
    return tpf <= 10 ? bpp[tpf] : 32;
}

/* The CLUT as RGBA, decoded again only after a CLOAD or when its format changes.
 * A 32-bit CLUT has 256 entries; the table repeats them so that an index masked
 * with 511 works for both.
 *
 * While primitives wait to be drawn (the parallel rasterizer, below) each decoded
 * table stays where they point to until they are drawn: a new one goes into the next
 * block of a pool that is emptied once they are, keeping the current table. */
static uint32_t g_clut_rgba0[512];
static uint32_t *g_clut_rgba = g_clut_rgba0;
static uint32_t g_clut_gen = 1, g_clut_rgba_gen;
static int g_clut_rgba_fmt = -1;
static struct {
    uint32_t **block;
    int used, cap;
    bool on;          /* primitives are queued (more than one raster thread) */
} g_clut_pool;

static uint32_t *clut_pool_next(void)
{
    if (g_clut_pool.used == g_clut_pool.cap) {
        int cap = g_clut_pool.cap ? g_clut_pool.cap * 2 : 64;
        uint32_t **b = SDL_realloc(g_clut_pool.block, sizeof *b * (size_t)cap);
        if (!b)
            return NULL;
        for (int i = g_clut_pool.cap; i < cap; i++)
            b[i] = NULL;
        g_clut_pool.block = b;
        g_clut_pool.cap = cap;
    }
    uint32_t **slot = &g_clut_pool.block[g_clut_pool.used];
    if (!*slot && !(*slot = SDL_malloc(512 * sizeof(uint32_t))))
        return NULL;
    g_clut_pool.used++;
    return *slot;
}

/* After the queue is drawn: the current table becomes the pool's first block. */
static void clut_pool_reset(void)
{
    for (int i = 0; i < g_clut_pool.used; i++)
        if (g_clut_pool.block[i] == g_clut_rgba) {
            uint32_t *b = g_clut_pool.block[0];
            g_clut_pool.block[0] = g_clut_pool.block[i];
            g_clut_pool.block[i] = b;
            g_clut_pool.used = 1;
            return;
        }
    g_clut_pool.used = 0;
}

static const uint32_t *clut_table(int fmt)
{
    if (g_clut_rgba_gen != g_clut_gen || g_clut_rgba_fmt != fmt) {
        uint32_t *table = g_clut_pool.on ? clut_pool_next() : NULL;
        g_clut_rgba = table ? table : g_clut_rgba0;
        for (int i = 0; i < 512; i++)
            g_clut_rgba[i] = fmt == 3 ? ((const uint32_t *)g_ge.clut)[i & 255]
                                      : decode16(((const uint16_t *)g_ge.clut)[i], fmt);
        g_clut_rgba_gen = g_clut_gen;
        g_clut_rgba_fmt = fmt;
    }
    return g_clut_rgba;
}

static void tex_setup(Tex *x)
{
    x->tpf = arg(CMD_TPF) & 15;
    x->bpp = bits_per_texel(x->tpf);
    x->swizzle = arg(CMD_TMODE) & 1;
    x->levels = ((arg(CMD_TMODE) >> 16) & 7) + 1;
    for (int l = 0; l < x->levels; l++) {
        TexLevel *L = &x->lv[l];
        L->stride = g_ge.reg[CMD_TBW0 + l] & 0x7FF;
        L->base = psp_ge_ptr(tex_addr(l));
        L->row_blocks = (uint32_t)L->stride * (uint32_t)x->bpp / 8 / 16;
        L->w = 1 << (arg(CMD_TSIZE0 + l) & 15);
        L->h = 1 << ((arg(CMD_TSIZE0 + l) >> 8) & 15);
        L->su = (float)L->w / (float)x->lv[0].w;
        L->sv = (float)L->h / (float)x->lv[0].h;
        if (!L->base || L->stride == 0) {
            x->levels = l > 0 ? l : 1;
            break;
        }
    }
    x->cu = arg(CMD_TWRAP) & 1;
    x->cv = (arg(CMD_TWRAP) >> 8) & 1;
    int fmin = arg(CMD_TFLT) & 7;
    x->filter_min = fmin & 1;
    x->filter_mag = (arg(CMD_TFLT) >> 8) & 1;
    x->mip = fmin >= 6 ? 2 : fmin >= 4 ? 1 : 0;
    /* The settings menu: a forced filter, and trilinear (bilinear inside a level,
     * blended between two) wherever the texture has mipmap levels. */
    int force = SDL_GetAtomicInt(&g_enh_filter);
    if (force == 1)
        x->filter_min = x->filter_mag = 0;
    else if (force == 2)
        x->filter_min = x->filter_mag = 1;
    if (SDL_GetAtomicInt(&g_enh_trilinear) && x->levels >= 2) {
        x->mip = 2;
        if (force != 1)
            x->filter_min = 1;
    }
    if (x->levels < 2)
        x->mip = 0;
    uint32_t lev = arg(CMD_TLEVEL);
    x->lod_mode = lev & 3;
    x->lod_bias = (float)(int8_t)((lev >> 16) & 0xFF) / 16.0f;
    uint32_t mode = arg(CMD_CLUT);
    x->clut_shift = (mode >> 2) & 31;
    x->clut_mask = (mode >> 8) & 255;
    x->clut_offset = ((mode >> 16) & 31) << 4;
    x->clut = x->tpf >= 4 && x->tpf <= 7 ? clut_table(mode & 3) : NULL;
    if (x->tpf > 7)
        unsupported("DXT textures");
}

static inline uint32_t clut_lookup(const Tex *x, uint32_t index)
{
    return x->clut[(((index >> x->clut_shift) & (uint32_t)x->clut_mask) | (uint32_t)x->clut_offset) & 511];
}

/* One texel of level 0, (u, v) already wrapped into range. */
static HOT uint32_t texel(const Tex *x, const TexLevel *L, int u, int v)
{
    uint32_t off_bits;
    if (x->swizzle) {
        /* 16-byte by 8-row blocks laid out row of blocks after row. */
        uint32_t xb = (uint32_t)u * (uint32_t)x->bpp / 8;
        uint32_t block = (uint32_t)(v / 8) * L->row_blocks + xb / 16;
        uint32_t byte = block * 128 + (uint32_t)(v % 8) * 16 + xb % 16;
        off_bits = byte * 8 + (x->bpp == 4 ? (u & 1) * 4 : 0);
    } else {
        off_bits = ((uint32_t)v * (uint32_t)L->stride + (uint32_t)u) * (uint32_t)x->bpp;
    }
    const uint8_t *p = L->base + off_bits / 8;
    switch (x->tpf) {
    case 0: case 1: case 2: return decode16(*(const uint16_t *)p, x->tpf);
    case 3: return *(const uint32_t *)p;
    case 4: return clut_lookup(x, (off_bits & 4) ? *p >> 4 : *p & 15);
    case 5: return clut_lookup(x, *p);
    case 6: return clut_lookup(x, *(const uint16_t *)p);
    case 7: return clut_lookup(x, *(const uint32_t *)p);
    default: return 0xFFFF00FF; /* DXT */
    }
}

static inline int wrap(int c, int size, int clamp)
{
    if (clamp)
        return c < 0 ? 0 : c >= size ? size - 1 : c;
    return c & (size - 1);
}

/* (int)floorf(f) without the library call (SSE2 has no floor instruction). */
static inline int ifloor(float f)
{
    int i = (int)f;
    return f < (float)i && i != INT_MIN ? i - 1 : i;
}

/* The four texels weighted per channel, in SSE lanes: the same float operations in
 * the same order as one channel at a time, so the same result. */
static inline uint32_t bilerp(uint32_t t0, uint32_t t1, uint32_t t2, uint32_t t3, float au, float av)
{
#ifdef __SSE2__
    const __m128i z = _mm_setzero_si128();
#define CH4(t) _mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)(t)), z), z))
    __m128 c0 = CH4(t0), c1 = CH4(t1), c2 = CH4(t2), c3 = CH4(t3);
#undef CH4
    __m128 iu = _mm_set1_ps(1 - au), fu = _mm_set1_ps(au);
    __m128 iv = _mm_set1_ps(1 - av), fv = _mm_set1_ps(av);
    __m128 a = _mm_add_ps(_mm_mul_ps(c0, iu), _mm_mul_ps(c1, fu));
    __m128 b = _mm_add_ps(_mm_mul_ps(c2, iu), _mm_mul_ps(c3, fu));
    __m128 r = _mm_add_ps(_mm_add_ps(_mm_mul_ps(a, iv), _mm_mul_ps(b, fv)), _mm_set1_ps(0.5f));
    __m128i i = _mm_cvttps_epi32(r);
    i = _mm_packs_epi32(i, i);
    i = _mm_packus_epi16(i, i);
    return (uint32_t)_mm_cvtsi128_si32(i);
#else
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        float a = ((t0 >> s) & 255) * (1 - au) + ((t1 >> s) & 255) * au;
        float b = ((t2 >> s) & 255) * (1 - au) + ((t3 >> s) & 255) * au;
        out |= (uint32_t)(a * (1 - av) + b * av + 0.5f) << s;
    }
    return out;
#endif
}

/* Sample one level at its own texel coordinates (texel centres at +0.5). */
static HOT uint32_t sample_level(const Tex *x, const TexLevel *L, float u, float v, int filter)
{
    if (!filter)
        return texel(x, L, wrap(ifloor(u), L->w, x->cu), wrap(ifloor(v), L->h, x->cv));
    float fu = u - 0.5f, fv = v - 0.5f;
    int u0 = ifloor(fu), v0 = ifloor(fv);
    float au = fu - u0, av = fv - v0;
    int ua = wrap(u0, L->w, x->cu), ub = wrap(u0 + 1, L->w, x->cu);
    int va = wrap(v0, L->h, x->cv), vb = wrap(v0 + 1, L->h, x->cv);
    return bilerp(texel(x, L, ua, va), texel(x, L, ub, va), texel(x, L, ua, vb), texel(x, L, ub, vb), au, av);
}

static inline uint32_t mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        float c = ((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t;
        out |= (uint32_t)(c + 0.5f) << s;
    }
    return out;
}

/* The level of detail for a texel step of `step` level-0 texels per pixel (TLEVEL). */
static inline float lod_of(const Tex *x, float step)
{
    if (x->lod_mode == 1)
        return x->lod_bias;
    /* Under one texel a pixel with no positive bias magnifies: log2f is negative there,
     * and sample() only asks whether the level is <= 0. */
    if (step < 1.0f && x->lod_bias <= 0.0f)
        return -1.0f;
    return (step > 0.0f ? log2f(step) : -16.0f) + x->lod_bias;
}

/* Sample at level-0 texel coordinates (u, v), `lod` levels down (<= 0 magnifies). */
static inline uint32_t sample(const Tex *x, float u, float v, float lod)
{
    if (lod <= 0.0f || !x->mip)
        return sample_level(x, &x->lv[0], u, v, lod <= 0.0f ? x->filter_mag : x->filter_min);
    float top = (float)(x->levels - 1);
    if (lod > top)
        lod = top;
    if (x->mip == 1) {
        const TexLevel *L = &x->lv[(int)(lod + 0.5f)];
        return sample_level(x, L, u * L->su, v * L->sv, x->filter_min);
    }
    int l0 = (int)lod;
    float f = lod - (float)l0;
    const TexLevel *A = &x->lv[l0];
    uint32_t a = sample_level(x, A, u * A->su, v * A->sv, x->filter_min);
    if (f <= 0.0f || l0 + 1 >= x->levels)
        return a;
    const TexLevel *B = &x->lv[l0 + 1];
    return mix(a, sample_level(x, B, u * B->su, v * B->sv, x->filter_min), f);
}

/* ---- vertices ---- */

typedef struct Vtx {
    float x, y, z, w;   /* screen x/y (pixels in the draw buffer), depth, clip w */
    float u, v;         /* texel units for through mode, normalised otherwise */
    float c[4];         /* r g b a, 0..255 */
    float fog;          /* 1 = no fog, 0 = all fog colour */
    float s[3];         /* the separate specular colour, r g b 0..255 (LMODE 1) */
} Vtx;

typedef struct VFmt {
    int tc, col, nrm, pos, wgt, idx, wcount, morph;
    bool through;
    int size, tc_off, col_off, nrm_off, pos_off;
} VFmt;

static int align_to(int v, int a)
{
    return (v + a - 1) & -a;
}

static VFmt vfmt(uint32_t t)
{
    static const int tsz[] = {0, 1, 2, 4}, csz[] = {0, 0, 0, 0, 2, 2, 2, 4}, nsz[] = {0, 1, 2, 4};
    VFmt f = {
        .tc = t & 3, .col = (t >> 2) & 7, .nrm = (t >> 5) & 3, .pos = (t >> 7) & 3,
        .wgt = (t >> 9) & 3, .idx = (t >> 11) & 3, .wcount = ((t >> 14) & 7) + 1,
        .morph = ((t >> 18) & 7) + 1, .through = (t >> 23) & 1,
    };
    int off = 0, maxa = 1;
    if (f.wgt) {
        off = align_to(off, tsz[f.wgt]) + tsz[f.wgt] * f.wcount;
        if (tsz[f.wgt] > maxa) maxa = tsz[f.wgt];
    }
    if (f.tc) {
        off = align_to(off, tsz[f.tc]);
        f.tc_off = off;
        off += tsz[f.tc] * 2;
        if (tsz[f.tc] > maxa) maxa = tsz[f.tc];
    }
    if (f.col) {
        off = align_to(off, csz[f.col]);
        f.col_off = off;
        off += csz[f.col];
        if (csz[f.col] > maxa) maxa = csz[f.col];
    }
    if (f.nrm) {
        off = align_to(off, nsz[f.nrm]);
        f.nrm_off = off;
        off += nsz[f.nrm] * 3;
        if (nsz[f.nrm] > maxa) maxa = nsz[f.nrm];
    }
    if (f.pos) {
        off = align_to(off, nsz[f.pos]);
        f.pos_off = off;
        off += nsz[f.pos] * 3;
        if (nsz[f.pos] > maxa) maxa = nsz[f.pos];
    }
    f.size = align_to(off, maxa);
    return f;
}

static float comp(const uint8_t *p, int fmt, int i, bool norm, bool is_signed)
{
    switch (fmt) {
    case 1: return is_signed ? ((const int8_t *)p)[i] / (norm ? 127.0f : 1.0f)
                             : p[i] / (norm ? 128.0f : 1.0f);
    case 2: return is_signed ? ((const int16_t *)p)[i] / (norm ? 32767.0f : 1.0f)
                             : ((const uint16_t *)p)[i] / (norm ? 32768.0f : 1.0f);
    case 3: return ((const float *)p)[i];
    default: return 0;
    }
}

/* Clip-space position before the divide. */
typedef struct Clip {
    float x, y, z, w;
} Clip;

static void mul43(const float *m, const float *in, float *out)
{
    for (int r = 0; r < 3; r++)
        out[r] = m[r] * in[0] + m[3 + r] * in[1] + m[6 + r] * in[2] + m[9 + r];
}

/* A colour register's r g b (0..1). */
static void rgb_of(uint32_t c, float out[3])
{
    for (int i = 0; i < 3; i++)
        out[i] = (float)((c >> (i * 8)) & 255) / 255.0f;
}

static float clamp01(float x)
{
    return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
}

/* x^p for the light powers (0^0 taken as 1, as on the PSP). */
static float light_pow(float x, float p)
{
    if (x <= 0.0f)
        return p == 0.0f ? 1.0f : 0.0f;
    return powf(x, p);
}

/* The vertex's lit colour (see the top): `col` the vertex colour (the material
 * ambient when the vertex has none, as on the PSP) in ABGR, `wp` the world position, `n` the model
 * normal. Writes the primary colour (0..255) and the separate specular. */
static void light_vertex(uint32_t col, const float wp[3], const float n[3], Vtx *v)
{
    uint32_t cmat = arg(CMD_CMAT) & 7;
    float vc[3], amb[3], dif[3], spe[3], emi[3], gam[3];
    rgb_of(col, vc);
    rgb_of(arg(CMD_AMC), amb);
    rgb_of(arg(CMD_DMC), dif);
    rgb_of(arg(CMD_SMC), spe);
    rgb_of(arg(CMD_EMC), emi);
    rgb_of(arg(CMD_ALC), gam);
    float amb_a = (float)(g_ge.reg[CMD_AMA] & 255) / 255.0f;
    if (cmat & 1) {
        memcpy(amb, vc, sizeof amb);
        amb_a = (float)(col >> 24) / 255.0f;
    }
    if (cmat & 2)
        memcpy(dif, vc, sizeof dif);
    if (cmat & 4)
        memcpy(spe, vc, sizeof spe);
    /* The normal in world space (the world matrix's 3 x 3 part), unit length. */
    float wn[3];
    for (int r = 0; r < 3; r++)
        wn[r] = g_ge.world[r] * n[0] + g_ge.world[3 + r] * n[1] + g_ge.world[6 + r] * n[2];
    if (g_ge.reg[CMD_RNORM] & 1)
        wn[0] = -wn[0], wn[1] = -wn[1], wn[2] = -wn[2];
    float len = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
    if (len > 0.0f)
        wn[0] /= len, wn[1] /= len, wn[2] /= len;
    else
        wn[0] = 0.0f, wn[1] = 0.0f, wn[2] = 1.0f;
    float c[3], sp[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++)
        c[i] = emi[i] + gam[i] * amb[i];
    float spow = f24(arg(CMD_SPOW));
    for (int l = 0; l < 4; l++) {
        if (!(g_ge.reg[CMD_LTE0 + l] & 1))
            continue;
        uint32_t lt = arg(CMD_LT0 + l);
        int type = (int)(lt >> 8) & 3, kind = (int)lt & 3;
        float lp[3] = {f24(arg(CMD_LXP0 + 3 * l)), f24(arg(CMD_LXP0 + 3 * l + 1)), f24(arg(CMD_LXP0 + 3 * l + 2))};
        float L[3], att = 1.0f;
        if (type == 0) { /* directional: the position is the direction to the light */
            memcpy(L, lp, sizeof L);
        } else {
            for (int i = 0; i < 3; i++)
                L[i] = lp[i] - wp[i];
        }
        float d = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        if (d > 0.0f)
            L[0] /= d, L[1] /= d, L[2] /= d;
        if (type != 0) {
            float k0 = f24(arg(CMD_LCA0 + 3 * l)), k1 = f24(arg(CMD_LCA0 + 3 * l + 1)),
                  k2 = f24(arg(CMD_LCA0 + 3 * l + 2));
            float den = k0 + k1 * d + k2 * d * d;
            att = den > 0.0f ? clamp01(1.0f / den) : 1.0f;
            if (type == 2) { /* spot: the cone round the direction */
                float sd[3] = {f24(arg(CMD_LXD0 + 3 * l)), f24(arg(CMD_LXD0 + 3 * l + 1)),
                               f24(arg(CMD_LXD0 + 3 * l + 2))};
                float sl = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
                float cosang = sl > 0.0f ? -(L[0] * sd[0] + L[1] * sd[1] + L[2] * sd[2]) / sl : 0.0f;
                float cut = f24(arg(CMD_SPOTCUT0 + l));
                att = cosang >= cut ? att * light_pow(cosang, f24(arg(CMD_SPOTEXP0 + l))) : 0.0f;
            }
        }
        float la[3], ld[3], ls[3];
        rgb_of(arg(CMD_LAC0 + 3 * l), la);
        rgb_of(arg(CMD_LAC0 + 3 * l + 1), ld);
        rgb_of(arg(CMD_LAC0 + 3 * l + 2), ls);
        float ndl = wn[0] * L[0] + wn[1] * L[1] + wn[2] * L[2];
        float df = kind == 2 ? light_pow(ndl, spow) : (ndl > 0.0f ? ndl : 0.0f);
        for (int i = 0; i < 3; i++)
            c[i] += (la[i] * amb[i] + ld[i] * dif[i] * df) * att;
        if (kind == 1 && ndl >= 0.0f) {
            float H[3] = {L[0], L[1], L[2] + 1.0f};
            float hl = sqrtf(H[0] * H[0] + H[1] * H[1] + H[2] * H[2]);
            float ndh = hl > 0.0f ? (wn[0] * H[0] + wn[1] * H[1] + wn[2] * H[2]) / hl : 0.0f;
            float sf = light_pow(ndh, spow);
            for (int i = 0; i < 3; i++)
                sp[i] += ls[i] * spe[i] * sf * att;
        }
    }
    bool separate = arg(CMD_LMODE) & 1;
    for (int i = 0; i < 3; i++) {
        if (separate) {
            v->c[i] = clamp01(c[i]) * 255.0f;
            v->s[i] = clamp01(sp[i]) * 255.0f;
        } else {
            v->c[i] = clamp01(c[i] + sp[i]) * 255.0f;
        }
    }
    v->c[3] = clamp01(amb_a * (float)(g_ge.reg[CMD_ALA] & 255) / 255.0f) * 255.0f;
}

static void decode_vertex(const VFmt *f, const uint8_t *p, Vtx *v, Clip *clip)
{
    memset(v, 0, sizeof *v);
    if (f->tc) {
        v->u = comp(p + f->tc_off, f->tc, 0, !f->through, false);
        v->v = comp(p + f->tc_off, f->tc, 1, !f->through, false);
    }
    uint32_t col;
    if (f->col) {
        const uint8_t *q = p + f->col_off;
        col = f->col == 7 ? *(const uint32_t *)q : decode16(*(const uint16_t *)q, f->col - 4);
    } else {
        col = arg(CMD_AMC) | (g_ge.reg[CMD_AMA] & 255) << 24;
    }
    for (int i = 0; i < 4; i++)
        v->c[i] = (float)((col >> (i * 8)) & 255);
    v->fog = 1.0f;
    float pos[3];
    for (int i = 0; i < 3; i++)
        pos[i] = comp(p + f->pos_off, f->pos, i, !f->through, true);
    if (f->through) {
        v->x = pos[0];
        v->y = pos[1];
        v->z = f->pos == 3 ? pos[2] : (float)((const uint16_t *)(p + f->pos_off))[2];
        v->w = 1;
        return;
    }
    float wp[3], vp[3];
    mul43(g_ge.world, pos, wp);
    mul43(g_ge.view, wp, vp);
    if (g_ge.reg[CMD_LTE] & 1) {
        float n[3] = {0, 0, 0};
        if (f->nrm)
            for (int i = 0; i < 3; i++)
                n[i] = comp(p + f->nrm_off, f->nrm, i, true, true);
        light_vertex(col, wp, n, v);
    }
    if (g_ge.reg[CMD_FGE] & 1) {
        float f = (vp[2] + f24(arg(CMD_FOG1))) * f24(arg(CMD_FOG2));
        v->fog = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    }
    const float *m = g_ge.proj;
    clip->x = m[0] * vp[0] + m[4] * vp[1] + m[8] * vp[2] + m[12];
    clip->y = m[1] * vp[0] + m[5] * vp[1] + m[9] * vp[2] + m[13];
    clip->z = m[2] * vp[0] + m[6] * vp[1] + m[10] * vp[2] + m[14];
    clip->w = m[3] * vp[0] + m[7] * vp[1] + m[11] * vp[2] + m[15];
    /* Texture coordinates: scale and offset, still normalised. */
    v->u = v->u * f24(arg(CMD_SU)) + f24(arg(CMD_TU));
    v->v = v->v * f24(arg(CMD_SV)) + f24(arg(CMD_TV));
}

static void project(Vtx *v, const Clip *c)
{
    float iw = 1.0f / c->w;
    v->x = c->x * iw * f24(arg(CMD_SX)) + f24(arg(CMD_TX)) - (arg(CMD_OFFSETX) & 0xFFFF) / 16.0f;
    v->y = c->y * iw * f24(arg(CMD_SY)) + f24(arg(CMD_TY)) - (arg(CMD_OFFSETY) & 0xFFFF) / 16.0f;
    v->z = c->z * iw * f24(arg(CMD_SZ)) + f24(arg(CMD_TZ));
    v->w = c->w;
}

/* ---- pixels ---- */

/* One primitive's drawing state, decoded from the registers once (target()). The
 * per-pixel code below does the same arithmetic as reading the registers each time,
 * in the same order, so it draws the same pixels. */
typedef struct Target {
    uint8_t *fb;
    int fbw, psm;
    uint16_t *zb;
    int zbw;
    int x0, y0, x1, y1;     /* scissor, inclusive */
    int bx0, by0, bx1, by1; /* the scissor within the buffer */
    bool clear;
    uint32_t cmode;
    uint32_t clear_keep;    /* clear mode: the bits kept */
    bool clear_z;
    bool tex, through;
    Tex tx;
    int tfunc;              /* texture function */
    bool trgba, tdbl;
    uint32_t tenv;
    bool ate;               /* alpha test */
    int at_func;
    uint32_t at_ref, at_mask;
    bool ste, ste_test;     /* stencil: enabled, and tested (not in 565) */
    int st_func, sop_fail, sop_zfail, sop_zpass;
    uint32_t st_ref, st_mask;
    bool ztest, zwrite;
    int z_func;
    bool abe, blend_std;    /* blending; the usual src alpha / 1 - src alpha */
    int sf, df, op;
    uint32_t sfix, dfix;
    uint32_t keep;          /* bits a write keeps (pixel masks, stencil) */
    bool dither;            /* the PSP's 4x4 dithering into a 16-bit buffer */
    int8_t dmat[16];        /* its matrix (DITH1-4), [y & 3][x & 3], -8..7 */
    int aniso;              /* anisotropic filtering's most samples (1 = off) */
    int qslot;              /* 0 the VRAM buffer, 1 its high-resolution shadow (queue_target) */
    const struct Target *hi; /* do_prim's: the shadow drawn alongside, or NULL */
    const GpuState *gpu;    /* do_prim's: the GPU renderer draws it too (gpu.c), or NULL */
    bool gpu_only;          /* do_prim's: GPU-only buffer, the software raster skips it */
    bool fog;               /* fog on a transformed primitive */
    bool spec;              /* lit with the separate specular colour (LMODE 1) */
    uint32_t fog_color;
    bool cull, cull_ccw;    /* back-face culling (BCE), and which winding is culled (FFACE) */
    float tsu, tsv;         /* level 0's size, for normalised texture coordinates */
    uint32_t *pixels;       /* where the drawn pixels are counted (--perf) */
} Target;

static HOT bool compare(int func, uint32_t a, uint32_t b)
{
    switch (func) {
    case 0: return false;
    case 1: return true;
    case 2: return a == b;
    case 3: return a != b;
    case 4: return a < b;
    case 5: return a <= b;
    case 6: return a > b;
    default: return a >= b;
    }
}

static inline uint32_t read_fb(const Target *t, int x, int y)
{
    if (t->psm == 3)
        return ((uint32_t *)t->fb)[y * t->fbw + x];
    return decode16(((uint16_t *)t->fb)[y * t->fbw + x], t->psm);
}

static inline void write_fb(const Target *t, int x, int y, uint32_t c, uint32_t keep_mask)
{
    if (t->psm == 3) {
        uint32_t *p = &((uint32_t *)t->fb)[y * t->fbw + x];
        *p = (*p & keep_mask) | (c & ~keep_mask);
    } else {
        uint16_t *p = &((uint16_t *)t->fb)[y * t->fbw + x];
        uint16_t n = encode16(c, t->psm);
        uint16_t keep = encode16(keep_mask, t->psm);
        if (t->psm == 1)
            keep = (uint16_t)((keep & 0x7FFF) | ((keep_mask >> 24) ? 0x8000 : 0));
        *p = (uint16_t)((*p & keep) | (n & ~keep));
    }
}

static HOT uint32_t blend_factor(int sel, uint32_t src, uint32_t dst, uint32_t fix, int ch, bool is_src)
{
    uint32_t sa = src >> 24, da = dst >> 24;
    uint32_t other = is_src ? (dst >> ch) & 255 : (src >> ch) & 255;
    switch (sel) {
    case 0: return other;
    case 1: return 255 - other;
    case 2: return sa;
    case 3: return 255 - sa;
    case 4: return da;
    case 5: return 255 - da;
    case 6: return sa * 2 > 255 ? 255 : sa * 2;
    case 7: return sa * 2 > 255 ? 0 : 255 - sa * 2;
    case 8: return da * 2 > 255 ? 255 : da * 2;
    case 9: return da * 2 > 255 ? 0 : 255 - da * 2;
    default: return (fix >> ch) & 255;
    }
}

#ifdef __SSE2__
/* x / 255 for 0 <= x <= 65025, in 16-bit lanes: (x + 1 + (x >> 8)) >> 8 is exact there. */
static inline __m128i div255_epu16(__m128i x)
{
    return _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(x, _mm_set1_epi16(1)), _mm_srli_epi16(x, 8)), 8);
}

static inline __m128i unpack4(uint32_t c)
{
    return _mm_unpacklo_epi8(_mm_cvtsi32_si128((int)c), _mm_setzero_si128());
}

static inline uint32_t pack4(__m128i v)
{
    return (uint32_t)_mm_cvtsi128_si32(_mm_packus_epi16(v, v));
}
#endif

static inline uint32_t blend(const Target *t, uint32_t src, uint32_t dst)
{
    if (t->blend_std) {
        /* (s * sa + d * (255 - sa)) / 255: at most 65025, so 16-bit lanes are exact. */
        uint32_t sa = src >> 24;
#ifdef __SSE2__
        __m128i m = _mm_add_epi16(_mm_mullo_epi16(unpack4(src), _mm_set1_epi16((short)sa)),
                                  _mm_mullo_epi16(unpack4(dst), _mm_set1_epi16((short)(255 - sa))));
        return (pack4(div255_epu16(m)) & 0x00FFFFFFu) | (src & 0xFF000000u);
#else
        uint32_t out = src & 0xFF000000u;
        for (int ch = 0; ch < 24; ch += 8)
            out |= (((src >> ch) & 255) * sa + ((dst >> ch) & 255) * (255 - sa)) / 255 << ch;
        return out;
#endif
    }
    uint32_t out = src & 0xFF000000u;
    for (int ch = 0; ch < 24; ch += 8) {
        int s = (src >> ch) & 255, d = (dst >> ch) & 255;
        int fs = (int)blend_factor(t->sf, src, dst, t->sfix, ch, true);
        int fd = (int)blend_factor(t->df, src, dst, t->dfix, ch, false);
        int r;
        switch (t->op) {
        case 0: r = (s * fs + d * fd) / 255; break;
        case 1: r = (s * fs - d * fd) / 255; break;
        case 2: r = (d * fd - s * fs) / 255; break;
        case 3: r = s < d ? s : d; break;
        case 4: r = s > d ? s : d; break;
        default: r = s > d ? s - d : d - s; break;
        }
        r = r < 0 ? 0 : r > 255 ? 255 : r;
        out |= (uint32_t)r << ch;
    }
    return out;
}

static inline uint32_t tex_function(const Target *tg, uint32_t prim, uint32_t tex)
{
    int func = tg->tfunc;
    bool rgba = tg->trgba, dbl = tg->tdbl;
#ifdef __SSE2__
    if (func == 0 && !dbl) {
        /* Modulate: p * t / 255 in every channel (alpha only with RGBA). */
        uint32_t m = pack4(div255_epu16(_mm_mullo_epi16(unpack4(prim), unpack4(tex))));
        return rgba ? m : (m & 0x00FFFFFFu) | (prim & 0xFF000000u);
    }
#endif
    uint32_t env = tg->tenv;
    uint32_t out = 0;
    for (int ch = 0; ch < 32; ch += 8) {
        int p = (prim >> ch) & 255, t = (tex >> ch) & 255, e = (env >> ch) & 255;
        int r;
        bool alpha = ch == 24;
        if (alpha) {
            if (!rgba) r = p;
            else if (func == 1 || func == 3) r = func == 1 ? p : t;
            else r = p * t / 255;
        } else {
            int ta = tex >> 24;
            switch (func) {
            case 0: r = p * t / 255; break;
            case 1: r = rgba ? (t * ta + p * (255 - ta)) / 255 : t; break;
            case 2: r = (p * (255 - t) + e * t) / 255; break;
            case 3: r = t; break;
            default: r = p + t; break;
            }
            if (dbl) r *= 2;
        }
        out |= (uint32_t)(r > 255 ? 255 : r) << ch;
    }
    return out;
}

static void stencil_op(const Target *t, int x, int y, int op)
{
    if (t->psm == 0)
        return;
    uint32_t dst = read_fb(t, x, y);
    uint32_t s = dst >> 24, n;
    switch (op) {
    case 0: return; /* keep */
    case 1: n = 0; break;
    case 2: n = t->st_ref; break;
    case 3: n = ~s & 255; break;
    case 4: n = s < 255 ? s + 1 : 255; break;
    default: n = s ? s - 1 : 0; break;
    }
    write_fb(t, x, y, (dst & 0xFFFFFF) | n << 24, 0x00FFFFFF);
}

static inline uint32_t fog_mix(const Target *t, uint32_t c, float f)
{
    if (f >= 1.0f)
        return c;
    int k = (int)(f * 256.0f + 0.5f);
    uint32_t out = c & 0xFF000000u;
    for (int ch = 0; ch < 24; ch += 8) {
        int a = (c >> ch) & 255, b = (t->fog_color >> ch) & 255;
        out |= (uint32_t)((a * k + b * (256 - k)) >> 8) << ch;
    }
    return out;
}

/* The depth test of plot(), done before the pixel's colour and texture are worked
 * out. Without stencil operations a pixel that fails it changes nothing, whichever
 * of the alpha test and the depth test would have dropped it first, so the result
 * is the same and the texture isn't sampled for hidden pixels. */
static inline bool z_rejects(const Target *t, int x, int y, float z)
{
    int zi = (int)(z + 0.5f);
    zi = zi < 0 ? 0 : zi > 65535 ? 65535 : zi;
    return !compare(t->z_func, (uint32_t)zi, t->zb[y * t->zbw + x]);
}

/* The separate specular colour added to a textured colour, each channel to 255. */
static inline uint32_t add_spec(uint32_t c, uint32_t s)
{
    uint32_t out = c & 0xFF000000u;
    for (int ch = 0; ch < 24; ch += 8) {
        uint32_t a = ((c >> ch) & 255) + ((s >> ch) & 255);
        out |= (a > 255 ? 255 : a) << ch;
    }
    return out;
}

/* The PSP adds the dither matrix's value for the pixel to R, G and B before the colour
 * is cut to the buffer's 4-6 bits (the hardware's DTE; PPSSPP does the same). */
static inline uint32_t dither_px(const Target *t, int x, int y, uint32_t c)
{
    int d = t->dmat[(y & 3) * 4 + (x & 3)];
    uint32_t out = c & 0xFF000000u;
    for (int ch = 0; ch < 24; ch += 8) {
        int v = (int)((c >> ch) & 255) + d;
        out |= (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v) << ch;
    }
    return out;
}

/* `texel`, when given, is the texture's colour already sampled (anisotropic filtering). */
static inline void plot_tx(const Target *t, int x, int y, float z, uint32_t color, const uint32_t *texel, float u,
                           float v, float lod, float fog, uint32_t spec)
{
    if (x < t->bx0 || x > t->bx1 || y < t->by0 || y > t->by1)
        return;
    (*t->pixels)++;
    if (t->clear) {
        int zi = (int)(z + 0.5f);
        zi = zi < 0 ? 0 : zi > 65535 ? 65535 : zi;
        if (t->clear_keep != 0xFFFFFFFFu)
            write_fb(t, x, y, color, t->clear_keep);
        if (t->clear_z)
            t->zb[y * t->zbw + x] = (uint16_t)zi;
        return;
    }
    if (t->tex)
        color = tex_function(t, color, texel ? *texel : sample(&t->tx, u, v, lod));
    if (spec)
        color = add_spec(color, spec);
    if (t->fog)
        color = fog_mix(t, color, fog);
    if (t->ate && !compare(t->at_func, (color >> 24) & t->at_mask, t->at_ref & t->at_mask))
        return;
    if (t->ste_test) {
        uint32_t s = read_fb(t, x, y) >> 24;
        if (!compare(t->st_func, t->st_ref & t->st_mask, s & t->st_mask)) {
            stencil_op(t, x, y, t->sop_fail);
            return;
        }
    }
    int zi = 0;
    if (t->ztest) {
        zi = (int)(z + 0.5f);
        zi = zi < 0 ? 0 : zi > 65535 ? 65535 : zi;
        if (!compare(t->z_func, (uint32_t)zi, t->zb[y * t->zbw + x])) {
            if (t->ste)
                stencil_op(t, x, y, t->sop_zfail);
            return;
        }
    }
    if (t->ste)
        stencil_op(t, x, y, t->sop_zpass);
    if (t->abe)
        color = blend(t, color, read_fb(t, x, y));
    if (t->dither)
        color = dither_px(t, x, y, color);
    write_fb(t, x, y, color, t->keep);
    if (t->zwrite)
        t->zb[y * t->zbw + x] = (uint16_t)zi;
}

static inline void plot(const Target *t, int x, int y, float z, uint32_t color, float u, float v, float lod,
                        float fog, uint32_t spec)
{
    plot_tx(t, x, y, z, color, NULL, u, v, lod, fog, spec);
}

static uint32_t pack(const float c[4])
{
    uint32_t out = 0;
    for (int i = 0; i < 4; i++) {
        float v = c[i] < 0 ? 0 : c[i] > 255 ? 255 : c[i];
        out |= (uint32_t)(v + 0.5f) << (i * 8);
    }
    return out;
}

static bool target(Target *t, bool through)
{
    memset(t, 0, sizeof *t);
    t->fb = g_vram + (arg(CMD_FBP) & (PSP_EDRAM_SIZE - 1));
    t->fbw = g_ge.reg[CMD_FBW] & 0x7FF;
    t->psm = arg(CMD_FPF) & 3;
    t->zb = (uint16_t *)(g_vram + (arg(CMD_ZBP) & (PSP_EDRAM_SIZE - 1)));
    t->zbw = g_ge.reg[CMD_ZBW] & 0x7FF;
    if (!t->zbw)
        t->zb = NULL;
    t->x0 = arg(CMD_SCISSOR1) & 0x3FF;
    t->y0 = (arg(CMD_SCISSOR1) >> 10) & 0x3FF;
    t->x1 = arg(CMD_SCISSOR2) & 0x3FF;
    t->y1 = (arg(CMD_SCISSOR2) >> 10) & 0x3FF;
    t->bx0 = t->x0 > 0 ? t->x0 : 0;
    t->by0 = t->y0 > 0 ? t->y0 : 0;
    t->bx1 = t->x1 < t->fbw - 1 ? t->x1 : t->fbw - 1;
    t->by1 = t->y1 < 1023 ? t->y1 : 1023;
    t->clear = g_ge.reg[CMD_CMODE] & 1;
    t->cmode = arg(CMD_CMODE);
    t->clear_keep = 0xFFFFFFFFu;
    if (t->cmode & 0x100) t->clear_keep &= 0xFF000000u;
    if (t->cmode & 0x200) t->clear_keep &= 0x00FFFFFFu;
    t->clear_z = (t->cmode & 0x400) && t->zb;
    t->tex = (g_ge.reg[CMD_TME] & 1) && !t->clear;
    t->through = through;
    if (t->tex && (arg(CMD_TMAP) & 3) != 0)
        unsupported("texture projection/environment mapping");
    if (t->tex) {
        tex_setup(&t->tx);
        uint32_t f = arg(CMD_TFUNC);
        t->tfunc = f & 7;
        t->trgba = (f >> 8) & 1;
        t->tdbl = (f >> 16) & 1;
        t->tenv = arg(CMD_TEC);
    }
    uint32_t at = arg(CMD_ATST);
    t->ate = g_ge.reg[CMD_ATE] & 1;
    t->at_func = at & 7;
    t->at_ref = (at >> 8) & 255;
    t->at_mask = (at >> 16) & 255;
    uint32_t st = arg(CMD_STST), sop = arg(CMD_SOP);
    t->ste = g_ge.reg[CMD_STE] & 1;
    t->ste_test = t->ste && t->psm != 0;
    t->st_func = st & 7;
    t->st_ref = (st >> 8) & 255;
    t->st_mask = (st >> 16) & 255;
    t->sop_fail = sop & 7;
    t->sop_zfail = (sop >> 8) & 7;
    t->sop_zpass = (sop >> 16) & 7;
    t->ztest = (g_ge.reg[CMD_ZTE] & 1) && t->zb;
    t->zwrite = t->ztest && !(g_ge.reg[CMD_ZMSK] & 1);
    t->z_func = arg(CMD_ZTST) & 7;
    uint32_t a = arg(CMD_ALPHA);
    t->abe = g_ge.reg[CMD_ABE] & 1;
    t->sf = a & 15;
    t->df = (a >> 4) & 15;
    t->op = (a >> 8) & 15;
    t->sfix = arg(CMD_SFIX);
    t->dfix = arg(CMD_DFIX);
    t->blend_std = t->sf == 2 && t->df == 3 && t->op == 0;
    t->fog = (g_ge.reg[CMD_FGE] & 1) && !through && !t->clear;
    t->spec = (g_ge.reg[CMD_LTE] & 1) && (arg(CMD_LMODE) & 1) && !through && !t->clear;
    t->fog_color = arg(CMD_FC);
    t->keep = arg(CMD_PMSKC) | (g_ge.reg[CMD_PMSKA] & 255) << 24;
    t->aniso = SDL_GetAtomicInt(&g_enh_aniso);
    t->dither = (g_ge.reg[CMD_DTE] & 1) && t->psm != 3 && !t->clear && !SDL_GetAtomicInt(&g_enh_no_dither);
    if (t->dither) {
        for (int row = 0; row < 4; row++) {
            uint32_t m = arg(0xE2 + row); /* DITH1-4: four signed 4-bit values a row */
            for (int col = 0; col < 4; col++)
                t->dmat[row * 4 + col] = (int8_t)((int)((m >> (col * 4)) & 15) << 28 >> 28);
        }
        if (!SDL_SetAtomicInt(&g_dither_seen, 1))
            SDL_Log("[ge] the game draws with dithering on (a 16-bit buffer): the PSP's dither applied");
    }
    t->cull = (g_ge.reg[CMD_BCE] & 1) && !through && !t->clear;
    t->cull_ccw = (g_ge.reg[CMD_FFACE] & 1) != 0;
    t->tsu = (float)(1 << (arg(CMD_TSIZE0) & 15));
    t->tsv = (float)(1 << ((arg(CMD_TSIZE0) >> 8) & 15));
    t->pixels = &g_ge.pixels;
    if (t->ste)
        t->keep |= 0xFF000000u; /* alpha holds the stencil, already written */
    return t->fbw > 0;
}

/* Texel coordinates for a vertex: through mode gives texels already. */
static void texcoords(const Target *t, const Vtx *v, float *u, float *vv)
{
    if (t->through) {
        *u = v->u;
        *vv = v->v;
    } else {
        *u = v->u * t->tsu;
        *vv = v->v * t->tsv;
    }
}

/* draw_sprite's quarter-turned case: u = ua..ub from ya to yb, v = va..vb from xa to xb
 * (the corners as the first vertex gives them, before sorting). */
static void draw_sprite_turned(const Target *t, const Vtx *a, const Vtx *b, float xa, float ya, float xb, float yb,
                               float ua, float va, float ub, float vb)
{
    (void)a;
    float du = yb != ya ? (ub - ua) / (yb - ya) : 0, dv = xb != xa ? (vb - va) / (xb - xa) : 0;
    float lx = xa < xb ? xa : xb, hx = xa < xb ? xb : xa, ly = ya < yb ? ya : yb, hy = ya < yb ? yb : ya;
    int x0 = (int)ceilf(lx - 0.5f), x1 = (int)ceilf(hx - 0.5f);
    int y0 = (int)ceilf(ly - 0.5f), y1 = (int)ceilf(hy - 0.5f);
    uint32_t color = pack(b->c);
    float lod = fabsf(du) < 1.0f && fabsf(dv) < 1.0f ? -1.0f : lod_of(&t->tx, fmaxf(fabsf(du), fabsf(dv)));
    int ys = y0 < t->by0 ? t->by0 : y0, ye = y1 - 1 < t->by1 ? y1 - 1 : t->by1;
    int xs = x0 < t->bx0 ? t->bx0 : x0, xe = x1 - 1 < t->bx1 ? x1 - 1 : t->bx1;
    for (int y = ys; y <= ye; y++) {
        float u = ua + (y + 0.5f - ya) * du;
        for (int x = xs; x <= xe; x++)
            plot(t, x, y, b->z, color, u, va + (x + 0.5f - xa) * dv, lod, b->fog, 0);
    }
}

static void draw_sprite(const Target *t, const Vtx *a, const Vtx *b)
{
    float xa = a->x, xb = b->x, ya = a->y, yb = b->y;
    float ua, va, ub, vb;
    texcoords(t, a, &ua, &va);
    texcoords(t, b, &ub, &vb);
    /* A sprite whose vertices are swapped on one axis only (sceGuSprite's corner 1 or
     * 3) is turned a quarter, not mirrored: the hardware takes u down the sprite and v
     * across it (PPSSPP: RotateUV, SoftwareTransformCommon.cpp). From the first
     * vertex: v runs with x, u with y. */
    if ((xa < xb && ya > yb) || (xa > xb && ya < yb)) {
        draw_sprite_turned(t, a, b, xa, ya, xb, yb, ua, va, ub, vb);
        return;
    }
    if (xa > xb) { float s = xa; xa = xb; xb = s; s = ua; ua = ub; ub = s; }
    if (ya > yb) { float s = ya; ya = yb; yb = s; s = va; va = vb; vb = s; }
    int x0 = (int)ceilf(xa - 0.5f), x1 = (int)ceilf(xb - 0.5f);
    int y0 = (int)ceilf(ya - 0.5f), y1 = (int)ceilf(yb - 0.5f);
    uint32_t color = pack(b->c);
    float du = xb > xa ? (ub - ua) / (xb - xa) : 0, dv = yb > ya ? (vb - va) / (yb - ya) : 0;
    float lod = fabsf(du) < 1.0f && fabsf(dv) < 1.0f ? -1.0f : lod_of(&t->tx, fmaxf(fabsf(du), fabsf(dv)));
    /* Only the pixels plot() would keep: the scissor within the buffer. */
    int ys = y0 < t->by0 ? t->by0 : y0, ye = y1 - 1 < t->by1 ? y1 - 1 : t->by1;
    int xs = x0 < t->bx0 ? t->bx0 : x0, xe = x1 - 1 < t->bx1 ? x1 - 1 : t->bx1;
    if (t->clear) {
        /* What plot() does in clear mode, a row at a time. */
        if (xs > xe || ys > ye)
            return;
        int zi = (int)(b->z + 0.5f);
        zi = zi < 0 ? 0 : zi > 65535 ? 65535 : zi;
        uint32_t keep = t->clear_keep;
        uint16_t n16 = 0, keep16 = 0;
        if (t->psm != 3) {
            n16 = encode16(color, t->psm);
            keep16 = encode16(keep, t->psm);
            if (t->psm == 1)
                keep16 = (uint16_t)((keep16 & 0x7FFF) | ((keep >> 24) ? 0x8000 : 0));
        }
        for (int y = ys; y <= ye; y++) {
            if (keep != 0xFFFFFFFFu) {
                if (t->psm == 3) {
                    uint32_t *p = (uint32_t *)t->fb + (size_t)y * t->fbw;
                    if (keep == 0)
                        for (int x = xs; x <= xe; x++) p[x] = color;
                    else
                        for (int x = xs; x <= xe; x++) p[x] = (p[x] & keep) | (color & ~keep);
                } else {
                    uint16_t *p = (uint16_t *)t->fb + (size_t)y * t->fbw;
                    for (int x = xs; x <= xe; x++) p[x] = (uint16_t)((p[x] & keep16) | (n16 & ~keep16));
                }
            }
            if (t->clear_z) {
                uint16_t *z = t->zb + (size_t)y * t->zbw;
                for (int x = xs; x <= xe; x++) z[x] = (uint16_t)zi;
            }
        }
        *t->pixels += (uint32_t)((xe - xs + 1) * (ye - ys + 1));
        return;
    }
    for (int y = ys; y <= ye; y++) {
        float v = va + (y + 0.5f - ya) * dv;
        for (int x = xs; x <= xe; x++)
            plot(t, x, y, b->z, color, ua + (x + 0.5f - xa) * du, v, lod, b->fog, 0);
    }
}

static float edge(const Vtx *a, const Vtx *b, float x, float y)
{
    return (b->x - a->x) * (y - a->y) - (b->y - a->y) * (x - a->x);
}

/* One row of a triangle: the edge functions' parts that only depend on the row. */
typedef struct TriRow {
    float py, a12, a20; /* (v2 - v1).x * (py - v1.y), (v0 - v2).x * (py - v2.y) */
} TriRow;

typedef struct Tri {
    const Vtx *v0, *v1, *v2;
    float area;
} Tri;

/* edge(v1, v2, px, py) and edge(v2, v0, px, py), with the row's parts precomputed:
 * the same operations in the same order. */
static inline float e12(const Tri *r, const TriRow *w, float px)
{
    return w->a12 - (r->v2->y - r->v1->y) * (px - r->v1->x);
}

static inline float e20(const Tri *r, const TriRow *w, float px)
{
    return w->a20 - (r->v0->y - r->v2->y) * (px - r->v2->x);
}

/* The coverage test of draw_triangle for pixel x of the row. */
static inline bool covered(const Tri *r, const TriRow *w, int x, float *pw0, float *pw1, float *pw2)
{
    float px = x + 0.5f;
    float w0 = e12(r, w, px) / r->area, w1 = e20(r, w, px) / r->area;
    float w2 = 1 - w0 - w1;
    if (w0 < 0 || w1 < 0 || w2 < 0)
        return false;
    /* Shared edges: only draw pixels exactly on an edge for one side. */
    if ((w0 == 0 && e12(r, w, px + 1) / r->area < 0) || (w1 == 0 && e20(r, w, px + 1) / r->area < 0) ||
        (w2 == 0 && edge(r->v0, r->v1, px + 1, w->py) / r->area < 0))
        return false;
    *pw0 = w0;
    *pw1 = w1;
    *pw2 = w2;
    return true;
}

/* Where along the row the edge from a to b is on the inside (s: the sign of the
 * area), narrowing [lo, hi]; false when no pixel centre can be. Approximate: the
 * caller widens it and tests every pixel exactly. */
static bool edge_span(const Vtx *a, const Vtx *b, float py, float s, bool exact, float *lo, float *hi)
{
    float k = (b->x - a->x) * (py - a->y) * s, d = (b->y - a->y) * s;
    /* inside: k - d * (px - a.x) >= 0. With d 0 the edge function is exactly k for
     * w0 and w1; w2 is 1 - w0 - w1, which can round the other way, so it never rules
     * a row out. */
    if (d == 0)
        return k >= 0 || !exact;
    float x = a->x + k / d;
    if (!isfinite(x))
        return true;
    if (d > 0) {
        if (x < *hi) *hi = x;
    } else if (x > *lo) {
        *lo = x;
    }
    return true;
}

static void draw_triangle(const Target *t, const Vtx *v0, const Vtx *v1, const Vtx *v2, bool gouraud)
{
    float area = edge(v0, v1, v2->x, v2->y);
    if (area == 0)
        return;
    if (t->cull) {
        /* Front faces are counter-clockwise on screen when FFACE is 0. */
        bool ccw = area < 0;
        if (ccw == t->cull_ccw)
            return;
    }
    float minx = fminf(v0->x, fminf(v1->x, v2->x)), maxx = fmaxf(v0->x, fmaxf(v1->x, v2->x));
    float miny = fminf(v0->y, fminf(v1->y, v2->y)), maxy = fmaxf(v0->y, fmaxf(v1->y, v2->y));
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    if (x0 < t->x0) x0 = t->x0;
    if (y0 < t->y0) y0 = t->y0;
    if (x1 > t->x1) x1 = t->x1;
    if (y1 > t->y1) y1 = t->y1;
    /* plot() drops pixels outside the buffer, so they needn't be visited. */
    if (x0 < t->bx0) x0 = t->bx0;
    if (y0 < t->by0) y0 = t->by0;
    if (x1 > t->bx1) x1 = t->bx1;
    if (y1 > t->by1) y1 = t->by1;
    float uv[3][2] = {{0}};
    if (t->tex) {
        texcoords(t, v0, &uv[0][0], &uv[0][1]);
        texcoords(t, v1, &uv[1][0], &uv[1][1]);
        texcoords(t, v2, &uv[2][0], &uv[2][1]);
    }
    /* Perspective-correct texture coordinates outside through mode. */
    float iw[3] = {1, 1, 1};
    if (!t->through) {
        iw[0] = 1 / v0->w;
        iw[1] = 1 / v1->w;
        iw[2] = 1 / v2->w;
    }
    bool need_z = t->clear ? t->clear_z : t->ztest;
    bool early_z = !t->clear && t->ztest && !t->ste;
    uint32_t flat = pack(v2->c);
    uint32_t flat_spec = 0;
    if (t->spec) {
        float sc[4] = {v2->s[0], v2->s[1], v2->s[2], 0};
        flat_spec = pack(sc) & 0xFFFFFF;
    }
    Tri r = {v0, v1, v2, area};
    /* For the mipmap level: how the weights change a pixel across and down, and from
     * that the texel step at each pixel (the quotient rule on u = U / Q). */
    bool lod_px = t->tex && t->tx.mip && t->tx.lod_mode != 1;
    float dwx[3] = {0, 0, 0}, dwy[3] = {0, 0, 0}, dUx = 0, dUy = 0, dVx = 0, dVy = 0, dQx = 0, dQy = 0;
    if (lod_px) {
        const Vtx *vv[3] = {v0, v1, v2};
        for (int i = 0; i < 3; i++) {
            const Vtx *a = vv[(i + 1) % 3], *b = vv[(i + 2) % 3];
            dwx[i] = (edge(a, b, 1.0f, 0.0f) - edge(a, b, 0.0f, 0.0f)) / area;
            dwy[i] = (edge(a, b, 0.0f, 1.0f) - edge(a, b, 0.0f, 0.0f)) / area;
            dUx += dwx[i] * uv[i][0] * iw[i];
            dUy += dwy[i] * uv[i][0] * iw[i];
            dVx += dwx[i] * uv[i][1] * iw[i];
            dVy += dwy[i] * uv[i][1] * iw[i];
            dQx += dwx[i] * iw[i];
            dQy += dwy[i] * iw[i];
        }
    }
    float s = area > 0 ? 1.0f : -1.0f;
    /* Far outside the screen the edge functions lose precision: test the whole row. */
    float big = fmaxf(fmaxf(fabsf(minx), fabsf(maxx)), fmaxf(fabsf(miny), fabsf(maxy)));
    bool estimate = big < 16384.0f;
    for (int y = y0; y <= y1; y++) {
        TriRow w;
        w.py = y + 0.5f;
        w.a12 = (v2->x - v1->x) * (w.py - v1->y);
        w.a20 = (v0->x - v2->x) * (w.py - v2->y);
        /* An estimate of the covered span, widened, then grown while the exact test
         * still passes at either end. */
        float lo = -1e30f, hi = 1e30f;
        if (estimate && (!edge_span(v1, v2, w.py, s, true, &lo, &hi) || !edge_span(v2, v0, w.py, s, true, &lo, &hi) ||
                         !edge_span(v0, v1, w.py, s, false, &lo, &hi)))
            lo = 1e30f, hi = -1e30f;
        int xs = x0, xe = x1;
        if (lo > -1e29f && lo - 2.5f > (float)x0) xs = (int)(lo - 2.5f);
        if (hi < 1e29f && hi + 2.5f < (float)x1) xe = (int)(hi + 2.5f);
        float d0, d1, d2;
        if (lo > hi + 4.0f) {
            xs = x0;
            xe = x0 - 1; /* clearly empty */
        } else {
            while (xs > x0 && covered(&r, &w, xs - 1, &d0, &d1, &d2))
                xs--;
            while (xe < x1 && covered(&r, &w, xe + 1, &d0, &d1, &d2))
                xe++;
        }
        for (int x = xs; x <= xe; x++) {
            float w0, w1, w2;
            if (!covered(&r, &w, x, &w0, &w1, &w2))
                continue;
            float z = need_z ? w0 * v0->z + w1 * v1->z + w2 * v2->z : 0;
            if (early_z && z_rejects(t, x, y, z)) {
                (*t->pixels)++;
                continue;
            }
            uint32_t color = flat;
            if (gouraud) {
                float c[4];
                for (int i = 0; i < 4; i++)
                    c[i] = w0 * v0->c[i] + w1 * v1->c[i] + w2 * v2->c[i];
                color = pack(c);
            }
            float u = 0, v = 0, lod = -1.0f;
            uint32_t texel, *tx = NULL;
            if (t->tex) {
                float q = w0 * iw[0] + w1 * iw[1] + w2 * iw[2];
                u = (w0 * uv[0][0] * iw[0] + w1 * uv[1][0] * iw[1] + w2 * uv[2][0] * iw[2]) / q;
                v = (w0 * uv[0][1] * iw[0] + w1 * uv[1][1] * iw[1] + w2 * uv[2][1] * iw[2]) / q;
                if (lod_px && t->aniso > 1) {
                    /* Anisotropic filtering (the settings menu): the pixel's footprint
                     * in the texture is long along one axis and short along the other.
                     * Take up to `aniso` samples spread along the long axis, each from
                     * the level the short axis asks for, so slanted ground stays sharp
                     * instead of taking the blurry level of the long axis. */
                    float ux = (dUx - u * dQx) / q, vx = (dVx - v * dQx) / q;
                    float uy = (dUy - u * dQy) / q, vy = (dVy - v * dQy) / q;
                    float lx = sqrtf(ux * ux + vx * vx), ly = sqrtf(uy * uy + vy * vy);
                    float major = lx >= ly ? lx : ly, minor = lx >= ly ? ly : lx;
                    float au = lx >= ly ? ux : uy, av = lx >= ly ? vx : vy;
                    int n = minor > 0.0f ? (int)ceilf(major / minor) : t->aniso;
                    n = n < 1 ? 1 : n > t->aniso ? t->aniso : n;
                    lod = lod_of(&t->tx, major / (float)n);
                    if (n > 1) {
                        float acc[4] = {0, 0, 0, 0};
                        for (int i = 0; i < n; i++) {
                            float o = ((float)i + 0.5f) / (float)n - 0.5f;
                            uint32_t c = sample(&t->tx, u + au * o, v + av * o, lod);
                            for (int ch = 0; ch < 4; ch++)
                                acc[ch] += (float)((c >> (ch * 8)) & 255);
                        }
                        texel = 0;
                        for (int ch = 0; ch < 4; ch++)
                            texel |= (uint32_t)(acc[ch] / (float)n + 0.5f) << (ch * 8);
                        tx = &texel;
                    }
                } else if (lod_px) {
                    float step = fmaxf(fmaxf(fabsf(dUx - u * dQx), fabsf(dVx - v * dQx)),
                                       fmaxf(fabsf(dUy - u * dQy), fabsf(dVy - v * dQy))) / q;
                    lod = lod_of(&t->tx, step);
                } else if (t->tx.mip) {
                    lod = t->tx.lod_bias; /* TLEVEL constant */
                }
            }
            float fog = t->fog ? w0 * v0->fog + w1 * v1->fog + w2 * v2->fog : 1.0f;
            uint32_t spec = 0;
            if (t->spec) {
                if (gouraud) {
                    float sc[4] = {0, 0, 0, 0};
                    for (int i = 0; i < 3; i++)
                        sc[i] = w0 * v0->s[i] + w1 * v1->s[i] + w2 * v2->s[i];
                    spec = pack(sc) & 0xFFFFFF;
                } else {
                    spec = flat_spec;
                }
            }
            plot_tx(t, x, y, z, color, tx, u, v, lod, fog, spec);
        }
    }
}

/* Narrows [*lo, *hi) to the steps i whose coordinate floorf(p + d * (i / steps)) lies
 * in [c0, c1], that is p + d * (i / steps) >= c0 and < c1 + 1. The coordinate only
 * moves one way as i grows (float division, multiplication and addition are
 * monotonic), so those steps are one run, found by binary search on the same
 * expression. */
static float line_at(float p, float d, int i, int steps)
{
    return p + d * ((float)i / steps);
}

/* The first i in [0, steps] for which (line_at(i) >= edge) == want, given that it
 * only changes from false to true as i grows. */
static int line_first(float p, float d, int steps, float edge, bool want)
{
    int l = 0, h = steps;
    while (l < h) {
        int m = l + (h - l) / 2;
        if ((line_at(p, d, m, steps) >= edge) == want)
            h = m;
        else
            l = m + 1;
    }
    return l;
}

static void line_steps(float p, float d, int steps, int c0, int c1, int *lo, int *hi)
{
    if (!isfinite(p) || !isfinite(d))
        return; /* keep every step */
    int a, b;
    if (d >= 0) {
        a = line_first(p, d, steps, (float)c0, true);      /* >= c0 from here */
        b = line_first(p, d, steps, (float)c1 + 1, true);  /* >= c1 + 1 from here */
    } else {
        a = line_first(p, d, steps, (float)c1 + 1, false); /* < c1 + 1 from here */
        b = line_first(p, d, steps, (float)c0, false);     /* < c0 from here */
    }
    if (a > *lo) *lo = a;
    if (b < *hi) *hi = b;
}

static void draw_line(const Target *t, const Vtx *a, const Vtx *b)
{
    float dx = b->x - a->x, dy = b->y - a->y;
    int steps = (int)fmaxf(fabsf(dx), fabsf(dy));
    if (steps < 1)
        steps = 1;
    float ua, va, ub, vb;
    texcoords(t, a, &ua, &va);
    texcoords(t, b, &ub, &vb);
    /* A line can end far off screen: only step where plot() would draw. */
    int lo = 0, hi = steps;
    line_steps(a->x, dx, steps, t->bx0, t->bx1, &lo, &hi);
    line_steps(a->y, dy, steps, t->by0, t->by1, &lo, &hi);
    for (int i = lo; i < hi; i++) {
        float s = (float)i / steps, c[4];
        for (int k = 0; k < 4; k++)
            c[k] = a->c[k] + (b->c[k] - a->c[k]) * s;
        plot(t, (int)floorf(a->x + dx * s), (int)floorf(a->y + dy * s), a->z + (b->z - a->z) * s,
             pack(c), ua + (ub - ua) * s, va + (vb - va) * s, -1.0f, a->fog + (b->fog - a->fog) * s, 0);
    }
}


/* ---- internal resolution ----
 *
 * With an internal resolution N above 1 (the settings menu), every primitive drawn into
 * a buffer the game displays is drawn twice: once into VRAM as always (so everything
 * the game reads back, copies or uses as a texture is exactly what it was), and once
 * into that buffer's "shadow", N times wider and taller, which the window shows
 * instead. A shadow has its own depth buffer at the same scale.
 *
 * Keeping the shadow true to VRAM: each shadow keeps a "mirror", the 1x rows as the GE
 * last left them. Before a list draws into it, rows of VRAM that differ from the mirror
 * (written by the game itself: a movie frame, a copy) are copied up into the shadow;
 * after the list, the mirror takes VRAM's rows. A block transfer into the buffer is
 * copied up at once. The display does the same check, so a frame the game wrote
 * itself shows as it is. Only rows 0..271 have a shadow. */

#define SH_ROWS 272
#define MAX_SHADOWS 4

static void raster_flush(void);

typedef struct Shadow {
    uint32_t fbp;       /* VRAM offset of the 1x buffer */
    int psm, fbw, scale;
    uint8_t *px;        /* fbw * scale by SH_ROWS * scale pixels, in the buffer's format */
    uint8_t *mirror;    /* the 1x rows 0..SH_ROWS-1 as the GE left them */
    uint32_t synced;    /* the list generation it was last checked against VRAM in */
    bool dirty;         /* drawn into since the mirror was taken */
    uint32_t used;      /* the list generation it was last drawn in */
} Shadow;

typedef struct ShadowZ {
    uint32_t zbp;
    int zbw, scale;
    uint16_t *z;
} ShadowZ;

static Shadow g_sh[MAX_SHADOWS];
static ShadowZ g_shz[2];
static SDL_Mutex *g_sh_lock;      /* the shadow table, against the display's reads */
void psp_ge_decode_rows(const uint8_t *src, int psm, int fbw, int w, int h, uint32_t *rgba)
{
    for (int y = 0; y < h; y++) {
        uint32_t *o = rgba + (size_t)y * w;
        if (psm == 3) {
            memcpy(o, src + (size_t)y * fbw * 4, (size_t)w * 4);
            continue;
        }
        const uint16_t *row = (const uint16_t *)(src + (size_t)y * fbw * 2);
        for (int x = 0; x < w; x++)
            o[x] = decode16(row[x], psm);
    }
}

static bool g_gpu_on;             /* the GPU renderer draws too (psp_ge_set_gpu) */
static SDL_AtomicInt g_scale_req; /* the settings' scale (0/1 = off) */
static int g_scale = 1;           /* the scale the shadows use, changed between lists */
static uint32_t g_list_gen = 1;
static struct { uint32_t fbp; int psm, fbw; } g_disp_fb[2]; /* the last two buffers shown */

void psp_ge_set_render_scale(int n)
{
    SDL_SetAtomicInt(&g_scale_req, n < 1 ? 1 : n > 8 ? 8 : n);
}

void psp_ge_note_display(uint32_t off, int bufw, int psm)
{
    if (g_gpu_on)
        psp_gpu_ge_frame_end(off, psm, bufw);
    if (g_disp_fb[0].fbp == off && g_disp_fb[0].psm == psm && g_disp_fb[0].fbw == bufw)
        return;
    g_disp_fb[1] = g_disp_fb[0]; /* the two most recent, newest first */
    g_disp_fb[0].fbp = off;
    g_disp_fb[0].psm = psm;
    g_disp_fb[0].fbw = bufw;
}

static int px_bytes(int psm) { return psm == 3 ? 4 : 2; }

/* One of the last two buffers the game displayed. */
static bool is_displayed(uint32_t fbp, int psm, int fbw)
{
    for (int i = 0; i < 2; i++)
        if (g_disp_fb[i].fbw && g_disp_fb[i].fbp == fbp && g_disp_fb[i].psm == psm && g_disp_fb[i].fbw == fbw)
            return true;
    return false;
}

static void shadow_free(Shadow *S)
{
    SDL_free(S->px);
    SDL_free(S->mirror);
    memset(S, 0, sizeof *S);
}

/* Row y of the 1x buffer, columns x0..x1 (inclusive), copied up into the shadow. */
static void shadow_up(Shadow *S, int y, int x0, int x1)
{
    int n = S->scale, bp = px_bytes(S->psm);
    size_t sw = (size_t)S->fbw * n;
    const uint8_t *src = g_vram + S->fbp + (size_t)y * S->fbw * bp;
    uint8_t *row = S->px + (size_t)y * n * sw * bp;
    if (bp == 4) {
        uint32_t *d = (uint32_t *)row;
        for (int x = x0; x <= x1; x++)
            for (int k = 0; k < n; k++)
                d[(size_t)x * n + k] = ((const uint32_t *)src)[x];
    } else {
        uint16_t *d = (uint16_t *)row;
        for (int x = x0; x <= x1; x++)
            for (int k = 0; k < n; k++)
                d[(size_t)x * n + k] = ((const uint16_t *)src)[x];
    }
    for (int k = 1; k < n; k++)
        memcpy(row + (size_t)k * sw * bp + (size_t)x0 * n * bp, row + (size_t)x0 * n * bp,
               (size_t)(x1 - x0 + 1) * n * bp);
}

/* Rows of VRAM that differ from the mirror (the game wrote them) go up into the shadow. */
static void shadow_sync(Shadow *S)
{
    if (S->synced == g_list_gen)
        return;
    S->synced = g_list_gen;
    size_t rb = (size_t)S->fbw * px_bytes(S->psm);
    const uint8_t *v = g_vram + S->fbp;
    for (int y = 0; y < SH_ROWS; y++)
        if (memcmp(v + y * rb, S->mirror + y * rb, rb)) {
            shadow_up(S, y, 0, S->fbw - 1);
            memcpy(S->mirror + y * rb, v + y * rb, rb);
        }
}

static Shadow *shadow_find(uint32_t fbp, int psm, int fbw)
{
    for (int i = 0; i < MAX_SHADOWS; i++)
        if (g_sh[i].px && g_sh[i].fbp == fbp && g_sh[i].psm == psm && g_sh[i].fbw == fbw)
            return &g_sh[i];
    return NULL;
}

/* The shadow of a buffer the game displays, made at its first draw. */
static Shadow *shadow_for(const Target *t)
{
    uint32_t fbp = (uint32_t)(t->fb - g_vram);
    if (!is_displayed(fbp, t->psm, t->fbw))
        return NULL;
    Shadow *S = shadow_find(fbp, t->psm, t->fbw);
    if (S)
        return S;
    size_t rb = (size_t)t->fbw * px_bytes(t->psm);
    if (fbp + rb * SH_ROWS > PSP_EDRAM_SIZE)
        return NULL;
    Shadow *pick = &g_sh[0];
    for (int i = 0; i < MAX_SHADOWS; i++) {
        if (!g_sh[i].px) {
            pick = &g_sh[i];
            break;
        }
        if (g_sh[i].used < pick->used)
            pick = &g_sh[i];
    }
    if (pick->px)
        raster_flush(); /* queued primitives may point into it */
    SDL_LockMutex(g_sh_lock);
    shadow_free(pick);
    pick->px = SDL_malloc(rb * g_scale * g_scale * SH_ROWS);
    pick->mirror = SDL_malloc(rb * SH_ROWS);
    if (!pick->px || !pick->mirror) {
        shadow_free(pick);
        SDL_UnlockMutex(g_sh_lock);
        SDL_Log("[ge] internal resolution: out of memory for a %dx picture", g_scale);
        return NULL;
    }
    pick->fbp = fbp;
    pick->psm = t->psm;
    pick->fbw = t->fbw;
    pick->scale = g_scale;
    memcpy(pick->mirror, g_vram + fbp, rb * SH_ROWS);
    for (int y = 0; y < SH_ROWS; y++)
        shadow_up(pick, y, 0, t->fbw - 1);
    pick->synced = g_list_gen;
    SDL_UnlockMutex(g_sh_lock);
    return pick;
}

static uint16_t *shadow_z(const Target *t)
{
    uint32_t zbp = (uint32_t)((uint8_t *)t->zb - g_vram);
    for (int i = 0; i < 2; i++)
        if (g_shz[i].z && g_shz[i].zbp == zbp && g_shz[i].zbw == t->zbw)
            return g_shz[i].z;
    ShadowZ *Z = !g_shz[0].z ? &g_shz[0] : !g_shz[1].z ? &g_shz[1] : NULL;
    if (!Z) { /* both in use: drop the older (slot 1), the newest goes in slot 0 */
        raster_flush(); /* queued primitives may point into it */
        SDL_free(g_shz[1].z);
        g_shz[1] = g_shz[0];
        Z = &g_shz[0];
        Z->z = NULL;
    }
    size_t w = (size_t)t->zbw * g_scale;
    Z->z = SDL_malloc(w * SH_ROWS * g_scale * 2);
    if (!Z->z)
        return NULL;
    Z->zbp = zbp;
    Z->zbw = t->zbw;
    Z->scale = g_scale;
    /* Start from VRAM's depth, copied up. */
    for (int y = 0; y < SH_ROWS * g_scale; y++)
        for (size_t x = 0; x < w; x++) {
            uint32_t off = zbp + (uint32_t)(((size_t)(y / g_scale) * t->zbw + x / g_scale) * 2);
            Z->z[y * w + x] = off + 2 <= PSP_EDRAM_SIZE ? *(const uint16_t *)(g_vram + off) : 0;
        }
    return Z->z;
}

/* The shadow's copy of a primitive's target: the same state, N times the size. */
static bool shadow_target(const Target *t, Target *h)
{
    if (g_scale <= 1)
        return false;
    Shadow *S = shadow_for(t);
    if (!S)
        return false;
    shadow_sync(S);
    int n = g_scale;
    *h = *t;
    h->fb = S->px;
    h->fbw = t->fbw * n;
    h->x0 = t->x0 * n;
    h->y0 = t->y0 * n;
    h->x1 = t->x1 * n + n - 1;
    h->y1 = t->y1 * n + n - 1;
    h->bx0 = t->bx0 * n;
    h->by0 = t->by0 * n;
    h->bx1 = t->bx1 * n + n - 1;
    h->by1 = t->by1 * n + n - 1;
    if (h->by1 > SH_ROWS * n - 1)
        h->by1 = SH_ROWS * n - 1;
    if (h->by0 > h->by1)
        return false;
    if (t->zb) {
        h->zb = shadow_z(t);
        h->zbw = t->zbw * n;
        if (!h->zb) {
            h->ztest = h->zwrite = h->clear_z = false;
            h->zbw = 0;
        }
    }
    h->qslot = 1;
    h->hi = NULL;
    S->dirty = true;
    S->used = g_list_gen;
    return true;
}

/* A block transfer into a displayed buffer: the rows it wrote go up at once. */
static void shadow_transfer(const uint8_t *d, int dw, int bpp, int dx, int dy, int w, int h)
{
    for (int i = 0; i < MAX_SHADOWS; i++) {
        Shadow *S = &g_sh[i];
        if (!S->px || d != g_vram + S->fbp || dw != S->fbw || bpp != px_bytes(S->psm))
            continue;
        int x1 = dx + w - 1 < S->fbw - 1 ? dx + w - 1 : S->fbw - 1;
        for (int y = dy; y < dy + h && y < SH_ROWS; y++)
            shadow_up(S, y, dx, x1);
        S->dirty = true;
    }
}

static void shadow_before_list(void)
{
    int want = SDL_GetAtomicInt(&g_scale_req);
    if (want < 1)
        want = 1;
    g_list_gen++;
    if (want == g_scale)
        return;
    if (!g_sh_lock)
        g_sh_lock = SDL_CreateMutex();
    SDL_LockMutex(g_sh_lock);
    for (int i = 0; i < MAX_SHADOWS; i++)
        shadow_free(&g_sh[i]);
    for (int i = 0; i < 2; i++) {
        SDL_free(g_shz[i].z);
        memset(&g_shz[i], 0, sizeof g_shz[i]);
    }
    g_scale = want;
    SDL_UnlockMutex(g_sh_lock);
    SDL_Log("[ge] internal resolution %dx (%d x %d)", want, 480 * want, 272 * want);
}

static void shadow_after_list(void)
{
    for (int i = 0; i < MAX_SHADOWS; i++) {
        Shadow *S = &g_sh[i];
        if (S->px && S->dirty) {
            memcpy(S->mirror, g_vram + S->fbp, (size_t)S->fbw * px_bytes(S->psm) * SH_ROWS);
            S->dirty = false;
        }
    }
}

bool psp_ge_shadow_lock(uint32_t off, int bufw, int psm, PspGeShadow *out)
{
    if (!g_sh_lock)
        return false;
    SDL_LockMutex(g_sh_lock);
    Shadow *S = shadow_find(off, psm, bufw);
    if (!S || S->scale != g_scale) {
        SDL_UnlockMutex(g_sh_lock);
        return false;
    }
    out->px = S->px;
    out->mirror = S->mirror;
    out->stride = S->fbw * S->scale;
    out->scale = S->scale;
    out->rows = SH_ROWS;
    return true;
}

void psp_ge_shadow_unlock(void)
{
    SDL_UnlockMutex(g_sh_lock);
}

/* ---- parallel rasterizing ----
 *
 * With more than one raster thread (--raster-threads, default: the CPU's threads, at
 * most 8) the primitives of a list are not drawn as they come: each is queued with
 * its decoded state and screen-space vertices, and the queue is drawn when the list
 * stops (or before anything that could see its pixels: a block transfer, a signal or
 * finish callback, a texture read from a buffer a queued primitive draws into, or a
 * primitive drawing into a texture a queued one reads). Drawing splits the frame
 * buffer into bands of rows; the threads take bands in turn, and each band draws every
 * queued primitive in order, clipped to its rows. A pixel is only ever touched by its
 * band, in the same order as before, with the same arithmetic, so the picture is the
 * same as drawing on one thread. */

#define BAND_ROWS 8
#define MAX_RASTER_THREADS 8

enum { JOB_POINT, JOB_LINE, JOB_SPRITE, JOB_TRI, JOB_TRI_GOURAUD };

typedef struct Job {
    int target;          /* index into the queue's targets */
    int16_t ymin, ymax;  /* rows it can touch */
    uint8_t kind;
    Vtx v[3];
} Job;

typedef struct Range {
    uintptr_t lo, hi;
} Range;

static struct {
    int threads;         /* raster threads, the game's own included; 1 draws at once */
    Target *targets;
    int ntargets, cap_targets;
    Job *jobs;
    int njobs, cap_jobs;
    int ymin, ymax;      /* rows of all queued jobs */
    int cur[2];          /* the queued copies of do_prim's target and its shadow, or -1 */
    bool direct;         /* this primitive is drawn at once (it reads what it draws) */
    Range writes[8];     /* buffers the queued primitives draw into */
    int nwrites;
    Range *reads;        /* VRAM textures they read */
    int nreads, cap_reads;
    SDL_Thread *thread[MAX_RASTER_THREADS];
    SDL_Semaphore *go, *done;
    SDL_AtomicInt next_band, quit;
    int nbands;
    SDL_AtomicInt pixels;
} g_rq = {.threads = 1, .cur = {-1, -1}};

static bool overlaps(Range a, Range b)
{
    return a.lo < b.hi && b.lo < a.hi;
}

/* The VRAM a target's draws can write: colour (and stencil) and depth, rows 0..by1. */
static int target_writes(const Target *t, Range *out)
{
    int n = 0;
    size_t rows = (size_t)t->by1 + 1;
    out[n].lo = (uintptr_t)t->fb;
    out[n++].hi = (uintptr_t)t->fb + rows * (size_t)t->fbw * (t->psm == 3 ? 4 : 2);
    if (t->zb && (t->ztest || t->clear_z)) {
        out[n].lo = (uintptr_t)t->zb;
        out[n++].hi = (uintptr_t)t->zb + rows * (size_t)t->zbw * 2;
    }
    return n;
}

/* The VRAM its texture levels can read (textures in main memory are never drawn to). */
static int target_reads(const Target *t, Range *out)
{
    int n = 0;
    if (!t->tex)
        return 0;
    uintptr_t v0 = (uintptr_t)g_vram, v1 = v0 + PSP_EDRAM_SIZE;
    for (int l = 0; l < t->tx.levels; l++) {
        const TexLevel *L = &t->tx.lv[l];
        uintptr_t lo = (uintptr_t)L->base;
        if (lo < v0 || lo >= v1)
            continue;
        size_t rows = (size_t)((L->h + 7) & ~7);
        out[n].lo = lo;
        out[n++].hi = lo + rows * (size_t)L->stride * (size_t)t->tx.bpp / 8 + 16;
    }
    return n;
}

static void raster_band(int y0, int y1, uint32_t *pixels)
{
    Target t;
    int cur = -1;
    for (int i = 0; i < g_rq.njobs; i++) {
        const Job *j = &g_rq.jobs[i];
        if (j->ymax < y0 || j->ymin > y1)
            continue;
        if (j->target != cur) {
            cur = j->target;
            t = g_rq.targets[cur];
            if (t.by0 < y0) t.by0 = y0;
            if (t.by1 > y1) t.by1 = y1;
            t.pixels = pixels;
        }
        switch (j->kind) {
        case JOB_POINT:
            plot(&t, (int)floorf(j->v[0].x), (int)floorf(j->v[0].y), j->v[0].z, pack(j->v[0].c), j->v[0].u,
                 j->v[0].v, true, j->v[0].fog, 0);
            break;
        case JOB_LINE: draw_line(&t, &j->v[0], &j->v[1]); break;
        case JOB_SPRITE: draw_sprite(&t, &j->v[0], &j->v[1]); break;
        default: draw_triangle(&t, &j->v[0], &j->v[1], &j->v[2], j->kind == JOB_TRI_GOURAUD); break;
        }
    }
}

static void raster_bands(void)
{
    uint32_t pixels = 0;
    int b;
    while ((b = SDL_AddAtomicInt(&g_rq.next_band, 1)) < g_rq.nbands) {
        int y0 = g_rq.ymin + b * BAND_ROWS;
        raster_band(y0, y0 + BAND_ROWS - 1, &pixels);
    }
    SDL_AddAtomicInt(&g_rq.pixels, (int)pixels);
}

static int SDLCALL raster_worker(void *unused)
{
    (void)unused;
    for (;;) {
        SDL_WaitSemaphore(g_rq.go);
        if (SDL_GetAtomicInt(&g_rq.quit))
            return 0;
        raster_bands();
        SDL_SignalSemaphore(g_rq.done);
    }
}

/* Draws the queue and empties it. */
static void raster_flush(void)
{
    if (g_rq.njobs) {
        uint64_t t0 = PERF_BEGIN();
        g_rq.nbands = (g_rq.ymax - g_rq.ymin) / BAND_ROWS + 1;
        SDL_SetAtomicInt(&g_rq.next_band, 0);
        SDL_SetAtomicInt(&g_rq.pixels, 0);
        int helpers = 0;
        for (int i = 0; i < g_rq.threads - 1 && i < g_rq.nbands - 1 && g_rq.thread[i]; i++)
            helpers++;
        for (int i = 0; i < helpers; i++)
            SDL_SignalSemaphore(g_rq.go);
        raster_bands();
        for (int i = 0; i < helpers; i++)
            SDL_WaitSemaphore(g_rq.done);
        g_ge.pixels += (uint32_t)SDL_GetAtomicInt(&g_rq.pixels);
        psp_perf_end(PERF_RASTER, t0);
    }
    g_rq.njobs = g_rq.ntargets = g_rq.nwrites = g_rq.nreads = 0;
    g_rq.cur[0] = g_rq.cur[1] = -1;
    clut_pool_reset();
}

int psp_ge_raster_threads(void) { return g_rq.threads ? g_rq.threads : 1; }

void psp_ge_set_raster_threads(int n)
{
    if (n <= 0) {
        n = SDL_GetNumLogicalCPUCores();
        if (n > MAX_RASTER_THREADS)
            n = MAX_RASTER_THREADS;
    }
    if (n > MAX_RASTER_THREADS)
        n = MAX_RASTER_THREADS;
    if (n < 1)
        n = 1;
    if (n > 1 && !g_rq.go) {
        g_rq.go = SDL_CreateSemaphore(0);
        g_rq.done = SDL_CreateSemaphore(0);
        int made = 1;
        for (int i = 0; i < n - 1 && g_rq.go && g_rq.done; i++) {
            g_rq.thread[i] = SDL_CreateThread(raster_worker, "raster", NULL);
            if (!g_rq.thread[i])
                break;
            made++;
        }
        n = made;
    }
    g_rq.threads = n;
    g_clut_pool.on = n > 1;
    SDL_Log("[ge] rasterizing on %d thread%s", n, n == 1 ? "" : "s");
}

/* do_prim's target, queued once for the jobs that follow, after the checks above. */
static int queue_target(const Target *t)
{
    if (g_rq.cur[t->qslot] >= 0)
        return g_rq.cur[t->qslot];
    Range w[2], r[8];
    int nw = target_writes(t, w), nr = target_reads(t, r);
    bool self = false;
    for (int i = 0; i < nr; i++)
        for (int k = 0; k < nw; k++)
            self |= overlaps(r[i], w[k]);
    bool hazard = self;
    for (int i = 0; i < nr && !hazard; i++)
        for (int k = 0; k < g_rq.nwrites; k++)
            hazard |= overlaps(r[i], g_rq.writes[k]);
    for (int k = 0; k < nw && !hazard; k++) {
        bool known = false;
        for (int i = 0; i < g_rq.nwrites; i++)
            known |= g_rq.writes[i].lo == w[k].lo && g_rq.writes[i].hi == w[k].hi;
        for (int i = 0; i < g_rq.nreads && !known && !hazard; i++)
            hazard |= overlaps(g_rq.reads[i], w[k]);
    }
    if (hazard)
        raster_flush();
    if (self) {
        g_rq.direct = true;
        return -1;
    }
    for (int k = 0; k < nw; k++) {
        bool known = false;
        for (int i = 0; i < g_rq.nwrites; i++)
            known |= g_rq.writes[i].lo == w[k].lo && g_rq.writes[i].hi == w[k].hi;
        if (known)
            continue;
        if (g_rq.nwrites == 8)
            raster_flush();
        g_rq.writes[g_rq.nwrites++] = w[k];
    }
    for (int i = 0; i < nr; i++) {
        if (g_rq.nreads && g_rq.reads[g_rq.nreads - 1].lo == r[i].lo && g_rq.reads[g_rq.nreads - 1].hi == r[i].hi)
            continue;
        if (g_rq.nreads == g_rq.cap_reads) {
            int cap = g_rq.cap_reads ? g_rq.cap_reads * 2 : 256;
            Range *n = SDL_realloc(g_rq.reads, sizeof *n * (size_t)cap);
            if (!n) {
                raster_flush();
                g_rq.direct = true;
                return -1;
            }
            g_rq.reads = n;
            g_rq.cap_reads = cap;
        }
        g_rq.reads[g_rq.nreads++] = r[i];
    }
    if (g_rq.ntargets == g_rq.cap_targets) {
        int cap = g_rq.cap_targets ? g_rq.cap_targets * 2 : 256;
        Target *n = SDL_realloc(g_rq.targets, sizeof *n * (size_t)cap);
        if (!n) {
            raster_flush();
            g_rq.direct = true;
            return -1;
        }
        g_rq.targets = n;
        g_rq.cap_targets = cap;
    }
    g_rq.targets[g_rq.ntargets] = *t;
    return g_rq.cur[t->qslot] = g_rq.ntargets++;
}

/* Queues a primitive whose vertices span rows lo..hi (floats, conservative), or draws
 * it at once with one raster thread. */
static void emit_one(const Target *t, int kind, const Vtx *a, const Vtx *b, const Vtx *c, float lo, float hi)
{
    if (g_rq.threads > 1 && !g_rq.direct) {
        float y0 = fmaxf(floorf(lo) - 1.0f, (float)t->by0), y1 = fminf(ceilf(hi) + 1.0f, (float)t->by1);
        if (!(y0 <= y1))
            return; /* no row of the buffer: nothing would be drawn */
        int ti = queue_target(t);
        if (ti >= 0) {
            if (g_rq.njobs == g_rq.cap_jobs) {
                int cap = g_rq.cap_jobs ? g_rq.cap_jobs * 2 : 1024;
                Job *n = SDL_realloc(g_rq.jobs, sizeof *n * (size_t)cap);
                if (!n) {
                    raster_flush();
                    goto direct;
                }
                g_rq.jobs = n;
                g_rq.cap_jobs = cap;
            }
            Job *j = &g_rq.jobs[g_rq.njobs++];
            j->target = ti;
            j->ymin = (int16_t)y0;
            j->ymax = (int16_t)y1;
            j->kind = (uint8_t)kind;
            j->v[0] = *a;
            if (b) j->v[1] = *b;
            if (c) j->v[2] = *c;
            if (g_rq.njobs == 1 || j->ymin < g_rq.ymin) g_rq.ymin = j->ymin;
            if (g_rq.njobs == 1 || j->ymax > g_rq.ymax) g_rq.ymax = j->ymax;
            return;
        }
    }
direct: {
    uint64_t t0 = PERF_BEGIN();
    switch (kind) {
    case JOB_POINT:
        plot(t, (int)floorf(a->x), (int)floorf(a->y), a->z, pack(a->c), a->u, a->v, true, a->fog, 0);
        break;
    case JOB_LINE: draw_line(t, a, b); break;
    case JOB_SPRITE: draw_sprite(t, a, b); break;
    default: draw_triangle(t, a, b, c, kind == JOB_TRI_GOURAUD); break;
    }
    psp_perf_end(PERF_RASTER, t0);
}
}

/* ---- the GPU renderer (gpu.c) ----
 *
 * With the GPU renderer on, every primitive aimed at a buffer the game displays is also
 * sent to the GPU as screen-space triangles, which draws its own copy of that buffer
 * at the internal resolution. VRAM is still drawn here, exactly as before. Step 2 of
 * the plan (docs/DESIGN.md): what the GPU can't draw yet marks the copy incomplete, and
 * the display shows the software picture for it. */

void psp_ge_set_gpu(bool on) { g_gpu_on = on; }

void psp_ge_sync_vram(uint32_t off, uint32_t len)
{
    if (!g_gpu_on || !g_ge_lock)
        return;
    SDL_LockMutex(g_ge_lock);
    psp_gpu_ge_sync_vram(off, len);
    SDL_UnlockMutex(g_ge_lock);
}

/* Textures for the GPU (step 3): decoded to RGBA once and kept there by a key, the hash
 * of their place, format, CLUT and bytes. The bytes are hashed again only when they may
 * have changed: a new texture state, a new CLUT, a new list, or a draw or block
 * transfer into them (render-to-texture). */
static struct {
    uint32_t sig[8];
    uint32_t clut_gen, list_gen;
    uintptr_t lo, hi;   /* the bytes level 0 reads */
    bool dirty;
    uint64_t key;
    uint32_t *rgba;
    size_t cap;
} g_gtex;
static uint32_t g_gpu_list_gen = 1;

static uint64_t hash_bytes(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t h1 = (uint32_t)h, h2 = (uint32_t)(h >> 32);
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint32_t a, c;
        memcpy(&a, b + i, 4);
        memcpy(&c, b + i + 4, 4);
        h1 = (h1 ^ a) * 0x01000193u;
        h2 = (h2 ^ c) * 0x5bd1e995u;
        h2 ^= h1 >> 15;
    }
    for (; i < n; i++)
        h1 = (h1 ^ b[i]) * 0x01000193u;
    return (uint64_t)h2 << 32 | h1;
}

/* A write into VRAM range lo..hi: the texture there is hashed again. */
static void gpu_tex_written(uintptr_t lo, uintptr_t hi)
{
    if (lo < g_gtex.hi && g_gtex.lo < hi)
        g_gtex.dirty = true;
}

/* The primitive's texture on the GPU: its number, or -1 (and why in *no). With
 * mipmaps every level goes up; each must be half the one before, as the GPU wants. */
/* The bytes a texture's levels span (the software GE's view of it). */
static bool tex_range(const Tex *x, uintptr_t *lo_out, uintptr_t *hi_out)
{
    uintptr_t lo = UINTPTR_MAX, hi = 0;
    int levels = x->mip ? x->levels : 1;
    for (int l = 0; l < levels && l < 8; l++) {
        const TexLevel *L = &x->lv[l];
        if (!L->base)
            continue;
        size_t rows = x->swizzle ? (size_t)((L->h + 7) & ~7) : (size_t)L->h;
        size_t bytes = rows * (size_t)L->stride * (size_t)x->bpp / 8;
        uintptr_t a = (uintptr_t)L->base;
        lo = a < lo ? a : lo;
        hi = a + bytes > hi ? a + bytes : hi;
    }
    *lo_out = lo;
    *hi_out = hi;
    return hi > lo;
}

static int gpu_texture(const Target *t, const char **no)
{
    const Tex *x = &t->tx;
    const TexLevel *L0 = &x->lv[0];
    if (x->tpf > 7) {
        *no = "DXT textures";
        return -1;
    }
    if (!L0->base || L0->w > 1024 || L0->h > 1024) {
        *no = "an unusual texture size";
        return -1;
    }
    int levels = x->mip ? x->levels : 1;
    for (int l = 1; l < levels; l++)
        if (x->lv[l].w != (L0->w >> l > 0 ? L0->w >> l : 1) || x->lv[l].h != (L0->h >> l > 0 ? L0->h >> l : 1)) {
            *no = "mipmap levels of unusual sizes";
            return -1;
        }
    uintptr_t lo = UINTPTR_MAX, hi = 0;
    size_t bytes[8];
    uint32_t where = 0x811C9DC5u;
    for (int l = 0; l < levels; l++) {
        const TexLevel *L = &x->lv[l];
        size_t rows = x->swizzle ? (size_t)((L->h + 7) & ~7) : (size_t)L->h;
        bytes[l] = rows * (size_t)L->stride * (size_t)x->bpp / 8;
        uintptr_t a = (uintptr_t)L->base;
        lo = a < lo ? a : lo;
        hi = a + bytes[l] > hi ? a + bytes[l] : hi;
        where = (where ^ (uint32_t)a) * 0x01000193u;
        where = (where ^ (uint32_t)L->stride) * 0x01000193u;
    }
    /* Primitives still queued for the raster threads may draw into it: draw them first. */
    if (g_rq.njobs)
        for (int k = 0; k < g_rq.nwrites; k++)
            if (overlaps((Range){lo, hi}, g_rq.writes[k])) {
                raster_flush();
                break;
            }
    uint32_t sig[8] = {(uint32_t)lo, (uint32_t)(x->tpf | x->swizzle << 4 | levels << 8), (uint32_t)L0->w,
                       (uint32_t)L0->h, (uint32_t)L0->stride,
                       (uint32_t)(x->clut_shift | x->clut_mask << 8 | x->clut_offset << 16),
                       x->clut ? (uint32_t)(arg(CMD_CLUT) & 3) : 0u, where};
    bool same = !memcmp(sig, g_gtex.sig, sizeof sig) && !g_gtex.dirty && g_gtex.list_gen == g_gpu_list_gen &&
                (!x->clut || g_gtex.clut_gen == g_clut_gen);
    if (!same) {
        uint64_t h = hash_bytes(0x9E3779B97F4A7C15ull, sig, sizeof sig);
        for (int l = 0; l < levels; l++)
            h = hash_bytes(h, x->lv[l].base, bytes[l]);
        if (x->clut)
            h = hash_bytes(h, x->clut, 512 * 4);
        memcpy(g_gtex.sig, sig, sizeof sig);
        g_gtex.clut_gen = g_clut_gen;
        g_gtex.list_gen = g_gpu_list_gen;
        g_gtex.lo = lo;
        g_gtex.hi = hi;
        g_gtex.dirty = false;
        g_gtex.key = h;
    }
    int n = psp_gpu_tex_find(g_gtex.key);
    if (n >= 0)
        return n;
    size_t need = 0;
    for (int l = 0; l < levels; l++)
        need += (size_t)x->lv[l].w * (size_t)x->lv[l].h;
    if (need > g_gtex.cap) {
        uint32_t *p = SDL_realloc(g_gtex.rgba, need * 4);
        if (!p) {
            *no = "a texture (out of memory)";
            return -1;
        }
        g_gtex.rgba = p;
        g_gtex.cap = need;
    }
    uint32_t *o = g_gtex.rgba;
    for (int l = 0; l < levels; l++) {
        const TexLevel *L = &x->lv[l];
        for (int v = 0; v < L->h; v++)
            for (int u = 0; u < L->w; u++)
                *o++ = texel(x, L, u, v);
    }
    n = psp_gpu_tex_add(g_gtex.key, g_gtex.rgba, L0->w, L0->h, levels);
    if (n < 0)
        *no = "a texture the GPU refused";
    return n;
}

/* The PSP's pixel masks (PMSK) as whole channels kept; false if a channel is only
 * partly masked. */
static bool gpu_write_mask(uint32_t keep, uint8_t *mask)
{
    *mask = 0;
    for (int ch = 0; ch < 4; ch++) {
        uint32_t k = (keep >> (8 * ch)) & 255;
        if (k == 0)
            *mask |= (uint8_t)(1 << ch);
        else if (k != 255)
            return false;
    }
    return true;
}

/* A stencil value as a 16-bit buffer keeps it (5551: one bit, 4444: four). */
static uint8_t gpu_stencil_value(int psm, uint32_t v)
{
    return psm == 1 ? (v >= 128 ? 255 : 0) : psm == 2 ? (uint8_t)((v >> 4) * 17) : (uint8_t)v;
}

/* The GPU's state for a primitive; false if it can't draw it yet. */
static bool gpu_begin(const Target *t, GpuState *s, bool *only)
{
    uint32_t fbp = (uint32_t)(t->fb - g_vram);
    *only = false;
    if (!is_displayed(fbp, t->psm, t->fbw) || !psp_gpu_ge_target(fbp, t->psm, t->fbw, t->fb))
        return false;
    /* GPU-only: a primitive the GPU can't draw is left out of this frame (gpu.c goes back
     * to both renderers from the next frame). */
    *only = psp_gpu_ge_owned();
    memset(s, 0, sizeof *s);
    const char *no = (g_ge.reg[CMD_LOE] & 1) ? "logic ops" : (g_ge.reg[CMD_CTE] & 1) ? "color test" : NULL;
    if (!no && t->clear) {
        s->wmask = (uint8_t)(((t->cmode & 0x100) ? 7 : 0) | ((t->cmode & 0x200) && t->psm != 0 ? 8 : 0));
    } else if (!no) {
        /* With the stencil on the colour leaves alpha alone (the stencil operations
         * write it); 565 has no alpha. */
        uint32_t keep = t->keep;
        if (t->psm == 0)
            keep |= 0xFF000000u;
        if (!gpu_write_mask(keep, &s->wmask))
            no = "pixel masks of part of a channel";
    }
    int tex = -1;
    if (!no && t->tex)
        tex = gpu_texture(t, &no);
    if (no) {
        psp_gpu_ge_unsupported(no);
        return false;
    }
    s->tex = tex;
    s->clear = t->clear;
    if (t->clear) {
        s->write_z = t->clear_z;
        s->st_write = (s->wmask & 8) != 0; /* the stencil takes the clear's alpha (gpu_emit) */
    } else {
        s->write_z = t->zwrite;
        s->ztest = t->ztest;
        s->zfunc = (uint8_t)t->z_func;
        s->blend = t->abe;
        s->sf = (uint8_t)t->sf;
        s->df = (uint8_t)t->df;
        s->op = (uint8_t)t->op;
        s->sfix = t->sfix;
        s->dfix = t->dfix;
        s->atest = t->ate;
        s->at_func = (uint8_t)t->at_func;
        s->at_ref = (uint8_t)t->at_ref;
        s->at_mask = (uint8_t)t->at_mask;
        s->fog = t->fog;
        s->fog_color = t->fog_color;
        s->spec = t->spec;
        if (t->ste_test) {
            s->stencil = true;
            s->st_func = (uint8_t)t->st_func;
            s->st_mask = (uint8_t)t->st_mask;
            s->sop_fail = (uint8_t)t->sop_fail;
            s->sop_zfail = (uint8_t)t->sop_zfail;
            s->sop_zpass = (uint8_t)t->sop_zpass;
            /* REPLACE writes the reference as the buffer keeps it. */
            bool replace = t->sop_fail == 2 || t->sop_zfail == 2 || t->sop_zpass == 2;
            s->st_ref = replace ? gpu_stencil_value(t->psm, t->st_ref) : (uint8_t)t->st_ref;
        } else {
            /* Alpha written: the PSP's stencil is that alpha (gpu_emit). */
            s->st_write = (s->wmask & 8) != 0;
        }
    }
    if (tex >= 0) {
        s->tfunc = (uint8_t)t->tfunc;
        s->trgba = t->trgba;
        s->tdbl = t->tdbl;
        s->tenv = t->tenv;
        s->clamp_u = t->tx.cu;
        s->clamp_v = t->tx.cv;
        if (t->tx.mip) {
            /* Mipmapped: the level per pixel; at or under 0 magnified. */
            s->mip = (uint8_t)t->tx.mip;
            s->lod_const = t->tx.lod_mode == 1;
            s->lod_bias = t->tx.lod_bias;
            s->aniso = (uint8_t)t->aniso;
            s->min_linear = t->tx.filter_min;
            s->mag_linear = t->tx.filter_mag;
        } else {
            /* Triangles without mipmaps: the software GE always takes the magnifying filter. */
            s->min_linear = s->mag_linear = t->tx.filter_mag;
        }
    }
    s->x0 = (int16_t)t->x0;
    s->y0 = (int16_t)t->y0;
    s->x1 = (int16_t)t->x1;
    s->y1 = (int16_t)t->y1;
    return true;
}

static GpuVtx gpu_vtx(float x, float y, float z, uint32_t color)
{
    float d = z / 65535.0f;
    GpuVtx v = {x, y, d < 0 ? 0 : d > 1 ? 1 : d, 1, 0, 0, color, 1.0f, 0};
    return v;
}

/* A vertex as drawn: texture coordinates 0..1 across level 0 (through mode gives
 * texels), clip w for a perspective triangle, fog, and the specular colour if given. */
static GpuVtx gpu_vtx_full(const Target *t, const Vtx *p, uint32_t color, bool persp, const float *spec)
{
    GpuVtx v = gpu_vtx(p->x, p->y, p->z, color);
    if (t->tex) {
        v.u = t->through ? p->u / t->tsu : p->u;
        v.v = t->through ? p->v / t->tsv : p->v;
    }
    if (persp && !t->through)
        v.w = p->w;
    if (t->fog)
        v.fog = p->fog;
    if (t->spec && spec) {
        float sc[4] = {spec[0], spec[1], spec[2], 0};
        v.spec = pack(sc) & 0xFFFFFF;
    }
    return v;
}

/* A quad p0 p1 p2 p3 (in order round it) as two triangles. */
static void gpu_quad(GpuVtx *o, GpuVtx p0, GpuVtx p1, GpuVtx p2, GpuVtx p3)
{
    o[0] = p0, o[1] = p1, o[2] = p2;
    o[3] = p0, o[4] = p2, o[5] = p3;
}

/* A primitive as the software GE draws it (draw_triangle, draw_sprite, draw_line, plot). */
static void gpu_emit(const Target *t, int kind, const Vtx *a, const Vtx *b, const Vtx *c)
{
    GpuVtx v[6];
    int n = 6;
    GpuState st = *t->gpu;
    uint32_t prim = 0; /* the colour whose alpha the stencil takes (st_write) */
    switch (kind) {
    case JOB_POINT: {
        /* plot() at the point's pixel; it samples with the minifying filter. */
        float x = floorf(a->x), y = floorf(a->y);
        prim = pack(a->c);
        GpuVtx p = gpu_vtx_full(t, a, prim, false, NULL);
        GpuVtx q[4] = {p, p, p, p};
        q[0].x = q[3].x = x, q[1].x = q[2].x = x + 1;
        q[0].y = q[1].y = y, q[2].y = q[3].y = y + 1;
        gpu_quad(v, q[0], q[1], q[2], q[3]);
        st.mag_linear = st.min_linear;
        break;
    }
    case JOB_LINE: {
        /* One pixel wide, across the line's major axis; the last pixel isn't drawn. */
        prim = pack(b->c);
        GpuVtx pa = gpu_vtx_full(t, a, pack(a->c), false, NULL), pb = gpu_vtx_full(t, b, prim, false, NULL);
        pa.x = floorf(a->x), pa.y = floorf(a->y), pb.x = floorf(b->x), pb.y = floorf(b->y);
        GpuVtx pc = pb, pd = pa;
        if (fabsf(b->x - a->x) >= fabsf(b->y - a->y))
            pc.y += 1, pd.y += 1;
        else
            pc.x += 1, pd.x += 1;
        gpu_quad(v, pa, pb, pc, pd);
        st.min_linear = st.mag_linear; /* draw_line: magnifying */
        break;
    }
    case JOB_SPRITE: {
        prim = pack(b->c);
        GpuVtx pa = gpu_vtx_full(t, a, prim, false, NULL), pb = gpu_vtx_full(t, b, prim, false, NULL);
        pa.z = pb.z;
        pa.fog = pb.fog;
        GpuVtx p1 = pa, p3 = pa;
        p1.x = pb.x, p1.u = pb.u;
        p3.y = pb.y, p3.v = pb.v;
        if ((a->x < b->x && a->y > b->y) || (a->x > b->x && a->y < b->y)) {
            /* draw_sprite's quarter turn: v runs with x, u with y */
            p1.u = pa.u, p1.v = pb.v;
            p3.u = pb.u, p3.v = pa.v;
        }
        gpu_quad(v, pa, p1, pb, p3);
        if (t->tex && !st.mip) {
            /* draw_sprite: the minifying or the magnifying filter for the whole sprite,
             * from its texel step at the size the GPU draws it. */
            float ua, va, ub, vb;
            texcoords(t, a, &ua, &va);
            texcoords(t, b, &ub, &vb);
            float k = (float)psp_gpu_ge_scale();
            float du = b->x != a->x ? (ub - ua) / ((b->x - a->x) * k) : 0;
            float dv = b->y != a->y ? (vb - va) / ((b->y - a->y) * k) : 0;
            float lod = fabsf(du) < 1.0f && fabsf(dv) < 1.0f ? -1.0f : lod_of(&t->tx, fmaxf(fabsf(du), fabsf(dv)));
            st.min_linear = st.mag_linear = lod <= 0.0f ? t->tx.filter_mag : t->tx.filter_min;
        }
        break;
    }
    default: {
        float area = edge(a, b, c->x, c->y);
        if (area == 0 || (t->cull && (area < 0) == t->cull_ccw))
            return;
        bool g = kind == JOB_TRI_GOURAUD;
        prim = pack(c->c);
        v[0] = gpu_vtx_full(t, a, g ? pack(a->c) : prim, true, g ? a->s : c->s);
        v[1] = gpu_vtx_full(t, b, g ? pack(b->c) : prim, true, g ? b->s : c->s);
        v[2] = gpu_vtx_full(t, c, prim, true, c->s);
        n = 3;
        break;
    }
    }
    if (st.st_write) {
        /* The stencil is the alpha the pixel gets: the primitive's (a texture that gives
         * alpha: taken as opaque), as the buffer keeps it. */
        uint32_t alpha = t->tex && t->trgba && !st.clear ? 255 : prim >> 24;
        st.st_ref = gpu_stencil_value(t->psm, alpha);
    }
    psp_gpu_ge_draw(&st, v, n);
}

static Vtx scaled(const Vtx *v, float n)
{
    Vtx o = *v;
    o.x *= n;
    o.y *= n;
    return o;
}

/* A primitive for the buffer, and with the internal resolution on, for its shadow:
 * the same vertices N times further apart. The shadow goes first, so that a primitive
 * reading the buffer it draws into (drawn at once) reads it before the 1x draw. A
 * point becomes an N x N square and a line N lines side by side, so that they keep
 * their size. */
static void emit(const Target *t, int kind, const Vtx *a, const Vtx *b, const Vtx *c, float lo, float hi)
{
    if (t->gpu)
        gpu_emit(t, kind, a, b, c);
    if (t->gpu_only)
        return; /* step 5: only the GPU draws this buffer (gpu.c copies it back when read) */
    const Target *h = t->hi;
    if (h) {
        if (g_rq.threads > 1 && !g_rq.direct)
            queue_target(t); /* finds out first whether the 1x draw must be drawn at once */
        int n = g_scale;
        float fn = (float)n;
        Vtx sa = scaled(a, fn), sb, sc;
        if (kind == JOB_POINT) {
            sa.x = floorf(a->x) * fn;
            sa.y = floorf(a->y) * fn;
            sb = sa;
            sb.x += fn;
            sb.y += fn;
            emit_one(h, JOB_SPRITE, &sa, &sb, NULL, sa.y, sb.y);
        } else if (kind == JOB_LINE) {
            sb = scaled(b, fn);
            bool steep = fabsf(b->y - a->y) > fabsf(b->x - a->x);
            for (int i = 0; i < n; i++) {
                Vtx la = sa, lb = sb;
                if (steep)
                    la.x += (float)i, lb.x += (float)i;
                else
                    la.y += (float)i, lb.y += (float)i;
                emit_one(h, JOB_LINE, &la, &lb, NULL, fminf(la.y, lb.y), fmaxf(la.y, lb.y));
            }
        } else {
            if (b) sb = scaled(b, fn);
            if (c) sc = scaled(c, fn);
            emit_one(h, kind, &sa, b ? &sb : NULL, c ? &sc : NULL, lo * fn, hi * fn + fn);
        }
    }
    emit_one(t, kind, a, b, c, lo, hi);
}

static void emit_tri(const Target *t, const Vtx *a, const Vtx *b, const Vtx *c, bool gouraud)
{
    emit(t, gouraud ? JOB_TRI_GOURAUD : JOB_TRI, a, b, c, fminf(a->y, fminf(b->y, c->y)),
         fmaxf(a->y, fmaxf(b->y, c->y)));
}

/* Interpolates between two clip-space vertices for near-plane clipping. */
static void lerp_vertex(const Vtx *a, const Clip *ca, const Vtx *b, const Clip *cb, float s, Vtx *o, Clip *co)
{
    co->x = ca->x + (cb->x - ca->x) * s;
    co->y = ca->y + (cb->y - ca->y) * s;
    co->z = ca->z + (cb->z - ca->z) * s;
    co->w = ca->w + (cb->w - ca->w) * s;
    o->u = a->u + (b->u - a->u) * s;
    o->v = a->v + (b->v - a->v) * s;
    for (int i = 0; i < 4; i++)
        o->c[i] = a->c[i] + (b->c[i] - a->c[i]) * s;
    o->fog = a->fog + (b->fog - a->fog) * s;
    for (int i = 0; i < 3; i++)
        o->s[i] = a->s[i] + (b->s[i] - a->s[i]) * s;
}

/* A transformed triangle: clip against z > -w, then project and fan out. */
static void clip_triangle(const Target *t, Vtx *in, Clip *cin, bool gouraud)
{
    Vtx out[4];
    Clip cout[4];
    int n = 0;
    for (int i = 0; i < 3; i++) {
        int j = (i + 1) % 3;
        float di = cin[i].z + cin[i].w, dj = cin[j].z + cin[j].w;
        if (di >= 0) {
            out[n] = in[i];
            cout[n++] = cin[i];
        }
        if ((di >= 0) != (dj >= 0) && n < 4) {
            lerp_vertex(&in[i], &cin[i], &in[j], &cin[j], di / (di - dj), &out[n], &cout[n]);
            n++;
        }
    }
    if (n < 3)
        return;
    for (int i = 0; i < n; i++) {
        if (cout[i].w <= 1e-6f)
            return;
        project(&out[i], &cout[i]);
    }
    for (int i = 1; i + 1 < n; i++) {
        /* Keep the last vertex as the flat-shading colour source. */
        Vtx a = out[0], b = out[i], c = out[i + 1];
        if (!gouraud)
            memcpy(a.c, in[2].c, sizeof a.c), memcpy(b.c, in[2].c, sizeof b.c), memcpy(c.c, in[2].c, sizeof c.c),
            memcpy(a.s, in[2].s, sizeof a.s), memcpy(b.s, in[2].s, sizeof b.s), memcpy(c.s, in[2].s, sizeof c.s);
        emit_tri(t, &a, &b, &c, gouraud);
    }
}

/* The set-up every drawn primitive shares (do_prim, do_bezier): the target from the
 * registers, the counters, the high-resolution shadow and the GPU renderer. False:
 * nothing to draw into. */
static bool prim_begin(Target *t, Target *hi, GpuState *gs, bool through)
{
    if (!target(t, through))
        return false;
    g_ge.prims++;
    g_rq.cur[0] = g_rq.cur[1] = -1; /* a new target: queued with this primitive's first job */
    g_rq.direct = false;
    count_prim_into(arg(CMD_FBP) & (PSP_EDRAM_SIZE - 1));
    if (shadow_target(t, hi))
        t->hi = hi;
    if (g_gpu_on) {
        /* A draw into a texture the GPU keeps: hashed again at its next use. */
        gpu_tex_written((uintptr_t)t->fb, (uintptr_t)t->fb + (size_t)t->fbw * (size_t)(t->by1 + 1) * (t->psm == 3 ? 4 : 2));
        /* Step 5: what this primitive reads, and where the software GE draws, must
         * hold the GPU's picture when the buffer was GPU-only. */
        uintptr_t tlo, thi;
        if (t->tex && tex_range(&t->tx, &tlo, &thi) && tlo >= (uintptr_t)g_vram && tlo < (uintptr_t)g_vram + PSP_EDRAM_SIZE)
            psp_gpu_ge_sync_vram((uint32_t)(tlo - (uintptr_t)g_vram), (uint32_t)(thi - tlo));
        if (gpu_begin(t, gs, &t->gpu_only))
            t->gpu = gs;
        if (!t->gpu_only && t->fb >= g_vram && t->fb < g_vram + PSP_EDRAM_SIZE)
            psp_gpu_ge_sync_vram((uint32_t)(t->fb - g_vram), (uint32_t)((size_t)t->fbw * (size_t)(t->by1 + 1) * (t->psm == 3 ? 4 : 2)));
        if (t->gpu_only)
            t->hi = NULL;
    }
    return true;
}

static void do_prim(uint32_t data)
{
    int type = (data >> 16) & 7, count = data & 0xFFFF;
    VFmt f = vfmt(arg(CMD_VTYPE));
    if (f.wgt)
        unsupported("vertex skinning (weights ignored)");
    if (f.morph > 1)
        unsupported("vertex morphing (first set used)");
    if (g_ge.reg[CMD_LOE] & 1)
        unsupported("logic ops");
    if (g_ge.reg[CMD_CTE] & 1)
        unsupported("color test");
    Target t, hi;
    GpuState gs;
    if (count == 0 || !psp_display_draw_wanted() || !prim_begin(&t, &hi, &gs, f.through))
        goto advance;
    const uint8_t *vbase = psp_ge_ptr(g_ge.vaddr);
    const uint8_t *ibase = f.idx ? psp_ge_ptr(g_ge.iaddr) : NULL;
    bool gouraud = (g_ge.reg[CMD_SHADE] & 1) || t.clear;
    Vtx win[3];
    Clip cwin[3];
    int have = 0, emitted = 0;
    Vtx first;
    Clip cfirst;
    for (int i = 0; i < count; i++) {
        int index = i;
        if (f.idx == 1) index = ibase[i];
        else if (f.idx == 2) index = ((const uint16_t *)ibase)[i];
        else if (f.idx == 3) index = (int)((const uint32_t *)ibase)[i];
        Vtx v;
        Clip c = {0, 0, 0, 1};
        decode_vertex(&f, vbase + (size_t)index * f.size * f.morph, &v, &c);
        switch (type) {
        case 0: /* points */
            if (!f.through) {
                if (c.w <= 1e-6f) break;
                project(&v, &c);
            }
            emit(&t, JOB_POINT, &v, NULL, NULL, v.y, v.y);
            break;
        case 1: case 2: /* lines, line strip */
            if (!f.through) {
                if (c.w <= 1e-6f) { have = 0; break; }
                project(&v, &c);
            }
            if (have && (type == 2 || (i & 1)))
                emit(&t, JOB_LINE, &win[0], &v, NULL, fminf(win[0].y, v.y), fmaxf(win[0].y, v.y));
            win[0] = v;
            have = 1;
            break;
        case 6: /* sprites */
            if (!f.through) {
                if (c.w <= 1e-6f) { have = 0; break; }
                project(&v, &c);
            }
            if (i & 1)
                emit(&t, JOB_SPRITE, &win[0], &v, NULL, fminf(win[0].y, v.y), fmaxf(win[0].y, v.y));
            win[0] = v;
            break;
        default: { /* triangles, strip, fan */
            if (type == 5 && i == 0) {
                first = v;
                cfirst = c;
                break;
            }
            Vtx tri[3];
            Clip ctri[3];
            if (type == 3) {
                win[have] = v;
                cwin[have] = c;
                if (++have < 3) break;
                have = 0;
                memcpy(tri, win, sizeof tri);
                memcpy(ctri, cwin, sizeof ctri);
            } else if (type == 4) {
                win[0] = win[1]; cwin[0] = cwin[1];
                win[1] = win[2]; cwin[1] = cwin[2];
                win[2] = v; cwin[2] = c;
                if (++have < 3) break;
                memcpy(tri, win, sizeof tri);
                memcpy(ctri, cwin, sizeof ctri);
                if (emitted++ & 1) { /* keep the winding of odd strip triangles */
                    Vtx s = tri[0]; tri[0] = tri[1]; tri[1] = s;
                    Clip cs = ctri[0]; ctri[0] = ctri[1]; ctri[1] = cs;
                }
            } else {
                win[0] = win[1]; cwin[0] = cwin[1];
                win[1] = v; cwin[1] = c;
                if (++have < 2) break;
                tri[0] = first; ctri[0] = cfirst;
                tri[1] = win[0]; ctri[1] = cwin[0];
                tri[2] = win[1]; ctri[2] = cwin[1];
            }
            if (f.through)
                emit_tri(&t, &tri[0], &tri[1], &tri[2], gouraud);
            else
                clip_triangle(&t, tri, ctri, gouraud);
            break;
        }
        }
    }
advance:
    if (f.idx)
        g_ge.iaddr += (uint32_t)count * (f.idx == 1 ? 1 : f.idx == 2 ? 2 : 4);
    else
        g_ge.vaddr += (uint32_t)count * f.size * f.morph;
}

/* A Bezier patch (BEZIER, sceGuDrawBezier): a grid of ucount x vcount control
 * vertices, u along a row, read as do_prim reads vertices (indexed or not). Each
 * 4 x 4 block that starts at a multiple of 3 is one cubic patch; PSUB gives how
 * many steps each patch is cut into along u (bits 0-7) and v (bits 8-15), and
 * PPRIM (bits 0-1) whether the cells are drawn as triangles (0), lines (1) or
 * points (2). The port blends the control vertices after their transform (a
 * linear map, so the positions come out as if blended first), and so blends their
 * lit colours too: lit patches are shaded from the control points' normals, a
 * simplification (not compared with a PSP). No texture coordinates in the vertices:
 * the patch's own (u, v), 0..1 across the whole grid. */
static void bezier_weights(float t, float w[4])
{
    float s = 1.0f - t;
    w[0] = s * s * s;
    w[1] = 3.0f * t * s * s;
    w[2] = 3.0f * t * t * s;
    w[3] = t * t * t;
}

static void do_bezier(uint32_t data)
{
    int ucount = (int)(data & 0xFF), vcount = (int)((data >> 8) & 0xFF);
    int udiv = (int)(arg(CMD_PSUB) & 0xFF), vdiv = (int)((arg(CMD_PSUB) >> 8) & 0xFF);
    int pprim = (int)(arg(CMD_PPRIM) & 3);
    VFmt f = vfmt(arg(CMD_VTYPE));
    int count = ucount * vcount;
    if (f.wgt)
        unsupported("vertex skinning (weights ignored)");
    if (f.morph > 1)
        unsupported("vertex morphing (first set used)");
    if (f.through)
        unsupported("Bezier patches in through mode");
    Target t, hi;
    GpuState gs;
    if (f.through || ucount < 4 || vcount < 4 || udiv < 1 || vdiv < 1 || count > 64 * 64 ||
        !psp_display_draw_wanted() || !prim_begin(&t, &hi, &gs, false))
        goto advance;
    const uint8_t *vbase = psp_ge_ptr(g_ge.vaddr);
    const uint8_t *ibase = f.idx ? psp_ge_ptr(g_ge.iaddr) : NULL;
    bool gouraud = (g_ge.reg[CMD_SHADE] & 1) || t.clear;
    Vtx *cv = SDL_malloc((size_t)count * sizeof *cv);
    Clip *cc = SDL_malloc((size_t)count * sizeof *cc);
    Vtx *gv = SDL_malloc((size_t)(udiv + 1) * (size_t)(vdiv + 1) * sizeof *gv);
    Clip *gc = SDL_malloc((size_t)(udiv + 1) * (size_t)(vdiv + 1) * sizeof *gc);
    if (!cv || !cc || !gv || !gc)
        goto done;
    for (int i = 0; i < count; i++) {
        int index = i;
        if (f.idx == 1) index = ibase[i];
        else if (f.idx == 2) index = ((const uint16_t *)ibase)[i];
        else if (f.idx == 3) index = (int)((const uint32_t *)ibase)[i];
        cc[i] = (Clip){0, 0, 0, 1};
        decode_vertex(&f, vbase + (size_t)index * f.size * f.morph, &cv[i], &cc[i]);
    }
    int pu_n = (ucount - 1) / 3, pv_n = (vcount - 1) / 3;
    for (int pv = 0; pv < pv_n; pv++) {
        for (int pu = 0; pu < pu_n; pu++) {
            /* the patch's points: (udiv + 1) x (vdiv + 1) */
            for (int b = 0; b <= vdiv; b++) {
                float wv[4];
                bezier_weights((float)b / (float)vdiv, wv);
                for (int a = 0; a <= udiv; a++) {
                    float wu[4];
                    bezier_weights((float)a / (float)udiv, wu);
                    Vtx v;
                    Clip c = {0, 0, 0, 0};
                    memset(&v, 0, sizeof v);
                    for (int j = 0; j < 4; j++) {
                        for (int i = 0; i < 4; i++) {
                            int k = (pv * 3 + j) * ucount + pu * 3 + i;
                            float w = wu[i] * wv[j];
                            const Vtx *s = &cv[k];
                            v.u += w * s->u;
                            v.v += w * s->v;
                            for (int n = 0; n < 4; n++)
                                v.c[n] += w * s->c[n];
                            v.fog += w * s->fog;
                            for (int n = 0; n < 3; n++)
                                v.s[n] += w * s->s[n];
                            c.x += w * cc[k].x;
                            c.y += w * cc[k].y;
                            c.z += w * cc[k].z;
                            c.w += w * cc[k].w;
                        }
                    }
                    if (!f.tc) {
                        v.u = ((float)(pu * udiv + a) / (float)(pu_n * udiv)) * f24(arg(CMD_SU)) + f24(arg(CMD_TU));
                        v.v = ((float)(pv * vdiv + b) / (float)(pv_n * vdiv)) * f24(arg(CMD_SV)) + f24(arg(CMD_TV));
                    }
                    gv[b * (udiv + 1) + a] = v;
                    gc[b * (udiv + 1) + a] = c;
                }
            }
            for (int b = 0; b <= vdiv; b++) {
                for (int a = 0; a <= udiv; a++) {
                    int k00 = b * (udiv + 1) + a;
                    if (pprim == 2) { /* points */
                        Vtx v = gv[k00];
                        if (gc[k00].w <= 1e-6f)
                            continue;
                        project(&v, &gc[k00]);
                        emit(&t, JOB_POINT, &v, NULL, NULL, v.y, v.y);
                        continue;
                    }
                    if (pprim == 1) { /* lines: each point to the next along u and v */
                        for (int e = 0; e < 2; e++) {
                            if ((e == 0 && a == udiv) || (e == 1 && b == vdiv))
                                continue;
                            int k1 = e == 0 ? k00 + 1 : k00 + udiv + 1;
                            if (gc[k00].w <= 1e-6f || gc[k1].w <= 1e-6f)
                                continue;
                            Vtx p0 = gv[k00], p1 = gv[k1];
                            project(&p0, &gc[k00]);
                            project(&p1, &gc[k1]);
                            emit(&t, JOB_LINE, &p0, &p1, NULL, fminf(p0.y, p1.y), fmaxf(p0.y, p1.y));
                        }
                        continue;
                    }
                    if (a == udiv || b == vdiv)
                        continue;
                    int k10 = k00 + 1, k01 = k00 + udiv + 1, k11 = k01 + 1;
                    Vtx tri[3];
                    Clip ctri[3];
                    tri[0] = gv[k00]; ctri[0] = gc[k00];
                    tri[1] = gv[k10]; ctri[1] = gc[k10];
                    tri[2] = gv[k01]; ctri[2] = gc[k01];
                    clip_triangle(&t, tri, ctri, gouraud);
                    tri[0] = gv[k10]; ctri[0] = gc[k10];
                    tri[1] = gv[k11]; ctri[1] = gc[k11];
                    tri[2] = gv[k01]; ctri[2] = gc[k01];
                    clip_triangle(&t, tri, ctri, gouraud);
                }
            }
        }
    }
done:
    SDL_free(cv);
    SDL_free(cc);
    SDL_free(gv);
    SDL_free(gc);
advance:
    if (f.idx)
        g_ge.iaddr += (uint32_t)count * (f.idx == 1 ? 1 : f.idx == 2 ? 2 : 4);
    else
        g_ge.vaddr += (uint32_t)count * f.size * f.morph;
}

static void do_transfer(void)
{
    int bpp = (g_ge.reg[CMD_TRXKICK] & 1) ? 4 : 2;
    uint32_t src = arg(CMD_TRXSBP) | (g_ge.reg[CMD_TRXSBW] & 0xFF0000) << 8;
    uint32_t dst = arg(CMD_TRXDBP) | (g_ge.reg[CMD_TRXDBW] & 0xFF0000) << 8;
    int sw = g_ge.reg[CMD_TRXSBW] & 0x7FF, dw = g_ge.reg[CMD_TRXDBW] & 0x7FF;
    int sx = arg(CMD_TRXSPOS) & 0x3FF, sy = (arg(CMD_TRXSPOS) >> 10) & 0x3FF;
    int dx = arg(CMD_TRXDPOS) & 0x3FF, dy = (arg(CMD_TRXDPOS) >> 10) & 0x3FF;
    int w = (arg(CMD_TRXSIZE) & 0x3FF) + 1, h = ((arg(CMD_TRXSIZE) >> 10) & 0x3FF) + 1;
    const uint8_t *s = psp_ge_ptr(src);
    uint8_t *d = psp_ge_ptr(dst);
    if (g_gpu_on && s >= g_vram && s < g_vram + PSP_EDRAM_SIZE)
        psp_gpu_ge_sync_vram((uint32_t)(s - g_vram) + (uint32_t)((sy * sw + sx) * bpp),
                             (uint32_t)(((h - 1) * sw + w) * bpp));
    for (int y = 0; y < h; y++)
        memmove(d + ((size_t)(dy + y) * dw + dx) * bpp, s + ((size_t)(sy + y) * sw + sx) * bpp, (size_t)w * bpp);
    shadow_transfer(d, dw, bpp, dx, dy, w, h);
    if (g_gpu_on)
        gpu_tex_written((uintptr_t)d + (uintptr_t)((dy * dw + dx) * bpp),
                        (uintptr_t)d + (uintptr_t)(((dy + h - 1) * dw + dx + w) * bpp));
    if (g_gpu_on && d >= g_vram && d < g_vram + PSP_EDRAM_SIZE)
        psp_gpu_ge_reload((uint32_t)(d - g_vram) + (uint32_t)((dy * dw + dx) * bpp),
                          (uint32_t)(((h - 1) * dw + w) * bpp));
}

/* ---- list execution ---- */

typedef struct GeList {
    int id;
    bool used, done;
    uint32_t start, pc, stall;
    uint32_t stack[32];
    int sp;
    int cbid;
    void *arg;
} GeList;

#define MAX_LISTS 16
static GeList g_lists[MAX_LISTS];
static int g_next_list_id = 1;
static PspGeCallbackData g_callbacks[16];
static bool g_callback_used[16];

static const char *const k_cmd_names[256] = {
    [0x00] = "NOP", [0x01] = "VADDR", [0x02] = "IADDR", [0x04] = "PRIM", [0x05] = "BEZIER",
    [0x06] = "SPLINE", [0x07] = "BBOX", [0x08] = "JUMP", [0x09] = "BJUMP", [0x0A] = "CALL",
    [0x0B] = "RET", [0x0C] = "END", [0x0E] = "SIGNAL", [0x0F] = "FINISH", [0x10] = "BASE",
    [0x12] = "VTYPE", [0x13] = "OFFSETADDR", [0x14] = "ORIGIN", [0x15] = "REGION1", [0x16] = "REGION2",
    [0x17] = "LTE", [0x18] = "LTE0", [0x19] = "LTE1", [0x1A] = "LTE2", [0x1B] = "LTE3", [0x1C] = "CPE",
    [0x1D] = "BCE", [0x1E] = "TME", [0x1F] = "FGE", [0x20] = "DTE", [0x21] = "ABE", [0x22] = "ATE",
    [0x23] = "ZTE", [0x24] = "STE", [0x25] = "AAE", [0x26] = "PCE", [0x27] = "CTE", [0x28] = "LOE",
    [0x36] = "PSUB", [0x38] = "PFACE", [0x3A] = "WMS", [0x3B] = "WORLD", [0x3C] = "VMS", [0x3D] = "VIEW",
    [0x3E] = "PMS", [0x3F] = "PROJ", [0x40] = "TMS", [0x41] = "TMATRIX", [0x42] = "SX", [0x43] = "SY",
    [0x44] = "SZ", [0x45] = "TX", [0x46] = "TY", [0x47] = "TZ", [0x48] = "SU", [0x49] = "SV",
    [0x4A] = "TU", [0x4B] = "TV", [0x4C] = "OFFSETX", [0x4D] = "OFFSETY", [0x50] = "SHADE",
    [0x51] = "RNORM", [0x53] = "CMAT", [0x54] = "EMC", [0x55] = "AMC", [0x56] = "DMC", [0x57] = "SMC",
    [0x58] = "AMA", [0x5B] = "SPOW", [0x5C] = "ALC", [0x5D] = "ALA", [0x5E] = "LMODE", [0x9B] = "FFACE",
    [0x9C] = "FBP", [0x9D] = "FBW", [0x9E] = "ZBP", [0x9F] = "ZBW", [0xA0] = "TBP0", [0xA8] = "TBW0",
    [0xB0] = "CBP", [0xB1] = "CBPH", [0xB2] = "TRXSBP", [0xB3] = "TRXSBW", [0xB4] = "TRXDBP",
    [0xB5] = "TRXDBW", [0xB8] = "TSIZE0", [0xC0] = "TMAP", [0xC1] = "TSHADE", [0xC2] = "TMODE",
    [0xC3] = "TPF", [0xC4] = "CLOAD", [0xC5] = "CLUT", [0xC6] = "TFLT", [0xC7] = "TWRAP",
    [0xC8] = "TLEVEL", [0xC9] = "TFUNC", [0xCA] = "TEC", [0xCB] = "TFLUSH", [0xCC] = "TSYNC",
    [0xCD] = "FOG1", [0xCE] = "FOG2", [0xCF] = "FC", [0xD0] = "TSLOPE", [0xD2] = "FPF", [0xD3] = "CMODE",
    [0xD4] = "SCISSOR1", [0xD5] = "SCISSOR2", [0xD6] = "MINZ", [0xD7] = "MAXZ", [0xD8] = "CTST",
    [0xD9] = "CREF", [0xDA] = "CMSK", [0xDB] = "ATST", [0xDC] = "STST", [0xDD] = "SOP", [0xDE] = "ZTST",
    [0xDF] = "ALPHA", [0xE0] = "SFIX", [0xE1] = "DFIX", [0xE2] = "DITH1", [0xE3] = "DITH2",
    [0xE4] = "DITH3", [0xE5] = "DITH4", [0xE6] = "LOP", [0xE7] = "ZMSK", [0xE8] = "PMSKC",
    [0xE9] = "PMSKA", [0xEA] = "TRXKICK", [0xEB] = "TRXSPOS", [0xEC] = "TRXDPOS", [0xEE] = "TRXSIZE",
};

static uint32_t list_target(uint32_t a)
{
    return ((g_ge.reg[CMD_BASE] & 0xFF0000) << 8 | a) + (arg(CMD_OFFSETADDR) << 8);
}

static void run_list_queued(GeList *l);

/* Runs a list until it ends or reaches its stall address; then every primitive it
 * queued has been drawn. */
static void run_list(GeList *l)
{
    shadow_before_list();
    run_list_queued(l);
    raster_flush();
    shadow_after_list();
    if (g_gpu_on) {
        psp_gpu_ge_end_list();
        g_gpu_list_gen++;
    }
}

static void run_list_queued(GeList *l)
{
    while (!l->done) {
        if (l->stall && l->pc == l->stall)
            return;
        uint32_t op = *(const uint32_t *)psp_ge_ptr(l->pc);
        l->pc += 4;
        int cmd = op >> 24;
        uint32_t a = op & 0xFFFFFF;
        if (g_ge_trace)
            SDL_Log("[ge] %08X %-10s %06X", (unsigned)(l->pc - 4), k_cmd_names[cmd] ? k_cmd_names[cmd] : "?",
                    (unsigned)a);
        switch (cmd) {
        case CMD_VADDR: g_ge.vaddr = list_target(a); break;
        case CMD_IADDR: g_ge.iaddr = list_target(a); break;
        case CMD_PRIM: g_ge.reg[cmd] = op; do_prim(a); break;
        case CMD_BEZIER: do_bezier(a); break;
        case CMD_SPLINE: unsupported("spline patches"); break;
        case CMD_JUMP: l->pc = list_target(a) & ~3u; break;
        case CMD_BJUMP: break; /* bounding boxes always pass */
        case CMD_CALL:
            if (l->sp < 32) {
                l->stack[l->sp++] = l->pc;
                l->pc = list_target(a) & ~3u;
            }
            break;
        case CMD_RET:
            if (l->sp > 0)
                l->pc = l->stack[--l->sp];
            break;
        case CMD_END:
            l->done = true;
            break;
        case CMD_SIGNAL:
            raster_flush();
            if (l->cbid >= 0 && l->cbid < 16 && g_callback_used[l->cbid] && g_callbacks[l->cbid].signal_func)
                g_callbacks[l->cbid].signal_func(a & 0xFFFF, g_callbacks[l->cbid].signal_arg);
            break;
        case CMD_FINISH:
            raster_flush();
            if (l->cbid >= 0 && l->cbid < 16 && g_callback_used[l->cbid] && g_callbacks[l->cbid].finish_func)
                g_callbacks[l->cbid].finish_func(a & 0xFFFF, g_callbacks[l->cbid].finish_arg);
            break;
        case CMD_WMS: g_ge.world_i = a % 12; break;
        case CMD_WORLD: g_ge.world[g_ge.world_i] = f24(a); g_ge.world_i = (g_ge.world_i + 1) % 12; break;
        case CMD_VMS: g_ge.view_i = a % 12; break;
        case CMD_VIEW: g_ge.view[g_ge.view_i] = f24(a); g_ge.view_i = (g_ge.view_i + 1) % 12; break;
        case CMD_PMS: g_ge.proj_i = a % 16; break;
        case CMD_PROJ: g_ge.proj[g_ge.proj_i] = f24(a); g_ge.proj_i = (g_ge.proj_i + 1) % 16; break;
        case CMD_TMS: g_ge.tmat_i = a % 12; break;
        case CMD_TMATRIX: g_ge.tmat[g_ge.tmat_i] = f24(a); g_ge.tmat_i = (g_ge.tmat_i + 1) % 12; break;
        case CMD_CLOAD: {
            uint32_t addr = arg(CMD_CBP) | (g_ge.reg[CMD_CBPH] & 0xFF0000) << 8;
            uint32_t bytes = (a & 0x3F) * 32;
            const uint8_t *cp = psp_ge_ptr(addr);
            if (g_gpu_on && cp >= g_vram && cp < g_vram + PSP_EDRAM_SIZE)
                psp_gpu_ge_sync_vram((uint32_t)(cp - g_vram), bytes);
            memcpy(g_ge.clut, psp_ge_ptr(addr), bytes > sizeof g_ge.clut ? sizeof g_ge.clut : bytes);
            g_clut_gen++; /* the decoded table is stale */
            break;
        }
        case CMD_TRXKICK: g_ge.reg[cmd] = op; raster_flush(); do_transfer(); break;
        default: g_ge.reg[cmd] = op; break;
        }
    }
}

static void ge_init_once(void)
{
    static SDL_InitState state;
    if (!SDL_ShouldInit(&state))
        return;
    g_ge_lock = SDL_CreateMutex();
    /* Identity matrices and a full-screen scissor until a list sets them. */
    g_ge.world[0] = g_ge.world[4] = g_ge.world[8] = 1;
    g_ge.view[0] = g_ge.view[4] = g_ge.view[8] = 1;
    g_ge.proj[0] = g_ge.proj[5] = g_ge.proj[10] = g_ge.proj[15] = 1;
    g_ge.reg[CMD_SCISSOR2] = CMD_SCISSOR2 << 24 | 479 | 271 << 10;
    SDL_SetInitialized(&state, true);
}

static int enqueue(const void *list, void *stall, int cbid, void *argp, bool head)
{
    ge_init_once();
    SDL_LockMutex(g_ge_lock);
    GeList *l = NULL;
    for (int i = 0; i < MAX_LISTS && !l; i++)
        if (!g_lists[i].used || g_lists[i].done)
            l = &g_lists[i];
    int r;
    if (!l) {
        r = (int32_t)0x80000021; /* SCE_KERNEL_ERROR_LIST_FULL-ish */
    } else {
        memset(l, 0, sizeof *l);
        l->used = true;
        l->id = g_next_list_id++ & 0x7FFFFFFF;
        l->start = l->pc = (uint32_t)(uintptr_t)list;
        l->stall = (uint32_t)(uintptr_t)stall;
        l->cbid = cbid;
        l->arg = argp;
        uint64_t t0 = PERF_BEGIN();
        run_list(l);
        psp_perf_end(PERF_GE, t0);
        r = l->id;
    }
    SDL_UnlockMutex(g_ge_lock);
    return r;
}

/* ---- imports ---- */

void *sceGeEdramGetAddr(void)
{
    PSP_TRACE_PTR(g_vram, NULL);
    return g_vram;
}

uint32_t sceGeEdramGetSize(void)
{
    PSP_TRACE(PSP_EDRAM_SIZE, NULL);
    return PSP_EDRAM_SIZE;
}

int32_t sceGeListEnQueue(const void *list, void *stall, int cbid, void *argp)
{
    int32_t r = enqueue(list, stall, cbid, argp, false);
    PSP_TRACE(r, "%p, %p, %d, %p", list, stall, cbid, argp);
    return r;
}

int32_t sceGeListEnQueueHead(const void *list, void *stall, int cbid, void *argp)
{
    int32_t r = enqueue(list, stall, cbid, argp, true);
    PSP_TRACE(r, "%p, %p, %d, %p", list, stall, cbid, argp);
    return r;
}

int32_t sceGeListUpdateStallAddr(int qid, void *stall)
{
    ge_init_once();
    SDL_LockMutex(g_ge_lock);
    int32_t r = (int32_t)0x80000100; /* invalid id */
    for (int i = 0; i < MAX_LISTS; i++)
        if (g_lists[i].used && g_lists[i].id == qid) {
            g_lists[i].stall = (uint32_t)(uintptr_t)stall;
            uint64_t t0 = PERF_BEGIN();
            run_list(&g_lists[i]);
            psp_perf_end(PERF_GE, t0);
            r = 0;
            break;
        }
    SDL_UnlockMutex(g_ge_lock);
    PSP_TRACE(r, "%d, %p", qid, stall);
    return r;
}

int32_t sceGeListSync(int qid, int sync_type)
{
    /* Lists run to their stall address when queued, so they are always idle here:
     * 0 = completed, 2 = stalled waiting for more commands. */
    ge_init_once();
    SDL_LockMutex(g_ge_lock);
    int32_t r = 0;
    for (int i = 0; i < MAX_LISTS; i++)
        if (g_lists[i].used && g_lists[i].id == qid && !g_lists[i].done)
            r = sync_type == 1 ? 2 : 0;
    SDL_UnlockMutex(g_ge_lock);
    PSP_TRACE(r, "%d, %d", qid, sync_type);
    return r;
}

int32_t sceGeDrawSync(int sync_type)
{
    PSP_TRACE(0, "%d", sync_type);
    return 0;
}

int32_t sceGeSetCallback(PspGeCallbackData *cb)
{
    ge_init_once();
    int32_t r = (int32_t)0x80000022;
    SDL_LockMutex(g_ge_lock);
    for (int i = 0; i < 16; i++)
        if (!g_callback_used[i]) {
            g_callback_used[i] = true;
            g_callbacks[i] = cb ? *cb : (PspGeCallbackData){0};
            r = i;
            break;
        }
    SDL_UnlockMutex(g_ge_lock);
    PSP_TRACE(r, "%p", (void *)cb);
    return r;
}

int32_t sceGeUnsetCallback(int cbid)
{
    ge_init_once();
    int32_t r = (int32_t)0x80000100;
    SDL_LockMutex(g_ge_lock);
    if (cbid >= 0 && cbid < 16 && g_callback_used[cbid]) {
        g_callback_used[cbid] = false;
        r = 0;
    }
    SDL_UnlockMutex(g_ge_lock);
    PSP_TRACE(r, "%d", cbid);
    return r;
}

int32_t sceGeBreak(int mode, void *param)
{
    PSP_TRACE(0, "%d, %p", mode, param);
    return 0;
}

int32_t sceGeContinue(void)
{
    PSP_TRACE(0, NULL);
    return 0;
}

uint32_t psp_ge_stats_prims(void)
{
    return g_ge.prims;
}

uint32_t psp_ge_stats_pixels(void)
{
    return g_ge.pixels;
}
