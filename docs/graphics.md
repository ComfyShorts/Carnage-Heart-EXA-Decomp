# Graphics: libgu, the GE and the display

How the port draws. The game links Sony's libgu statically and talks to the hardware
through the `sceGe_user` and `sceDisplay` imports. The port replaces all three layers
with hand-written C:

| Layer | Game | Port |
|---|---|---|
| CRender / CGraphics | `FUN_08b205c0` (GetInstance), `FUN_08b209dc` (ctor), `FUN_08b1fe70` (display set-up), `FUN_08b20678` (packet), `FUN_08b20770` (render state), `FUN_08b20624` (kick), `FUN_08b200ec` (frame end) | `src/game/render.c` |
| libgu / libgum | statically linked, `0x08b75608` (`sceGuInit`) .. `0x08b7a5f0` | `src/platform/gu.c`, same calls and argument order |
| GE (display lists, rasterizer) | hardware | `src/platform/ge.c`: interpreter and software renderer |
| display | `sceDisplay*` | `src/platform/display.c`, shown by `sdl_platform.c` |

The game's own libgu can't be reused even as a model for address handling: it masks
every pointer to a 28-bit PSP address. The port's lists carry host pointers instead:
an address command's 24 bits hold the low bits and the preceding `BASE` command holds
the high byte (8 bits instead of the PSP's 4). Values below 2 MiB, or in
0x04000000-0x041FFFFF, mean video memory. This only works in the 32-bit build.

## Frames

Per main-loop iteration (`FUN_088064b0` → `FUN_08b200ec`):

1. `sceGuStart(3, packet[frame])`, the reset of the render state, the clear
   (`CClear` at +0x4F8), every object on the render list, `sceGuFinish`.
2. `sceGuSync(0, 0)`.
3. Wait for vertical blanks until `interval` (1) have passed since the last frame.
4. `sceGuSwapBuffers`: the frame drawn last time is shown.
5. A 64-byte direct list sets the draw buffer and calls this frame's packet.

Frame buffers: two 512-wide 5551 buffers at VRAM offsets 0 and 0x44000, depth at
0x88000, and the game's "fast heap" above 0xCC000. A drawn frame appears one swap
after it is built, so the first frame with drawing in it is the third
`sceDisplaySetFrameBuf` call (the first is `sceGuDisplay(1)`).

## sceGu calls in the first frames

`chexa-pc --disc DIR --startup --gu-trace 3` logs them. Start-up, once:

```
sceGuInit()
sceGuStart(0, packet0, 0x80000)
sceGuDrawBuffer(1, 0x0, 512)                 5551
sceGuDispBuffer(480, 272, 0x44000, 512)
sceGuDepthBuffer(0x88000, 512)
sceGuOffset(1808, 1912)                      2048 - 240, 2048 - 136
sceGuFinish(); sceGuSync(0, 0)
sceGuStart(1, packet0/1, 0x80000); sceGuFinish()   x2, empty call lists
sceGumSetMatrixStack(m, 4, 4, 8, 0)
sceGumMatrixMode(2/1/0); sceGumLoadIdentity()
sceGuDisplay(1)
```

Each frame:

```
sceGuStart(3, packet[frame], 0x80000)
sceGuDisable: FACE_NORMAL_REVERSE, FRAGMENT_2X, COLOR_TEST, LINE_SMOOTH, COLOR_LOGIC_OP, STENCIL_TEST
sceGuEnable:  PATCH_FACE, DEPTH_TEST, ALPHA_TEST, BLEND, DITHER, CLIP_PLANES, CULL_FACE, PATCH_CULL_FACE
sceGuShadeModel(1); sceGuFrontFace(1); sceGuSetDither(standard 4x4)
sceGuDepthOffset(0); sceGuDepthRange(0xFFFF, 0); sceGuColorMaterial(3)
sceGuAlphaFunc(6, 0, 0xFF); sceGuDepthFunc(7); sceGuStencilFunc(7, 0, 0xFF)
sceGuColorFunc(2, 0xFFFFFF, 0xFFFFFF); sceGuBlendFunc(0, 2, 3, 0, 0)
sceGuStencilOp(0, 0, 0); sceGuLogicalOp(15)
sceGuDisable: SCISSOR_TEST, FOG, LIGHTING, LIGHT0-3, TEXTURE_2D
sceGuTexMode(1, 0, 0, 0); sceGuTexFilter(7, 1); sceGuTexFunc(0, 1); sceGuTexWrap(0, 0)
sceGuFog(FLT_MIN, FLT_MAX, 0xFFFFFFFF); sceGuLightMode(0)
sceGuAmbient(-1); sceGuAmbientColor(-1); sceGuMaterial(1/2/4, -1); sceGuSpecular(1)
sceGuSpriteSize(16, 16, 32, 32)              0x08b767ec: stored sprite size, emits nothing
sceGuColor(-1); sceGuPatchDivision(1, 1)
sceGumMatrixMode(2/1/0); sceGumLoadIdentity(); sceGumUpdateMatrix()
sceGuClearColor(0); sceGuClearDepth(0); sceGuClearStencil(0); sceGuClear(0x16)
  ... the render list's objects draw here (none yet in the port) ...
sceGuFinish(); sceGuSync(0, 0)
sceGuSwapBuffers()
sceGuStart(0, kick, 0x40); sceGuCallList(packet[frame]); sceGuFinish()
```

The first screen sets a black clear colour, and `CRender` drops the colour bit from
the clear when the colour is 0. `sceGuClear(0x16)` therefore clears only depth and
stencil (GE `CMODE 0x601`, one 16-vertex fast-clear sprite list). The screen stays
black because video memory starts zeroed.

`--ge-trace` logs every GE command executed, and `--screenshot [FILE]` saves the
first displayed frame the GE drew into (default `orig/first_frame.png`).

## Renderer coverage

Done: through-mode and transformed vertices (world/view/projection, viewport,
near-plane clipping), points, lines, triangles, strips, fans, sprites, flat and
Gouraud shading, perspective-correct texturing, 565/5551/4444/8888 and CLUT4/8/16/32
textures, swizzling, nearest/bilinear filtering, repeat/clamp, texture functions,
alpha/stencil/depth tests, stencil ops, blending, pixel masks, clear mode, block
transfers, signal/finish callbacks, and fog: per transformed vertex,
(view z + FOG1) x FOG2 clamped to 0..1 (1 is clear, as `sceGuFog` writes FOG1 = far
and FOG2 = 1 / (far - near)), interpolated across the primitive and mixed with the fog
colour after texturing (the battle's stage fog uses it).

Mipmaps: TMODE's level count and each level's TBP / TBW / TSIZE are read; the
minifying filter's mipmap modes (4-7: nearest or linear within a level, nearest level
or linear between two) and TLEVEL's mode and bias are applied. The level of detail is
log2 of the largest texel step per pixel plus the bias, worked out per pixel of a
triangle (the quotient rule on the perspective-correct u and v) and per sprite. The
hardware's exact rounding isn't known. `picture_bind` binds every level a GIM file has,
as the game's texture set-up does (`FUN_08b581c4`). Before 2026-12-05 only level 0 was
used, which made shrunken textures (Mass Driver's walls and floor) speckled. A picture
made from pixels at run time (`picture_from_pixels`: the OKE card pictures and emblems)
has one level, its own data; until the fix below it had no level list, so the bind gave
the GE no level 0 and the cards showed noise (test in `chexa-gu-test`).

Lighting (2026-12-05, for the OKE viewer's polish): per vertex, as the PSP does it. The
colour is the emissive (0x54) plus the global ambient (0x5C/0x5D) times the material
ambient, plus for each enabled light (0x18-0x1B; type and kind 0x5F + n, position
0x63 + 3n, colours 0x8F + 3n, attenuation 0x7B + 3n, spot 0x87 / 0x8B + n) its
ambient, its diffuse (N.L, or (N.L)^power for the powered kind) and, for the
diffuse-and-specular kind, its specular ((N.H)^power, H = L + (0, 0, 1), only where
N.L >= 0). It works in world space with the world-transformed normal, as PPSSPP does.
The colour material bits (0x53) take the vertex colour (or the material ambient when
the vertex has none). With LMODE 1 the specular is a second colour, interpolated and
added after texturing, before fog; with 0 it joins the primary colour. The design
viewer turns lighting on (`oke_view.c`) with the game's white ambient and one light
from the camera. Battle turns it on for the OKEs (`battle.c`, `oke_lights_on`) with the
stage's own ambient and lights from the map's parameter file (see `docs/battle.md`,
"Lights"). The rest (sky, distant models, scenery, shots, effects) is still drawn
unlit: not traced whether the game lights them. Check: `chexa-gu-test` (lit squares
facing and facing away from a light).

Bezier patches (`BEZIER`, `do_bezier` in `ge.c`; the debug menu's PRIM sphere, a GMO
`0x806A` draw) are cut into triangles: each 4 x 4 block of control points is one cubic
patch, cut into the `PSUB` steps along u and v, drawn as triangles, lines or points as
`PPRIM` says. The control points are transformed first and then blended (the same
positions, since the transform is linear), so a lit patch is shaded from its control
points' normals: a simplification, not compared with a PSP. Check: `chexa-gu-test`
(a patch's curved edge lies inside its control polygon).

Not yet (each logs once when met): skinning and morphing, spline patches, DXT textures, a CLUT per mipmap level, color test, logic ops,
dithering, texture projection and environment mapping.

`chexa-gu-test` draws through the port's libgu and checks pixels.

### libgum's matrix stack and OKE models

`CRender` gives libgum 4 projection, 4 view and 8 model matrices (`render.c`, as the
game's object holds them). libgum does nothing when a push finds its stack full, and the
pop after it then drops a matrix that was still needed. The game draws OKE models with
its own node tree, but the port's `okemodel.c` draws them with libgum, and it used to
push once per bone level: a deep chain (Moonlight: body > turret > arm > forearm > hand
> gun) ran past the 8 matrices, so every bone drawn after it lost its parent's place.
Moonlight's right arm, its Weapon 1 gun and its Weapon 3 launcher sat 0.64 too low
(the launcher inside the dome); Norlander, Blockhead and Nidhogg's tail were broken the
same way. Since 2026-12-05 each part is drawn under one push that walks its whole chain
from the root (`draw_bone`), so a model never needs more than two model matrices of its
own. `gum_push_misses()` (port-only) counts pushes that found the stack full;
`chexa-oke-view-test` draws every body with two outer pushes and expects none.
`gmo.c`'s own bone drawing (GMO files with bones) still pushes per level (not checked
for depth).

### OKE bodies: back faces culled (2026-12-19)

The game draws every model with the frame's reset state still in force: back-face
culling on, counter-clockwise front faces (`FUN_08b20770` above). The GMO runtime
(`FUN_08b64170`) changes a state only for a material that sets it itself (render state
3 is culling, 5 the depth write, 8 the front face; it sends them as GE commands 0x1D,
0xE7 and 0x9B). The port's screens turned culling off for all their 3D, so one-sided
pieces of an OKE showed from behind too. On the Agrios (body 31) that drew two yellow
plates behind the head (the `part-dh` meshes with paint texture `dh06`) and small
clear pieces at the ends of the shoulder wings, which PPSSPP never shows.
`okemodel.c` `draw_bones()` now turns culling on around the body and puts the old
state back. **Real** (the reset state and the GMO runtime's state bits were read; a
cloud battle shot from behind now shows only the plates' thin top edge, like the
PPSSPP shot). Test: `oke_view` ("Agrios dh06 plates": 330 pixels from the front, 28
from behind; 369 from behind without culling). Of 14 bodies drawn front-on in OKE
Configuration, 11 look the same either way; bodies 23, 25 and 36 lose a few pixels of
inner faces. **Not ported:** a material's own render state 3 (none seen on the bodies
checked); flying broken pieces (`okemodel_draw_bone_part`) are still drawn with
culling off (the game's state for them wasn't read).

### GMO motion: the battle effects (2026-12-06)

The effect models (`effect/ef_*.gmo`) animate with the GMO's own motion. `gmo.c` reads
the first motion block (0x0B): 0x80B1 the start and end frames, 0x80B2 the frame
rate (30), 0x80B4 the repeat mode (0 = play once; with none it repeats, as the
thrusters do), and one 0x80B3 per animated value: the target (0x41000 + bone or
0x81000 + material), the channel (0x48 translate, 0x49 rotate as x y z angles, 0x4B
rotate as a quaternion, 0x4C scale, 0x82 diffuse, 0x85 ambient) and its curve. A curve
block (0x0C) holds, after its header, the format (1 = linear, the only one the effects
use), the values per key, the key count, a 0, then each key's frame and values. A
bone of these files has no 0x8047 matrix but its own translate/rotate/scale (0x8048,
0x8049 or 0x804B, 0x804C), which the motion overwrites. `gmo_set_motion_time` sets a
time; `gmo_bone_trs` reads a bone back (`chexa-battle-test --effects`). Not read: the
texture channel 0x98 (thrusters), later motions in a file, other curve formats.

### GMO textures that aren't a power of two (2026-12-06)

The GE only takes power-of-two texture sizes, so `picture_bind` binds a 144 x 48
picture as 256 x 64. GMO models give their UVs as 0 to 1 across the picture itself,
and the GMO runtime's texture set-up (`FUN_08b58d64`) sets the texture scale to
width / power of two and height / power of two (and flag 0x60) for such pictures, so
the UVs stay on the picture. The port drew every GMO with scale 1, so those faces
sampled past the picture's right and bottom edges, into the next rows and other
memory: scrambled black/colour blocks on Hades (body 14: 21 of its 54 textures,
such as `bo_00` 192 x 80 and `bo_01` 144 x 48), and less visibly on bodies 0, 7, 9,
23, some weapon part models and the OKE load model. `gmo.c` now sets the scale
(`gmo_texture_scale`). Test: `chexa-part-view-test` checks Hades' pictures.

## Pictures (`picture.c`)

`picture_load` keeps every picture for the rest of the session: the screens keep their
own pointers (static caches), so nothing is evicted. The cache has 2304 slots (the disc
has 2177 `.gim` files). It used to have 256, and a long session (menus, then a battle)
filled them: the battle clock's digits, the radar numbers and the battle menu's bars
then failed to load every frame (`[picture] can't load ... (cache full)`). A failure
is now logged once per name. Every picture held costs heap; the game itself frees a
screen's pictures when it leaves (not ported), so a very long session could still run
the 18 MiB default heap low (**not seen yet**). Test: `scene_files` loads all 275
ground tiles at once.

## Internal resolution (port option, off by default)

With the settings menu's internal resolution above 1x, `ge.c` draws every primitive
aimed at a displayed buffer twice: into VRAM exactly as the PSP would, and into a
"shadow" N times larger with its own depth buffer. The window shows the shadow
(`psp_display_snapshot_hi`, averaged down for supersampling). VRAM, and so everything
the game reads back, is byte-identical to 1x (test `gu_render_scaled`). Rows the game
writes itself (movies) show VRAM's pixels. Render-to-texture buffers stay 1x. See
`docs/mod-features/internal-resolution.md` and DESIGN.md.

## Performance

The port runs at the PSP's 60 Hz: the game thread builds a frame, waits for the
vertical blank (`interval` 1, emulated by `sceDisplayWaitVblankStart`), then the GE
draws the list into VRAM, and the main thread shows the displayed buffer with vsync.
The game's time step is fixed per frame, so a slow frame runs late rather than skipping
ahead, and screenshots at a given frame are the same in any build.

`--perf` logs, every 120 frames, the game thread's frame rate, average and slowest
frame and the frames that missed their vblank (`late`), the work in a frame (`busy`,
with the slowest) split into the screens' update (`logic`, with the chip interpreter
inside it as `chips`), building the GU list (`build`) and the GE (`commands`: list
parsing and vertex transform; `raster`: drawing pixels), then the vblank wait,
primitives and pixels per frame. When a window holds a frame over 14 ms it also logs
that frame. The main thread logs presents per second and the time to convert and
upload the picture (`present`) apart from waiting for the swap. Starting a battle logs
its load time (`[perf] battle loaded in ...`).

Measured on a Ryzen 7 7800X3D under WSL2 (WSLg window, SDL's software renderer), the
title screen and a 3-on-3 battle (the test save's Team 01 against Olshguy):

| | Debug build (before) | RelWithDebInfo + SSE2 | + faster rasterizer |
|---|---|---|---|
| Title: frame rate | 7.5 fps | 20.0 fps | 60 fps |
| Title: raster per frame | 127 ms | 41 ms | 6.5 ms |
| Battle: frame rate | 8.5 fps | | 60 fps, no late frames |
| Battle: raster per frame | 107-112 ms | | 9.7 ms (busy 10.5 ms) |
| Battle: logic + chips | 0.03-0.10 ms | | 0.02 ms |
| Battle: GE commands | 1.5 ms | | 0.65 ms |
| Present (main thread) | 0.65 ms | | 0.23 ms |
| Battle load | 200 ms | | 190-200 ms (field and models 130 ms) |

Almost all the time was the rasterizer. What changed:

- **Build flags.** The presets now build `RelWithDebInfo` (`-O2 -g`) instead of an
  unoptimized Debug build (`m32-debug` keeps one), and the 32-bit targets use
  `-msse2 -mfpmath=sse`: i386 defaults to x87 floating point, slower, and its excess
  precision makes results depend on register allocation (9 pixels of one battle frame
  differ between the two by at most 9 in a channel).
- **Per-primitive state.** `target()` decodes the registers once per primitive into a
  `Target` (scissor within the buffer, tests, blend mode, texture layout and CLUT), so
  `plot()` no longer reads and decodes ~15 registers per pixel. The CLUT is converted to
  RGBA once per load and format, not per texel.
- **SIMD.** Bilinear filtering weights the four texels in SSE float lanes; the usual
  blend (source alpha, one minus source alpha) and the modulate texture function divide
  by 255 in 16-bit lanes with `(x + 1 + (x >> 8)) >> 8`, exact for the sums they make
  (at most 65025).
- **Less visiting.** Triangles estimate each row's span from the edge equations and
  test only around it (growing it while pixels are covered) instead of the whole
  bounding box; z, texture coordinates and colour are interpolated only when used.
  Sprites stop at the scissor; clear-mode sprites fill rows directly. Lines step only
  where they are on screen (found by binary search on the same expression), which
  removed 30-70 ms frames in battles where a line ended far off screen.
- **Turned sprites.** A sprite whose two corners are swapped on exactly one axis
  (x1 < x2 with y1 > y2, or the other way) draws its texture turned a quarter, not
  mirrored, as the PSP's GE does (PPSSPP's RotateUV): read from the first vertex, v
  runs along x and u along y. The game's chip faces use it for Move's left and right
  arrows (corner byte of the face word). Both the software rasterizer
  (`draw_sprite_turned` in `src/platform/ge.c`) and the GPU path's sprite quad do it;
  the GPU path is not tested.
- **Presenting.** The screen texture is copied without blending (the PSP's display
  ignores the frame buffer's alpha, which holds the stencil).

Every change keeps the same float operations in the same order, so the pictures are
identical: screenshots of ten scenes (title, Battle Mode menu, team screen, four battle
frames, OKE Configuration, map, sky) match the unchanged rasterizer's pixel for pixel
(`tools/png_diff.py A.png B.png`). The software renderer now has about 6 ms of headroom
in a battle, so the GPU path through SDL3 wasn't needed.

### Multi-OKE battles and the raster threads (2026-12-05)

The headroom above didn't last: the owner saw heavy slowdown in battles with more than
one OKE a side. Measured in the cloud (4-thread container, slower than the owner's PC;
`--perf`, a 3-on-3 Test Program battle on the Desert, the test save's Simulation 1, 2
and Drone against Blockhead, Simulation 1 and 2), the GE's rasterizer took nearly all
of each frame, and it had grown with later features:

| Build (cloud, same 3-OKE battle, mission 41) | Raster per frame |
|---|---|
| Before the fog and rocks (PR 25) | 23-25 ms |
| After fog and rocks | 40-41 ms (more pixels: rocks) |
| After mipmaps and the built-map floor (PR 27) | 51-58 ms (per-pixel mipmap level) |

Logic, chips and building the list stayed under 1 ms. What changed (`src/platform/ge.c`):

- **Hidden pixels skip the texture.** Without stencil operations, a pixel that fails
  the depth test changes nothing whichever test drops it first, so triangles now test
  depth before working out texture coordinates, the mipmap level and the texel.
- **No `log2f` when magnifying.** Under one texel per pixel with no positive bias the
  level is negative, and `sample()` only asks whether it is <= 0.
- **Per-pixel helpers forced inline** (texel fetch, bilinear sample, 16-bit colour
  codecs, the compare and blend factors), which GCC had kept as calls.
- **Raster threads** (`--raster-threads N`, default the CPU's threads, at most 8;
  `docs/mod-features/raster-threads.md`). `do_prim` no longer draws: it queues each
  primitive (its decoded `Target`, once per PRIM command, and its screen-space
  vertices). When the list stops (`run_list` returns), the queue is drawn in bands of
  8 rows that the threads take in turn; each band draws every queued primitive in order
  with its `Target`'s rows clipped to the band. Every pixel is drawn by one band, in
  list order, with the same code, so the picture is identical to one thread. The queue
  is drawn first before a block transfer, a SIGNAL or FINISH callback, a primitive whose
  texture lies in VRAM a queued primitive draws into, or one that draws into VRAM a
  queued one reads. A primitive that reads the buffer it draws into is drawn at once on
  the game thread. Decoded CLUTs go into a pool so each queued primitive keeps its own.
  The pixel count for `--perf` is summed per thread.

| 3-on-3 Desert battle, cloud | Busy per frame | Frame rate |
|---|---|---|
| Before | 41-45 ms | 18-19 fps |
| One thread, the first three changes | 33-41 ms | |
| 2 threads | 19-26 ms | |
| 4 threads | 11-15 ms | 59-60 fps |

Checked: screenshots of the 3-on-3 battle (5 frames), missions 21 and 41 (6 frames
each), the Battle Mode menus, team and map screens (16 frames) and a Story Mode battle
(7 frames) are byte-identical to the unchanged renderer with 1, 2 and 4 threads (some
menu frames differ between two runs of the *same* build because of their animation
timing; those were left out). `chexa-gu-test --threads 4` (CTest `gu_render_threads`)
runs the renderer checks on the queued path, including a buffer drawn into, read as a
texture and drawn over in one list, which fails if the hazard check is removed.
On Windows: compiles with MinGW, not run.

### The GPU renderer: frame pacing and big see-through effects (2026-12-12)

**Frame pacing.** The game thread paces itself on the clock and never waited for the
graphics card. With the GPU renderer at 8x + 2x anti-aliasing (7680 x 4352), an OKE
pushing into the map's barrier makes the game draw about ten full-screen copies of the
barrier's glow (`ef_wal00`, added every frame while it pushes, each 0.333 s: the game's
own behaviour). The card fell behind, the game kept queueing frames, and the window's
present waited behind the whole queue until Windows called it "Not Responding". Now
`psp_gpu_ge_frame_end` puts a fence in the queue at each frame shown and waits for the
one from two frames before (`GPU_FRAMES_AHEAD`, `pace_frame` in `gpu.c`): a slow card
lowers the frame rate instead. `--perf` shows that wait as **GPU wait** on the
`[perf] game:` line (0 when the card keeps up).

**See-through effects drawn smaller** (`fx_run` in `gpu.c`; setting
`effects_resolution`, `docs/mod-features/effects-resolution.md`). `psp_gpu_ge_draw` marks
primitives that blend by adding (source alpha or 1 times source, plus destination) or
by the usual alpha blend, with the depth test on, depth writes off and no stencil test,
and notes their area and box on screen. At flush, a run of such batches whose area is
at least twice its box goes another way: the target's depth is shrunk into a smaller
depth buffer (`fx_depth.frag`, the middle sample of each block), the run is drawn into
a smaller colour picture that starts black with alpha 1 (their pipelines keep the
colour blend, and blend alpha as transmittance: kept by an additive primitive, times
1 - source alpha by an alpha-blended one), and that picture is laid over the target in
the run's box (`fx_over.frag`: colour + target x alpha). The default divides by the
anti-aliasing's factor, so the effects come out at the internal resolution. The target's
alpha (stencil) isn't written by them. `chexa-gpu-ge-test --fx` (CTests `gpu_ge_fx`,
`gpu_ge_fx_16x`, `gpu_ge_fx_noaa`) draws ten overlapping additive squares and three
alpha-blended ones against an opaque square in front and one behind, in every mode,
and finds the picture identical to full size (lavapipe). On the owner's Windows PC
(2026-12-12) 8x + 2x AA with three OKEs at the barrier has no slowdown any more.
