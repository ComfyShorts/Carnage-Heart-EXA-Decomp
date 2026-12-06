# The GPU renderer (in development)

**Not in the original game.** The port normally draws the game on the CPU: its own
software copy of the PSP's graphics chip. The GPU renderer moves that drawing onto the
graphics card, so the internal resolution and anti-aliasing can run at full speed. It
is being built in steps (the plan: `docs/DESIGN.md`, "Plan: a GPU renderer").

**What it does today (step 4):** the port starts the graphics card (Vulkan) and makes the
window's renderer on it. The graphics card draws the game's primitives (shapes, sprites,
textures in every PSP format, the texture functions, the alpha test, blending, the
depth test, fog, the separate specular colour, the stencil, pixel masks and mipmaps) at
the internal resolution, into its own copy of the screen. **The CPU still draws
everything as well**, and the window shows the graphics card's picture whenever a whole
frame was something it can draw. In practice **menus, story scenes and battles now come
from the graphics card** (sharp at 2x and above). The CPU still does all the work it did
before, so the GPU doesn't make the game faster yet: that comes once the CPU can stop
drawing (step 5).

Software is the default for now. Once the GPU renderer draws the game and matches the
software picture on your tests, GPU becomes the default and Software stays as an
option.

## How to use it

1. Open the settings menu: **F1**, or **START + SELECT** together on the gamepad.
2. **Settings > Graphics**, the **Renderer** section on the right: **Drawing** >
   **GPU (in development)**.
3. Close the menu and **restart the game** (it takes effect at the next start).
4. In the log (the `run.bat` window), look for:
   - `[gpu] GPU device: vulkan ...` and `renderer gpu`: it works.
   - `[gpu] a frame drawn by the GPU is on screen`: the graphics card's own picture was
     shown (a menu, for example).
   - `[gpu] not on the GPU yet: ...` (a logic op, for example): such a frame is shown
     from the CPU's picture. A few in a battle are expected.
   - When you quit: `[gpu] frames shown: N drawn by the GPU, M from the software GE`.
   - `[platform] the GPU renderer can't start: drawing as before (software)`, with a
     `[gpu]` line saying why above it: it didn't, and the game carries on in software.

Or in `settings.ini`:

```ini
[graphics]
backend = gpu # software, or gpu: the GPU renderer, in development (next start)
```

To go back: Drawing > Software, or `backend = software`, and restart.

## What it needs

- A graphics card with a **Vulkan** driver that has 32-bit support (NVIDIA, AMD and
  Intel's Windows drivers include it). Nothing extra ships with the port: `SDL3.dll`
  already has SDL's GPU support.
- "Present with" (same page) doesn't apply while GPU is on: the window's renderer is
  always SDL's GPU renderer then.

## Limits

- Step 4: logic ops, the colour test, two blend modes (doubled alpha, absolute
  difference), DXT textures and pictures the game draws into a texture and reads back
  (step 5: drawn by the CPU at 1x, so they stay 1x) aren't on the GPU yet. A frame with
  one of the first group is shown from the CPU's picture, at 1x.
- **With GPU on, the internal resolution applies only to the GPU's picture.** The
  CPU's picture is drawn at 1x (drawing it large as well would cost the CPU time the
  GPU renderer is meant to save), so a frame shown from the CPU looks like 1x.
- **The CPU still draws every frame too**, so the frame rate is the same as Software at
  1x for now; the speed-up comes in step 5.
- Anti-aliasing isn't on the GPU yet (step 6).
- The GPU's picture keeps 8 bits a channel where the game draws into a 16-bit buffer,
  and doesn't dither it: smooth gradients can look a touch smoother than the PSP's.
  "PSP dithering" in the settings menu applies to Software only.
- The PSP keeps the stencil in the colour buffer's alpha; the GPU keeps a separate
  stencil and copies the alpha into it as the game draws. That covers what the game
  does (battle shadows), but it is an approximation.
- Tested in the cloud with Mesa's lavapipe (Vulkan on the CPU), on test drawings and on
  the game's menus, story and a battle. Step 1 was checked on Windows with an RTX 3060;
  **step 4 on Windows: not tested yet.**

## Where it lives

- `src/platform/gpu.c` / `gpu.h`: the GPU device, the shared renderer, the present
  shader's pipeline; the GPU copies of the displayed buffers and their pipelines.
- `src/platform/ge.c`: "the GPU renderer" section sends primitives to `gpu.c`, and
  decodes textures for it (kept on the GPU by a hash of their bytes and CLUT).
- `src/platform/shaders/*.vert`, `*.frag`: the shaders (GLSL). `tools/build_shaders.sh`
  compiles them to SPIR-V into `src/platform/shaders/gen/` (kept in the repository, so
  building the port doesn't need the shader tools).
- `src/platform/sdl_platform.c`: the window made on the GPU, or the usual renderer when
  the GPU can't start.
- Tests: `ctest --test-dir build/pc-m32 -R gpu` (`gpu_present`, `gpu_ge_draw`,
  `gpu_ge_draw_2x` .. `_4x`; skip without Vulkan; in the
  cloud: `apt-get install libvulkan1:i386 mesa-vulkan-drivers:i386`, and the Linux SDL
  built with Vulkan by `tools/setup_pc_deps.sh`).
