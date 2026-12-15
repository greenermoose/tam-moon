# P04: FFI (PH04)

- **Status:** done (0.4.0); steps 1 to 6 are done; the low-level call
  and callback entry code exists (0.3.1); review R1 on steps 1 to 4
  is fixed in W9 (0.3.5); review R2 of those fixes is fixed in W10
- **Goal:** let scripts written for LuaJIT's `ffi` run on tam-moon with
  few edits.

Read `plans/P07-working-rules.md` first. Do one step per session.

## What our scripts need

About 150 files load `ffi`. They use a small part of it:

- `ffi.C`, `new`, `string`, `cdef`, `cast`, `errno`, `copy`, `sizeof`,
  `load`, `gc`, `arch`, `os`. Nobody uses `typeof`, `metatype`, `istype`,
  `offsetof` or `fill`.
- In `cdef`: functions, variadic functions, structs, typedefs, arrays,
  function pointer types, `static const int`, `__restrict`, and names
  redirected with `__asm__("name")`. Unions and enums must work too.
  Nobody uses bit-fields, `__attribute__`, or structs passed by value.
- One script passes a Lua function as a callback.

## Decisions

These are settled. Do not redesign them.

1. **Numbers are Lua numbers.** Reading a C integer of any size gives a
   Lua integer. `float` and `double` give a Lua float, `bool` a boolean.
   A `uint64_t` above the signed range appears negative. So
   `ffi.cast("int", x)`, `ffi.new("int64_t", x)` and other scalar types
   return a plain Lua number, converted to that type. LuaJIT returns boxed
   values there. Fred agreed on 2026-12-15.
2. **A NULL pointer is `nil`.** Scripts write `if p == nil`. In LuaJIT
   that compares with NULL. Lua 5.5 cannot make a userdata equal to `nil`,
   so every NULL pointer we would hand to Lua becomes `nil`, and `nil`
   passed to C becomes NULL. Settled on 2026-12-15 after the research
   below. Do not add a special NULL object. `ffi.NULL` and `ffi.nullptr`
   need no code: a missing field is already `nil`, so `p == ffi.NULL`
   works.
3. **Everything else is a cdata:** a full userdata with a C type and the
   address of its storage. `type()` says "userdata".
4. **No code is generated for calls.** `src/ffi/x64.h` has one function
   that makes any C call and 32 ready-made callback entry points. They
   are tested and finished. This replaces the generated stubs planned
   earlier: it is simpler, and needs no writable code memory.
5. **`ffi.C.name` for a function is an ordinary Lua C closure**, cached
   after the first use. Its upvalues are the function's type and address.
   This makes calls quick without any work in the JIT.
6. **Structs by value are not supported** as arguments or results. `cdef`
   accepts them; the call raises an error that says so.
7. **When this plan is silent, do what LuaJIT does.** Run the case under
   `luajit` and match it. LuaJIT's manual is `doc/ext_ffi_semantics.html`
   in its source, listed in `ideas/sources`.

## Why NULL is nil

Other FFI libraries for standard Lua keep NULL as an object. There
`p == nil` is always false, so each test must be rewritten to use
`ffi.NULL` (luaffifb), `ffi.C.NULL` (luaffi) or `cffi.nullptr` (cffi-lua).
A test that is missed lets NULL through silently. LuaJIT makes
`p == nil` true but `if p then` true as well, a known trap. Python's
`ctypes` uses `None` for NULL strings and `void *` pointers.

A search of our scripts on 2026-12-15 found 56 places that keep a
pointer returned by C. 52 test it with `== nil` or `~= nil` nearby, and
none with a plain `if p then`. With `nil` they all keep working.

What it costs: a NULL has no C type, and storing one in a Lua table
leaves a hole. Scripts that keep pointers in a list must store `false`
instead.

## Files

