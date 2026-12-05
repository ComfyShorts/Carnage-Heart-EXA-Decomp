# The GPU renderer (in development)

**Not in the original game.** The port normally draws the game on the CPU: its own
software copy of the PSP's graphics chip. The GPU renderer moves that drawing onto the
graphics card, so the internal resolution and anti-aliasing can run at full speed. It
is being built in steps (the plan: `docs/DESIGN.md`, "Plan: a GPU renderer").

**What it does today (step 3):** the port starts the graphics card (Vulkan) and makes the
window's renderer on it. The graphics card draws the game's primitives (shapes, sprites,
textures in every PSP format, the texture functions, the alpha test, blending, the
depth test) at the internal resolution, into its own copy of the screen. **The CPU still
draws everything as well**, and the window shows the graphics card's picture only when a
whole frame was something it can draw. In practice that means **menus and story scenes
come from the graphics card** (sharp at 2x and above), while **battles are still the
CPU's picture** until fog and stencil arrive in step 4.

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
   - `[gpu] not on the GPU yet: fog (...)` (or stencil, mipmaps): expected; such frames
     (battles) are shown from the CPU's picture.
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

- Step 3: fog, the separate specular colour, stencil, mipmaps, pixel masks, textured
  lines and points aren't on the GPU yet (step 4), nor pictures the game draws into a
  texture and reads back (step 5). A frame with any of them is shown from the CPU's
  picture. That covers battles.
- **With GPU on, the internal resolution applies only to the GPU's picture.** The
  CPU's picture is drawn at 1x then (drawing it large as well would cost the CPU time
  the GPU renderer is meant to save), so **battles look like 1x with GPU on** until
  step 4. Use Software for sharp battles in the meantime.
- Anti-aliasing isn't on the GPU yet (step 6).
- The GPU's picture keeps 8 bits a channel where the game draws into a 16-bit buffer,
  and doesn't dither it yet: smooth gradients can look a touch smoother than the PSP's.
- Tested in the cloud with Mesa's lavapipe (Vulkan on the CPU), on test drawings and on
  the game's menus, story and a battle. Step 1 was checked on Windows with an RTX 3060;
  **step 3 on Windows: not tested yet.**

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
  `gpu_ge_draw_2x`; skip without Vulkan; in the
  cloud: `apt-get install libvulkan1:i386 mesa-vulkan-drivers:i386`, and the Linux SDL
  built with Vulkan by `tools/setup_pc_deps.sh`).
