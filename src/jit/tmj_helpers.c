/*
 * The parts of instructions that compiled code leaves to C.
 *
 * Each helper does what luaV_execute does for the same instruction. Keep
 * them in step with lvm.c when a new Lua version is merged.
 */

#include "jit/tmj.h"

#if TMJ_ENABLED

#include "ffi/bit.h"
#include "jit/tmj_int.h"
#include "jit/tmj_x64.h"

#include "lapi.h"
#include "ldebug.h"
#include "ldo.h"
#include "lfunc.h"
#include "lgc.h"
#include "lobject.h"
#include "lopcodes.h"
#include "ltable.h"
#include "ltm.h"
#include "lvm.h"

#define FRAME() \
    CallInfo *ci = L->ci; \
    StkId base = ci->func.p + 1; \
    Instruction i = *pc; \
    StkId ra = base + GETARG_A(i)

#define KVAL() (clLvalue(s2v(ci->func.p))->p->k)
#define UPV(n) (clLvalue(s2v(ci->func.p))->upvals[n]->v.p)
#define VB() s2v(base + GETARG_B(i))
#define VC() s2v(base + GETARG_C(i))
#define RKC() (TESTARG_k(i) ? KVAL() + GETARG_C(i) : VC())

#define SAVEPC() (ci->u.l.savedpc = pc + 1)
/* Anything that can raise an error or run the collector needs both. */
#define SAVESTATE() (SAVEPC(), L->top.p = ci->top.p)

/* Collect garbage if it is time; live values end at limit. */
#define CHECKGC(limit) \
    luaC_condGC(L, (SAVEPC(), L->top.p = (limit)), (void)0)

/* Remember that h holds the value v, found by its string key. */
static void note(TmjCell *cell, const Table *h, const TValue *v) {
    cell->node = (uint32_t)((const char *)v - (const char *)h->node);
    cell->lsize = h->lsizenode;
}

/*
 * t[k] for a constant string key. Notes where the key lives in the cell, so
 * compiled code finds it without a search next time.
 */
static void getstr_slow(lua_State *L, CallInfo *ci, const Instruction *pc,
                        TValue *t, TValue *k, StkId ra, TmjCell *cell) {
    lu_byte tag = LUA_VNOTABLE;

    if (ttistable(t)) {
        const Table *h = hvalue(t);
        const TValue *v = luaH_Hgetshortstr(hvalue(t), tsvalue(k));

        if (!isempty(v)) {
            note(cell, h, v);
            setobj2s(L, ra, v);
            return;
        }
        tag = LUA_VABSTKEY;
    }
    SAVESTATE();
    luaV_finishget(L, t, k, ra, tag);
}

void tmj_h_gettabup(lua_State *L, const Instruction *pc, TmjCell *cell) {
    FRAME();
    getstr_slow(L, ci, pc, UPV(GETARG_B(i)), KVAL() + GETARG_C(i), ra, cell);
}

void tmj_h_getfield(lua_State *L, const Instruction *pc, TmjCell *cell) {
    FRAME();
    getstr_slow(L, ci, pc, VB(), KVAL() + GETARG_C(i), ra, cell);
}

void tmj_h_self(lua_State *L, const Instruction *pc, TmjCell *cell) {
    FRAME();
    TValue *t = VB();

    TValue *k = KVAL() + GETARG_C(i);
    Table *mt = NULL;

    setobj2s(L, ra + 1, t);
    if (ttisstring(t)) {
        mt = G(L)->mt[LUA_TSTRING];
    } else if (ttistable(t) &&
               isempty(luaH_Hgetshortstr(hvalue(t), tsvalue(k)))) {
        mt = hvalue(t)->metatable;
    }
    if (mt != NULL) {   /* a method is usually in the table __index names */
        const TValue *index = luaH_Hgetshortstr(mt, G(L)->tmname[TM_INDEX]);
        if (ttistable(index)) {
            const TValue *v = luaH_Hgetshortstr(hvalue(index), tsvalue(k));
            if (!isempty(v)) {
                note(cell + 1, mt, index);
                note(cell, hvalue(index), v);
                setobj2s(L, ra, v);
                return;
            }
        }
    }
    getstr_slow(L, ci, pc, t, k, ra, cell);
}

