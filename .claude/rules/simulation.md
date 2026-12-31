---
paths:
  - "src/simulation/**"
---
- Element ids live in `elements/meson.build` (`MOD_ELEMENT_OFFSET + n`) and are stored in saves: append new ones, never renumber or reuse. Ids must stay below `PT_NUM` (1024, the most `PMAPBITS` in `ElementDefs.h` can give); 386 to 799 belong to the chemistry packs.
- Reactions, and elements without behaviour of their own, are lines of text in `chem/packs/`, not C++: see `docs/CHEMISTRY.md`. Check with `python3 src/simulation/chem/chemgen.py check`; `tests/chemistry/run.sh` tries every reaction.
- If you change what an element in `turboAllowed` (`Turbo.cpp`) does, it must still meet the turbo rules or leave the list. Those, and the rules for `XRES`/`YRES` grids, are in `WASM.md` under "Rules the code depends on".
- A speed-up must not change results. The order of `RNG` calls is part of the result. Prove it with `docs/handoff/tools/samecheck.mjs` (old and new `dist/` served on two ports, single-threaded).
- After changing physics, run `challenges.spec.mjs`: every reference solution must still win.
