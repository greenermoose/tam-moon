# Principles

## The language is Lua 5.5

A script gives the same output under `tam-moon` and `lua`. A faster wrong
answer is a bug. tam-moon adds modules, never syntax.

## The interpreter is always there

Compiled code handles the common case and hands the rest back to the
interpreter. A missing instruction costs speed, never correctness.

## One stack

Compiled code keeps every live value where the interpreter expects it
whenever anything else can look: an error, a hook, the garbage
collector, a coroutine switch.

## Keep the Lua diff small

Our code lives outside `src/lua`. Edits inside it are few and marked, so
a new Lua release can be merged.

## Measure

Compare the same Lua 5.5 source, modules, arguments and inputs with
stock `lua` and `tam-moon`. Check exit status, output and generated files
before comparing elapsed times. Use `tools/compare-script` for repeatable
commands. Use `make bench` to investigate individual operations.

Choose a runner per script outside the source. Keep plain Lua when the
results are inconclusive. LuaJIT is being retired. Port legacy 5.1 code
once to shared 5.5 code. Never maintain a LuaJIT variant or depend on
`jit` in an application. Compiler tests can exercise compiler controls.

## Idle costs nothing

No threads, no timers, no background work. A script that never gets hot
pays for a counter and nothing else.
