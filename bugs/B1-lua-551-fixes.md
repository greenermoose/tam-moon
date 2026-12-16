# B1: Bugs of Lua 5.5.1 that later commits fixed

- **Status:** Fix available
- **Severity:** high
- **Affected versions:** 0.1.0 to 0.5.0
- **Fixed in:** 0.5.1
- **Reported:** 2026-12-15, in `UPSTREAM.md`
- **Found by:** R6

## What happens

The base, Lua 5.5.1, has bugs that the Lua authors fixed after the
release. Scripts saw these three most easily:

- `-0.0 - 0` gave `0.0`.
- `for i = 1, 0/0, -1` ran, though a NaN limit should stop it.
- A tail call reported the wrong number of extra arguments.

The others need rare conditions. Two of them read memory that was freed or
never set.

## Steps to reproduce

Run `tests/programs/lua-fixes.lua`. It fails on 0.5.0.

## Fix and verification

The commits listed under "Fixes made after 5.5.1" in `UPSTREAM.md`, with
the tests that came with them. `lua-fixes.lua` runs the visible cases in
hot code, in every JIT mode.

One behavior changes: a coroutine can close itself only where it could
yield. Elsewhere, such as in a `__close` method, `coroutine.close` now
raises "cannot close self when non-yieldable".
