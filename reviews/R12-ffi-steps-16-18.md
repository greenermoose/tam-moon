# R12: P09 steps 16 to 18, the FFI speed work

- **Date:** 2026-12-18
- **Reviewer:** Claude Code, Claude Opus 5.5
- **Revision:** 0b655f1 (0.7.4)
- **Scope:** the `src/ffi/` and `src/jit/` changes of f71a3fd (step 16),
  bf616b6 (step 17) and 0b655f1 (step 18), read against the general FFI
  path they bypass. Not the vendored Lua or DynASM sources, nor the JIT
  work before PH08.

## Summary

No finding breaks a program. The compiled member, element and call paths
convert arguments and results exactly as `tmf_store` and `tmf_push` do,
refuse before changing any state, and the stack, errno and callback
handling holds up. Three small faults and two duplications were fixed
in 0.7.5 (W33). Two more ideas were left as they are.

## Findings

### 1. Stubs keep function arenas from being reused (medium)

- **Where:** `tmj_buildffistub` and `tmj_buildstubs` in
  `src/jit/tmj_x64.dasc`; `tmj_malloc` in `src/jit/tmj.c`
- **What:** both took code memory from the function arenas and never
  released it, so the arena holding them was never reused even after all
  its functions were gone. The shared entry stubs pinned one 256 KiB arena
  from startup; each call stub could pin another.
- **Evidence:** compiling and dropping 250 long functions per round, with
  a new call stub each round, mapped 768 KiB on 0.7.4 and 516 KiB with
  the fix. When stubs were made while functions were still live, 0.7.4
  grew by 768 KiB over 10 rounds and the fix by 256 KiB over 12, the rest
  being ordinary fragmentation. The numbers move with GC timing, so no
  test asserts them.
- **Fix:** `tmj_mallocperm` puts permanent code in 4 KiB arenas of its
  own, never reused; function arenas never hold it. Fixed in 0.7.5.

### 2. A callback stack error gets a line number on the fast path (low)

- **Where:** `fastffi` in `src/jit/tmj_helpers.c`
- **What:** `luaL_error` there runs with the Lua function as the current
  frame and adds `file:line:`; the general path raises from the C
  function's frame and adds nothing. In practice unreachable, since
  `fastffi` only calls with more than `LUA_MINSTACK` free slots.
- **Fix:** push the same message and raise it with `luaG_errormsg`.
  Fixed in 0.7.5.

### 3. The member cache hash is written twice (low)

- **Where:** `tmf_field_cached` in `src/ffi/cdata.c` and
  `cdata_resolve_member` in `src/jit/tmj_helpers.c`
- **What:** a change to one copy would make every compiled member
  access silently miss the cache and fall back to the slow path. Results
  stay right, so no test would catch it.
- **Fix:** `tmf_fcache_slot` and `tmf_fcache_find` in `src/ffi/ctype.h`,
  used by both. Fixed in 0.7.5.

### 4. Two argument placement paths in `tmf_callfun_st` (simplification)

- **Where:** `src/ffi/ffi.c`
- **What:** step 16 added the call plan beside the old placement loop,
  which then ran only for types with no plan, all of them errors.
- **Fix:** the plan is the only path; `tmf_noplan` raises the same errors
  in the same order (result type, then each argument converted in turn).
  Sign extension is one `tmf_sext`. Fixed in 0.7.5.

### 5. Scalar kinds worked out four times (simplification)

- **Where:** `cdata_read_scalar`, `cdata_write_scalar`, `ffi_eligible`
  and `ffi_int_size_ok` in `src/jit/tmj_helpers.c`
- **What:** each re-derived kind, size and signedness with its own
  nested switches.
- **Fix:** all go through `cdata_kind`, the mapping compiled code
  already uses. Fixed in 0.7.5.

### 6. Function pointer parameters disable the call stub (not changed)

- **Where:** `ffi_eligible`
- **What:** a C function taking a function pointer always takes the
  general path, even when passed a function pointer cdata.
- **Evidence:** the stub saves about 43 ns per call (`abs`: 62 ns with
  the JIT off, 19 ns on). One callback into Lua costs about 660 to
  990 ns, so a call that calls back would gain under 5%, less with more
  callbacks.
- **Decision:** left as it is; not worth the extra case.

### 7. Smaller points (not changed)

- `cold_cdata_get` repeats a three-line store per load kind; a shared
  tail would save about 40 lines of generator source.
- `TmjCell.tries` and `TmjCell.unused` are unused.
- `fastffi` restores `ci->top` after `luaL_checkstack` because that call
  raises it for a Lua frame; a comment would keep someone from removing
  the restore.
