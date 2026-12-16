# R10: Two-runner Lua 5.5 migration report (P06 step 14)

- **Date:** 2026-12-16
- **Reviewer:** Antigravity 1.5.32, Gemini 4 Neon
- **Revision:** `21c40e3af315484c5db16518b90120d41f39b9ad` (`tam-moon` 0.5.3 -> 0.6.0; no `src/` changes)
- **Host CPU:** AMD Ryzen 7 5700U (x86-64)
- **Runners:** stock `lua` 5.5.1 (with `build/lua55/?.so` providing `ffi` and `bit`) and `build/tam-moon` (Lua 5.5.1 + x86-64 JIT)
- **Scope:** P06 step 14. Compare all four step 12 commands on one shared Lua 5.5 source tree (including a single Lua 5.5 bitwise-operator `tam/sha256.lua`), verify unit tests, outputs, and generated files, time alternating pairs including startup, summarize step 13 habits, and assess whether profiles justify optional P09 FFI work.

## Summary

All four step 12 commands run unchanged from a single Lua 5.5 source tree under both stock Lua 5.5.1 and `tam-moon`, passing their unit tests and producing byte-for-byte identical stdout, stderr, exit status, and generated files (10 index files for `build-index.lua`, all 3,021 files for `assemble-corpus.lua`, and identical 10-stage timer reports for `make-timer.lua`). On the two compute-heavy corpus builds, `tam-moon` is **1.73x–1.75x faster** than stock Lua 5.5.1, winning **6/6** alternating pairs and saving 6.6–7.9 seconds per cold run. On `lint-corpus.lua`, `tam-moon` is **1.07x faster** (5/6 pairs). On `make-timer.lua`, `tam-moon` saves <1 ms per call (static `ffi` vs `dlopen`), so stock `lua` remains the practical default for short invocations. No unresolved runtime blockers remain for these four commands; installing `ffi.so` and `bit.so` for out-of-checkout stock `lua` use is already scoped to P10 step 21. Profiles do not justify optional P09 FFI work.

| Command | One-time Lua 5.5 edits (script) | Tests (both runners) | Output / files match | `lua` 5.5.1 median | `tam-moon` median | `tam-moon` wins | Speedup | Recommended runner |
| --- | --- | --- | --- | ---: | ---: | ---: | ---: | --- |
| `lint-corpus.lua` | 0 lines | 57/57 ok | Exact (clean + error) | 6,742.4 ms | 6,296.3 ms | 5/6 | 1.07x | `tam-moon` |
| `build-index.lua` (cold) | 6 lines (1 hunk) | 43/43 ok | Exact (10 files + cache) | 15,492.1 ms | 8,868.8 ms | 6/6 | 1.75x | `tam-moon` |
| `assemble-corpus.lua` (cold) | 0 lines (uses `build-index.lua` + `sha256.lua`) | 21/21 ok | Exact (3,021 files) | 18,696.8 ms | 10,780.6 ms | 6/6 | 1.73x | `tam-moon` |
| `make-timer.lua` (`wait true`) | 0 lines | Functional + `make test` | Exact (normalized) | 3.633 ms | 2.652 ms | 6/6 (5/6, 5/6) | 1.1–1.4x (<1 ms) | `lua` (negligible <1 ms delta) |

## Setup, dependency revisions, and shared Lua 5.5 port

Clean scratch trees of `tam-bud`, `tam-alot`, and `libtam` were unpacked side by side outside every repository with `git archive HEAD`. No owning repository was modified.

| Repository | Commit |
| --- | --- |
| `tam-moon` | `21c40e3af315484c5db16518b90120d41f39b9ad` |
| `tam-bud` | `5c2751ff617b6781ae81aaebc8e6bb187a4a017d` |
| `tam-alot` | `48f96a6c0836505b2a50f633e21a0da4020e286b` |
| `libtam` | `0e168571e05de824c3bf00a7480f8b81a477a589` |

