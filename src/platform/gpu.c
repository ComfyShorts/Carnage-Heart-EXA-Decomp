/* The GPU renderer (see gpu.h). */
#include "gpu.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "ge.h"
#include "psp_shim.h"
#include "shaders/gen/box_frag.h"
#include "shaders/gen/fx_depth_frag.h"
#include "shaders/gen/fx_over_frag.h"
#include "shaders/gen/ge_frag.h"
#include "shaders/gen/ge_vert.h"
#include "shaders/gen/post_frag.h"
#include "shaders/gen/present_frag.h"
#include "shaders/gen/present_vert.h"

static struct {
    SDL_GPUDevice *dev;
    SDL_Renderer *renderer;
    SDL_GPUGraphicsPipeline *present;
    SDL_GPUGraphicsPipeline *box;    /* box.frag: a picture n times smaller, averaged */
    SDL_GPUGraphicsPipeline *post;   /* post.frag: the picture effects */
    SDL_GPUSampler *nearest, *linear;
    SDL_GPUTexture *src, *dst;       /* the uploaded picture, and the shader's output */
    SDL_GPUTransferBuffer *upload;
    SDL_Texture *shown;              /* dst, as the renderer's texture */
    int w, h;
    /* The picture effects (psp_gpu_set_post): post.frag's uniforms, and the GPU
     * picture with them applied, at the size of the picture shown. */
    SDL_AtomicInt post_on;
    float post_u[12];
    SDL_GPUTexture *post_tex;
    SDL_Texture *post_shown;
    int post_w, post_h;
} g;

static SDL_GPUShader *shader(const unsigned char *code, size_t size, SDL_GPUShaderStage stage, int samplers,
                             int uniforms)
{
    SDL_GPUShaderCreateInfo ci = {
        .code_size = size,
        .code = code,
        .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = stage,
        .num_samplers = (Uint32)samplers,
        .num_uniform_buffers = (Uint32)uniforms,
    };
    return SDL_CreateGPUShader(g.dev, &ci);
}

static bool make_pipeline(void)
{
    SDL_GPUShader *vs = shader(k_present_vert_spv, sizeof k_present_vert_spv, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    SDL_GPUShader *fs = shader(k_present_frag_spv, sizeof k_present_frag_spv, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
    if (!vs || !fs) {
        SDL_Log("[gpu] shaders failed: %s", SDL_GetError());
        if (vs) SDL_ReleaseGPUShader(g.dev, vs);
        if (fs) SDL_ReleaseGPUShader(g.dev, fs);
        return false;
    }
    SDL_GPUColorTargetDescription target = {.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM};
    SDL_GPUGraphicsPipelineCreateInfo pi = {
        .vertex_shader = vs,
        .fragment_shader = fs,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .target_info = {.color_target_descriptions = &target, .num_color_targets = 1},
    };
    g.present = SDL_CreateGPUGraphicsPipeline(g.dev, &pi);
    SDL_ReleaseGPUShader(g.dev, fs);
    fs = shader(k_box_frag_spv, sizeof k_box_frag_spv, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (fs) {
        pi.fragment_shader = fs;
        g.box = SDL_CreateGPUGraphicsPipeline(g.dev, &pi);
        SDL_ReleaseGPUShader(g.dev, fs);
    }
    fs = shader(k_post_frag_spv, sizeof k_post_frag_spv, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (fs) {
        pi.fragment_shader = fs;
        g.post = SDL_CreateGPUGraphicsPipeline(g.dev, &pi);
        SDL_ReleaseGPUShader(g.dev, fs);
    }
    SDL_ReleaseGPUShader(g.dev, vs);
    if (!g.present || !g.box || !g.post) {
        SDL_Log("[gpu] pipeline failed: %s", SDL_GetError());
        return false;
    }
    SDL_GPUSamplerCreateInfo si = {
        .min_filter = SDL_GPU_FILTER_NEAREST,
        .mag_filter = SDL_GPU_FILTER_NEAREST,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
    };
    g.nearest = SDL_CreateGPUSampler(g.dev, &si);
    si.min_filter = si.mag_filter = SDL_GPU_FILTER_LINEAR;
    g.linear = SDL_CreateGPUSampler(g.dev, &si);
    return g.nearest && g.linear;
}

bool psp_gpu_init(SDL_Window *window, SDL_Renderer **renderer)
{
    /* SPIR-V shaders: SDL picks Vulkan (on Windows and Linux). */
    g.dev = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, NULL);
    if (!g.dev) {
        SDL_Log("[gpu] no GPU device (Vulkan): %s", SDL_GetError());
        return false;
    }
    g.renderer = SDL_CreateGPURenderer(g.dev, window);
    if (!g.renderer || !make_pipeline()) {
        SDL_Log("[gpu] can't use the GPU device: %s", SDL_GetError());
        psp_gpu_shutdown();
        return false;
    }
    *renderer = g.renderer;
    SDL_Log("[gpu] GPU device: %s (it draws what it can of the game; the CPU draws the rest)",
            SDL_GetGPUDeviceDriver(g.dev));
    return true;
}

static void free_post(void)
{
    if (g.post_shown) SDL_DestroyTexture(g.post_shown);
    if (g.post_tex) SDL_ReleaseGPUTexture(g.dev, g.post_tex);
    g.post_shown = NULL;
    g.post_tex = NULL;
    g.post_w = g.post_h = 0;
}

static void free_textures(void)
{
    if (g.shown) SDL_DestroyTexture(g.shown);
    if (g.src) SDL_ReleaseGPUTexture(g.dev, g.src);
    if (g.dst) SDL_ReleaseGPUTexture(g.dev, g.dst);
    if (g.upload) SDL_ReleaseGPUTransferBuffer(g.dev, g.upload);
    g.shown = NULL;
    g.src = g.dst = NULL;
    g.upload = NULL;
    g.w = g.h = 0;
}

static void ge_shutdown(void);

void psp_gpu_shutdown(void)
{
    if (!g.dev)
        return;
    SDL_WaitForGPUIdle(g.dev);
    ge_shutdown();
    free_textures();
    free_post();
    if (g.present) SDL_ReleaseGPUGraphicsPipeline(g.dev, g.present);
    if (g.box) SDL_ReleaseGPUGraphicsPipeline(g.dev, g.box);
    if (g.post) SDL_ReleaseGPUGraphicsPipeline(g.dev, g.post);
    if (g.nearest) SDL_ReleaseGPUSampler(g.dev, g.nearest);
    if (g.linear) SDL_ReleaseGPUSampler(g.dev, g.linear);
    /* The renderer goes first (the platform destroys it), then the device. */
    if (g.renderer) SDL_DestroyRenderer(g.renderer);
    SDL_DestroyGPUDevice(g.dev);
    memset(&g, 0, sizeof g);
}

bool psp_gpu_active(void) { return g.dev != NULL; }

const char *psp_gpu_driver(void) { return g.dev ? SDL_GetGPUDeviceDriver(g.dev) : NULL; }

static bool make_textures(int w, int h)
{
    free_textures();
    SDL_GPUTextureCreateInfo ti = {
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = (Uint32)w,
        .height = (Uint32)h,
        .layer_count_or_depth = 1,
        .num_levels = 1,
    };
    g.src = SDL_CreateGPUTexture(g.dev, &ti);
    ti.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    g.dst = SDL_CreateGPUTexture(g.dev, &ti);
    SDL_GPUTransferBufferCreateInfo bi = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = (Uint32)(w * h * 4)};
    g.upload = SDL_CreateGPUTransferBuffer(g.dev, &bi);
    if (!g.src || !g.dst || !g.upload)
        return false;
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
    SDL_SetPointerProperty(p, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, g.dst);
    g.shown = SDL_CreateTextureWithProperties(g.renderer, p);
    SDL_DestroyProperties(p);
    if (!g.shown)
        return false;
    g.w = w;
    g.h = h;
    return true;
}

/* post.frag's uniforms for a w x h picture. */
static void push_post(SDL_GPUCommandBuffer *cb, int w, int h)
{
    float u[12];
    memcpy(u, g.post_u, sizeof u);
    u[0] = (float)w;
    u[1] = (float)h;
    u[2] = 1.0f / (float)w;
    u[3] = 1.0f / (float)h;
    SDL_PushGPUFragmentUniformData(cb, 0, u, sizeof u);
}

void psp_gpu_set_post(int brightness, int contrast, int gamma, int saturation, int sharpen, bool fxaa)
{
    bool on = brightness || contrast != 100 || gamma != 100 || saturation != 100 || sharpen || fxaa;
    /* Set on the main thread, read there too (psp_gpu_picture, psp_gpu_ge_shown). */
    g.post_u[4] = (float)brightness / 100.0f;
    g.post_u[5] = (float)contrast / 100.0f;
    g.post_u[6] = (float)saturation / 100.0f;
    g.post_u[7] = gamma > 0 ? 100.0f / (float)gamma : 1.0f;
    g.post_u[8] = (float)sharpen / 100.0f;
    g.post_u[9] = fxaa ? 1.0f : 0.0f;
    g.post_u[10] = g.post_u[11] = 0;
    SDL_SetAtomicInt(&g.post_on, on);
}

/* The picture effects applied to `src` (w x h) into the post texture, which is
 * returned as the renderer's texture; NULL on failure (show `src` as it is). */
static SDL_Texture *post_pass(SDL_GPUTexture *src, int w, int h)
{
    if ((w != g.post_w || h != g.post_h) || !g.post_shown) {
        free_post();
        SDL_GPUTextureCreateInfo ti = {.type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                       .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                       .width = (Uint32)w, .height = (Uint32)h, .layer_count_or_depth = 1,
                                       .num_levels = 1};
        g.post_tex = SDL_CreateGPUTexture(g.dev, &ti);
        if (!g.post_tex)
            return NULL;
        SDL_PropertiesID p = SDL_CreateProperties();
        SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);
        SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
        SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
        SDL_SetPointerProperty(p, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, g.post_tex);
        g.post_shown = SDL_CreateTextureWithProperties(g.renderer, p);
        SDL_DestroyProperties(p);
        if (!g.post_shown) {
            free_post();
            return NULL;
        }
        SDL_SetTextureBlendMode(g.post_shown, SDL_BLENDMODE_NONE);
        g.post_w = w;
        g.post_h = h;
    }
    SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(g.dev);
    if (!cb)
        return NULL;
    SDL_GPUColorTargetInfo ct = {.texture = g.post_tex, .load_op = SDL_GPU_LOADOP_DONT_CARE,
                                 .store_op = SDL_GPU_STOREOP_STORE};
    SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cb, &ct, 1, NULL);
    if (!rp) {
        SDL_CancelGPUCommandBuffer(cb);
        return NULL;
    }
    SDL_BindGPUGraphicsPipeline(rp, g.post);
    SDL_GPUTextureSamplerBinding sb = {.texture = src, .sampler = g.linear};
    SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
    push_post(cb, w, h);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    SDL_SubmitGPUCommandBuffer(cb);
    return g.post_shown;
}

