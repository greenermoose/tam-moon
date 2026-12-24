# tam-moon roadmap

Write one Lua 5.5 script and run it unchanged under stock `lua` or
`tam-moon`. Retire LuaJIT dependencies. Choose the faster correct
runner for each script on representative workloads.

- **Current version:** `0.9.0` (branch `dev`)
- **Progress:** 9 of 9 phases done.
- **Versioning:** each phase ends at a minor version; patch versions are
  fixes and steps inside a phase.

## Phase summary

| Phase | Versions | Goal | Plan | Status |
| --- | --- | --- | --- | --- |
| **PH01** | 0.0.0–0.1.0 | Standard repository; plain Lua 5.5.1 builds and passes its tests | [P01-foundation.md](plans/P01-foundation.md) | Done (2026-12-15) |
| **PH02** | 0.2.0 | Prove the JIT on arithmetic and loops, or stop | [P02-proof.md](plans/P02-proof.md) | Done (2026-12-15) |
| **PH03** | 0.3.0 | Complete the baseline JIT | [P03-baseline-jit.md](plans/P03-baseline-jit.md) | Done (2026-12-15) |
| **PH04** | 0.4.0 | FFI library and `bit` module | [P04-ffi.md](plans/P04-ffi.md) | Done (2026-12-15) |
| **PH05** | 0.5.0 | Speed up what real scripts need | [P05-fast-paths.md](plans/P05-fast-paths.md) | Done (2026-12-16) |
| **PH06** | 0.6.0 | Compare unchanged Lua 5.5 scripts with both runners | [P06-migration-pilot.md](plans/P06-migration-pilot.md) | Done (2026-12-16) |
| **PH07** | 0.7.0 | Prove compatibility, installation and a real speedup | [P10-runner-acceptance.md](plans/P10-runner-acceptance.md) | Done (2026-12-16) |
| **PH08** | 0.7.1–0.8.0 | Speed up FFI calls and cdata access | [P09-ffi-speed.md](plans/P09-ffi-speed.md) | Done (2026-12-18) |
| **PH09** | 0.9.0 | Run on ARM64 without the JIT, with the `ffi` and `bit` modules | None | Done (2026-12-24) |

## Decided

- 2026-12-17: Open PH08 ([P09](plans/P09-ffi-speed.md), FFI speed) with
  per-step versions `0.7.1` to `0.8.0` so each step advances `VERSION`.
- 2026-12-16: Port old LuaJIT code once to Lua 5.5. Choose runners
  outside the script. See [principles](arch/principles.md).

- 2026-12-15: Standardize on Lua 5.5 and build our own JIT for it.
- 2026-12-15: Start from the official Lua source, not from LuaJIT.
  LuaJIT packs values into 64 bits, which leaves no room for Lua 5.5's
  64-bit integers.
- 2026-12-15: Stop after PH02 if the JIT cannot double loop speed. It did: the float loop runs 9.4x and the
  sieve 3.4x as fast as plain Lua.

- 2026-12-15: P04 to P06 are split into steps for another agent to
  implement. Claude reviews at the stops the plans name.
- 2026-12-15: In P05, speed up the `bit` functions (step 10) and defer
  steps 8 and 9, because profiles of real scripts show no gain from them.
- 2026-12-16: Add a phase for FFI speed after the pilot, and take the fixes
  the Lua authors made after 5.5.1 (R6).
- 2026-12-15: In the FFI, C integers are plain Lua numbers and a NULL
  pointer is `nil`.

## Phases and milestones

### Phase PH01: Foundation (0.0.0–0.1.0) — [P01-foundation.md](plans/P01-foundation.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.0.0** | Standard repository from tam-idol 1.8.0 | Done (2026-12-15) |
| **0.1.0** | Lua 5.5.1 builds as `tam-moon` and passes the official tests; benchmarks | Done (2026-12-15) |

### Phase PH02: Proof (0.2.0) — [P02-proof.md](plans/P02-proof.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.2.0** | Hot functions and loops compile; loops at least 2x faster than plain Lua | Done (2026-12-15) |

### Phase PH03: Baseline JIT (0.3.0) — [P03-baseline-jit.md](plans/P03-baseline-jit.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.3.0** | Fields, arrays, upvalues, methods, calls and returns compile | Done (2026-12-15) |

### Phase PH04: FFI (0.4.0) — [P04-ffi.md](plans/P04-ffi.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.4.0** | `ffi` and `bit` cover what Tamlinux scripts use | Done (2026-12-15) |

### Phase PH05: Fast paths (0.5.0) — [P05-fast-paths.md](plans/P05-fast-paths.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.5.0** | What profiles of real scripts call for | Done (2026-12-16) |
| **0.5.1** | Fixes made to Lua after 5.5.1 ([B1](bugs/B1-lua-551-fixes.md)) | Done (2026-12-16) |

### Phase PH06: Lua 5.5 runner comparison (0.6.0) — [P06-migration-pilot.md](plans/P06-migration-pilot.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.5.2** | The pilot: scripts ported and timed ([R7](reviews/R7-pilot.md)) | Done (2026-12-16) |
| **0.5.3** | How much needs changing in all the scripts ([R9](reviews/R9-habits.md)) | Done (2026-12-16) |
| **0.6.0** | Report correctness and speed per script ([R10](reviews/R10-migration.md)) | Done (2026-12-16) |

### Phase PH07: Finish the two runners — [P10](plans/P10-runner-acceptance.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.6.1** | Stock Lua compatibility and regression tests | Done (2026-12-16) |
| **0.6.2** | Installed scripts work with either runner outside the checkout | Done (2026-12-16) |
| **0.7.0** | Confirm a repeatable real speedup and record the accepted revision ([R11](reviews/R11-acceptance.md)) | Done (2026-12-16) |

### Phase PH08: FFI speed (0.7.1–0.8.0) — [P09](plans/P09-ffi-speed.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.7.1** | Six FFI benchmarks in `tests/bench/`, medians vs stock Lua 5.5, and `perf` profiles | Done (2026-12-17) |
| **0.7.2** | Cheaper general FFI path in `src/ffi/` | Done (2026-12-17) |
| **0.7.3** | FFI struct members and array elements in compiled code | Done (2026-12-17) |
| **0.7.4** | C calls in compiled code | Done (2026-12-17) |
| **0.7.5** | Fixes and simplifications from the steps 16–18 review ([R12](reviews/R12-ffi-steps-16-18.md)) | Done (2026-12-18) |
| **0.8.0** | Repeat P06 measurements, update `arch/` and benchmark table ([R13](reviews/R13-ffi-speed.md)) | Done (2026-12-18) |

PH07 (0.7.0) remains the accepted compatibility baseline. On 2026-12-17
Fred opened PH08 to execute [P09](plans/P09-ffi-speed.md) with per-step
versions.

## How a milestone is done

A milestone is done when its acceptance checks in the phase plan pass
and Fred has tried the build. When it lands, bump `VERSION` and update
the phase plan's status and this roadmap in the same change.
