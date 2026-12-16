# Dependencies

Run time: libc, libm and libdl. Nothing else. libdl gives the ffi
module its `dlopen`; a library opened for `ffi.C` or `ffi.load` is
never closed, because code pointers from it may remain in use.

Build: a C compiler, GNU make and a POSIX shell.

DynASM, in `src/dynasm/`, turns the code generators into C. Our own plain
Lua runs it during the build.

Development uses stock Lua 5.5 for the optional stage timer, reference
tests, script comparison tool and benchmarks. The build supplies loadable
ffi and bit modules. Neither Python nor LuaJIT is required.
