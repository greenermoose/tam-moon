# R1: FFI steps 1 to 4

- **Date:** 2026-12-15
- **Reviewer:** Claude Code, Claude Opus 5.5
- **Revision:** 91ed357 (0.3.5)
- **Scope:** `src/ffi/` except `x64.c`, `tests/ffi/`, against
  `plans/P04-ffi.md`. Changes since c86abb4.

## Summary

The structure follows the plan, and `make test` passes. But common
declarations fail to parse, table initialisers lose union values, and
`ffi.new("char[?]", n)` leaks. The shared tests miss these cases. Fix
findings 1 to 9 before step 5.

Each example below was run under tam-moon and `luajit`. They assume
`local ffi = require("ffi")`. Findings 1 to 14 were
fixed in 00ba798; reviews/R2-r1-fixes.md checks those fixes.

## Findings

### 1. Arrays of arrays do not parse (high)

- **Where:** `parse_declarator` in `src/ffi/cparse.c`
- **What:** the inner array has no layout yet when the outer needs it.
- **Evidence:** `ffi.cdef"typedef struct { int a[2][2]; } M;"` says
  "element type 'int[2]' is incomplete". `luajit` accepts it.
- **Fix:** lay out each array as it is built, innermost first.

### 2. Flexible array members do not parse (high)

- **Where:** `tmf_layout_rec` in `src/ffi/ctype.c`
- **Evidence:** `ffi.cdef"typedef struct { int n; char data[]; } F;"`
  says "member type 'char[]' is incomplete". In `luajit`, `sizeof` is 4.
- **Fix:** allow `[]` as the last member, with size 0.

### 3. A table initialiser wipes a union (high)

- **Where:** `tmf_storestruct` in `src/ffi/cdata.c`
- **What:** after storing one member it zeroes every member the table does
  not name. In a union those share the same bytes. No error is raised.
- **Evidence:** `ffi.cdef"typedef union { int a; double d; } U;"` then
  `ffi.new("U", {a=5}).a` gives 0; `luajit` gives 5. `{5}` also gives 0.
- **Fix:** clear the whole value once, then store only what is given. A
  positional table sets only a union's first member.

### 4. Initialisers ignore anonymous members (high)

- **Where:** `tmf_storestruct`, `tmf_inits`
- **Evidence:** with
  `typedef struct { int k; union { int i; float f; }; int z; } A;`,
  `ffi.new("A", {k=1,i=2,z=3}).i` gives 0, not 2, with no error.
  `ffi.new("A", 1, 2, 3)` raises an error; `luajit` accepts it.

### 5. Each `ffi.new` of a `[?]` type leaks (high)

- **Where:** `tmf_ffi_new`, the `tmf_copytype` call
- **What:** it makes a new `CType` each time, and types are never freed.
- **Evidence:** one million `ffi.new("char[?]", 64)` grew memory by
  125 MB after a full collection; `char[64]` grew it by 12 KB.
- **Fix:** keep the count in the cdata instead of in a new type. A cache
  by count still grows with each new size.

### 6. Byte buffers are refused where C strings are expected (high)

- **Where:** `tmf_ptrcompat`
- **Evidence:** `ffi.C.strlen(ffi.new("uint8_t[4]", 65, 66))` raises an
  error; `luajit` gives 2. `int *` to `unsigned *` fails the same way.
- **Fix:** integers of the same size match, whatever their sign. The plan
  said "the same pointed-to type", but decision 7 is to match `luajit`.

### 7. `ffi.copy` and `ffi.fill` add checks that break normal use (high)

- **Where:** `tmf_ffi_copy`, `tmf_ffi_fill`, `tmf_ffi_string`
- **Evidence:** `ffi.copy(buf, s, #s + 1)`, the usual way to copy the
  final zero, says "string is too short". Copying 5 bytes to a trailing
  `char data[1]` says it exceeds the destination. `luajit` allows both.
  `ffi.string(p, nil)` also fails here and works there.
