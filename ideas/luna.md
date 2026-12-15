# luna

## What it is

A Lua runtime in Rust by GOLIA K.K. One build runs Lua 5.1 to 5.5 with
an interpreter, a trace JIT and ahead-of-time compilation. MIT or
Apache 2.0, about 2,000 commits, active. It supplies the Lua C API, so C
programs can link it.

These notes come from reading its documents, changelog and the opening
comments of its JIT modules at commit a6549774 (2026-12-04). We have not
built it or measured it: that needs a Rust toolchain.

Its authors decline to publish a speed ratio, and say their benchmark
cells were "chosen to surface luna's wins". So nothing here says how fast
it is.

## Could luna replace tam-moon?

It already runs Lua 5.5 with a JIT, which is most of our first goal. It
has no LuaJIT-style `ffi` module that we could find in its source, and
about 150 Tamlinux files need one. It also brings Rust and Cranelift into
the build. Building it and running our benchmarks would settle the speed
question. Fred decides whether that is worth doing.

## Ideas worth taking

- **Its Lua 5.5 comparison scripts as JIT tests: adopt (PH02, 0.2.0).**
  509 small programs whose output must match plain Lua. All 509 pass on
  tam-moon 0.1.0. We run each with the JIT off and on and compare.
- **A list of what goes wrong in a Lua JIT: adopt (PH02).** Its changelog
  names the bugs it shipped. We test each case below.
  - A variable changes type between iterations of a hot loop.
  - Functions that return no value, or `nil`, come back as 0.
  - Calling a table with `__call`, or a C function, held in an upvalue.
  - `0` confused with `nil` in a comparison.
  - Compiled code still running after its function is freed.
  - A `for` loop with a NaN limit or a zero step.
- **Random programs that change types while code is hot: adopt (PH02).**
  Its fuzzer generates loops, recursion, metatables, NaN, -0 and integer
  overflow, then compares JIT on with JIT off.
- **A slot check for known field names: adopt (PH03).** Remember the hash
  slot, check its key, and skip the lookup. LuaJIT does this too.
- **Prove a key is absent inline: adopt (PH03).** Walk a few nodes of the
  key's chain. If it ends, the key is not there. Method calls need this:
  `o:inc()` first misses in `o`, then hits in its class.
- **Division by a constant as a multiply: adopt (PH05).** A 64-bit divide
  takes tens of cycles. The method is Granlund and Montgomery's.
- **Check types once, before the loop: adopt (PH05).** Then keep numbers
  in registers, and write them back only where the loop is left.
- **Check only the registers a loop reads before writing: adopt (PH05).**
  Checking the rest blocks entry for no reason.
- **Two levels of compiled code: adopt (PH05).** Cheap code first, better
  code for what stays hot. Ours is simple code for the whole function,
  then faster copies of its inner loops.
- **A lower hot count: consider.** luna compiles after 64 iterations and
  we plan 200. Decide by measuring short scripts.
- **Not creating tables that never leave an iteration: consider.** A large
  gain where it applies. It also caused several of luna's wrong-value
  bugs.
- **Trace compilation and inlining across calls: consider after PH05.**

## Things to avoid

- Counting on one kind of test. luna found checks that had reported
  success for months without ever running. Our test runner must fail if
  nothing was compiled.
- A compiler library such as Cranelift or LLVM. Both are far larger than
  everything else in tam-moon.
- Supporting several Lua versions. We chose one to avoid that cost.

## Where to look

`docs/architecture.md`; `CHANGELOG.md`, under the fixes for 4.0.0 to
4.0.3; `crates/luna-jit/src/jit_backend/trace/field_slot.rs` and
`floor_div.rs`; `crates/luna-fuzz/fuzz_targets/jit_program.rs`;
`crates/luna-core/tests/diff_puc/5.5/`.
