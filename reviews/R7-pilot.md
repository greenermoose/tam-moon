# R7: Migration pilot (P06 step 12)

- **Date:** 2026-12-16
- **Version:** 0.5.2 (0.5.1 runtime code; no `src/` changes)
- **Host CPU:** AMD Ryzen 7 5700U (x86-64)
- **Runtimes:** LuaJIT 2.1.1795877850, tam-moon 0.5.1 (Lua 5.5.1), perf 7.3.8-1

## Slower under tam-moon than under LuaJIT

Every corpus workload in the pilot is slower under tam-moon than under LuaJIT:

- **Whole corpus build (`assemble-corpus.lua`, cold):** 22.969s with `bit` SHA-256 (4.27x LuaJIT's 5.384s) and 10.667s with Lua 5.5 operator SHA-256 (1.98x LuaJIT).
- **Cold index build (`build-index.lua`):** 19.253s with `bit` SHA-256 (4.40x LuaJIT's 4.377s) and 8.654s with Lua 5.5 operator SHA-256 (1.98x LuaJIT).
- **Corpus linter (`lint-corpus.lua`):** 5.793s vs LuaJIT's 3.732s (1.55x slower).

Only `make-timer.lua` is on par with LuaJIT: 0.00512s vs 0.00518s in micro-runs, and a `make test` session report matching LuaJIT's across all eight stages (68.87s vs 67.49s).

## Setup and commits

Scratch copies of `tam-bud`, `tam-alot`, and `libtam` were unpacked side by side outside every repository with `git archive HEAD`, and `tools/make-timer.lua` was copied to a sibling scratch folder. Module resolution was verified to load `tam.sha256` from the scratch `libtam/lua/` tree rather than any installed copy.

| Repository | Commit |
| --- | --- |
| `tam-moon` | `c68d0d6eff077b6d388d76427a75b01934304c0a` |
| `tam-bud` | `0e79d0318d854a41b615a5c87e708ec2a2cb3ca4` |
| `tam-alot` | `48f96a6c0836505b2a50f633e21a0da4020e286b` |
| `libtam` | `0e168571e05de824c3bf00a7480f8b81a477a589` |

The assembled corpus contains 2,272 HTML pages and 725 TLDR pages (3,021 files in the assembled output tree). Because `lint-corpus.lua` reads the pinned HTML entity table via `git -C <repos>/libtam show <rev>:src/render/html_entities.inc`, `TAM_BUILD_REPOS` pointed to the parent clone directory for that read-only lookup while `package.path` stayed on the scratch `libtam` copy.

## Porting summary and tests

| File (scratch copy) | Lines changed | Kind of change | Tests | Output match |
| --- | ---: | --- | --- | --- |
| `tam-bud/tools/lint-corpus.lua` | 0 | None needed | `test_lint_corpus.lua`: all passed in LuaJIT and tam-moon | Byte-for-byte match (clean corpus and injected unknown entity) |
| `tam-bud/tools/build-index.lua` | 6 (1 hunk) | `for` variable `line` is const in Lua 5.5 (line 300); introduced `local trimmed = trim(line)` | `test_build_index.lua`: all 43 passed in LuaJIT and tam-moon | All 11 generated corpus files match byte-for-byte; decoded cache matches |
| `tam-bud/tools/assemble-corpus.lua` | 0 | None needed (uses `build-index.lua` and `corpus_pipeline.lua`) | `test_corpus_pipeline.lua`: all 21 passed in LuaJIT and tam-moon | All 3,021 output files match byte-for-byte across all modes |
| `tools/make-timer.lua` | 0 | None needed | Success, exit 7, nested wait, and full `make test` session | Identical format, exit codes, and wait subtraction |
| `libtam/lua/tam/sha256.lua` (ops variant) | 94 (new file) | Lua 5.5 bitwise operators (`&`, `\|`, `~`, `<<`, `>>`) with 64-bit doubled-word rotation | Known vectors, lengths 0..130, 1.23 MB input, `libtam/tests/test_lua_lib.lua` | Identical digests to `bit` SHA-256 (LuaJIT, tam-moon, `-joff`) and `sha256sum` |

Two existing `tam-bud` test files needed one-line Lua 5.1 compatibility edits in scratch to run under tam-moon: `test_build_index.lua:929` and `test_corpus_pipeline.lua:67` both called global `unpack(...)`, which was replaced with `(table.unpack or unpack)(...)`.

### Operator SHA-256 verification

The Lua 5.5 operator implementation keeps all 32-bit state words in `0..0xffffffff` and rotates by doubling each word (`local xx = x | (x << 32)`) before shifting and masking with `& 0xffffffff`. LuaJIT cannot parse Lua 5.5 bitwise operators, so the `bit` version remains required for LuaJIT.

Verification checked:
- NIST/standard vectors (`""`, `"abc"`, 56-byte message, 1,000,000 `"a"` bytes);
- every byte length from 0 to 130 bytes against `bit` SHA-256 under LuaJIT, tam-moon, and `tam-moon -joff`;
- a 1,230,000-byte (>1 MB) text against `bit` SHA-256 and `sha256sum` (`fabac141ecd20a1b7b392bf0a741d486b368c098c5892c6e9b1f68ff1df3948b`);
- `libtam/tests/test_lua_lib.lua` under tam-moon with both the `bit` and operator implementations.

## Wall-time measurements

All timings are the median of five independent runs on a quiet machine, in seconds, with stdout discarded. Plain Lua 5.5 cannot run these scripts because all of them depend on `ffi`.

| Workload | LuaJIT | tam-moon (`bit`) | tam-moon -joff (`bit`) | tam-moon (`ops`) | tam-moon -joff (`ops`) |
| --- | ---: | ---: | ---: | ---: | ---: |
| `lint-corpus.lua` | 3.732 | 5.793 | 6.338 | -- | -- |
| `build-index.lua` (cold) | 4.377 | 19.253 | 41.161 | 8.654 | 14.996 |
| `assemble-corpus.lua` (cold) | 5.384 | 22.969 | 51.409 | 10.667 | 17.883 |
| `make-timer.lua` (micro) | 0.00518 | 0.00512 | 0.00514 | -- | -- |

Individual runs behind each median (seconds):

- `lint-corpus.lua`:
  - LuaJIT: 3.732, 3.933, 3.663, 3.987, 3.646
  - tam-moon: 5.863, 5.724, 5.779, 5.855, 5.793
  - tam-moon -joff: 6.520, 6.324, 6.338, 6.389, 6.281
- `build-index.lua` (cold, empty cache and fresh input per run):
  - LuaJIT (`bit`): 4.417, 4.272, 4.354, 4.377, 4.378
  - tam-moon (`bit`): 19.253, 19.214, 19.169, 19.320, 19.269
  - tam-moon -joff (`bit`): 41.289, 41.467, 40.430, 40.557, 41.161
  - tam-moon (`ops`): 8.793, 8.702, 8.636, 8.654, 8.609
  - tam-moon -joff (`ops`): 14.798, 15.009, 14.909, 15.062, 14.996
- `assemble-corpus.lua` (cold, new empty cache and output folder per run):
  - LuaJIT (`bit`): 5.429, 5.384, 5.448, 5.359, 5.369
  - tam-moon (`bit`): 22.969, 23.024, 23.329, 22.768, 22.845
  - tam-moon -joff (`bit`): 51.409, 52.132, 50.970, 50.686, 51.721
  - tam-moon (`ops`): 10.574, 10.667, 10.629, 10.738, 10.671
  - tam-moon -joff (`ops`): 17.859, 17.855, 18.109, 18.033, 17.883
- `make-timer.lua` (`session pilot` around `run noop /usr/bin/true`):
  - LuaJIT: 0.00480, 0.00526, 0.00565, 0.00477, 0.00518
  - tam-moon: 0.00500, 0.00447, 0.00787, 0.00512, 0.00609
  - tam-moon -joff: 0.00513, 0.00445, 0.00514, 0.00622, 0.00597

### Output equivalence details

- `lint-corpus.lua`: clean corpus exited 0 with empty stdout/stderr in all three modes. Adding `&notarealentity;` to a scratch page exited 1 with the exact same finding line in all three modes.
- `build-index.lua`: stdout, stderr, exit status, and all 11 generated corpus files (`index.tsv`, `index.json`, `index.anchors.tsv`, `index.kinds.tsv`, `index.parents.tsv`, `index.paths.tsv`, `index.search.tsv`, `index.skills.tsv`, `coverage.json`, `component-coverage.json`, `tldr/index.tsv`) matched byte-for-byte across all five configurations. As in R5, `build/corpus/state.json` differed in raw bytes only because `corpus_pipeline.lua` serializes with `sort_keys = false`; every cache header checksum matched its payload, and all decoded JSON payloads were equal.
- `assemble-corpus.lua`: stdout, stderr, exit status, and all 3,021 files in the output directory matched byte-for-byte across all five configurations.
- `make test` timed by `tools/make-timer.lua`:

| Stage | Original (`luajit`) | Scratch copy (`tam-moon`) |
| --- | ---: | ---: |
| Build tam-moon | 0.02s | 0.02s |
| Official tests, JIT off | 7.06s | 7.12s |
| Official tests, JIT on | 7.08s | 7.50s |
| Official tests, JIT always | 12.33s | 12.66s |
| C calls and callbacks | 0.02s | 0.02s |
| FFI test library | 0.02s | 0.02s |
| FFI | 0.74s | 0.75s |
| Compare JIT modes | 40.23s | 40.79s |
| **Total script time** | **67.49s** | **68.87s** |

Both reports had the exact same table layout, widths, stage names, order, and summary format.

## Profile of the operator-SHA-256 corpus build

Recorded on `assemble-corpus.lua` with operator SHA-256 under `tam-moon`:
- **Flat profile:** `perf record -e cycles:u -F 1999`, restricted to `tam-moon` processes (20,930 samples, 0 lost).
  - By shared object: `tam-moon` 53.11%, `[JIT]` anonymous executable mappings 32.99%, `libc.so.6` 11.16%, `libpcre2-8.so.0.16.1` 1.77%, `[unknown]` 0.98%.
- **Call-graph profile (for inclusive FFI share):** `perf record -e cycles:u -F 999 --call-graph dwarf --user-callchains`, restricted to `tam-moon` processes (10,190 samples, 0 lost).

### Ten largest named symbols (flat self cycles)

| Rank | Symbol | Self cycles |
| ---: | --- | ---: |
| 1 | `internshrstr` | 4.71% |
| 2 | `match` | 2.47% |
| 3 | `tmj_h_call` | 2.41% |
| 4 | `luaD_poscall` | 2.32% |
| 5 | `propagatemark` | 2.06% |
| 6 | `lua_tolstring` | 2.04% |
| 7 | `sweepgen` | 1.78% |
| 8 | `tmj_h_unary` | 1.56% |
| 9 | `matchbracketclass` | 1.49% |
| 10 | `luaO_rawarith` | 1.49% |

### FFI share (`tmf_*` and what they call)

In the flat profile, `tmf_*` symbols themselves account for ~0.95% of sampled cycles (`tmf_callfun` 0.20%, `tmf_store` 0.17%, `tmf_asdata` 0.15%, `tmf_index` 0.13%, `tmf_push` 0.09%, `tmf_call` 0.06%, `tmf_field_rec` 0.06%, and smaller symbols).

In the DWARF user-callchain profile, deduplicating samples that contain any `tmf_*` frame anywhere on the call stack, **FFI work (`tmf_*` and everything they call) accounts for 9.40% of sampled user cycles**:

| Category under `tmf_*` | Inclusive cycles |
| --- | ---: |
| Self in `tmf_*` | 1.42% |
| `tam-moon` Lua runtime helpers (`luaS_new` 0.72%, `luaV_equalobj` 0.28%, `lua_getfield` 0.23%, `lua_touserdata` 0.22%, `lua_type` 0.19%, etc.) | 2.89% |
| `libpcre2-8.so` (regex calls through FFI) | 2.39% |
| `libc.so.6` (`fstatat64`, `malloc`/`free`, POSIX calls through FFI) | 2.07% |
| Other / JIT mappings (PCRE2 JIT regex code called via FFI) | 0.64% |
| **Total (deduplicated)** | **9.40%** |

Outermost `tmf_*` entry points: `tmf_callfun` (5.55%), `tmf_index` (2.77%), `tmf_libindex` (0.54%), `tmf_ffi_new` (0.37%), `tmf_ffi_string` (0.13%), `tmf_ccall` (0.04%).

**Note for P09:** About 4.3% of total cycles in the operator corpus build is FFI dispatch and marshaling overhead (`tmf_*` self + Lua C API helpers); the other ~5.1% is the C library work inside `libpcre2` and `libc`. Accelerating FFI in P09 will help FFI-heavy loops, but on the corpus build itself the larger remaining gap to LuaJIT (10.667s vs 5.384s) is in Lua string interning, pattern matching, GC, call dispatch, and JIT helpers.