void tmj_h_gettable(lua_State *L, const Instruction *pc) {
    FRAME();
    TValue *rb = VB();
    TValue *rc = VC();
    lu_byte tag;

    if (ttisinteger(rc)) {
        luaV_fastgeti(rb, ivalue(rc), s2v(ra), tag);
    } else {
        luaV_fastget(rb, rc, s2v(ra), luaH_get, tag);
    }
    if (tagisempty(tag)) {
        SAVESTATE();
        luaV_finishget(L, rb, rc, ra, tag);
    }
}

void tmj_h_geti(lua_State *L, const Instruction *pc) {
    FRAME();
    TValue *rb = VB();
    int c = GETARG_C(i);
    lu_byte tag;

    luaV_fastgeti(rb, c, s2v(ra), tag);
    if (tagisempty(tag)) {
        TValue key;
        setivalue(&key, c);
        SAVESTATE();
        luaV_finishget(L, rb, &key, ra, tag);
    }
}

static void setstr_slow(lua_State *L, CallInfo *ci, const Instruction *pc,
                        TValue *t, TValue *k, TValue *v, TmjCell *cell) {
    int hres = HNOTATABLE;

    if (ttistable(t)) {
        Table *h = hvalue(t);
        TValue *slot = (TValue *)luaH_Hgetshortstr(h, tsvalue(k));

        if (!isempty(slot)) {
            cell->node = (uint32_t)((char *)slot - (char *)h->node);
            cell->lsize = h->lsizenode;
            setobj2t(L, slot, v);
            luaV_finishfastset(L, t, v);
            return;
        }
        hres = luaH_psetshortstr(h, tsvalue(k), v);
    }
    if (hres == HOK) {
        luaV_finishfastset(L, t, v);
    } else {
        SAVESTATE();
        luaV_finishset(L, t, k, v, hres);
    }
}

void tmj_h_settabup(lua_State *L, const Instruction *pc, TmjCell *cell) {
    FRAME();
    (void)ra;
    setstr_slow(L, ci, pc, UPV(GETARG_A(i)), KVAL() + GETARG_B(i), RKC(),
                cell);
}

void tmj_h_setfield(lua_State *L, const Instruction *pc, TmjCell *cell) {
    FRAME();
    setstr_slow(L, ci, pc, s2v(ra), KVAL() + GETARG_B(i), RKC(), cell);
}

void tmj_h_settable(lua_State *L, const Instruction *pc) {
    FRAME();
    TValue *rb = VB();
    TValue *rc = RKC();
    int hres;

    if (ttisinteger(rb)) {
        luaV_fastseti(s2v(ra), ivalue(rb), rc, hres);
    } else {
        luaV_fastset(s2v(ra), rb, rc, hres, luaH_pset);
    }
    if (hres == HOK) {
        luaV_finishfastset(L, s2v(ra), rc);
    } else {
        SAVESTATE();
        luaV_finishset(L, s2v(ra), rb, rc, hres);
    }
}

void tmj_h_seti(lua_State *L, const Instruction *pc) {
    FRAME();
    TValue *rc = RKC();
    int b = GETARG_B(i);
    int hres;

    luaV_fastseti(s2v(ra), b, rc, hres);
    if (hres == HOK) {
        luaV_finishfastset(L, s2v(ra), rc);
    } else {
        TValue key;
        setivalue(&key, b);
        SAVESTATE();
        luaV_finishset(L, s2v(ra), &key, rc, hres);
    }
}

void tmj_h_setupval(lua_State *L, const Instruction *pc) {
    FRAME();
    UpVal *uv = clLvalue(s2v(ci->func.p))->upvals[GETARG_B(i)];

    setobj(L, uv->v.p, s2v(ra));
    luaC_barrier(L, uv, s2v(ra));
}

/* A black table was given a collectable value. */
void tmj_h_barrierback(lua_State *L, GCObject *t) {
    luaC_barrierback_(L, t);
}

