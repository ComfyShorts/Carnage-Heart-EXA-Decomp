# Sharpening

**Not in the original game.** Makes edges and texture detail in the finished picture
crisper. It is contrast-adaptive (the idea behind AMD's FidelityFX CAS): it sharpens
more where the picture is soft and less where it already has strong contrast, so edges
don't get bright halos.

**Off by default** (0 %). Needs the **GPU renderer** (the default drawing).

## How to use it

1. **F1** (or **START + SELECT** on the gamepad) opens the settings menu.
2. **Settings > Picture effects**, section **Sharpness and edges**: **Sharpening**,
   0 to 100 %. Drag the slider or click **-** / **+**. It shows at once.
3. Saved in `settings.ini` when the menu closes:

```ini
[graphics]
sharpen = 0 # percent, 0 to 100
```

When it helps:

- With **Texture filtering: Always smooth** or **Trilinear**, which soften textures.
- With an internal resolution below your window's size (for example 2x in a 4K
  window): the enlarged picture is soft.
- With **FXAA** (same page), which blurs a little.

At high internal resolutions with anti-aliasing there is little left to sharpen.

## Limits

- GPU renderer only. Works on the picture at the internal resolution, before it is
  scaled to the window.
- Only the window's picture: screenshots with `--shot` and the game's own saved
  pictures are as the game drew them.

## Where it lives

`src/platform/shaders/post.frag` (`sharpen`), `src/platform/gpu.c`. Test: `gpu_present`
(a flat picture stays flat, a soft edge gets steeper; cloud, not tested on a real GPU).