SDL_Texture *psp_gpu_picture(const uint32_t *rgba, int w, int h)
{
    if (!g.dev)
        return NULL;
    if ((w != g.w || h != g.h) && !make_textures(w, h)) {
        SDL_Log("[gpu] picture textures failed: %s", SDL_GetError());
        free_textures();
        return NULL;
    }
    void *map = SDL_MapGPUTransferBuffer(g.dev, g.upload, true);
    if (!map)
        return NULL;
    memcpy(map, rgba, (size_t)w * h * 4);
    SDL_UnmapGPUTransferBuffer(g.dev, g.upload);
    SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(g.dev);
    if (!cb)
        return NULL;
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTextureTransferInfo from = {.transfer_buffer = g.upload, .pixels_per_row = (Uint32)w};
    SDL_GPUTextureRegion to = {.texture = g.src, .w = (Uint32)w, .h = (Uint32)h, .d = 1};
    SDL_UploadToGPUTexture(cp, &from, &to, true);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUColorTargetInfo ct = {.texture = g.dst, .load_op = SDL_GPU_LOADOP_DONT_CARE,
                                 .store_op = SDL_GPU_STOREOP_STORE};
    SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cb, &ct, 1, NULL);
    /* The picture effects, when on, in the same pass (else a plain copy). */
    bool post = SDL_GetAtomicInt(&g.post_on) != 0;
    SDL_BindGPUGraphicsPipeline(rp, post ? g.post : g.present);
    SDL_GPUTextureSamplerBinding sb = {.texture = g.src, .sampler = post ? g.linear : g.nearest};
    SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
    if (post)
        push_post(cb, w, h);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    SDL_SubmitGPUCommandBuffer(cb);
    return g.shown;
}

/* ---- Step 2: the GE's primitives on the GPU ---- */

#define GT_W 480
#define GT_H 272
#define MAX_GT 4
#define MAX_PIPES 128

typedef struct GTarget {
    uint32_t fbp;
    int psm, fbw, scale;
    int aa;                  /* anti-aliasing: scale = internal resolution x aa */
    SDL_GPUTexture *color, *depth;
    SDL_GPUTexture *resolved; /* with aa > 1: color averaged down to the internal resolution */
    /* See-through effects drawn smaller (fx_run): their colour + transmittance, and the
     * scene's depth shrunk to that size; fx_w x fx_h. */
    SDL_GPUTexture *fx_color, *fx_depth;
    int fx_w, fx_h;
    SDL_Texture *shown;      /* the renderer's wrapper (main thread) */
    const uint8_t *vram;     /* the 1x buffer in VRAM */
    uint8_t *mirror;         /* its rows 0..GT_H-1 as the GE last left them */
    int unsup;               /* primitives the GPU couldn't draw since the last full clear */
    bool fresh_depth;        /* depth not cleared yet */
    bool touched;            /* drawn into in this display list */
    float clr_x0, clr_y0, clr_x1, clr_y1; /* the clear primitives just drawn, together */
    uint32_t checked, used;  /* display list generations */
    /* Step 5: the software GE skips this buffer (GPU-only) in frames after enough frames
     * in a row the GPU could draw whole; VRAM is then stale until copied back. */
    bool gpu_only, stale;
    bool frame_ended;        /* displayed since its last draw: the next draw starts a frame */
    int clean;               /* frames in a row with nothing the GPU couldn't draw */
} GTarget;

typedef struct Batch {
    GTarget *t;
    int pipe, first, count;
    int sx, sy, sw, sh;      /* scissor in target pixels */
    float bc[4];             /* blend constant */
    int tex, sampler;        /* texture number (-1: the white one), sampler key (sampler()) */
    uint8_t st_ref;          /* stencil reference */
    int fx_pipe;             /* its pipeline for the smaller effects picture (fx_run), -1: none */
    float area;              /* fx_pipe >= 0: the triangles' area on screen, 1x pixels ... */
    float bx0, by0, bx1, by1; /* ... and their bounding box (1x pixels, on the screen) */
    struct { int32_t mode[4]; float env[4]; float fogc[4]; float lod[4]; } frag; /* ge.frag's uniforms */
} Batch;

#define MAX_TEX 1024
#define TEX_BUDGET (256u << 20) /* bytes of textures kept */

typedef struct GTex {
    uint64_t key;
    SDL_GPUTexture *tex;
    uint32_t bytes, used;   /* used: list generation */
    int levels;
} GTex;

static struct {
    GTarget t[MAX_GT];
    GTarget *cur;
    SDL_Mutex *lock;
    SDL_AtomicInt scale_req, aa_req;
    int scale, aa;
    uint32_t gen;
    GpuVtx *v;
    int nv, capv;
    Batch *b;
    int nb, capb;
    struct { uint64_t key; SDL_GPUGraphicsPipeline *p; } pipes[MAX_PIPES];
    SDL_GPUTextureFormat ds_format; /* depth + stencil */
    int npipes;
    SDL_GPUBuffer *vbuf;
    SDL_GPUTransferBuffer *vtb;
    uint32_t vsize;
    GTex tex[MAX_TEX];
    int ntex;
    uint32_t tex_bytes;
    SDL_GPUTexture *white;   /* 1 x 1, for untextured primitives */
    struct { uint32_t key; SDL_GPUSampler *s; } samplers[64]; /* see sampler() */
    int nsamplers;
    SDL_GPUTransferBuffer *tex_tb;
    uint32_t tex_tb_size;
    SDL_GPUTexture *stage;   /* 480 x 272, for copying VRAM up */
    SDL_GPUTransferBuffer *stage_tb;
    uint32_t *rgba;          /* 480 x 272 */
    /* Targets freed on the game thread: their wrappers are destroyed on the main thread. */
    SDL_Texture *grave_tex[MAX_GT * 4];
    SDL_GPUTexture *grave_gpu[MAX_GT * 8];
    int ngrave_tex, ngrave_gpu;
    char logged[8][48];
    bool keep_software;      /* --gpu-both: the CPU draws every frame as well */
    SDL_GPUTexture *down;    /* 480 x 272: a target scaled to 1x for copying back */
    SDL_GPUTransferBuffer *down_tb;
    uint32_t copybacks, frames_only, frames_both;
    SDL_AtomicInt failed_scale; /* the last scale a target couldn't be made at (0: none) */
    /* Frame pacing (psp_gpu_ge_frame_end): a fence at each frame shown, waited for
     * GPU_FRAMES_AHEAD frames later. */
    SDL_GPUFence *pace[2];
    int pace_i;
    /* See-through effects drawn smaller (fx_run): the setting (psp_gpu_set_effects_resolution),
     * whether the depth buffers can be read by a shader (else that is off), and the two
     * passes' pipelines. */
    SDL_AtomicInt fx_mode;
    int depth_sampled;       /* 0: not checked yet, 1 yes, -1 no */
    SDL_GPUGraphicsPipeline *fx_depth_pipe, *fx_over_pipe;
    uint32_t fx_runs;        /* runs drawn that way (the test reads it) */
} ge = {.scale = 1, .aa = 1, .fx_mode = {1}};

/* Frames the game thread may run ahead of the GPU. Without a limit a GPU slower than
 * the game's 60 frames queued work without end, and the window's present waited behind
 * all of it until Windows called the window not responding (big see-through effects
 * at 8x + anti-aliasing, 2026-12-12). */
#define GPU_FRAMES_AHEAD 2

/* Frames in a row the GPU must draw whole before the CPU stops drawing that buffer. */
#define CLEAN_FRAMES 30
/* Internal resolution's limits on the GPU (settings.h has the same): 8x, and 16x with
 * anti-aliasing (7680 x 4352, inside every desktop GPU's 16384 x 16384). */
#define GPU_RES_MAX 8
#define GPU_SCALE_MAX 16

void psp_gpu_set_scale(int resolution, int aa)
{
    if (resolution < 1)
        resolution = 1;
    if (aa < 1)
        aa = 1;
    if (resolution > GPU_RES_MAX)
        resolution = GPU_RES_MAX;
    while (aa > 1 && resolution * aa > GPU_SCALE_MAX)
        aa--;
    SDL_SetAtomicInt(&ge.aa_req, aa);
    SDL_SetAtomicInt(&ge.scale_req, resolution * aa);
}

/* `src` made n times smaller into `dst` (box.frag), in `cb`. */
static bool box_pass(SDL_GPUCommandBuffer *cb, SDL_GPUTexture *src, int n, SDL_GPUTexture *dst)
{
    SDL_GPUColorTargetInfo ct = {.texture = dst, .load_op = SDL_GPU_LOADOP_DONT_CARE,
                                 .store_op = SDL_GPU_STOREOP_STORE};
    SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cb, &ct, 1, NULL);
    if (!rp)
        return false;
    SDL_BindGPUGraphicsPipeline(rp, g.box);
    SDL_GPUTextureSamplerBinding b = {.texture = src, .sampler = g.nearest};
    SDL_BindGPUFragmentSamplers(rp, 0, &b, 1);
    int32_t u[4] = {n, 0, 0, 0};
    SDL_PushGPUFragmentUniformData(cb, 0, u, sizeof u);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    return true;
}

static int px_size(int psm) { return psm == 3 ? 4 : 2; }

static void target_free(GTarget *t)
{
    /* Game thread: the GPU textures and the wrapper go to the main thread. */
    if (t->shown && ge.ngrave_tex < (int)SDL_arraysize(ge.grave_tex))
        ge.grave_tex[ge.ngrave_tex++] = t->shown;
    if (t->color && ge.ngrave_gpu < (int)SDL_arraysize(ge.grave_gpu))
        ge.grave_gpu[ge.ngrave_gpu++] = t->color;
    if (t->depth && ge.ngrave_gpu < (int)SDL_arraysize(ge.grave_gpu))
        ge.grave_gpu[ge.ngrave_gpu++] = t->depth;
    if (t->resolved && ge.ngrave_gpu < (int)SDL_arraysize(ge.grave_gpu))
        ge.grave_gpu[ge.ngrave_gpu++] = t->resolved;
    if (t->fx_color && ge.ngrave_gpu < (int)SDL_arraysize(ge.grave_gpu))
        ge.grave_gpu[ge.ngrave_gpu++] = t->fx_color;
    if (t->fx_depth && ge.ngrave_gpu < (int)SDL_arraysize(ge.grave_gpu))
        ge.grave_gpu[ge.ngrave_gpu++] = t->fx_depth;
    SDL_free(t->mirror);
    memset(t, 0, sizeof *t);
}

