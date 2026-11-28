# MODLOG entry template

Copy the block below to the top of `MODLOG.md` (newest first) and fill it in.
Label every claim as **real** (matches the game's code or was checked), **guess**
(inferred, not confirmed) or **not tested**.

```markdown
## YYYY-MM-DD: short title

- **Date:** YYYY-MM-DD
- **Branch and commit:** `branch-name`, `abc1234` (merged into main as `def5678`, or "not merged")
- **What changed:** plain-language description of what is different for the player or the code.
- **Why:** the problem it fixes or the goal it serves.
- **Real or guess or not tested:**
  - claim one: real / guess / not tested (and how it was checked)
  - claim two: ...
- **How to test:** the exact command, and what you should see.
- **Docs updated:** `docs/....md` sections, or "none".
- **Known gaps:** what is still missing, a stand-in or untested.
```