void tmj_h_newtable(lua_State *L, const Instruction *pc) {
    FRAME();
    unsigned b = cast_uint(GETARG_vB(i));
    unsigned c = cast_uint(GETARG_vC(i));
    Table *t;

    if (b > 0) {
        b = 1u << (b - 1);
    }
    if (TESTARG_k(i)) {
        c += cast_uint(GETARG_Ax(pc[1])) * (MAXARG_vC + 1);
    }
    ci->u.l.savedpc = pc + 2;   /* skip the extra argument */
    L->top.p = ra + 1;
    t = luaH_new(L);
    sethvalue2s(L, ra, t);
    if (b != 0 || c != 0) {
        luaH_resize(L, t, c, b);
    }
    luaC_condGC(L, (L->top.p = ra + 1), (void)0);
}

int tmj_h_arith(lua_State *L, const Instruction *pc) {
    FRAME();
    OpCode op = GET_OPCODE(i);
    TValue *v1 = VB();
    TValue *v2;
    TValue imm;
    int aop;

    SAVESTATE();   /* division by zero raises an error */
    if (op == OP_ADDI || op == OP_SHRI || op == OP_SHLI) {
        setivalue(&imm, GETARG_sC(i));
        v2 = &imm;
        aop = op == OP_ADDI ? LUA_OPADD : op == OP_SHRI ? LUA_OPSHR
                                                        : LUA_OPSHL;
        if (op == OP_SHLI) {   /* the immediate is the value to shift */
            v2 = v1;
            v1 = &imm;
        }
    } else if (op <= OP_BXORK) {
        v2 = KVAL() + GETARG_C(i);
        aop = (int)(op - OP_ADDK) + LUA_OPADD;
    } else {
        v2 = VC();
        aop = (int)(op - OP_ADD) + LUA_OPADD;
    }
    return luaO_rawarith(L, aop, v1, v2, s2v(ra));
}

void tmj_h_mmbin(lua_State *L, const Instruction *pc) {
    FRAME();
    StkId result = base + GETARG_A(pc[-1]);
    TMS tm = (TMS)GETARG_C(i);

    SAVESTATE();
    switch (GET_OPCODE(i)) {
    case OP_MMBIN:
        luaT_trybinTM(L, s2v(ra), VB(), result, tm);
        break;
    case OP_MMBINI:
        luaT_trybiniTM(L, s2v(ra), GETARG_sB(i), GETARG_k(i), result, tm);
        break;
    default:
        luaT_trybinassocTM(L, s2v(ra), KVAL() + GETARG_B(i), GETARG_k(i),
                           result, tm);
        break;
    }
}

void tmj_h_unary(lua_State *L, const Instruction *pc) {
    FRAME();
    TValue *rb = VB();

    SAVESTATE();
    switch (GET_OPCODE(i)) {
    case OP_UNM:
        if (!luaO_rawarith(L, LUA_OPUNM, rb, rb, s2v(ra))) {
            luaT_trybinTM(L, rb, rb, ra, TM_UNM);
        }
        break;
    case OP_BNOT:
        if (!luaO_rawarith(L, LUA_OPBNOT, rb, rb, s2v(ra))) {
            luaT_trybinTM(L, rb, rb, ra, TM_BNOT);
        }
        break;
    default:
        luaV_objlen(L, ra, rb);
        break;
    }
}

void tmj_h_concat(lua_State *L, const Instruction *pc) {
    FRAME();
    int n = GETARG_B(i);

    L->top.p = ra + n;
    SAVEPC();
    luaV_concat(L, n);
    CHECKGC(L->top.p);
}

void tmj_h_close(lua_State *L, const Instruction *pc) {
    FRAME();
    SAVESTATE();
    luaF_close(L, ra, LUA_OK, 1);
}

void tmj_h_tbc(lua_State *L, const Instruction *pc) {
    FRAME();
    SAVESTATE();
    luaF_newtbcupval(L, ra);
}

