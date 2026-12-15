# P03: Baseline JIT (PH03)

- **Status:** not started
- **Goal:** compile every common instruction.

## Versions

- **0.3.0** Table fields with a remembered slot, array access, upvalues,
  method lookup, calls and returns.

## Acceptance

- At least 1.5x faster than plain Lua on the geometric mean of the ten
  benchmarks, and none more than 5% slower.
- The PH02 test modes still pass, and so does `make sanitize`.

## Dependencies

None added.

## Risks

- Generated code depends on Lua's table layout. Compile-time checks on
  the offsets catch a change in a new Lua version.

## Open points

None.
