# FXAA (fast edge smoothing)

**Not in the original game.** FXAA finds stair-stepped edges in the finished picture
and blends along them. It is far cheaper than **Anti-aliasing** (supersampling, on the
Graphics page), which draws the whole picture larger, but it is softer: it can blur
small text and the game's pixel art a little.

**Off by default.** Needs the **GPU renderer** (the default drawing).

## How to use it

1. **F1** (or **START + SELECT** on the gamepad) opens the settings menu.
2. **Settings > Picture effects**, section **Sharpness and edges**: tick **FXAA**.
   It shows at once.
3. Saved in `settings.ini` when the menu closes:

```ini
[graphics]
fxaa = no # yes to turn it on
```

Tips:

- It works on the picture at the internal resolution. At 1x the steps it smooths are
  whole PSP pixels, so it blurs more; at 4x and above it only softens the last
  bit of jagginess.
- Supersampling (Anti-aliasing 2x) gives cleaner edges if your card can afford it.
  Both together is fine.
- A little **Sharpening** (same page, 20-40 %) brings back crispness after FXAA.

## Limits

- GPU renderer only; only the window's picture (not `--shot` or the game's own
  pictures).

## Where it lives

`src/platform/shaders/post.frag` (`fxaa`), `src/platform/gpu.c`. Test: `gpu_present`
(a flat picture stays as it is, a stepped edge gets in-between colours; cloud, not
tested on a real GPU).
