# R3: The fixes for R2, and const structs

- **Date:** 2026-12-15
- **Reviewer:** Claude Code, Claude Opus 5.5
- **Revision:** ed26887 (0.3.6)
- **Scope:** the changes since 07a2e09, and which pointer types convert
  to which

## Summary

All eight R2 findings are fixed, and `make test` and `make sanitize`
pass. Storing each of 30 pointer types in each other gave the same answer
as `luajit` in 896 of 900 cases. The rest led to findings 1 and 4.

Findings 1 and 2 are older than the R2 fixes. R1 and R2 missed them. Fix
both before step 5. All findings are open.

## Findings

### 1. A struct pointer is refused where C expects a const one (high)

- **Where:** `tmf_sametype_rec` in `src/ffi/ctype.c`; `pending_const` in
  `parse_specifiers`
- **What:** `const struct A` is a copy of `struct A`, and structs match
  only when they are the same object. So the two never match, though
  `tmf_sametype` promises to ignore `const`. Unions do the same.
- **Evidence:**

      local ffi = require("ffi")
      ffi.cdef[[
      struct ts { long s; long n; };
      int nanosleep(const struct ts *a, struct ts *b);
      ]]
      print(ffi.C.nanosleep(ffi.new("struct ts[1]"), nil))

  `luajit` prints 0; we raise an error. A `const struct ts *` value is
  refused too when that type was written out in two places.
- **Fix:** together with finding 2.

### 2. A const struct named before its definition stays empty (high)

- **Where:** `pending_const` in `parse_specifiers`
- **What:** the `const` copy is made while the struct is incomplete.
  Defining the struct later fills in the original, not the copy.
- **Evidence:**

      local ffi = require("ffi")
      ffi.cdef[[
      typedef const struct Late *LP;
      struct Late { int z; };
      ]]
      local v = ffi.new("struct Late", 3)
      print(ffi.cast("LP", v).z)

  `luajit` prints 3; we raise "has no member named 'z'".
- **Fix for both:** give a `const` copy of a struct, union or enum a
  pointer to the original type. Compare originals in `tmf_sametype`, and
  read members, size, alignment and completeness from the original. Use
  one helper for that, and check each use of `->fields`, `->complete`,
  `->size` and `->align`.
- **Tests:** shared with `luajit`: both examples, the same with a union
  and with a typedef of an unnamed struct, and a table of every pair of
  pointer types that prints which ones convert.

### 3. Alignment above 16 is ignored by `ffi.new` (low)

- **Where:** `tmf_owned`
- **Evidence:** of 2000 structs declared `aligned(32)`, 1294 were not at a
  multiple of 32. All were in `luajit`.
- **What else:** alignment to 16, which the plan requires, holds only
  because of the present size of `CData`. A new member could break it.
- **Fix:** compute the address from the type's alignment, with room for
  it in the allocation. Test 16 and 32.

### 4. Smaller differences (low)

- A pointer to one function type is refused as a pointer to another.
  `luajit` accepts it.
- `ffi.cast("uintptr_t", ffi.C.abs)` raises an error; `luajit` gives the
  address.
- Assigning one `char d[]` member to another copies nothing and says
  nothing; `luajit` raises an error.

## A correction to R2

R2 finding 7 said the old cache test compared two times. It compared two
sums, so it tested nothing. W10 is right about this.

## Limits

- `make bench` was not run. Step 6 still has to try the declarations in
  real scripts.
