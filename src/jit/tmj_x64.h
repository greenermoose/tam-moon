#ifndef TMJ_X64_H
#define TMJ_X64_H

/* Layout facts shared by both x86-64 code generators. */

#include <string.h>

#include "jit/tmj_int.h"

#include "lfunc.h"
#include "lgc.h"
#include "lobject.h"
#include "lopcodes.h"
#include "lstate.h"
#include "ltable.h"
#include "lvm.h"

#define SLOT(r) ((int)(r) * (int)sizeof(StackValue))
#define TAG(r) (SLOT(r) + (int)offsetof(TValue, tt_))
#define CELL(n) ((int)(n) * (int)sizeof(TmjCell))

#define T_INT LUA_VNUMINT
#define T_FLT LUA_VNUMFLT
#define T_TAB ctb(LUA_VTABLE)
#define T_SHR ctb(LUA_VSHRSTR)
#define T_UDATA ctb(LUA_VUSERDATA)

#define CDATA_OFS ((int)udatamemoffset(2))

enum {
    TMJ_CD_NONE = 0,
    TMJ_CD_I8,
    TMJ_CD_U8,
    TMJ_CD_I16,
    TMJ_CD_U16,
    TMJ_CD_I32,
    TMJ_CD_U32,
    TMJ_CD_I64,
    TMJ_CD_F32,
    TMJ_CD_F64,
    TMJ_CD_BOOL
};

#define TMJ_CD_PTR 1u

#define OFS_HOOKMASK ((int)offsetof(lua_State, hookmask))
#define OFS_TRAP ((int)offsetof(CallInfo, u.l.trap))
#define OFS_JITRET ((int)offsetof(CallInfo, u.l.jitret))
#define ARRTAG ((int)sizeof(unsigned))   /* tags start after the hint */

_Static_assert(sizeof(StackValue) == 16, "stack slots are 16 bytes");
_Static_assert(sizeof(Value) == 8, "values are 8 bytes");
_Static_assert(sizeof(l_signalT) == 4, "trap is tested as 32 bits");
_Static_assert(offsetof(Node, u.value_) == 0, "node value comes first");
_Static_assert(LUA_VNIL == 0, "nil's tag is zero");

static inline uint64_t tmj_bits(const TValue *k) {
    uint64_t v;
    memcpy(&v, &k->value_, sizeof v);
    return v;
}

static inline int tmj_fits32(lua_Integer v) {
    return v >= INT32_MIN && v <= INT32_MAX;
}

/* How many TmjCells the instruction uses; they are numbered in order. A
 * method lookup has a second one, for __index in the metatable. */
static inline int tmj_cells(OpCode op) {
    switch (op) {
    case OP_GETTABUP: case OP_GETFIELD: case OP_SETTABUP: case OP_SETFIELD:
    case OP_GETTABLE: case OP_SETTABLE: case OP_GETI: case OP_SETI:
        return 1;
    case OP_SELF:
        return 2;
    default:
        return 0;
    }
}

/* Whether the instruction ends a loop, and where the loop starts. Such
 * instructions have a TmjLoop each, also numbered in order. */
static inline int tmj_loopstart(const Instruction *code, int pc) {
    Instruction i = code[pc];

    switch (GET_OPCODE(i)) {
    case OP_FORLOOP: case OP_TFORLOOP:
        return pc + 1 - GETARG_Bx(i);
    case OP_JMP:
        return GETARG_sJ(i) < 0 ? pc + 1 + GETARG_sJ(i) : -1;
    default:
        return -1;
    }
}

#endif
