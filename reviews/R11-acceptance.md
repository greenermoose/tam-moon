# R11: Final two-runner acceptance review (P10 step 22)

- **Date:** 2026-12-16
- **Reviewer:** Antigravity 1.5.32, Gemini 4 Neon
- **Tested build revision:** `68bad9433c9e5683e5027ca9fc805dd78ee3834a` (`tam-moon` 0.6.2, exact P10 step 21 build; `0.7.0` changes only `VERSION` and documentation/review records, with zero `src/`, `Makefile`, `tools/`, or `tests/` changes)
- **Scope:** P10 step 22 acceptance and handoff — repeat P06 verification and alternating 6-pair timings (plus a quiet-machine repeat series) on the exact step 21 build, summarize compatibility and installed-pair coverage, document all skips and baseline differences, record installed layout and per-command runner choices, and identify the accepted revision for downstream Tamlinux use.

## Summary

**Verdict: Accepted (not blocked).** All P10 requirements (steps 20, 21, and 22) pass on `x86_64` Linux against unmodified stock Lua 5.5.1. All four P06 commands run unchanged from a single shared Lua 5.5 source tree under both stock `lua` 5.5.1 (with installed `ffi.so` and `bit.so`) and `tam-moon`, passing all unit tests and producing byte-for-byte identical stdout, stderr, exit status, and generated files. Across **two independent 6-pair alternating series** (including a quiet-machine repeat), **all three real Tamlinux corpus tasks** won **6/6 pairs in both series** with lower medians: `assemble-corpus.lua` (cold) ran **1.79x–1.81x faster** (saving 8.50–8.68 s), `build-index.lua` (cold) ran **1.79x faster** (saving 6.83–6.91 s), and `lint-corpus.lua` ran **1.08x faster** (saving ~0.5 s). The short command `tools/make-timer.lua wait /usr/bin/true` showed <1 ms difference and noisy 4/6 wins in the repeat series, confirming stock `lua` as the right choice for short or inconclusive commands.

**Accepted revision for downstream use:** the `0.7.0` commit on `dev` containing this review (`R11-acceptance.md`) and `W28-acceptance` (identical code and build rules to the tested step 21 revision `68bad9433c9e5683e5027ca9fc805dd78ee3834a`, with `VERSION` bumped from `0.6.2` to `0.7.0`). Feature work stops here; P09 remains optional and correctness regressions are tracked as bugs.

## Hardware, toolchain, and reference baseline

- **Host CPU:** AMD Ryzen 7 5700U with Radeon Graphics (`x86_64`, 16 logical CPUs)
- **Kernel:** Linux `7.3.5-arch1-1.1`
- **Reference interpreter:** unmodified Arch Linux `lua` `5.5.1` (`/usr/bin/lua`)
- **Compiler:** `cc` (`gcc (GCC) 16.2.1 20260810`)
- **Build flags:** `Makefile` defaults (`LUA_CFLAGS`: `-std=c99 -fno-plt -fno-semantic-interposition -Wall -Wextra -O3 -g -fno-stack-protector -fno-common`; `JIT_CFLAGS`: `-std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Wpedantic -O3 -g -fno-common`; sanitizer build: `-O1 -g -DLUAI_ASSERT -fsanitize=address,undefined -fno-sanitize-recover=undefined`)
- **Stock Lua modules:** `build/lua55/ffi.so` and `build/lua55/bit.so` built by `tools/lua-modules.mk` from the same revision (`68bad9433c9e5683e5027ca9fc805dd78ee3834a`), installed to `$PREFIX/lib/lua/5.5/{ffi,bit}.so`
- **Neighbouring scratch revisions evaluated (unmodified upstream clones unpacked via `git archive HEAD` outside all repositories):**
  - `tam-bud`: `9384dae835031bda26fdcc90f116e562053322fb`
  - `tam-alot`: `48f96a6c0836505b2a50f633e21a0da4020e286b`
  - `libtam`: `0e168571e05de824c3bf00a7480f8b81a477a589`
  - One-time Lua 5.5 scratch port matched [R10-migration.md](R10-migration.md): native bitwise-operator `libtam/lua/tam/sha256.lua`, `local trimmed = trim(line)` in `tam-bud/tools/build-index.lua` (const `for` variable), and test-harness-only fixes in `tam-bud/tests/` (`table.unpack`, `arg[-1]` for sub-make, `local bit = require("bit")` in `test_lib.lua`).

