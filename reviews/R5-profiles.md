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

## Review

- **Date:** 2026-12-15
- **Reviewer:** Claude Code 2.1.347, Claude Opus 5.5
- **Revision:** e430293 (0.4.2)
- **Scope:** this report and steps 8 to 10 of P05. `make test` and
  `make sanitize` passed. The index times were repeated and agree with the
  table. `make bench`, the linter and the timer were not repeated.

### 1. SHA-256 is most of the index time

- **Evidence:** a clock around `tam.sha256` gave 28.1 of 34.2 seconds, for
  3,071 calls and 40.3 MB. LuaJIT spends 0.4 of its 3.9 seconds there.
- **Trial:** a throwaway version of step 10 for eight `bit` functions cut
  the build from 34.6 to 18.6 seconds (one run each). The output was the
  same except for the key order of the cache file.
- **Nested calls matter.** Hashing 1 MB took 0.71 seconds before, 0.50 with
  shortcuts for calls with fixed arguments and results only, and 0.28 with
  open ones too. LuaJIT takes 0.01.
- **Status:** step 10 is rewritten for this.

### 2. Steps 8 and 9 have no case

- **Evidence:** their two helpers take 0.20% of the linter's cycles and
  0.05% of the indexer's. That leaves out the functions they call, but none
  of those stands out as a loop cost.
- **Status:** both steps are deferred.

### 3. Step 8 named the wrong slot (medium)

- **Where:** P05 step 8
- **What:** it looked for the `ipairs` counter in `ra + 2`. Lua 5.5 keeps it
  in `ra + 3`, so the shortcut would never have run, and no test would have
  failed.
- **Status:** fixed in the plan

## Step 10 cold index retest

On 2026-12-16 the same Step 7 fixture was copied to scratch. Each
invocation used fresh input with an empty cache and discarded stdout.
These are the wall times in seconds.

| Runtime | Runs | Median |
| --- | --- | ---: |
| 0.4.2 | 34.651, 34.227, 35.333, 34.330, 34.102 | 34.330 |
| 0.4.3 | 19.095, 18.924, 19.004, 19.024, 18.887 | 19.004 |

The median fell by 44.6%. Separate cold runs matched for generated
corpus files, stdout, stderr and exit status. Every cache payload
matched its checksum and both decoded to the same contents.

## Step 11 retest (0.5.0)

On 2026-12-16 the step 7 fixture was copied to scratch and all three
scripts were timed again: median of five independent invocations,
stdout discarded, each index run starting from fresh input with an
empty cache. The binary measured was the 0.4.3 code; 0.5.0 changes
no code, only the version and these records.

| Script | LuaJIT | tam-moon | tam-moon -joff |
| --- | ---: | ---: | ---: |
| lint-corpus.lua | 3.487 | 5.696 | 6.047 |
| build-index.lua | 4.136 | 19.195 | 41.170 |
| make-timer.lua | 0.00426 | 0.00388 | 0.00432 |

Runs behind the medians, in seconds:

- lint-corpus.lua: LuaJIT 3.552, 3.477, 3.444, 3.534, 3.487;
  tam-moon 5.696, 5.523, 5.565, 5.775, 5.795;
  -joff 6.047, 5.988, 6.047, 6.051, 6.141.
- build-index.lua: LuaJIT 4.208, 4.057, 5.181, 4.136, 4.064;
  tam-moon 19.053, 19.195, 19.222, 19.243, 19.083;
  -joff 41.934, 40.692, 41.336, 40.086, 41.170.
- make-timer.lua: LuaJIT 0.00567, 0.00370, 0.00413, 0.00445, 0.00426;
  tam-moon 0.00462, 0.00388, 0.00391, 0.00386, 0.00379;
  -joff 0.00564, 0.00508, 0.00391, 0.00335, 0.00432.

The cold index median agrees with the step 10 retest (19.195 against
19.004 seconds) and stays well under the 20-second step 10 target.
Lint and timer times are in line with step 7; the timer still runs
for a few milliseconds and its times overlap between runtimes.

Output comparison repeated the pilot runs for every script and
runtime. Lint stdout and stderr matched byte for byte in all three
modes, as did the timer's success, exit 7 and nested-session runs.
Index stdout, stderr and exit status matched, and the generated
corpus files were identical. The cache file again differed only in
JSON object-key order: each payload matched its checksum and all
three decoded to the same contents.

Profiles were repeated with `perf record -e cycles:u -F 1999` for the
linter and the indexer under tam-moon. The linter's leading symbols
are unchanged (the three PCRE2 offsets 0x7f343, 0x7f553 and 0x7f34c
at 11.92%, 7.37% and 6.87%); read/execute anonymous mappings were
8.13% of its samples. The indexer's leading symbol is now
`tmj_h_call` at 36.51%, which carries the bit shortcuts; the
individual `tmf_bxor`, `tmf_ror` and `tmf_band` symbols from step 7
no longer appear separately. Its read/execute anonymous mappings
were 33.85% of samples. No new step is proposed from these profiles:
the remaining index cost is call dispatch itself, and steps 8 and 9
stay deferred.
