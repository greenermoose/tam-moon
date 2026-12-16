# R9: LuaJIT and Lua 5.1 habits across Tamlinux repositories

- **Date:** 2026-12-16
- **Reviewer:** Antigravity, Gemini 4 Neon
- **Revision:** 56e6b53 (tam-moon 0.5.2, plus `tools/find-51-habits` for 0.5.3)
- **Scope:** P06 step 13. All 403 tracked Lua files (`*.lua` and executable extensionless scripts with a Lua `#!` line) across 13 neighbouring Tamlinux repositories, read from `git archive HEAD` copies outside every repository. `tam-moon` itself is excluded.

## Summary

`tools/find-51-habits` scanned 403 files across 13 repositories and produced identical output on repeated runs. It found **79 `sure` sites** across 51 unique files (14 `compile-for-assign`, 2 `compile-ll`, 49 `unpack`, 12 `loadstring`, 2 global `bit`, and 0 for every other removed global or library function) and **1,512 `look` sites** (of which 166 are harmless `div-floor`). Four verification checks caught two bugs in the first draft of the tool (second generic-`for` variables marked read-only, and `tv == "cdata"` missed when `type()` was stored in a variable); both were fixed in the tool and covered by regression tests before recording the final counts below. Across all 13 repositories, an estimated **95 to 110 places** actually need edits for Lua 5.5, plus whatever runtime-only differences (NULL pointers, 64-bit integer wrap, float printing) show up when running each repository's test suite.

## Commits scanned

| Repository | Commit | Lua files |
| --- | --- | ---: |
| `libtam` | `0e16857` | 19 |
| `tam-alot` | `48f96a6` | 39 |
| `tam-bud` | `1d3de22` | 88 |
| `tam-clam` | `9face65` | 5 |
| `tam-dump` | `cec098a` | 1 |
| `tam-edit` | `d59dfcc` | 2 |
| `tam-glot` | `e21b413` | 7 |
| `tam-hide` | `8c1af73` | 1 |
| `tam-idol` | `1c9fcc1` | 1 |
| `tam-keys` | `bedd473` | 1 |
| `tam-pane` | `0092f4f` | 25 |
| `tam-stem` | `769b5e4` | 102 |
| `tam-twig` | `89258f8` | 112 |
| **Total** | | **403** |

## Counts per repository and row

### Group: sure (always needs an edit)

| Row | libtam | tam-alot | tam-bud | tam-clam | tam-dump | tam-edit | tam-glot | tam-hide | tam-idol | tam-keys | tam-pane | tam-stem | tam-twig | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `compile-for-assign` | 0 | 1 | 5 | 1 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 3 | 3 | 14 |
| `compile-ll` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 2 | 2 |
| `compile-other` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `unpack` | 1 | 11 | 24 | 2 | 0 | 0 | 2 | 0 | 0 | 0 | 0 | 7 | 2 | 49 |
| `loadstring` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 12 | 0 | 12 |
| `setfenv` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `getfenv` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `bit` | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 1 | 2 |
| `module` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `newproxy` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `gcinfo` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `math-gone` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `table-gone` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `package.loaders` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `jit` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `luajit-ext` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `collectgarbage-gone` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **Subtotal** | **1** | **12** | **30** | **3** | **0** | **1** | **2** | **0** | **0** | **0** | **0** | **22** | **8** | **79** |

### Group: look (a person must read it)

