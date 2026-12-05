/* The GPU renderer, step 1 (see gpu.h). */
#include "gpu.h"

#include <string.h>

#include "shaders/gen/present_frag.h"
#include "shaders/gen/present_vert.h"

static struct {
    SDL_GPUDevice *dev;
    SDL_Renderer *renderer;
    SDL_GPUGraphicsPipeline *present;
    SDL_GPUSampler *nearest;
    SDL_GPUTexture *src, *dst;       /* the uploaded picture, and the shader's output */
    SDL_GPUTransferBuffer *upload;
    SDL_Texture *shown;              /* dst, as the renderer's texture */
    int w, h;
} g;

static SDL_GPUShader *shader(const unsigned char *code, size_t size, SDL_GPUShaderStage stage, int samplers)
{
    SDL_GPUShaderCreateInfo ci = {
        .code_size = size,
        .code = code,
        .entrypoint = "main",
        .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = stage,
        .num_samplers = (Uint32)samplers,
    };
    return SDL_CreateGPUShader(g.dev, &ci);
}

static bool make_pipeline(void)
{
    SDL_GPUShader *vs = shader(k_present_vert_spv, sizeof k_present_vert_spv, SDL_GPU_SHADERSTAGE_VERTEX, 0);
    SDL_GPUShader *fs = shader(k_present_frag_spv, sizeof k_present_frag_spv, SDL_GPU_SHADERSTAGE_FRAGMENT, 1);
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
    SDL_ReleaseGPUShader(g.dev, vs);
    SDL_ReleaseGPUShader(g.dev, fs);
    if (!g.present) {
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
    return g.nearest != NULL;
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
    SDL_Log("[gpu] GPU device: %s (the picture is shown through the GPU; the game is still drawn by the CPU)",
            SDL_GetGPUDeviceDriver(g.dev));
    return true;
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

void psp_gpu_shutdown(void)
{
    if (!g.dev)
        return;
    SDL_WaitForGPUIdle(g.dev);
    free_textures();
    if (g.present) SDL_ReleaseGPUGraphicsPipeline(g.dev, g.present);
    if (g.nearest) SDL_ReleaseGPUSampler(g.dev, g.nearest);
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
    SDL_BindGPUGraphicsPipeline(rp, g.present);
    SDL_GPUTextureSamplerBinding sb = {.texture = g.src, .sampler = g.nearest};
    SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
    SDL_DrawGPUPrimitives(rp, 3, 1, 0, 0);
    SDL_EndGPURenderPass(rp);
    SDL_SubmitGPUCommandBuffer(cb);
    return g.shown;
}
