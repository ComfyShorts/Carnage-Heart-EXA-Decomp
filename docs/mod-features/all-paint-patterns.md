# Every OKE can wear every OKE's unique paint pattern (option, off by default)

**Not in the original game.** In the game each OKE body has four Paint Patterns, and
pattern 4 is a design of its own (stripes, camo, lightning and so on). With this option
on, any body can also wear **another body's pattern 4**. They are listed as patterns
5, 6, 7 and on, four to a page, in the Paint Pattern box. **It is off by default:** off,
the box shows the game's patterns 1-4 only, exactly as before.

## How to turn it on

- Settings menu (**F1**, or **START + SELECT** on the gamepad) > **Port features** >
  tick **All OKEs can use every unique paint pattern**. It takes effect at once.
- Or in `settings.ini`, section `[port]`: `all_paint_patterns = yes`.
- Or start the game with `--all-paint-patterns` (for that run only).

## How to use it

OKE Configuration > **OKE Customization** > **Design** opens the Paint Pattern box.

| What | Keyboard | Gamepad | Mouse |
|---|---|---|---|
| Next / previous pattern (past 4 goes on to 5 on the next page) | **Right / Left arrow** | D-pad right / left (or the left stick) | Point at a number |
| Next / previous page (4 patterns) | **W** (R) / **Q** (L) | Right / left shoulder | Click the **►** / **◄** arrow |
| Keep the pattern | **Z** or **Enter** (Circle) | Circle (Xbox **B**) | Click the number |
| Put back the pattern you had | **X** or **Backspace** (Cross) | Cross (Xbox **A**) | Right click |

These are the default keys. If you changed them in `controls.ini`, use yours. Holding
left or right stops at the first or last pattern; a fresh press there wraps round, as
the game's own box does.

- Patterns 1-4 are the body's own, as in the game.
- Patterns 5 and up are the other bodies' pattern 4, in the order of the game's Body
  list (the body itself is left out). The help line at the bottom says whose pattern it
  is, for example "Pattern 4 of Moonlight (copied by the port)". The body's name comes
  from your game files.
- The box shows the arrows only when there is a page that way.
- The window on the right says "Paint Pattern 7" and so on.
- Main Color, Accent Color and Polish work on a borrowed pattern as usual.

The pattern shows wherever the OKE is drawn: the OKE in OKE Configuration, the card
pictures (Snapshot), the Hardware screen's body view and battles.

## How it works, and how it looks

Each body's paint is drawn for that body's own shape, so another body's paint can't
just be put on. The port **copies the pattern over by shape** instead. It squeezes both
bodies into the same box, and every painted spot on your OKE takes the colour of the
nearest painted spot on the other body. Unpainted parts (metal, eyes, lights, emblems)
stay as they are. This is the port's own work, not art from the game, so:

- stripes on a body of a similar shape come out well;
- camo comes out as camo, a bit blotchier;
- a design in one place (like a big lightning bolt on wings) is mostly lost on a body
  of a very different shape.

The first time an OKE wears a pattern, the port works it out in the background, about
half a second in the cloud tests. Until then the OKE shows its own pattern. After that,
the pattern shows at once for the rest of the session. A battle waits for it while it
loads.

## The save, and turning it off

- The game's own pattern field (1-4) is never set to 5 or more, so the save stays
  valid for the PSP game. A borrowed pattern is kept in spare bits of the card's
  emblem places field, which the game never reads.
- **Turning the option off** shows every OKE in its own pattern 1-4 again: the one it
  had before you picked the borrowed one. Turn the option on again and the borrowed one
  is back.
- Picking one of patterns 1-4 forgets the borrowed one. Picking a pattern with the
  option off only sets 1-4, as the game does.
- On a PSP or in PPSSPP the OKE shows its own pattern 1-4.

## Limits

- Not tested on Windows yet.
- Bodies of very different shapes (a tank wearing a crab's pattern) can look blotchy.
- The results are kept only while the game runs. Each new session works each pattern
  out again the first time it is shown.
