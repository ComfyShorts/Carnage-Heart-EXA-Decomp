# The GPU renderer (in development)

**Not in the original game.** The port normally draws the game on the CPU: its own
software copy of the PSP's graphics chip. The GPU renderer moves that drawing onto the
graphics card, so the internal resolution and anti-aliasing can run at full speed. It
is being built in steps (the plan: `docs/DESIGN.md`, "Plan: a GPU renderer").

**What it does today (step 1):** the port starts the graphics card (Vulkan), makes the
window's renderer on it, and shows the finished picture through the port's own GPU
shader. **The game itself is still drawn by the CPU**, so it looks and runs the same as
with Software. This step checks that the GPU path works on your PC before the real
drawing moves over.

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

- Step 1 only: the game is still drawn by the CPU. The frame rate at 2x internal
  resolution is the same as with Software.
- Tested in the cloud with Mesa's lavapipe (Vulkan on the CPU). **On Windows with a real
  graphics card: not tested yet.**

## Where it lives

- `src/platform/gpu.c` / `gpu.h`: the GPU device, the shared renderer, the present
  shader's pipeline.
- `src/platform/shaders/*.vert`, `*.frag`: the shaders (GLSL). `tools/build_shaders.sh`
  compiles them to SPIR-V into `src/platform/shaders/gen/` (kept in the repository, so
  building the port doesn't need the shader tools).
- `src/platform/sdl_platform.c`: the window made on the GPU, or the usual renderer when
  the GPU can't start.
- Test: `ctest --test-dir build/pc-m32 -R gpu_present` (skips without Vulkan; in the
  cloud: `apt-get install libvulkan1:i386 mesa-vulkan-drivers:i386`, and the Linux SDL
  built with Vulkan by `tools/setup_pc_deps.sh`).