| File | Holds | Step |
| --- | --- | --- |
| `src/ffi/bit.c` | the `bit` module | 1 |
| `src/ffi/ctype.h`, `ctype.c` | C types and their layout | 2 |
| `src/ffi/cparse.c` | the declaration parser | 2 |
| `src/ffi/cdata.c` | cdata values, conversions, metamethods | 3 |
| `src/ffi/ffi.c` | the `ffi` table, libraries, calls | 2 to 4 |
| `src/ffi/callback.c` | C calling Lua | 5 |
| `src/ffi/x64.c`, `x64.h` | call and callback entry; finished | - |
| `tests/ffi/` | tests; every `.lua` file there | all |

The Makefile already compiles every `src/ffi/*.c`. Names start with
`tmf_`. Functions used in one file only are `static`.

## How the tests work

Each step adds `tests/ffi/<name>.lua`. A test prints results with plain
`print` and ends with `print("end of <name>")`. Add one Makefile stage,
"FFI", in step 1 that runs for every `tests/ffi/*.lua`:

1. `build/tam-moon` with `TAM_MOON_JIT` set to `off`, `on` and `always`.
   All three must print the same and exit 0.
2. `luajit`, for files that do not have a line starting `-- tam-moon only`.
   Its output must be the same as ours.

Write that as `tests/ffi/run.sh <binary>`. It fails if any file fails, and
prints how many files it ran and compared with `luajit`. If `luajit` is
missing it says so; it does not count those comparisons as passed. Also
call it from `_sanitize` with `build/san/tam-moon`. Under sanitizers,
preload nothing and change no options without saying so in the report.

Lua 5.5 prints floats as `1.0` where LuaJIT prints `1`. In shared tests
print floats with `string.format("%.17g", x)` and integers with
`string.format("%d", x)`. `%d` under LuaJIT needs `tonumber(x)` for 64-bit
values. Start shared tests with `local unpack = table.unpack or unpack`
where needed.

## Step 1: the `bit` module (version 0.3.2)

Status: done (0.3.2).

`require("bit")` gives `tobit`, `band`, `bor`, `bxor`, `bnot`, `lshift`,
`rshift`, `arshift`, `rol`, `ror`, `bswap` and `tohex`, as in LuaJIT's
BitOp: results are signed 32-bit integers.

Work:

1. `src/ffi/bit.c` with `int tmf_openbit(lua_State *L)`.
   - Argument conversion: an integer is truncated to 32 bits. A float is
     rounded to the nearest integer, ties to even (`llrint`), then
     truncated. Floats outside the 64-bit range: fold with `fmod(x, 2^32)`
     before converting, so nothing is undefined. A string that is a number
     is accepted (`luaL_checknumber`).
   - Shift counts use only the low 5 bits.
   - `band`, `bor` and `bxor` take one or more arguments.
   - `tohex(x, n)`: default 8 digits; negative `n` means upper case; at
     most 8 digits.
   - Shift as `uint32_t`, convert the result to `int32_t`, push as a
     `lua_Integer`.
2. Register it in `src/lua/lua.c`. Find where the `jit` library is added
   and put `bit` in `package.preload`, not as a global. `require` finds it
   there. LuaJIT has a global `bit`; note that in `arch/ffi.md` in step 6.
3. `tests/ffi/run.sh`, the Makefile stage, and `tests/ffi/bit.lua`.

The test covers each function with: 0, 1, -1, 0x7fffffff, 0x80000000,
0xffffffff, 2^31+0.5, -2^31-1, 2^40+5, shift counts 0, 1, 31, 32, 33 and
-1, and 2000 pseudo-random inputs from this generator, which gives the
same numbers in both runtimes: `x = (x * 16807) % 2147483647`, starting
at 1, summed into one printed checksum per function.

Done when the test output matches `luajit` in all modes.

## Step 2: C types and the declaration parser (version 0.3.3)

Status: done (0.3.3).

Types (`ctype.h`):

