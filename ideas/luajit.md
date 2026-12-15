# LuaJIT

## What it is

A JIT for Lua 5.1 with an FFI, C and assembly, MIT license. Notes come
from reading parts of the source; the FFI notes are starter notes.

## Ideas worth taking

- **DynASM: adopt (PH02).** An assembler for code generators, with a
  small runtime.
- **The `ffi` interface: adopt (PH04).** Tamlinux scripts already use it.
- **Remembering a hash slot for constant keys: adopt (PH03).**
- **Trace compilation: reject for now.** It is LuaJIT's fastest idea and
  its largest. Whole-function compilation is simpler to get right.
- **Boxed 64-bit integers: reject.** Lua 5.5 has real ones.

## Things to avoid

- Packing values into 64 bits: no room for Lua 5.5 integers.
- An interpreter in assembly for every CPU.

## Where to look

`dynasm/`, `src/lj_mcode.c` (code memory), `src/lj_cparse.c` (C
declarations), `src/lj_ccall.c` (C calls), `doc/ext_ffi_semantics.html`.
