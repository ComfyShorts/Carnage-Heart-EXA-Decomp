# The GPU renderer (in development)

**Not in the original game.** The port normally draws the game on the CPU: its own
software copy of the PSP's graphics chip. The GPU renderer moves that drawing onto the
graphics card, so the internal resolution and anti-aliasing can run at full speed. It
is being built in steps (the plan: `docs/DESIGN.md`, "Plan: a GPU renderer").

**What it does today (step 2):** the port starts the graphics card (Vulkan) and makes the
window's renderer on it (step 1). The game's untextured drawing (clears, flat and
shaded triangles, sprites, lines, points, blending, the depth test) is now also drawn
by the graphics card, at the internal resolution, into its own copy of the screen.
**The CPU still draws everything as well**, and the window shows the graphics card's
picture only when a whole frame was something it can draw. Nearly every game screen
uses textures, which come in step 3, so for now you will almost always see the CPU's
picture. This step checks that the GPU's drawing matches the CPU's.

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
   - `[gpu] not on the GPU yet: textures (...)`: expected in step 2; that frame is
     shown from the CPU's picture.
   - `[gpu] a frame drawn by the GPU is on screen`: the graphics card's own picture was
     shown (only on screens without textures, so maybe never in step 2).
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

- Step 2: textures aren't on the GPU yet, so game screens are still shown from the
  CPU's picture.
- **With GPU on, the internal resolution and anti-aliasing apply only to the GPU's
  picture.** The CPU's picture is drawn at 1x then (drawing it large as well would cost
  the CPU time the GPU renderer is meant to save), so until step 3 the game looks like
  1x with GPU on. Use Software for the sharp CPU picture in the meantime.
- Anti-aliasing isn't on the GPU yet (step 6).
- Tested in the cloud with Mesa's lavapipe (Vulkan on the CPU). Step 1 was checked on
  Windows with an RTX 3060; **step 2 on Windows: not tested yet.**

## Where it lives

- `src/platform/gpu.c` / `gpu.h`: the GPU device, the shared renderer, the present
  shader's pipeline; the GPU copies of the displayed buffers and their pipelines.
- `src/platform/ge.c`: "the GPU renderer" section sends primitives to `gpu.c`.
- `src/platform/shaders/*.vert`, `*.frag`: the shaders (GLSL). `tools/build_shaders.sh`
  compiles them to SPIR-V into `src/platform/shaders/gen/` (kept in the repository, so
  building the port doesn't need the shader tools).
- `src/platform/sdl_platform.c`: the window made on the GPU, or the usual renderer when
  the GPU can't start.
- Tests: `ctest --test-dir build/pc-m32 -R gpu` (`gpu_present`, `gpu_ge_draw`,
  `gpu_ge_draw_2x`; skip without Vulkan; in the
  cloud: `apt-get install libvulkan1:i386 mesa-vulkan-drivers:i386`, and the Linux SDL
  built with Vulkan by `tools/setup_pc_deps.sh`).