```c
enum { CT_VOID, CT_BOOL, CT_INT, CT_FLOAT, CT_ENUM, CT_PTR, CT_ARRAY,
       CT_STRUCT, CT_UNION, CT_FUNC };

typedef struct CField {
    char *name;            /* NULL for an anonymous struct or union */
    struct CType *type;
    size_t offset;
} CField;

typedef struct CType {
    int kind;
    int isunsigned, isconst, isvararg, isvla, complete;
    size_t size, align;
    struct CType *elem;    /* pointed to, element, or result type */
    size_t count;          /* array elements */
    CField *fields;        /* members, or function parameters */
    int nfields;
    char *name;            /* tag, for messages */
} CType;
```

All types, names and tables of names live until the Lua state closes.
Allocate them from one list of blocks owned by a single userdata
(`TmfState`) in the registry, freed by its `__gc`. Nothing else frees a
type, so a `CType *` is always valid. Name lookup may use Lua tables in
the registry, or hash tables in `TmfState`; pick one.

`CType` is shared once made. A `const` version is a copy with `isconst`
set. Two pointer types are the same if what they point to is the same,
ignoring `const`; write `tmf_sametype(a, b)` and use it everywhere.

Parser (`cparse.c`): hand-written recursive descent over a string.

- Declarations: `typedef`, `struct`, `union`, `enum` (with constant
  expressions), functions, `extern` variables, `static const int X = n;`,
  several declarators separated by commas, empty declarations.
- Base types: `void`, `bool`, `_Bool`, every order of `signed`,
  `unsigned`, `char`, `short`, `int`, `long`, `long long`, `float`,
  `double`; and as built-in typedefs: `int8_t` to `uint64_t`, `size_t`,
  `ssize_t`, `intptr_t`, `uintptr_t`, `ptrdiff_t`, `va_list`.
- Declarators: pointers, arrays (`[n]`, `[]`, `[?]`, constant
  expressions), functions, and parentheses, nested in any way. Parse a
  declarator inside-out; a wrong order turns `int *a[3]` into
  `int (*a)[3]`, so test both. In parameters, arrays and functions become
  pointers and `(void)` means none.
- Accept and ignore: `const` (record it), `volatile`, `restrict`,
  `__restrict`, `__restrict__`, `inline`, `__inline`, `__inline__`,
  `extern`, `static`, `__extension__`, `__attribute__((...))` with
  balanced parentheses, except `packed` and `aligned(n)`, which must work.
- `__asm__("name")` and `asm("name")` after a function or variable: the
  symbol to look up.
- Comments in both styles. `#` at the start of a line is an error.
- Constant expressions: integers in every C base with suffixes, character
  constants, `sizeof(type)`, earlier constants, parentheses, unary
  `+ - ~ !`, binary operators with C precedence, and `?:`. Division by
  zero is an error.
- Errors: `luaL_error` with `"<what> near '<token>' at line <n>"`.
  Wording need not match LuaJIT.
- A struct used only through a pointer may stay incomplete and be
  completed by a later `cdef`. Redefining a complete struct, union or enum
  is an error, as in LuaJIT. Declaring a function again is allowed, and so
  is an identical typedef.
- Limits, each with an error: nesting 100, declaration text 1 MiB, array
  and struct sizes below 2^31 bytes. Check sizes before multiplying.

Layout is the x86-64 System V ABI: each member at the next multiple of its
alignment; a struct's size rounded up to its largest alignment; a union as
large as its largest member, rounded up. Bit-fields: raise "bit-fields are
not supported".

`ffi.c` gets `require("ffi")` through `package.preload`, with `cdef`,
`sizeof(type [, n])`, `alignof`, `offsetof(type, field)`, `os` ("Linux"),
`arch` ("x64") and `abi(name)` (true for `64bit`, `le`, `fpu`, `hardfp`).

Tests:

- `tests/ffi/layout.lua`: at least 60 declarations with `sizeof`,
  `alignof` and `offsetof` printed. Include nested and anonymous structs
  and unions, arrays of structs, packed, aligned, pointers to functions,
  functions returning pointers to arrays, and enums with gaps.
- `tests/ffi/cdef-errors.lua`, marked `-- tam-moon only`: at least 40
  malformed inputs. Each must give a Lua error: unfinished comments,
  strings and structs, unknown types, huge sizes, and 100000 nested
  parentheses.
