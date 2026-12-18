#ifndef TMF_CTYPE_H
#define TMF_CTYPE_H

/*
** C types for the ffi module. Types are described once and shared; a
** CType pointer stays valid until the Lua state closes, because every
** type is carved from arena blocks owned by one userdata in the
** registry (key "tmf.state"). Nothing frees a type, so no type is
** ever copied behind a holder's back: a const version is a fresh
** copy with isconst set, and a completed tag fills in the object
** that earlier pointers already refer to. A const copy of a struct,
** union or enum also points at the original in orig, because the
** copy is made while the original may still be incomplete; layout,
** members, size, alignment and completeness are read from the
** original through tmf_base.
**
** The registry also holds the name tables: "tmf.types" (typedef
** names), "tmf.tags" ("struct S" and the like), "tmf.consts"
** (integer constants), "tmf.funcs" and "tmf.vars" (declared
** functions and variables; each entry is a table with the type as
** light userdata in field "type" and the symbol name in "sym").
*/

#include <stddef.h>
#include <stdint.h>

#include "lua.h"

enum { CT_VOID, CT_BOOL, CT_INT, CT_FLOAT, CT_ENUM, CT_PTR, CT_ARRAY,
       CT_STRUCT, CT_UNION, CT_FUNC };

#define TMF_FCACHE_SIZE 16
#define TMF_FCACHE_MAXLEN 40 /* Lua 5.5 LUAI_MAXSHORTLEN */

typedef struct TmfFieldCacheEntry {
    const char *key;       /* anchored interned Lua short string */
    const struct CType *type;
    size_t offset;
} TmfFieldCacheEntry;

typedef struct TmfFieldCache {
    TmfFieldCacheEntry entries[TMF_FCACHE_SIZE];
} TmfFieldCache;

/*
** A name's first slot in a member cache; the next slot is its second
** chance. The key is the address of an interned short string, which
** stays unique because every cached name is anchored in the registry.
** cdata.c fills the cache and the JIT reads it, both through these.
*/
static inline size_t tmf_fcache_slot(const char *name) {
    return (((uintptr_t)name >> 5) ^ ((uintptr_t)name >> 12)) &
           (TMF_FCACHE_SIZE - 1);
}

static inline const TmfFieldCacheEntry *
tmf_fcache_find(const TmfFieldCache *fc, const char *name) {
    size_t h = tmf_fcache_slot(name);
    size_t h2 = (h + 1) & (TMF_FCACHE_SIZE - 1);
    if (fc == NULL) {
        return NULL;
    }
    if (fc->entries[h].key == name) {
        return &fc->entries[h];
    }
    if (fc->entries[h2].key == name) {
        return &fc->entries[h2];
    }
    return NULL;
}

struct TmfCallPlan;

typedef uint64_t (*TmfStubFn)(void *fn, const uint64_t *args);

typedef struct CField {
    char *name;            /* NULL for an anonymous struct or union */
    struct CType *type;
    size_t offset;
} CField;

typedef struct CType {
    int kind;
    int isunsigned, isconst, isvararg, isvla, complete;
    int isqmark;           /* array sized by [?], not [] */
    size_t size, align;
    struct CType *elem;    /* pointed to, element, or result type */
    size_t count;          /* array elements */
    CField *fields;        /* members, or function parameters */
    int nfields;
    char *name;            /* tag, for messages */
    struct CType *orig;    /* const copy of a tagged type: the original */
    struct TmfFieldCache *fcache; /* member lookup cache by interned name */
    struct TmfCallPlan *cplan;    /* precomputed ABI argument placement */
    TmfStubFn cstub;              /* JIT call stub, if built */
    uint8_t cstub_state;          /* 0: untested, 1: ready, 2: general only */
} CType;

typedef struct TmfBlock {
    struct TmfBlock *next;
    size_t used, cap;
} TmfBlock;

typedef struct TmfState {
    TmfBlock *blocks;
    int err;               /* saved errno value, for ffi.errno */
    lua_State *running;    /* thread inside tmf_call, or NULL */
    int pending;           /* callback error of the innermost
                              tmf_call: one of the values below */
    const void *mt_cdata;     /* lua_topointer of "tmf.cdata" */
    const void *mt_cdata_gc;  /* lua_topointer of "tmf.cdata.gc" */
    int mt_cdata_ref;         /* registry ref to "tmf.cdata" */
    int typecache_ref;        /* registry ref to "tmf.typecache" */
    int fnames_ref;           /* registry ref anchoring cached names */
} TmfState;

