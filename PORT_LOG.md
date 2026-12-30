# WebAssembly port log — Cracker1000's Mod v55.1

Running log of decisions, commands, errors/root causes, verification state and next steps.
If context resets: re-read this file first.

## 0. Inputs and layout

- Inputs (never modified, never shipped):
  - `The-Powder-Toy-master.zip` sha256 `283e3ed201d64cdb32c6cf4f8c1c5913944b4bc80243e80ddbb36a0e546c59dd`
  - `powder.exe` sha256 `aed14755af9edc72a20153a39e3a0b160cd275e39cc5021295fb32aa8ee3913b` (behavioural reference only)
  - `wasm-port-status.md` was **not supplied** in this session (only the zip and the exe were uploaded).
    Every "established fact" from the prompt is therefore re-verified against the source below.
- Layout deviation from the prompt: this session runs in a pre-created, empty git repo
  (`ogdaastra/tpt-cracker-port`) whose working branch is fixed by the session to
  `claude/festive-einstein-70qgap`. The repo root plays the role of `tpt-mod/` and that branch plays the
  role of `wasm-port`. The first commit (`3cb0ce9`) is the pristine, unmodified extraction of the zip.

## 1. Environment (section 3)

| Item | Value |
|---|---|
| OS | Ubuntu 24.04.5 LTS, x86_64, Linux 6.18 (cloud container, not Windows) |
| CPU / RAM / disk | 4 cores, 15 GiB RAM, ~30 GiB free |
| git / python3 / node / npm | 2.43.0 / 3.13.17 / 22.22.0 / 10.9.4 |
| gcc / g++ / clang / cmake / ninja / make | 13.3.0 / 13.3.0 / 18.1.3 / 3.28.3 / 1.11.1 / 4.3 |
| meson | not installed -> venv `/root/tools/venv`, **meson 1.6.1** |
| Emscripten | not installed -> emsdk at `/root/tools/emsdk`, **pinned 4.0.23** (`7a5d93b5`, clang 22) |
| wasm-validate | wabt 1.0.34 from apt |
| vercel CLI | not installed; Vercel **MCP connector is authenticated** (hobby plan, personal scope, no teams) |
| GitHub | GitHub MCP authenticated as `ogdaastra`; `gh` CLI present but GitHub access goes via MCP |
| Playwright | Playwright MCP present; Chromium + `playwright` npm preinstalled (`/opt/pw-browsers`) |

Why emsdk 4.0.23 and not the newest 6.0.13: it is the final release of the 4.0 line (2026-01-09), mature,
and its SDL2 port / IDBFS / Asyncify behaviour is well understood. Pinned in `wasm/emsdk-version.txt`.

Network notes (sandbox-specific): HTTPS goes via an egress proxy. `git clone` of public GitHub repos
works, but HTTP downloads of `github.com/<repo>/archive/...` return 403 for repos not attached to the
session. Emscripten's ports (SDL2, zlib, bzip2) normally download GitHub archives, so
`TPT_SEED_PORTS=1 ./wasm/build-deps.sh` pre-seeds Emscripten's port cache (unpacked source + the
`.emscripten_url` marker emcc checks) from the same versions: git tags pinned by commit id, or the
sha256-checked zlib.net tarball. CI does not need this and uses the normal, hash-checked downloads.
lua.org, fftw.org, zlib.net, storage.googleapis.com, registry.npmjs.org are reachable.

## 2. Facts re-verified from the source

- Meson >= 0.61, C99/C++17, RTTI off: confirmed (`meson.build`). No Emscripten support upstream:
  confirmed (cross files: android, macaa64, mingw only).
- Lua: default `auto` -> LuaJIT. `-Dlua=lua5.1` looks for pkg-config `lua5.1-c++` (Lua compiled as C++).
  Headers are included inside `extern "C"` (`src/lua/LuaCompat.h`), `LuaCompat.c` is C.
- Built-in scripts (`src/lua/LuaScriptInterface.cpp` ~L445): eventcompat (fatal on error), then unless
  `deleteme.txt`: manager.lua, tptmp.lua (unless a downloaded TPTMP exists), then unless `debugmode.txt`:
  crackerk.lua and failsafe.lua. **Load errors of the last four are silently ignored.**
  failsafe.lua shows "Fail safe: Uh oh something went wrong" if crackerk.lua did not reach its last line.
- `MIST` and `PLNE`: `elem.allocate("CR1K", ...)` at crackerk.lua L10 / L150. `RUBR` is C++
  (`src/simulation/elements/RUBR.cpp`). `SPSH`/`MOVS`: see section 6.
- Threads: `std::thread` in Task.cpp, SearchModel.cpp, RequestManager.cpp **and Gravity.cpp** (Newtonian
  gravity worker, not mentioned in the prompt).
- `NOHTTP` is a first-class upstream config (Android). With `-Dhttp=false` requests finish immediately
  with status 604 "Network Not Available"; `http.get` in Lua returns such a request.
- Reference exe: embeds `crackversion = 61.0`; the supplied source has `crackversion = 55.0`
  ("Next version: 55.1") and its changelog says v55.1 is current. **The exe is a later release than the
  source**, so it is only a loose behavioural reference.

## 3. Key decisions

### 3.1 Async model: JSPI (`-sJSPI`) + native Wasm exceptions — not Asyncify, not a refactor
- The game blocks in `EngineProcess()` and re-enters it from `ConfirmPrompt::Blocking`,
  `ErrorMessage::Blocking`, `TextPrompt::Blocking` (12 call sites, incl. Lua `tpt.input`/`tpt.confirm`/
  `tpt.throw_error` and the "script not responding" prompt). Refactoring to callbacks would change the
  synchronous Lua API the mod uses (e.g. crackerk.lua calls `tpt.confirm`). So keep the blocking code and
  suspend the C++ stack instead.
- Probe (`em++` 4.0.23, Chromium 153): JSPI+`-fwasm-exceptions`, ASYNCIFY+`-fwasm-exceptions`,
  ASYNCIFY+`-fexceptions` all passed a nested-loop + throw/catch-across-sleep probe, but emcc warns
  "ASYNCIFY=1 is not compatible with -fwasm-exceptions", and the game sleeps inside try blocks
  (`wrapWithBluescreen`). ASYNCIFY+JS exceptions routes every call in a try region through JS `invoke_*`
  trampolines and instruments the Lua VM and simulation (indirect calls), i.e. slow and large.
- JSPI: no code instrumentation, smallest binary, native EH, nested loops work unchanged.
  Cost: needs JSPI (Chromium/Edge >= 137; target is Edge). The page detects missing JSPI and shows a
  readable message. Emscripten still labels JSPI "experimental" (link warning).
- SDL2's `SDL_Delay` already calls `emscripten_sleep` when Asyncify/JSPI is on; `EngineProcess` adds
  `SDL_Delay(0)` when there is no fps cap so it always yields.

