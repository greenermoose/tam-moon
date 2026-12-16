# P10 — Run the same Lua 5.5 script with either interpreter

**Status** — Done, PH07 (0.7.0; steps 20, 21 and 22 done; see
[R11](../reviews/R11-acceptance.md)). Begin after the
[P06 pilot](P06-migration-pilot.md). This is the last required phase.

**Goal** — A caller can substitute tam-moon for stock Lua 5.5 without
changing the script, its inputs or its dependencies. Show where doing
that saves time. When the checks below pass, stop feature work.

## Step 20 — Prove compatibility (0.6.1) — Done (2026-12-16, W26)

Use unmodified stock Lua 5.5 on the supported x86-64 platform as the
reference. Record the exact patch level, compiler, build flags and
module revisions. The target is every valid Lua 5.5 source program
with its dependencies available. A finite suite cannot prove that
universally. Any reproducible incompatibility is a defect, even if the
affected command would be faster under plain Lua.

1. Add a repeatable stock-Lua comparison to the existing tests. Keep
   all JIT mode checks. Exercise script files, executable shebangs,
   stdin, `-e`, `-l`, `--`, arguments, environment handling, package
   search paths and modules loaded from a different working directory.
2. Run the official suite, language regressions, FFI tests and P06
   commands. Include errors, integer boundaries, coroutines, hooks,
   finalizers, callbacks, file I/O and native modules. For compiler
   controls and interpreter-specific probes, test the extension directly
   and cover the underlying Lua behavior with a portable case.
3. Compare exit and signal status, stdout, stderr, file contents and
   other observable effects in isolated fixtures. Control time, random
   seeds and external inputs. Explain each unavoidable variation such
   as the executable name in diagnostics. Preserve meaningful differences.
   Record which cases actually compiled.
4. Reduce each mismatch to a regression test, fix it and rerun all
   modes. If a compiler shortcut is wrong, fall back to the interpreter
   at that operation. Never rerun a script after it has produced effects.
   A missing module, unexplained skip or open compatibility bug blocks
   acceptance. A LuaJIT-only source needs a one-time Lua 5.5 port.

## Step 21 — Prove the installed pair (0.6.2) — Done (2026-12-16, W27)

- Build from a clean source tree without LuaJIT or Python. Replace the
  Python comparison helper with a Lua 5.5 or native tool. Preserve its
  argument, timing, failure and output checks. Test both recommendations,
  noisy results and mismatches without relying on machine speed.
- Stage install and uninstall under a temporary prefix with DESTDIR.
  Include the runner and the matching Lua 5.5 ffi and bit modules. Document
  how a caller finds them. Keep the system lua executable and other
  packages' modules intact. Verify removal touches only owned files.
- From outside the checkout with no build paths, run the same installed
  scripts through both absolute interpreter paths with identical module
  configuration. Include a pure Lua command, a native dependency and
  ffi callbacks. Verify plain Lua works with the tam-moon executable
  absent. Demonstrate changing only the caller's interpreter setting.
  Include the exact commands in README.

## Step 22 — Demonstrate a useful win and finish (0.7.0) — Done (2026-12-16, W28, [R11](../reviews/R11-acceptance.md))

Repeat P06 on the exact build from step 21. Include a short command and
a real compute-heavy task. Verify results before timing. Include startup,
use six alternating pairs per workload and record all elapsed times,
medians, inputs, cache state and hardware. Repeat a winning workload on
a quiet machine. Require a lower median and at least five wins in six
pairs in both series on at least one real Tamlinux task. A synthetic
loop alone is insufficient. Report losses too. Use lua for slower or
inconclusive cases. Benchmark only during evaluation.

If no real task wins, profile the bottleneck and make the smallest
useful change, then repeat the checks. Consult [P09](P09-ffi-speed.md)
only if the profile points to FFI. No blanket speed target applies.

## Acceptance and handoff

Run `make test`, `make sanitize`, `make bench` and `idol-check`. Record
the tested commit, reproduction commands, coverage, skips with reasons,
installed layout, per-command choices and outstanding defects in a
numbered review. Link the P06 results and tests. Mark **blocked** for
any unmet requirement above. After the checks pass and Fred tries the
build, mark PH07 done in ROADMAP.md and work/WHATNOW and link the review.
Identify the exact accepted revision for downstream use. Stop here.
Further performance work is optional. Maintain correctness regressions
as bugs. Changes to other repositories belong to their owners.

## Dependencies, risks and open points

Stock Lua 5.5, a C compiler, make and the test fixtures are required.
A checkout can hide missing installed files, so test the staged prefix
in isolation. Never time destructive or live commands. No open design
decision blocks the first step.
