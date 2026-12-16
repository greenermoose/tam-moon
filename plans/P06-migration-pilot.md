# P06: Migration pilot (PH06)

- **Status:** done (2026-12-16)
- **Goal:** retire LuaJIT dependencies and select a runner for each
  Lua 5.5 script without changing the script when switching runners.

Fred clarified this on 2026-12-16. Step 12 records the earlier experiment.
Its separate sources and LuaJIT timings cannot decide which runner to use.
Step 13 identifies one-time porting work for legacy scripts. Keep the
pilot in scratch copies and leave the owning repositories alone.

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
| `0.1 + 0.2` prints `0.3` | `0.30000000000000004`; use `string.format` |
| `tonumber("0xffffffffffffffff")` is `1.8e19` | `-1` |
| `5 % 0` is NaN | an error |
| `("x"):rep(1.5)` and other fractions are cut to whole numbers | an error |
| `table.insert(t, i, x)` and `table.remove(t, i)` take any `i` | an error outside the list |
| `math.pow`, `log10`, `cosh`, `sinh`, `tanh`; `table.maxn`, `getn` | gone |
| `module`, `newproxy`, `gcinfo`, `package.loaders` | gone; `package.searchers` |
| `jit.os`, `jit.arch`; `table.new`, `table.clear`, `string.buffer` | not there |
| `collectgarbage("setpause")`, `("setstepmul")` | an error |
| an unknown escape such as `"\d"` is allowed | an error when compiling |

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

Status: done (2026-12-16, W23, `reviews/R9-habits.md`).

Write `tools/find-51-habits` in Lua 5.5 and run it over the neighbouring
repositories. It only reads. Change nothing in `src/`.

**What it does.** `tam-moon tools/find-51-habits FOLDER...` looks at each Lua
file under the folders: every `*.lua` file, and every executable file with
no suffix whose `#!` line names Lua. It skips `.git` and symbolic links. For
each find it prints `file:line: row: text`, then a table of counts per
folder and row. The output is the same on every run.

Each row belongs to one of three groups, and the output says which:

- **sure**: always needs an edit. The file does not compile, or it uses a
  name that is gone: `unpack`, `loadstring`, `setfenv`, `getfenv`, the
  global `bit`, and the rows marked "gone" or "not there".
- **look**: a person must read it. `/`, `^`, `%d` in a format, `tonumber`
  with one argument, `os.execute` and `close` with a result that is used,
  `table.insert` with three arguments, `type(x)` compared with `"cdata"`.
- **not found by reading**: a NULL pointer as a condition or in a table,
  integers that wrap, digits printed for a float. The tool cannot find
  these. List them once, under the counts, so nobody takes a count of zero
  as safe.

Split `look` by how likely a change is, where that is cheap: a `/` inside
`math.floor(...)` is harmless.

**How to read the code.** Write a small tokenizer; do not match on raw text.
Do not reuse the one in `tools/collect-cdefs` as it is: at a string it
cannot decode it drops the rest of the file without a word, and it splits
`1e-5`. Yours reports a file it cannot read to the end and exits with an
error. A name counts only when it is used as a global: not after `.` or
`:`, not a table key, not a local, parameter or function of that name.
`local unpack = table.unpack or unpack` already works, so count it apart.

**Compile.** Try `load` on each file, without running it. Remove the `#!`
line but keep its newline, so line numbers stay right. `load` stops at the
first error, so for a file that assigns to a `for` variable, look for more
after that: correct a copy in memory or find them with the tokenizer.

**Test.** Add `tests/tools/habits.lua` with small sources written in the
file: each row once as a find, and once in a comment, a string, a long
string and as a field name, where it must not be found. Add a stage for it
to `_test` in the `Makefile`, after "FFI". Change no other stage.

**Run it.** Other sessions edit the neighbouring clones, so do not read
their working files. Make a copy of each with `git archive HEAD` in the
scratch folder and note its commit. Leave out `tam-moon`, whose tests are
Lua's own. R8 found 403 files in 13 repositories this way: libtam,
tam-alot, tam-bud, tam-clam, tam-dump, tam-edit, tam-glot, tam-hide,
tam-idol, tam-keys, tam-pane, tam-stem and tam-twig.

**Check the results.**

1. Wrong finds: take 40 finds by a fixed random seed, at least two from each
   row that has any. Read each in its file. Report how many were wrong, for
   `sure` and `look` apart. Fix the tool if a kind of mistake repeats, then
   take 40 new ones.
2. Missed finds: for each name in `sure`, compare the tool's count with
   `grep -w`, and explain every difference.
3. Compiling: R8 has 389 of 403 files that compile, thirteen that assign to
   a `for` variable and one with an `LL` number. Explain any difference.
4. Of the `look` finds, read all for `os.execute`, `close` and `"cdata"`,
   and 20 for `/`. Say how many really need an edit.

**Record** it in `reviews/R9-habits.md`: commits, counts per repository and
row, the results of the four checks, and an estimate of how many places
need an edit. Put the list of finds nowhere in the repository.

Done when that is recorded, `make test`, `make sanitize` and `idol-check`
pass, and `VERSION` is 0.5.3. `make bench` is not needed.

## Step 14: the report (version 0.6.0)

Status: done (2026-12-16, W25, `reviews/R10-migration.md`).

Write `reviews/R10-migration.md` for Fred. For each step 12 command,
record the input, dependency revisions and any one-time changes needed
to run under Lua 5.5. Use a single Lua 5.5 source tree including SHA-256.
Provide ffi and bit to plain lua as described in README.

- Run the script's own tests under both runners. Compare exit status,
  stdout, stderr and generated files. Report any mismatch or missing
  dependency as a blocker to selection.
- Time identical commands in alternating order on a quiet machine.
  Include startup. Use tools/compare-script for repeatable commands.
  For corpus builds, start with equivalent fresh cache and output
  directories each time. Compare timer reports apart from elapsed times.
- Record both medians and the faster correct runner per script. Keep
  lua where there is no repeatable gain. Do not time live launches.
- Summarize the remaining LuaJIT dependencies from step 13. Identify
  whether profiles justify any optional FFI work in P09.

## Acceptance

Each command has shared source, matching results and timings under
stock Lua 5.5 and tam-moon, or an explicit blocker. No runner-specific
edits, deployment changes or LuaJIT dependency are part of the solution.

A documented blocker completes a report row only. Carry each unresolved
case into [P10](P10-runner-acceptance.md), the last required phase.
Proceed from step 14 to step 20. Steps 15–19 are optional.
