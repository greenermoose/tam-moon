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
- **`CType`**, **`CField`** (`src/ffi/ctype.h`): a C type and one
  struct, union or function member. Types are shared arena objects
  owned by the `TmfState`; nothing frees them.
- **`TmfState`** (`ctype.h`): the type arenas, the saved `errno`
  value, the thread inside a call, and a pending callback error.
  Kept in the registry under `tmf.state`.
- **`CData`** (`src/ffi/cdata.c`): a cdata's type and the address of
  its storage. Owned storage follows the header; a reference keeps
  its parent in user value 1.
- **`TmfCall`**, **`TmfCallbackFrame`** (`src/ffi/call.h`): arguments
  sorted into registers and stack words for one call, and the frame
  a callback receives.
- **Registry name tables** (`ctype.h`): `tmf.types`, `tmf.tags`,
  `tmf.consts`, `tmf.funcs`, `tmf.vars` and `tmf.typecache` hold
  typedefs, tags, constants, declared functions and variables, and
  parsed type strings.