Stock `lua` received the matching `ffi` and `bit` C modules from `tam-moon/build/lua55/?.so` via `LUA_CPATH_5_5`, as documented in `README`. Module resolution was verified to load `tam.sha256` from the scratch `libtam/lua/` tree rather than any system installation.

### One-time Lua 5.5 edits in scratch

- **`libtam/lua/tam/sha256.lua` (replaced with single Lua 5.5 implementation):** Replaced the `bit`-based implementation with native Lua 5.5 bitwise operators (`&`, `|`, `~`, `<<`, `>>`) keeping all 32-bit words in `0..0xffffffff` and rotating via 64-bit doubled words (`x | (x << 32)`). Verified under both `lua` 5.5.1 and `tam-moon` against NIST vectors (`""`, `"abc"`, 56-byte message, 1,000,000 `"a"` bytes), lengths `0..130`, a 1,230,000-byte input against `sha256sum` (`dc13904a6b89fc7b3b4969802b3a2f917d94e6440cbaaf4c7b91cefb07da8d57`), and `libtam/tests/test_lua_lib.lua` (exit 0 in both runners).
- **`tam-bud/tools/build-index.lua` (6 lines, 1 hunk around line 300):** Replaced reassignment of the generic `for` control variable `line` (const in Lua 5.5) with `local trimmed = trim(line)`.
- **Test-suite edits needed only to run `tam-bud`'s own tests under Lua 5.5 (not part of production commands):**
  - `tam-bud/tests/test_build_index.lua:929` and `tam-bud/tests/test_corpus_pipeline.lua:67`: replaced global `unpack(...)` with `table.unpack(...)`.
  - `tam-bud/tests/test_build_index.lua:277-289`: `with_make_fixture` and `run_make` hardcoded `luajit` (and `tam-bud/Makefile` defaults `LUAJIT ?= luajit`), causing the `corpus-and-test` sub-make to shell out to LuaJIT instead of the active runner. Updated scratch `with_make_fixture` / `run_make` to pass `arg[-1]` so the entire 43-test suite runs under the runner under test with zero LuaJIT.
  - `tam-bud/tools/lib/test_lib.lua:6`: added `local bit = require("bit")` for the global `bit.bor(...)` call on line 45 (one of the two global `bit` sites identified in R9).

## Per-command results

### 1. `tam-bud/tools/lint-corpus.lua`

- **Input:** Assembled corpus (2,272 HTML pages and 725 TLDR pages; 3,021 files) in a scratch root directory, with `TAM_BUILD_REPOS` pointing to the read-only parent clones for the pinned HTML entity table lookup.
- **Unit tests:** `tests/test_lint_corpus.lua` passed **57/57** under both `lua` 5.5.1 and `tam-moon`.
- **Output equivalence:**
  - Clean corpus: exit 0, 0 bytes stdout, 0 bytes stderr in both runners.
  - Injected unknown entity (`<p>&notarealentity;</p>` appended to `knowledge/index.html`): exit 1 in both runners, identical finding line: `knowledge/index.html:50: ENTITY: entity &notarealentity; is not decoded by the renderer`.
- **Timings (`tools/compare-script`, 6 alternating pairs, startup included):**
  - `lua` 5.5.1 median: **6,742.393 ms**
  - `tam-moon` median: **6,296.251 ms**
  - `tam-moon` faster in **5/6 pairs** (`recommend tam-moon`, 1.07x faster).

### 2. `tam-bud/tools/build-index.lua` (cold build)