- `tests/ffi/fuzz-cdef.lua`, marked `-- tam-moon only`: take valid
  declarations, delete or change one character at each position, and call
  `pcall(ffi.cdef, text)`. It must never crash under `make sanitize`. Give
  each variant its own struct names.

Done when all layouts match `luajit` and the sanitizer run is clean.

## Step 3: cdata values (version 0.3.4)

Status: done (0.3.4).

Representation:

```c
typedef struct CData {
    const CType *type;
    void *addr;        /* where the value is stored */
    /* storage follows, 16-byte aligned, if the cdata owns its value */
} CData;
```

- `ffi.new` of a struct or array owns zeroed storage after the header.
- A pointer is a cdata whose storage is the 8-byte pointer itself.
- Reading a struct or array member gives a **reference**: `addr` points
  into the parent. User value 1 of the reference holds the parent, so the
  parent cannot be collected while the reference is in use.
- A pointer does not keep what it points to alive. LuaJIT's does not
  either.
- All cdata share one metatable, from `luaL_newmetatable`. Find out
  whether a userdata is a cdata by comparing metatables.

One conversion in each direction, used by everything:

- `void tmf_push(lua_State *L, const CType *t, void *addr, int parent)`
  pushes the C value at `addr`. `parent` is a stack index, or 0. Follow
  decisions 1 and 2. Read and write memory with `memcpy`, because members
  may be unaligned.
- `void tmf_store(lua_State *L, const CType *t, void *addr, int idx,
  int cast)` stores the Lua value at `idx`.

| C type | Accepts |
| --- | --- |
| integer, enum | integer, truncated to size; float, truncated toward zero; boolean. A float outside the 64-bit range or NaN is an error |
| float, double | number |
| bool | boolean; number, true if not zero |
| pointer | `nil`; a cdata pointer, array or struct of the same pointed-to type; anything to or from `void *`; light userdata; a string, if it points to `const` `char`, `signed char`, `unsigned char`, `uint8_t`, `int8_t` or `void`; a Lua function, for function pointers (step 5) |
| char array | a string, with its final zero if there is room; too long is an error |
| array, struct | a table: list items in order, or names for structs; a cdata of the same type, copied |

- With `cast` set, also: any pointer to any pointer, integer to pointer,
  pointer to integer, and a string to `char *`.
- An assignment that would drop `const` from the pointed-to type is an
  error without `cast`, as in LuaJIT. Check the exact cases there.
- Errors name both types: `cannot convert 'string' to 'int *'`. Write
  `tmf_typename` to print a type as C does.

Functions:

- `ffi.new(type [, n] [, init...])`. `n` is the size for `[?]`. Several
  initialisers fill members in order. One initialiser for an array of
  scalars fills all elements; compare with `luajit` for tables with one
  item too. Scalar types return a number (decision 1). Limit sizes to
  2^31 - 1 bytes.
- `ffi.cast(type, value)`.
- `ffi.string(ptr [, len])`. Without `len` it stops at a zero byte; for a
  char array it never reads past the end, except a last struct member
  declared `[1]` or `[0]`, which holds data of any length and is read as
  LuaJIT reads it (Fred, 2026-12-15). Accepts `void *` only with
  `len`. `nil` is an error.
- `ffi.copy(dst, src, len)` and `ffi.copy(dst, str)`, which copies the
  final zero. `ffi.fill(dst, len [, c])`.
- `ffi.sizeof` also accepts a cdata.
- `ffi.errno()` returns the saved value. `ffi.errno(n)` sets it and
  returns the old one. It lives in `TmfState`; step 4 fills it.
- A type argument is a C type string. Cache parsed strings in a Lua table.
- `typeof`, `metatype` and `istype` raise "not supported".

Metamethods:

- `__index`, `__newindex`: an integer key indexes a pointer or array. A
  string key names a member of a struct or of what a pointer points to,
  looking inside anonymous members. Unknown members, writing to `const`,
  and using a `void *` raise errors. There is no bounds check, as in C,
  except that an index outside an array we own the size of is allowed
  too: LuaJIT allows it.