static void bury(void)
{
    /* Main thread. */
    for (int i = 0; i < ge.ngrave_tex; i++)
        SDL_DestroyTexture(ge.grave_tex[i]);
    for (int i = 0; i < ge.ngrave_gpu; i++)
        SDL_ReleaseGPUTexture(g.dev, ge.grave_gpu[i]);
    ge.ngrave_tex = ge.ngrave_gpu = 0;
}

static void ge_shutdown(void)
{
    for (int i = 0; i < GPU_FRAMES_AHEAD; i++)
        if (ge.pace[i]) {
            SDL_WaitForGPUFences(g.dev, true, &ge.pace[i], 1);
            SDL_ReleaseGPUFence(g.dev, ge.pace[i]);
            ge.pace[i] = NULL;
        }
    for (int i = 0; i < MAX_GT; i++)
        target_free(&ge.t[i]);
    bury();
    for (int i = 0; i < ge.npipes; i++)
        SDL_ReleaseGPUGraphicsPipeline(g.dev, ge.pipes[i].p);
    if (ge.fx_depth_pipe) SDL_ReleaseGPUGraphicsPipeline(g.dev, ge.fx_depth_pipe);
    if (ge.fx_over_pipe) SDL_ReleaseGPUGraphicsPipeline(g.dev, ge.fx_over_pipe);
    if (ge.vbuf) SDL_ReleaseGPUBuffer(g.dev, ge.vbuf);
    if (ge.vtb) SDL_ReleaseGPUTransferBuffer(g.dev, ge.vtb);
    for (int i = 0; i < ge.ntex; i++)
        if (ge.tex[i].tex) SDL_ReleaseGPUTexture(g.dev, ge.tex[i].tex);
    if (ge.white) SDL_ReleaseGPUTexture(g.dev, ge.white);
    for (int i = 0; i < ge.nsamplers; i++)
        SDL_ReleaseGPUSampler(g.dev, ge.samplers[i].s);
    if (ge.tex_tb) SDL_ReleaseGPUTransferBuffer(g.dev, ge.tex_tb);
    if (ge.stage) SDL_ReleaseGPUTexture(g.dev, ge.stage);
    if (ge.down) SDL_ReleaseGPUTexture(g.dev, ge.down);
    if (ge.down_tb) SDL_ReleaseGPUTransferBuffer(g.dev, ge.down_tb);
    if (ge.stage_tb) SDL_ReleaseGPUTransferBuffer(g.dev, ge.stage_tb);
    SDL_free(ge.v);
    SDL_free(ge.b);
    SDL_free(ge.rgba);
    if (ge.lock) SDL_DestroyMutex(ge.lock);
    int fx_mode = SDL_GetAtomicInt(&ge.fx_mode);
    memset(&ge, 0, sizeof ge);
    ge.scale = ge.aa = 1;
    SDL_SetAtomicInt(&ge.fx_mode, fx_mode);
}

/* VRAM's picture (1x) copied up into the target, enlarged. */
static void upload_vram(SDL_GPUCommandBuffer *cb, GTarget *t)
{
    if (!ge.stage) {
        SDL_GPUTextureCreateInfo ti = {.type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                       .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER, .width = GT_W, .height = GT_H,
                                       .layer_count_or_depth = 1, .num_levels = 1};
        ge.stage = SDL_CreateGPUTexture(g.dev, &ti);
        SDL_GPUTransferBufferCreateInfo bi = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = GT_W * GT_H * 4};
        ge.stage_tb = SDL_CreateGPUTransferBuffer(g.dev, &bi);
        ge.rgba = SDL_malloc(GT_W * GT_H * 4);
        if (!ge.stage || !ge.stage_tb || !ge.rgba)
            return;
    }
    psp_ge_decode_rows(t->vram, t->psm, t->fbw, GT_W, GT_H, ge.rgba);
    void *map = SDL_MapGPUTransferBuffer(g.dev, ge.stage_tb, true);
    if (!map)
        return;
    memcpy(map, ge.rgba, GT_W * GT_H * 4);
    SDL_UnmapGPUTransferBuffer(g.dev, ge.stage_tb);
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTextureTransferInfo from = {.transfer_buffer = ge.stage_tb, .pixels_per_row = GT_W};
    SDL_GPUTextureRegion to = {.texture = ge.stage, .w = GT_W, .h = GT_H, .d = 1};
    SDL_UploadToGPUTexture(cp, &from, &to, true);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUBlitInfo bl = {
        .source = {.texture = ge.stage, .w = GT_W, .h = GT_H},
        .destination = {.texture = t->color, .w = (Uint32)(GT_W * t->scale), .h = (Uint32)(GT_H * t->scale)},
        .load_op = SDL_GPU_LOADOP_DONT_CARE,
        .filter = SDL_GPU_FILTER_NEAREST,
    };
    SDL_BlitGPUTexture(cb, &bl);
}

static void sync_mirror(GTarget *t)
{
    size_t rb = (size_t)t->fbw * px_size(t->psm);
    memcpy(t->mirror, t->vram, rb * GT_H);
}

static bool vram_changed(const GTarget *t)
{
    size_t rb = (size_t)t->fbw * px_size(t->psm);
    return memcmp(t->vram, t->mirror, rb * GT_H) != 0;
}

/* Depth with a stencil (the PSP's stencil is the colour buffer's alpha; the GPU keeps
 * it in a stencil buffer beside the depth). */
static SDL_GPUTextureFormat ds_format(void)
{
    if (!ge.ds_format) {
        ge.ds_format = SDL_GPUTextureSupportsFormat(g.dev, SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,
                                                    SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)
                           ? SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT
                           : SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
    }
    return ge.ds_format;
}

/* Whether a depth buffer can also be read by a shader (fx_run shrinks it). */
static bool depth_sampled(void)
{
    if (!ge.depth_sampled)
        ge.depth_sampled = SDL_GPUTextureSupportsFormat(g.dev, ds_format(), SDL_GPU_TEXTURETYPE_2D,
                                                        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
                                                            SDL_GPU_TEXTUREUSAGE_SAMPLER)
                               ? 1
                               : -1;
    return ge.depth_sampled > 0;
}

/* RGBA (R in the low byte) as a pixel of the buffer's format; the alpha holds the
 * stencil bits, as on the PSP. */
static uint32_t encode_px(uint32_t c, int psm)
{
    uint32_t r = c & 255, g8 = (c >> 8) & 255, b = (c >> 16) & 255, a = c >> 24;
    switch (psm) {
    case 0: return (r >> 3) | (g8 >> 2) << 5 | (b >> 3) << 11;
    case 1: return (r >> 3) | (g8 >> 3) << 5 | (b >> 3) << 10 | (a >= 128 ? 0x8000u : 0u);
    case 2: return (r >> 4) | (g8 >> 4) << 4 | (b >> 4) << 8 | (a >> 4) << 12;
    default: return c;
    }
}

/* Step 5: the GPU picture of a buffer the software GE skipped, into VRAM at 1x (scaled
 * down on the GPU), so that whatever reads VRAM next finds it. Rows the game wrote
 * itself since the last list (VRAM differs from the mirror) are kept. Game thread. */
static bool copy_back(GTarget *t)
{
    if (!t->color || !t->stale)
        return true;
    psp_gpu_ge_flush();
    if (!ge.down) {
        SDL_GPUTextureCreateInfo ti = {.type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                       .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                       .width = GT_W, .height = GT_H, .layer_count_or_depth = 1, .num_levels = 1};
        ge.down = SDL_CreateGPUTexture(g.dev, &ti);
        SDL_GPUTransferBufferCreateInfo bi = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = GT_W * GT_H * 4};
        ge.down_tb = SDL_CreateGPUTransferBuffer(g.dev, &bi);
    }
    SDL_GPUCommandBuffer *cb = ge.down && ge.down_tb ? SDL_AcquireGPUCommandBuffer(g.dev) : NULL;
    if (!cb)
        return false;
    SDL_GPUTexture *src = t->color;
    if (t->scale != 1) {
        /* Each 1x pixel is the average of the scale x scale pixels drawn for it. */
        box_pass(cb, t->color, t->scale, ge.down);
        src = ge.down;
    }
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTextureRegion from = {.texture = src, .w = GT_W, .h = GT_H, .d = 1};
    SDL_GPUTextureTransferInfo to = {.transfer_buffer = ge.down_tb, .pixels_per_row = GT_W};
    SDL_DownloadFromGPUTexture(cp, &from, &to);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence *f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
    bool ok = f && SDL_WaitForGPUFences(g.dev, true, &f, 1);
    if (f)
        SDL_ReleaseGPUFence(g.dev, f);
    const uint32_t *px = ok ? SDL_MapGPUTransferBuffer(g.dev, ge.down_tb, false) : NULL;
    if (!px)
        return false;
    size_t rb = (size_t)t->fbw * px_size(t->psm);
    uint8_t *vram = (uint8_t *)t->vram;
    for (int y = 0; y < GT_H; y++) {
        uint8_t *row = vram + rb * (size_t)y, *mrow = t->mirror + rb * (size_t)y;
        if (memcmp(row, mrow, rb))
            continue; /* the game wrote this row itself */
        const uint32_t *in = px + (size_t)y * GT_W;
        if (t->psm == 3) {
            memcpy(row, in, GT_W * 4);
        } else {
            uint16_t *o = (uint16_t *)row;
            for (int x = 0; x < GT_W; x++)
                o[x] = (uint16_t)encode_px(in[x], t->psm);
        }
        memcpy(mrow, row, rb);
    }
    SDL_UnmapGPUTransferBuffer(g.dev, ge.down_tb);
    t->stale = false;
    ge.copybacks++;
    return true;
}

void psp_gpu_ge_sync_vram(uint32_t off, uint32_t len)
{
    if (!g.dev)
        return;
    for (int i = 0; i < MAX_GT; i++) {
        GTarget *t = &ge.t[i];
        if (t->color && t->stale && off < t->fbp + (uint32_t)(t->fbw * px_size(t->psm) * GT_H) && off + len > t->fbp)
            copy_back(t);
    }
}

/* A fence after everything queued so far (a fence waits for all earlier work on the
 * queue), and a wait for the one from GPU_FRAMES_AHEAD frames ago. Game thread. */
static void pace_frame(void)
{
    SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(g.dev);
    SDL_GPUFence *f = cb ? SDL_SubmitGPUCommandBufferAndAcquireFence(cb) : NULL;
    SDL_GPUFence *old = ge.pace[ge.pace_i];
    ge.pace[ge.pace_i] = f;
    ge.pace_i = (ge.pace_i + 1) % GPU_FRAMES_AHEAD;
    if (old) {
        uint64_t t0 = PERF_BEGIN();
        SDL_WaitForGPUFences(g.dev, true, &old, 1);
        psp_perf_end(PERF_GPU, t0);
        SDL_ReleaseGPUFence(g.dev, old);
    }
}

