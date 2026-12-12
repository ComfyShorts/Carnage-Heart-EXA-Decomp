# Big see-through effects: drawn smaller (GPU renderer)

**Not in the original game.** This is a speed option of the port's GPU renderer. The
PSP draws everything at 480 x 272, so it never had this problem.

## What it does

Some battle effects cover the whole screen many times over. The clearest case is the
map's barrier: while an OKE pushes into it, the game adds the barrier's glow
(`ef_wal00`) every frame, so about ten copies are on screen at once, right in front of
the camera. At 8x internal resolution with 2x anti-aliasing the GPU draws the picture
at 7680 x 4352, so ten full-screen glows are over 300 million blended pixels a frame.
That is too much for many graphics cards.

With this option, a run of such see-through effects is drawn into a smaller picture and
then laid over the game's picture in one step. The effects still hide behind OKEs and
the ground, and they add up and blend in the same order as before, so the picture looks
the same. The only differences:

- With **Internal resolution** (the default), the effects are drawn at the internal
  resolution you picked, just without the anti-aliasing's extra size. Their edges are
  not anti-aliased, which at 8x is 1/8 of a PSP pixel. Without anti-aliasing this
  setting changes nothing.
- With **Half** or **Quarter**, the effects are drawn at half or a quarter of the
  internal resolution: softer where an effect meets an OKE's edge, faster on a weak card.

It only applies to see-through 3D effects (glows, smoke, blasts, shots) that cover the
same part of the screen at least twice over. A single small spark, the menus and the
HUD are drawn as before.

The GPU renderer also no longer lets the game run more than two frames ahead of the
graphics card (this part is always on). Before, a frame the card couldn't finish in
time made the game queue more and more frames until Windows said the window was "Not
Responding". Now a slow card just lowers the frame rate.

## How to use it

1. Open the settings menu: **F1**, or **START + SELECT** together on the gamepad.
2. Go to **Settings > Graphics**, the **Resolution** section on the right.
3. **Big see-through effects** (under Anti-aliasing; only with the GPU renderer):
   - **Full size (as the rest)**: the old way, drawn at the full drawing size.
   - **Internal resolution (default)**: drawn without the anti-aliasing's extra size.
   - **Half**: half the internal resolution.
   - **Quarter**: a quarter of the internal resolution.
4. It works from the next frame and is saved in `settings.ini` when the menu closes:

```ini
[graphics]
effects_resolution = auto # big see-through effects: full, auto (internal resolution), half or quarter
```

Tips:

- To see what the graphics card is doing, start the game with `--perf`: every 2
  seconds the log's `[perf] game:` line shows **GPU wait**, the milliseconds a frame
  the game waited for the graphics card. Near 0 means the card keeps up; a big number
  means it is the card that is slow, so lower the internal resolution, the
  anti-aliasing, or try **Half** here.

## Limits

- The effects drawn this way don't write the picture's alpha channel (the PSP's stencil
  bits). Nothing in a battle reads it after them, as far as checked; **not verified on
  every screen**.
- If the graphics card can't read its depth buffer in a shader, the option does nothing
  (the log says "the smaller effects picture is off").
- Tested on the owner's Windows PC (2026-12-12): 8x + 2x anti-aliasing with three
  OKEs bumping the barrier, no slowdown. In the cloud (Mesa's lavapipe) the test
  pictures came out identical both ways (`gpu_ge_fx` tests). Half and Quarter were not
  tried on a real GPU.
