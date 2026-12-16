# P05: Fast paths (PH05)

- **Status:** done. Steps 7, 10 and 11 are done, steps 8 and 9 are deferred.
  Hot inner loops already keep numbers in CPU
  registers, and calls between compiled functions are direct; both came
  earlier, in PH02 and PH03.
- **Goal:** speed up what real scripts spend their time on.

Read `plans/P07-working-rules.md` and `arch/jit.md` first. Do one step per
session. P04 must be done.

## How to change the JIT safely

A mistake here gives wrong answers, not error messages. So:

- The slow helpers in `src/jit/tmj_helpers.c` are C and are the right
  place for most gains. Change `src/jit/tmj_x64.dasc` only where a step
  says so. `tmj_loop_x64.dasc` is off limits.
- A helper must do exactly what `luaV_execute` in `src/lua/lvm.c` does for
  the same instruction, including what it leaves in `L->top`, when it
  saves `savedpc`, and that a normal C call needs `LUA_MINSTACK` free
  slots. Read that case before you write yours.
- Anything that can raise an error, allocate memory or call Lua code needs
  `SAVESTATE()` first. After it, the stack may have moved: recompute every
  `StkId`.
- In generated code `rbx`, `r12` to `r15` keep their meaning (see
  `tmj_x64.inc`). Other registers are free between instructions and are
  lost at every call. `BASE` is reloaded after each helper.
- DynASM replaces register names inside C expressions too. A variable or
  field called `xmm`, `al` or `dil` breaks the build in strange ways.
- Write the test first. It goes in `tests/programs/` and makes each guard
  of the fast path fail at least once after the code is hot.
- Each addition must earn its place: if it does not gain at least 5% on
  the script or benchmark that motivated it, remove it and say so.

## Step 7: measure real scripts (version 0.4.2)

Status: done (W16). See [R5](../reviews/R5-profiles.md), which includes the
review.

No optimizing in this step.

1. Copy these into a scratch folder outside every repository, with the
   modules and data they need: `tools/lint-corpus.lua` and
   `tools/build-index.lua` from the neighbouring `tam-bud`, and our own
   `tools/make-timer.lua`. Never run them where they could write into
   `tam-bud`; check what they write before the first run.
2. Port the copies: 5.1 habits are listed in `plans/P06-migration-pilot.md`.
   Keep the copies able to run under `luajit` as well, if that is
   possible.
3. Check that their output is byte for byte the same under `luajit` and
   `tam-moon`. Explain each difference.
4. Time each with `lua5.5` (not for FFI scripts), `luajit`, `tam-moon` and
   `tam-moon -joff`: median of five runs, output to `/dev/null`.
5. Profile with `perf record` and `perf report --sort symbol`. Symbols
   inside generated code show only addresses; give their sum.
6. Write `reviews/R5-profiles.md`: the times, the ten largest symbols of
   each script, and which step below would help.

**Then stop. Claude reviews, and Fred chooses which steps below to do.**

## Step 8: `pairs` and `ipairs` loops (deferred)

Status: deferred. R5 shows no gain in real scripts. Do not start it unless
a new profile calls for it and Fred says so. Only `tmj_helpers.c`.

`tmj_h_tforcall` makes a full call for every item. `TmjState` already
holds the addresses of `next` and of the `ipairs` iterator.

- If `ra` is a light C function equal to `J->next`, `ra + 1` is a table,
  `L->hookmask` is 0 and there is stack room as in `fastcall`: copy the
  key, call `luaH_next`, and set `ra + 3` and `ra + 4`. Set missing results
  beyond those to nil, as `GETARG_C(i)` asks. At the end, `ra + 3` becomes
  nil.
- If it equals `J->ipairs_iter`, `ra + 1` is a table and `ra + 3` an
  integer: read the next item with `luaH_getint`. The counter is in
  `ra + 3`; `ra + 2` holds the closing value (`OP_TFORCALL` in `lvm.c`).
  If the item is empty and the table has a metatable, make the normal call.
- `luaH_next` raises an error for a bad key, so save the state first.

Test: all sizes of array and hash part, values set to nil while
iterating, assignment to existing fields, `break`, `__index` with
`ipairs`, `__pairs`, a replaced `next`, 1 to 5 loop variables, an invalid
key, and a hook set inside the loop.

Add benchmarks `pairs` and `ipairs` to `tests/bench/bench.lua`.

## Step 9: fields inherited through `__index` (deferred)

Status: deferred, for the same reason as step 8. `tmj_helpers.c`,
`tmj_x64.h` and `tmj_x64.dasc`.