- **Input:** Assembled source tree (2,272 HTML pages, 725 TLDR pages, `templates/` at root, `tools/build-tldr-index.lua` present) with empty cache and all generated index files removed before every run.
- **Unit tests:** `tests/test_build_index.lua` passed **43/43** under both `lua` 5.5.1 and `tam-moon` with byte-for-byte identical test output.
- **Output and generated-file equivalence:** Exit 0, identical stdout and stderr, and byte-for-byte identical outputs across all 10 generated corpus files (`coverage.json`, `index.anchors.tsv`, `index.json`, `index.kinds.tsv`, `index.parents.tsv`, `index.paths.tsv`, `index.search.tsv`, `index.skills.tsv`, `index.tsv`, `tldr/index.tsv`). For `build/corpus/state.json`, every run's `TAM_CACHE_V5` SHA-256 header matched its payload bytes and all decoded JSON payloads were equal.
- **Timings (6 alternating cold pairs, startup included):**
  - `lua` 5.5.1 runs (ms): `15199.153, 15545.478, 15655.957, 15098.110, 15438.764, 17008.879` -> median **15,492.121 ms**
  - `tam-moon` runs (ms): `8818.992, 8955.607, 8785.384, 8692.377, 8918.701, 10021.952` -> median **8,868.847 ms**
  - `tam-moon` faster in **6/6 pairs** (`recommend tam-moon`, **1.75x faster**, saving 6.62 s per cold build).

### 3. `tam-bud/tools/assemble-corpus.lua` (cold whole-corpus build)

- **Input:** `tam-bud` + `--alot tam-alot`, with identical fresh empty `--cache-dir` and `--output` directories recreated before every run.
- **Unit tests:** `tests/test_corpus_pipeline.lua` passed **21/21** under both `lua` 5.5.1 and `tam-moon`.
- **Output and generated-file equivalence:** Exit 0, byte-for-byte identical stdout and stderr, and byte-for-byte identical contents across all **3,021** output files in all 12 runs.
- **Timings (6 alternating cold pairs, startup included):**
  - `lua` 5.5.1 runs (ms): `18759.178, 18617.962, 18634.359, 19268.224, 24109.446, 18542.103` -> median **18,696.768 ms**
  - `tam-moon` runs (ms): `10683.436, 10769.341, 10791.802, 10843.967, 10732.596, 11019.054` -> median **10,780.571 ms**
  - `tam-moon` faster in **6/6 pairs** (`recommend tam-moon`, **1.73x faster**, saving 7.92 s per cold build).

### 4. `tools/make-timer.lua`

- **Functional checks:** Verified exit 0 (`session` + `run /usr/bin/true`), non-zero exit propagation (`sh -c 'exit 7'` -> exit 7), and nested `wait` subtraction under both `lua` 5.5.1 and `tam-moon`. Normalized stdout (with elapsed seconds masked) and stderr were byte-for-byte identical across all three checks.
- **Micro-command timings (`tools/compare-script tools/make-timer.lua wait true`, 3 independent 6-pair series):**
  - Series 1: `lua` 3.633 ms vs `tam-moon` 2.652 ms (6/6 pairs)
  - Series 2: `lua` 3.971 ms vs `tam-moon` 3.261 ms (5/6 pairs)
  - Series 3: `lua` 3.293 ms vs `tam-moon` 3.011 ms (5/6 pairs)
  - `tam-moon` consistently saves ~0.3–1.0 ms per invocation because `ffi` is linked into the binary rather than loaded via `dlopen` (`ffi.so`). Because the absolute saving is under 1 ms per stage (negligible next to a ~70 s `make test`), keeping stock `lua` as the default runner for `make-timer.lua` is practical and avoids unnecessary coupling.
- **Full `make test` timer report comparison (`lua` default vs `MAKE_TIMER="build/tam-moon tools/make-timer.lua"`):** Both runs produced the exact same 10-stage table layout, column widths, stage names, order, and summary format apart from elapsed times:

