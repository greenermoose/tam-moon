# P06: Migration pilot (PH06)

- **Status:** not started
- **Goal:** give Fred what he needs to decide whether Tamlinux scripts
  move from LuaJIT to tam-moon.

Read `plans/P07-working-rules.md` first. Nothing outside this repository is
changed. Scripts are ported in scratch copies only.

## What differs between LuaJIT and Lua 5.5

| In the script | In Lua 5.5 |
| --- | --- |
| `unpack(t)` | `table.unpack(t)` |
| `loadstring(s)` | `load(s)` |
| `setfenv`, `getfenv` | the `env` argument of `load` |
| `1ULL`, `1LL` | plain integers |
| `10 / 2` prints `5` | prints `5.0`; use `//` for whole numbers |
| `tostring(2^31)` is `2147483648` | `2147483648.0` |
| `string.format("%d", 2.5)` gives `2` | an error |
| integers are exact to 2^53 | integers wrap at 64 bits |
| `#arg`, `arg[0]` | the same |
| the global `bit` | `require("bit")`, or `&`, `\|`, `~`, `<<`, `>>` |
| assigning to a `for` variable | an error when compiling |
| `os.execute` returns a number | `true` or `nil`, a word, a number |
| `f:close()` after `io.popen` returns `true` | the same three values |
| `global` as a name | a keyword in some builds; rename it |
| `if ptr then` for a NULL pointer is true | `nil`, so it is false |
| a NULL pointer stored in a table keeps its place | the place is empty |
| `type(x) == "cdata"` | `"userdata"` |

Check a row with a one-line script in both runtimes before you rely on it.

## Step 12: the pilot (version 0.5.2)

Status: not started.

1. Use the ports from step 7: `lint-corpus.lua`, `build-index.lua` and
   `make-timer.lua`. Bring the copies up to date with their originals.
2. Run the originals' own tests against the copies where they have tests.
3. For `make-timer.lua`, time `make test` of this repository with the
   original and the copy, and compare the reports.
4. Record for each script: lines changed, what kind of change, whether the
   output is the same, and the median of five times under each runtime.
5. Give the scratch copy of `tam.sha256` a version that uses Lua 5.5's
   `&`, `|`, `~`, `<<` and `>>` instead of `bit` calls, and time
   `build-index.lua` with each. In R6 this took a cold build from 21.8 to
   8.7 seconds. Check that the digests are the same.

## Step 13: how big is the whole job (version 0.5.3)

Status: not started.

Write `tools/find-51-habits` (Lua 5.5). Given folders, it lists each place
in Lua files that matches a row of the table above, with file and line,
and a count per folder and row. It only reads. It must skip comments and
strings, so write a small tokenizer; do not match on raw text.

Run it over the neighbouring `tam-*` repositories. Check 30 random finds
by hand and report how many were wrong. Then try `tam-moon`'s `load` on
each Lua file without running it, and list those that fail to compile.

## Step 14: the report (version 0.6.0)

Status: not started.

`reviews/R6-migration.md`, at most two pages, for Fred:

- the times, in one table, and what a person would notice;
- what worked without changes and what needed edits;
- the size of the whole job, from step 13;
- risks, and what is still missing;
- anything slower under tam-moon than under LuaJIT, stated first.

Do not recommend a date, and do not start the migration.

**Then stop. Claude reviews, and Fred decides.**

## Acceptance

- The ported scripts behave the same as under LuaJIT.
- Times for plain Lua, LuaJIT and tam-moon are recorded.

## Dependencies

None added.

## Risks

- A habit the table misses. Compiling every file and comparing the output
  of the ported scripts find some of these, not all.

## Open points

- Whether to move every Tamlinux script from LuaJIT to tam-moon. Fred
  decides after the pilot.