int tmj_h_compare(lua_State *L, const Instruction *pc) {
    FRAME();
    TValue *va = s2v(ra);
    int im = GETARG_sB(i);
    TMS tm;
    int inv;

    SAVESTATE();
    switch (GET_OPCODE(i)) {
    case OP_EQ:
        return luaV_equalobj(L, va, VB());
    case OP_EQK:
        return luaV_rawequalobj(va, KVAL() + GETARG_B(i));
    case OP_LT:
        return luaV_lessthan(L, va, VB());
    case OP_LE:
        return luaV_lessequal(L, va, VB());
    case OP_LTI:
        tm = TM_LT;
        inv = 0;
        break;
    case OP_LEI:
        tm = TM_LE;
        inv = 0;
        break;
    case OP_GTI:
        tm = TM_LT;
        inv = 1;
        break;
    default:
        tm = TM_LE;
        inv = 1;
        break;
    }
    return luaT_callorderiTM(L, va, im, inv, GETARG_C(i), tm);
}

/* Where to continue for the Lua function in the new frame ci. */
static TmjTarget start_target(lua_State *L, const CallInfo *ci) {
    TmjState *J = G(L)->jit;
    Proto *p = clLvalue(s2v(ci->func.p))->p;

    if (l_unlikely(L->hookmask)) {
        return J->exit_start;
    }
    if (p->jit == NULL) {
        tmj_count(L, p);
        if (p->jit == NULL) {
            return J->exit_start;
        }
    }
    return p->jit->mc + p->jit->entry[0];
}

/* Where to continue after the frame ci returned. */
static TmjTarget return_target(lua_State *L, const CallInfo *ci) {
    TmjState *J = G(L)->jit;

    if (ci->callstatus & CIST_FRESH) {
        return J->exit_done;
    }
    if (l_unlikely(L->hookmask) || ci->previous->u.l.jitret == NULL) {
        return J->exit_return;
    }
    return ci->previous->u.l.jitret;
}

/* Refuse before writing a slot so a normal call sees the original frame. */
static int fastbit(lua_CFunction f, StkId ra, int nargs) {
    uint32_t result;
    int arg = 2;

    if (nargs < 1 || !ttisinteger(s2v(ra + 1))) {
        return 0;
    }
    result = (uint32_t)ivalue(s2v(ra + 1));
    if (f == tmf_ror || f == tmf_lshift || f == tmf_rshift) {
        unsigned int count;

        if (nargs < 2 || !ttisinteger(s2v(ra + 2))) {
            return 0;
        }
        count = (uint32_t)ivalue(s2v(ra + 2)) & 31u;
        if (f == tmf_ror) {
            result = tmf_ror32(result, count);
        } else if (f == tmf_lshift) {
            result <<= count;
        } else {
            result >>= count;
        }
        arg = 3;
    } else if (f == tmf_bxor || f == tmf_band || f == tmf_bor) {
        for (; arg <= nargs; arg++) {
            const TValue *value = s2v(ra + arg);
            uint32_t operand;

            if (!ttisinteger(value)) {
                return 0;
            }
            operand = (uint32_t)ivalue(value);
            if (f == tmf_bxor) {
                result ^= operand;
            } else if (f == tmf_band) {
                result &= operand;
            } else {
                result |= operand;
            }
        }
    } else if (f == tmf_bnot) {
        result = ~result;
    } else if (f != tmf_tobit) {
        return 0;
    }
    for (; arg <= nargs; arg++) {
        if (!ttisinteger(s2v(ra + arg))) {
            return 0;
        }
    }
    setivalue(s2v(ra), tmf_signed32(result));
    return 1;
}

/* Do a few small library functions here, in their usual cases, when one
 * result is wanted. Returns 0 to make a normal call. */
static int fastcall(lua_State *L, StkId ra, int nargs) {
    const TmjState *J = G(L)->jit;
    lua_CFunction f = fvalue(s2v(ra));
    const TValue *x = s2v(ra + 1);

    /* A normal call would grow the stack first; let it. */
    if (L->stack_last.p - (ra + 1 + nargs) <= LUA_MINSTACK) {
        return 0;
    }
    if (f == J->byte) {
        const TValue *n = s2v(ra + 2);
        size_t len;
        const char *s;

        if (nargs != 2 || !ttisstring(x) || !ttisinteger(n)) {
            return 0;
        }
        s = getlstr(tsvalue(x), len);
        if (l_castS2U(ivalue(n)) - 1u >= len) {
            return 0;
        }
        setivalue(s2v(ra), cast_uchar(s[ivalue(n) - 1]));
        return 1;
    }
    if (f == J->floor && nargs == 1) {
        lua_Integer n;

        if (!ttisnumber(x) || !luaV_tointegerns(x, &n, F2Ifloor)) {
            return 0;
        }
        setivalue(s2v(ra), n);
        return 1;
    }
    return fastbit(f, ra, nargs);
}