| Stage | Timed by `lua` 5.5.1 | Timed by `tam-moon` |
| --- | ---: | ---: |
| Build tam-moon | 0.02s | 0.02s |
| Official tests, JIT off | 7.16s | 7.29s |
| Official tests, JIT on | 7.03s | 7.28s |
| Official tests, JIT always | 12.32s | 12.67s |
| C calls and callbacks | 0.02s | 0.02s |
| FFI test library | 0.02s | 0.02s |
| FFI | 0.99s | 1.04s |
| Habits tool | 0.42s | 0.46s |
| Script comparison | 0.22s | 0.23s |
| Compare JIT modes | 40.40s | 47.25s |
| **Total script time** | **68.60s** | **76.28s** |

(Elapsed differences in the timed child stages reflect normal wall-clock variance across runs, not timer overhead.)

## Remaining LuaJIT / Lua 5.1 dependencies (from R9)

Step 13 (`reviews/R9-habits.md`) scanned all 403 tracked Lua files across 13 neighbouring Tamlinux repositories (`libtam`, `tam-alot`, `tam-bud`, `tam-clam`, `tam-dump`, `tam-edit`, `tam-glot`, `tam-hide`, `tam-idol`, `tam-keys`, `tam-pane`, `tam-stem`, `tam-twig`):

- **Compile blockers:** 14 of 403 files fail to compile under Lua 5.5 — 13 assign to a `for` control variable (14 sites) and 1 uses `LL` integer suffixes (2 sites).
- **Removed globals/libraries (`sure`):** 79 total sites across 51 unique files (`unpack`: 49, `compile-for-assign`: 14, `loadstring`: 12, `compile-ll`: 2, global `bit`: 2; 0 hits for `setfenv`, `getfenv`, `module`, `newproxy`, `gcinfo`, `math.pow`, `table.maxn`, `package.loaders`, `jit.*`, or LuaJIT table/buffer extensions).
- **Manual review (`look`):** 1,512 sites (166 harmless `div-floor`). Exhaustive reading of high-risk rows found 3 `type-cdata` checks in `tam-twig` JSON encoders and 10 definitely broken `os.execute` callers (+9 losing exact non-zero exit codes), with 0 edits needed in `close-used` (44), `table.insert-3` (4), or 20 sampled `div` sites.
- **Estimated one-time porting scope:** ~100–120 static edit sites across the 13 repositories, plus runtime-only checks (NULL pointer truthiness/table storage, 64-bit integer wrap, float formatting, `% 0`, fractional integer args, out-of-range `table.remove`) when running each repository's test suite, plus updating Makefiles and test harnesses that hardcode `luajit` (as seen in `tam-bud/tests/test_build_index.lua`).

## P09 FFI speed assessment

Optional P09 FFI optimization is **not justified** right now and should remain deferred:

- In the R7 DWARF call-graph profile of the operator-SHA-256 `assemble-corpus.lua` build, total inclusive FFI cycles are **9.40%**, of which **5.10%** is real C library work inside `libpcre2-8.so`, `libc.so.6`, and PCRE2 JIT, and only **~4.3%** is `tmf_*` dispatch and Lua C API marshaling overhead.
- With the single shared Lua 5.5 operator SHA-256, `tam-moon` already beats stock Lua 5.5.1 by **1.73x–1.75x** (6/6 pairs) on the real corpus workloads and **1.07x** (5/6 pairs) on `lint-corpus.lua`.
- Proceed directly to **P10 Step 20** (compatibility, installed pair, and final acceptance).

## Blockers carried into P10

- **No runtime blockers** for the four shared Lua 5.5 commands when `LUA_CPATH_5_5` exposes `build/lua55/?.so`.
- **Installation gap (already scoped to P10 step 21):** `make install` currently installs only `tam-moon` and does not yet install `ffi.so` and `bit.so` for stock `lua` outside the checkout.

## Limits

- Timings were measured on one machine (`AMD Ryzen 7 5700U`) from scratch `git archive HEAD` copies; pair 6 of `build-index.lua` was re-run cleanly after `/tmp` tmpfs inode pressure ended the initial pair 6 `lua` run.
- `make-timer.lua` was timed via `wait true` and verified via full `make test`; live desktop launches were not timed.
