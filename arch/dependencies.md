# Dependencies

Run time: libc, libm and libdl. Nothing else.

Build: a C compiler, GNU make and a POSIX shell.

Development only: LuaJIT runs the stage timer (`tools/make-timer.lua`) and
is one of the runtimes `make bench` compares with. The build works
without it.
