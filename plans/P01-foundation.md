# P01: Foundation (PH01)

- **Status:** in progress; 0.0.0 landed 2026-12-15
- **Goal:** a tam-idol 1.8.0 repository whose `tam-moon` is plain Lua 5.5.1.

## Versions

- **0.0.0** The standard set of files and folders.
- **0.1.0**
  - Lua from tag `v5.5.1`, committed unchanged before any edit.
  - The official tests from the same tag.
  - Makefile with the standard targets, `sanitize` and `bench`.
  - Ten benchmarks, and later real scripts as they are ported.

## Acceptance

- `idol-check` passes.
- The official tests pass.
- `tam-moon --version` prints the tam-moon version and Lua 5.5.1.

## Dependencies

libc, libm and libdl. Nothing else at run time.

## Risks

- Lua fixes bugs after a release. `UPSTREAM.md` lists which later fixes
  we took; check it when Lua publishes a new version.

## Open points

None.
