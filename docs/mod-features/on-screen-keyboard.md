# The text keyboard (names, comments, save names)

**A stand-in, not the game's.** On a PSP, typing a name opens the PSP's own system
keyboard. That keyboard is part of the PSP's system software, not part of the game, so
the port can't use it. The port draws its own simple keyboard instead. The game decides
*when* a keyboard opens, its title, the starting text and the length limit; only the
keyboard itself is the port's.

## Where it appears

Everywhere the game asks for text:

- a new Battle Mode game (the player's name);
- System Menu → Change Player Name;
- OKE Configuration → Name OKE;
- the OKE notes / comments;
- Software Setup's macro names and counter names;
- a new save's name;
- Team Formation's team name;
- Matchmaking's match card name.

The title over the keyboard is the game's own text, read from your EBOOT at run time.

## How to use it

The keyboard is a grid of 13 columns and 6 rows: capitals, small letters, digits and
`- _ .`, then `! ? & ' ( ) + , / : # @ *`.

| Action | PSP button | Keyboard (default) | Gamepad (Xbox layout) |
|---|---|---|---|
| Move the cursor (wraps round the edges) | D-pad | Arrow keys | D-pad or left stick |
| Type the letter under the cursor | ○ Circle | Z or Enter | B |
| Delete the last character | □ Square | A | X |
| Type a space | △ Triangle | S | Y |
| Accept (OK) | START | Space | Start / Menu |
| Cancel | × Cross | X or Backspace | A |

The keyboard's hint lines show the same: `O type   [] delete   Triangle space   START OK
X cancel`, and under it the PC keyboard's keys (see [keyboard-typing.md](keyboard-typing.md)). The counter at the top right shows how many characters you've used of the
limit, for example `6/12`.

Holding a direction or a button repeats it.

## Limits

- Letters, digits and the listed symbols only. No Japanese input, no accents.
- You can also type on the PC keyboard directly (Backspace, Enter OK, Escape cancel):
  see [keyboard-typing.md](keyboard-typing.md).
- It doesn't look like the PSP's keyboard.
- For counter names the game allows only A-Z and 0-9 (up to 5 characters). The port's
  keyboard offers every character on its grid there too, and nothing in `osk.c` stops a
  small letter or a symbol. What the game does with such a name is **not tested**.

## Where it lives

- Code: `src/game/osk.c`.
- Notes: `docs/screens.md`, "On-screen keyboard".
