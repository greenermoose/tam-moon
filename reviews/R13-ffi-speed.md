# R13: P09 step 19 finish measurements and PH08 closeout (0.8.0)

- **Date:** 2026-12-18
- **Reviewer:** Antigravity 1.6.0, Gemini 4 Neon
- **Tested build revision:** `99ea27e18c97cc8589e6703270323436ca8d2fc3` (`tam-moon` 0.7.5; `0.8.0` changes only `VERSION`, architecture docs, roadmap/plan status, review, and work records — zero `src/`, `Makefile`, `tools/`, or `tests/` changes; R12 finding 7 skipped per Fred)
- **Scope:** P09 step 19 (`plans/P09-ffi-speed.md`). Verify all PH08 acceptance criteria: compare the four R6 FFI operations against `0.5.0`, repeat P06 verification and 6-pair alternating timings against both stock `lua` 5.5.1 and a scratch `0.7.0` baseline build (`4192587`), check `make bench` for non-FFI regressions >5%, and close PH08.

## Summary

**Verdict: PH08 accepted and closed at `0.8.0`.** All four R6 FFI operations take **2.2%–10.5%** of their `0.5.0` time (well below the one-third threshold), lifting the 17-benchmark geometric mean to **3.05x** vs stock `lua` 5.5.1 with no non-FFI benchmark regression >5%. On the repeated P06 workloads (unpacked cleanly from current `HEAD` with zero scratch edits, passing all unit tests and matching outputs/files byte-for-byte), the heavy PCRE2 FFI script **`lint-corpus.lua` sped up by 10.01%** vs `0.7.0` (6,202.3 ms -> 5,581.3 ms, winning 6/6 alternating pairs), while `build-index.lua` (-1.34%, 6/6) and `assemble-corpus.lua` (-0.67%, 5/6) also gained measurably within their ~4.3% FFI dispatch share. Stock `lua` 5.5.1 (using `build/lua55/ffi.so`) likewise gained ~10% on `lint-corpus.lua` from Step 16's `src/ffi/` optimizations, and `tam-moon` `0.8.0` remains faster in 6/6 pairs across all three corpus tasks (`assemble-corpus.lua` 1.76x, `build-index.lua` 1.74x, `lint-corpus.lua` 1.08x). `make test`, `make sanitize`, `make bench`, and `idol-check` all pass.

## Hardware, toolchain, and revisions

- **Host CPU:** AMD Ryzen 7 5700U with Radeon Graphics (`x86_64`, 16 logical CPUs)
- **Kernel:** Linux `7.3.5-arch1-1.1`
- **Compiler:** `cc (GCC) 16.2.1 20260810`
- **Reference interpreter:** unmodified Arch Linux `/usr/bin/lua` (`Lua 5.5.1`) with `build/lua55/{ffi,bit}.so`
- **Scratch revisions evaluated (unpacked via `git archive HEAD` outside every repository, zero scratch edits needed):**
  - `tam-bud`: `0f59d1f7e687f0790b30be4aaaa07a86f8466250`
  - `tam-alot`: `c310d4f509915bf1a77f57257408f73b9df8d91f`
  - `libtam`: `0766efc6235d2b9c6a74cac3a907072852db7aad`
  - `tam-moon` `0.7.0` baseline (scratch build): `419258736029065a7162d18686c23e021b7ebd15`
  - `tam-moon` `0.7.5` (`0.8.0` code): `99ea27e18c97cc8589e6703270323436ca8d2fc3`

## 1. R6 four-operation check (5,000,000 ops each)

| Operation | R6 `0.5.0` (s) | 1/3 target (s) | `0.8.0` (s) | Share of R6 | Speedup vs R6 | Pass |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `abs(x)` (cached `ffi.C.abs`) | 0.899 | 0.300 | 0.0948 | 10.5% | 9.5x | Yes |
| `strlen(s)` (cached `ffi.C.strlen`) | 1.013 | 0.338 | 0.1027 | 10.1% | 9.9x | Yes |
| `p.x = p.x + 1` | 1.087 | 0.362 | 0.0237 | 2.2% | 45.9x | Yes |
| `a[j] = a[j] + 1` | 1.039 | 0.346 | 0.0279 | 2.7% | 37.2x | Yes |

Note: indexing `ffi.C.abs` or `ffi.C.strlen` inside the loop without caching the function in a local runs in 0.5035s / 0.5079s for 5M ops, because `OP_GETFIELD` on the `ffi.C` library userdata goes through `__index`. Caching the C function in a local (as `tests/bench/bench.lua` and real hot loops do) hits the compiled call stub directly.