- `__add`, `__sub` for pointer and integer, and pointer minus pointer of
  the same type. Arrays act as pointers to their first element.
- `__eq`, `__lt`, `__le` on addresses. `__eq` with a different kind of
  userdata is false.
- `__tostring`: `cdata<int *>: 0x...`, as LuaJIT prints it.
- `__gc` belongs to step 5. `__len` is an error, as in LuaJIT.

Tests: `new.lua`, `convert.lua`, `pointer.lua`, and `cdata-errors.lua`
(only what differs goes into files marked `-- tam-moon only`). Each row of
the table above needs a case that works and one that fails. Also create
10000 references to members of short-lived structs, call
`collectgarbage()` between, and read them.

Done when the shared tests match `luajit` and sanitizers are clean.

## Step 4: calling C (version 0.3.5)

Status: done (0.3.5).

Read `src/ffi/x64.h` and `tests/ffi/x64.c`. The second shows how to fill a
`TmfCall`.

- `ffi.C` and `ffi.load(name [, global])` return a library: a userdata
  with the `dlopen` handle. `ffi.C` uses `RTLD_DEFAULT`. `load("z")`
  tries `libz.so`; a name with a slash or a dot is used as it is. Compare
  with what `luajit` does for `z`, `ssl`, `libsqlite3.so.0` and
  `libxkbcommon.so.0`. Never `dlclose` a library: code pointers may
  remain.
- Indexing a library: constants and enum values give integers; `extern`
  variables are read and written in place; functions give a C closure
  (decision 5), stored in the library's user value so that the next access
  is a table lookup. An undeclared name and a missing symbol are different
  errors.
- The closure's upvalues: the library (so it stays alive), the function's
  `CType` as light userdata, its address as light userdata.
- A function pointer cdata can be called too, through `__call`.

The call, in one C function used by both:

1. Check the argument count: exact, or at least the declared number for
   variadic functions. LuaJIT's messages are "wrong number of arguments
   for function call".
2. Zero a `TmfCall`. Use a fixed array of 64 stack words; more arguments
   than fit is an error.
3. Convert each argument with `tmf_store` into an 8-byte slot, then place
   it by the rules in `x64.h`. Sign- or zero-extend integers narrower than
   64 bits to 64. `float` and `double` use `fpr`; a `float` occupies the
   low 4 bytes.
4. Variadic extras have no declared type. A Lua integer is passed as a
   64-bit integer, a float as a `double`, a boolean as an `int`, a string
   as `const char *`, `nil` as NULL, and a cdata pointer, array or struct
   as a pointer. Set `nfpr` to the number of `fpr` used.
5. `errno = state->err; tmf_call(&c); state->err = errno;` with nothing
   in between.
6. Convert the result with `tmf_push`. For narrow integers look only at
   their own bytes; the rest of `rax` is undefined. `bool` is the low
   byte.

Strings passed to C stay valid during the call, because they are on the
Lua stack. `tmf_store` must not convert them in place.

Every argument conversion can raise an error, so do them all before the
call and own no `malloc` memory while doing them.

Tests:

- `tests/ffi/testlib.c`, built by the Makefile into the build directory as
  a shared library; its path is passed in the environment as
  `TMF_TESTLIB`. Functions for: each integer type, signed and unsigned, at
  its limits; `float`, `double` and `bool`; 1, 6, 7 and 12 integers; 8, 9
  and 12 doubles; 20 mixed arguments; a struct pointer it fills in; a
  variadic sum; one that sets `errno`; one that returns NULL; `extern`
  variables; and a function pointer it returns.
- `calls.lua` (shared with `luajit`), `calls-lua55.lua`
  (`-- tam-moon only`: integers passed to variadic functions, NULL as
  `nil`, 64-bit results).
- `libc.lua` (shared): `getpid`, `strlen`, `snprintf`, `open`, `read`,
  `write`, `close`, `pipe`, `poll`, `clock_gettime`, `stat`, a failing
  `open` with `errno` 2 and `strerror`.

