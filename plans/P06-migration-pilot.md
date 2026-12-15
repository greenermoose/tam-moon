# P06: Migration pilot (PH06)

- **Status:** not started
- **Goal:** measure tam-moon on two real scripts.

## Versions

- **0.6.0** One pure-Lua script and one FFI script, ported in scratch
  copies. `tools/make-timer.lua` is the FFI candidate.

## Acceptance

- Both scripts behave the same as under LuaJIT.
- Times for plain Lua, LuaJIT and tam-moon are recorded.

## Dependencies

None added.

## Risks

- Lua 5.1 habits: `unpack`, `loadstring`, `setfenv`, `1ULL`, and floats
  that print as `1.0` where LuaJIT prints `1`.

## Open points

- Whether to move every Tamlinux script from LuaJIT to tam-moon. Fred
  decides after the pilot.
