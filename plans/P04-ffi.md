# P04: FFI (PH04)

- **Status:** not started
- **Goal:** let scripts written for LuaJIT's `ffi` run on tam-moon.

## Versions

- **0.4.0**
  - `ffi`: `cdef`, `C`, `new`, `string`, `cast`, `errno`, `copy`,
    `sizeof`, `load`, `gc`, `arch`, `os`. Structs, unions, arrays,
    variadic functions and callbacks.
  - `bit`, with LuaJIT's signed 32-bit results.

## Acceptance

- Layouts and call results match LuaJIT for the same declarations.
- Calls into a C library built for the tests cover every argument class.

## Dependencies

None added. Calls use generated code, not libffi.

## Risks

- 64-bit C integers become Lua integers, where LuaJIT boxes them.
  `uint64_t` values above the signed range appear negative.

## Open points

None.
