# R6: PH05 at its close, and what still separates us from LuaJIT

- **Date:** 2026-12-16
- **Reviewer:** Claude Code 2.1.348, Claude Opus 5.5
- **Revision:** 86db17e (0.5.0)
- **Scope:** steps 10 and 11 of P05, and whether tam-moon is ready to
  replace LuaJIT. The FFI's own code was reviewed in R1 to R4.

## Summary

Steps 10 and 11 are right, and P06 can start. `make test` and
`make sanitize` passed and `make bench` agrees with the recorded table.
The language is in good shape. Speed is not there yet: the JIT does not
compile FFI work, and calls and methods are far behind LuaJIT.

## Checks

- **Random programs:** 3,000 generated programs ran with the JIT off, on
  and always. Eleven differed, only in the printed sign of a NaN, which
  Lua does not define.
- **Compiling real files:** `load` accepts 389 of 403 tracked Lua files
  from the neighbouring repositories. Thirteen of the others assign to a
  `for` variable and one has an `LL` number. Compiling does not show that
  a script behaves the same.
- **Running real files:** the two Lua test files of libtam pass.

## Findings

### 1. FFI work is never compiled (high)

- **Where:** `src/jit/`, which knows nothing of cdata; `tmf_asdata`,
  `tmf_index` and `tmf_callfun` in `src/ffi/`
- **What:** every C call, member and element goes through the general C
  path. No benchmark shows it.
- **Evidence:** seconds for five million operations, one run each:

  | Operation | tam-moon | LuaJIT |
  | --- | ---: | ---: |
  | `C.abs(x)` | 0.899 | 0.027 |
  | `C.strlen(s)` | 1.013 | 0.015 |
  | `p.x = p.x + 1` | 1.087 | 0.001 |
  | `a[j] = a[j] + 1` | 1.039 | 0.003 |

  Loops this small flatter LuaJIT. In a profile of the member loop,
  `luaS_new`, `lua_getmetatable` and a libc string comparison stand out:
  each access looks the cdata metatable up by its name.
- **Fix:** a phase for it.
- **Status:** planned as PH07, `plans/P09-ffi-speed.md`

### 2. Most of the index build's cost is how SHA-256 is written (medium)

- **Where:** the conclusion of R5 that the remaining cost is "call dispatch
  itself"
- **What:** the script calls `bit` functions. Lua 5.5 has operators for
  this, which the JIT compiles.
- **Evidence:** a version with operators hashes 4.2 MB in 0.17 seconds. The
  `bit` version takes 1.28, and 0.04 under LuaJIT. A cold build of the
  whole corpus gave the same files in every case:

  | Runtime | Seconds |
  | --- | ---: |
  | LuaJIT | 4.5 |
  | tam-moon, `bit` calls | 21.8 |
  | tam-moon, operators | 8.7 |

- **Fix:** use operators in the pilot port. LuaJIT cannot load them, so a
  shared library needs both versions until the move is over.
- **Status:** added to step 12 of P06

### 3. Calls and methods are far behind LuaJIT (medium)

- **Evidence:** `make bench`: LuaJIT is 4 times as fast on `calls` and
  `fields` and 20 times on `methods`. A loop with a call in it never gets
  loop code.
- **Status:** open. Decide after PH07 and a profile.

### 4. Fixes made to Lua after 5.5.1 are missing (high)

- **Where:** the list at the end of `UPSTREAM.md`
- **What:** they include a read after free and an invalid memory access.
- **Evidence:** `print(-0.0 - 0)` gives `0.0` instead of `-0.0`.
- **Status:** became B1, fixed in 0.5.1

## Limits

The linter and the timer were not timed again. The random programs use
no strings, coroutines or FFI.
