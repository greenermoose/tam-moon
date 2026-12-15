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

## Edits to Lua

None yet.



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
