# The JIT

Lua compiles a script to bytecode, and the interpreter runs it. tam-moon
also counts. Code that runs often is turned into x86-64 machine code, in
two steps. Other CPUs use the interpreter.

| Step | Unit | File | When |
| --- | --- | --- | --- |
| General code | a function | `tmj_x64.dasc` | 200 calls or loop passes |
| Loop code | one inner loop | `tmj_loop_x64.dasc` | 100 further passes |

## General code

Each bytecode instruction becomes machine code that does the same thing to
the same stack slots. The common case, such as adding two integers, is
inline. Rare cases call a C helper in `tmj_helpers.c`, which mirrors the
matching case in `luaV_execute`.

Because values are always in their normal slots, the interpreter can take
over before any instruction. Code goes back to it for hooks and for calls
into functions that are not compiled.

A chain of Lua calls uses one machine stack frame, however deep it gets.
A compiled call jumps into the callee. The return address is kept in
`CallInfo.u.l.jitret`, not on the machine stack, so errors and coroutines
can discard frames as they always have.

Field access remembers where a key was found last time (`TmjCell`) and
checks that place first. For FFI cdata objects (struct/union members and
array/pointer elements of scalar types: integers up to 64 bits, `float`,
`double` and `bool`), `OP_GETFIELD`, `OP_SETFIELD`, `OP_GETTABLE`,
`OP_SETTABLE`, `OP_GETI` and `OP_SETI` also cache the metatable, `CType`
pointer, byte offset or element size, and scalar kind in `TmjCell`. When
the table check misses, compiled code guards the userdata tag, hook mask,
metatable, `CType`, non-NULL dereference and value/index tags and emits
the scalar load or store inline; any guard failure falls back to the C
helper in `tmj_helpers.c` (which also handles cdata scalar shortcuts
directly before calling `luaV_finishget`/`luaV_finishset`).

A call to a compiled Lua function is inline: it fills in the next
`CallInfo` and jumps. Other calls go through `tmj_h_call`, which does
`string.byte`, `math.floor`, and the usual integer cases of `bit.tobit`,
`band`, `bor`, `bxor`, `bnot`, `lshift`, `rshift` and `ror` by address,
and also recognizes `ffi.C` C closures (`tmf_ccall`) whose function type
takes at most six integer, bool or non-callback pointer arguments and
returns an integer, bool, pointer or `void`. For each eligible function
type, `tmj_buildffistub` in `tmj_x64.dasc` generates one small x86-64
stub in a stub arena (see Code memory) that loads the active argument registers with
ABI sign/zero extension and calls the C function (keeping no Lua stack
address across the call). `tmj_h_call` converts arguments before calling,
saves and restores `errno` and callback state (`running`/`pending`)
around the stub, and recomputes stack pointers afterwards in case a
callback moved the Lua stack. Variadic functions, callbacks, floats,
structs, hooks, limited stack room, and inputs outside the shortcut's
usual case use normal calls. A script that replaces any of the Lua
library functions gets its own version. A shortcut can take arguments up
to the Lua stack top and publish its result as an open result list for
the next instruction.

Shortcuts for `pairs`/`ipairs` loops and for fields inherited through
`__index` were considered in PH05 and deferred: profiles of real scripts
showed no gain from either (see `reviews/R5-profiles.md`).

A method lookup first tries the object. It then proves that the key is
absent there, by walking its hash chain, and looks in the table that
`__index` names.

## Loop code

General code checks tags on every operation. A hot loop gets a second
version, made for the types its variables have at that moment:

1. Work out the type of every register before every instruction: integer,
   float, table, or unknown. Where paths disagree, it is unknown.
2. Give CPU registers to the known ones, most used first. Unknown ones
   stay in their stack slots.
3. Emit code that checks the types on entry and then works without tags.

When a check fails, the code writes its CPU registers back to the stack
slots and jumps to the general code for the same instruction. That
instruction runs again from its start, so loop code does all its checks
before it changes anything.

After 5000 such exits the loop code is dropped and made again for the
current types, at most three times.

A loop gets this code only if it contains no call, no other loop, and
nothing that can allocate memory. So the garbage collector never runs
while a value is only in a CPU register.

## Code memory

Code lives in arenas that are writable while code is being added and
executable afterwards, never both. Each Lua state has its own, up to
64 MB. An arena whose functions are all gone is reused from its start.
Code kept until the state closes, the shared entry and exit stubs and
the FFI call stubs, goes in small arenas of its own (`tmj_mallocperm`),
so it never keeps a function arena from being reused.

## Control

`-joff`, `-jon` and `-jalways` set the mode, and so does the environment
variable `TAM_MOON_JIT`. `always` compiles everything at first use, which
is how the tests find mistakes. In a script, `jit.off()` and `jit.on()`
switch it, and `jit.status()` returns the mode and a table of counts.

## Testing

`make test` runs the official tests in all three modes, the FFI and
stock Lua 5.5 compatibility suites (`tests/ffi/run.sh`,
`tests/compat/run.sh`), and compares the output of over 500 small
programs between modes. `tests/programs/types.lua` changes types,
bounds and table shapes inside hot loops; `tests/programs/ffi-fast.lua`
and `tests/programs/ffi-call-fast.lua` exercise every FFI scalar and
call guard before and after failure. `make sanitize` repeats this with
Lua's internal assertions and with address and undefined-behavior
checks. Those see the C code; they do not see inside generated code.