#define TMF_NOERROR    0
#define TMF_ERRORONTOP 1   /* on top of the running thread's stack */
#define TMF_STACKERROR 2   /* there was no room for an error object */

typedef struct CData {
    const CType *type;
    void *addr;
    size_t size;           /* bytes of value storage at addr */
    int istail;            /* a trailing [0] or [1] member; see tmf_istail */
} CData;

/* The per-state data, created on first use, and its registry key. */
TmfState *tmf_state(lua_State *L);
const void *tmf_statekey(void);

/* Arena allocation: zeroed, never freed individually. */
void *tmf_arena(TmfState *st, size_t size, size_t align);
char *tmf_arena_strndup(TmfState *st, const char *s, size_t n);

/* Pushes a registry name table and returns its absolute index. */
int tmf_table(lua_State *L, const char *key);

CType *tmf_newtype(TmfState *st);
CType *tmf_copytype(TmfState *st, const CType *t);

/*
** The original type behind a const copy of a struct, union or enum,
** or the type itself. Layout, members, size, alignment and
** completeness of a tagged type are read from its base.
*/
const CType *tmf_base(const CType *t);

/*
** Type equality for declarations: pointer and array types match when
** their elements match, functions when result and parameters match,
** tags only when they are the same object. Const is ignored.
*/
int tmf_sametype(const CType *a, const CType *b);

/* Writes the type as C would spell it; returns the length. */
size_t tmf_typename(char *buf, size_t sz, const CType *t);

/*
** Computes size, alignment and member offsets for an array, struct
** or union type, following the x86-64 System V ABI. A type that is
** already complete is left alone. Returns 0 on success, -1 on error
** with a message in err.
*/
int tmf_layout(CType *t, int packed, size_t alignmin,
               char *err, size_t errsz);

/*
** Finds a member by name, looking inside anonymous members. Returns
** its type and sets *offset, or NULL when there is no such member.
*/
const CType *tmf_field(const CType *t, const char *name, size_t *offset);

/* The declaration parser and the ffi table (cparse.c, ffi.c). */
int tmf_cdef(lua_State *L);
const CType *tmf_parsetype(lua_State *L, const char *text);
int tmf_openffi(lua_State *L);

/*
** Cdata values (cdata.c). tmf_push reads the C value at addr (a
** reference when parent is a stack index, for composite results)
** and tmf_store writes the Lua value at idx into addr. A type
** argument is a string, cached in the "tmf.typecache" registry
** table; tmf_cdtypeof is NULL for a value that is not a cdata.
*/
void tmf_push(lua_State *L, const CType *t, void *addr, int parent);
void tmf_store(lua_State *L, const CType *t, void *addr, int idx, int cast);
const CType *tmf_typearg(lua_State *L, int idx);
const CType *tmf_typearg_st(lua_State *L, TmfState *st, int idx);
const CType *tmf_cdtypeof(lua_State *L, int idx);
void tmf_initcdata(lua_State *L);
int tmf_ffi_new(lua_State *L);
int tmf_ffi_cast(lua_State *L);
int tmf_ffi_string(lua_State *L);
int tmf_ffi_copy(lua_State *L);
int tmf_ffi_fill(lua_State *L);
int tmf_ffi_errno(lua_State *L);

/*
** Storing a Lua function into a function pointer, and the callbacks
** that call back into Lua (callback.c). tmf_freestate frees a closing
** state's callback slots.
*/
void tmf_storefunction(lua_State *L, const CType *t, void *addr, int idx);
void tmf_freestate(TmfState *st);
int tmf_ffi_gc(lua_State *L);

/*
** Calling C (ffi.c). tmf_callfun calls the function of type ft at fn
** with the Lua arguments from stack index first upwards, and pushes
** the one result. tmf_cdataaddr is the address a cdata stands for:
** the pointer it holds, or its own storage, or NULL for a non-cdata.
*/
int tmf_callfun(lua_State *L, const CType *ft, void *fn, int first);
int tmf_callfun_st(lua_State *L, TmfState *st, const CType *ft, void *fn,
                   int first);
int tmf_ccall(lua_State *L);
int tmf_ptrcompat(const CData *cd, const CType *te, int cast);
int tmf_cdata_size(lua_State *L, int idx, size_t *out);
int tmf_cfuncaddr(lua_State *L, int idx, void **addr,
                  const CType **ft);
void *tmf_cdataaddr(lua_State *L, int idx);

#endif
