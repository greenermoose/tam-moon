# R2: The fixes for R1

- **Date:** 2026-12-15
- **Reviewer:** Claude Code, Claude Opus 5.5
- **Revision:** 00ba798 (0.3.5)
- **Scope:** the changes in `src/ffi/` and `tests/ffi/` since 9bb61d4

## Summary

The R1 examples that were wrong now match `luajit`, apart from enums,
which are half fixed (finding 3). `make test` and `make sanitize` pass.
The fixes added a heap overflow and an unsafe library search. Fix
findings 1 to 4 before step 5.

All findings were fixed in ed26887; reviews/R3-const-structs.md checks
those fixes. Examples assume `local ffi = require("ffi")`.

## Findings

### 1. Copying a `[?]` array writes past the new one (critical)

- **Where:** `tmf_storearray_n` in `src/ffi/cdata.c`, the
  `tmf_sametype` branch
- **What:** all `[?]` arrays of one element type now share a type, so the
  copy uses the source's size and ignores the destination's.
- **Evidence:** `ffi.new("int[?]", 2, ffi.new("int[?]", 1000, 7))` makes
  the sanitizer report a 4000-byte write past the block. `luajit` raises
  "cannot convert 'int [?]' to 'int [?]'".
- **Fix:** raise that error for `[?]` sources. Test under
  `make sanitize`, with a source larger than the 16 spare bytes.

### 2. `ffi.load` can load a library from the current folder (high)

- **Where:** `tmf_dlopen_script` in `src/ffi/ffi.c`, the `""` entry
- **What:** when a library is missing, a file of that name in the current
  folder is read as a linker script, and the library it names is loaded.
  A script run in an untrusted folder would run code from it.
- **Evidence:** with `GROUP ( /path/evil.so )` in `./libnosuchlib.so`,
  `ffi.load("nosuchlib")` ran the code in `evil.so`. `luajit` refuses.
- **Fix:** read a script only when `dlopen` found the file and rejected
  it. Its error gives the full path, as in "/usr/lib/libc.so: invalid ELF
  header". The folder list can then go.

### 3. Enums without negative values are now signed (medium)

- **Where:** `tmf_push`, `tmf_callfun`
- **What:** R1 finding 9 asked to record whether an enum has a negative
  value. Instead every enum became signed. W9 says `luajit` does this; it
  does not.
- **Evidence:** store -1 in a member of `enum P { B = 1 }` and read it:
  `luajit` gives 4294967295, we give -1. With
  `enum BigE { BE = 0xffffffff }`, `ffi.C.BE` is 4294967295 but a member
  set to it reads -1, so comparing the two fails.
- **Fix:** set `isunsigned` on an enum unless an enumerator is negative.

### 4. A library's metatable can still crash (low)

- **Where:** `tmf_libindex`, `tmf_libnewindex`
- **Evidence:** after `ffi.cdef"extern int environ;"`,
  `getmetatable(ffi.C).__index(5, "environ")` is a segmentation fault.
- **Fix:** check argument 1 with `luaL_checkudata`, and set
  `__metatable` as for cdata.

### 5. `ffi.C` functions convert to few pointer types (medium)

- **Where:** `tmf_storeptr`
- **Evidence:** `ffi.cast("void *", ffi.C.free)` and
  `ffi.cast("void (*)(void *)", ffi.C.abs)` raise errors; `luajit`
  accepts both. After step 5 the second would silently make a callback.
- **Fix:** with `cast`, use the C address for any pointer type.

### 6. Pointers to pointers differ (low)

- `const char **` accepts a `char *[1]`; `luajit` refuses it.
- `uint8_t **` refuses a `char *[1]`; `luajit` accepts it.

### 7. A test depends on timing (low)

- **Where:** "cache lookup fast" in `tests/ffi/r1.lua`
- **What:** it compares two measured times, so a busy machine can fail
  it. It passed in every run here.
- **Fix:** measure this in `tests/bench/`, not in `make test`.

### 8. Spare bytes hide small overflows (low)

- **Where:** `tmf_owned`, 16 bytes after the storage
- **What:** sanitizers no longer see writes up to 16 bytes past the end,
  ours included.
- **Fix:** remove them, and give the tests that overflow on purpose a
  buffer that is large enough.

## Limits

- `make bench` was not run. Step 6 still has to try the declarations in
  real scripts.
