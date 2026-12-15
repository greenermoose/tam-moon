# R4: The fixes for R3, callbacks and real declarations

- **Date:** 2026-12-15
- **Reviewer:** Claude Code 2.1.347, Claude Opus 5.5. A Codex session that
  ended early found 3 and 6 first.
- **Revision:** d81cc98 (0.4.0)
- **Scope:** the changes since 7d198eb: the R3 fixes, and steps 5 and 6 of
  P04

## Summary

The R3 fixes are right, and `make test` passed. Callbacks worked in plain
cases, but their error handling did not. All findings are fixed in 0.4.1,
in the commit with this file. Each has a test except 5 and 6, which were
checked by hand.

## Findings

### 1. `pcall` in a callback misses a nested callback's error (high)

- **Where:** `tmf_callfun` in `src/ffi/ffi.c`
- **What:** an error was raised only when the outermost C call returned. A
  call made inside a callback returned 0 as if it had worked, so the code
  after it ran, and a `pcall` around it returned true. The error then came
  out of the outermost call, where nobody expected it.
- **Evidence:** "caught inside" and "not caught" in `tests/ffi/callback.lua`;
  `luajit` raises the error at the inner call.
- **Fix:** keep the pending error per C call.
- **Status:** fixed

### 2. Passing one function 33 times uses up all callbacks (high)

- **Where:** `tmf_storefunction` in `src/ffi/callback.c`
- **What:** each `C.qsort(a, n, size, compare)` took a new slot for good, so
  the 33rd call failed. `arch/ffi.md` said to reuse one function value,
  which did not help.
- **Evidence:** "same function" in `callback.lua`
- **Fix:** give the same function and type the same slot.
- **Status:** fixed

### 3. An error while reading arguments jumps over C frames (high)

- **Where:** `tmf_callback`
- **What:** arguments were read outside `lua_pcall`. A `long double`
  argument raised an error through the C caller's frames. The call depth
  was then never restored, so every later callback error was lost. Running
  out of memory there had the same effect.
- **Evidence:** "later error" in `callback-errors.lua`
- **Fix:** do everything that can raise an error in one `lua_pcall`.
- **Status:** fixed. Calling a C function that returns `long double` is now
  refused before the call.

### 4. Smaller faults in callbacks and `ffi.gc` (low)

- `ffi.errno()` in a callback did not see the `errno` that C had set.
- `ffi.gc(x)` with no second argument was accepted. `luajit` refuses it.
- `ffi.gc(C.f(), C.free)` raised an error when `f` returned NULL, because
  NULL is `nil` here. It now returns `nil`.
- **Status:** fixed

### 5. `collect-cdefs` skipped scripts and cut texts short (medium)

- **What:** it read only `*.lua` files, but many of our commands have no
  suffix. It also took `"int a;" .. name` as the text `int a;`.
- **Fix:** read the `#!` line; skip a text that is not all literal.
- **Status:** fixed. It now finds 100 files with 148 texts, not 76 with 104.
  All give the same answers as `luajit`.

### 6. A program that crashes in every JIT mode passed (medium)

- **Where:** `tests/compare.sh`
- **What:** it only compared the modes. `make sanitize` aborted in program
  1013 each time and reported 0 bad.
- **Cause of that abort:** not our code. `luaL_argerror` in Lua 5.5.1 pushes
  two values before it checks for stack room. They fit in the spare slots
  that Lua keeps, so only an assertion notices.
- **Status:** fixed. A signal is now a failure, and `make sanitize` skips
  program 1013 with the reason in the `Makefile`. `make test` still runs it.

### 7. Review numbers in P05 and P06 were taken (low)

- **What:** steps 7 and 14 were to write `R1-profiles.md` and
  `R2-migration.md`, but R1 and R2 exist.
- **Status:** fixed. They are now R5 and R6, and steps 7 to 10 moved up one
  patch version because this review took 0.4.1.

## Limits

- Callbacks from a thread that Lua did not start, and from signal handlers,
  were not tried. `arch/ffi.md` calls the latter unsafe.
- Running out of memory inside a callback was not tried.
- The generated code was not reviewed; nothing in it changed.
