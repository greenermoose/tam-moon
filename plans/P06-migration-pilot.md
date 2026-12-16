# P06: Migration pilot (PH06)

- **Status:** in progress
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

Status: done (2026-12-16, W21, `reviews/R7-pilot.md`).

Measuring and porting only. Do not change `src/`. If a script is slow or
wrong under tam-moon, reduce it to a small case and report it.

**Set up.** Work in a scratch folder outside every repository, with these
side by side: `tam-bud`, `tam-alot` and `libtam`. Make each with
`git archive HEAD` from the neighbouring clone and note its commit. Do not
copy working files: other sessions may be editing them. The scripts find
libtam at `../libtam`, so check that your copy is the one loaded, not an
installed one. Use absolute paths, and stop if a path variable is empty.

**Port.** The scripts are `lint-corpus.lua` and `build-index.lua` from
`tam-bud/tools`, and `tools/make-timer.lua` from this repository.

1. Port the copies, keeping them able to run under `luajit`. R5 needed one
   edit: `build-index.lua` assigns to a `for` variable near line 300.
2. Run the originals' own tests against the copies where they have tests.
3. Write a second `tam/sha256.lua` for the libtam copy that uses Lua 5.5's
   `&`, `|`, `~`, `<<` and `>>` instead of `bit`. Keep values between 0 and
   0xffffffff, and rotate by doubling the word first:
   `local xx = x | x << 32`, then `(xx >> 7 ~ xx >> 18) & 0xffffffff`.
   LuaJIT cannot load this file, so keep the `bit` one for it. Check both
   against known digests and each other, for every length from 0 to 130
   bytes and one text over 1 MB.

**Measure.** Median of five runs each, under `luajit`, `tam-moon` and
`tam-moon -joff`, on a quiet machine.

4. The linter on an assembled corpus, and a cold build with `build-index.lua`,
   both as R5 describes. Time the build with each SHA-256.
5. The whole corpus build, which R6 timed. From the `tam-bud` copy, with a
   new empty cache folder and a new output folder for every run:

       <runtime> tools/assemble-corpus.lua --alot ../tam-alot \
           --cache-dir <new folder> --output <new folder>

   R6 had 4.5 seconds for LuaJIT, 21.8 for tam-moon, and 8.7 with the
   operators. The output files must be the same in every case.
6. `make test` of this repository, timed by the original timer under
   `luajit` and by the copy under tam-moon. Compare the two reports.
7. Profile the corpus build with the operators, as in step 7 of P05. Give
   the ten largest symbols, and say how much is FFI work (`tmf_*` and what
   they call). P09 needs this.

**Record** it in `reviews/R7-pilot.md`: for each script the lines changed,
the kind of change, whether the output is the same, and the times. Give the
commits used. State first anything slower than under LuaJIT.

Done when all of that is recorded, and `make test`, `make sanitize` and
`idol-check` pass. `make bench` is not needed, because no code changed.

## Step 13: how big is the whole job (version 0.5.3)

Status: not started.

Write `tools/find-51-habits` (Lua 5.5). Given folders, it lists each place
in Lua files that matches a row of the table above, with file and line,
and a count per folder and row. It only reads. It must skip comments and
strings, so write a small tokenizer; do not match on raw text.

Run it over the neighbouring `tam-*` repositories. Check 30 random finds
by hand and report how many were wrong. Then try `tam-moon`'s `load` on
each Lua file without running it, and list those that fail to compile.

R6 found 14 of 403 tracked files that do not compile: 13 assign to a `for`
variable and one uses an `LL` number. Explain any difference from that.

## Step 14: the report (version 0.6.0)

Status: not started.

`reviews/R8-migration.md`, at most two pages, for Fred:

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
