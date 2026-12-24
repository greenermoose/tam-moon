# The FFI

The `ffi` and `bit` modules let scripts written for LuaJIT's FFI run
on tam-moon. They cover the small part of LuaJIT's FFI that Tamlinux
scripts use. `plans/P04-ffi.md` holds the decisions; this file says
how the code works.

| Piece | File | What it does |
| --- | --- | --- |
| Types | `src/ffi/ctype.h`, `ctype.c` | C types, layout, name tables |
| Parser | `src/ffi/cparse.c` | `ffi.cdef`, type strings |
| Values | `src/ffi/cdata.c` | cdata, conversions, `new`, `cast` |
| Calls | `src/ffi/ffi.c` | libraries, the call itself, `errno` |
| Callbacks | `src/ffi/callback.c` | Lua functions called from C, `ffi.gc` |
| Entry points | `src/ffi/call.h`, `x64.c`, `arm64.c` | any C call, 32 callback slots |
| `bit` | `src/ffi/bit.c` | 32-bit integer operations |

## Types

A C type is a `CType`: its kind, size and alignment, and what it
points to, holds or returns. A struct, union or function type also
holds its fields or parameters (`CField`). Types are made once and
shared. They are carved from arena blocks owned by one userdata in
the registry (`TmfState`, key `tmf.state`, also keyed by a light
userdata pointer for fast lookup), which is freed when the
state closes. Nothing frees a type, so a `CType *` stays valid; a
`const` version is a copy, and a tag completed later fills in the
object earlier pointers already refer to. Struct and union types
lazily cache member lookups by anchored interned string address
(`TmfFieldCache`, shared with the JIT via `tmf_fcache_slot` and
`tmf_fcache_find` in `src/ffi/ctype.h`), and function types lazily
cache their fixed argument register/stack placement (`TmfCallPlan`)
and, when running under `tam-moon`, an optional JIT call stub pointer
(`cstub`/`cstub_state`, unused by the standalone `ffi.so` module).

Names live in registry tables: `tmf.types` for typedefs, `tmf.tags`
for `struct S` and the like, `tmf.consts` for `static const int`
values, and `tmf.funcs` and `tmf.vars` for declared functions and
variables. The parser (`cparse.c`) is hand-written recursive descent
over the `cdef` text. It writes only to those tables, so an error
halfway through a declaration cannot leak.

Layout follows the x86-64 System V ABI: each member at the next
multiple of its alignment, with `packed` and `aligned(n)` honoured.
ARM64 Linux lays out the supported types the same way, but plain `char`
is unsigned there. Many system structs, such as `struct stat`, and some
`open` flags differ between the two, so a script that declares them
needs a version for each (`ffi.arch` is `x64` or `arm64`).
`tmf_layout` in `ctype.c` computes sizes and offsets; a plain
struct definition with no declarator may also end at the end of the
`cdef` text, as LuaJIT allows.

## Values

Everything that is not a plain Lua number or `nil` is a cdata: a
full userdata holding a type and the address of its storage. When
a cdata owns its value, the storage follows the header in the same
userdata. When it is a reference into a parent, the address points
into the parent and user value 1 holds the parent, so the parent
cannot be collected while the reference lives. A pointer cdata owns
8 bytes holding the pointer itself.

One pair of functions converts in both directions, and everything
goes through them: `tmf_push` reads a C value from memory onto the
stack, and `tmf_store` writes a Lua value into memory. Memory is
read and written with `memcpy`, because members may be unaligned.
Scalar reads and writes are never cdata (see the table below).

## Calls

`ffi.C` and `ffi.load` return a library userdata holding a
`dlopen` handle. A library is never closed, because code pointers
may remain in use. Indexing it gives constants, `extern` variables
in place, and functions. A function is an ordinary Lua C closure,
cached in the library's user value table after the first access;
its upvalues are the library, the function's type and its address.

Calling goes through one path (`tmf_callfun` in `ffi.c`), for
`ffi.C` closures and function pointer cdata alike. Fixed parameter
register and stack placement is computed once per function type
(`TmfCallPlan`); a type that cannot have one (a struct or union by
value, `long double`, more than 64 stack words) raises its error from
`tmf_noplan`. Each argument is converted with `tmf_store`
into only the active 8-byte slots of `TmfCall` by the ABI rules in
`call.h`: integers and pointers in registers or stack words, `float`
and `double` in fp registers. No code is generated inside `src/ffi/`; `tmf_call` in `x64.c` or `arm64.c` makes any
call from a filled `TmfCall`, keeping `build/lua55/ffi.so` independent
of `src/jit/`. Under `tam-moon`, the JIT adds inline scalar cdata
member/element access and per-type compiled call stubs for eligible
`ffi.C` calls (`tmf_ccall`/`tmf_ptrcompat`; see `arch/jit.md`). All
conversions happen before the call, and
`errno` is saved around it (`errno = st->err`, call,
`st->err = errno`, with nothing in between), which is what
`ffi.errno` reads. Strings stay on the Lua stack for the whole
call, so pointers to them stay valid.