`self()` in `tmj_x64.dasc` finds a method in the table that `__index`
names. Do the same for `OP_GETFIELD`, so that `object.default` is as fast.

- `tmj_cells` returns 2 for `OP_GETFIELD`. `C->ncells` grows by 2 there.
  The loop compiler counts with `tmj_cells` as well, so it stays right.
- Move the shared part of `self()` into one function that both use. Strings
  as receivers stay only in `self()`.
- `tmj_h_getfield` fills both cells as `tmj_h_self` does.

Test: copy the methods part of `tests/programs/calls.lua` and read plain
fields instead. Add `false` values, a value set to nil in the middle
table, and `rawset` on the object.

## Step 10: shortcuts for the `bit` functions (version 0.4.3)

Status: done (W18). R5 records the 19.004-second cold index median.

`src/jit/tmj_helpers.c`,
`src/ffi/bit.c` and a small new header, `src/ffi/bit.h`.

SHA-256 takes 28 of the 34 seconds of a cold index build, nearly all of it
in calls to `bit`. `fastcall` already does `string.byte` and `math.floor`
without a call. Add `tobit`, `band`, `bor`, `bxor`, `bnot`, `lshift`,
`rshift` and `ror`, and nothing else.

- **Finding them.** `bit` is loaded by `require`, after `find_functions` has
  run, so that cannot look them up. Make the eight functions in `bit.c`
  non-static, declare them in `bit.h`, and compare addresses. A script that
  replaces one then gets its own version.
- **Usual case only.** Every argument is an integer, and there is at least
  one, or two for the shifts and `ror`. For anything else, return 0 before
  changing anything: the normal call converts floats and strings and raises
  the errors.
- **Same results.** Reduce each argument to 32 bits, use only the low 5 bits
  of a shift count, and give a signed 32-bit result, as `bit.c` does.
  Rotating by 0 must not shift by 32. Extra arguments to `tobit`, `bnot`,
  the shifts and `ror` are ignored.
- **Nested calls.** In `bxor(ror(x, 7), ror(x, 18))` the last `ror` has
  `C == 0` (all results wanted) and `bxor` has `B == 0` (arguments up to
  `L->top`). `tmj_h_call` skips `fastcall` for both. Allow them:
  - if `B` is 0, the argument count is `L->top.p - ra - 1`;
  - if `C` is 0, set `L->top.p = ra + 1` after a shortcut succeeds, because
    the next instruction reads it;
  - if the shortcut refuses, `L->top` must be as it was.

  This also reaches `string.byte` and `math.floor`, so test them too.
- Keep the checks for hooks and stack room.

Test in `tests/programs/`, with each call hot before its guard fails:

- each function with floats, numeric strings, other wrong types, no
  arguments, missing and extra arguments;
- values at and beyond 32 bits, negative values, and shift counts of 0, 31,
  32, 33 and -1;
- 1 to 5 arguments to `band`, `bor` and `bxor`;
- nested calls as the last argument, in a `return`, in a table constructor
  and after `...`, with `string.byte` and `math.floor` as well;
- a nested call whose shortcut refuses;
- a function replaced at run time, and a hook set inside the loop;
- SHA-256 of short texts with known results.

Add a benchmark `bits` to `tests/bench/bench.lua`: a loop of nested `bxor`,
`ror` and `band`. Load `bit` with `require` inside the benchmark, and skip
it where that fails, because plain Lua has no `bit`. Check that
`tests/bench/run.lua` accepts the missing result.

Done when a cold index build, measured as in step 7, takes less than 20
seconds (it took 34), with the same output as before. The key order of the
cache file may differ. Add the new time to `reviews/R5-profiles.md`. A
prototype reached 18.6 seconds. If you miss the target, stop and report.

Update `arch/jit.md`, which names the functions that `tmj_h_call` does.

## Step 11: finish (version 0.5.0)

Status: done (W19). The step 7 measurements were repeated on a scratch
copy; see the step 11 retest section in `reviews/R5-profiles.md`.

Update `arch/jit.md`, `README`, the results table in `work/WHATNOW` and
`ROADMAP.md`. Repeat the measurements of step 7 and add them to
`reviews/R5-profiles.md`.

**Then stop. Claude reviews before P06.**

## Acceptance

- Every benchmark is at least as fast as in 0.3.0.
- Each addition is justified by a profile and a measured gain.
- `make test` and `make sanitize` pass.

## Dependencies

None added.

## Risks

- A shortcut that differs from the interpreter in a rare case. The tests
  for each guard exist for this.

## Open points

None. Fred chose on 2026-12-15: step 10 for `bit`, then step 11.
