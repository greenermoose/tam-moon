# Lua

## What it is

The official Lua interpreter, C, MIT license, about 30,000 lines. Notes
come from reading the source at tag `v5.5.1`.

## Ideas worth taking

- **Take all of it as our base: adopt (PH01).** It defines the language.
- **Register bytecode as compiler input: adopt (PH02).** Each instruction
  is small and typed enough to translate one at a time.
- **Values stay on the Lua stack: adopt (PH02).** Every instruction
  boundary is then a safe place to leave compiled code.
- **The `ltests` hooks: adopt (PH01).** They force garbage collection and
  stack moves at every opportunity.

## Things to avoid

- Following `master`. It holds unreleased work. Take named fixes instead.

## Where to look

`lvm.c` (execution), `ltable.h` (array and hash layout), `ldo.c` (calls),
`lopcodes.h` (the instruction set), `testes/` (the official tests).