## P06 workload verification and alternating timings

All correctness and output checks completed before timing:

- **Unit tests (both runners, byte-for-byte identical stdout/stderr, exit 0):**
  - `tam.sha256` NIST vectors (`""`, `"abc"`, 56-byte message, 1,000,000 `"a"` bytes): PASS, verified resolving scratch `libtam/lua/tam/sha256.lua`.
  - `libtam/tests/test_lua_lib.lua` (via `tests/tam_test/run.lua`): OK (exit 0).
  - `tam-bud/tests/test_lint_corpus.lua`: 57/57 ok.
  - `tam-bud/tests/test_build_index.lua`: 43/43 ok.
  - `tam-bud/tests/test_corpus_pipeline.lua`: 21/21 ok.
  - `tools/make-timer.lua` parity (`session`/`run`, exit 7 propagation, nested `wait` subtraction): exact match across exit code, normalized stdout, and stderr.
- **Full-command output equivalence (both runners, identical `--output`/`--root` paths):**
  - `assemble-corpus.lua` (cold): exit 0, identical stdout/stderr, `diff -qr` clean across all **3,022** output files (2,273 knowledge HTML pages, 7 templates, 725 TLDR pages, and indexes).
  - `lint-corpus.lua`: clean corpus exit 0 (0 B stdout, 0 B stderr); injected unknown entity `<p>&notarealentity;</p>` exit 1 with identical finding (`knowledge/index.html:51: ENTITY: entity &notarealentity; is not decoded by the renderer`).
  - `build-index.lua` (cold): exit 0, identical stdout/stderr, byte-for-byte identical across all 10 generated index files (`coverage.json`, `index.anchors.tsv`, `index.json`, `index.kinds.tsv`, `index.parents.tsv`, `index.paths.tsv`, `index.search.tsv`, `index.skills.tsv`, `index.tsv`, `tldr/index.tsv`), and verified `TAM_CACHE_V5` SHA-256 header + deep-equal decoded JSON payload in `build/corpus/state.json`.

### Timing protocol and cache state

- **Clock & startup:** `CLOCK_MONOTONIC` wall-clock elapsed time including process startup, 6 alternating pairs per series (odd pairs: `lua` then `tam-moon`; even pairs: `tam-moon` then `lua`).
- **Cache state:** Warm OS page cache (after verification runs). For `build-index.lua` and `assemble-corpus.lua`, all generated index files and build/cache/output directories were deleted and recreated empty before **every** single run (cold application cache).
- **Load average:** Series 1 started at `2.66, 2.99, 3.24` and ended at `2.10, 2.36, 2.84` (on 16 logical CPUs). Quiet-machine Series 2 started at `1.28, 2.10, 2.73` and ended at `1.93, 2.02, 2.47` with no competing builds.

### Summary and per-command runner choices

