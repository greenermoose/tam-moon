# P08: Prompts for the implementation steps

Give the worker one prompt per session and start a new session for each
step. The plans hold the detail, so the prompts stay short. Replace `N`
and the plan's name.

| Steps | Plan |
| --- | --- |
| 1 to 6 | `plans/P04-ffi.md` |
| 7 to 11 | `plans/P05-fast-paths.md` |
| 12 to 14 | `plans/P06-migration-pilot.md` |
| 15 to 19 | `plans/P09-ffi-speed.md` |

## Do a step

    Work in this repository, tam-moon. Read plans/P07-working-rules.md in
    full, then plans/P04-ffi.md in full. Do step N of that plan and
    nothing else. Follow the working rules exactly, including what you
    must not edit and when to stop. Before you write code, list the files
    you will add or change and the tests you will write. When you finish,
    commit and end with the report that the working rules describe.

## The next step: the size of the job

    Work in the tam-moon repository, in its existing clone on branch dev.
    tam-moon is Lua 5.5 with a JIT, meant to replace LuaJIT for Tamlinux
    scripts. Read ../AGENTS.md, plans/P07-working-rules.md and
    plans/P06-migration-pilot.md in full, then work/WHATNOW,
    reviews/R8-pilot-check.md and, for how a tool here is written,
    tools/collect-cdefs. Do step 13 of P06 and nothing else.

    This step writes a tool that reads Lua files and counts what must
    change for Lua 5.5. Change no code in src/ and nothing in any other
    repository; the tool reads copies made with git archive in your
    scratch folder. Follow the working rules, including what you must not
    edit and when to stop. The one Makefile change allowed is the new
    test stage that the plan names.

    Before you write code, list the files you will add or change, the
    rows in each of the three groups, and the tests. Write the tests
    first. A wrong count is worse than no count: if a check in the plan
    shows the tool is wrong, fix the tool, not the check.

    When you finish, record the results in reviews/R9-habits.md, add its
    line to reviews/README-reviews, set the version in VERSION and
    ROADMAP.md to 0.5.3, commit to dev without pushing, and end with the
    report that the working rules describe. Then stop. Do not start
    step 14.

## Continue a step that was not finished

    Work in this repository, tam-moon. Read plans/P07-working-rules.md in
    full, then plans/P04-ffi.md in full. Step N was started and not
    finished. Read git log, git status, git diff and work/WHATNOW to see
    how far it got. Uncommitted changes belong to this step. Run make
    test, tell me what is done and what is missing, then finish the step
    and nothing else. End with the report from the working rules.

## Fix what a review found

    Work in this repository, tam-moon. Read plans/P07-working-rules.md in
    full. Then read the review named below and fix each finding in it.
    For each one, first write a test that fails because of it, then fix
    the code. If you think a finding is wrong, do not change the code;
    explain why in your report. Run make test and make sanitize, commit,
    and list each finding with the test that covers it.
    Review: reviews/<name>

## Ask Claude to review

Give this to Claude after steps 4, 6, 7, 11, 14, 17 and 18, and whenever a report
has doubts or deviations.

    Review tam-moon's work since commit <hash>: steps <a> to <b>. The
    plan and rules are in plans/ and the worker's records are in work/.
    Run make test and make sanitize yourself. Check the steps against the
    plan, then look for wrong results, memory errors and weakened tests.
    Write findings to reviews/<name>, most serious first, each with a
    script that shows it. Do not fix them.

## Signs that a session has gone wrong

Stop it and start again with "Continue a step" if it:

- edits tests or the Makefile to make a failure go away;
- changes `src/lua/`, `src/jit/` or `src/dynasm/` during steps 1 to 6,
  except to add the two libraries in `src/lua/lua.c`;
- says it passed without showing the output;
- starts the next step by itself.