void psp_gpu_ge_frame_end(uint32_t fbp, int psm, int fbw)
{
    bool drawn = false;
    for (int i = 0; i < MAX_GT; i++) {
        GTarget *t = &ge.t[i];
        if (t->color && t->fbp == fbp && t->psm == psm && t->fbw == fbw && !t->frame_ended) {
            t->frame_ended = true;
            drawn = true;
            if (t->gpu_only)
                ge.frames_only++;
            else
                ge.frames_both++;
        }
    }
    if (drawn && g.dev)
        pace_frame();
}

bool psp_gpu_ge_owned(void) { return ge.cur && ge.cur->gpu_only; }

void psp_gpu_set_keep_software(bool on) { ge.keep_software = on; }

void psp_gpu_ge_stats(uint32_t *frames_only, uint32_t *frames_both, uint32_t *copybacks)
{
    *frames_only = ge.frames_only;
    *frames_both = ge.frames_both;
    *copybacks = ge.copybacks;
}

static GTarget *target_make(uint32_t fbp, int psm, int fbw, const uint8_t *vram)
{
    GTarget *t = &ge.t[0];
    for (int i = 0; i < MAX_GT; i++) {
        if (!ge.t[i].color) {
            t = &ge.t[i];
            break;
        }
        if (ge.t[i].used < t->used)
            t = &ge.t[i];
    }
    if (t->color) {
        copy_back(t);
        psp_gpu_ge_flush();
        target_free(t);
    }
    int n = ge.scale;
    SDL_GPUTextureCreateInfo ti = {.type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                   .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                   .width = (Uint32)(GT_W * n), .height = (Uint32)(GT_H * n),
                                   .layer_count_or_depth = 1, .num_levels = 1};
    t->color = SDL_CreateGPUTexture(g.dev, &ti);
    ti.format = ds_format();
    ti.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | (depth_sampled() ? SDL_GPU_TEXTUREUSAGE_SAMPLER : 0);
    t->depth = SDL_CreateGPUTexture(g.dev, &ti);
    t->mirror = SDL_malloc((size_t)fbw * px_size(psm) * GT_H);
    if (!t->color || !t->depth || !t->mirror) {
        SDL_Log("[gpu] can't make a %d x %d target: %s", GT_W * n, GT_H * n, SDL_GetError());
        SDL_SetAtomicInt(&ge.failed_scale, n);
        target_free(t);
        return NULL;
    }
    if (SDL_GetAtomicInt(&ge.failed_scale) == n)
        SDL_SetAtomicInt(&ge.failed_scale, 0);
    t->fbp = fbp;
    t->psm = psm;
    t->fbw = fbw;
    t->scale = n;
    t->aa = ge.aa;
    t->vram = vram;
    t->fresh_depth = true;
    t->checked = ge.gen;
    SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(g.dev);
    if (cb) {
        upload_vram(cb, t);
        SDL_SubmitGPUCommandBuffer(cb);
    }
    sync_mirror(t);
    return t;
}

bool psp_gpu_ge_target(uint32_t fbp, int psm, int fbw, const uint8_t *vram)
{
    ge.cur = NULL;
    if (!g.dev || fbw < GT_W)
        return false;
    if (!ge.lock)
        ge.lock = SDL_CreateMutex();
    int want = SDL_GetAtomicInt(&ge.scale_req), want_aa = SDL_GetAtomicInt(&ge.aa_req);
    if (want < 1)
        want = 1;
    if (want_aa < 1 || want % want_aa)
        want_aa = 1;
    if (want != ge.scale || want_aa != ge.aa) {
        for (int i = 0; i < MAX_GT; i++)
            copy_back(&ge.t[i]);
        psp_gpu_ge_flush();
        SDL_LockMutex(ge.lock);
        for (int i = 0; i < MAX_GT; i++)
            if (ge.t[i].color)
                target_free(&ge.t[i]);
        ge.scale = want;
        ge.aa = want_aa;
        SDL_UnlockMutex(ge.lock);
        if (want_aa > 1)
            SDL_Log("[gpu] drawing at %d x %d, averaged down to %d x %d (anti-aliasing %dx)", GT_W * want,
                    GT_H * want, GT_W * want / want_aa, GT_H * want / want_aa, want_aa);
        else
            SDL_Log("[gpu] drawing at %d x %d", GT_W * want, GT_H * want);
    }
    GTarget *t = NULL;
    for (int i = 0; i < MAX_GT; i++)
        if (ge.t[i].color && ge.t[i].fbp == fbp && ge.t[i].psm == psm && ge.t[i].fbw == fbw)
            t = &ge.t[i];
    if (!t) {
        SDL_LockMutex(ge.lock);
        t = target_make(fbp, psm, fbw, vram);
        SDL_UnlockMutex(ge.lock);
        if (!t)
            return false;
    } else if (t->checked != ge.gen) {
        /* Once a list: rows the game wrote itself since (a movie frame) go up again. */
        t->checked = ge.gen;
        if (vram_changed(t))
            psp_gpu_ge_reload(fbp, 1);
    }
    if (t->frame_ended) {
        /* A new frame: GPU-only after enough whole frames; back to both renderers after
         * a frame with something the GPU couldn't draw (VRAM copied back first, so the
         * software GE carries on from the GPU's picture). */
        t->frame_ended = false;
        t->clean = t->unsup ? 0 : t->clean + 1;
        bool only = !ge.keep_software && t->clean >= CLEAN_FRAMES;
        if (t->gpu_only && !only)
            copy_back(t);
        if (only != t->gpu_only) {
            SDL_LockMutex(ge.lock);
            t->gpu_only = only;
            SDL_UnlockMutex(ge.lock);
        }
    }
    t->used = ge.gen;
    t->touched = true;
    ge.cur = t;
    return true;
}

int psp_gpu_ge_scale(void) { return ge.scale; }

int psp_gpu_failed_scale(void) { return SDL_GetAtomicInt(&ge.failed_scale); }

void psp_gpu_ge_reload(uint32_t off, uint32_t len)
{
    for (int i = 0; i < MAX_GT; i++) {
        GTarget *t = &ge.t[i];
        if (!t->color || off >= t->fbp + (uint32_t)(t->fbw * px_size(t->psm) * GT_H) || off + len <= t->fbp)
            continue;
        copy_back(t); /* the GPU's picture under the rows just written */
        psp_gpu_ge_flush();
        SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(g.dev);
        if (cb) {
            upload_vram(cb, t);
            SDL_SubmitGPUCommandBuffer(cb);
        }
        SDL_LockMutex(ge.lock);
        sync_mirror(t);
        SDL_UnlockMutex(ge.lock);
    }
}

void psp_gpu_ge_unsupported(const char *what)
{
    if (ge.cur) {
        ge.cur->unsup++;
        ge.cur->clr_x0 = ge.cur->clr_x1 = 0;
    }
    for (int i = 0; i < 8; i++) {
        if (!strcmp(ge.logged[i], what))
            return;
        if (!ge.logged[i][0]) {
            SDL_strlcpy(ge.logged[i], what, sizeof ge.logged[i]);
            SDL_Log("[gpu] not on the GPU yet: %s (such frames are shown from the software GE)", what);
            return;
        }
    }
}

/* SDL_GPU blend factor for a PSP factor; -1 if the GPU can't do it this way. `fix` is
 * the FIX colour; *uses_const is set when it needs the blend constant. */
static int blend_factor(int sel, bool is_src, uint32_t fix, bool *uses_const)
{
    switch (sel) {
    case 0: return is_src ? SDL_GPU_BLENDFACTOR_DST_COLOR : SDL_GPU_BLENDFACTOR_SRC_COLOR;
    case 1: return is_src ? SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case 2: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    case 3: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case 4: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
    case 5: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case 10:
        if ((fix & 0xFFFFFF) == 0)
            return SDL_GPU_BLENDFACTOR_ZERO;
        if ((fix & 0xFFFFFF) == 0xFFFFFF)
            return SDL_GPU_BLENDFACTOR_ONE;
        *uses_const = true;
        return SDL_GPU_BLENDFACTOR_CONSTANT_COLOR;
    default: return -1; /* the doubled alphas (6-9) */
    }
}

/* ---- Step 3: textures ---- */

static SDL_GPUTexture *make_texture(int w, int h, int levels)
{
    SDL_GPUTextureCreateInfo ti = {.type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                   .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER, .width = (Uint32)w, .height = (Uint32)h,
                                   .layer_count_or_depth = 1, .num_levels = (Uint32)levels};
    return SDL_CreateGPUTexture(g.dev, &ti);
}

static int level_size(int s, int l) { return SDL_max(s >> l, 1); }

/* RGBA pixels (all levels, one after another) into a texture, in a command buffer of
 * its own (submitted before the draws that use it). */
static bool upload_texture(SDL_GPUTexture *tex, const uint32_t *rgba, int w, int h, int levels)
{
    uint32_t bytes = 0;
    for (int l = 0; l < levels; l++)
        bytes += (uint32_t)level_size(w, l) * (uint32_t)level_size(h, l) * 4;
    if (bytes > ge.tex_tb_size) {
        if (ge.tex_tb) SDL_ReleaseGPUTransferBuffer(g.dev, ge.tex_tb);
        SDL_GPUTransferBufferCreateInfo bi = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                              .size = SDL_max(bytes, 1u << 20)};
        ge.tex_tb = SDL_CreateGPUTransferBuffer(g.dev, &bi);
        ge.tex_tb_size = ge.tex_tb ? bi.size : 0;
        if (!ge.tex_tb)
            return false;
    }
    void *map = SDL_MapGPUTransferBuffer(g.dev, ge.tex_tb, true);
    if (!map)
        return false;
    memcpy(map, rgba, bytes);
    SDL_UnmapGPUTransferBuffer(g.dev, ge.tex_tb);
    SDL_GPUCommandBuffer *cb = SDL_AcquireGPUCommandBuffer(g.dev);
    if (!cb)
        return false;
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    uint32_t off = 0;
    for (int l = 0; l < levels; l++) {
        int lw = level_size(w, l), lh = level_size(h, l);
        SDL_GPUTextureTransferInfo from = {.transfer_buffer = ge.tex_tb, .offset = off, .pixels_per_row = (Uint32)lw};
        SDL_GPUTextureRegion to = {.texture = tex, .mip_level = (Uint32)l, .w = (Uint32)lw, .h = (Uint32)lh, .d = 1};
        SDL_UploadToGPUTexture(cp, &from, &to, false);
        off += (uint32_t)lw * (uint32_t)lh * 4;
    }
    SDL_EndGPUCopyPass(cp);
    return SDL_SubmitGPUCommandBuffer(cb);
}