| Command | Input / cache state | Series 1 median (`lua` vs `tam-moon`) | Series 1 wins | Series 2 quiet median (`lua` vs `tam-moon`) | Series 2 wins | Speedup (S1 / S2) | Recommended runner |
| --- | --- | --- | ---: | --- | ---: | ---: | --- |
| `assemble-corpus.lua` | `tam-bud` + `tam-alot` -> 3,022 files; cold empty cache/output per run | 19,403.667 ms vs 10,727.833 ms | 6/6 | 19,218.430 ms vs 10,718.976 ms | 6/6 | 1.81x / 1.79x | `tam-moon` |
| `build-index.lua` | 2,273 HTML + 725 TLDR pages; cold empty cache/indexes per run | 15,622.397 ms vs 8,710.176 ms | 6/6 | 15,466.426 ms vs 8,640.039 ms | 6/6 | 1.79x / 1.79x | `tam-moon` |
| `lint-corpus.lua` | 3,022-file assembled corpus + `src/` + `source-build.json`; read-only | 6,690.200 ms vs 6,167.910 ms | 6/6 | 6,634.396 ms vs 6,169.116 ms | 6/6 | 1.08x / 1.08x | `tam-moon` |
| `tools/make-timer.lua wait /usr/bin/true` | Short CLI command (direct `tools/compare-script`) | 3.472 ms vs 2.588 ms (shell-wrapped: 6.674 ms vs 7.045 ms) | 6/6 (3/6 shell) | 3.344 ms vs 3.266 ms | 4/6 | <1 ms / noisy | `lua` |

### All elapsed times (ms, 6 alternating pairs)

#### 1. `tam-bud/tools/assemble-corpus.lua` (cold)
- **Series 1:**
  - `lua`: `19275.841, 19305.234, 19409.898, 19825.674, 19397.437, 19418.546` -> median **19,403.667 ms**
  - `tam-moon`: `11258.557, 11145.391, 10715.205, 10740.461, 10669.678, 10658.958` -> median **10,727.833 ms** (**6/6**, **1.81x**, saves 8.68 s)
- **Series 2 (quiet machine):**
  - `lua`: `19188.996, 19235.542, 19177.532, 19341.811, 19208.471, 19228.389` -> median **19,218.430 ms**
  - `tam-moon`: `10728.006, 10747.153, 10808.633, 10671.293, 10709.946, 10624.183` -> median **10,718.976 ms** (**6/6**, **1.79x**, saves 8.50 s)

#### 2. `tam-bud/tools/build-index.lua` (cold)
- **Series 1:**
  - `lua`: `15850.382, 15627.231, 15602.933, 15569.390, 15968.325, 15617.564` -> median **15,622.397 ms**
  - `tam-moon`: `8576.738, 8713.090, 8616.743, 8707.261, 8761.626, 8748.699` -> median **8,710.176 ms** (**6/6**, **1.79x**, saves 6.91 s)
- **Series 2 (quiet machine):**
  - `lua`: `15482.292, 15417.613, 15450.560, 15554.385, 15519.549, 15441.460` -> median **15,466.426 ms**
  - `tam-moon`: `8653.124, 8587.652, 8654.590, 8626.955, 8566.513, 8677.605` -> median **8,640.039 ms** (**6/6**, **1.79x**, saves 6.83 s)

#### 3. `tam-bud/tools/lint-corpus.lua`
- **Series 1:**
  - `lua`: `6779.493, 6801.506, 6668.869, 6711.530, 6574.601, 6577.355` -> median **6,690.200 ms**
  - `tam-moon`: `6312.742, 6138.894, 6176.695, 6042.742, 6159.126, 6283.993` -> median **6,167.910 ms** (**6/6**, **1.08x**, saves 0.52 s)
- **Series 2 (quiet machine):**
  - `lua`: `6799.585, 6571.241, 6623.363, 6738.379, 6610.319, 6645.428` -> median **6,634.396 ms**
  - `tam-moon`: `6175.503, 6141.946, 6207.783, 6162.730, 6298.797, 6017.560` -> median **6,169.116 ms** (**6/6**, **1.08x**, saves 0.47 s)

#### 4. `tools/make-timer.lua wait /usr/bin/true` (short command)
- **Series 1 (direct `tools/compare-script`):** `lua` median **3.472 ms** vs `tam-moon` median **2.588 ms** (6/6 pairs, <1 ms delta from static `ffi` vs `dlopen`).
- **Series 1 (shell-wrapped via `os.execute`, loss/noise case):**
  - `lua`: `7.301, 6.094, 6.236, 6.741, 7.117, 6.607` -> median **6.674 ms**
  - `tam-moon`: `7.872, 7.292, 7.288, 6.290, 6.802, 6.597` -> median **7.045 ms** (**3/6**, 0.95x -> recommend `lua`)
