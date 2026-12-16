# Dependencies

Run time: libc, libm and libdl. Nothing else. libdl gives the ffi
module its `dlopen`; a library opened for `ffi.C` or `ffi.load` is
never closed, because code pointers from it may remain in use.

Build: a C compiler, GNU make and a POSIX shell.

DynASM, in `src/dynasm/`, turns the code generators into C. Our own plain
Lua runs it during the build.

Development uses stock Lua 5.5 for the optional stage timer, reference
tests and benchmarks. The build supplies loadable ffi and bit modules.
The comparison tool used by make test currently needs Python 3. P10
step 21 removes that dependency. LuaJIT is no longer required.
