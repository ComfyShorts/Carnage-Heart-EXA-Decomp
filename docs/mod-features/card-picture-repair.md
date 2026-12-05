# Card picture repair (port-only)

## What it does

Every OKE card has a small picture of its OKE (48 x 48 pixels), shown on the card in
Select OKE Card, Register Member and the team cards. The game takes this picture
itself when you leave Hardware Setup, OKE Customization or Emblems, and the port now
does the same.

Cards designed in the port **before** it took pictures have a blank picture (an empty
dark grey box). The PSP game never has such cards, so it has nothing to fix them. The
port adds a small repair: when **OKE Configuration** or **Team Formation** opens, it
takes the picture of every card in use whose picture is blank, one card every few
frames. The picture is saved with the card the next time the game saves.

## How to use it

Nothing to press. Open OKE Configuration (or Team Formation) once; the blank pictures
fill in within a second. Save as usual to keep them.

## Limits

- Only blank pictures are taken again. A card whose picture already exists keeps it
  until you leave Hardware Setup, OKE Customization or Emblems on it, as in the game.
- The picture is taken with the card's own angle; the game's camera zoom and pan for
  the picture aren't ported.