- **Fix:** allow `#s + 1`; drop the bound on the destination; treat a
  `nil` length as absent. `ffi.string` of a trailing `char data[1]`
  holding "hello" gives "h" here and "hello" in `luajit`; the plan asked
  for that bound, so ask Fred before changing it. Fred
  chose LuaJIT's reading for trailing `[1]` members; done in 0.3.6.

### 8. Casts to an integer fail for arrays and NULL (high)

- **Where:** `tmf_storeint`
- **Evidence:** `ffi.cast("intptr_t", ffi.new("int[2]"))` and
  `ffi.cast("uintptr_t", nil)` raise errors. `luajit` gives the address
  and 0. NULL is `nil` here, so the second matters more than in `luajit`.

### 9. Negative enum values read as large positive ones (high)

- **Where:** `tmf_push`, which skips sign extension for `CT_ENUM`;
  `tmf_callfun` does the same for arguments
- **Evidence:** with `enum Neg { NM = -1, NZ = 0 };` in a struct member
  `e`, storing -1 and reading it gives 4294967295; `luajit` gives -1.
- **Fix:** record whether the enum has a negative value.

### 10. Other array initialisers differ (medium)

- A string that exactly fills an array is refused:
  `ffi.new("char[3]", "abc")`. The plan allows it: the final zero is
  stored only "if there is room". `luajit` also cuts longer strings.
- `{[0]=7, 8, 9}` gives 8, 9, 0; `luajit` gives 7, 8, 9.
- `ffi.new("int[2]", {1, 2, 3})` is accepted; `luajit` raises an error.
- `ffi.new("P[2]", {{1, 2}})` fills only the first struct; `luajit`
  fills both.

### 11. `const` can be dropped through `void *` (medium)

- **Where:** `tmf_ptrcompat`, `tmf_storeptr`
- **Evidence:** storing a `const char *` or a Lua string in a `void *`
  member works here and is an error in `luajit`. The plan's table allows
  a string for `void`, read as `const void`.

### 12. `ffi.sizeof("int[?]", 10)` gives `nil` (medium)

- **Where:** `tmf_sizeof` in `src/ffi/ffi.c`
- **What:** its comment says LuaJIT does not multiply by the count. For
  `[?]` it does: `luajit` gives 40.

### 13. The function cache saves little (medium)

- **Where:** `tmf_libindex`
- **What:** each `ffi.C.name` searches two tables and calls `dlsym`
  before it looks in the cache. Decision 5 asks for a table lookup.
- **Evidence:** W8 reports 0.53 s for a million `ffi.C.getpid()` calls
  and 0.24 s with the function in a local.
- **Fix:** look in the cache first.

### 14. Smaller differences (low)

- `getmetatable(ffi.new("int[1]")).__index(1, 2)` crashes: metamethods
  do not check argument 1. Check it, and set `__metatable` to "ffi".
- `tmf_asdata` pops one value too many for a userdata with no metatable.
  Found by reading; not reproduced.
- `ffi.load("c")` and `ffi.load("m")` fail where `libc.so` is a linker
  script. `luajit` reads the script.
- `void` functions return one `nil`; `luajit` returns nothing.
- `void *` values cannot be ordered with `<`.
- `ffi.new("uint64_t[1]", 2^63)` raises an error, as the plan says;
  `luajit` accepts it.
- `long double` is stored as an 8-byte `double` in 16 bytes, so C reads a
  wrong value. `luajit` refuses it. Raise an error.
- Type names leave out `const`, so a `const` error names the same type
  twice.

## For step 5

`ffi.C.f` is a Lua closure, so passing it as a function pointer would use
up a callback slot. Recognise `tmf_ccall` closures and pass the C address.

## Limits

- `make test`, `make sanitize` and `idol-check` were run and passed.
- `make sanitize` prints three "Aborted" lines. They are
  `tests/luna/1013_unpack_at_the_limit.lua`, once per JIT mode. Plain Lua
  5.5.1 built with `-DLUAI_ASSERT` stops at the same assertion in
  `lapi.c`, so it is not from this work. It does mean the sanitizer run
  checks nothing in that program.
- `make bench` was not run: work on the fixes had started in the checkout.
- The parser was read, not fuzzed further. Declarations from real scripts
  were not tried; that is step 6.
