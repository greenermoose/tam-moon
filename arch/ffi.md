# The FFI

The `ffi` and `bit` modules let scripts written for LuaJIT's FFI run
on tam-moon. C types, cdata values and calls are described in
`plans/P04-ffi.md`; this file records how the parts that call back
into Lua work.

## Callbacks

Storing a Lua function into a function pointer takes one of the 32
callback slots in `src/ffi/x64.h`. The slot records the function's
C type and anchors the function in the owning state's registry, so
the C pointer stays callable after the Lua value that created it is
gone. Slots belong to the process, not to a Lua state; each records
its owning state, and a state's slots are freed when it closes. A
slot is not reused while its state lives, so a state that makes
more than 32 callbacks raises an error.

When C calls a callback, `tmf_callback` in `src/ffi/callback.c`
finds the thread running our outermost C call, or the owning
state's main thread when no call of ours is running. It reads the
arguments by the declared types, runs the function with
`lua_pcall`, and stores the result inside a protected call. An
error in the callback, or in storing its result, is kept and raised
when the outermost call has returned, so no error longjmps over
the C frames in between; the callback returns 0 to C meanwhile.
Structs by value and variadic callbacks are not supported. A
callback may not yield.

Signal handlers written in Lua are unsafe. A handler can be
reached at a moment when no call of ours is running and the owning
state may be in the middle of anything; running Lua there can
corrupt the state. Do not install one.

## Finalizers

`ffi.gc(cdata, f)` keeps `f` in user value 2 and switches the
cdata to a second metatable that is the plain cdata metatable plus
`__gc`; `ffi.gc(cdata, nil)` removes it. Everything that tests
whether a value is a cdata accepts both metatables. An error in a
finalizer is reported as a Lua warning, as for other objects.