| Row | libtam | tam-alot | tam-bud | tam-clam | tam-dump | tam-edit | tam-glot | tam-hide | tam-idol | tam-keys | tam-pane | tam-stem | tam-twig | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `div` | 5 | 4 | 5 | 1 | 0 | 6 | 1 | 0 | 0 | 0 | 1 | 31 | 115 | 169 |
| `div-floor` (harmless) | 4 | 1 | 4 | 0 | 0 | 1 | 1 | 0 | 0 | 0 | 0 | 29 | 126 | 166 |
| `pow` | 3 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 8 | 25 | 37 |
| `format-int` | 12 | 49 | 118 | 11 | 0 | 1 | 11 | 0 | 4 | 0 | 9 | 39 | 167 | 421 |
| `tonumber-1` | 42 | 26 | 77 | 3 | 0 | 6 | 6 | 0 | 7 | 0 | 2 | 100 | 373 | 642 |
| `os.execute-used` | 1 | 1 | 1 | 1 | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 4 | 17 | 26 |
| `close-used` | 4 | 2 | 12 | 2 | 1 | 2 | 3 | 0 | 0 | 3 | 1 | 4 | 10 | 44 |
| `table.insert-3` | 0 | 0 | 2 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 2 | 4 |
| `type-cdata` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 3 | 3 |
| `unpack-compat` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| **Subtotal** | **71** | **83** | **220** | **18** | **1** | **16** | **23** | **0** | **11** | **3** | **13** | **215** | **838** | **1512** |

### Group: not found by reading (a count of 0 is not safe)

The tool cannot find these by reading source code; they must be caught by running tests under `tam-moon`:

- NULL pointer used as a condition (`if ptr then`) or stored in a table (becomes `nil`)
- 64-bit integer wrap instead of 2^53 double precision
- Float digits printed (`0.1 + 0.2`, `tostring(10 / 2)`)
- Modulo by zero (`5 % 0`) and fractional integer arguments (`("x"):rep(1.5)`)
- `table.remove(t, i)` out of range

## Verification checks

### 1. Wrong finds (40 sampled finds, seed `20261216`)

Sampled 40 finds across all non-empty rows (at least two per row), and read each find in its source file:

- **`sure` (12 sampled):** 0 wrong (2 `bit`, 3 `compile-for-assign`, 2 `compile-ll`, 3 `loadstring`, 2 `unpack`).
- **`look` (28 sampled):** 0 wrong (3 `close-used`, 2 `div`, 2 `div-floor`, 5 `format-int`, 2 `os.execute-used`, 2 `pow`, 2 `table.insert-3`, 10 `tonumber-1`).

An earlier run before the fixes in Check 3 had false positives in `compile-for-assign` from table constructor keys (`{ src = src, lines = lines }` misread as a multi-assignment) and from assigning to the second variable of a generic `for` loop (`for _, pkg in ipairs(...) do pkg = trim(pkg)`), which is legal in Lua 5.5 because only the first loop variable is `<const>`. Both were fixed in `tools/find-51-habits` and regression-tested in `tests/tools/habits.lua`.

### 2. Missed finds (`grep -w` vs tool for every `sure` name)

Every zero-count `sure` name (`setfenv`, `getfenv`, `newproxy`, `gcinfo`, `math.pow`, `log10`, `cosh`, `sinh`, `tanh`, `maxn`, `getn`, `loaders`, `jit`, `table.new`, `table.clear`, `string.buffer`, `setpause`, `setstepmul`) had 0 `grep` hits across all 403 files. The four names with `grep -w` hits:

