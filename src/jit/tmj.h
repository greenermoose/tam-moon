#ifndef TMJ_H
#define TMJ_H

/*
 * tam-moon's JIT: the interface Lua's core uses.
 *
 * A function that runs often is compiled whole. Its compiled code works on
 * the same Lua stack as the interpreter, so either can take over from the
 * other at the points listed in TmjCode.entry. arch/jit.md explains how.
 */

#include <stddef.h>
#include <stdint.h>

#include "lobject.h"
#include "lstate.h"

#if defined(__x86_64__) && defined(__linux__) && !defined(TMJ_DISABLE)
#define TMJ_ENABLED 1
#else
#define TMJ_ENABLED 0
#endif

/* Why compiled code came back to the interpreter. In each case L->ci is
 * the frame to continue. */
enum {
    TMJ_DONE = 0,    /* the frame luaV_execute started with has returned */
    TMJ_RESUME = 1,  /* continue at savedpc, which must run interpreted */
    TMJ_START = 2,   /* begin the new frame in L->ci */
    TMJ_RETURN = 3   /* a callee returned to the frame in L->ci */
};

enum { TMJ_MODE_OFF, TMJ_MODE_ON, TMJ_MODE_ALWAYS };

/* Remembers where a constant key was last found in a table's hash part,
 * or the cdata layout last seen at a field or index instruction. */
typedef struct TmjCell {
    uint32_t node;       /* byte offset into the node array */
    uint8_t lsize;       /* lsizenode of the table it was found in */
    uint8_t ckind;       /* TmjCdataKind: 0 if no cdata cached */
    uint8_t cflags;      /* bit 0: dereference cd->addr */
    uint8_t tries;
    uint32_t coff;       /* member byte offset, or element size */
    uint32_t unused;
    const void *cmt;     /* expected Udata.metatable, or NULL */
    const void *ctype;   /* expected CData.type, or NULL */
} TmjCell;

/* Per loop: code made for that loop alone, entered where it jumps back. */
typedef struct TmjLoop {
    const void *code;         /* NULL: none yet, or given up */
    int32_t count;            /* iterations left before making some */
    int32_t budget;           /* early exits left before dropping it */
    int32_t tries;
    int32_t unused;
    struct TmjArena *arena[3];   /* where each try's code is, for freeing */
} TmjLoop;

typedef struct TmjCode {
    uint8_t *mc;        /* machine code, executable and read-only */
    const void *start;  /* where a call from compiled code begins */
    size_t size;
    struct TmjArena *arena;
    TmjCell *cells;     /* ncells of these, then nloops TmjLoops */
    int ncells;
    int nloops;
    /* Per bytecode instruction: the offset in mc where the interpreter may
       enter, or 0. Then, again per instruction, the offset of its code. */
    uint32_t entry[];
} TmjCode;

#if TMJ_ENABLED

LUAI_FUNC int tmj_init(global_State *g);      /* 0 if out of memory */
LUAI_FUNC void tmj_close(global_State *g);
LUAI_FUNC void tmj_freeproto(global_State *g, Proto *p);
LUAI_FUNC int tmj_hotcount(const global_State *g);

/* The function's counter ran out: compile it. Never raises an error. On
 * failure the function stays interpreted for good. */
LUAI_FUNC void tmj_hot(lua_State *L, Proto *p);

/* Run compiled code at addr in frame ci. Returns a TMJ_ reason. */
LUAI_FUNC int tmj_enter(lua_State *L, CallInfo *ci, const void *addr);

/* Where compiled code can start at pc, or NULL. */
static inline const void *tmj_entry(const Proto *p, const Instruction *pc) {
    uint32_t e = p->jit->entry[pc - p->code];
    return e == 0 ? NULL : p->jit->mc + e;
}

#define tmj_count(L, p) \
    do { \
        if ((p)->hot > 0 && --(p)->hot == 0) { \
            tmj_hot(L, p); \
        } \
    } while (0)

#endif

/* Mode control and counters for the standalone program and the jit
 * library. Safe to call where the JIT is not built in. */
LUA_API void tmj_setmode(lua_State *L, int mode);
LUAMOD_API int tmj_openlib(lua_State *L);

#endif
