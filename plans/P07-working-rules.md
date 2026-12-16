# P07: Working rules for the implementation steps

Plans P04, P05, P06, P09 and P10 are split into numbered steps. Do one step per
session in roadmap order. Follow step 14 with step 20. These rules hold
for every step. Where a rule and your own judgement differ, follow the
rule and say so in your report.

## Before you start

1. Read `AGENTS.md` in the parent folder, this file, `work/WHATNOW`,
   `arch/principles.md` and the plan of your step. Read nothing else until
   the step asks for it.
2. Run `git status --short` and `git log --oneline -3`. If files are
   modified that you did not modify, stop and report.
3. Claim the repository as `AGENTS.md` describes (`tam-work begin`).
4. Run `make test`. If it fails before you change anything, stop and
   report. Never start from a failing state.

## While you work

- Do only your step. If you see another problem, write it in your report.
- Do not edit these without Fred's word in this session:
  - `src/lua/`, except to add a library to `lua.c` when a step says so
  - `src/dynasm/`, `src/ffi/x64.c`, `src/ffi/x64.h`
  - `src/jit/tmj_loop_x64.dasc`, and `lvm.c` in particular
  - `tests/lua/`, `tests/luna/`, `tests/official.sh`, `tests/compare.sh`
  - any other repository, including the scripts we want to run
- Never make a test pass by weakening it: no deleted cases, no loosened
  comparisons, no added `SKIP`, no `-fno-sanitize` flags, no longer time
  limits. A failing test is information. Find the cause.
- Never use `pcall`, retries, sleeps or timeouts to hide a failure.
- Do not install packages, use the network, push, tag, or create a GitHub
  repository. Do not use `sudo` or `pkexec`.
- Do not copy code from LuaJIT, luna or the web. Read for behavior, then
  write your own. If copying is truly needed, stop and ask.
- C is C17 in the style of `src/jit/*.c`: 4 spaces, K&R braces, braces on
  every `if`, 80 columns, no warnings with `-Wall -Wextra -Wpedantic`.
- Comments say why, or state a contract. Do not narrate the code or the
  change. No emojis.
- Public text must not contain home-directory paths, session identifiers
  or names of private repositories.

## Facts about Lua's C API that are easy to get wrong

- `luaL_error` and `lua_error` never return; they `longjmp`. Memory from
  `malloc` that is not yet owned by a Lua object leaks. Allocate with
  `lua_newuserdatauv`, or give the memory an owner before anything can
  raise an error.
- Almost any API call that creates a value can raise an out-of-memory
  error or run the garbage collector. A value is safe only while it is on
  the stack, in the registry, or reachable from something that is.
- The pointer from `lua_tolstring` is valid only while that string is
  reachable.
- `lua_tolstring` changes a number into a string in place. Check
  `lua_type` first.
- Call `luaL_checkstack` before pushing a number of values that depends on
  the input.

## When you are done

1. Run `make test`, `make sanitize` and `make bench`. Investigate
   regressions over 5% against the previous build on the same hardware.
   Repeat close results. Use P10's real commands for final acceptance.
2. Bump `VERSION` when the roadmap milestone is accepted.
3. Update, in the same commit: the step's status line in the plan,
   `ROADMAP.md` if a phase finished, `work/WHATNOW`, a new work record
   `work/W<n>-<name>` in the form of `work/W3-calls`, and any `arch/` file
   your change made untrue.
4. Run `idol-check` from the neighbouring `tam-idol/tools/` on this
   repository.
5. Commit with `git commit -m '...' -- <paths>`, naming each path. Never
   `git add -A` or `git commit -a`. End the message with the trailers
   `AI-Tool`, `AI-Model` and `Co-Authored-By`, using the tool and model you
   really are. Look at `git log -1` for the form. Do not amend or rewrite
   commits.
6. `tam-work finish --note '...'`.

## Your report

End with exactly these headings, and keep it short:

- **Step and commit:** number, version, commit hash.
- **Checks:** for each of `make test`, `make sanitize`, `make bench` and
  `idol-check`, paste its last lines. If you did not run one, write "not
  run" and why.
- **Deviations:** everything you did differently from the plan.
- **Doubts:** what you are unsure of, with file and line.
- **Not done:** anything in the step you left out.

Do not write "all tests pass" without the pasted lines.

## When to stop and ask

Stop, leave the work uncommitted, and report if:

- the same test still fails after three different attempts to fix it;
- a fix needs a file from the list above;
- the plan contradicts what you see in the code;
- a test differs only with the JIT on. Reduce it to the smallest script
  you can, put that in your report, and do not change `src/jit/` unless
  your step is about the JIT.
