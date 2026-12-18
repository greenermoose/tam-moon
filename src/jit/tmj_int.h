#ifndef TMJ_INT_H
#define TMJ_INT_H

/* Shared between the JIT's own source files. */

#include "jit/tmj.h"

/* Entries and loop iterations before a function is compiled. */
#define TMJ_HOT 200
/* Further iterations before a loop gets code of its own, and after how many
 * early exits that code is dropped and made again. */
#define TMJ_HOTLOOP 100
#define TMJ_LOOPBUDGET 5000
#define TMJ_LOOPTRIES 3
/* Functions longer than this stay interpreted. */
#define TMJ_MAXCODE 20000
/* Total machine code per Lua state. */
#define TMJ_MAXMCODE ((size_t)64 << 20)

typedef struct TmjArena {
    struct TmjArena *next;
    uint8_t *base;
    size_t size;
    size_t used;
    int live;   /* functions whose code is in here */
    int perm;   /* holds code that lives as long as the state */
} TmjArena;

struct CType;
struct TmfState;

typedef struct TmjState {
    int mode;
    TmjArena *arenas;
    size_t mcode;        /* bytes mapped */
    unsigned compiled;   /* functions compiled so far */
    unsigned failed;
    unsigned loops;      /* loops given code of their own */
    /* Shared code stubs. */
    int (*enter)(lua_State *L, CallInfo *ci, const void *addr);
    const void *exit_start;
    const void *exit_return;
    const void *exit_done;
    /* Iterators that compiled loops run without a call, or NULL. */
    lua_CFunction next;
    lua_CFunction ipairs_iter;
    /* Library functions that tmj_h_call does itself, or NULL. */
    lua_CFunction byte;
    lua_CFunction floor;
    /* FFI state cached after ffi is loaded, or NULL. */
    struct TmfState *ffi;
} TmjState;

/* Reserve size bytes of writable code memory. Returns NULL when out of
 * memory or over the limit. Finish with tmj_mcommit before running it. */
uint8_t *tmj_malloc(TmjState *J, size_t size, TmjArena **arena);
/* The same for code kept until the state closes: the shared stubs and FFI
 * call stubs. It goes in small arenas of its own, so it never keeps a
 * function's arena from being reused. Never tmj_mfree its arena. */
uint8_t *tmj_mallocperm(TmjState *J, size_t size, TmjArena **arena);
/* Make the arena executable again. Returns 0, or -1 on failure. */
int tmj_mcommit(TmjArena *arena);
void tmj_mfree(TmjArena *arena);

static inline TmjLoop *tmj_loops(const TmjCode *c) {
    return (TmjLoop *)(void *)(c->cells + c->ncells);
}

/* Offsets of each instruction's code; 0 if it was folded into another. */
static inline uint32_t *tmj_addr(TmjCode *c, int n) {
    return c->entry + n;
}

/* tmj_loop_x64.dasc: make code for the loop that instruction pc ends, for
 * the types its variables have now. Returns 0, or -1 if it cannot. */
int tmj_compileloop(lua_State *L, TmjState *J, Proto *p, int pc,
                    TmjLoop *loop);

/* tmj_x64.dasc. Both return 0, or -1 and leave the state unchanged. */
int tmj_buildstubs(TmjState *J);
int tmj_compile(lua_State *L, TmjState *J, Proto *p);
uint64_t (*tmj_buildffistub(TmjState *J, const struct CType *ft))
    (void *fn, const uint64_t *args);

/*
 * tmj_helpers.c: the parts of instructions that compiled code leaves to C.
 * Each takes the address of its own instruction. Any of them can raise an
 * error, move the stack or run other Lua code, unless noted.
 */
typedef const void *TmjTarget;   /* code address to continue at */

void tmj_h_gettabup(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_gettable(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_geti(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_getfield(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_self(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_settabup(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_settable(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_seti(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_setfield(lua_State *L, const Instruction *pc, TmjCell *cell);
void tmj_h_setupval(lua_State *L, const Instruction *pc);
void tmj_h_barrierback(lua_State *L, GCObject *t);
void tmj_h_newtable(lua_State *L, const Instruction *pc);
int tmj_h_arith(lua_State *L, const Instruction *pc);  /* 0: try MMBIN */
void tmj_h_mmbin(lua_State *L, const Instruction *pc);
void tmj_h_unary(lua_State *L, const Instruction *pc);
void tmj_h_concat(lua_State *L, const Instruction *pc);
void tmj_h_close(lua_State *L, const Instruction *pc);
void tmj_h_tbc(lua_State *L, const Instruction *pc);
int tmj_h_compare(lua_State *L, const Instruction *pc);  /* the condition */
TmjTarget tmj_h_call(lua_State *L, const Instruction *pc);  /* NULL: done */
TmjTarget tmj_h_tailcall(lua_State *L, const Instruction *pc);
TmjTarget tmj_h_return(lua_State *L, const Instruction *pc);
int tmj_h_forprep(lua_State *L, const Instruction *pc);  /* 1: skip loop */
int tmj_h_forloop(lua_State *L, const Instruction *pc);  /* 1: continue */
void tmj_h_tforprep(lua_State *L, const Instruction *pc);
void tmj_h_tforcall(lua_State *L, const Instruction *pc);
void tmj_h_setlist(lua_State *L, const Instruction *pc);
void tmj_h_closure(lua_State *L, const Instruction *pc);
void tmj_h_vararg(lua_State *L, const Instruction *pc);
void tmj_h_errnnil(lua_State *L, const Instruction *pc);
void tmj_h_varargprep(lua_State *L, const Instruction *pc);
void tmj_h_hotloop(lua_State *L, const Instruction *pc);
void tmj_h_droploop(TmjLoop *loop);
/* The frame's trap flag is set. Returns 1 if hooks need the interpreter;
 * pc is the next instruction to run. */
int tmj_h_trap(lua_State *L, const Instruction *pc);

#endif