/* A sampler by key: bit 0 bilinear minifying, 1 magnifying, 2 clamp u, 3 clamp v,
 * 4-5 mipmaps (0 none, 1 nearest level, 2 between two), 16-19 the last level. With
 * mipmaps ge.frag gives the level (textureLod). */
static SDL_GPUSampler *sampler(uint32_t key)
{
    for (int i = 0; i < ge.nsamplers; i++)
        if (ge.samplers[i].key == key)
            return ge.samplers[i].s;
    int mip = (key >> 4) & 3, top = (key >> 16) & 15;
    SDL_GPUSamplerCreateInfo si = {
        .min_filter = (key & 1) ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST,
        .mag_filter = (key & 2) ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST,
        .mipmap_mode = mip == 2 ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = (key & 4) ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE : SDL_GPU_SAMPLERADDRESSMODE_REPEAT,
        .address_mode_v = (key & 8) ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE : SDL_GPU_SAMPLERADDRESSMODE_REPEAT,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .min_lod = 0,
        .max_lod = mip ? (float)top : 0.0f,
    };
    SDL_GPUSampler *smp = SDL_CreateGPUSampler(g.dev, &si);
    if (smp && ge.nsamplers < (int)SDL_arraysize(ge.samplers)) {
        ge.samplers[ge.nsamplers].key = key;
        ge.samplers[ge.nsamplers++].s = smp;
    }
    return smp;
}

int psp_gpu_tex_find(uint64_t key)
{
    static int hint;
    if (hint < ge.ntex && ge.tex[hint].tex && ge.tex[hint].key == key) {
        ge.tex[hint].used = ge.gen;
        return hint;
    }
    for (int i = 0; i < ge.ntex; i++)
        if (ge.tex[i].tex && ge.tex[i].key == key) {
            ge.tex[i].used = ge.gen;
            return hint = i;
        }
    return -1;
}

/* The least recently used texture goes, and its number is free; one used in this list
 * only after a flush (batches waiting to be drawn point to it). */
static int tex_evict(void)
{
    int pick = -1;
    for (int i = 0; i < ge.ntex; i++)
        if (ge.tex[i].tex && (pick < 0 || ge.tex[i].used < ge.tex[pick].used))
            pick = i;
    if (pick < 0)
        return -1;
    if (ge.tex[pick].used == ge.gen)
        psp_gpu_ge_flush();
    SDL_ReleaseGPUTexture(g.dev, ge.tex[pick].tex); /* SDL keeps it until the GPU is done */
    ge.tex_bytes -= ge.tex[pick].bytes;
    memset(&ge.tex[pick], 0, sizeof ge.tex[pick]);
    return pick;
}

int psp_gpu_tex_add(uint64_t key, const uint32_t *rgba, int w, int h, int levels)
{
    if (!g.dev || w < 1 || h < 1 || w > 1024 || h > 1024 || levels < 1 || levels > 8)
        return -1;
    uint32_t bytes = 0;
    for (int l = 0; l < levels; l++)
        bytes += (uint32_t)level_size(w, l) * (uint32_t)level_size(h, l) * 4;
    int slot = -1;
    while (ge.tex_bytes + bytes > TEX_BUDGET && (slot = tex_evict()) >= 0) {
    }
    if (slot < 0)
        for (int i = 0; i < ge.ntex && slot < 0; i++)
            if (!ge.tex[i].tex)
                slot = i;
    if (slot < 0)
        slot = ge.ntex < MAX_TEX ? ge.ntex++ : tex_evict();
    if (slot < 0)
        return -1;
    SDL_GPUTexture *t = make_texture(w, h, levels);
    if (!t || !upload_texture(t, rgba, w, h, levels)) {
        SDL_Log("[gpu] texture %d x %d failed: %s", w, h, SDL_GetError());
        if (t) SDL_ReleaseGPUTexture(g.dev, t);
        return -1;
    }
    GTex *e = &ge.tex[slot];
    e->key = key;
    e->tex = t;
    e->bytes = bytes;
    e->levels = levels;
    e->used = ge.gen;
    ge.tex_bytes += bytes;
    return slot;
}

static SDL_GPUTexture *white(void)
{
    if (!ge.white) {
        uint32_t px = 0xFFFFFFFFu;
        ge.white = make_texture(1, 1, 1);
        if (ge.white)
            upload_texture(ge.white, &px, 1, 1, 1);
    }
    return ge.white;
}

