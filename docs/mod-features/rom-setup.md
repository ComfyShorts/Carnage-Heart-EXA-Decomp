# Game files setup from your ISO

**Not in the original game.** On its first start, the PC port asks for your own copy of
Carnage Heart EXA and sets up the game files it needs in its `data` folder. Nothing from
the game ships with the port.

You need two files, both made from **your own** UMD:

1. **The ISO** of Carnage Heart EXA, North America, **NPUH-10188** (an uncompressed
   `.iso`; a compressed `.cso` is refused).
2. **The decrypted EBOOT**, which PPSSPP writes for you (see step 2). The game's program
   on the disc is encrypted, and the port has no decryption code, so it can't take it
   from the ISO.

## Step by step (Windows)

1. Unzip the port anywhere you can write to (for example `C:\Games\chexa-pc`, not
   `C:\Program Files`).
2. Double-click **`CarnageHeartEXA-PC.exe`**. With no game files set up, a window titled
   *"Carnage Heart EXA PC port: game files setup"* opens instead of the game. No
   console window stays open (the log goes to `data\log.txt`).
3. **Step 1 of 2, your ISO.** Do one of these:
   - click **Choose ISO...** (or press **Enter**) and pick your `.iso`, or
   - drag the `.iso` file from Explorer onto the setup window.

   The port checks the ISO is Carnage Heart EXA NPUH-10188 (its `PARAM.SFO` disc ID and
   the three pack files), then copies about 420 MB into `data\game\`. A green bar shows
   the progress. Closing the window cancels; nothing half-copied is kept.
4. **Step 2 of 2, the decrypted EBOOT.** Make it with PPSSPP once:
   1. In PPSSPP: **Settings > Tools > Developer tools**, turn on
      **"Dump decrypted EBOOT.BIN on game boot"**.
   2. Start Carnage Heart EXA in PPSSPP (reaching the title screen is enough).
   3. The file appears in PPSSPP's memstick folder under `PSP\SYSTEM\DUMP\`, named like
      `NPUH10188_EBOOT.BIN` (on Windows usually
      `Documents\PPSSPP\PSP\SYSTEM\DUMP\`; the exact name can differ between PPSSPP
      versions).

   Then click **Choose EBOOT...** (or press **Enter**) and pick that file, or drag it onto
   the setup window. If the file is already in `Documents\PPSSPP\PSP\SYSTEM\DUMP\` under
   one of the usual names, the port finds it by itself and skips this step.

   The port checks its size and SHA-256 against the one version it was made for, then
   copies it to `data\game\EBOOT.elf`.
5. The setup window closes and the game starts. From then on, double-clicking the same
   **`CarnageHeartEXA-PC.exe`** goes straight to the game.

**Esc** or **Quit** leaves the setup at any time. If you quit at step 2, the next start
goes straight back to step 2 (the copied files are kept in `data\game.new\` until then).

## Without the window (command line)

| What | Command |
|---|---|
| Set up from an ISO, then play | `CarnageHeartEXA-PC.exe --iso "D:\dumps\CarnHeartEXA.iso"` (implies `--startup`) |
| Give the EBOOT too (no questions asked) | `CarnageHeartEXA-PC.exe --iso "D:\...\game.iso" --eboot "D:\...\NPUH10188_EBOOT.BIN"` |
| Drop the ISO onto `CarnageHeartEXA-PC.exe` or `run.bat` in Explorer | the same as `--iso` |
| Double-click `CarnageHeartEXA-PC.exe` (no arguments) | the same as `--startup`: the setup window when nothing is set up, else the game |
| Do the setup again | `CarnageHeartEXA-PC.exe --reset-iso` (or `run.bat --reset-iso`) |

With `--frames N` (scripted runs) there is no window: the setup only works when `--iso`
and `--eboot` (or a found PPSSPP dump) give it everything.

## Doing it again (F1 menu)

**F1 > Settings > Folders > "Set up the game files again from an ISO"**, then restart the
game. The setup window opens at the next start (same as `--reset-iso`). **Cancel the new
setup** on the same page takes it back before you restart.

- The old `data\game\` is kept until the new copy is complete, then replaced.
- If the old `data\game\EBOOT.elf` still checks out, it is kept, so you only pick the ISO.
- Saves and settings are not touched.

## What it checks, and the messages

| You picked | Message |
|---|---|
| Not a disc image | *This file isn't a disc image (ISO 9660)...* |
| A `.cso` | *This is a compressed CSO file...* |
| Another game or region | *This ISO is "TITLE" (DISC_ID). The port needs Carnage Heart EXA, the North American UMD (NPUH-10188).* |
| A damaged dump | *...is missing from the ISO. Dump the UMD again.* or *The ISO ends early...* |
| The disc's own (encrypted) `EBOOT.BIN` | *This is the disc's encrypted EBOOT.BIN...* |
| Another EBOOT | *This is a decrypted EBOOT, but not Carnage Heart EXA NPUH-10188's...* |
| Disk full / no write access | *Can't write ...: is the disk full?* |

## Where things go

```
CarnageHeartEXA-PC.exe
data\
  game\
    PSP_GAME\        (PARAM.SFO, icons, USRDIR: chexa.idx, common.dat, voice.dat, movie, sound)
    EBOOT.elf        (the checked copy of your PPSSPP dump)
  settings.ini, saves\ ...
```

`PSP_GAME\SYSDIR` (the encrypted program and a PSP firmware update) is not copied.

## Which game files are used, in order

1. `--disc DIR` / `CHEXA_DISC` on the command line;
2. F1 > Settings > Folders > Game files (`settings.ini`);
3. a `disc\` folder next to `CarnageHeartEXA-PC.exe`;
4. **`data\game\` from this setup**;
5. `--default-disc DIR`, if given on the command line.

When the setup finishes it clears the F1 menu's Game files and EBOOT folders (if you
had set them), so the new copy is the one used.

The setup window only opens when the game is started (double-click, `run.bat`, `--startup`) and no
game files or no EBOOT are found, or when asked for (`--iso`, `--eboot`, `--reset-iso`,
the F1 button). An install that already finds its files (like `C:\psp\chexa` with an
`EBOOT.elf` next to `CarnageHeartEXA-PC.exe`) never sees it.

## Limits

- Only the North American UMD (NPUH-10188) and that exact EBOOT: the port reads the
  game's tables by address.
- Plain `.iso` only (no `.cso`, `.chd` or `.pbp`).
- The text in the setup window is in SDL's small built-in font; no mouse-over help.
- **Not tested on Windows yet** (tested in the cloud Linux build with an ISO made from
  the owner's files: setup, resume at step 2, `--reset-iso`, then the title screen).

## Where it lives

- Code: `src/platform/rom_setup.c` / `.h` (ISO 9660 reader, PARAM.SFO, SHA-256, checks,
  copy, setup window), called from `src/pc/main.c`; the F1 button in
  `src/overlay/overlay.cpp` (Folders page).
- Test: `ctest --test-dir build/pc-m32 -R rom_setup` (writes its own small ISO; no game
  data needed).
- `CHEXA_SETUP_SHOT=file.png` saves a picture of the setup window and quits (for docs and
  checks).
