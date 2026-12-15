# Data structures

Lua's own structures are unchanged except for the fields named here.

- **`Proto.hot`, `Proto.jit`** (`lobject.h`): a function's counter, and its
  `TmjCode` once it is compiled.
- **`CallInfo.u.l.jitret`** (`lstate.h`): where a compiled caller goes on
  after this call, or NULL if the interpreter made the call.
- **`global_State.jit`** (`lstate.h`): the `TmjState`.
- **`TmjState`** (`tmj_int.h`): mode, counts, and the code arenas.
- **`TmjCode`** (`tmj.h`): one compiled function. It holds the address of
  the code, the offsets where the interpreter may enter, the offset of
  every instruction, and the cells and loops below.
- **`TmjCell`** (`tmj.h`): where one field access found its key last time.
- **`TmjLoop`** (`tmj.h`): one loop's countdown, and its loop code.