TmjTarget tmj_h_call(lua_State *L, const Instruction *pc) {
    FRAME();
    int b = GETARG_B(i);
    int c = GETARG_C(i);
    CallInfo *newci;

    if (ttislcf(s2v(ra)) && (c == 2 || c == 0) && L->hookmask == 0) {
        int nargs = (b != 0 ? b : cast_int(L->top.p - ra)) - 1;

        if (fastcall(L, ra, nargs)) {
            if (c == 0) {
                L->top.p = ra + 1;
            }
            return NULL;
        }
    }

    if (b != 0) {
        L->top.p = ra + b;
    }
    SAVEPC();
    newci = luaD_precall(L, ra, c - 1);
    return newci == NULL ? NULL : start_target(L, newci);
}

TmjTarget tmj_h_tailcall(lua_State *L, const Instruction *pc) {
    FRAME();
    int b = GETARG_B(i);
    int nparams1 = GETARG_C(i);
    int delta = nparams1 ? ci->u.l.nextraargs + nparams1 : 0;
    int n;

    if (b != 0) {
        L->top.p = ra + b;
    } else {
        b = cast_int(L->top.p - ra);
    }
    SAVEPC();
    if (TESTARG_k(i)) {
        luaF_closeupval(L, base);
    }
    n = luaD_pretailcall(L, ci, ra, b, delta);
    if (n < 0) {
        return start_target(L, ci);
    }
    ci->func.p -= delta;
    luaD_poscall(L, ci, n);
    return return_target(L, ci);
}

TmjTarget tmj_h_return(lua_State *L, const Instruction *pc) {
    FRAME();
    int n;

    switch (GET_OPCODE(i)) {
    case OP_RETURN0:
        n = 0;
        SAVEPC();
        break;
    case OP_RETURN1:
        n = 1;
        SAVEPC();
        break;
    default: {
        int nparams1 = GETARG_C(i);
        n = GETARG_B(i) - 1;
        if (n < 0) {
            n = cast_int(L->top.p - ra);
        }
        SAVEPC();
        if (TESTARG_k(i)) {
            ci->u2.nres = n;
            if (L->top.p < ci->top.p) {
                L->top.p = ci->top.p;
            }
            luaF_close(L, base, CLOSEKTOP, 1);
            ra = ci->func.p + 1 + GETARG_A(i);   /* the stack may move */
        }
        if (nparams1) {
            ci->func.p -= ci->u.l.nextraargs + nparams1;
        }
        break;
    }
    }
    L->top.p = ra + n;
    luaD_poscall(L, ci, n);
    return return_target(L, ci);
}

int tmj_h_forprep(lua_State *L, const Instruction *pc) {
    FRAME();
    SAVESTATE();
    return luaV_forprep(L, ra);
}

/* Float loops only; never raises an error. */
int tmj_h_forloop(lua_State *L, const Instruction *pc) {
    FRAME();
    lua_Number step = fltvalue(s2v(ra + 1));
    lua_Number limit = fltvalue(s2v(ra));
    lua_Number idx = luai_numadd(L, fltvalue(s2v(ra + 2)), step);

    if (luai_numlt(0, step) ? luai_numle(idx, limit)
                            : luai_numle(limit, idx)) {
        chgfltvalue(s2v(ra + 2), idx);
        return 1;
    }
    return 0;
}

void tmj_h_tforprep(lua_State *L, const Instruction *pc) {
    FRAME();
    TValue temp;

    setobj(L, &temp, s2v(ra + 3));
    setobjs2s(L, ra + 3, ra + 2);
    setobj2s(L, ra + 2, &temp);
    SAVESTATE();
    luaF_newtbcupval(L, ra + 2);
}

