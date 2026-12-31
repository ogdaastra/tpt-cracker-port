The Powder Toy (Cracker1000's Mod, C++) compiled to WebAssembly and served as a static site on Vercel. `src/` is the game, `web/` the page around it, `wasm/` the build scripts. Build and deploy reference: `WASM.md`. `src/eigen/`, `src/music/synth/violin.h` and `web/vendor/` are vendored or generated data; no need to read them.

# Build
Send build and test output to a log and read only its tail or errors. Meson isn't preinstalled in cloud containers:
```sh
python3 -m venv /tmp/venv && /tmp/venv/bin/pip install -q meson ninja; export PATH=/tmp/venv/bin:$PATH
./wasm/build-deps.sh > /tmp/deps.log 2>&1      # once
./wasm/build.sh > /tmp/build.log 2>&1          # build-wasm/ + dist/, incremental after the first run
# threaded variant: the same two scripts with WASM_THREADS=1 (build-wasm-mt/, then reassembles dist/)
```
- The page and the tests run the **threaded** build. After changing C++ or `src/lua/luascripts/`, rebuild both variants or you test stale code.
- Compile check for one file: `(source wasm/env.sh; ninja -C build-wasm powder.js.p/src_simulation_elements_ALUM.cpp.o)`

# Test
`cd tests/browser && npm ci`, then `npm test -- app.spec.mjs` (one file) or `npm test -- -g "name"`. Run the full suite, `npm test`, once at the end. Details: `WASM.md`.

# Rules
- Ask before a production deploy or anything that costs money. Never force-push.
- Say a build, test or deploy worked only when its output shows it.
- GPL-3.0: keep `LICENSE`, author credits and the source link on the page.
- No multiplayer features; the owner doesn't want them.
