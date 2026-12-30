---
paths:
  - "tests/browser/**"
---
- Chromium is preinstalled in cloud containers; don't run `playwright install` there.
- Don't build while tests run: CPU contention causes false failures.
- `tpt_lua_command` runs on the next game frame. Use `luaFile()` in `helpers.mjs` to get a value back.
- Step a fixed number of frames with `tpt_benchmark(frames, 0)` instead of waiting wall time.
- `render.spec.mjs` compares frame hashes: update `EXPECTED` only for an intended change in looks.
- Tests write screenshots and reports to `artifacts/`; don't commit them.
