---
paths:
  - "src/simulation/**"
---
- Element ids live in `elements/meson.build` (`MOD_ELEMENT_OFFSET + n`) and are stored in saves: append new ones, never renumber or reuse. Ids must stay below `PT_NUM` (512, from `PMAPBITS` in `ElementDefs.h`).
- Turbo mode updates the elements in `turboAllowed` (`Turbo.cpp`) on several threads. If you change what a listed element does, it must still act only within `TURBO_ELEMENT_REACH` pixels and touch no shared state; otherwise remove it from the list.
- A speed-up must not change results. The order of `RNG` calls is part of the result. Prove it with `docs/handoff/tools/samecheck.mjs` (old and new `dist/` served on two ports, single-threaded).
- After changing physics, run `challenges.spec.mjs`: every reference solution must still win.
