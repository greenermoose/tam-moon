# Code taken from other projects

This file lists every piece of code tam-moon takes from another project.
An idea taken without its code goes in `ideas/`, not here.

## Lua 5.5.1

- **Project:** Lua, https://www.lua.org/
- **License:** MIT
- **Source:** all C sources and headers, from
  https://github.com/lua/lua at tag `v5.5.1` (7579fc9d)
- **Here:** `src/lua/`
- **Changes:** imported unchanged. Later edits are listed under "Edits to
  Lua" below. `onelua.c`, the manual and the makefile were left out.
- **Taken:** 2026-12-15

## The official Lua tests

- **Project:** Lua, as above
- **License:** MIT
- **Source:** `testes/` at the same tag
- **Here:** `tests/lua/`
- **Changes:** none
- **Taken:** 2026-12-15


## DynASM

- **Project:** LuaJIT, https://luajit.org/
- **License:** MIT
- **Source:** `dynasm/` at commit b82d612f: `dynasm.lua`, `dasm_x86.lua`,
  `dasm_x64.lua`, `dasm_proto.h`, `dasm_x86.h`
- **Here:** `src/dynasm/`
- **Changes:** none. `bit.lua` there is ours; it gives DynASM the few `bit`
  functions it needs under plain Lua 5.5.
- **Taken:** 2026-12-15

## Comparison programs from luna

- **Project:** luna, https://github.com/goliajp/luna
- **License:** MIT or Apache 2.0; we use MIT
- **Source:** `crates/luna-core/tests/diff_puc/5.5/` at commit a6549774
- **Here:** `tests/luna/` (509 programs, with their license)
- **Changes:** none. We compare our own JIT modes with each other.
- **Taken:** 2026-12-15
## Edits to Lua

- `lua.c`: `-v` names the tam-moon version first; `--version` is the
  same as `-v`.
- `lua.c`: `-j` options, `TAM_MOON_JIT`, and the `jit` module.
- `lobject.h`, `lfunc.c`: each function has a counter and its code.
- `lstate.h`, `lstate.c`: the JIT's state, and where a call returns to.
- `lvm.c`, `lvm.h`: the ways into compiled code; `forprep` and
  `pushclosure` are no longer private to the file.



## How to record a piece

One section per piece, newest last:

    ## <what it is>

    - **Project:** name and URL
    - **License:** the project's license
    - **Source:** file path in the project, and the commit it came from
    - **Here:** the file or files it now lives in
    - **Changes:** how it was rewritten or reshaped, and why
    - **Taken:** YYYY-MM-DD

Add the project's copyright notice to `COPYRIGHT` in the same commit.
When upstream fixes a bug in code we took, check whether our copy has
the same bug, and record what we did in `bugs/`.

## Lua fixes made after 5.5.1

Not taken yet. Review these before relying on the behavior they fix:

- b35736b9 wrong result for `(-0.0 - 0)`
- e8533201 wrong semantics in a numeric `for` loop with NaN
- edb82e92 tail calls not updating `extraargs`
- 15b2a781 calling `coroutine.close` while closing after an error
- 4f620271 a coroutine cannot close itself unrestrictedly
- 7e5df65b read after free when creating a type-error message
- 0accc329 `debug.getlocal` can do an invalid memory access
- cd5e9cb4 no memory-error message in `lua_pushvfstring`
- 84f4a376, 750892d8 overflow when reading hexadecimal floats
- 0b29f408 undefined behavior when applying a GC parameter