Done when all pass in every mode, under sanitizers, and a loop of one
million `ffi.C.getpid()` calls takes no more than three times as long as
`luajit -joff`. Put both times in the report.

**Then stop. Claude reviews steps 1 to 4 before step 5.**

## Step 5: callbacks and finalizers (version 0.3.7)

Status: done (0.3.7).

Callbacks (`callback.c` replaces its placeholder):

- Storing a Lua function into a function pointer takes a free slot of the
  32, records the function's type there, and anchors the Lua function in
  the registry. The pointer is `tmf_callbackaddr(slot)`. As in LuaJIT, a
  slot stays taken for good when it was made implicitly. All slots in use
  is an error.
- Slots belong to the process, not to a Lua state. Record the owning
  state. Free a state's slots when it closes.
- `tmf_callback(slot, frame)`: find the running `lua_State` (record it in
  `TmfState` around each `tmf_call`, restoring the old value afterwards),
  `lua_checkstack`, read the arguments by the declared types, and run the
  function with `lua_pcall`. Store the result with `tmf_store`, also
  inside a protected call.
- An error must not jump over the C frames in between. Keep the first
  error, return 0 to C, and raise it when the `tmf_call` that reached the
  callback has returned. (Review R4 made this exact: not the outermost
  call, so that a `pcall` inside a callback works.)
- A callback reached while no call of ours is running, such as a signal
  handler, uses the owning state's main thread. Say in `arch/ffi.md` that
  signal handlers written in Lua are unsafe.
- A callback may not yield. `lua_pcall` already makes that an error; test
  it.

Finalizers: `ffi.gc(cdata, f)` keeps `f` in user value 2 and switches the
cdata to a second metatable that is the same but has `__gc`.
`ffi.gc(cdata, nil)` removes it. An error in a finalizer becomes a Lua
warning, as for other objects. Everything that tests "is this a cdata"
must accept both metatables.

Tests: `callback.lua` (shared: `qsort` with a Lua comparison, a callback
with mixed arguments through `testlib.c`), `callback-errors.lua`
(`-- tam-moon only`: an error inside a comparison reaches the caller's
`pcall`; a nested callback; a yield; slots run out), `gc.lua` (shared).

## Step 6: real declarations, and the documents (version 0.4.0)

Status: done (0.4.0).

1. Write `tools/collect-cdefs` (Lua 5.5, run by `build/tam-moon`). Given
   folders, it finds Lua files that load `ffi`, takes the text of each
   `ffi.cdef` with a literal string, and writes one file per source into
   the build directory. It only reads those folders. Nothing it collects
   is committed.
2. Run it over the neighbouring `tam-*` repositories. For each file, start
   a new `tam-moon` and a new `luajit`, run the cdefs, and print `sizeof`
   and every field's `offsetof` for each struct found. Report how many
   files there are, how many parse in both, and each difference. Fix ours
   until none differ. Add a small case to `layout.lua` for each bug found.
3. `arch/ffi.md`: how it works, in the style of `arch/jit.md`; and a
   table, "Differences from LuaJIT", with what to write instead. Include
   decisions 1, 2, 3 and 6, the missing global `bit`, and the missing
   `1ULL`.
4. Update `README` (the ffi and bit modules exist), `arch/README-arch`,
   `arch/data-structures.md` and `arch/dependencies.md`.
5. Mark PH04 done and set `VERSION` to 0.4.0.

**Then stop. Claude reviews before P05.**

## Acceptance

- Layouts and call results match LuaJIT for the same declarations, except
  for the decisions above.
- Every C declaration in our own scripts parses.
- `make test` and `make sanitize` pass.

## Dependencies

None added. `dlopen` is in libc.

## Risks

- A wrong type conversion corrupts memory silently. So everything goes
  through `tmf_push` and `tmf_store`, and sanitizers run each test.
- NULL as `nil` leaves holes in lists of pointers, and makes `if p then`
  false where LuaJIT says true. P06 looks for both.

## Open points

None.
