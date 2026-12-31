# WebAssembly build

Needs Linux or WSL2 with git, Python 3, Meson >= 0.61, Ninja, pkg-config, curl, zip and a host C++ compiler.
The browser needs WebAssembly JSPI (Chrome or Edge 137+).

## Build

```sh
./wasm/build-deps.sh                  # emsdk (wasm/emsdk-version.txt), Lua, JsonCpp, FFTW
./wasm/build.sh                       # build-wasm/ and the site in dist/
WASM_THREADS=1 ./wasm/build-deps.sh   # threaded variant: own sysroot, prefix-mt/
WASM_THREADS=1 ./wasm/build.sh        # build-wasm-mt/, adds powder-mt.* to dist/
```

- Options (`EMSDK_DIR`, `GRAVFFT`, `RECONFIGURE`, `TPT_SEED_PORTS`...) are documented at the top of each script.
- The page loads `powder-mt.*` when it is cross-origin isolated (headers in `wasm/vercel.json`), else `powder.*`;
  `?threads=0` forces the latter. The test server isolates, so **rebuild both variants** after changing C++ or the
  built-in Lua (`src/lua/luascripts/`), or the tests run stale code.
- Native build: `meson setup build && ninja -C build`.

## Test

```sh
cd tests/browser && npm ci && npx playwright install chromium
npm test                                      # everything; serves dist/ on 127.0.0.1:8765
npx playwright test app.spec.mjs              # one file
PERF=1 npx playwright test perf.spec.mjs      # benchmark, writes artifacts/browser/perf.json
TPT_BASE_URL=https://<deployment>/ npm test   # against a deployment
```

Tests run side by side, one per core. While a test waits (`waitFrames`, `waitGame`), `clock.mjs` skips the game's
sleeps between frames: the game runs exactly the frames it would have, without the waiting. Tests that compare
speeds measure over real time and are marked `@quiet`; `npm test` runs those last, one at a time. To look into a
failure, run that test with `--trace on`.

Output goes to `artifacts/` (not committed). `render.spec.mjs` compares frame hashes, so a deliberate change to how
things look must update `EXPECTED`. Profiling and equivalence tools are in `docs/handoff/tools/`;
`samecheck.mjs <urlA> <urlB>` proves two builds simulate identically.

## Rules the code depends on

- **World size** is chosen at start (`world:WxHxS`). Arrays sized by `XRES`/`YRES`/`NPART` must be a `WorldGrid`
  (`src/simulation/WorldGrid.h`), a vector sized at start, or use the `_MAX` sizes; never `sizeof` a grid. The GUI lays
  out with `SCREENW`/`SCREENH`; the simulation uses `XRES`/`YRES`.
- **Turbo** (`src/simulation/Turbo.cpp`): an element may join `turboAllowed` only if its update, and everything it calls,
  reaches at most `TURBO_ELEMENT_REACH` pixels, shares no state beyond what `Turbo.h` routes per thread, and turns things
  only into non-special types. `TurboRecalc` must stay byte-identical to `RecalcFreeParticles`
  (`docs/handoff/tools/turbo-verify.cjs`). `Air::forRows` bodies may write only their own rows; ambient heat stays serial.
- **Sleeping** (`src/simulation/Sleep.h`): in turbo mode settled particles are not updated. Code that changes a particle or
  the particle map outside `create_part`, `kill_part`, `part_change_type` and the move functions must call `NoteChanged`.
  After any change here run `simbench audit` and `hash` (native, `-Dbuild_bench=true`; usage: top of `src/SimBench.cpp`).
- **Short ways** (`src/simulation/Quick.h`, `DrawInBands` in `src/graphics/Renderer.cpp`) repeat what the particle loop and
  `DrawParticles` do for ordinary particles, with the same result. A new rule in the loop for one element: also leave that
  element out in `QuickTypes()`. An element with a graphics function of its own is drawn on every core only when it is in
  `bandGraphics`; one that isn't puts the whole frame on one core. Check with `simbench hash` and `drawhash`.
- **Page and game** talk through the exported `tpt_*` functions in `src/PowderToySDL.cpp` and `web/tpt-web.js`.
  `tpt_lua_command` is queued and runs on the next frame, so poll for its effect.
- Effects read the game's pixel buffer, never its canvas, which the browser may already have cleared.
- Saves and settings live in IndexedDB (IDBFS at `/libsdl`). Networking, multiplayer and the updaters are unavailable.

## Deploy

```sh
VERCEL_TOKEN=... ./wasm/deploy-vercel.sh          # preview, prints the URL
VERCEL_TOKEN=... ./wasm/deploy-vercel.sh --prod   # production
./wasm/make-offline-zip.sh                        # artifacts/offline/*.zip, playable from disk
```

CI (`.github/workflows/wasm.yml`) builds both variants (reusing the SDK, the dependencies and compiled files whose
sources have not changed), validates them, runs the browser tests over HTTP and from the offline ZIP on several
machines. Only a run started by hand deploys: a preview, which the tests are then rerun against, and production with
`production: true` (needs the `VERCEL_TOKEN` secret).

## License

The site and the offline ZIP must keep carrying the complete source (`source/`), the FFTW source, `LICENSE.txt` and
`THIRD_PARTY_NOTICES.txt`; `assemble-dist.sh` puts them there.
