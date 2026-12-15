/*
** Calls from C into Lua, in both directions. Storing a Lua function
** into a function pointer takes one of the 32 callback slots from
** x64.h, records the function's type there and anchors the function
** in the owning state's registry, so the C pointer stays callable.
** A slot is never reused while its state lives: C may keep the
** pointer after the Lua value that created it is gone, and an
** implicitly made slot (one made without a cast) is never freed at
** all short of the state closing. Slots belong to the process;
** each records its owning state, and a state's slots are freed
** when the state closes.
**
** tmf_callback runs the Lua function under lua_pcall, so an error
** cannot longjmp over the C frames between here and Lua. The first
** error is kept in the registry and raised by tmf_callfun when the
** outermost tmf_call has returned (see ffi.c); the callback itself
** returns 0 to C. A callback reached with no call of ours running
** uses its owning state's main thread.
*/

#include <stdint.h>
#include <string.h>

#include "ffi/ctype.h"
#include "ffi/x64.h"
#include "lauxlib.h"
#include "lua.h"

typedef struct TmfSlot {
    TmfState *state;       /* NULL when the slot is free */
    lua_State *mainth;     /* the owning state's main thread */
    const CType *type;     /* the function type */
    int ref;               /* registry ref to the Lua function */
    int implicit;          /* made without a cast */
} TmfSlot;

static TmfSlot tmf_slots[TMF_NCALLBACKS];

/* The main thread of the state L belongs to. */
static lua_State *tmf_mainth(lua_State *L) {
    lua_State *mainth;
    lua_rawgeti(L, LUA_REGISTRYINDEX, LUA_RIDX_MAINTHREAD);
    mainth = lua_tothread(L, -1);
    lua_pop(L, 1);
    return mainth;
}

