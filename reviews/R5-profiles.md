# R5: Profiles of three real scripts

## Workloads

Measured with the 0.4.1 runtime code on an AMD Ryzen 7 5700U (x86-64),
using LuaJIT 2.1.1795877850 and perf 7.3.8-1. The corpus combines
tam-bud `e7b845d8630137c1c2ff8a74433f12ca2c3b4456` with its pinned
tam-alot `05f1620a049de8eabb74d2028d698d5be8256a2e` and libtam
`a5b61e1ebabe180b2d49117ef938ad6b55825788`. The input has 2,270
HTML pages and 724 TLDR pages.

- `lint-corpus.lua --root .` scanned the assembled corpus. It read the
  pinned HTML entity table and the command sources.
- `build-index.lua --root .` used the normal corpus pipeline and TLDR
  builder. Every run started with the same input and an empty cache.
  This measures cold indexing, including cache serialization.
- `make-timer.lua session pilot` ran a nested `run` stage around
  `/usr/bin/true`. This measures startup, process handling, ledger I/O
  and summary printing. The child command does negligible work.

The scripts and modules ran from scratch copies. The corpus and its
index, cache and lock files stayed in scratch, as did the timer's
ledger and wait files.

## Output comparison

- The linter matched byte for byte, including stderr and exit status.
  The real corpus was clean. An unknown entity added to one scratch
  page produced the same finding and status 1 in every runtime.
- The indexer initially failed to load in both tam-moon modes.
  `build-index.lua:300` assigned to a generic `for` loop variable,
  which is const in Lua 5.5. The scratch port uses a new local for the
  trimmed value. The change preserved LuaJIT output. All three modes
  produced identical corpus files, stdout, stderr and exit status.
  The cache files differed in JSON object-key order because
  `corpus_pipeline.lua:74` serializes with `sort_keys = false`.
  Each checksum matched its payload, and the decoded caches were equal.
- The timer needed no port edits. Stdout, stderr and exit status
  matched for success, child exit 7, nested sessions, and a stage
  containing a nested wait. Ledger times differed between runs because
  they measure elapsed time and monotonic clock intervals. The stage,
  exit code and interval count matched, and active time agreed with the
  sum of the intervals after the wait was subtracted.

## Wall time

Median of five independent invocations in seconds, with stdout discarded.

| Script | LuaJIT | tam-moon | tam-moon -joff |
| --- | ---: | ---: | ---: |
| lint-corpus.lua | 3.432 | 5.568 | 6.087 |
| build-index.lua | 4.016 | 34.317 | 40.856 |
| make-timer.lua | 0.00569 | 0.00513 | 0.00466 |

All three scripts depend on FFI, so plain Lua 5.5 has no entry. The timer
runs lasted only a few milliseconds and the individual times overlapped.

## Profiles

Recorded with `perf record -e cycles:u -F 1999` and ranked with
`perf report --sort symbol`, restricted to tam-moon processes. The
timer profile combines 100 invocations. Percentages are shares of
sampled user cycles. Anonymous executable mappings accounted for
9.10% of lint cycles, 21.20% of index cycles and 0.00% of timer cycles.
The tam-moon read/execute arenas accounted for 7.89%, 21.16% and 0.00%
respectively. The read/write/execute regex mappings accounted for the
remainder. The PCRE2 addresses in the table are offsets inside the
library itself.

| lint-corpus.lua | Cycles | build-index.lua | Cycles | make-timer.lua | Cycles |
| --- | ---: | --- | ---: | --- | ---: |
| PCRE2 `0x7f343` | 11.40% | `lua_isinteger` | 12.47% | `llex` | 7.28% |
| PCRE2 `0x7f553` | 6.64% | `tmj_h_call` | 10.76% | `internshrstr` | 3.88% |
| PCRE2 `0x7f34c` | 6.03% | `luaD_precall` | 10.53% | unresolved address 0 | 2.44% |
| `cfree` | 2.87% | `luaD_poscall` | 10.25% | `propagatemark` | 2.10% |
| `sweepgen` | 2.83% | `lua_tointegerx` | 7.11% | `luaK_dischargevars` | 1.73% |
| `luaS_new` | 2.63% | `tmj_h_trap` | 3.66% | `searchvar.isra.0` | 1.57% |
| `internshrstr` | 2.62% | `tmf_bxor` | 2.16% | `insertkey` | 1.56% |
| `malloc` | 1.73% | `lua_pushinteger` | 1.97% | `mainpositionTV.isra.0` | 1.54% |
| `tmf_store` | 1.33% | `tmf_ror` | 1.81% | `luaX_next` | 1.30% |
| `luaH_getstr` | 1.32% | `tmf_band` | 1.65% | `luaK_code` | 1.19% |

### Which steps the profiles support

- **Lint.** The three leading PCRE2 offsets account for 24.07%.
  `tmj_h_tforcall` and `tmj_h_getfield` together account for 0.20%.
  None of steps 8–10 directly targets the leading costs.
- **Index.** Step 10 has a candidate in the `bit` calls used by
  `tam.sha256`. XOR, rotate right and AND appear in the top ten.
  Call dispatch and integer conversion are also prominent. The flat
  profile cannot assign their full cost to those three operations.
  `tmj_h_tforcall` and `tmj_h_getfield` together account for 0.05%.
- **Timer.** Startup and parsing lead the sampled costs. The profile
  gives no case for steps 8–10.
