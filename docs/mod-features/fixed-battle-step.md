# Fixed battle step (`--fixed-step`)

**Not in the original game.** Added 2026-12-12 as step 2 of the Network Play plan
([../network-play.md](../network-play.md)).

## What it does

Normally a battle at Normal speed takes one step per drawn frame, using that frame's
length. That's what the PSP does too, but the PSP almost always runs at 30 fps, so
each step is 1/30 s there. On a PC the frame length depends on the screen and the
machine (1/60 s, 1/144 s, a hitch...), so two PCs would step the same battle
differently.

With `--fixed-step`, Normal speed instead runs battle steps of exactly 1/30 s, as
many as the time that passed needs. That's at most 4 per drawn frame; after a longer
stall the battle slows down rather than jumping ahead. Network battles will use this
step on every PC so their battles stay identical. Slow, Frame and Fast speeds are
unchanged.

What you see: OKEs move in 30 steps a second, as on the PSP, even when the screen
draws at 60 fps or more. Replays recorded this way play back the same.

## How to use it

Add `--fixed-step` to the command line, for example in `run.bat`:

```
CarnageHeartEXA-PC.exe --fixed-step
```

There is no menu option and no settings.ini key yet: it is meant for testing until
Network Play needs it.

## How it's checked

- `chexa-battle-speed-test` (ctest `battle_speed`): 300 steps in 10 s at 30, 60 and
  144 fps, and at most 4 steps after a 0.5 s stall.
- `chexa-battle-lockstep-test` (ctest `battle_lockstep`): a 3-on-3 battle with a
  scripted manual OKE runs at the fixed step three times (twice in one process, once
  in another process). The battle's state fingerprint (`battle_state_hash`) must match
  after every one of its 3600 steps.
- `chexa-dmath-test` (ctest `dmath_accuracy`): the port's own maths functions
  (`src/game/dmath.c`: sine, cosine, tangent, the arc functions, exp, log, pow, hypot
  and the number reader for the game's text files). Every C file of the game and the
  PSP layer calls these instead of the C library's, so a Windows build and a Linux
  build of the same commit compute the same battle. The test compares them with the C
  library (never more than one float step apart) and prints a `fingerprint` of all
  results, which must be the same on every PC. In the cloud it is the same built 32-bit
  and 64-bit, at -O0, -O2 and -O3.
