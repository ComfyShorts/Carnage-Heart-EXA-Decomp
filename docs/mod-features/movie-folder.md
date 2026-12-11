# Where replay movies are saved

**Not native:** on the PSP, System Menu > Replay > Convert to Low / S. / H. Res.
writes the movie to the memory stick's `VIDEO` folder, and with no memory stick it
stops with "No recording media found". The port has no memory stick unless you give it
one, so it saves the movies in a folder of its own instead.

## What it does

- With `--ms DIR` (a folder that plays the memory stick), movies go to `DIR/VIDEO`,
  as on the PSP.
- Without it, movies go to the `VIDEO` folder inside the port's data folder (the
  `data\VIDEO` folder next to `CarnageHeartEXA-PC.exe` in a portable install, see
  [portable-install.md](portable-install.md)). The folder is made the first time.
- Files are named `CHEXA001.avi`, `CHEXA002.avi`, ... (the first free number, up to
  999). Any video player that plays Motion JPEG AVI files opens them (VLC, Windows'
  Media Player, ffmpeg).

## How to use it

1. Win a battle, press **triangle** on the result screen, choose **Save Replay Data**.
2. In the Battle Mode menu, open **System**, then **Replay**, then one of
   **Convert to Low Res.**, **Convert to S. Res.** or **Convert to H. Res.**
3. Pick the replay, answer the Display Mode question (Yes hides the HUD), press
   **circle** on the notice. The replay plays while it is recorded.
4. **SELECT** stops early; the movie up to that point is kept.

Nothing else to press or set. The file sizes per resolution are a guess near the
game's help text (about 45 / 94 / 228 MB a minute).
