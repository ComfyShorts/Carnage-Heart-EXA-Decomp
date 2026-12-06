# Colour adjustments (brightness, contrast, gamma, saturation)

**Not in the original game.** Four sliders that change the colours of the finished
picture, for screens or eyes where the game looks too dark, too flat or too strong.

All four are **off by default** (0, 100 %, 100 %, 100 %): the picture is then exactly
as the game draws it. They need the **GPU renderer** (the default drawing); with
Software they are greyed out.

## How to use them

1. Open the settings menu: **F1**, or **START + SELECT** together on the gamepad.
2. Go to **Settings > Picture effects**, the **Colour** section on the left.
3. Drag a slider with the mouse, or click **-** / **+** to step it by one. With a
   gamepad or the keyboard, move to its **-** or **+** with the d-pad / arrow keys and
   press it (gamepad south button, or Enter). The change shows at once (close the menu
   to see the whole picture).
4. **Reset the picture effects** (same page) puts all of them back to the defaults.
   They are saved in `settings.ini` when the menu closes.

| Setting | What it does | Range | Default |
|---|---|---|---|
| Brightness | Adds to (or takes from) every colour | -50 to 50 | 0 |
| Contrast | Spreads colours away from mid grey (above 100 %) or towards it | 50 to 150 % | 100 % |
| Gamma | Brightens (above 100 %) or darkens the mid tones; black and white stay. The one to try first when dark maps look too dark | 50 to 200 % | 100 % |
| Colour saturation | How strong the colours are: 0 % is black and white, 200 % twice as vivid | 0 to 200 % | 100 % |

```ini
[graphics]
brightness = 0 # -50 to 50
contrast = 100 # percent, 50 to 150
gamma = 100 # percent, 50 to 200
saturation = 100 # percent, 0 (grey) to 200
```

## Limits

- GPU renderer only (Settings > Graphics > Drawing: GPU, the default).
- They change only what you see in the window: `--shot` screenshots, the game's own
  pictures (OKE card snapshots, replays) and the 480 x 272 picture the game keeps are
  as the game drew them.
- Order: brightness and contrast first, then saturation, then gamma.

## Where it lives

- `src/platform/shaders/post.frag` (the shader), `src/platform/gpu.c` (`psp_gpu_set_post`,
  `post_pass`), the menu page in `src/overlay/overlay.cpp` (`page_effects`).
- Test: `ctest --test-dir build/pc-m32 -R gpu_present` checks each slider against its
  formula (cloud, lavapipe; not tested on a real GPU yet).