/* Keeps the error object on top of L's stack as the pending error,
** unless one is already pending; the first error wins. */
static void tmf_saveerror(lua_State *L, TmfState *st) {
    if (st->errref == LUA_NOREF) {
        st->errref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    else {
        lua_pop(L, 1);
    }
}

static void tmf_seterror(lua_State *L, TmfState *st, const char *msg) {
    lua_pushstring(L, msg);
    tmf_saveerror(L, st);
}

void tmf_raisepending(lua_State *L) {
    TmfState *st = tmf_state(L);
    int ref;
    if (st->errref == LUA_NOREF) {
        return;
    }
    ref = st->errref;
    st->errref = LUA_NOREF;
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    luaL_unref(L, LUA_REGISTRYINDEX, ref);
    lua_error(L);
}

void tmf_freestate(TmfState *st) {
    int i;
    for (i = 0; i < TMF_NCALLBACKS; i++) {
        if (tmf_slots[i].state == st) {
            tmf_slots[i].state = NULL;
            tmf_slots[i].mainth = NULL;
            tmf_slots[i].type = NULL;
            tmf_slots[i].ref = LUA_NOREF;
            tmf_slots[i].implicit = 0;
        }
    }
}

void tmf_storefunction(lua_State *L, const CType *t, void *addr, int idx,
                       int cast) {
    int i;
    TmfSlot *slot = NULL;
    void *p;
    for (i = 0; i < TMF_NCALLBACKS; i++) {
        if (tmf_slots[i].state == NULL) {
            slot = &tmf_slots[i];
            break;
        }
    }
    if (slot == NULL) {
        luaL_error(L, "too many callbacks");
    }
    /* Take the slot before anchoring the function: luaL_ref can
    ** raise, and a taken slot with no ref is inert, while a leaked
    ** function would be anchored by nothing. */
    slot->state = tmf_state(L);
    slot->mainth = tmf_mainth(L);
    slot->type = t;
    slot->ref = LUA_NOREF;
    slot->implicit = !cast;
    lua_pushvalue(L, idx);
    slot->ref = luaL_ref(L, LUA_REGISTRYINDEX);
    p = tmf_callbackaddr(slot - tmf_slots);
    memcpy(addr, &p, sizeof p);
}

/* Storing the callback result, done inside a protected call so a
** conversion error is kept like any other callback error. */
typedef struct TmfResult {
    const CType *type;
    uint64_t slot;
} TmfResult;

static int tmf_storeresult(lua_State *L) {
    TmfResult *r = lua_touserdata(L, lua_upvalueindex(1));
    tmf_store(L, r->type, &r->slot, 1, 0);
    return 0;
}

void tmf_callback(int slot, TmfCallbackFrame *frame) {
    TmfSlot *s;
    TmfState *st;
    const CType *ft;
    const CType *rt;
    lua_State *L;
    int nf, ngpr = 0, nfpr = 0, nstack = 0;
    int i, status;
    TmfResult r;

    frame->rax = 0;
    frame->xmm0 = 0;
    if (slot < 0 || slot >= TMF_NCALLBACKS) {
        return;
    }
    s = &tmf_slots[slot];
    if (s->state == NULL) {
        return;
    }
    st = s->state;
    ft = tmf_base(s->type);
    /* Run on the thread inside our call when there is one and it
    ** belongs to this state; otherwise on the main thread. */
    L = s->mainth;
    if (st->running != NULL && tmf_mainth(st->running) == s->mainth) {
        L = st->running;
    }
    if (ft == NULL || ft->kind != CT_FUNC) {
        tmf_seterror(L, st, "callback has no function type");
        return;
    }
    if (ft->isvararg) {
        tmf_seterror(L, st, "variadic callbacks are not supported");
        return;
    }
    rt = tmf_base(ft->elem);
    if (rt != NULL && (rt->kind == CT_STRUCT || rt->kind == CT_UNION ||
                       rt->kind == CT_ARRAY)) {
        char tn[160];
        tmf_typename(tn, sizeof tn, rt);
        lua_pushfstring(L, "returning '%s' by value is not supported", tn);
        tmf_saveerror(L, st);
        return;
    }
    nf = ft->nfields;
    for (i = 0; i < nf; i++) {
        const CType *pt = tmf_base(ft->fields[i].type);
        if (pt->kind == CT_STRUCT || pt->kind == CT_UNION ||
            pt->kind == CT_ARRAY) {
            char tn[160];
            tmf_typename(tn, sizeof tn, pt);
            lua_pushfstring(L, "passing '%s' by value is not "
                               "supported", tn);
            tmf_saveerror(L, st);
            return;
        }
    }
    if (!lua_checkstack(L, nf + 2)) {
        tmf_seterror(L, st, "stack overflow in callback");
        return;
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, s->ref);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        tmf_seterror(L, st, "callback function is gone");
        return;
    }
    /* Arguments arrive by the same rules tmf_callfun places them:
    ** integers and pointers in gpr[0..5], floats in fpr[0..7], the
    ** rest on the stack in order. */
    for (i = 0; i < nf; i++) {
        const CType *pt = ft->fields[i].type;
        uint64_t v = 0;
        if (tmf_base(pt)->kind == CT_FLOAT) {
            v = nfpr < 8 ? frame->fpr[nfpr++] : frame->stack[nstack++];
        }
        else {
            v = ngpr < 6 ? frame->gpr[ngpr++] : frame->stack[nstack++];
        }
        tmf_push(L, pt, &v, 0);
    }
    status = lua_pcall(L, nf, 1, 0);
    if (status != LUA_OK) {
        tmf_saveerror(L, st);
        return;
    }
    if (rt == NULL || rt->kind == CT_VOID) {
        lua_pop(L, 1);
        return;
    }
    memset(&r, 0, sizeof r);
    r.type = rt;
    lua_pushlightuserdata(L, &r);
    lua_pushcclosure(L, tmf_storeresult, 1);
    lua_insert(L, -2);
    status = lua_pcall(L, 1, 0, 0);
    if (status != LUA_OK) {
        tmf_saveerror(L, st);
        return;
    }
    if (rt->kind == CT_FLOAT) {
        frame->xmm0 = r.slot;
    }
    else {
        frame->rax = r.slot;
    }
}
