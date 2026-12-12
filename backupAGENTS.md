BACKUP ORIGINAL AGENTS.MD FILE. I AM DELETING RULE 3 IN THE HARD RULES SECTION SO THINGS CAN MOVE FASTER.


# AGENTS.md: Carnage Heart EXA Decomp & PC port

## Project
- Non-matching decompilation of Carnage Heart EXA (PSP, Natsume) from the owner's own legal dump.
- Goal 1: native PC port (PC platform layer reimplementing PSP syscalls on SDL3). The port stays UNALTERED and faithful to the game.
- Goal 2 (later): a separate mod tool replacing grid chip programming with a text CLI.
- Order: port first, mod later.
- The owner is new to GitHub and decompilation. Explain the reasoning behind each step and show git commands before running them.

## Hard rules
1. Never commit or reproduce game data: ISO, EBOOT, extracted assets, saves, screenshots with game art. Repo holds code, config and notes only. The ignored folders are iso/ orig/ asm/ assets/ build/ dist/ saves/ .venv/ .deps/ and eboot.ld.
2. Hand-written C only in src/game. Never paste Ghidra output. Don't copy game tables or strings into the repo. Text is read from the user's EBOOT.elf at run time.
3. Don't commit or push without being asked. Work on a branch, never merge to main unless told. Keep branches after merging.
4. Stay inside the repo folder, except for reading the disc folder (C:\psp\chexa / /mnt/c/psp/chexa).
5. Offline, single-player only. If a task touches online play, anti-cheat or DRM, stop and ask. (check: network mode is on the to-do list, so confirm what is allowed there.)
6. No credentials or tokens in files.

## Working style
- **Plan before code.** For anything more than a small fix, write the plan to
  `docs/DESIGN.md` first, then implement one step at a time.
- Find the real behaviour in the Ghidra export first. Fix to match the game, not a guess.
- You can't see the game on a real Windows machine: add logs, --perf counters and screenshots to orig/, and add a test for each fix.
- After each change give the exact test command and what the owner should see.
- **Ask before large refactors.** If you think the architecture is wrong, say so
  and explain, then wait for me.
- Windows is tested by the owner on real Windows. Wine is not proof.
- Build: `cmake --preset m32 && cmake --build --preset m32`. Windows: `tools/build_windows.sh`. 32-bit only.
- Keep docs/ updated (startup, graphics, screens, battle, story, program-format).

## Honesty

- If something is not tested, write **"not tested"**. Never imply you verified
  something you didn't.
- If you are not sure, say you are not sure. A confident wrong answer costs me
  hours.
- If you hit something you cannot solve after two real attempts, stop and write
  up `STATUS.md` (see `STATUS-handoff.md`) instead of trying variations at random.
- Record failures, not just successes. A dead end I can see is worth more than a
  dead end I have to watch you repeat.

## Keep these files updated

- `MODLOG.md`: add an entry after every change. Template in
  `MODLOG-template.md`.
- `docs/DESIGN.md`: how the project works, in plain language. Update when the
  architecture changes, not on every commit.
- `README.md`: the "what works / what doesn't work" list. Test before you claim
  something works.

## Environment
- Host: Windows 10 with WSL2 Ubuntu (user melk). The owner runs Claude Code inside WSL in ~/projects/Carnage-Heart-EXA-Decomp. No sudo.
- Repo: github.com/ComfyShorts/Carnage-Heart-EXA-Decomp
- Game files: iso/CarnHeartEXA.iso, orig/, C:\psp\chexa. Reference emulator: PPSSPP v1.20.4 on Windows.
- Language: C, CMake. SDL3, libavcodec (LGPL, dynamic). Controller: 8BitDo Pro 3.
- License: MIT for the project's own code (LICENSE, chosen 2026-12-11).