- **`unpack`:** 53 `grep -w` lines vs 49 tool finds. The 4 excluded lines are 2 uses of a local variable named `unpack` in `tam-stem/src/desktop/install-stem.lua` (lines 93–94) and 2 string literals embedding test fixture Lua code (`unpack(arg)`) in `tam-stem` tests (`test_notification_send.lua:24`, `test_handlers.lua:19`). Those 2 embedded fixture strings will also need `table.unpack` when their tests run under `tam-moon`.
- **`loadstring`:** 13 `grep -w` lines vs 12 tool finds. The 1 excluded line is the string literal `"loadstring"` in a denylist in `tam-stem/src/commands/tam-theme-payload/tests/test_theme_payload.lua:824`.
- **`bit`:** 533 `grep -w` lines across 85 files vs 2 tool finds. 82 files declare `local bit = require("bit")`; 1 file (`tam-bud/tests/test_glossary_index.lua`) matches `"64-bit"` in strings; the remaining 2 (`tam-bud/tools/lib/test_lib.lua:45` and `tam-twig/src/commands/tam-desktop-mode/tests/test_desktop_mode_headless.lua:91`) are the 2 global `bit` finds.
- **`module`:** 107 `grep -w` lines vs 0 tool finds. All 107 are local variables, parameters, fields, strings, or comments (no calls to Lua 5.1's `module(...)`).

### 3. Compiling (compare with R8)

Matches R8 exactly: **389 of 403** files compile cleanly under `tam-moon`'s `load()`.

- **13 files** fail on assigning to a `for` control variable (`compile-for-assign`), with **14 total sites** because `tam-stem/src/commands/tam-fleet/tam-fleet` has two (lines 669 and 670).
- **1 file** fails on `LL` integer literals (`compile-ll`), with **2 total sites** (`tam-twig/src/commands/tam-desktop-mode/tam-desktop-mode-helper`, lines 399 and 404).
- **0 files** fail for any other reason (`compile-other`).

### 4. Manual reading of `look` rows (`os.execute-used`, `close-used`, `type-cdata`, 20 `div`)

- **`os.execute-used` (all 26 read):**
  - **10 definitely break:** 8 compare `os.execute(...) == 0` (always false when Lua 5.5 returns `true`), `tam-twig/src/desktop/protocol-shadow:448` treats `nil` failure as exit code `0`, and `tam-twig/src/desktop/virtual_input.lua:357` treats `true` success as exit code `1`.
  - **9 partially work but lose exact non-zero exit codes:** 7 plugin scripts using `decode_status(st)` plus `tam-twig/tests/check-live:195` and `tam-twig/tests/test-battery:176` map `true` to `0` and `nil` to `1` or `127`, losing the 3rd return value (`code`).
  - **7 already work:** 7 copies of `tam_test/process.lua:67` check `status == 0 or status == true`.
- **`close-used` (all 44 read):** **0 need edits.** 30 are `io.open` handles (which still return `true` on success), 9 are custom `pty:close(...)` methods, 3 are `tp.dsp.close()` compositor bindings, and 2 are POSIX `C.close(fd)`. None are `io.popen` handles.
- **`type-cdata` (all 3 read):** **3 of 3 need edits.** All three (`tam-desktop-mode-helper:156`, `tam-macro:155`, `tam-session-bench:155`) are JSON encoders checking `if tv == "cdata" then return tostring(v) end`, which will raise an unsupported-type error on `userdata` under `tam-moon`. (Checking `grep -w cdata` caught these after the first draft only looked for direct `type(x) == "cdata"`; the tool was updated to flag any `== "cdata"` / `~= "cdata"`.)
- **`div` (20 of 169 sampled, seed `20261217`):** **0 of 20 need edits.** All 20 are genuine floating-point calculations (RGB `/ 255`, nanosecond/microsecond/millisecond time conversions, percentages, MiB conversions, and similarity ratios).
- **`table.insert-3` (all 4 read):** **0 of 4 need edits.** All four insert at index 1 or 2 of non-empty argument/candidate lists.

## Estimate of places needing edits

- **Confirmed static edits:** **92 to 103 sites** across the 13 repositories:
  - 79 `sure` finds (across 51 files)
  - 2 embedded Lua strings in `tam-stem` test fixtures using `unpack(arg)`
  - 3 `type-cdata` checks in `tam-twig` JSON encoders
  - 10 definitely broken `os.execute` callers (+ 9 more if exact non-zero exit codes are preserved)
- **Remaining `look` rows not exhaustively read (`format-int`: 421, `tonumber-1`: 642, `pow`: 37, remaining `div`: 149):** most pass integers or decimal strings and will work unchanged, though a small number of `format-int` sites (if given a float) or `pow` sites (if formatted with `tostring`) may need `math.floor` or `//`. Expect roughly **100–120 total edit sites** across all 403 files before accounting for runtime-only differences (especially NULL pointer truthiness in FFI code).

## Limits

- `format-int`, `tonumber-1`, and `pow` were spot-checked in the 40-find sample, not read exhaustively.
- Runtime-only differences listed under "not found by reading" cannot be measured statically.