static SDL_GPUGraphicsPipeline *pipeline(uint64_t key)
{
    for (int i = 0; i < ge.npipes; i++)
        if (ge.pipes[i].key == key)
            return ge.pipes[i].p;
    if (ge.npipes == MAX_PIPES)
        return NULL;
    SDL_GPUShader *vs = shader(k_ge_vert_spv, sizeof k_ge_vert_spv, SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
    SDL_GPUShader *fs = shader(k_ge_frag_spv, sizeof k_ge_frag_spv, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (!vs || !fs) {
        if (vs) SDL_ReleaseGPUShader(g.dev, vs);
        if (fs) SDL_ReleaseGPUShader(g.dev, fs);
        return NULL;
    }
    /* key: bits 0-3 colour write mask, 4 depth write, 5 depth test, 6-8 depth func,
     * 9 blend, 10-13 src factor, 14-17 dst factor, 18-20 op; 21 stencil, 22-24 its
     * func, 25-27 / 28-30 / 31-33 the fail / depth fail / pass operations, 34-41 the
     * compare mask; 42 the smaller effects picture (fx_run): its alpha is the
     * transmittance, kept (43 clear: an additive primitive) or times 1 - source alpha
     * (43 set: the usual alpha blend) */
    bool fx = (key >> 42) & 1;
    SDL_GPUColorTargetDescription ct = {
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .blend_state = {
            .enable_blend = (key >> 9) & 1,
            .src_color_blendfactor = (SDL_GPUBlendFactor)((key >> 10) & 15),
            .dst_color_blendfactor = (SDL_GPUBlendFactor)((key >> 14) & 15),
            .color_blend_op = (SDL_GPUBlendOp)((key >> 18) & 7),
            .src_alpha_blendfactor = fx ? SDL_GPU_BLENDFACTOR_ZERO : SDL_GPU_BLENDFACTOR_ONE,
            .dst_alpha_blendfactor = !fx                ? SDL_GPU_BLENDFACTOR_ZERO
                                     : (key >> 43) & 1 ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA
                                                       : SDL_GPU_BLENDFACTOR_ONE,
            .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            .color_write_mask = (SDL_GPUColorComponentFlags)(key & 15),
            .enable_color_write_mask = true,
        },
    };
    SDL_GPUStencilOpState st = {
        .fail_op = (SDL_GPUStencilOp)((key >> 25) & 7),
        .depth_fail_op = (SDL_GPUStencilOp)((key >> 28) & 7),
        .pass_op = (SDL_GPUStencilOp)((key >> 31) & 7),
        .compare_op = (SDL_GPUCompareOp)(((key >> 22) & 7) + 1),
    };
    SDL_GPUVertexBufferDescription vb = {.slot = 0, .pitch = sizeof(GpuVtx), .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX};
    SDL_GPUVertexAttribute va[5] = {
        {.location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
         .offset = offsetof(GpuVtx, x)},
        {.location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
         .offset = offsetof(GpuVtx, u)},
        {.location = 2, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
         .offset = offsetof(GpuVtx, color)},
        {.location = 3, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, .offset = offsetof(GpuVtx, fog)},
        {.location = 4, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM,
         .offset = offsetof(GpuVtx, spec)},
    };
    SDL_GPUGraphicsPipelineCreateInfo pi = {
        .vertex_shader = vs,
        .fragment_shader = fs,
        .vertex_input_state = {.vertex_buffer_descriptions = &vb, .num_vertex_buffers = 1,
                               .vertex_attributes = va, .num_vertex_attributes = 5},
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {.fill_mode = SDL_GPU_FILLMODE_FILL, .cull_mode = SDL_GPU_CULLMODE_NONE},
        .depth_stencil_state = {
            .compare_op = (SDL_GPUCompareOp)(((key >> 6) & 7) + 1),
            .back_stencil_state = st,
            .front_stencil_state = st,
            .compare_mask = (Uint8)(key >> 34),
            .write_mask = 0xFF,
            .enable_depth_test = (key >> 5) & 1,
            .enable_depth_write = (key >> 4) & 1,
            .enable_stencil_test = (key >> 21) & 1,
        },
        .target_info = {.color_target_descriptions = &ct, .num_color_targets = 1,
                        .depth_stencil_format = ds_format(),
                        .has_depth_stencil_target = true},
    };
    SDL_GPUGraphicsPipeline *p = SDL_CreateGPUGraphicsPipeline(g.dev, &pi);
    SDL_ReleaseGPUShader(g.dev, vs);
    SDL_ReleaseGPUShader(g.dev, fs);
    if (!p) {
        SDL_Log("[gpu] GE pipeline %016llX failed: %s", (unsigned long long)key, SDL_GetError());
        return NULL;
    }
    ge.pipes[ge.npipes].key = key;
    ge.pipes[ge.npipes].p = p;
    ge.npipes++;
    return p;
}

/* The pipeline's number for a key (made the first time); -1 if the GPU refused it. */
static int pipe_index(uint64_t key)
{
    if (!pipeline(key))
        return -1;
    for (int i = 0; i < ge.npipes; i++)
        if (ge.pipes[i].key == key)
            return i;
    return -1;
}

void psp_gpu_ge_draw(const GpuState *s, const GpuVtx *v, int n)
{
    GTarget *t = ge.cur;
    if (!t || n <= 0)
        return;
    if (t->gpu_only)
        t->stale = true; /* the software GE skips it (ge.c) */
    /* The state as a pipeline key. */
    uint32_t mask = s->wmask & 15; /* R G B A, as SDL's colour component bits */
    bool zt = s->ztest || s->write_z;
    /* SDL_GPU compare ops are the PSP's order plus one (NEVER is 1, ALWAYS 8). */
    static const uint8_t k_cmp[8] = {0, 7, 2, 5, 1, 3, 4, 6}; /* PSP func -> SDL op - 1 */
    int func = s->ztest ? k_cmp[s->zfunc & 7] : 7;
    uint64_t key = mask | (uint32_t)s->write_z << 4 | (uint32_t)zt << 5 | (uint32_t)func << 6;
    uint8_t st_ref = 0;
    if (s->stencil || s->st_write) {
        /* SDL's stencil ops are the PSP's order plus one (KEEP 1 ... DECREMENT_AND_CLAMP 6). */
        static const uint8_t k_sop[6] = {1, 2, 3, 6, 4, 5};
        int sf = s->stencil ? k_cmp[s->st_func & 7] : 7;
        int fail = s->stencil ? k_sop[SDL_min(s->sop_fail, 5)] : 1;
        int zfail = s->stencil ? k_sop[SDL_min(s->sop_zfail, 5)] : 1;
        int zpass = s->stencil ? k_sop[SDL_min(s->sop_zpass, 5)] : 3;
        uint64_t cmpmask = s->stencil ? s->st_mask : 0xFF;
        key |= 1ull << 21 | (uint64_t)sf << 22 | (uint64_t)fail << 25 | (uint64_t)zfail << 28 |
               (uint64_t)zpass << 31 | cmpmask << 34;
        st_ref = s->st_ref;
    }
    float bc[4] = {0, 0, 0, 0};
    if (s->blend && !s->clear) {
        bool cs = false, cd = false;
        int sf = blend_factor(s->sf, true, s->sfix, &cs), df = blend_factor(s->df, false, s->dfix, &cd);
        static const int k_op[6] = {SDL_GPU_BLENDOP_ADD, SDL_GPU_BLENDOP_SUBTRACT, SDL_GPU_BLENDOP_REVERSE_SUBTRACT,
                                    SDL_GPU_BLENDOP_MIN, SDL_GPU_BLENDOP_MAX, -1};
        int op = s->op < 6 ? k_op[s->op] : -1;
        if (s->op == 3 || s->op == 4)
            sf = df = SDL_GPU_BLENDFACTOR_ONE, cs = cd = false;
        if (sf < 0 || df < 0 || op < 0 || (cs && cd && (s->sfix & 0xFFFFFF) != (s->dfix & 0xFFFFFF))) {
            psp_gpu_ge_unsupported(op < 0 ? "blend: absolute difference" : "blend: doubled alpha or two colours");
            return;
        }
        uint32_t fix = cs ? s->sfix : s->dfix;
        if (cs || cd)
            for (int i = 0; i < 3; i++)
                bc[i] = (float)((fix >> (8 * i)) & 255) / 255.0f;
        key |= 1u << 9 | (uint32_t)sf << 10 | (uint32_t)df << 14 | (uint32_t)op << 18;
    }
    int pi = pipe_index(key);
    if (pi < 0) {
        psp_gpu_ge_unsupported("a pipeline the GPU refused");
        return;
    }
    /* A see-through primitive in the 3D scene that can go to the smaller effects
     * picture (fx_run): blended by adding, source alpha (or 1) x source + destination,
     * or by the usual source alpha x source + (1 - source alpha) x destination; depth
     * test on and depth writes off; no stencil; all three colour channels written. */
    int fx_pipe = -1;
    float area = 0, bx0 = GT_W, by0 = GT_H, bx1 = 0, by1 = 0;
    if (!s->clear && s->blend && s->ztest && !s->write_z && !s->stencil && (s->wmask & 7) == 7 &&
        s->op == 0 && SDL_GetAtomicInt(&ge.fx_mode) > 0) {
        bool src_a = s->sf == 2, src_one = s->sf == 10 && (s->sfix & 0xFFFFFF) == 0xFFFFFF;
        bool dst_one = s->df == 10 && (s->dfix & 0xFFFFFF) == 0xFFFFFF;
        int kind = (src_a || src_one) && dst_one ? 1 : src_a && s->df == 3 ? 2 : 0;
        if (kind)
            fx_pipe = pipe_index((key & ~15ull) | 15 | 1ull << 42 | (uint64_t)(kind == 2) << 43);
        for (int i = 0; fx_pipe >= 0 && i + 2 < n; i += 3) {
            const GpuVtx *a = &v[i], *b = &v[i + 1], *c = &v[i + 2];
            float ta = fabsf((b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y)) * 0.5f;
            float x0 = SDL_max(SDL_min(SDL_min(a->x, b->x), c->x), 0.0f);
            float y0 = SDL_max(SDL_min(SDL_min(a->y, b->y), c->y), 0.0f);
            float x1 = SDL_min(SDL_max(SDL_max(a->x, b->x), c->x), (float)GT_W);
            float y1 = SDL_min(SDL_max(SDL_max(a->y, b->y), c->y), (float)GT_H);
            if (x1 <= x0 || y1 <= y0)
                continue;
            /* A triangle reaching far off the screen counts only what its box keeps. */
            area += SDL_min(ta, (x1 - x0) * (y1 - y0));
            bx0 = SDL_min(bx0, x0), by0 = SDL_min(by0, y0), bx1 = SDL_max(bx1, x1), by1 = SDL_max(by1, y1);
        }
    }
    /* A full-screen colour clear starts a new picture: from here it can be complete.
     * libgu clears in strips, so the clear primitives in a row are added up (taken as
     * touching each other). */
    if (s->clear && (s->wmask & 7) == 7) {
        float x0 = v[0].x, x1 = v[0].x, y0 = v[0].y, y1 = v[0].y;
        for (int i = 1; i < n; i++) {
            x0 = SDL_min(x0, v[i].x), x1 = SDL_max(x1, v[i].x);
            y0 = SDL_min(y0, v[i].y), y1 = SDL_max(y1, v[i].y);
        }
        x0 = SDL_max(x0, (float)s->x0), y0 = SDL_max(y0, (float)s->y0);
        x1 = SDL_min(x1, (float)s->x1 + 1), y1 = SDL_min(y1, (float)s->y1 + 1);
        if (t->clr_x1 <= t->clr_x0) {
            t->clr_x0 = x0, t->clr_y0 = y0, t->clr_x1 = x1, t->clr_y1 = y1;
        } else {
            t->clr_x0 = SDL_min(t->clr_x0, x0), t->clr_y0 = SDL_min(t->clr_y0, y0);
            t->clr_x1 = SDL_max(t->clr_x1, x1), t->clr_y1 = SDL_max(t->clr_y1, y1);
        }
        if (t->clr_x0 <= 0 && t->clr_y0 <= 0 && t->clr_x1 >= GT_W && t->clr_y1 >= GT_H)
            t->unsup = 0;
    } else {
        t->clr_x0 = t->clr_x1 = 0;
    }
    int tex = s->tex >= 0 && s->tex < ge.ntex && ge.tex[s->tex].tex ? s->tex : -1;
    uint32_t smp = s->min_linear | s->mag_linear << 1 | s->clamp_u << 2 | s->clamp_v << 3;
    if (tex >= 0 && s->mip)
        smp |= (uint32_t)s->mip << 4 | (uint32_t)(ge.tex[tex].levels - 1) << 16;
    Batch fb = {0};
    fb.frag.mode[0] = (tex >= 0) | (s->tfunc & 7) << 1 | s->trgba << 4 | s->tdbl << 5 | s->fog << 6 | s->spec << 7;
    if (tex >= 0 && s->mip) {
        fb.frag.mode[0] |= 256; /* ge.frag works the level out */
        fb.frag.lod[0] = s->lod_bias;
        fb.frag.lod[1] = s->lod_const ? 1.0f : 0.0f;
        fb.frag.lod[2] = s->aniso > 1 ? (float)s->aniso : 1.0f;
    }
    for (int i = 0; i < 3; i++)
        fb.frag.fogc[i] = s->fog ? (float)((s->fog_color >> (8 * i)) & 255) / 255.0f : 0.0f;
    fb.frag.mode[1] = s->atest && !s->clear ? s->at_func & 7 : 8;
    fb.frag.mode[2] = s->at_ref;
    fb.frag.mode[3] = s->at_mask;
    for (int i = 0; i < 4; i++)
        fb.frag.env[i] = (float)((s->tenv >> (8 * i)) & 255) / 255.0f;
    if (tex < 0)
        smp = 0;
    int sc = t->scale;
    int sx = SDL_max(s->x0, 0) * sc, sy = SDL_max(s->y0, 0) * sc;
    int ex = SDL_min(s->x1 + 1, GT_W) * sc, ey = SDL_min(s->y1 + 1, GT_H) * sc;
    if (ex <= sx || ey <= sy)
        return;
    if (ge.nv + n > ge.capv) {
        int cap = SDL_max(ge.capv * 2, ge.nv + n + 4096);
        GpuVtx *nv = SDL_realloc(ge.v, sizeof *nv * (size_t)cap);
        if (!nv)
            return;
        ge.v = nv;
        ge.capv = cap;
    }
    memcpy(ge.v + ge.nv, v, sizeof *v * (size_t)n);
    Batch *last = ge.nb ? &ge.b[ge.nb - 1] : NULL;
    if (last && last->t == t && last->pipe == pi && last->first + last->count == ge.nv && last->sx == sx &&
        last->sy == sy && last->sw == ex - sx && last->sh == ey - sy && !memcmp(last->bc, bc, sizeof bc) &&
        last->tex == tex && last->sampler == (int)smp && last->st_ref == st_ref &&
        !memcmp(&last->frag, &fb.frag, sizeof fb.frag) && last->fx_pipe == fx_pipe) {
        last->count += n;
        if (fx_pipe >= 0) {
            last->area += area;
            last->bx0 = SDL_min(last->bx0, bx0), last->by0 = SDL_min(last->by0, by0);
            last->bx1 = SDL_max(last->bx1, bx1), last->by1 = SDL_max(last->by1, by1);
        }
    } else {
        if (ge.nb == ge.capb) {
            int cap = ge.capb ? ge.capb * 2 : 256;
            Batch *nb = SDL_realloc(ge.b, sizeof *nb * (size_t)cap);
            if (!nb)
                return;
            ge.b = nb;
            ge.capb = cap;
        }
        Batch *b = &ge.b[ge.nb++];
        b->t = t;
        b->pipe = pi;
        b->first = ge.nv;
        b->count = n;
        b->sx = sx;
        b->sy = sy;
        b->sw = ex - sx;
        b->sh = ey - sy;
        memcpy(b->bc, bc, sizeof bc);
        b->tex = tex;
        b->sampler = (int)smp;
        b->st_ref = st_ref;
        b->frag = fb.frag;
        b->fx_pipe = fx_pipe;
        b->area = area;
        b->bx0 = bx0, b->by0 = by0, b->bx1 = bx1, b->by1 = by1;
    }
    ge.nv += n;
}

/* A render pass into the target, drawing on what is there; the GE's vertices bound. */
static SDL_GPURenderPass *main_pass(SDL_GPUCommandBuffer *cb, GTarget *t)
{
    SDL_GPUColorTargetInfo ct = {.texture = t->color, .load_op = SDL_GPU_LOADOP_LOAD,
                                 .store_op = SDL_GPU_STOREOP_STORE};
    SDL_GPUDepthStencilTargetInfo dt = {
        .texture = t->depth,
        .load_op = t->fresh_depth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD,
        .store_op = SDL_GPU_STOREOP_STORE,
        .clear_depth = 0.0f,
        .stencil_load_op = t->fresh_depth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD,
        .stencil_store_op = SDL_GPU_STOREOP_STORE,
        .clear_stencil = 0,
    };
    t->fresh_depth = false;
    SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cb, &ct, 1, &dt);
    SDL_GPUBufferBinding vbb = {.buffer = ge.vbuf};
    SDL_BindGPUVertexBuffers(rp, 0, &vbb, 1);
    return rp;
}

/* One batch, with pipeline `pipe`, into a picture `div` times smaller than the target
 * (1: the target itself). *last_pipe and *prev: what the pass already has bound. */
static void draw_batch(SDL_GPURenderPass *rp, SDL_GPUCommandBuffer *cb, const Batch *b, int pipe, int div,
                       int *last_pipe, const Batch **prev)
{
    if (pipe != *last_pipe) {
        SDL_BindGPUGraphicsPipeline(rp, ge.pipes[pipe].p);
        *last_pipe = pipe;
    }
    const Batch *p = *prev;
    if (!p || p->tex != b->tex || p->sampler != b->sampler) {
        SDL_GPUTextureSamplerBinding tsb = {.texture = b->tex >= 0 ? ge.tex[b->tex].tex : white(),
                                            .sampler = sampler(b->sampler)};
        SDL_BindGPUFragmentSamplers(rp, 0, &tsb, 1);
    }
    if (!p || p->st_ref != b->st_ref)
        SDL_SetGPUStencilReference(rp, b->st_ref);
    if (!p || memcmp(&p->frag, &b->frag, sizeof b->frag))
        SDL_PushGPUFragmentUniformData(cb, 0, &b->frag, sizeof b->frag);
    *prev = b;
    /* The scissor is in target pixels, a multiple of the scale, so of div too. */
    SDL_Rect r = {b->sx / div, b->sy / div, b->sw / div, b->sh / div};
    SDL_SetGPUScissor(rp, &r);
    SDL_FColor c = {b->bc[0], b->bc[1], b->bc[2], b->bc[3]};
    SDL_SetGPUBlendConstants(rp, c);
    SDL_DrawGPUPrimitives(rp, (Uint32)b->count, 1, (Uint32)b->first, 0);
}

/* ---- See-through effects drawn smaller ----
 * A battle's big see-through effects (the barrier's ef_wal00, ten copies at once next
 * to the camera) cover the whole picture many times over: at 8x with 2x anti-aliasing
 * that is ten times 33 million blended pixels a frame. A run of such primitives in a
 * row (psp_gpu_ge_draw marks them) is drawn instead into a picture `div` times smaller
 * (fx_div: by default the anti-aliasing's factor, so at the internal resolution the
 * player picked), against the scene's depth shrunk to that size, then laid over the
 * target in one pass. The smaller picture starts black with alpha 1: an additive
 * primitive adds to its colour, an alpha-blended one blends its colour and multiplies
 * its alpha by 1 - source alpha, so that alpha is how much of the scene still shows.
 * Laid over: target = effects + target x alpha, the same sum (or the same chain of
 * alpha blends, in the same order) as drawing them straight in. The target's own alpha
 * (the PSP's stencil bits) isn't written by them. docs/DESIGN.md has the plan,
 * docs/mod-features/effects-resolution.md the setting. */

void psp_gpu_set_effects_resolution(int mode)
{
    SDL_SetAtomicInt(&ge.fx_mode, mode < 0 ? 0 : mode > 3 ? 3 : mode);
}

uint32_t psp_gpu_fx_runs(void) { return ge.fx_runs; }

/* How many times smaller the effects picture is for target t (1: not drawn that way).
 * Setting 1 = the anti-aliasing's factor, 2 = twice that, 3 = four times; lowered
 * until it divides the target's scale. */
static int fx_div(const GTarget *t)
{
    int mode = SDL_GetAtomicInt(&ge.fx_mode);
    if (mode <= 0 || !depth_sampled())
        return 1;
    int d = t->aa << (mode - 1);
    while (d > 1 && t->scale % d)
        d--;
    return d;
}

static bool fx_pipes(void)
{
    if (ge.fx_depth_pipe && ge.fx_over_pipe)
        return true;
    SDL_GPUShader *vs = shader(k_present_vert_spv, sizeof k_present_vert_spv, SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
    SDL_GPUShader *fd = shader(k_fx_depth_frag_spv, sizeof k_fx_depth_frag_spv, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    SDL_GPUShader *fo = shader(k_fx_over_frag_spv, sizeof k_fx_over_frag_spv, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
    if (vs && fd && !ge.fx_depth_pipe) {
        SDL_GPUGraphicsPipelineCreateInfo pi = {
            .vertex_shader = vs,
            .fragment_shader = fd,
            .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
            .depth_stencil_state = {.compare_op = SDL_GPU_COMPAREOP_ALWAYS, .enable_depth_test = true,
                                    .enable_depth_write = true},
            .target_info = {.num_color_targets = 0, .depth_stencil_format = ds_format(),
                            .has_depth_stencil_target = true},
        };
        ge.fx_depth_pipe = SDL_CreateGPUGraphicsPipeline(g.dev, &pi);
    }
    if (vs && fo && !ge.fx_over_pipe) {
        SDL_GPUColorTargetDescription ct = {
            .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            .blend_state = {
                .enable_blend = true,
                .src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
                .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
                .color_blend_op = SDL_GPU_BLENDOP_ADD,
                .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO,
                .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
                .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            },
        };
        SDL_GPUGraphicsPipelineCreateInfo pi = {
            .vertex_shader = vs,
            .fragment_shader = fo,
            .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
            .target_info = {.color_target_descriptions = &ct, .num_color_targets = 1},
        };
        ge.fx_over_pipe = SDL_CreateGPUGraphicsPipeline(g.dev, &pi);
    }
    if (vs) SDL_ReleaseGPUShader(g.dev, vs);
    if (fd) SDL_ReleaseGPUShader(g.dev, fd);
    if (fo) SDL_ReleaseGPUShader(g.dev, fo);
    if (!ge.fx_depth_pipe || !ge.fx_over_pipe) {
        SDL_Log("[gpu] the smaller effects picture is off (pipelines failed: %s)", SDL_GetError());
        ge.depth_sampled = -1;
        return false;
    }
    return true;
}

/* The smaller pictures for target t at w x h. */
static bool fx_textures(GTarget *t, int w, int h)
{
    if (t->fx_color && t->fx_w == w && t->fx_h == h)
        return true;
    if (t->fx_color) SDL_ReleaseGPUTexture(g.dev, t->fx_color);
    if (t->fx_depth) SDL_ReleaseGPUTexture(g.dev, t->fx_depth);
    SDL_GPUTextureCreateInfo ti = {.type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                   .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                   .width = (Uint32)w, .height = (Uint32)h, .layer_count_or_depth = 1,
                                   .num_levels = 1};
    t->fx_color = SDL_CreateGPUTexture(g.dev, &ti);
    ti.format = ds_format();
    ti.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    t->fx_depth = SDL_CreateGPUTexture(g.dev, &ti);
    t->fx_w = w;
    t->fx_h = h;
    if (t->fx_color && t->fx_depth)
        return true;
    if (t->fx_color) SDL_ReleaseGPUTexture(g.dev, t->fx_color);
    if (t->fx_depth) SDL_ReleaseGPUTexture(g.dev, t->fx_depth);
    t->fx_color = t->fx_depth = NULL;
    t->fx_w = t->fx_h = 0;
    return false;
}

/* Where the run of marked batches starting at i ends (the first one past it), if it is
 * worth drawing smaller: its triangles cover their box at least twice over on average
 * (ten copies of the barrier's wall), and the box isn't tiny. Otherwise i: drawn as
 * usual (one spark costs less than the two extra passes). */
static int fx_run_end(int i)
{
    GTarget *t = ge.b[i].t;
    if (ge.b[i].fx_pipe < 0)
        return i;
    float area = 0, x0 = GT_W, y0 = GT_H, x1 = 0, y1 = 0;
    int j = i;
    for (; j < ge.nb && ge.b[j].t == t && ge.b[j].fx_pipe >= 0; j++) {
        const Batch *b = &ge.b[j];
        area += b->area;
        x0 = SDL_min(x0, b->bx0), y0 = SDL_min(y0, b->by0), x1 = SDL_max(x1, b->bx1), y1 = SDL_max(y1, b->by1);
    }
    float box = x1 > x0 && y1 > y0 ? (x1 - x0) * (y1 - y0) : 0.0f;
    if (box < 32.0f * 32.0f || area < 2.0f * box)
        return i;
    int d = fx_div(t);
    if (d <= 1 || !fx_pipes())
        return i;
    int fs = t->scale / d;
    if (!fx_textures(t, GT_W * fs, GT_H * fs))
        return i;
    return j;
}

/* Batches i..j-1 (one target's run, fx_run_end) drawn smaller and laid over the target. */
static void fx_run(SDL_GPUCommandBuffer *cb, GTarget *t, int i, int j)
{
    int d = fx_div(t), fs = t->scale / d;
    /* The run's box in 1x pixels, whole pixels. */
    float fx0 = GT_W, fy0 = GT_H, fx1 = 0, fy1 = 0;
    for (int k = i; k < j; k++) {
        fx0 = SDL_min(fx0, ge.b[k].bx0), fy0 = SDL_min(fy0, ge.b[k].by0);
        fx1 = SDL_max(fx1, ge.b[k].bx1), fy1 = SDL_max(fy1, ge.b[k].by1);
    }
    int x0 = (int)floorf(fx0), y0 = (int)floorf(fy0), x1 = (int)ceilf(fx1), y1 = (int)ceilf(fy1);
    x0 = SDL_max(x0, 0), y0 = SDL_max(y0, 0), x1 = SDL_min(x1, GT_W), y1 = SDL_min(y1, GT_H);
    int32_t n[4] = {d, 0, 0, 0};
    /* 1: the scene's depth so far, shrunk (the middle sample of each d x d block). */
    SDL_GPUDepthStencilTargetInfo dt = {.texture = t->fx_depth, .load_op = SDL_GPU_LOADOP_DONT_CARE,
                                        .store_op = SDL_GPU_STOREOP_STORE,
                                        .stencil_load_op = SDL_GPU_LOADOP_DONT_CARE,
                                        .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE};
    SDL_GPURenderPass *rp = SDL_BeginGPURenderPass(cb, NULL, 0, &dt);
    if (!rp)
        return;
    SDL_BindGPUGraphicsPipeline(rp, ge.fx_depth_pipe);
    SDL_GPUTextureSamplerBinding sb = {.texture = t->depth, .sampler = g.nearest};
    SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
    SDL_PushGPUFragmentUniformData(cb, 0, n, sizeof n);
    SDL_Rect box = {x0 * fs, y0 * fs, (x1 - x0) * fs, (y1 - y0) * fs};
    SDL_SetGPUScissor(rp, &box);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    /* 2: the run, into the smaller picture (black, alpha 1: all of the scene shows). */
    SDL_GPUColorTargetInfo ct = {.texture = t->fx_color, .load_op = SDL_GPU_LOADOP_CLEAR,
                                 .clear_color = {0.0f, 0.0f, 0.0f, 1.0f}, .store_op = SDL_GPU_STOREOP_STORE};
    dt.load_op = SDL_GPU_LOADOP_LOAD;
    dt.store_op = SDL_GPU_STOREOP_DONT_CARE;
    rp = SDL_BeginGPURenderPass(cb, &ct, 1, &dt);
    if (!rp)
        return;
    SDL_GPUBufferBinding vbb = {.buffer = ge.vbuf};
    SDL_BindGPUVertexBuffers(rp, 0, &vbb, 1);
    int last_pipe = -1;
    const Batch *prev = NULL;
    for (int k = i; k < j; k++)
        draw_batch(rp, cb, &ge.b[k], ge.b[k].fx_pipe, d, &last_pipe, &prev);
    SDL_EndGPURenderPass(rp);
    /* 3: laid over the target: colour + target x alpha, the box only. */
    SDL_GPUColorTargetInfo ot = {.texture = t->color, .load_op = SDL_GPU_LOADOP_LOAD,
                                 .store_op = SDL_GPU_STOREOP_STORE};
    rp = SDL_BeginGPURenderPass(cb, &ot, 1, NULL);
    if (!rp)
        return;
    SDL_BindGPUGraphicsPipeline(rp, ge.fx_over_pipe);
    sb.texture = t->fx_color;
    SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
    SDL_PushGPUFragmentUniformData(cb, 0, n, sizeof n);
    box = (SDL_Rect){x0 * t->scale, y0 * t->scale, (x1 - x0) * t->scale, (y1 - y0) * t->scale};
    SDL_SetGPUScissor(rp, &box);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    ge.fx_runs++;
}

void psp_gpu_ge_flush(void)
{
    if (!g.dev)
        return;
    if (!ge.nb) {
        ge.nv = 0;
        return;
    }
    uint32_t bytes = (uint32_t)(ge.nv * (int)sizeof(GpuVtx));
    if (bytes > ge.vsize) {
        uint32_t size = SDL_max(bytes, ge.vsize * 2);
        if (ge.vbuf) SDL_ReleaseGPUBuffer(g.dev, ge.vbuf);
        if (ge.vtb) SDL_ReleaseGPUTransferBuffer(g.dev, ge.vtb);
        SDL_GPUBufferCreateInfo bi = {.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = size};
        ge.vbuf = SDL_CreateGPUBuffer(g.dev, &bi);
        SDL_GPUTransferBufferCreateInfo ti = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = size};
        ge.vtb = SDL_CreateGPUTransferBuffer(g.dev, &ti);
        ge.vsize = ge.vbuf && ge.vtb ? size : 0;
    }
    SDL_GPUCommandBuffer *cb = ge.vsize ? SDL_AcquireGPUCommandBuffer(g.dev) : NULL;
    void *map = cb ? SDL_MapGPUTransferBuffer(g.dev, ge.vtb, true) : NULL;
    if (!map) {
        if (cb) SDL_CancelGPUCommandBuffer(cb);
        ge.nb = ge.nv = 0;
        return;
    }
    memcpy(map, ge.v, bytes);
    SDL_UnmapGPUTransferBuffer(g.dev, ge.vtb);
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTransferBufferLocation from = {.transfer_buffer = ge.vtb};
    SDL_GPUBufferRegion to = {.buffer = ge.vbuf, .size = bytes};
    SDL_UploadToGPUBuffer(cp, &from, &to, true);
    SDL_EndGPUCopyPass(cp);
    white(); /* made (and uploaded) before the draws */
    float scale[4] = {2.0f / GT_W, 2.0f / GT_H, 0, 0};
    SDL_PushGPUVertexUniformData(cb, 0, scale, sizeof scale);
    for (int i = 0; i < ge.nb;) {
        GTarget *t = ge.b[i].t;
        SDL_GPURenderPass *rp = main_pass(cb, t);
        int last_pipe = -1;
        const Batch *prev = NULL;
        while (i < ge.nb && ge.b[i].t == t) {
            int j = fx_run_end(i);
            if (j > i) {
                /* A run of see-through primitives drawn smaller, then the pass goes on. */
                SDL_EndGPURenderPass(rp);
                fx_run(cb, t, i, j);
                i = j;
                rp = main_pass(cb, t);
                last_pipe = -1;
                prev = NULL;
                continue;
            }
            draw_batch(rp, cb, &ge.b[i], ge.b[i].pipe, 1, &last_pipe, &prev);
            i++;
        }
        SDL_EndGPURenderPass(rp);
    }
    SDL_SubmitGPUCommandBuffer(cb);
    ge.nb = ge.nv = 0;
}

void psp_gpu_ge_end_list(void)
{
    if (!g.dev || !ge.lock)
        return;
    psp_gpu_ge_flush();
    /* The software GE has drawn the same list into VRAM: the mirrors take its rows, so
     * that a row that differs later was written by the game itself. */
    SDL_LockMutex(ge.lock);
    for (int i = 0; i < MAX_GT; i++)
        if (ge.t[i].color && ge.t[i].touched) {
            sync_mirror(&ge.t[i]);
            ge.t[i].touched = false;
        }
    SDL_UnlockMutex(ge.lock);
    ge.cur = NULL;
    ge.gen++;
}

SDL_Texture *psp_gpu_ge_shown(uint32_t fbp, int psm, int fbw)
{
    if (!g.dev || !ge.lock)
        return NULL;
    SDL_LockMutex(ge.lock);
    bury();
    SDL_Texture *out = NULL;
    for (int i = 0; i < MAX_GT; i++) {
        GTarget *t = &ge.t[i];
        /* GPU-only: shown even with a primitive left out (VRAM has no better picture). */
        if (!t->color || t->fbp != fbp || t->psm != psm || t->fbw != fbw || (t->unsup && !t->gpu_only) ||
            vram_changed(t))
            continue;
        /* Anti-aliasing: the picture drawn aa times larger, averaged down to the internal
         * resolution here before it is shown (the software GE's supersampling). */
        int res = t->aa > 1 ? t->scale / t->aa : t->scale;
        if (t->aa > 1) {
            if (!t->resolved) {
                SDL_GPUTextureCreateInfo ti = {.type = SDL_GPU_TEXTURETYPE_2D,
                                               .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                               .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET,
                                               .width = (Uint32)(GT_W * res), .height = (Uint32)(GT_H * res),
                                               .layer_count_or_depth = 1, .num_levels = 1};
                t->resolved = SDL_CreateGPUTexture(g.dev, &ti);
            }
            SDL_GPUCommandBuffer *cb = t->resolved ? SDL_AcquireGPUCommandBuffer(g.dev) : NULL;
            if (!cb)
                continue;
            box_pass(cb, t->color, t->aa, t->resolved);
            SDL_SubmitGPUCommandBuffer(cb);
        }
        if (!t->shown) {
            SDL_PropertiesID p = SDL_CreateProperties();
            SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);
            SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, GT_W * res);
            SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, GT_H * res);
            SDL_SetPointerProperty(p, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER,
                                   t->aa > 1 ? t->resolved : t->color);
            t->shown = SDL_CreateTextureWithProperties(g.renderer, p);
            SDL_DestroyProperties(p);
            if (t->shown)
                SDL_SetTextureBlendMode(t->shown, SDL_BLENDMODE_NONE);
        }
        out = t->shown;
        if (out && SDL_GetAtomicInt(&g.post_on)) {
            SDL_Texture *p = post_pass(t->aa > 1 ? t->resolved : t->color, GT_W * res, GT_H * res);
            if (p)
                out = p;
        }
    }
    SDL_UnlockMutex(ge.lock);
    return out;
}