## Callbacks

Storing a Lua function into a function pointer takes one of the 32
callback slots in `src/ffi/call.h`. The slot records the function's
C type and anchors the function in the owning state's registry, so
the C pointer stays callable after the Lua value that created it is
gone. Storing the same function as the same type again gives the same
slot. Slots belong to the process, not to a Lua state; each records
its owning state, and a state's slots are freed when it closes. A
slot is not reused while its state lives, so a state that makes
more than 32 different callbacks raises an error.

When C calls a callback, `tmf_callback` in `src/ffi/callback.c`
finds the thread running our outermost C call, or the owning
state's main thread when no call of ours is running. One
`lua_pcall` covers everything that can raise an error: reading the
arguments by the declared types, running the function and storing
its result. So no error longjmps over the C frames in between; the
callback returns 0 to C instead. The first error is kept and raised
when the C call that reached the callback returns. When that call
was itself made in a callback, a `pcall` there can catch the error,
as in LuaJIT. With no call of ours running, the error becomes a Lua
warning. Structs by value, `long double` and variadic callbacks are
not supported. A callback may not yield.

`ffi.errno` in a callback reads what C left there, and C gets back
the `errno` that the callback's own calls left.

Signal handlers written in Lua are unsafe. A handler can be
reached at a moment when no call of ours is running and the owning
state may be in the middle of anything; running Lua there can
corrupt the state. Do not install one.

## Finalizers

`ffi.gc(cdata, f)` keeps `f` in user value 2 and switches the
cdata to a second metatable that is the plain cdata metatable plus
`__gc`; `ffi.gc(cdata, nil)` removes it. `ffi.gc(nil, f)` returns
nil, since nil is a NULL pointer and has nothing to finalize. Everything that tests
whether a value is a cdata accepts both metatables. An error in a
finalizer is reported as a Lua warning, as for other objects.

## Differences from LuaJIT

| LuaJIT script | tam-moon | Write instead |
| --- | --- | --- |
| Boxing scalar cdata (`int64_t` results) | Plain Lua numbers; a `uint64_t` past the signed range is negative | Plain numbers |
| `p == nil` false, `if p then` true for NULL | NULL is `nil`; `if p then` is false | Test `p ~= nil`; `ffi.NULL` is `nil` |
| `type(x)` is `"cdata"` | `type(x)` is `"userdata"` | Do not branch on `type()` |
| `1ULL` literals | Lua 5.5 syntax error | Plain integer literals |
| Global `bit` | No global; `require` only | `local bit = require("bit")` |
| `typeof`, `metatype`, `istype` | Error: not supported | Keep types in your own table |
| Structs by value | Error: not supported | Pass a pointer to `ffi.new` storage |
| Bit-fields | Error: not supported | Explicit masks and shifts |
| Undeclared variadic integers | Passed as 64-bit | `ffi.cast` to the callee's type |
| `ffi.gc(p, f)` for NULL `p` calls `f` later | Returns `nil`; `f` is never called | Nothing |
| `cb:free()` and `cb:set()` on a callback | Error: not supported | Keep the callback |
| More than 32 Lua callbacks in one state | Error: slots run out | Reuse one function value |

## Testing

`tests/ffi/` holds one test file per piece. `tests/ffi/run.sh`
runs each in all three JIT modes and compares every file against stock
Lua 5.5 with `build/lua55/{ffi,bit}.so`; the outputs must match.
`layout.lua` is where layout cases from real declarations go.

`tools/collect-cdefs` gathers the literal `ffi.cdef` texts from
Lua sources, for checking real declarations against LuaJIT:

    build/tam-moon tools/collect-cdefs ../tam-stem ../libtam

It takes `*.lua` files and scripts whose `#!` line names a Lua
interpreter. It only reads the folders given. It writes one file per source
that has literal cdefs, into `build/cdefs/`; collected texts are
build output and are not committed.