### 3.2 Threads: none (no `-pthread`, no SharedArrayBuffer, no COOP/COEP)
- `meson.build`: `threads_dep = []` on emscripten (Meson would add `-pthread`).
- Task::Start runs the work synchronously (AbandonableTask's wait predicate is already true).
- Gravity: `start_grav_async` does the worker's start-up work, `gravity_update_async` runs one
  `update_grav()` per hand-off then swaps buffers exactly like the threaded path (same 1-frame latency).
- SearchModel: online search runs synchronously (returns 604 immediately without HTTP).
- Benefit: plain static hosting, no cross-origin isolation headers.

### 3.3 Networking / updater
- `-Dhttp=false`: libcurl not linked; `http.get` returns status 604 immediately (no hang).
- crackerk.lua's URS updater sees 604. Originally that showed "URS error code: 604" and the Mod Settings
  status "Report the error!" (it only knew 602 = offline); 604 is now treated like 602, so it reports
  "URS updater: offline" / status "Offline". It never downloads executables.
- `-Dignore_updates=true`: no C++ update check.
- Raw TCP (tptmp.lua multiplayer): unavailable; TPTMP now prints
  "Cannot load: no TCP socket support in this build (e.g. the browser version)".

### 3.4 Dependencies
- Emscripten ports: SDL2 2.32.8, zlib 1.3.1, libpng 1.6.39 (wasm sjlj variant), bzip2 1.0.6.
- From source: Lua 5.1.5 compiled **as C++** (errors are C++ exceptions, as `lua5.1-c++` intends) with the
  public API patched to `extern "C"` under C++ (one `luaconf.h` edit in build-deps.sh); jsoncpp 1.9.5;
  fftw 3.3.10 `--enable-float` (gravity FFT stays enabled).

## 4. Errors and root causes (chronological)

| # | Symptom | Root cause | Fix |
|---|---|---|---|
| 1 | `embuilder build sdl2` -> HTTP 403 | sandbox egress blocks `github.com/.../archive/*` | `TPT_SEED_PORTS=1`: seed port cache from pinned git tags / sha256-checked tarballs |
| 2 | `EMSDK_VERSION: unbound variable` | `emsdk_env.sh` unsets a variable with that name | renamed to `TPT_EMSDK_VERSION` |
| 3 | `tar: Cannot open: [build-deps] downloading ...` | log() wrote to stdout inside `$(...)` | log to stderr |
| 4 | fftw configure: `system emscripten not recognized` | 2021 config.sub | drop `--host`, emconfigure handles it |
| 5 | Game ran but red "Fail safe" banner | manager.lua: `if not socket then error("TPT version not supported")`; socket table only registered with HTTP | compile LuaTCPSocket.cpp (already NOHTTP-aware) on emscripten, guard its unguarded `CURL*` prototype |
| 6 | `crackerk.lua:277: MANAGER.getsetting nil` | manager.lua then failed on `platform.exeName()` == "" (`realpath(/proc/self/exe)`) | ExecutableName returns `/powder` on emscripten |
| 7 | (latent) `J` shortcut would error | crackerk.lua indexes `TPTMP.chatHidden`, TPTMP absent | `(not TPTMP or TPTMP.chatHidden == true)` |
| 8 | JS full of `createExportWrapper`, wasm 4.9 MB | Meson passes `-O3` only when compiling; emcc linked at `-O0` (no wasm-opt, assertions on) | pass `-O<level>` (and `-g` for debug) to the emscripten link (`meson.build`); 4.19 MB wasm, 192 KB JS |
| 9 | Test keys lost right after "running" | the module's ready promise resolves before `main()` creates the SDL window and its input listeners | main loop reports its first presented frame (`Module.tptOnFirstFrame`); page/tests use that |
| 10 | Long console commands silently did nothing | `Textbox.cpp:495` drops typed characters once the line is wider than the box -> truncated Lua | tests keep console lines < 90 chars via two tiny helper functions |
| 11 | Page froze for minutes when Newtonian gravity was switched on | `FFTW_MEASURE` without a cycle counter: 10 ms timing batches x hundreds of candidates (plan > 300 s, measured in node) | `FFTW_ESTIMATE` on emscripten (plan 6 ms, ~1 ms per transform) |
| 12 | Native build fails: `uint32_t does not name a type` | pre-existing: `FontReader.cpp` lacks `<cstdint>` (GCC 13 libstdc++) | add the include; native Linux build (LuaJIT, curl, fftw, threads) then compiles 422/422 and runs headless |
| 13 | Vercel deployment `git_info_fail` | Vercel account has no GitHub connection; MCP `upload_file` needs file content in the call (5.6 MB base64 for the wasm) | blocked on credentials, see section 7 |
| 14 | Saves gone after reload (intermittent, file:// test) | IDBFS `autoPersist` + startup load: each node created by `syncfs(true)` queues a persist that snapshots the half-loaded tree and deletes the rest from IndexedDB; leaving during startup made it permanent | `wasm/pre.js` holds `idbPersistState` non-idle during the load; A/B: old 3/3 lost saves, fixed 0/5; regression test |

First full compile of the tree (before any source change) had **0 errors**; the 11 warnings are
pre-existing code-quality warnings in the mod sources (unused variables etc.) and were left alone.

If Emscripten's cache gets cleared in a sandbox that needs seeding (happened once here, cause not
identified; emcc re-ran its sanity check and started from an empty cache), rerun
`TPT_SEED_PORTS=1 ./wasm/build-deps.sh`.

## 5. Verification

### 5.1 Build
- Clean build from scratch, local (Emscripten cache cleared, build dirs removed):
  `TPT_SEED_PORTS=1 ./wasm/build-deps.sh` 2m34s, `./wasm/build.sh` 2m03s, exit 0
  (`artifacts/logs/clean-build-*.log`).
- Clean build from scratch on GitHub Actions (ubuntu-24.04, normal port downloads, no caches):
  run https://github.com/ogdaastra/tpt-cracker-port/actions/runs/40093530610 - success
  (deps 2m20s, game 3m00s, wasm-validate ok, 11/11 browser tests at that commit).
  Final code commit 3b0b2be: run https://github.com/ogdaastra/tpt-cracker-port/actions/runs/40098015865 -
  success: build, wasm-validate, 13/13 browser tests over HTTP, offline ZIP built and 11/11 tests on
  file://; artifacts `dist`, `offline-zip`, `test-artifacts` uploaded; `deploy` job skipped (no token).
- Native Linux build (LuaJIT, libcurl, fftw, threads) of the same tree: 422/422 targets, runs headless
  (SDL dummy driver), writes powder.pref.
- `wasm-validate --enable-all` passes; exports, sizes, sha256 and embedded game/mod strings recorded in
  `artifacts/validation/wasm-validation.txt`. powder.wasm 4,190,185 bytes, powder.js 191,929 bytes.

### 5.2 Browser tests (`tests/browser/tpt.spec.mjs`, Playwright 1.63.0, Chromium 153 headless)
All driven through the real UI: mouse/keyboard on the canvas, the game's own Lua console for reading state.

| # | Test | Local HTTP | Offline ZIP via serve.py | Offline ZIP via file:// |
|---|---|---|---|---|
| 1 | page loads over HTTP; powder.js/powder.wasm 200 + application/wasm; no unexplained console errors / failed requests | pass | pass | n/a (HTTP-specific) |
| 2 | canvas non-blank, keeps changing (falling powder) | pass | pass | pass |
| 3 | left mouse draws DUST, right mouse erases (NONE), Space toggles pause | pass | pass | pass |
| 4 | crackerk.lua finished (`failsafe == 1`, MANAGER table); MIST and PLNE ("SPSH") exist with the right names/menus; both selected via element search (E) and placed by clicking | pass | pass | pass |
| 5 | local save via the game's save dialog -> page Export (download, `OPS1` magic, same bytes) -> clear -> page Import -> same particle count; reload -> files still there; game's own save browser (Ctrl+Open) lists and loads them | pass | pass | pass |
| 6 | mod UI: J and the Cr-Menu button open/close Mod Settings; one particle of each of the 51 mod C++ elements runs 5 s | pass | pass | pass |
| 7 | nested modal loops: Lua `tpt.confirm`, `tpt.input`, `tpt.throw_error` show dialogs and return | pass | pass | pass |
| 8 | persistence: powder.pref written; MANAGER setting survives reload | pass | pass | pass |
| 9 | resize to 1600x1000, 900x640, 640x520: canvas fits, keeps aspect, clicks land on the right cell | pass | pass | pass |
| 10 | performance + Newtonian gravity field next to a black hole | pass | pass | pass |
| 11 | 16 navigations during startup keep all 40 saves (regression for root cause 14) | pass | pass | pass |
| 12 | readable failure page without JSPI | pass | pass | pass |
| 13 | readable failure page when powder.wasm 404s | pass | pass | n/a |

Measurements (headless Chromium, SwiftShader WebGL, 4 vCPU; `artifacts/browser/measurements.json`):
navigation to first game frame ~0.33 s page time / ~0.9 s wall incl. test harness; idle 53.8 ticks/s,
29,886 particles 54.8 ticks/s, same with Newtonian gravity 54.2 ticks/s (fps cap 60); gravity field
2.7e-3 five cells from a black hole after 60 frames (0 before).
Screenshots: `artifacts/browser/*.png` (HTTP) and `artifacts/browser-offline-file/` (file://).
Not tested: real Microsoft Edge on Windows (same Chromium engine, but not run here), touch input,
HiDPI, audio (the game has none), low-end hardware.

## 6. Mod features (source -> status)

| Feature | Where | Status |
|---|---|---|
| MIST (missile target tool, CR1K_PT_MIST, id 255) | crackerk.lua L10 | runtime-tested: exists, selectable, placed |
| PLNE, shown as "SPSH" (space ship) | crackerk.lua L150 | runtime-tested: exists, selectable, placed |
| 51 C++ elements FNTC..RUBR (ids 192-242) | src/simulation/elements/*.cpp | all runtime-tested together (placed, 5 s of simulation, no crash); RUBR also saved/loaded |
| Mod Settings menu (Cr-Menu button, J shortcut) | crackerk.lua L325, L2760 | runtime-tested open/close; individual options present but not exercised |
| Mod UI theme, HUD, intro text | crackerk.lua, GameView.cpp | visible in screenshots; not asserted beyond that |
| Settings storage via MANAGER (script manager) | manager.lua | runtime-tested (persists across reload) |
| URS updater / MOTD | crackerk.lua L432-660 | unavailable (no network); reports "URS updater: offline" |
| Notifications script (Maticzpl) | crackerk.lua end | loads; needs network, shows its own messages |
| TPTMP multiplayer | tptmp.lua | unavailable (no TCP sockets); prints why |
| MOVS | changelog only | not found in the source by name; the changelog describes it as the earlier name of the space ship (now PLNE/"SPSH") - inferred, not traced |

## 7. Deployment status: BLOCKED on credentials
- Vercel MCP is authenticated (personal hobby account, team `team_Hd1pTA8fuMgOK5kVYAJlPhbd`), but:
  - its `upload_file` takes the file content inside the tool call: the 4.2 MB wasm would be 5.6 MB of
    base64 that has to pass through the agent's own output - not feasible;
  - `create_deployment` from the public GitHub repo fails with `git_info_fail` (no GitHub connection on
    the Vercel account); a Vercel Sandbox has no deployment credentials either.
- Created by the probe: Vercel project `tpt-cracker-port` (`prj_HfIKw7K397cl1CqEp6UKmk8AkOsf`), one
  failed deployment, nothing served. Build settings reset to static defaults afterwards.
- The project uses the team default protection: Vercel Authentication on `all_except_custom_domains`,
  i.e. even production `*.vercel.app` URLs require a Vercel login until that is changed.
- Ready to go: `wasm/deploy-vercel.sh` (preview by default, `--prod` explicit) and the CI `deploy` job
  (preview -> browser tests against it -> production only on manual run with `production: true`).
  Needs a `VERCEL_TOKEN` (repository secret for CI, or a secret in this environment for a session).

## 8. Offline bundle
`./wasm/make-offline-zip.sh` -> `cracker1000-mod-wasm-offline.zip` (20 MB): site, `powder-wasm.js`
(base64 binary for file://), `serve.py`, `serve.mjs`, `Start Game (Windows).cmd`, `start.sh`,
README-OFFLINE.txt, LICENSE, sources. No .exe (the script refuses to package one).
- Tested here: serve.py (13/13) and double-clicking index.html, i.e. file:// in Chromium (11/11).
- Not tested: the Windows .cmd and Edge/Chrome on Windows (no Windows machine); serve.mjs only
  syntax-equivalent to the tested test server, not run as a launcher.
- Saves are per address: http://127.0.0.1:8123/ and file:// keep separate storage (README says so).

## 9. CI
`.github/workflows/wasm.yml`: pinned emsdk, no caches, build deps + game, wasm-validate, browser tests,
offline ZIP + file:// tests, uploads dist/, offline ZIP, logs/screenshots/report; optional `deploy` job.

## 10. Limitations
- JSPI required: Chromium/Edge >= 137. Firefox/Safari get the failure page. A second build variant with
  ASYNCIFY=1 + JS exceptions would run everywhere but slower and larger; not done.
- No online features (save browser, login, votes, comments), no multiplayer, no updaters. A realistic
  path for online saves: powdertoy.co.uk would have to send CORS headers or a proxy would be needed
  (a proxy has cost/abuse implications - not added, not decided).
- PUC Lua 5.1 instead of LuaJIT: heavy Lua scripts run slower; LuaJIT-only `ffi` scripts do not work
  (the built-in scripts do not use it).
- Single-threaded: gravity and thumbnail rendering share the main thread (measured cost small).
- Saves live in browser storage; clearing site data deletes them (Export them as .cps files).
- In-game "Scale"/"Fullscreen" options: the page scales the canvas; use the page's Fullscreen button.

## 11. Next steps
1. Add `VERCEL_TOKEN` (and decide on Deployment Protection), then deploy a preview, run the suite against
   it (CI does this automatically), check it in Edge, promote to production when happy.
2. Optional: run the suite with `TPT_BROWSER_CHANNEL=msedge` on a Windows machine with Edge.

## 12. Deployed
- Production: https://tpt-cracker-port-96z6vdz5n7-9854.vercel.app/ (deployment dpl_FT8RqdNr5X7wTnFjqQz65DkHn7p5,
  commit 983e136), via CI run https://github.com/ogdaastra/tpt-cracker-port/actions/runs/40105591059:
  preview deployed, 13/13 browser tests against the preview, then production.
- Verified from this session: production URL returns 200, no Vercel toolbar script, full suite 13/13.
- Changes made on Vercel at the owner's request: Vercel Authentication disabled (site public); preview and
  production feedback toolbar disabled (it intercepted keys and reloaded the page, breaking the game in tests).

## 13. Added elements: TPT Ultimata, newer Cracker1000's Mod, Jacob1's Mod
Requested after the port shipped: add the elements TPT Ultimata has that Cracker1000's Mod v55.1 does not,
the elements of newer Cracker releases (DFOM etc.), and other standout elements from other mods.
Full list with menus and descriptions: `ADDED_ELEMENTS.md` (143 elements).

### 13.1 Sources
| Source | Commit | Taken |
|---|---|---|
| TPT Ultimata (Bowserinator), github.com/Bowserinator/TPT-Ultimata-Mod `development` | b749717 (Oct 2023) | 133 elements, 3 walls, 14 Life rules, 5 tools, simulation subsystems (circuits, vehicles, moving solids, quantum, stress, EM field, stasis, time dilation, Faraday regions, NOTE sound), Eigen 3.3.7 |
| Cracker1000's Mod, branch `Bledge-2024` | 4ee2995 (Oct 2025) | DFOM, DIGS, ALUM, ALMP, RSST, RSSS (written for TPT 98, adapted to 97) |
| Jacob1's Mod, `c++` | 0635c0e (Sep 2026) | EXPL, RAZR, PWHT, BUTN (rewritten: Jacob1's simulation API differs) |
All GPL-3.0 (Eigen: MPL-2.0 with some BSD/LGPL-2.1 files; its licence texts are in `src/eigen/` and in
`THIRD_PARTY_NOTICES.txt`). The bundled Eigen files were checked byte-for-byte against upstream 3.3.7.

### 13.2 Method
Ultimata and Cracker v55.1 are both forks of the official game of January 2023 (merge-base of Ultimata with
the official repo: 225293cc). The Ultimata changes were merged three-way against that commit: new files copied,
core files (`Simulation.*`, `SimulationData.*`, `GameSave.*`, `Air.cpp`, `Sign.cpp`, `Element.*`, ...) merged
with `git merge-file`, conflicts resolved by hand. The official elements Ultimata had edited (45 files) were
reviewed one by one: edits that only matter when a new element is present were kept, edits that would change
how existing saves behave were not (Cracker keeps official behaviour for compatibility). Not taken, for example:
SAWD displaced by powders, CBNW treated as water for PHOT/legacy FIRE, an older PTNM, PTNM+COAL -> SUFR,
THDR ignoring CLUD, FIGH accepting element 0, GLOW+GEL -> RSST (TPT 98), Ultimata's renderer tweaks.

### 13.3 Decisions
- **UI stays Cracker's.** Ultimata's own UI (two-column side bar, config/transform/text/ruler/PROP2 tools,
  extra brushes, mod options, FPS graph, extra quick options) was not ported. The side bar has no free slot
  (Cracker's script-manager and multiplayer buttons use the two above Walls, and its themes draw at fixed
  positions), so Ultimata's menus (Electromagnetic, Organic, Space, Random) were mapped onto the official ones.
  Menu numbering stays official because scripts use raw section numbers (`crackerk.lua` does).
- **Names:** Ultimata's ROCK and SLCN collide with official elements: renamed ROCK2 and SLCN2 (like Cracker's
  LITH2). Ultimata's BEE, CLUD, CMNT, COPR, CSNS, MGNT, PINV, RADN and SEED are different elements with names
  Cracker already uses: Cracker's are kept.
- **IDs:** new elements take IDs 243-385 after Cracker's (saves map elements by identifier, so Ultimata saves
  still load their elements). Walls: Cracker's ZHOLE is 19, so I-WALL/FARADAY/ONE WAY are 20/21/22 here
  (19/20/21 in Ultimata); Ultimata saves using those walls load them as different walls.
- **Undo history** keeps the official delta snapshots (Ultimata had reverted to full copies); `SnapshotDelta`
  gained the one-way, Faraday and time-dilation maps, the timer and the portal contents.
- **Portal buffers:** Faraday regions multiply portal channels (200 x 101). Ultimata declared a fixed array
  for all of them (~700 MB inside `Simulation`); here a channel is allocated on first use (`PortalBuffers.h`).
  Cracker's PPTI/PPTO use the same channel layout.
- **Global state:** circuits, quantum states and moving solids are globals in Ultimata; only the simulation the
  game runs may reset them (`ownsGlobalElementState`), so save thumbnails don't wipe them. Undo clears them and
  they rebuild from the particles.
- **Sound:** Ultimata 97 had commented out its audio output, so NOTE was silent; the device is opened again
  (on first use), mixed at ~18 % of full scale. `tpt.play_sound()` is exposed.
- **RSSS insulates** like INSL through `parts_avg` (TPT 98 added `pavg != PT_RSSS` at each call site).
- **EXPL** uses a new particle flag `FLAG_EXPLODE` (0x10), handled in `UpdateParticles` as in Jacob1's Mod.
- Stress simulation (TRUS) and the EM field stay off by default as in Ultimata; with Ultimata's quick options
  not ported, stress is only switched on by a save that has it (`stress_enable`).

### 13.4 Bugs found and fixed (Ultimata code unless noted)
| Problem | Found by | Fix |
|---|---|---|
| Browser tab crashed in ~3 of 4 runs with all new elements placed | browser test | root cause below (circuit use-after-free) |
| `Circuit` freed by `add_circuit` while `circuit_map` still pointed to it; RSPK's ChangeType then wrote into freed memory | ASan | destructor clears its `circuit_map` entries |
| ...which made every VOLT pixel of a non-circuit blob flood-fill the blob again each frame (game froze) | ASan stress run (hang) | per-pixel "recently failed" marker, retry every 20 frames |
| BALI picked `DEFAULT_CTYPES[N]` (inclusive RNG bound) | ASan | `N - 1` |
| WEB graphics read `parts[-1]` | UBSan | check before reading |
| Vehicle hull points rotated past the screen edge read `pmap` out of bounds | UBSan | treat as wall; `IsWallBlocking` bounds-checks |
| Moving-solid centre off screen indexed gravity/air/stasis maps out of bounds | ASan | clamp |
| Time dilation / density map read with off-screen coordinates | UBSan | read after the off-screen kill / `InBounds` |
| `std::fill(&a[0][0], &a[ROWS][0])` one-past-end row (7 places) | UBSan | explicit element counts |
| `FARADAY_CHANNELS` macro without parentheses | review | parenthesised |
| QLOG wrote WiFi with the old `[channel][1]` layout | review | Faraday-aware index |
| IRDM sparks created at `x + ry` | review | `x + rx` |
| Deco blend modes: `restrict_flt` result ignored, uninitialised targets | compiler warning | assign / initialise |
| HRSE colour `elements[ctype \|\| PT_DUST]` | compiler warning | ternary |
| Header guards `MANGET_H`, `FOMRAT_CIRCUIT_H` | compiler warning | fixed |
| One-way wall save data read past its end; rotation used a stale vector | review | bounds check; rotate per direction |
| CPTR default capacitance 0.1 became 0 when tmp3 became an int; divide by zero | review | default 1; guard |
| CLNE-GOL save hack rewrote old saves' custom rules; new Life rules used GOL IDs as old element IDs | review | removed; old ID -1 |
| Crash for one specific user name (`pip...ick`, an Ultimata joke) | review | removed |
| ALMP wrote `parts[-1]` when EMBR creation failed; ALUM probes off screen (newer Cracker) | review | checks |

### 13.5 Verification
- `wasm/build.sh`: builds (0 errors), powder.wasm 4.94 MB (was 4.19 MB). Native ASan+UBSan build
  (`-Db_sanitize=address,undefined`, LuaJIT) of the same tree, run headless (SDL dummy drivers) with an
  autorun script:
  - all 143 elements placed together, spread out and packed, 600-1500 frames, repeated: no ASan/UBSan reports;
  - each element alone in a 111x51 block next to METL+SPRK, WATR, FIRE, STKM and pressure, 40 frames each:
    no reports (the only UBSan line is a misaligned read in the official `FontReader.cpp`).
- Browser tests, Chromium headless: `tests/browser/added-elements.spec.mjs` (7 tests: every element present,
  enabled, in a shown menu, placeable, 8 s with all of them running; I-WALL; RSST+PHOT->RSSS, EXPL, BUTN click;
  stamp round trip with all 143 types and undo/redo with the new state; a VOLT circuit producing RSPK; a
  5600-pixel VOLT block keeps running (252 ticks in 4 s); portals) plus the 13 existing ones: 20/20 over HTTP, 18/18 from the
  offline ZIP opened as file://. Performance test unchanged: 53-54 ticks/s idle and with 28k particles.
- Crash probe (all elements, 20 s, repeated): 0/6 tab crashes after the fixes (most runs crashed before).

### 13.6 Limitations of the additions
- Ultimata's tools that need its UI (config tool, transform, text, ruler, PROP2, extra brushes and deco tools,
  EM-field / stress / time-dilation view toggles) are not included; the simulation code behind them is.
- Ultimata described itself as buggy; its circuit solver in particular was written for float `tmp3/tmp4`
  and runs on integers since TPT 97 (voltages and currents are whole numbers).
- Ultimata saves were not tested: their elements should load (saves map elements by identifier), but its
  walls 19-21 load as different walls here.

## 14. Speed and menus (after the element additions)

### 14.1 Where the time goes
Chromium CPU profile (wasm with `--profiling-funcs`) of a 72-82k particle water/sand/fire scene at 4x CPU
throttle: `Simulation::UpdateParticles` 37%, `do_move` 9%, `render_parts` 9%, `RecalcFreeParticles` 8%,
`eval_move` 8%, `BeforeSim` 4%. The TPT Ultimata hooks barely register (`StressField::ComputeStress` 0.2%).
The cost is the core particle engine, so the useful levers were the compiler settings; the Ultimata clean-ups
are kept because they remove work, not because they measurably speed things up.

### 14.2 Changes
- `density_map` (Ultimata, kept up to date every frame and on every create/kill) had no reader since its
  renderer fast path was not ported: removed.
- EM-field and stress hooks are checked at the call site; a new `anyTimeDilation` flag (set by every writer of
  `time_dilation`, recomputed by the 4-frame tick-down) skips the per-particle and per-air-cell time dilation
  checks and the tick-down loop while no cell is dilated.
- Build: `-msimd128` (meson.build) and link-time optimisation (`-Db_lto=true` in `wasm/build.sh`).

### 14.3 Measurements
`tests/browser/perf.spec.mjs` (PERF=1) times frames inside the game with the new `tpt_benchmark` export, so
browser scheduling is not in the number. Same machine, builds alternated, 7 rounds each, ms per frame
(simulation + particle render), median / best:

| Scene | before (O3) | + SIMD | + SIMD + LTO (shipped) |
|---|---|---|---|
| powder bands, 24k particles | 4.30 / 3.40 | 3.65 / 3.43 | 3.77 / 3.66 |
| water, sand and fire, 72k | 8.91 / 6.12 | 8.70 / 5.48 | 5.99 / 5.21 |
| powered electronics, 35k | 11.54 / 10.61 | 11.56 / 10.79 | 11.38 / 10.39 |

The container is noisy (single rounds vary by up to 30%); only the water/fire result is clearly outside it
(about a third less time per frame). powder.wasm grows from 4.95 MB to 5.21 MB (+5.4%). The whole-game tick
rate with throttling (`PERF_THROTTLES=4`) varied 18-31 ticks/s between identical runs and was not used to
decide anything.

### 14.4 Menus
Five menus split off the longest ones (Special had 54 entries, Solids 47, Electronics 45): Life and Nature,
Space and Gravity, Characters and Vehicles, Circuits, Metals (sections 18-22, after Cracker's hidden 16/17,
so raw numbers in Lua scripts keep their meaning; constants `elem.SC_ORGANIC` ... `elem.SC_METALS`). They sit
in a second column of menu buttons: `EXTRABARSIZE` makes the window 646 px wide; the classic column, quick
options, search and bottom-row buttons are pinned to their old x positions (`CLASSIC_W` in GameView.cpp),
because crackerk.lua's theme draws frames at fixed coordinates (it now frames the second column too).
`tpt.num_menus()` counts the classic column only, since manager.lua and tptmp.lua use it to place their side
buttons; manager.lua's button is placed at `sim.XRES+1` instead of `gfx.WIDTH-16`. Largest element menu
afterwards: Liquids, 35 (measured from the running game, which includes elements crackerk.lua moves).

The page has an Elements panel (button in the header; open by default on wide screens, remembered in
localStorage): every menu as a collapsible group, a search box over names, identifiers and descriptions,
click for the left tool and right-click for the right tool, Enter picks the first match. It reads the menus
from the running game (`tpt_element_list`), so Lua-made elements appear after a refresh, and selects through
a queued SDL user event (`tpt_select_tool`) handled in the game loop. Key events in the search box are
stopped before SDL's window listeners see them.

### 14.5 Verification
- Browser tests, Chromium headless: 24 tests over HTTP (new `categories.spec.mjs`: menu contents, side-bar
  hover positions, panel search/select/keyboard isolation/Lua elements/remembered state, 375 px layout without
  horizontal scrolling), 22 from the offline ZIP opened as file://; the PERF benchmark is skipped by default.

## 15. Heat pipes (PIPE and PPIP, from The Powder Toy 100)

Upstream TPT added heat pipes after the version this mod is based on; ported here.
- A PIPE or PPIP that has HEAC next to it while its pattern generates gets the flag `0x1` in `tmp`
  (`Simulation::PFLAG_CAN_CONDUCT`), flood-filled over the whole pipe (`Element_PPIP_flood_trigger`, now also
  for PIPE, with HEAC as trigger). Recipe: draw PIPE, wait for the BRCK border, replace a border brick with
  HEAC, open an end as usual.
- PIPE and PPIP have HeatConduct 251, but `Simulation::IsHeatInsulator` (as upstream: HeatConduct 0, HSWC
  while off, pipes without the flag) keeps ordinary pipes insulators. It replaces the separate HeatConduct/HSWC
  checks in the heat transfer code, PHOT conduction, HEAC, the air heat blocking (Air.cpp), C5, C6, VIBR,
  STKM, LIGH, LASR and DEST. LIGH, LASR and DEST thereby also stop heating HSWC that is off, as upstream.
- A heat pipe keeps its own temperature: a particle entering it, or moving on to the next heat pipe pixel,
  mixes with the pipe's temperature. Upstream weights by heat capacity; this version of the game has no
  per-element heat capacity, so the two count equally. Ordinary pipes carry the particle's temperature as before.
- Saves: the flag shares tmp's low byte with leftovers of the pre-93 PIPE format. Upstream clears that byte
  for saves older than version 100 and saves heat pipes as version 100. This game writes version 97, so it
  writes `heatPipes: true` into saves that contain heat pipes and clears the byte only in older saves without
  that marker (and always in the pre-93 conversions).
- Verified: `tests/browser/heat-pipe.spec.mjs` builds a 41-pixel pipe with HEAC and one without. Afterwards all
  41 pixels of the first are flagged and none of the second; heating the left 5 pixels to 1000 C for 3 s brings
  the far end of the heat pipe from 291 K to 951 K while the ordinary pipe stays at 273.15 K; a stamp round
  trip keeps both. Full suite 25/25 over HTTP; ASan+UBSan runs report nothing in changed code (C5's signed
  shifts and the STKM leg read are in unchanged original code).

## 16. Recording (page)

The header's **Record…** button records a video or a GIF of the game, or takes a PNG screenshot; options:
simulation area or whole window, 1x/2x, 5/10/20 s or until stopped (the button turns into a red Stop timer).
- The game canvas is WebGL, so it can only be read in the task that drew it: `tpt_set_frame_callback(1)`
  makes `blit()` call `Module.tptOnFrame()` after presenting, and the page copies the frame into a 2D canvas
  of the chosen area and size there (pixelated scaling). Off while not recording.
- Video: `MediaRecorder` on that canvas's `captureStream(60)`, MP4/H.264 where supported (Chromium has it),
  else WebM. GIF: gifenc 1.0.3 (MIT, `web/vendor/`, wrapped as a factory function) in a Worker built from a
  Blob, so it also works when the page is opened from disk; 20 frames per second, 256-colour palette per frame.
- Tests (`tests/browser/record.spec.mjs`): a 5 s 2x MP4 (365 KB, decodes at 1224x768, 299 frames copied), a
  5 s GIF (97 frames, 612x384, valid structure), a whole-window PNG (646x424), and a GIF stopped by hand after
  2 s (40 frames). Full suite 28/28.

## 17. TPT Ultimata's tools and switches

Ported from Ultimata (same TPT base, so nearly unchanged; files in `src/gui/game/`):
- **Tools menu:** TRFM (transform: select a rectangle, scale/rotate it), CNFG (click a particle for a proper
  settings dialog: WIFI/portal channels, CRAY/DRAY, detectors, FFGN, FRME, PSTN, TRBN, CLUD, LIFE, quantum…),
  TEXT (type text, placed as particles, several fonts), RULR (distance between two points), PRP2 (set several
  properties at once while drawing, `prop:value` per line with + - * / & ^ | operations).
- **Hollow brushes:** Shift+Tab switches between the solid brushes and hollow circle/square/triangle.
- **Field switches** in the second side-bar column, above the new menus: EM simulation, electric view,
  magnetic view, stress simulation, stress view, time-dilation view. Lua: `sim.emField([on])`,
  `sim.stressField([on])`; tool constants `sim.TOOL_SLOW`, `TOOL_FAST`, `TOOL_NORM`, `TOOL_ERODE`,
  `TOOL_DECO`, `TOOL_RSET`, `TOOL_AMBP`, `TOOL_AMBM` were missing and are added.
- Small changes: `Textbox::GetCursor*` getters (Ultimata's arrow-key change to every text box is not taken),
  the CNFG channel dialog checks the particle still exists, crackerk.lua frames the new buttons.
- Known limitation (Ultimata's own): its circuit solver writes currents into the integer `tmp4`, so currents
  under 1 A read as 0 and the electric field (made by RSPK from `tmp4`) only appears with strong currents.
  Measured: 1000 V across 14 RSTR pixels gives 0.071 A in the solver, 0 in the particles.
- Tests (`tests/browser/ultimata-tools.spec.mjs`, 8): tools listed in Tools; TEXT writes "HI" in DMND at the
  clicked spot; RULR draws a 200 px line and creates nothing; TRFM turns a 20x10 block into 9x20 (180 of 200
  pixels kept, Ultimata's nearest-pixel rotation; its "Auto-fill gaps" option fills them); CNFG sets WIFI to
  channel 5 (473.15 K); Shift+Tab draws a ring with an empty centre and back; EM and stress switches change the
  Lua state, the time-dilation view tints a SLOW field (14,785 pixels); PRP2 sets temp 500 and life 7 together.
  Full suite 36/36.

## 18. Challenge mode

50 challenges in 9 categories (list: `docs/CHALLENGES.md`), playable from the page (Challenges…) or in the game
(★ button at the bottom of the second side-bar column, a Lua window).
- **Game side (C++):** a challenge session. `Simulation::challenge` holds the ink budget, the ink used and locked
  rectangles; `Simulation::userAction` is set by `GameController` around the player's drawing, line, box, flood
  and tool actions, so only the player's particles count as ink (reactions don't) and locked rectangles refuse
  only the player (`UserMayChange`, checked in `CreatePartFlags`, `Tool` and `CreateWalls`). `GameModel` keeps
  the allowed tools: menus, favourites and the page's Elements panel only show those, `SetActiveTool` refuses
  others (page, Lua, keyboard), placing stamps/saves is refused, undo history is cleared, and the menu of the
  first allowed tool opens. The eraser and the sample tool always work. Lua: `challenge.begin{tools, ink,
  locked}`, `challenge.finish()`, `challenge.ink()`, `challenge.active()`, `challenge.notify(json)` (calls
  `Module.tptOnChallenge` on the page). The page runs Lua in the game loop with `tpt_lua_command`.
- **Challenges (Lua, built in):** `src/lua/luascripts/challenges.lua`, loaded always (even when the optional
  scripts are off). Each challenge is one table: scene setup, allowed tools, ink, time, a goal check run after
  every simulation frame (progress 0..1, or a failure reason), star thresholds, hints (each costs a star) and a
  **reference solution**. Stars are saved in `challenges-progress.json` in the game's data folder (IndexedDB in
  the browser). Solution runs (`challenges.command("solve <id>")`) never earn stars.
- **Every challenge was tuned by running its solution:** a native harness (ASan build, Lua autorun) played every
  solution and every do-nothing run; designs that didn't hold up were changed or dropped (an air-pressure
  "big bang" goal that explosions here never reach, a sponge goal the eraser could fake). Found on the way:
  plasma melts the wires it is meant to heat, glass passes lava heat on to a stickman's feet, stone is a powder,
  titanium melts below the furnace temperature first chosen, sorting dust from water needs a 5 s hold because
  dust falls faster.
- **Reliability:** repeated native runs turned out to be identical (same random seed every start), so they
  say nothing about luck. In the browser every run is different: a stress script ran every solution 6-8 times
  and every do-nothing case twice there, and each challenge that ever failed (Crater, Wildfire, Etching, Lava to
  stone, Desalination) got a wider margin: a stronger reference solution within the ink limit or a slightly
  easier goal.
- **Tests** (`tests/browser/challenges.spec.mjs`, 4): all 50 solutions win and all 50 do-nothing runs lose (the
  page steps the simulation with `tpt_benchmark`, about 2-3 minutes each); "First light" played by hand
  through the page (only BTRY/METL/PSCN plus eraser and sample offered, WATR refused from the page and PLSM
  from Lua, the locked LED survives the eraser, ink = particles drawn, win with stars, stars still there after a
  reload); ink budget stops a big brush at exactly 300, the locked flag survives, hint text, restart clears the
  scene and ink, the in-game window starts a challenge. They found two real bugs: the game crashed ("vector")
  when a tool was selected during a challenge, because `GameController::SetActiveTool` looked up the gravity
  wall by its position in the walls menu (now by identifier), and the challenge bar never hid (CSS `display`
  overrode `hidden`).
- **Page:** Challenges dialog (categories, stars, difficulty, tools, ink, Play), a bar above the game while one
  runs (progress, time, ink, Hint, Restart, Next challenge, Stop); the in-game HUD shows the same.

## 19. Fixes from newer official TPT, batch A (crashes and correctness)

Upstream (The Powder Toy, 98.0 to 100.1 and later master) cloned and its fix commits since January 2023 read
one by one; the ones whose code exists here were ported by hand (the code bases have diverged, so as small
equivalent edits, each marked with the upstream commit in a comment):
- **Simulation core:** NaN velocity no longer loops forever (51508113); a portal-captured particle is killed
  properly instead of only clearing its type (82ec6b27); every pmap/photons clear checks the entry is non-empty
  first (2eee738a); `create_part` checks the old position is inside the map (a5b12b71); swapped particles take
  the other's exact position, so piles no longer stack oddly near power-of-two positions (76dca483); gases lose
  a 0.25 px bias that pushed them down and right (d21a2293); `flood_water` checks the right span neighbour
  (9481bf05) and moves particles with `move()` (5fc8770e); placing a save partly outside the simulation no
  longer writes walls, pressure or signs out of bounds (a2056128); the air advection boundary read one cell too
  far (3b19f846) and its "far away" step only worked in one direction (2e27cbfd).
- **Elements:** PROT returns after killing itself (6433eb04); BOMB bounds-checks its outer ring (0d9031bb);
  ACID eats one particle fewer, as intended (b5872657); MERC clamps its temperature before dividing (d6f66f5c);
  BOYL stops after turning into water (48df5cda); EMP's sparking area is symmetric (32033af6); SOAP checks its
  links' indices (ce250e31) and, in loop edge mode only, measures bubbles across the edges (d8da9ecc,
  7f0bd154); SPRK(TESC) and SPNG cooling stay above 0 K (7623e04e); LITH respects the temperature limits
  (79f2bbca); FUSE's sparks land around it instead of always at one spot (ca6558bd); GLOW multiplies photons
  and NEUT makes Cherenkov photons in glass 1 in 30 / 1 in 10 times, not 29 in 30 / 9 in 10 (875f92b2); GLOW's
  colour uses the right 0 C constant (46730cfc).
- **Already fine or not applicable here:** DLAY, ETRD, VIBR heat (this code already had the checks); FIRE's
  missing returns (present); stickman instant death, many-headed stickmen, save size, gravity-wall and
  "infinite air heat" fixes (they patch upstream's newer code, which this version doesn't have).
- **Tests** (`tests/browser/upstream-fixes.spec.mjs`, 3): a 60x60 gas cloud in a centred wall box drifts
  0.4 px / 1.2 px in 10 s (the production build before this: 2.6 px right, 5.8 px down, so the test fails
  there); a DMND + PRTI + NEUT setup from the upstream report leaves pmap/photons consistent; NaN velocity and
  MERC at -1.5 K run without hanging. Honest note: the last two do not fail on the old build either (this older
  engine clamps temperatures and moves NaN particles differently), so they are regression checks only.
  All 50 challenges re-checked: ASan run 50/50 solutions win, no sanitizer reports in changed code; browser
  stress 3 solution + 1 do-nothing runs each, after widening Wildfire's firebreak (the unbiased fire spread
  further).

## 20. Physics from newer official TPT, batch B

- **Heat capacity** (upstream 74f6a129, 85ee427e, e0d14786, e7c708a0, df5d90cc): elements have a
  `HeatCapacity` (1.0 by default, BASE 1.5 as upstream; Lua `elem.property(id, "HeatCapacity", v)`).
  Neighbour heat exchange, air heat exchange, HEAC and heat pipes weight temperatures by it, and a pipe
  with something in it counts the capacity of both. With every capacity at 1 the exchange is the plain
  average it was before, so existing saves behave the same apart from BASE.
- **Vorticity confinement** (b77a1cba, 4d1364b8): an air setting that keeps swirls going. Off by default
  (0, the old behaviour; upstream now defaults to 0.1), `sim.vorticityCoeff([0..1])`, saved in saves as
  `vorticityCoeff` when on. Upstream's display mode and options box are not ported.
- **Caps:** ACEL keeps direction when capping velocity, FRAY and RPEL cap velocity (95b9d671, bfd1199b);
  DEST, LIGH, SING, THDR and WARP clamp the pressure they add (0c47112c); air temperature is clamped to the
  game's limits (feb3f9de).
- **Not ported:** upstream's rewritten ambient heat convection and its settings, ambient air pressure and
  velocity, gravity in saves: they sit on upstream's newer air and gravity code, which this version (with
  Ultimata's time dilation inside the air loop) doesn't share. Porting them means porting that code first.
- **Tests** (`upstream-fixes.spec.mjs`, now 5): a 1000 K METL block against a 300 K TTAN block settles at
  650 K / 650 K; with TTAN's capacity set to 3 at 475 K / 475 K, which is the energy balance
  (1000 + 3 x 300) / 4. The same air disturbance past a wall block leaves a total |curl| of 65 with
  confinement off and 97 with 0.5; a stamp opened as a save brings the setting back (0.3). All 50 challenges
  re-checked (ASan 50/50; browser 3 solution + 1 do-nothing runs each, all as expected).

## 21. Reactions from newer official TPT, batch C

- **New reactions** (upstream 2d7f5fa2): PROT accelerated into TUNG makes AMTR (elsewhere still SING);
  molten gold below -200 pressure turns into molten PTNM (1 in 20,000 per frame); molten SLCN touching
  molten SALT becomes molten LITH.
- **FOG and RIME absorb GAS** (56ede6ca): each soaks up to 10; RIME with more than 5 melts into ACID instead
  of water, and ACID/CAUS don't eat such acidic FOG/RIME. BCLN/PBCN no longer freeze FOG, so they can
  clone it (8ad965b1). CAUS's "life >= 50" is the same off-by-one as ACID's (fixed in batch A).
- **LN2 condenses on chemically strengthened GLAS** in very cold, pressurised air (7fcc3a2c).
- **STOR holds radiation particles** such as PHOT (68a8b055). **DRAY copies fighters** with their own
  fighter slot (858a0bce). **Pipes keep the deco of what they carry** (e2e25682), using pipe flag 0x2;
  saves with such pipes get the same "heatPipes" marker as heat pipes so the flag survives loading.
- **Not ported:** RIME/FOG remembering DSTW (needs upstream's CarriesTypeIn data), ETRD tmp/tmp2 distances
  (conflicts with this version's ETRD and HUD), TESC lightning deco (needs a renderer flag this version
  lacks), PROP_PHOTPASS (a refactor), PSTN tmp3 (Ultimata uses tmp3 here), SEED (Cracker has its own).
- **Tests** (`upstream-fixes.spec.mjs`, 6): molten SLCN/SALT checkerboard at 2500 K gives 12 LITH in 5 s;
  molten gold in a sealed wall box at -256 pressure gives 170 PTNM in 10 s; RIME ringed by cold GAS ends
  with 102 acidic RIME, melting into 93 ACID; STOR next to a PHOT holds it. On the production build (before
  this) the LITH check fails with 0, and the heat capacity test fails as the property doesn't exist.
  Challenges re-checked: ASan 50/50 solutions; browser 2 solution + 1 do-nothing runs each, all as expected.

## 22. Batches D and E (views, tools, Lua): what was taken

- **Taken:** binary values in PROP and PRP2 (`0b1011`, upstream ccb671bd, with the crash fix bff38ce6 done as
  a strict parser that rejects anything but 0/1 digits). Test: PRP2 with `life:0b1011` and
  `tmp:0b11111111` sets 11 and 255.
- **Not taken, and why:** the dynamic/variable heat display and the destructibility view (they extend upstream's
  rewritten renderer, which this mod replaced with Cracker's and Ultimata's own display modes); stamp search
  (upstream's stamp browser was redesigned); FPS/draw cap settings (the browser sets the frame rate here);
  `beforesimdraw`/`aftersimdraw` events (they need Lua drawing redirected into the simulation buffer; this
  version draws Lua graphics on the interface layer); Lua-defined tools, `MenuSort` and `!get` (they build on
  upstream's reworked Lua API, which this mod's scripts do not use). Each could be done on its own later.

## 23. Threads: a threaded build for cross-origin isolated pages

- **Phase 0, measured** (`perf.spec.mjs` gained a gravity scene; `tpt_benchmark` includes the gravity
  update): Newtonian gravity only costs anything when its field changes, i.e. with moving gravity sources
  (GRVT, eating black holes). Then it takes about 2-4 ms per frame on the main thread (scene of GRVT and NBHL:
  1.2 ms per frame without gravity, 3.5 ms with). Most other time is the particle loop, which TPT runs on one
  thread on every platform; rendering is 0.3-3 ms.
- **Phase 1, spike:** a small JSPI + pthreads program (a worker counting while the main thread sleeps
  through JSPI) works in Chromium on a cross-origin isolated page (counter 81k -> 444k over five 200 ms
  sleeps, thread joined) and fails without isolation, as expected (SharedArrayBuffer not allowed).
- **Phase 2, built:** `WASM_THREADS=1` builds a second sysroot with `-pthread` (Emscripten's `-mt` port
  variants for SDL2/libpng) and the game with `-Dweb_threads=true` (`-pthread`, a pool of 2 workers created
  up front, `TPT_WEB_THREADS`), into `build-wasm-mt/`; `dist/` carries it as `powder-mt.js`/`.wasm` next to
  the single-threaded build. Only the gravity thread runs for real; background tasks and search stay on the
  main thread (their file system access would cross threads). The site now sends COOP/COEP headers
  (`wasm/vercel.json`), the page picks `powder-mt.*` when `crossOriginIsolated` (and `?threads=0` forces the
  single-threaded build); without the headers or offline it falls back. The offline ZIP only has the
  single-threaded build. CI builds both and validates both binaries.
- **Tests** (`threads.spec.mjs`): over HTTP the page is isolated, downloads `powder-mt.wasm` and runs
  threaded; a dust particle 50 px from a block of black holes is pulled in and eaten in 2 s in both builds;
  with a changing gravity field, gravity adds 0.04 ms per frame to the main thread threaded and 2.3 ms
  single-threaded (`?threads=0`). With the COOP/COEP headers stripped from every response the page is not
  isolated, uses the single-threaded build and never downloads `powder-mt.*`.
- **Not done:** upstream's render thread (it needs upstream's renderer split); the gain would be the
  0.3-3 ms of rendering per frame.

## 24. Faster drawing (GPU rendering plan, stage 1)

- **Measured first** (profiling build, 100k-particle scene of water, sand and fire, render only, ms per
  frame): every display mode cost 2-3.7 ms except **fancy at 17.7 ms**. Inside fancy: the blur every liquid
  particle gets (37 blended pixels each, ~9 ms) and gravity lensing (~4 ms, even with gravity off). Fire glow
  cost up to 1.5 ms in scenes with sparks. In normal play the simulation costs several times more than drawing.
- **What changed** (`src/graphics/Renderer.cpp`), all drawing exactly what it drew before:
  - fire glow: each fire cell's 12x12 glow is clipped once instead of checking the screen bounds of every
    pixel, and rows with no fire in or next to them are skipped (the in-place blur is kept bit for bit);
  - gravity lensing: walks the picture row by row instead of column by column (it missed the cache on every
    pixel), with a short path where the field is zero;
  - blur, glow and blob: the pixels around a particle come from a precomputed list in the original order
    (blends don't commute), without bounds checks away from the left/top edges; the blend of blur and blob
    does the three colour channels at once with WebAssembly SIMD (a plain C++ version is used elsewhere).
- **Result** (same profiling build, same scene): fancy **17.7 -> 4.8 ms**, blur alone 11.3 -> 5.7 ms,
  blob 3.7 -> 3.0 ms, lensing ~4 -> under 1 ms; the other modes are unchanged within noise. Release build
  (`PERF=1`, `perf.spec.mjs` now also times every display mode): fancy 6.3 ms, the others 2.4-3.7 ms.
- **Same pixels, checked three ways:** a native harness ran the old and new fire code on 720 frames of random
  sparse fire (pixels and fire arrays identical); the old and new browser builds rendered 14 scenes (7 display
  modes, gravity on and off, particles touching the screen edges) with identical canvases, apart from the
  black-hole block with gravity on, which also differs between two runs of the old build; native debug builds
  (the plain C++ path) gave identical screenshots of the simulation area in all 14. New test
  `render.spec.mjs` hashes the game's own screenshots in 6 display modes; the hashes are the old build's.
- **Stage 2 (WebGL shaders) not done, on purpose:** drawing is now 2-6 ms per frame in a 100k-particle scene
  and well under 1.5 ms in typical ones, while the simulation takes 4-9 ms. Shaders would save little of
  the frame, add a second renderer to keep pixel-identical, and the CI machines render WebGL in software.
  They would be worth it for new looks (bloom, smooth scaling), not for speed.
- Full suite: 50 passed, 2 skipped (the PERF benchmarks).

## 25. Installable app, works offline from the website

- `web/manifest.webmanifest` + `web/icons/` (192, 512 and a maskable 512, rendered from the game's own
  `resources/icon_exe.svg` with Chromium by `wasm/make-icons.mjs`): browsers offer to install the site as an
  app (own window and icon). Chromium browsers show an **Install app** button in the page header.
- `web/sw.js`, a service worker: caches the page files when installed, and the game binary the page loaded
  (single-threaded or threaded, not both: about 6 MB instead of 12) once the game has started. One cache per
  build, named after the commit by `assemble-dist.sh`, so a cached page always runs its own binary. Cached
  responses keep the COOP/COEP headers, so offline the page is still cross-origin isolated and threaded.
- New deployment: its `sw.js` installs next to the running one; the page shows "A new version of the game
  is ready" with **Reload to update** / **Later** (the reload starts a new game, so it is never automatic).
  After the reload the old build's cache is deleted. Long sessions check for a new build every hour.
- Not active on `file://` (browsers don't allow it; the offline ZIP opened from disk is unchanged) or with
  `?sw=0`. The local launchers in the ZIP serve on localhost, where it works as on the website.
- Tests (`app.spec.mjs`, the only spec with service workers allowed): manifest and icons; after one visit
  the game starts with the network off, still isolated and threaded, and dust falls; a simulated new
  deployment (a private copy of `dist/` whose `sw.js` changes) shows the banner, the reload switches to the
  new build and only its cache remains. The `file://` copy still passes its tests.

## 26. "My saves" gallery

- The page's **Export saves…** button is now **My saves…**: every save and stamp in the browser's storage as
  a card with a thumbnail, name (without extension; full name in the tooltip), date and size, and **Open**,
  **Rename**, **Download**, **Delete** (asks first: Delete / Keep). Saves / Stamps tabs with counts, search
  by name, sort by newest, oldest, name (numbers in names sort as numbers) or size.
- Thumbnails are drawn by the game: new export `tpt_save_thumbnail(path, outPath, w, h)` loads the file as a
  `GameSave`, renders it with `SaveRenderer` and writes a PNG. Same settings as the game's own local save
  browser (`SaveButton.cpp`: decorations on, fire off). The fire pass draws the particles 15 more times;
  without it a busy full-screen save takes 48-93 ms instead of 121-148 ms, a small save 21-29 ms (most of
  that is a fixed cost). The page draws one thumbnail per task between game frames and caches them by
  path + modification time + size, so a long list never freezes the game: 20 busy saves take 1.2 s and the
  longest gap between animation frames is 50-67 ms (183 ms with fire).
- Stamps are not renamed: the game keeps its stamp list (`stamps/stamps.def`) as 10-character names, so a
  renamed stamp would vanish from the in-game stamp browser. Deleting a stamp goes through the new export
  `tpt_delete_stamp(name)` (`Client::DeleteStamp`, which also rewrites the list).
- Renames refuse a name that is taken, keep the extension and replace characters that are not allowed in
  file names. Changes persist through IDBFS `autoPersist`.
- Tests (`gallery.spec.mjs`): four saves made from game stamps, every thumbnail renders (and the RUBR one
  shows RUBR), the four sort orders, search and "Nothing matches.", rename with Enter, cancel with Escape
  (the dialog stays open), rename onto a taken name, delete with Keep then Delete, all of it still true
  after a reload, Open loads the save; the stamps tab (no Rename; a deleted stamp is gone from the files and
  from `stamps.def`); 20 busy thumbnails with the longest frame gap under 500 ms.
- `added-elements.spec.mjs` "portals still carry particles" was flaky: it waited 4 s of wall time, and the
  dust that came out of PRTO fell off the bottom of the screen, so the count depended on how many frames
  ran. A walled cup under PRTO now catches the dust and the test steps a fixed 240 frames with
  `tpt_benchmark`. Measured over 6 runs: 235-258 of 451 DUST in the cup at 120, 240, 480 and 720 frames
  alike; the test requires more than 150 (a broken portal gives about 0). Passed 5 of 5 with `--repeat-each 5`.

## 27. Faster simulation (N3), with results proven unchanged

Rule for this section: every change must leave the simulation bit-for-bit the same.

- **How "the same" is proven.** New export `tpt_rng_seed(seed)` seeds both random number generators and
  resets the counters that otherwise depend on how long the page has been open: the sand colour cycle (it
  advances on every drawn frame, even paused, and tints some created particles), the timer (time dilation
  skips frames by it) and the tick count. New tool `docs/handoff/tools/samecheck.mjs` runs scenes in two
  builds (seeded, stepped with `tpt_benchmark`) and compares every particle property and the air grids at
  1, 30, 120 and 400 frames. Scenes: electronics; 28 rows of conductors (every element SPRK treats
  specially); water, sand, wood, dust, fire and plasma in a walled box; two time dilation fields with
  plasma and gas; Newtonian gravity in all four gravity modes. 32 checkpoints. The tool caught two
  sources of run-to-run differences before any comparison counted (sand colour, timer); with both reset,
  the old build matches itself in two separate browsers, and the new build matches the old one at all 32.
  The compiler uses `-ffast-math`, so "same order of operations" is not taken as proof; only this is.
- **Where the time went** (temporary per-section timers in a profiling build): `BeforeSim` costs 0.85-1.3
  ms every frame, of which the air update is 0.63-0.84 ms whatever is on screen, and almost all of that is
  its main per-cell pass. In the electronics scene the unnamed hotspot (`update(...)_6152` in the
  handoff, `_5676` in this build) is SPRK's update (identified by disassembling the profiling build: the
  only update that calls `flood_prop`, `parts_avg` and inserts into a `std::set`).
- **SPRK** (`SPRK.cpp`): `parts_avg` (the insulation lookup between a spark and a neighbour) is computed
  only where it is read; neighbours that can't be sparked (life not 0, or the spark too old: everything
  after the first switch only acts on those) skip the remaining checks; for spark neighbours, the two
  combinations that do anything are checked before the lookup; the conductor and distance checks come
  before it. None of the skipped code has side effects or draws random numbers.
- **Air** (`Air.cpp`): the per-cell body of the main pass is a lambda; with no time dilation anywhere it
  runs in a plain loop (the old `goto` loop for time dilation stopped the compiler from optimising the
  common case), with time dilation the old repeat logic runs as a `do`/`while`. A first attempt (a
  branch-free 3x3 blur for interior cells) made no difference and was taken out.
- **Gravity** (`Simulation.cpp`): `UpdateParticles` computed each particle's gravity and then called
  `GetGravityField`, which sets both components in every mode; the first copy was dead work.
- **Results** (single-threaded release builds, same machine, alternating old/new): with a 200-frame window
  after 30 warm-up frames, median of 7: empty screen 0.78 -> 0.69 ms per simulated frame (-11%),
  electronics 9.22 -> 7.57 (-18%), 28 conductor rows 9.10 -> 7.68 (-16%), water/sand/fire 13.53 -> 12.99
  (-4%). `perf.spec.mjs` (PERF=1), 5 runs each, medians (`artifacts/browser/perf-n3.json`): electronics
  15.68 -> 14.32 ms (-9%, every new run faster than every old one), liquids and fire 12.85 -> 11.84 (-8%,
  runs overlap), powder bands and powder bands with gravity within noise. The drawing times in the same
  runs (code not touched) moved by up to 11%, which is the noise on this machine.
- **Not done, and why.** In water, sand and powder scenes two thirds of the time is in
  `UpdateParticles` itself (heat transfer, state changes, movement) and 16% in `eval_move`/`try_move`:
  TPT's core loop. Making it much faster needs restructuring whose equivalence is hard to prove (it draws
  random numbers in many places, so even reordering checks can change results). `RecalcFreeParticles`
  costs about 0.1 ms on an empty screen (three full-screen clears) plus about 15 ns per particle; nothing
  found there was worth the risk. The expected "15-30% faster in heavy scenes" holds for circuits, not
  for liquids and powders.

## 28. Speed and drawing caps in the Simulation options (N4)

- Two new rows in the game's own Simulation options (`OptionsView`/`OptionsModel`/`OptionsController`):
  **Simulation Speed Cap** (30 / 60 / 120 / 240 / Unlimited ticks per second; hint: "60 is normal speed;
  above it everything moves faster") and **Drawing Cap** (every tick / 30 / 60 / 120 / 144 frames per
  second; hint: "Drawing less often leaves more time for the simulation"). They set the engine's existing
  limits (`ui::Engine::FpsLimit`, where 2 or less means none, and `SetDrawingFrequencyLimit`, where 0 means
  every tick), so `tpt.setfpscap()` / `tpt.setdrawcap()` and the mod's own FPS button stay in step: the
  dialog shows whatever is set, and a value a script set that isn't a choice shows as an extra one. Saved as
  the preferences `SimulationSpeedCap` (default 60) and `DrawingCap` (default 0) and applied at start.
- **What actually happened in the browser, measured first** (headless Chromium, empty screen, ticks counted
  with `event.aftersim`; `event.tick` only runs on drawn frames, `GameView::DoDraw` calls the controller's
  Tick): the speed cap did almost nothing. Unlimited gave 60 ticks/s when drawing every tick, 126 with
  drawing capped at 30; caps of 120 and 240 gave about 60. The game yields to the browser once per tick
  with `SDL_Delay(0)`, which resumes from a timer, and browsers make back-to-back timers wait at least 4 ms.
- **Fix** (`PowderToySDL.cpp`): with no cap the loop yields with `web_yield()`, an `EM_ASYNC_JS` that
  resumes on a `MessageChannel` message (no minimum wait); with a cap above about 83 (frame shorter than
  12 ms) it sleeps on a timer while more than 6 ms are left and yields until the frame's start time after
  that. Caps up to 83, including the default 60, wait exactly as before (yielding in a loop keeps the CPU
  busy, and the timer was accurate enough there).

  | Speed cap, drawing cap | Before | After (ticks/s, drawn/s) |
  |---|---|---|
  | 60, every tick (default) | 60, 60 | 59, 60 |
  | 120, every tick | 64, 64 | 98, 97 |
  | none, every tick | 60, 61 | 143, 144 |
  | none, 60 | 96, 50 | 322, 56 |
  | none, 30 | 126, 27 | 485, 29 |
  | 240, 60 | 92, 49 | 213, 50 |

  With a full screen of water nothing changes (about 20 ticks/s whatever the caps): there the simulation
  itself is the limit. Headless Chromium draws WebGL in software, so every drawn frame costs CPU here; a
  real GPU leaves more time for ticks.
- Tests: `fps.spec.mjs` sets both caps through the dialog (by clicking the dropdowns), checks
  `tpt.setfpscap()`/`tpt.setdrawcap()`, measures ticks and drawn frames per second (default 58/58;
  unlimited with drawing at 30: 438 ticks/s, 28 drawn; back to 60: 58), checks both are kept after a reload,
  and that a script's value (75) shows in the dialog. Rates are read with `tpt_lua_command`, not the console:
  while the console window is open the simulation doesn't step.
- `helpers.saveScreenshot` waits for two drawn frames before capturing and retries once on Chromium's
  "Unable to capture screenshot", which failed one CI run of PR #11 right after a page showed its failure
  message (not reproduced in 120 local runs, 60 of them with the CPU fully loaded).

## 29. Sound effects (N5), off by default

- **Sound: off** / **Sound: on** button in the page header, with a volume slider next to it while sound is on.
  Both are kept in the browser (`localStorage` key `tptSound`). The AudioContext is only created by a click
  on the button, or, when sound was left on, at the first click or key press on the page (browsers don't
  let pages start audio on their own).
- **Where the sounds come from.** The simulation counts the particles of each type that appear (created, or
  changed into) and vanish (killed, or changed away) in `create_part`, `part_change_type` and `kill_part`:
  one counter increment each, read by nothing in the simulation. New export `tpt_sound_events()` sums them
  into five kinds and resets them: sparks (new SPRK), fire (new FIRE, PLSM, CFLM, BFLM, DFLM), explosions
  (new EMBR, the sparks BOMB, TNT, fireworks and friends throw), steam (new WTRV: water boiling on something
  hot) and acid (ACID used up dissolving things, new CAUS), as text ("3 0 12 0 0"; the module exports no
  heap views).
- **The sounds** are synthesised with WebAudio from a second of white noise and two oscillators, no sound
  files: a crackle (high-passed noise click and a short square blip), a whoosh (low-passed noise swell), a
  boom (low-passed noise with a falling sine thump), a hiss (band-passed noise) and bubbles (three short
  rising sine blips). Every 50 ms the page reads the counts and plays at most one sound of each kind, with a
  minimum gap per kind (60-250 ms), louder for more particles (1 particle is quiet, 1000 or more is full
  volume, on a log scale).
- **The simulation is unchanged:** `samecheck.mjs`, the N4 build vs this one, all 32 checkpoints identical.
- **Tests** (`sound.spec.mjs`): off by default and no AudioContext at all, even while a scene with every kind
  runs; the button turns it on and the context runs; a scene with a battery on a wire, burning wood, a bomb,
  water on lava and acid on wood brings events of all five kinds and plays each (one run: 3800 spark
  particles heard and 49 spark sounds played, fire 2625/22, explosions 231/1, steam 452/14, acid 572/16);
  each kind rendered offline (`sound.preview`, an OfflineAudioContext) has a waveform that isn't silent
  (peaks: spark 0.27, fire 0.06, explosion 0.76, steam 0.13, acid 0.09); the volume slider sets the gain;
  turned off, the context is suspended and nothing more plays; after a reload the choice and the volume are
  kept and the audio starts at the first key press. Full suite: 58 passed, 2 skipped.

## 30. Rewind the last 30 seconds (N6)

- **Rewind** button in the page header opens a bar under it: a slider (left is the past), the time shown
  ("−10.0 s" or "now"), **Resume from here**, **Back to now**, **Close**, and "Keep the last 30 seconds" (on
  by default, kept in the browser as `tptRewind`) with how much is kept ("24.5 s kept, 112 MB").
  **Shift+Backspace** opens it and goes back about a second; Backspace alone stays with the game's text boxes
  (the game and the mod script don't use Backspace otherwise).
- **How** (`src/simulation/Rewind.{h,cpp}`, `RewindBuffer`): after every simulated frame (new
  `Simulation::afterSimHook`, called at the end of `AfterSim`, so frames stepped by `tpt_benchmark` count
  too) a snapshot every 30 frames (`Simulation::CreateSnapshot`, the one undo uses: particles, air, ambient
  heat, gravity, walls, fans, Ultimata's fields, portals, wireless, stickmen, signs). The newest is kept
  whole, older ones as `SnapshotDelta`s to the next newer one; going k back applies k deltas (20 deltas,
  10 seconds, took 88 ms in a busy scene). At most 61 snapshots (30 s) and a memory cap: 150 MB, or 60 MB
  on devices that report 4 GB of memory or less (`navigator.deviceMemory`); the oldest go first. New
  `SnapshotDelta::Bytes()` estimates a delta's memory for the cap.
- Moving the slider pauses the game and restores that snapshot (`Simulation::Restore`, as undo does). Before
  the first step back, the present is captured if the simulation moved since the newest snapshot, so
  "Back to now" loses nothing. When the game goes on from a snapshot in the past (Resume, or unpausing in
  the game), everything newer is dropped.
- Exports: `tpt_rewind_setup(on, intervalFrames, maxEntries, capMB)`, `tpt_rewind_info()` ("snapshots bytes
  view interval"), `tpt_rewind_show(stepsBack)`, `tpt_rewind_resume()`.
- **Cost**: water, sand, fire and plasma (about 65,000 particles) plus wires, 600 frames each way: rewind
  off 36.2 / 30.7 ms per frame, on 33.3 / 29.6: no difference beyond the scene's own noise. Memory there:
  about 3 MB per snapshot, so the 150 MB cap kept about 25 s of that scene; lighter scenes keep the full 30 s.
- **Tests** (`rewind.spec.mjs`): water, sand, wood, dust, fire, plasma and powered wires; after 900 frames the
  whole state (every particle property and the air, `helpers.particleStateLua`) is recorded, 600 frames
  later the slider goes back 20 snapshots ("−10.0 s"): the game is paused and the state is exactly the one
  recorded; further back and forward again: still exact; the newest snapshot is exactly frame 1500; Back to
  now unpauses; Resume from a moment in the past drops the newer snapshots; Shift+Backspace opens the bar at
  "−1.0 s"; turned off, nothing is kept, and the choice survives a reload. That scene kept 50 snapshots in
  112 MB (within the cap). Full suite: 59 passed, 2 skipped.

## 31. Phone and tablet controls (N7)

- **Drawing already worked**: SDL turns touches into mouse input (checked on an emulated Pixel 7: a tap drew
  69 particles, a drag about 2,400), so no translation layer was needed.
- **Touch bar** (`#touch-bar`, shown when the main pointer is coarse, or with `?touch=1`; `?touch=0` hides
  it): Pause (`tpt.set_pause`), Eraser (left tool `DEFAULT_PT_NONE`, pressed again goes back to the tool
  before), Brush − / Brush + (`tpt.brushx`/`brushy`, ×0.75 / ×1.33), Undo (new export `tpt_undo()`,
  `GameController::HistoryRestore` as Ctrl+Z), Elements (opens the element browser) and, when zoomed, Reset
  zoom. Buttons at least 40 px tall.
- **Pinch zoom and two-finger pan**: a CSS transform on the canvas (`translate` + `scale` up to 4×, the
  point under the fingers stays under them, the game can't be moved out of view). Emscripten's SDL maps a
  touch through the canvas's on-screen rectangle, which includes the transform, so touches still land where
  the finger is. To keep a two-finger gesture from drawing, a capture listener on `#game` holds back the
  first touch for 70 ms: a second finger within that time makes it a gesture the game never sees; otherwise
  the held touch (or, if the finger moves first, at once) is passed on unchanged as a new `TouchEvent`. A
  second finger that comes later ends the first finger's stroke where it is. `#canvas` has
  `touch-action: none`, so the browser doesn't scroll or zoom the page instead.
- **Tests** (`touch.spec.mjs`, emulated Pixel 7, CDP touch events for several fingers): one finger draws; a
  pinch zooms in (to 4×) and draws nothing; two fingers moving together move the view and draw nothing;
  zoomed in, a one-pixel tap creates its particle exactly under the finger ((258, 190), as computed from the
  transformed canvas); Reset zoom; Brush + / Brush −; Pause twice; a stroke then Undo; the Eraser selects
  `DEFAULT_PT_NONE` and gives the previous tool back; Elements opens the element browser. New helper
  `helpers.loopLua`. Full suite: 60 passed, 2 skipped.

## 32. Two test fixes found by CI on the rewind PR

- **Clicks aimed half a pixel off.** `helpers.gamePoint` aimed at the centre of a game pixel. Emscripten
  measures the mouse in whole CSS pixels from the canvas edge rounded down (`clientX - (rect.left | 0)`),
  and on CI's fonts the canvas starts at 73.797 px, so clicks landed in the next pixel down: the CNFG test
  clicked beside its WIFI particle on both runs. Reproduced locally by shifting the page so the canvas starts
  at 67.797 px (fails; at .75 it passes). `gamePoint` now aims at a whole CSS pixel measured the same way and
  checks it maps to the wanted game pixel; every shift tried passes, full suite 60 passed.
- **"Hotter than the sun" reference solution fizzled** 5 times in 100 seeds (once on CI): plutonium only
  reaches MAX_TEMP when a neutron hits it under pressure, which comes from deuterium reacting, and the open
  tank lost it. Packed in deuterium with the neutrons on top it won 500 of 500 seeds (760 ink, budget 800).

## 33. Deep undo (Ctrl+Z back to the first pixel)

- **Before**: 5 undo steps by default (`Simulation.UndoHistoryLimit`, capped at 200 for memory), no setting
  for it in the game.
- **Now**: the history is limited by memory instead: `GameModel` adds up each step's size
  (`SnapshotDelta::Bytes`, and `Snapshot::Bytes`, moved there from the rewind buffer) and drops the oldest
  steps while it holds more than the cap. The page sets the cap at start with the new export
  `tpt_undo_setup(capMB, maxSteps)`: 100 MB, or 40 MB when `navigator.deviceMemory` ≤ 4. The step limit's
  default is now 10,000 (pref still honoured, cap 100,000). `tpt_undo_info()` returns
  "count position bytes capBytes". Ctrl+Y redoes forward through all of it as before.
- **How far back**: the steps are differences, so it depends on what changed between two clicks. 60 dust
  clicks on a paused screen took 0.9 MB (more than 6,000 such steps fit); with a whole screen of water moving,
  each step is about 3 MB, so about 30 steps fit in 100 MB.
- **Cost** (Orlando's limit: no more than 5% slower in the worst case, or keep it very finite). Nothing in
  the history runs per frame, and a click does the same work at any depth (copy the scene, store what
  changed); only the number of steps kept differs. Measured:
  - simulation time, heaviest scene (≈160,000 particles of water and dust, 78 ms a frame), the same scene
    reloaded and seeded before each of 10 rounds: median 78.4 ms with a full 96 MB history (41 steps),
    79.5 ms with it emptied: −1.5%, noise.
  - old 5-step history vs deep, 40 clicks into a running scene: frame gaps while clicking 95th percentile
    83 → 67 ms (water) and 33 → 33 ms (dust); Ctrl+Z 18 → 15 ms and 12 → 12 ms a step.
- **Tests** (`undo.spec.mjs`): 60 dust clicks; Ctrl+Z 60 times leaves no particles; Ctrl+Y 10 times brings
  some back, the rest brings back exactly the drawn state (hash of every particle property and the air);
  with a 4 MB cap and a screen of moving water, 20 clicks keep the history under the cap by dropping the
  oldest steps, and Ctrl+Z still goes back one step.

## 34. Tilt to pour (N9)

- **Asked for** by Orlando on 26 Oct, from the ideas list. The engine already had a custom gravity mode
  (`gravityMode` 3, `customGravityX/Y`, 1 = normal gravity's strength).
- **New exports**: `tpt_tilt(on, gx, gy)` switches to custom gravity pointing (gx, gy) and remembers the
  gravity mode and custom values it had; `on = 0` puts them back. `tpt_shake(strength)` gives every
  particle that isn't a solid a random push of up to `strength` in x and y (returns how many).
- **Page**: a Tilt button on the touch bar (touch screens with `DeviceOrientationEvent`). The fall direction
  in the device's axes is (sin γ cos β, −sin β) for the W3C Z-X'-Y'' angles (β front-back, γ left-right),
  rotated by `screen.orientation.angle` into screen axes, y flipped for the game: as strong as normal gravity
  when the device stands upright, nothing when it lies flat. Readings are smoothed (30% of the way per
  reading). A shake is `devicemotion` acceleration (without gravity) of 15 m/s² or more, at most every
  400 ms, pushing with strength min(6, a/5). Turning Tilt on asks for the motion sensors where the browser
  asks first (iOS, and Chromium too: without the grant `requestPermission` says "denied"; the button then
  says "No sensor access" for 3 s), and locks the screen's rotation where the browser allows it.
- **Physics note**: tilted gently towards a corner the sand stayed put: a floor at 41° to gravity is a slope
  gentler than sand's heap, as with real sand. A fresh heap tilted ±41° moved +107 / −109 px; tipped well
  over (β 20°, γ ±70°) heaped sand pours across the box both ways.
- **Tests** (`tilt.spec.mjs`, emulated Pixel 7 with the sensors allowed): the direction from the angles
  (upright, flat, leaning right, sideways with the screen turned and not turned); with the button on, the
  game's gravity is custom and follows the readings; a heap of sand in a closed box pours right (mean x
  300 → 470) then left (→ 301); flat gives no pull; a gentle movement isn't a shake, a hard one is (total
  speed 1,193 → 23,211); off restores gravity mode 0.

## 35. World size: small worlds with big pixels, and big worlds (N10)

- **Asked for** by Orlando on 26 Oct: big worlds, "but also a way to make small worlds cuz constantly living
  in the zoom function is unbearable".
- **The problem**: the world's size was fixed when the game was compiled. `XRES` × `YRES` (612 × 384) were
  constants, and dozens of arrays were declared with them: the particle maps, the air and heat grids, walls,
  fans, gravity, fire, stasis, stress, magnetism, the particle array itself.
- **Engine changes**:
  - `XRES` and `YRES` are now numbers set once at start (`tptXRES`, `tptYRES` in `src/WorldSize.cpp`) from the
    game's new start argument `world:WIDTHxHEIGHTxSCALE`. `XRES_MAX` × `YRES_MAX` (1224 × 768) size the few
    small buffers that stay fixed.
  - `WorldGrid<T>` (owns a width × height block, used as `grid[y][x]`) and `GridView<T>` (a view of one, for
    functions and element updates; `UPDATE_FUNC_ARGS` now takes `GridView<int> pmap`) replace the fixed 2-D
    arrays. `src/simulation/WorldGrid.h`. Simulation, Air, Gravity, the renderer's fire, stasis, stress and
    magnetic maps are allocated at the world's size when the simulation is made.
  - Every `memset`/`memcpy` with `sizeof(array)` was found and changed to `.Clear()` / `.CopyFrom()`: with a
    pointer instead of an array, `sizeof` would have silently cleared 4 bytes.
  - Big arrays on the stack (circuit search, framework, gravity check map) moved to the heap.
  - **Pixel size** (`SIMSCALE`, 1 to 4): the simulation is drawn at 1× and `Renderer::ScaleToScreen` enlarges it
    in place (starting from the bottom-right corner, so it never overwrites pixels it still has to read). It
    runs after screenshots and recordings take their frame, so those stay at simulation size. The window is
    `SCREENW` × `SCREENH` (the world times the pixel size) plus the bars. The GUI lays out with the screen
    sizes, and the simulation uses the world's.
  - **Mouse**: `GameController` divides by the pixel size first, so the zoom window, signs and every tool get
    simulation pixels. The ruler, transform, text and sign tools, and CNFG's previews (CRAY, DRAY, FFGN, PSTN,
    detectors, force), draw their overlays at screen size (`config_tool/util.h`: `sim_point`, `sim_length`).
  - **The mod's Lua UI**: crackerk.lua's side bar boxes, bottom bar, top bar, Cr-Menu, message box and filters
    follow `graphics.WIDTH` / `HEIGHT`. manager.lua's button does too. PLNE's limits use `sim.XRES` / `YRES`.
  - **Saves**: both save readers (current and the old PSv format) refused any save bigger than the current
    world. They now take saves up to the biggest world and keep all their particles. `Simulation::Load`
    places what fits and drops the rest, as it already did for a stamp hanging over an edge.
- **The rules** (the same in the game and on the page): whole cells of 4 pixels, width 64 to 1224, height 64
  to 768, pixels 1× to 4×, and at least 612 × 384 on screen so the menus fit beside and below. Anything else
  gives the classic world (the game prints "unusable world size").
- **Page**: a **World size…** button opens a dialog with these sizes:

  | Size | World | Pixels | On screen |
  |---|---|---|---|
  | Tiny | 156 × 96 | 4× | 624 × 384 |
  | Small | 204 × 128 | 3× | 612 × 384 |
  | Medium | 308 × 192 | 2× | 616 × 384 |
  | Classic | 612 × 384 | 1× | 612 × 384 |
  | Large | 916 × 576 | 1× | 916 × 576 |
  | Huge | 1224 × 768 | 1× | 1224 × 768 |

  There is also **Custom** (width, height and pixel size, checked as you type). The choice is kept in the
  browser (`localStorage` `tptWorld`); `?world=WxHxS` in the address sets it for one visit.
  - Changing size restarts the game: the page reloads.
  - With "Bring the current world along" (on by default), the world is saved as a stamp first
    (`world-carry.stm` in the game's folder, not in the stamps list). After the restart it is placed centred,
    cut off where it doesn't fit.
  - Challenges need the classic world: the button is greyed out, and `challenges.start` says so.
- **Classic is unchanged**: `samecheck.mjs` against the build from before this change (single-threaded,
  seeded, 8 scenes × 4 frame counts) gives ALL SAME at all 32 checkpoints. Speed at classic size is within
  noise (heaviest scene +1.2%, electronics −0.7%).
- **Measured** (`world.spec.mjs`, `artifacts/browser/world.json`):
  - Clicks with a 1-pixel brush land on the simulation pixel under the mouse (three points each) at 2×, 3×,
    4×, Large and Huge.
  - A 10 × 10 block covers exactly its 10s × 10s square on screen (100% inside, 0% beside).
  - The menus and the pause button are where the moved bars put them.
  - Sand falls to the new floor (y 571 in Large, 763 in Huge).
  - A frame with the lower half of the world full of water (solid edges, so none drains away; threaded build,
    median of 5 runs of 60 frames):

    | World | Particles | ms per frame |
    |---|---|---|
    | Medium 308 × 192 | 27,600 | 6.7 |
    | Classic 612 × 384 | 113,552 | 28.5 |
    | Large 916 × 576 | 257,872 | 70.2 |
    | Huge 1224 × 768 | 462,080 | 129.3 |

    The cost follows the particle count (about 0.25 µs per particle per frame). A full Huge world runs at
    about 8 frames a second on this machine; turbo mode (N11) is meant for that.
  - Memory: the particle array is `NPART` × 56 bytes, 13 MB at Classic and 53 MB at Huge. Undo steps are
    bigger in a full big world, so the 100 MB undo history holds fewer of them.
- **Known limits**:
  - The debug overlays (`src/debug/`, turned on with `tpt.setdebug`) draw in simulation pixels on the
    enlarged screen, so in a small world they sit squeezed into the top-left part of it.
  - The online save preview window is unchanged (it is unavailable in this build anyway).
  - A save from a bigger world opened in a smaller one keeps the top-left part that fits (only the
    carry-over centres it); its thumbnail shows the same part.
- **Tests**: `world.spec.mjs`, 7 tests: three small sizes (sizes, clicks, drawing scale, bars, menus); Large
  and Huge (the same, plus sand reaching the new floor and the cost of a frame); the dialog (a size the game
  would refuse is refused; Classic → Medium carries a block to (148, 84), reload keeps the size, back to
  Classic carries it to (300, 180)); and an address asking for a refused size gives the classic world on
  both sides. Full suite on this build: 71 passed, 2 skipped (the two opt-in performance tests).

## 36. Turbo mode: the particle update on every core (N11)

- **Asked for** by Orlando on 26 Oct (from the ideas list: "the simulation on every CPU core"). Off by default;
  the page's **Turbo** button turns it on. Classic Powder Toy updates particles one after another, in index
  order; turbo mode updates parts of the world at the same time, so things move a little differently (not
  wrongly). With turbo off nothing changed: `samecheck.mjs` against the world-size build gives ALL SAME at
  all 32 checkpoints.
- **How** (`src/simulation/Turbo.h`, `Turbo.cpp`):
  - The world is cut into square tiles, coloured 3 × 3. In each of 9 phases the tiles of one colour are
    updated at the same time; two tiles of the same colour have two whole tiles between them.
  - A tile is bigger than what one particle update can reach, so no two threads touch the same particle,
    pixel or air cell. The reach is the move (at most 8 pixels; longer moves are put off and made afterwards)
    plus the liquid search (30 sideways, then 30 down). That gives 44-pixel tiles with normal gravity and
    72 with a custom pull; without liquids, 20.
  - Only particles of elements on a read-and-checked list are updated in parallel (`turboAllowed`): powders,
    liquids, gases and solids without an update function, the water family, fire, plasma, lava, ice, snow,
    wood, coal, plant, CO2, noble gas. Each one's update was read for how far it reaches and what it turns
    things into.
  - "Special" elements are never changed in parallel: anything with a type-change or create-allowed
    callback, vehicles, stick figures, fighters, moving solids, ION, anything with a Lua callback. A tile only
    runs in parallel if no special particle (and no detector wall, whose flood fill spreads) is within reach.
  - Everything else, and any particle that drifted out of its tile before its turn, is updated afterwards on
    one thread, in index order.
  - Shared state goes through helpers that keep it per thread and add it up afterwards: the free particle list
    (each tile gets its own free slots), element counts, the sound counters, the highest particle index. Each
    tile has its own random number generator (`RNG::Ref()` returns it while set on the thread).
  - Nothing therefore depends on how many threads there are or which does what. The result is the same on
    1 thread as on 4, every run.
- **Kept on one thread**:
  - The whole frame, while the electromagnetic or stress fields or water equalisation are on, and under
    5,000 particles.
  - Liquids, under Newtonian or radial gravity (their search can bend far).
  - Particles in a faster time field (they update several times a frame).
  - Tiles near the edges when edges loop.
  - `create_gain_photon` and `create_cherenkov_photon` (only energy particles reach them).
- **The loop**: `UpdateParticles`' particle loop became `UpdateParticleLoop<Mode>` (Mode 0 is the old loop,
  unchanged). Mode 1 runs a tile's list, Mode 2 makes the moves that were put off, Mode 3 runs whatever is
  left in index order.
- **Measured** (threaded build, this 4-core machine; ms per simulated frame, median of 5 runs):

  | Scene | Off | Turbo, 4 cores | Faster |
  |---|---|---|---|
  | Classic, lower half water | 30.5 | 14.8 | 2.1× |
  | Classic, lower half sand and dust | 20.1 | 12.3 | 1.6× |
  | Large 916 × 576, sand and water (`turbo.spec.mjs`) | 74.4 | 28.9 | 2.6× |
  | Huge 1224 × 768, lower half water | 110.2 | 58.9 | 1.9× |
  | Huge, sand and dust | 101.1 | 60.2 | 1.7× |

  The parallel part itself runs about 3.4× faster on 4 cores. What doesn't scale yet is the work before the
  particle loop, still on one thread: at Huge, 13.6 ms rebuilding the particle maps (`RecalcFreeParticles`)
  and 5.1 ms of air. That is the next thing to parallelise.
- **Exports**: `tpt_turbo(threads)` (0 = off, -1 = read) and `tpt_turbo_info()` (frames, tiles, parallel tiles,
  particles in parallel and on one thread, moves put off, special particles changed in parallel (must stay
  0), ms preparing / in parallel / afterwards). `tpt_benchmark_split(k)`: the last benchmark's BeforeSim,
  UpdateParticles and AfterSim times. `samecheck.mjs` takes `?turbo=N` and `threads=1` in an address.
- **Page**: **Turbo** button (threaded build only; "Turbo: unavailable" in the single-threaded one), using
  `navigator.hardwareConcurrency` threads (2 to 8), kept in the browser (`tptTurbo`).
- **Tests** (`turbo.spec.mjs`, 4 tests):
  - Six scenes (pond; fire with wood, coal, plants, ice, snow, CO2, lava and plasma; a mix with SOAP, sparks,
    a detector wall, a time field, photons and a stick figure; custom gravity; no gravity; looping edges).
    Each gives the same state hash on 1 thread and on 4, twice, with no special particle changed in parallel.
    The moves put off and the one-thread pass are both exercised.
  - A closed box of 257,872 particles keeps every particle, and turbo is faster (asserted with 4+ cores).
  - The button turns turbo on and off, shows the cores, and is kept after reload.
  - The single-threaded build has no turbo.

## 37. Effects: glow, heat haze, shockwaves and night lighting (N12)

- **Asked for** by Orlando on 26 Oct: "gpu eye candy and the various things that go along with it". Off by
  default; **Effects…** on the page turns each one on. Drawn by the graphics card (WebGL2) over the game; the
  simulation is not changed, and the effects never touch the menus.
- **How**:
  - A second canvas (`#fx-canvas`) shares the game canvas's grid cell, so it lands on exactly the same pixels.
    It ignores the mouse, so every click still reaches the game.
  - The game calls the page right after each frame (the recorder's frame hook, now shared). Each frame the
    page uploads the frame and a copy of the simulation area as the particles were drawn, before the game's
    text and tools are drawn over them (`Renderer::KeepSimFrame` in `GameView::OnDraw`, `tpt_fx_sim_frame`).
    It also uploads two small maps, one texel per air cell (`tpt_fx_fields`):
    - what particles give off: hot things by their temperature, from dark red at 525 °C (the Draper point)
      to white, and flames, plasma, lava, sparks, photons, lightning and the like by their colour;
    - the air's pressure, and the hottest particle's heat.
  - The frame is read from the game's own pixel buffer (`tpt_fx_frame`), not from its canvas: the browser may
    already have cleared the canvas once it was shown, and a WebGL2 upload of it came back black.
  - The light map is blurred into a glow and, for night, a much wider light. One shader pass then:
    - bends the picture by the heat (haze rising and shimmering) and by pressure differences (shockwaves);
    - darkens it for night, except where something glows;
    - adds the glow like light (never past white, and less over what already glows).
  - A pixel where the frame differs from the clean copy of the simulation is text, a tool outline or a window
    drawn over it: it is shown exactly as drawn. Bending also stops while a dialog is open and inside the
    zoom window.
  - Recordings and screenshots taken with Record… include the effects (the recorder copies the effects canvas).
- **Settings** are kept in the browser (`tptEffects`): glow and its strength, haze, shockwaves, night and its
  darkness.
- **Tests** (`effects.spec.mjs`, 3 tests). Each compares what is shown (the effects canvas, read right after it
  is drawn) with the game's own pixel buffer, in the same frame:
  - Glow brightens the ring beside 2,500 K metal (400 pixels changed), with the cold diamond, the side bar
    and the bottom bar all 0 pixels changed.
  - Haze changes the striped background over and above a hot block (434, then 441 pixels: it moves), and
    0 pixels far from it.
  - Shockwaves bend the stripes at the edge of a block of pressure (528 pixels), not inside it (0).
  - Night darkens diamond far from lava to under 40% while diamond beside it stays lit; text drawn over the
    simulation is unchanged (0); a click still lands on its pixel; the settings are kept after reload.

## 38. Turbo: the work before the particle loop on every core too

- **What**: in turbo mode on more than one thread, two jobs that ran on one thread before every frame now use
  every core. The result is exactly the same as before, bit for bit; only the time changes.
  - Rebuilding the particle maps (`RecalcFreeParticles`, `Simulation::TurboRecalc` in `Turbo.cpp`). Each piece
    of the particle list is read on its own thread: where each particle is, counts, life running down and the
    free slots. Its particles are sorted into 16 bands of rows. Each band of the maps is then filled on its own
    thread, from every piece in index order, so each pixel ends up with the same particle.
  - Particles whose life runs out are removed afterwards in index order with `kill_part`. Before that, the
    maps are filled as `RecalcFreeParticles` leaves them: such a particle is placed, then taken off.
  - The free list is rebuilt exactly as `RecalcFreeParticles` makes it, quirks included. A removed particle
    goes to the front of the list. The list starts again at the first free slot, so the particles removed
    before that slot are left out until the next frame.
  - The air (`Air::update_air`): the main pass, and the pressure and velocity adjustments before it, run in
    bands of rows (`Air::forRows`, `Simulation::TurboRows`). Each cell reads only what no band writes, so the
    split doesn't matter.
  - Kept on one thread: the ambient heat pass (`update_airh`). It changes the air velocity in place, cell
    after cell, and later cells read it.
- **Proof**:
  - A test-only build ran both `RecalcFreeParticles` and `TurboRecalc` on every frame and compared them byte
    for byte: particles, all three maps, element counts, the free list head, the highest index and the
    particle count. It covered 3,200 frames over 8 scenes: fire, plasma and photons, FILT, INVS and stacking,
    indestructible and stasis walls, sparks, mixed, time fields, and void edges. Result: 0 differences.
  - To show the check can fail, a bug was planted in the free list, and the check reported it on every
    frame.
  - Turbo off: `samecheck.mjs` against the build from before world size gives ALL SAME at 32/32.
  - Turbo on 1 thread (no splitting) against 4 threads: ALL SAME at 16/16, air grids included (electronics,
    circuits, mixed, time fields). `turbo.spec.mjs` passes 4/4.
  - The gravity scenes can't be compared on the threaded build at all. Newtonian gravity runs on its own
    thread there and finishes at a different moment each run. Two identical runs (turbo 4 vs turbo 4, or
    turbo off on the threaded build vs the single-threaded one) already differ. That was true before turbo
    too. The `samecheck.mjs` header says so.
- **Measured** (threaded build, this 4-core machine; ms per simulated frame, median of 5 runs, two runs
  each, alternating with the build before):

  | Scene | Off | Turbo 4, before | Turbo 4, now | Work before the loop, before → now |
  |---|---|---|---|---|
  | Classic, lower half water | 24–28 | 12.5–14.0 | 10.3–10.7 | 2.2–2.4 → 1.3–1.4 |
  | Classic, lower half sand and dust | 17–19 | 8.9–9.2 | 7.7–7.9 | 2.0–2.3 → 1.0–1.3 |
  | Huge 1224 × 768, lower half water | 104–106 | 40.7–43.2 | 34.0–40.8 | 10.3–11.3 → 4.7–5.1 |
  | Huge, sand and dust | 76–81 | 36.0–38.7 | 31.9–32.4 | 8.7–9.3 → 4.1–5.0 |

  Turbo on one thread keeps the one-thread versions; splitting the work only pays with more threads.

## 39. Removed elements

- **What:** 21 elements that did nothing, were never finished, or did the same job as another one. The list with
  a reason for each is in `ADDED_ELEMENTS.md`. Every element's source was read for this; elements of the
  official game were left alone, because saves from it use them.
- **Old saves:** `src/simulation/RemovedElements.cpp` lists each removed id with its replacement.
  `Simulation::Load` replaces them, also where a particle only refers to one (molten, frozen, broken, cloned,
  stored). The game's thumbnails and stamps use the same loader.
- **Ids are never reused:** the build fails if `elements/meson.build` gives a removed id to another element, and
  `elements.allocate` skips them for Lua scripts.
- **Jobs that moved:** PHOS is made from SUFR by neutrons and dopes SLCN2 (was PHSP). ALUM dopes SLCN2 and has a
  circuit resistance, and ALMP makes thermite with hot BRMT (was ALMN). POSI turns DEUT into HYGN (was RH2).
  FREZ and PROT leave THMO's temperature alone (was TPRS).
- **ETHN** was also an unfinished stub (white water). It stays, now as a flammable liquid that boils at 78 °C and
  freezes at -114 °C.
- **Checked:** a save made by the build before the removal, with a block of every removed element and 11 kinds of
  reference to them, loads with every particle in place (`added-elements.spec.mjs`, `fixtures/`).
