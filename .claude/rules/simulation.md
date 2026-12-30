---
paths:
  - "src/simulation/**"
---
- Element ids live in `elements/meson.build` (`MOD_ELEMENT_OFFSET + n`) and are stored in saves: append new ones, never renumber or reuse. Ids must stay below `PT_NUM` (512, from `PMAPBITS` in `ElementDefs.h`).
- If you change what an element in `turboAllowed` (`Turbo.cpp`) does, it must still meet the turbo rules or leave the list. Those, and the rules for `XRES`/`YRES` grids, are in `WASM.md` under "Rules the code depends on".
- A speed-up must not change results. The order of `RNG` calls is part of the result. Prove it with `docs/handoff/tools/samecheck.mjs` (old and new `dist/` served on two ports, single-threaded).
- After changing physics, run `challenges.spec.mjs`: every reference solution must still win.
