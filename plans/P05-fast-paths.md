# P05: Fast paths (PH05)

- **Status:** not started
- **Goal:** narrow the gap to LuaJIT on calls and inner loops.

## Versions

- **0.5.0** Compiled functions call each other directly. Inner loops keep
  numbers in registers, with checks that fall back to baseline code.

## Acceptance

- Every benchmark is at least as fast as in 0.3.0.
- Profiles of real scripts justify each addition.

## Dependencies

None added.

## Risks

- Values in registers must be written back before anything can see the
  Lua stack: errors, hooks, garbage collection and coroutines.

## Open points

None.
