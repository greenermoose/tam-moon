# R8: The migration pilot

- **Date:** 2026-12-16
- **Reviewer:** Claude Code 2.1.348, Claude Opus 5.5
- **Revision:** 767184b (0.5.2)
- **Scope:** step 12 of P06, as recorded in R7 and W21. No code changed in
  that step, so no code was reviewed.

## Summary

Step 12 is right, and step 13 can start. `make test`, `make sanitize` and
`idol-check` pass. The port was done again from the commits R7 names, with
a newly written SHA-256, and gave the same files and about the same times.
The table of language differences in P06 missed ten kinds of difference.

## Checks

One run each for the build, the median of three for the linter, in seconds:

| Workload | LuaJIT | tam-moon, `bit` | tam-moon, operators |
| --- | ---: | ---: | ---: |
| Whole corpus build | 4.860 | 22.416 | 10.135 |
| R7 | 5.384 | 22.969 | 10.667 |
| Linter | 3.599 | 6.030 | -- |
| R7 | 3.732 | 5.793 | -- |

- All 3,021 output files were the same for the three builds.
- The new SHA-256 agreed with the `bit` one for every length from 0 to 300
  bytes and for a text over 1 MB.
- `load` accepts 389 of 403 tracked Lua files, as in R6: thirteen assign to
  a `for` variable and one has an `LL` number.

## Findings

### 1. The table in P06 is incomplete (medium)

- **Where:** "What differs between LuaJIT and Lua 5.5" in P06
- **What:** some missing differences raise no error, so a script can give
  a wrong result unnoticed. Step 13 would not have looked for them.
- **Evidence:** in LuaJIT and tam-moon, `print(0.1 + 0.2)` gives `0.3` and
  `0.30000000000000004`, and `print(tonumber("0xffffffffffffffff"))` gives
  `1.844674407371e+19` and `-1`.
- **Status:** fixed in the commit with this file; the rows were added

### 2. The FFI share of 9.40% is not a firm number (low)

- **Where:** "FFI share" in R7
- **What:** two profiles of the same build gave 5.0% and 6.6% of cycles
  under `tmf_*`. The second build stopped early on a full disk.
- **Effect:** none on R7's conclusion, which gets stronger: faster FFI will
  hardly change the corpus build.
- **Status:** open. The report in step 14 should say "5 to 9%".

### 3. Two records were not updated (low)

- **Where:** `reviews/README-reviews` had no line for R7, and `ROADMAP.md`
  still said 0.5.1 and "Planned" for PH06.
- **Status:** fixed in the commit with this file

## Limits

`build-index.lua` was not timed alone, and the timer, `-joff` and the test
files of `tam-bud` were not run again.
