# P03: Baseline JIT (PH03)

- **Status:** done, 2026-12-15
- **Goal:** compile every common instruction.

## Versions

- **0.3.0** Table fields with a remembered slot, array access, upvalues,
  method lookup, calls and returns.

## Acceptance

- At least 1.5x faster than plain Lua on the geometric mean of the ten
  benchmarks, and none more than 5% slower.
- The PH02 test modes still pass, and so does `make sanitize`.

## Result

Median of five runs on one machine. The mean of the ten benchmarks is
2.34x plain Lua, and none is slower. Calls run 2.5x, methods 2.4x, fields
4.9x and byte-scan 3.9x as fast.

## Dependencies

None added.

## Risks

- Generated code depends on Lua's table layout. Compile-time checks on
  the offsets catch a change in a new Lua version.

## Open points

None.
