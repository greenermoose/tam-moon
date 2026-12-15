# P02: Proof (PH02)

- **Status:** in progress
- **Goal:** show that compiling Lua 5.5 bytecode is worth it, or stop.

## Versions

- **0.2.0**
  - DynASM and an x86-64 backend.
  - Counters that find hot functions and loops.
  - Ways in and out of compiled code at any bytecode instruction.
  - Arithmetic, comparisons, moves, constants and `for` loops.
  - `-joff`, and a `jit` table with `on`, `off` and `status`.

## Acceptance

- The official tests pass with the JIT off, on, and compiling every
  function on first use.
- The float loop and the sieve run at least twice as fast as plain Lua.
  If they do not, work stops and Fred hears why.

## Dependencies

DynASM, copied into the repository. Our own plain Lua runs it, so
building does not need LuaJIT.

## Risks

- Wrong answers from compiled code. The tests compare results with the
  JIT on and off.

## Open points

None.
