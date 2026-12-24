/*
** Calls from C into Lua. Storing a Lua function into a function
** pointer takes one of the 32 callback slots from call.h, records the
** function's type there and anchors the function in the owning
** state's registry, so the C pointer stays callable. A slot is never
** freed while its state lives, because C may keep the pointer after
** the Lua value that created it is gone; storing the same function
** as the same type again gives the same slot. Slots belong to the
** process; each records its owning state, and a state's slots are
** freed when the state closes.
**
** tmf_callback does everything that can raise an error inside one
** lua_pcall, so no error longjmps over the C frames between here and
** Lua. The first error of a C call stays on the stack of the thread
** that made the call, marked by st->pending, and tmf_callfun raises
** it when that call returns (see ffi.c); the callback itself returns
** 0 to C. A callback reached with no call of ours running uses its
** owning state's main thread, and its error becomes a Lua warning.
*/

#include <errno.h>
#include <stdint.h>
#include <string.h>

#include "ffi/ctype.h"
#include "ffi/call.h"
#include "lauxlib.h"
#include "lua.h"

typedef struct TmfSlot {
    TmfState *state;       /* NULL when the slot is free */
    lua_State *mainth;     /* the owning state's main thread */
    const CType *type;     /* the function type */
    int ref;               /* registry ref to the Lua function */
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

void tmf_freestate(TmfState *st) {
    int i;
    for (i = 0; i < TMF_NCALLBACKS; i++) {
        if (tmf_slots[i].state == st) {
            memset(&tmf_slots[i], 0, sizeof tmf_slots[i]);
        }
    }
}

void tmf_storefunction(lua_State *L, const CType *t, void *addr, int idx) {
    TmfState *st = tmf_state(L);
    lua_State *mainth = tmf_mainth(L);
    TmfSlot *slot = NULL;
    void *p;
    int i, ref;
    idx = lua_absindex(L, idx);
    for (i = 0; i < TMF_NCALLBACKS; i++) {
        TmfSlot *s = &tmf_slots[i];
        if (s->state == NULL) {
            if (slot == NULL) {
                slot = s;
            }
        }
        else if (s->state == st && tmf_sametype(s->type, t)) {
            int same;
            lua_rawgeti(L, LUA_REGISTRYINDEX, s->ref);
            same = lua_rawequal(L, -1, idx);
            lua_pop(L, 1);
            if (same) {
                p = tmf_callbackaddr(i);
                memcpy(addr, &p, sizeof p);
                return;
            }
        }
    }
    if (slot == NULL) {
        luaL_error(L, "too many callbacks");
        return;
    }
    /* luaL_ref can raise, so the slot is taken only after it. */
    lua_pushvalue(L, idx);
    ref = luaL_ref(L, LUA_REGISTRYINDEX);
    slot->state = st;
    slot->mainth = mainth;
    slot->type = t;
    slot->ref = ref;
    p = tmf_callbackaddr((int)(slot - tmf_slots));
    memcpy(addr, &p, sizeof p);
}

typedef struct TmfRun {
    const TmfSlot *slot;
    const TmfCallbackFrame *frame;
    uint64_t result;
    int isfloat;           /* the result belongs in rfloat */
} TmfRun;

/* Raises an error for a type a callback cannot take or return. */
static void tmf_checktype(lua_State *L, const CType *t, const char *what) {
    char tn[160];
    if (t->kind == CT_STRUCT || t->kind == CT_UNION ||
        t->kind == CT_ARRAY) {
        tmf_typename(tn, sizeof tn, t);
        luaL_error(L, "%s '%s' by value is not supported", what, tn);
    }
    if (t->kind == CT_FLOAT && t->size > 8) {
        tmf_typename(tn, sizeof tn, t);
        luaL_error(L, "%s '%s' is not supported", what, tn);
    }
}

/* The body of a callback, run by lua_pcall with a TmfRun. */
static int tmf_runcallback(lua_State *L) {
    TmfRun *r = lua_touserdata(L, 1);
    const TmfCallbackFrame *frame = r->frame;
    const CType *ft = tmf_base(r->slot->type);
    const CType *rt = tmf_base(ft->elem);
    int nf = ft->nfields;
    int ngpr = 0, nfpr = 0, nstack = 0;
    int i;
    if (ft->isvararg) {
        return luaL_error(L, "variadic callbacks are not supported");
    }
    if (rt != NULL) {
        tmf_checktype(L, rt, "returning");
    }
    for (i = 0; i < nf; i++) {
        tmf_checktype(L, tmf_base(ft->fields[i].type), "passing");
    }
    luaL_checkstack(L, nf + LUA_MINSTACK, "too many callback arguments");
    lua_rawgeti(L, LUA_REGISTRYINDEX, r->slot->ref);
    /* Arguments arrive by the same rules tmf_callfun places them:
    ** integers and pointers in gpr, floats in fpr, the rest on the
    ** stack in order. */
    for (i = 0; i < nf; i++) {
        const CType *pt = ft->fields[i].type;
        uint64_t v;
        if (tmf_base(pt)->kind == CT_FLOAT) {
            v = nfpr < TMF_NFPR ? frame->fpr[nfpr++] : frame->stack[nstack++];
        }
        else {
            v = ngpr < TMF_NGPR ? frame->gpr[ngpr++] : frame->stack[nstack++];
        }
        tmf_push(L, pt, &v, 0);
    }
    lua_call(L, nf, 1);
    if (rt != NULL && rt->kind != CT_VOID) {
        uint64_t v = 0;
        tmf_store(L, rt, &v, lua_gettop(L), 0);
        r->result = v;
        r->isfloat = rt->kind == CT_FLOAT;
    }
    return 0;
}

/* Reports the error on top of the stack when no call can raise it. */
static void tmf_warnerror(lua_State *L) {
    const char *msg = lua_type(L, -1) == LUA_TSTRING ?
                      lua_tostring(L, -1) : "(error object is not a string)";
    lua_warning(L, "ERROR in callback: ", 1);
    lua_warning(L, msg, 0);
}

void tmf_callback(int slot, TmfCallbackFrame *frame) {
    int err = errno;
    TmfSlot *s;
    TmfState *st;
    lua_State *L;
    TmfRun r;

    frame->rint = 0;
    frame->rfloat = 0;
    if (slot < 0 || slot >= TMF_NCALLBACKS ||
        tmf_slots[slot].state == NULL) {
        return;
    }
    s = &tmf_slots[slot];
    st = s->state;
    /* ffi.errno in the callback sees what C left, and C gets back
    ** what the callback's own calls left. */
    st->err = err;
    L = st->running != NULL ? st->running : s->mainth;
    if (!lua_checkstack(L, LUA_MINSTACK)) {
        /* No room even for an error object. */
        if (st->running != NULL && st->pending == TMF_NOERROR) {
            st->pending = TMF_STACKERROR;
        }
        errno = st->err;
        return;
    }
    memset(&r, 0, sizeof r);
    r.slot = s;
    r.frame = frame;
    lua_pushcfunction(L, tmf_runcallback);
    lua_pushlightuserdata(L, &r);
    if (lua_pcall(L, 1, 0, 0) == LUA_OK) {
        if (r.isfloat) {
            frame->rfloat = r.result;
        }
        else {
            frame->rint = r.result;
        }
    }
    else if (st->running == NULL) {
        tmf_warnerror(L);
        lua_pop(L, 1);
    }
    else if (st->pending == TMF_NOERROR) {
        /* Leave the error on the stack for tmf_callfun. */
        st->pending = TMF_ERRORONTOP;
    }
    else {
        lua_pop(L, 1);
    }
    errno = st->err;
}