static bool download(SDL_GPUTexture *tex, uint32_t tw, uint32_t th, uint32_t *rgba, int *w, int *h);

bool psp_gpu_ge_download(uint32_t fbp, uint32_t *rgba, int *w, int *h)
{
    GTarget *t = NULL;
    for (int i = 0; i < MAX_GT; i++)
        if (ge.t[i].color && ge.t[i].fbp == fbp)
            t = &ge.t[i];
    if (!t)
        return false;
    psp_gpu_ge_flush();
    return download(t->color, (uint32_t)(GT_W * t->scale), (uint32_t)(GT_H * t->scale), rgba, w, h);
}

bool psp_gpu_ge_download_shown(uint32_t fbp, uint32_t *rgba, int *w, int *h)
{
    GTarget *t = NULL;
    for (int i = 0; i < MAX_GT; i++)
        if (ge.t[i].color && ge.t[i].fbp == fbp)
            t = &ge.t[i];
    if (!t || t->aa < 2 || !t->resolved)
        return false;
    return download(t->resolved, (uint32_t)(GT_W * t->scale / t->aa), (uint32_t)(GT_H * t->scale / t->aa), rgba,
                    w, h);
}

static bool download(SDL_GPUTexture *tex, uint32_t tw, uint32_t th, uint32_t *rgba, int *w, int *h)
{
    SDL_GPUTransferBufferCreateInfo bi = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = tw * th * 4};
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(g.dev, &bi);
    SDL_GPUCommandBuffer *cb = tb ? SDL_AcquireGPUCommandBuffer(g.dev) : NULL;
    if (!cb) {
        if (tb) SDL_ReleaseGPUTransferBuffer(g.dev, tb);
        return false;
    }
    SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(cb);
    SDL_GPUTextureRegion from = {.texture = tex, .w = tw, .h = th, .d = 1};
    SDL_GPUTextureTransferInfo to = {.transfer_buffer = tb, .pixels_per_row = tw};
    SDL_DownloadFromGPUTexture(cp, &from, &to);
    SDL_EndGPUCopyPass(cp);
    SDL_GPUFence *f = SDL_SubmitGPUCommandBufferAndAcquireFence(cb);
    bool ok = f && SDL_WaitForGPUFences(g.dev, true, &f, 1);
    if (f) SDL_ReleaseGPUFence(g.dev, f);
    void *map = ok ? SDL_MapGPUTransferBuffer(g.dev, tb, false) : NULL;
    if (map) {
        memcpy(rgba, map, (size_t)tw * th * 4);
        SDL_UnmapGPUTransferBuffer(g.dev, tb);
        *w = (int)tw;
        *h = (int)th;
    }
    SDL_ReleaseGPUTransferBuffer(g.dev, tb);
    return map != NULL;
}
