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

Each speed claim comes from `make bench`. Compare with plain Lua and with
LuaJIT.

## Idle costs nothing

No threads, no timers, no background work. A script that never gets hot
pays for a counter and nothing else.
