# P05: Fast paths (PH05)

- **Status:** not started. Hot inner loops already keep numbers in CPU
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

Status: done (W16). See [R5](../reviews/R5-profiles.md). Review pending.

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

## Step 8: `pairs` and `ipairs` loops (version 0.4.3)

Status: not started. Only `tmj_helpers.c`.

`tmj_h_tforcall` makes a full call for every item. `TmjState` already
holds the addresses of `next` and of the `ipairs` iterator.

- If `ra` is a light C function equal to `J->next`, `ra + 1` is a table,
  `L->hookmask` is 0 and there is stack room as in `fastcall`: copy the
  key, call `luaH_next`, and set `ra + 3` and `ra + 4`. Set missing results
  beyond those to nil, as `GETARG_C(i)` asks. At the end, `ra + 3` becomes
  nil.
- If it equals `J->ipairs_iter`, `ra + 1` is a table and `ra + 2` an
  integer: read the next item with `luaH_getint`. If it is empty and the
  table has a metatable, make the normal call.
- `luaH_next` raises an error for a bad key, so save the state first.

Test: all sizes of array and hash part, values set to nil while
iterating, assignment to existing fields, `break`, `__index` with
`ipairs`, `__pairs`, a replaced `next`, 1 to 5 loop variables, an invalid
key, and a hook set inside the loop.

Add benchmarks `pairs` and `ipairs` to `tests/bench/bench.lua`.

## Step 9: fields inherited through `__index` (version 0.4.4)

Status: not started. `tmj_helpers.c`, `tmj_x64.h` and `tmj_x64.dasc`.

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

## Step 10: more library shortcuts (version 0.4.5)

Status: not started. `tmj_helpers.c`, `tmj.c` and `tmj_int.h`.

`fastcall` does `string.byte` and `math.floor`. Add only functions that
`reviews/R5-profiles.md` shows near the top. Likely ones: `string.sub`
with two integers, `string.char` with one, `type`, `select("#", ...)`,
`rawget`, `math.min` and `math.max` with two numbers.

For each: find it once by name in `find_functions`; handle the usual case
only; return 0 for anything else, before changing anything. One that
allocates, such as `string.sub`, must save the state and run the garbage
collector check as `OP_CONCAT` does. Errors must keep the same text, so
leave them to the normal call.

Test: each shortcut with every wrong type, missing and extra arguments,
and the function replaced by another at run time.

## Step 11: finish (version 0.5.0)

Status: not started.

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

- Which of steps 8 to 10 to do. Fred decides after step 7.