- **Series 2 (direct `tools/compare-script` lib, quiet machine):**
  - `lua`: `3.375, 4.130, 3.130, 3.312, 3.173, 3.482` -> median **3.344 ms**
  - `tam-moon`: `3.419, 3.273, 3.263, 2.924, 2.583, 3.268` -> median **3.266 ms** (**4/6**, 1.02x -> inconclusive, recommend `lua`)
- **Decision:** Keep stock `lua` for `make-timer.lua` and similar short CLI wrappers where startup/fork variance outweighs sub-millisecond differences.

## Installed layout and out-of-checkout usage

Verified by [`tests/install/run.sh`](../tests/install/run.sh) (see [`work/W27-installed-pair`](../work/W27-installed-pair)) and documented in [`README`](../README):

- **Owned files installed by `make install` (supports `PREFIX`, `LUA_CMODDIR`, `DESTDIR`):**
  - `$PREFIX/bin/tam-moon`
  - `$PREFIX/lib/lua/5.5/ffi.so`
  - `$PREFIX/lib/lua/5.5/bit.so`
- **Module discovery:** Automatic under `PREFIX=/usr` or `/usr/local`; under `$HOME/.local` or a custom prefix, callers set `LUA_CPATH_5_5="$PREFIX/lib/lua/5.5/?.so;;"`.
- **Clean removal:** `make uninstall` removes only the three owned files, leaves system `lua` and other packages' modules intact, and is idempotent.
- **Out-of-checkout proof:** `tests/install/run.sh` runs pure Lua, native C module (`native_mod.so`), and FFI callback (`testlib.so`) scripts from outside the checkout with no build paths through both absolute interpreter paths by changing only `RUNNER`, and proves plain `lua` continues to pass after `$PREFIX/bin/tam-moon` is removed.
- **Zero Python or LuaJIT dependency:** Clean-tree `make` and `make test` verified with `python`, `python3`, and `luajit` blocked on `PATH` (W27).

## Verification coverage and skips

### Automated suites (`make test`, `make sanitize`, `make bench`, `idol-check`)

- **Official Lua 5.5.1 test suite:** runs in all three JIT modes (`off`, `on`, `always`), plus assertion (`CHECK=1`, `ltests.h`) and sanitizer (`ASan` + `UBSan` + `LUAI_ASSERT`) builds.
- **FFI & C ABI:** C-level call/callback harness (`x64test`), 16 FFI Lua test files compared against stock `lua` with `build/lua55/{ffi,bit}.so`, including under sanitizers.
- **Stock Lua 5.5 compatibility suite ([`tests/compat/run.sh`](../tests/compat/run.sh), [`work/W26-compatibility`](../work/W26-compatibility)):** 549 checks comparing unmodified Arch `lua 5.5.1` against `tam-moon` (`off`, `on`, `always`) across 25 CLI/invocation/shebang/stdin/env/path cases, 8 hot-loop runtime cases (verified to compile under both `-jon` and `-jalways`), 3 `make-timer.lua` parity checks, 3 portable `tests/programs/` files, 502 `tests/luna/` files, and 8 `tam-moon` extension checks. Also runs under `make sanitize`.
- **Tools & install tests:** `tests/tools/habits.lua` (133 checks), `tests/tools/compare-script.sh` (deterministic recommendation/noise/order/signal/mismatch checks), `tests/install/run.sh` (staged install, out-of-checkout pair, uninstall).
- **JIT mode parity (`tests/compare.sh`):** 512 programs across `tests/programs/` and `tests/luna/` compared across `off`, `on`, and `always` (both standard and sanitizer builds).
- **Microbenchmarks (`make bench`, `0.7.0`, geometric mean 2.37x vs stock `lua` 5.5.1):**
  `calls` 2.44x, `float-loop` 9.32x, `sieve` 3.03x, `fields` 4.63x, `methods` 2.33x, `closures` 1.12x, `strings` 1.01x, `patterns` 1.02x, `sort` 1.16x, `byte-scan` 3.70x, `bits` 3.67x. No regression >5% vs `0.5.0`.
