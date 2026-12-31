---
paths:
  - "tests/browser/**"
---
- How the suite runs is in `WASM.md` under "Test". Chromium is preinstalled in cloud containers; don't run `playwright install` there.
- Wait with `h.waitGame(page, ms)` or `h.waitFrames(page, n)`, not `page.waitForTimeout`, except for storage, audio, video and speed measurements. Tag tests that measure speed `@quiet`.
- Write results in `test.afterEach`, not `afterAll`.
- `tpt_lua_command` runs on the next game frame. Use `h.luaFile()` to get a value back.
- `render.spec.mjs` compares frame hashes: update `EXPECTED` only for an intended change in looks.
- Don't build while tests run, and don't commit what they write to `artifacts/`.
