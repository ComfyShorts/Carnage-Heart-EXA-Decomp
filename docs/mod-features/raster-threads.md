# Drawing on several CPU threads (`--raster-threads`)

**Not in the original game.** The PSP draws with its own graphics chip. The PC port
copies that chip in software (`src/platform/ge.c`), and since 2026-12-05 it splits that
drawing over several CPU threads. Nothing about the game changes: the picture is the
same pixel for pixel, only faster. It was added because battles with more than one OKE
a side dropped well below 60 frames a second.

## How to use it

Nothing to press: it is **on by default**, using as many threads as the CPU has, at
most 8. The log's first lines say how many it chose:

```
[ge] rasterizing on 8 threads
```

To pick the number yourself, add `--raster-threads N` to the end of the
`CarnageHeartEXA-PC.exe` line in `run.bat`, or run from the game folder:

```
run.bat --raster-threads 4
```

| Value | What happens |
|---|---|
| (left out) or `0` | One thread per CPU thread, at most 8 |
| `1` | The old way: everything drawn on the game's own thread, as soon as it comes |
| `2` to `8` | That many threads (more than 8 is taken as 8) |

`--raster-threads 1` is there to compare against, or in case the threaded drawing ever
shows a fault: if a screen looks wrong with the default and right with `1`, that is a
bug in this feature; please report the screen.

## How it works, in short

The game builds a list of drawing commands each frame. Instead of drawing each shape
as it comes, the port collects the frame's shapes, then splits the screen into bands
of 8 rows; each thread takes a band and draws every shape's part inside it, in the
game's order. A pixel is only ever drawn by one band, in the same order and with the
same arithmetic, so the result can't differ from one thread. Before anything that
could see half-drawn pixels (a copy of the screen, a shape that uses an earlier
drawing as its texture, the game's draw callbacks) the collected shapes are drawn
first. See `docs/graphics.md`, "Performance".

## Limits

- Measured in the cloud (4 threads): a 3-on-3 desert battle went from about 19 to 60
  frames a second. On Windows: not tested yet.
- The game logic, the chip programs and the window are unchanged and still run on
  their own threads, as before.