## 2. Microbenchmarks (`make bench`, 17 benchmarks)

Median of five runs (`make bench`, 2026-12-18). Geometric mean **3.05x** vs stock `lua` 5.5.1 (which also benefits from Step 16's `src/ffi/` optimizations on the six `ffi-*` rows).

| Benchmark | `tam-moon` 0.8.0 (s) | `lua` 5.5.1 (s) | vs `lua` | `0.7.0` vs `lua` | Regression >5%? |
| --- | ---: | ---: | ---: | ---: | --- |
| `calls` | 0.058 | 0.141 | 2.43x | 2.44x | No |
| `float-loop` | 0.035 | 0.324 | 9.23x | 9.32x | No |
| `sieve` | 0.049 | 0.147 | 3.03x | 3.03x | No |
| `fields` | 0.096 | 0.444 | 4.65x | 4.63x | No |
| `methods` | 0.290 | 0.707 | 2.44x | 2.33x | No |
| `closures` | 0.417 | 0.470 | 1.13x | 1.12x | No |
| `strings` | 1.628 | 1.567 | 0.96x | 1.01x | No (noise) |
| `patterns` | 0.129 | 0.127 | 0.99x | 1.02x | No |
| `sort` | 0.082 | 0.094 | 1.15x | 1.16x | No |
| `byte-scan` | 0.089 | 0.333 | 3.74x | 3.70x | No |
| `bits` | 0.069 | 0.253 | 3.69x | 3.67x | No |
| `ffi-int` | 0.040 | 0.150 | 3.75x | — | — |
| `ffi-str` | 0.041 | 0.139 | 3.44x | — | — |
| `ffi-member` | 0.010 | 0.272 | 27.80x | — | — |
| `ffi-array` | 0.011 | 0.271 | 24.19x | — | — |
| `ffi-new` | 0.062 | 0.075 | 1.21x | — | — |
| `ffi-string` | 0.074 | 0.090 | 1.22x | — | — |
| **Geometric mean** | | | **3.05x** | 2.37x (11) | |

## 3. Repeated P06 verification and alternating timings

### Correctness (stock `lua` 5.5.1 vs `tam-moon` `0.8.0`, zero scratch edits)

All unit tests and full commands ran unchanged on the unpacked `HEAD` trees and produced byte-for-byte identical stdout, stderr, exit status, and generated files:

- `libtam/tests/test_lua_lib.lua`: **9/9 ok** (exact match)
- `tam-bud/tests/test_lint_corpus.lua`: **57/57 ok** (exact match)
- `tam-bud/tests/test_build_index.lua`: **43/43 ok** (exact match)
- `tam-bud/tests/test_corpus_pipeline.lua`: **21/21 ok** (exact match)
- `assemble-corpus.lua` (cold, identical `--output` path): exit 0, exact stdout/stderr, `diff -qr` clean across all **3,022** output files.
- `lint-corpus.lua` (clean assembled corpus): exit 0, 0 B stdout, 0 B stderr in both runners.
- `build-index.lua` (cold): exit 0, exact stdout/stderr, byte-for-byte identical across all **10** generated index files (`coverage.json`, `index.anchors.tsv`, `index.json`, `index.kinds.tsv`, `index.parents.tsv`, `index.paths.tsv`, `index.search.tsv`, `index.skills.tsv`, `index.tsv`, `tldr/index.tsv`).

### Summary of 6-pair alternating timings (`CLOCK_MONOTONIC`, startup included)

Load average: `1.31` before verification; `2.80, 2.03, 1.56` at start of alternating corpus series, `1.15, 1.31, 1.45` at end (16 logical CPUs). Cold empty cache and output directories were recreated before every `build-index.lua` and `assemble-corpus.lua` run.

| Command | `lua` 5.5.1 median | `tam-moon` 0.7.0 median | `tam-moon` 0.8.0 median | `0.8.0` vs `0.7.0` | `0.8.0` vs `lua` 5.5.1 | Recommended runner |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `lint-corpus.lua` | 5,942.174 ms | 6,202.261 ms | 5,477.165 / 5,581.295 ms | **1.111x (-10.01%, 6/6)** | **1.085x (6/6)** | `tam-moon` |
| `build-index.lua` (cold) | 15,395.824 ms | 8,990.409 ms | 8,875.138 / 8,869.896 ms | **1.014x (-1.34%, 6/6)** | **1.735x (6/6)** | `tam-moon` |
| `assemble-corpus.lua` (cold) | 18,695.944 ms | 10,752.582 ms | 10,601.588 / 10,680.843 ms | **1.007x (-0.67%, 5/6)** | **1.764x (6/6)** | `tam-moon` |
| `tools/make-timer.lua wait /usr/bin/true` | 3.983 ms | — | 2.770 ms | — | 1.44x (-1.21 ms, 6/6) | `lua` (~1 ms delta) |

(For the three corpus commands, the first `0.8.0` median is from the `lua` vs `0.8.0` alternating series and the second is from the direct `0.7.0` vs `0.8.0` alternating series.)

### Raw alternating pair times (ms)

- **`lint-corpus.lua` (`tam-moon` 0.7.0 vs 0.8.0):**
  - `0.7.0`: `6186.874, 6332.359, 6212.034, 6403.009, 6148.055, 6192.488` -> median **6,202.261 ms**
  - `0.8.0`: `5589.032, 5517.345, 5514.618, 5675.738, 5589.057, 5573.558` -> median **5,581.295 ms** (6/6, **-620.966 ms / -10.01%**)
- **`lint-corpus.lua` (`lua` 5.5.1 vs `tam-moon` 0.8.0, `tools/compare-script`):**
  - `lua`: median **5,942.174 ms** vs `0.8.0`: median **5,477.165 ms** (6/6, `recommend tam-moon`)
- **`build-index.lua` cold (`lua` 5.5.1 vs `tam-moon` 0.8.0):**
  - `lua`: `15346.853, 15486.040, 15402.710, 15388.937, 15468.225, 15313.276` -> median **15,395.824 ms**
  - `0.8.0`: `9410.080, 9226.880, 8861.718, 8888.559, 8765.123, 8748.898` -> median **8,875.138 ms** (6/6, **1.735x**, saves 6.52 s)
- **`build-index.lua` cold (`tam-moon` 0.7.0 vs 0.8.0):**
  - `0.7.0`: `8959.864, 9068.014, 9017.237, 9110.539, 8963.581, 8947.547` -> median **8,990.409 ms**
  - `0.8.0`: `8949.722, 8776.570, 8912.902, 8821.296, 8852.818, 8886.974` -> median **8,869.896 ms** (6/6, **-120.513 ms / -1.34%**)
- **`assemble-corpus.lua` cold (`lua` 5.5.1 vs `tam-moon` 0.8.0):**
  - `lua`: `18507.634, 18740.799, 18699.367, 18599.108, 18708.596, 18692.520` -> median **18,695.944 ms**
  - `0.8.0`: `10596.871, 10754.407, 10606.304, 10587.159, 10716.666, 10553.781` -> median **10,601.588 ms** (6/6, **1.764x**, saves 8.09 s)
- **`assemble-corpus.lua` cold (`tam-moon` 0.7.0 vs 0.8.0):**
  - `0.7.0`: `10860.866, 10701.498, 10592.454, 10777.663, 10834.500, 10727.500` -> median **10,752.582 ms**
  - `0.8.0`: `10513.512, 10569.218, 10689.300, 10736.705, 10715.959, 10672.387` -> median **10,680.843 ms** (5/6, **-71.738 ms / -0.67%**)
- **`tools/make-timer.lua wait /usr/bin/true` (`tools/compare-script`):**
  - `lua`: median **3.983 ms** vs `0.8.0`: median **2.770 ms** (6/6; ~1.2 ms static-`ffi` delta, keep `lua` for short CLI wrappers)

## Findings

No defects found. All three P09 acceptance criteria pass:

1. **R6 four FFI operations <= 1/3 of R6 time:** Passed by wide margins (2.2%–10.5% of `0.5.0` time).
2. **Real P06 FFI scripts gain measurably:** Passed (`lint-corpus.lua` -10.01% in 6/6 pairs; `build-index.lua` -1.34% in 6/6 pairs; `assemble-corpus.lua` -0.67% in 5/6 pairs, matching the ~4.3% FFI dispatch ceiling measured in R7/R10).
3. **No other benchmark >5% slower; `make test` and `make sanitize` pass:** Passed.

## Limits

- Measured on one `x86_64` host (AMD Ryzen 7 5700U).
- `make sanitize` requires LeakSanitizer `ptrace` permission outside restricted sandboxes.
- R12 finding 7 (three optional non-functional cleanups in `src/jit/`) was intentionally skipped so `0.8.0` closes PH08 on the exact R12-reviewed `0.7.5` code.
