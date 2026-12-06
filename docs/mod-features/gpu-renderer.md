# The GPU renderer (in development)

**Not in the original game.** The port normally draws the game on the CPU: its own
software copy of the PSP's graphics chip. The GPU renderer moves that drawing onto the
graphics card, so the internal resolution and anti-aliasing can run at full speed. It
is being built in steps (the plan: `docs/DESIGN.md`, "Plan: a GPU renderer").

**What it does today (step 5):** the port starts the graphics card (Vulkan) and makes the
window's renderer on it. The graphics card draws the game's primitives (shapes, sprites,
textures in every PSP format, the texture functions, the alpha test, blending, the
depth test, fog, the separate specular colour, the stencil, pixel masks and mipmaps) at
the internal resolution, into its own copy of the screen. **Menus, story scenes and
battles come from the graphics card** (sharp at 2x and above).

**The CPU stops drawing what the graphics card draws:** once a screen has drawn 30
frames in a row that the graphics card could draw whole (half a second), the CPU skips
drawing that screen. When something needs the picture in the PSP's memory (the OKE
card picture, a replay movie, a screenshot), the graphics card's picture is copied back
there first. A frame with something the graphics card can't draw puts the CPU back to
work from the next frame (that one frame shows without the missing piece).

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
   - When you quit: `[gpu] frames shown: N drawn by the GPU, M from the software GE`,
     then `[gpu] frames the CPU didn't draw (GPU only): A, drawn by both: B; pictures
     copied back to VRAM: C`. A much bigger than B means the CPU was saved the work.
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

- Not on the GPU yet: logic ops, the colour test, two blend modes (doubled alpha,
  absolute difference), DXT textures. A frame with one of them is shown from the
  CPU's picture, at 1x; while the CPU was skipping that screen, that one frame shows
  without the missing piece, and the CPU draws again from the next frame.
- Pictures the game draws off screen and then uses as a texture (emblems, card
  pictures) are still drawn by the CPU at 1x, so they stay 1x (a later step).
- **With GPU on, the internal resolution applies only to the GPU's picture.** The
  CPU's picture is drawn at 1x, so a frame shown from the CPU looks like 1x.
- A picture copied back to the PSP's memory is scaled to 1x on the graphics card
  (an average of each 2 x 2 pixels at 2x); its alpha is the GPU's alpha, standing in for
  the PSP's stencil bits. The game reads the screen this way only for the OKE card
  picture and the replay movie (as far as the code shows).
- To compare with how step 4 worked (the CPU drawing every frame as well), start the
  port with `--gpu-both`.
- Anti-aliasing isn't on the GPU yet (step 6).
- The GPU's picture keeps 8 bits a channel where the game draws into a 16-bit buffer,
  and doesn't dither it: smooth gradients can look a touch smoother than the PSP's.
  "PSP dithering" in the settings menu applies to Software only.
- The PSP keeps the stencil in the colour buffer's alpha; the GPU keeps a separate
  stencil and copies the alpha into it as the game draws. That covers what the game
  does (battle shadows), but it is an approximation.
- Tested in the cloud with Mesa's lavapipe (Vulkan on the CPU), on test drawings and on
  the game's menus, story, a battle and the OKE card picture. Step 1 was checked on
  Windows with an RTX 3060; **step 5 on Windows: not tested yet**, and the speed-up
  can't be measured in the cloud (there the "graphics card" runs on the CPU too).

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
