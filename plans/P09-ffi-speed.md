# P09: FFI speed (PH08)

- **Status:** done (2026-12-18; PH08, versions `0.7.1`–`0.8.0`).
- **Goal:** make C calls and cdata access faster on real Lua 5.5 scripts.

Read `plans/P07-working-rules.md`, `arch/ffi.md`, `arch/jit.md` and "How to
change the JIT safely" in `plans/P05-fast-paths.md` first. Do one step per
session. P06 comes first: its report says which scripts matter.

R6 measured about 0.2 microseconds for each C call, member or element.
LuaJIT needs a few nanoseconds in a hot loop. Today all of them leave
compiled code and run the general C path.

Every step keeps these rules:

- A shortcut handles the usual types and refuses the rest before it
  changes anything. The general path then runs, and raises the errors.
- Results and messages stay the same. `tests/ffi/` runs in every JIT mode.
- Each gain must be at least 5% on the benchmark that motivated it, or the
  change is removed.

## Step 15: benchmarks (version 0.7.1)

Status: done (2026-12-17, W29). No optimizing in this step.

Add to `tests/bench/`: a call with an integer, a call with a string, a
struct member, an array element, `ffi.new` and `ffi.string`. They run under
tam-moon and plain Lua 5.5 with the shared modules. Compare each
result before accepting any timing. Record the table in `work/WHATNOW`,
and profile each with `perf`.

## Step 16: a cheaper general path (version 0.7.2)

Status: done (2026-12-17, W30). Only `src/ffi/`.

- `tmf_asdata` finds the two cdata metatables by name on every access, with
  a string lookup and a comparison. Keep their addresses in the state and
  compare pointers.
- Find a member by the address of its name string, in a small cache per
  struct type, instead of comparing text.
- Work out where each argument goes once per function type, not per call.
  Clear only the parts of the call record in use.

This helps code that is not hot too, which is most of what scripts do.

## Step 17: members and elements in compiled code (version 0.7.3)

Status: done (2026-12-17, W31; reviewed in R12, fixed in 0.7.5 / W33).

Add shortcuts to the helpers for `OP_GETFIELD`, `OP_SETFIELD`,
`OP_GETTABLE`, `OP_SETTABLE`, `OP_GETI` and `OP_SETI` when the object is a
cdata: integers up to 64 bits, `double`, `float` and `bool`. Then measure.
Only if the helper call itself is now the largest cost, emit the load or
store in `tmj_x64.dasc`, with the type remembered as field access does.

Cases to test, each hot before its guard fails: a different struct type, a
const member, a nested struct, an unaligned member, a NULL pointer, an
index that is a float, and a value that does not convert.

**Then stop. Claude reviews.**

## Step 18: C calls in compiled code (version 0.7.4)

Status: done (2026-12-17, W32; reviewed in R12, fixed in 0.7.5 / W33).

For a function with at most six integer or pointer arguments and an
integer, pointer or void result, generate one small stub per function type
that loads the registers and calls. `tmj_h_call` recognizes the closure and
uses it. Variadic functions, callbacks and everything else stay general.

`errno` is saved around the call as it is now. A callback may run Lua, move
the stack or raise an error during the call, so the stub keeps no stack
address across it.

**Then stop. Claude reviews.**

## Step 19: finish (version 0.8.0)

Status: done (2026-12-18, W34, `reviews/R13-ffi-speed.md`).

Repeat the P06 measurements. Update `arch/ffi.md`, `arch/jit.md` and the
results table.

## Acceptance

- The four kinds of work in R6 take at most a third of the time they took
  there, and the real FFI scripts of P06 gain measurably.
- No other benchmark is more than 5% slower.
- `make test` and `make sanitize` pass.

## Dependencies

None added.

## Risks

- A wrong type guard reads or writes the wrong memory. Sanitizers do not
  see inside generated code, so steps 17 and 18 end in reviews.

## Open points

- Step 15 `perf` profiles (W29) confirm that `luaS_new`, `luaH_getstr`,
  `tmf_asdata`, `lua_getmetatable`, and `luaV_equalobj` dominate
  `ffi-member`, `ffi-array`, and `ffi-new`; `tmf_state` registry lookups
  by string also show up in `ffi-int` and `ffi-str` alongside
  `tmf_callfun`/`tmf_call`. In `ffi-string`, `internshrstr` (25.8%) is
  Lua's own string interning cost.
- Calls and methods between Lua functions are also behind LuaJIT (R6,
  finding 3). Whether they get a phase is for Fred to decide later.
