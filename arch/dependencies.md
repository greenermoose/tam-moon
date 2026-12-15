# Dependencies

Run time: libc, libm and libdl. Nothing else. libdl gives the ffi
module its `dlopen`; a library opened for `ffi.C` or `ffi.load` is
never closed, because code pointers from it may remain in use.

Build: a C compiler, GNU make and a POSIX shell.

DynASM, in `src/dynasm/`, turns the code generators into C. Our own plain
Lua runs it during the build.

Development only: LuaJIT runs the stage timer (`tools/make-timer.lua`) and
is one of the runtimes `make bench` compares with. The build works
without it. `tools/collect-cdefs` runs under tam-moon itself and
uses its ffi to list folders.