- **Repository standard:** `idol-check` passes with 0 errors.

### Skips and documented baseline differences (with reasons)

1. **`1012_stack_edge_errors` (`SKIP` in `Makefile` for `make test` and `make sanitize`):** Takes ~5 minutes filling a million stack slots; excluded from routine runs to keep suite turnaround practical.
2. **`1013_unpack_at_the_limit` (`SAN_SKIP` in `Makefile`, `make sanitize` only):** Lua 5.5.1 itself trips its own `LUAI_ASSERT` stack check even with JIT off (`luaL_argerror` pushes two values before checking room, relying on spare stack slots). Runs and passes in `make test`.
3. **Documented differences against unmodified Arch `lua 5.5.1-1` in `tests/compat/run.sh` (all still verified across `tam-moon` JIT `off`/`on`/`always` by `tests/compare.sh`):**
   - **B1 post-5.5.1 upstream Lua fixes (`f762767`, [`bugs/B1-lua-551-fixes.md`](../bugs/B1-lua-551-fixes.md)):** `tests/programs/lua-fixes.lua` and 5 `tests/luna/` files (`818_sub_zero_after_and_or_55`, `853_numeric_for`, `983_for_nan_55`, `984_sub_zero_55`, `1008_numeric_for_prep`) test upstream bugfixes already merged into `tam-moon` that are absent from Arch's unpatched `lua 5.5.1-1`.
   - **Internal `Proto` struct size probe:** `tests/luna/1025_gc_count_local_names` inspects `collectgarbage("count")` and reflects +32 bytes for two `Proto` structs carrying `jit`/`hot` fields.

## Reproduction commands

```sh
# Build and run all acceptance checks
make
make test
make sanitize
make bench
../tam-idol/tools/idol-check .

# Stage install and run out-of-checkout pair
make install PREFIX="$HOME/.local"
export LUA_CPATH_5_5="$HOME/.local/lib/lua/5.5/?.so;;"
/usr/bin/lua /path/to/script.lua
"$HOME/.local/bin/tam-moon" /path/to/script.lua

# Compare a repeatable stateless script (6 alternating pairs, startup included)
tools/compare-script tools/make-timer.lua wait /usr/bin/true
```

## Links to P06 evidence and P10 tests

- P06 reports: [R7-pilot.md](R7-pilot.md), [R8-pilot-check.md](R8-pilot-check.md), [R9-habits.md](R9-habits.md), [R10-migration.md](R10-migration.md)
- P10 work records and tests: [`work/W26-compatibility`](../work/W26-compatibility), [`work/W27-installed-pair`](../work/W27-installed-pair), [`tests/compat/run.sh`](../tests/compat/run.sh), [`tests/install/run.sh`](../tests/install/run.sh), [`tests/tools/compare-script.sh`](../tests/tools/compare-script.sh)

## Findings and outstanding defects

No open compatibility, installation, or performance defects block acceptance. Optional FFI speed work ([`plans/P09-ffi-speed.md`](../plans/P09-ffi-speed.md)) remains deferred because profiles show only ~4.3% FFI dispatch overhead (R7, R10) and real Tamlinux workloads already achieve 1.79x–1.81x speedups.

## Limits

- Timings were measured on one `x86_64` workstation (AMD Ryzen 7 5700U). Close workloads on other hosts should be rechecked with `tools/compare-script`.
- P06 corpus builds ran from clean `git archive HEAD` scratch trees with the documented one-time Lua 5.5 port; porting owning repositories (`tam-bud`, `libtam`, etc.) belongs to their respective owners.
- `make sanitize` requires LeakSanitizer `ptrace` permission (fails inside restricted sandboxes that block `ptrace`).