void tmj_h_tforcall(lua_State *L, const Instruction *pc) {
    FRAME();

    setobjs2s(L, ra + 5, ra + 3);
    setobjs2s(L, ra + 4, ra + 1);
    setobjs2s(L, ra + 3, ra);
    L->top.p = ra + 3 + 3;
    SAVEPC();
    luaD_call(L, ra + 3, GETARG_C(i));
}

void tmj_h_setlist(lua_State *L, const Instruction *pc) {
    FRAME();
    unsigned n = cast_uint(GETARG_vB(i));
    unsigned last = cast_uint(GETARG_vC(i));
    Table *h = hvalue(s2v(ra));

    if (n == 0) {
        n = cast_uint(L->top.p - ra) - 1;
    } else {
        L->top.p = ci->top.p;
    }
    last += n;
    ci->u.l.savedpc = pc + 1;
    if (TESTARG_k(i)) {
        last += cast_uint(GETARG_Ax(pc[1])) * (MAXARG_vC + 1);
        ci->u.l.savedpc = pc + 2;
    }
    if (last > h->asize) {
        luaH_resizearray(L, h, last);
    }
    for (; n > 0; n--) {
        TValue *val = s2v(ra + n);
        obj2arr(h, last - 1, val);
        last--;
        luaC_barrierback(L, obj2gco(h), val);
    }
}

void tmj_h_closure(lua_State *L, const Instruction *pc) {
    FRAME();
    LClosure *cl = clLvalue(s2v(ci->func.p));

    SAVESTATE();
    luaV_pushclosure(L, cl->p->p[GETARG_Bx(i)], cl->upvals, base, ra);
    CHECKGC(ra + 1);
}

void tmj_h_vararg(lua_State *L, const Instruction *pc) {
    FRAME();

    if (GET_OPCODE(i) == OP_GETVARG) {
        luaT_getvararg(ci, ra, VC());
        return;
    }
    SAVESTATE();
    luaT_getvarargs(L, ci, ra, GETARG_C(i) - 1,
                    TESTARG_k(i) ? GETARG_B(i) : -1);
}

void tmj_h_errnnil(lua_State *L, const Instruction *pc) {
    FRAME();
    (void)ra;
    SAVESTATE();
    luaG_errnnil(L, clLvalue(s2v(ci->func.p)), GETARG_Bx(i));
}

void tmj_h_varargprep(lua_State *L, const Instruction *pc) {
    CallInfo *ci = L->ci;
    SAVEPC();
    luaT_adjustvarargs(L, ci, clLvalue(s2v(ci->func.p))->p);
}

/* A loop has run often: give it code for the types it uses now. */
void tmj_h_hotloop(lua_State *L, const Instruction *pc) {
    const Proto *cp = clLvalue(s2v(L->ci->func.p))->p;
    Proto *p = (Proto *)cp;
    TmjState *J = G(L)->jit;
    const Instruction *at;
    TmjLoop *loop = tmj_loops(p->jit);

    for (at = p->code; at < pc; at++) {
        loop += tmj_loopstart(p->code, (int)(at - p->code)) >= 0;
    }
    if (J->mode == TMJ_MODE_OFF) {
        loop->count = TMJ_HOTLOOP;
        return;
    }
    if (loop->tries >= TMJ_LOOPTRIES) {
        return;   /* the count goes negative: not asked again for long */
    }
    loop->budget = TMJ_LOOPBUDGET;
    if (tmj_compileloop(L, J, p, (int)(pc - p->code), loop) == 0) {
        J->loops++;
        loop->tries++;
    } else {
        loop->tries = TMJ_LOOPTRIES;
    }
}

/* The loop's types keep changing. Forget its code and watch it again. */
void tmj_h_droploop(TmjLoop *loop) {
    loop->code = NULL;
    loop->count = TMJ_HOTLOOP;
}

int tmj_h_trap(lua_State *L, const Instruction *pc) {
    CallInfo *ci = L->ci;

    if (L->hookmask == 0) {   /* only the stack moved */
        ci->u.l.trap = 0;
        return 0;
    }
    ci->u.l.savedpc = pc;
    return 1;
}

#endif
