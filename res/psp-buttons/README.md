# PSP button icons

SVG pictures of the PSP's buttons, used by the F1 menu's Settings > Controls page
(`docs/mod-features/controls-button-icons.md`). They are **not** game art.

- **Source:** StrategyWiki, category "PlayStation Portable controller buttons":
  <https://strategywiki.org/wiki/Category:PlayStation_Portable_controller_buttons>
  (picked and supplied by the project owner).
- **License:** StrategyWiki's content is under Creative Commons Attribution-ShareAlike
  (CC BY-SA 3.0); see <https://strategywiki.org/wiki/StrategyWiki:License>. Each file's
  own page on StrategyWiki states its license; check there before reusing them.
  Attribution: StrategyWiki contributors. Changes made here: none to the SVGs; they are
  turned into PNGs by `tools/build_button_icons.sh`, which writes them into
  `src/overlay/gen/psp_button_icons.h`. Those PNG versions are adaptations and stay under
  CC BY-SA 3.0 (not the project's MIT licence).
- **Names:** one file per button, named like `controls.ini` names them (`circle.svg`,
  `stick_up.svg`, ...); the d-pad's are `dpad_up.svg` and so on.
