/*
** The ffi table: type questions, libraries and calls. Declarations
** come from the parser; values come from cdata.c. A library is a
** userdata holding a dlopen handle (never closed: code pointers may
** remain in use) and, in user value 1, a table caching the function
** closures it has handed out.
**
** A declared function is an ordinary Lua C closure whose upvalues are
** the library, the function's type and its address. Calling it, and
** calling a function pointer cdata through __call in cdata.c, both
** reach tmf_callfun below, which sorts the arguments into a TmfCall
** by the rules in call.h and converts the result with tmf_push. Every
** argument is converted, with tmf_store, before the call, and no
** argument conversion owns malloc memory, so an error raised while
** converting cannot leak. Strings stay on the Lua stack for the whole
** call, and tmf_store only ever takes a string pointer from a value
** that already is a string, so nothing is converted in place.
*/

#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ffi/ctype.h"
#include "ffi/call.h"
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

typedef struct TmfLib {
    void *handle;            /* dlopen handle, or NULL for RTLD_DEFAULT */
    TmfState *st;
} TmfLib;

enum { TMF_ARG_GPR = 0, TMF_ARG_FPR = 1, TMF_ARG_STACK = 2 };
enum { TMF_RET_VOID = 0, TMF_RET_GPR = 1, TMF_RET_FPR = 2 };

typedef struct TmfArgLoc {
    uint8_t where;
    uint8_t slot;
    uint8_t sext;          /* bytes of a signed integer to extend, or 0 */
} TmfArgLoc;

typedef struct TmfCallPlan {
    uint8_t ngpr;
    uint8_t nfpr;
    uint8_t nstack;
    uint8_t retkind;
    TmfArgLoc *args;
} TmfCallPlan;

/* Precomputes register and stack placement for the fixed parameters,
** once per function type. Returns NULL for what calls cannot pass or
** return (a struct or union by value, long double, an array result, more
** than 64 stack words) and when out of memory; tmf_noplan then raises the
** error. A NULL result is not cached, so nothing is allocated before
** every check has passed. */
static const TmfCallPlan *tmf_build_callplan(TmfState *st, const CType *ft) {
    CType *bft = (CType *)tmf_base(ft);
    const CType *rt = bft->elem;
    int nf = bft->nfields;
    int ngpr = 0;
    int nfpr = 0;
    int nstack = 0;
    int i;
    TmfCallPlan *plan;
    TmfArgLoc *args = NULL;
    if (rt == NULL || rt->kind == CT_STRUCT || rt->kind == CT_UNION ||
        rt->kind == CT_ARRAY || (rt->kind == CT_FLOAT && rt->size > 8)) {
        return NULL;
    }
    for (i = 0; i < nf; i++) {
        const CType *pt = bft->fields[i].type;
        if (pt == NULL || pt->kind == CT_STRUCT || pt->kind == CT_UNION ||
            (pt->kind == CT_FLOAT && pt->size > 8)) {
            return NULL;
        }
        if (pt->kind == CT_FLOAT) {
            nfpr++;
        }
        else {
            ngpr++;
        }
    }
    if ((ngpr > TMF_NGPR ? ngpr - TMF_NGPR : 0) +
        (nfpr > TMF_NFPR ? nfpr - TMF_NFPR : 0) > 64) {
        return NULL;
    }
    plan = tmf_arena(st, sizeof(TmfCallPlan), 16);
    if (plan == NULL) {
        return NULL;
    }
    if (nf > 0) {
        args = tmf_arena(st, (size_t)nf * sizeof(TmfArgLoc), 16);
        if (args == NULL) {
            return NULL;
        }
    }
    ngpr = 0;
    nfpr = 0;
    for (i = 0; i < nf; i++) {
        const CType *pt = bft->fields[i].type;
        const CType *bt = tmf_base(pt);
        args[i].sext = (bt->kind == CT_INT || bt->kind == CT_ENUM) &&
                       bt->size < 8 && !bt->isunsigned ? (uint8_t)bt->size
                                                       : 0;
        if (pt->kind == CT_FLOAT && nfpr < TMF_NFPR) {
            args[i].where = TMF_ARG_FPR;
            args[i].slot = (uint8_t)nfpr++;
        }
        else if (pt->kind != CT_FLOAT && ngpr < TMF_NGPR) {
            args[i].where = TMF_ARG_GPR;
            args[i].slot = (uint8_t)ngpr++;
        }
        else {
            args[i].where = TMF_ARG_STACK;
            args[i].slot = (uint8_t)nstack++;
        }
    }
    plan->ngpr = (uint8_t)ngpr;
    plan->nfpr = (uint8_t)nfpr;
    plan->nstack = (uint8_t)nstack;
    if (rt->kind == CT_VOID) {
        plan->retkind = TMF_RET_VOID;
    }
    else if (rt->kind == CT_FLOAT) {
        plan->retkind = TMF_RET_FPR;
    }
    else {
        plan->retkind = TMF_RET_GPR;
    }
    plan->args = args;
    bft->cplan = plan;
    return plan;
}

/* A signed integer of size bytes, held in the low bytes of v, extended
** to 64 bits as the ABI wants. */
static uint64_t tmf_sext(uint64_t v, int size) {
    switch (size) {
    case 1:
        return (uint64_t)(int64_t)(int8_t)v;
    case 2:
        return (uint64_t)(int64_t)(int16_t)v;
    case 4:
        return (uint64_t)(int64_t)(int32_t)v;
    default:
        return v;
    }
}

/* Raises the error a call of type ft meets when tmf_build_callplan finds
** no plan, as the call would have met it: the result type first, then
** each argument in order, converting it to raise any conversion error
** (long double among them) before the next argument's. */
static int tmf_noplan(lua_State *L, const CType *ft, int first) {
    const CType *rt = ft->elem;
    int ngpr = 0;
    int nfpr = 0;
    int nstack = 0;
    int i;
    if (rt != NULL && (rt->kind == CT_STRUCT || rt->kind == CT_UNION ||
                       rt->kind == CT_ARRAY)) {
        char tn[160];
        tmf_typename(tn, sizeof tn, rt);
        return luaL_error(L, "returning '%s' by value is not supported", tn);
    }
    if (rt != NULL && rt->kind == CT_FLOAT && rt->size > 8) {
        /* TmfCall has no room for it. */
        return luaL_error(L, "returning 'long double' is not supported");
    }
    for (i = 0; i < ft->nfields; i++) {
        const CType *pt = ft->fields[i].type;
        uint64_t slot = 0;
        if (pt->kind == CT_STRUCT || pt->kind == CT_UNION) {
            char tn[160];
            tmf_typename(tn, sizeof tn, pt);
            return luaL_error(L, "passing '%s' by value is not supported",
                              tn);
        }
        tmf_store(L, pt, &slot, first + i, 0);
        if (pt->kind == CT_FLOAT ? nfpr++ >= TMF_NFPR
                                 : ngpr++ >= TMF_NGPR) {
            if (nstack++ >= 64) {
                return luaL_error(L, "too many arguments for function call");
            }
        }
    }
    return luaL_error(L, "not enough memory");
}

/* ------------------------------------------------------------------ */
/* Making a call. */

static int tmf_pack_varargs(lua_State *L, TmfCall *c, uint64_t *stack,
                            int first, int nf, int narg,
                            int *ngpr, int *nfpr, int *nstack) {
    int i;
    for (i = nf; i < narg; i++) {
        int idx = first + i;
        uint64_t slot = 0;
        int isfloat = 0;
        int ty = lua_type(L, idx);
        if (ty == LUA_TNIL) {
            slot = 0;
        }
        else if (ty == LUA_TBOOLEAN) {
            slot = lua_toboolean(L, idx) ? 1 : 0;
        }
        else if (lua_isinteger(L, idx)) {
            slot = (uint64_t)lua_tointeger(L, idx);
        }
        else if (ty == LUA_TNUMBER) {
            double d = lua_tonumber(L, idx);
            memcpy(&slot, &d, sizeof d);
            isfloat = 1;
        }
        else if (ty == LUA_TSTRING) {
            slot = (uint64_t)(uintptr_t)(const void *)lua_tostring(L, idx);
        }
        else if (ty == LUA_TLIGHTUSERDATA) {
            slot = (uint64_t)(uintptr_t)lua_touserdata(L, idx);
        }
        else if (tmf_cdtypeof(L, idx) != NULL) {
            slot = (uint64_t)(uintptr_t)tmf_cdataaddr(L, idx);
        }
        else {
            return luaL_error(L, "cannot convert '%s' to a variadic "
                                 "argument", lua_typename(L, ty));
        }
        if (isfloat) {
            if (*nfpr < TMF_NFPR) {
                c->fpr[(*nfpr)++] = slot;
            }
            else {
                if (*nstack >= 64) {
                    return luaL_error(L, "too many arguments for function "
                                         "call");
                }
                stack[(*nstack)++] = slot;
            }
        }
        else if (*ngpr < TMF_NGPR) {
            c->gpr[(*ngpr)++] = slot;
        }
        else {
            if (*nstack >= 64) {
                return luaL_error(L, "too many arguments for function "
                                     "call");
            }
            stack[(*nstack)++] = slot;
        }
    }
    return 0;
}

int tmf_callfun_st(lua_State *L, TmfState *st, const CType *ft, void *fn,
                   int first) {
    TmfCall c;
    uint64_t stack[64];
    const CType *rt;
    const TmfCallPlan *plan;
    int narg = lua_gettop(L) - first + 1;
    int nf = ft->nfields;
    int ngpr, nfpr, nstack;
    int i;
    if (narg < 0) {
        narg = 0;
    }
    if (ft->isvararg) {
        if (narg < nf) {
            return luaL_error(L,
                              "wrong number of arguments for function call");
        }
    }
    else if (narg != nf) {
        return luaL_error(L, "wrong number of arguments for function call");
    }
    rt = ft->elem;
    plan = tmf_base(ft)->cplan;
    if (plan == NULL && (plan = tmf_build_callplan(st, ft)) == NULL) {
        return tmf_noplan(L, ft, first);
    }
    /* Only the slots in use are cleared; tmf_call loads the rest into
    ** registers the callee does not read. */
    for (i = 0; i < nf; i++) {
        const TmfArgLoc *loc = &plan->args[i];
        uint64_t *dst = loc->where == TMF_ARG_GPR ? &c.gpr[loc->slot]
                      : loc->where == TMF_ARG_FPR ? &c.fpr[loc->slot]
                      : &stack[loc->slot];
        *dst = 0;
        tmf_store(L, ft->fields[i].type, dst, first + i, 0);
        *dst = tmf_sext(*dst, loc->sext);
    }
    ngpr = plan->ngpr;
    nfpr = plan->nfpr;
    nstack = plan->nstack;
    if (narg > nf) {
        tmf_pack_varargs(L, &c, stack, first, nf, narg,
                         &ngpr, &nfpr, &nstack);
    }
    c.stack = stack;
    c.nstack = (uint32_t)nstack;
    c.nfpr = (uint32_t)nfpr;
    c.fn = fn;
    {
        lua_State *oldrunning = st->running;
        int oldpending = st->pending;
        int pending;
        st->running = L;
        st->pending = TMF_NOERROR;
        errno = st->err;
        tmf_call(&c);
        st->err = errno;
        pending = st->pending;
        st->pending = oldpending;
        st->running = oldrunning;
        /* An error in a callback is raised here, when the C call that
        ** reached the callback is done. If that call was itself made
        ** in a callback, the error goes no further than the lua_pcall
        ** there, so it never crosses the outer C frames. */
        if (pending == TMF_ERRORONTOP) {
            return lua_error(L);
        }
        if (pending == TMF_STACKERROR) {
            return luaL_error(L, "stack overflow in callback");
        }
    }
    if (plan->retkind == TMF_RET_VOID) {
        return 0;
    }
    tmf_push(L, rt, plan->retkind == TMF_RET_FPR ? &c.rfloat : &c.rint, 0);
    return 1;
}

int tmf_callfun(lua_State *L, const CType *ft, void *fn, int first) {
    return tmf_callfun_st(L, tmf_state(L), ft, fn, first);
}

/* A declared function from a library: upvalues are the library, the
 * function type as light userdata and its address as light userdata. */
int tmf_ccall(lua_State *L) {
    TmfLib *lib = lua_touserdata(L, lua_upvalueindex(1));
    const CType *ft = lua_touserdata(L, lua_upvalueindex(2));
    void *fn = lua_touserdata(L, lua_upvalueindex(3));
    return tmf_callfun_st(L, lib->st, ft, fn, 1);
}

int tmf_cfuncaddr(lua_State *L, int idx, void **addr,
                  const CType **ft) {
    if (lua_tocfunction(L, idx) != tmf_ccall) {
        return 0;
    }
    /* The upvalues belong to the function at idx, which need not be
    ** the closure now running, so read them with lua_getupvalue
    ** rather than lua_upvalueindex. */
    if (lua_getupvalue(L, idx, 2) == NULL) {
        return 0;
    }
    *ft = lua_touserdata(L, -1);
    lua_pop(L, 1);
    if (lua_getupvalue(L, idx, 3) == NULL) {
        return 0;
    }
    *addr = lua_touserdata(L, -1);
    lua_pop(L, 1);
    return *ft != NULL && (*ft)->kind == CT_FUNC;
}

/* ------------------------------------------------------------------ */
/* Libraries. */

static void *tmf_dlsym(lua_State *L, void *handle, const char *sym) {
    void * volatile p;
    const char *err;
    (void)dlerror();
    p = dlsym(handle, sym);
    if (p == NULL) {
        err = dlerror();
        luaL_error(L, "%s", err != NULL ? err : "missing symbol");
    }
    return p;
}

/* The declared entry named `name` in registry table `regkey`, on the
 * stack, or nil when `name` was never declared. */
static int tmf_decl(lua_State *L, const char *regkey, const char *name) {
    int tidx = tmf_table(L, regkey);
    lua_getfield(L, tidx, name);
    return lua_gettop(L);
}

static const CType *tmf_decltype(lua_State *L, int entry) {
    lua_getfield(L, entry, "type");
    return lua_touserdata(L, -1);
}

/* Leaves the value on top in slot 2 as the only result. */
static int tmf_libresult(lua_State *L) {
    lua_replace(L, 2);
    lua_settop(L, 2);
    return 1;
}

static int tmf_libindex(lua_State *L) {
    TmfLib *lib = luaL_checkudata(L, 1, "tmf.lib");
    const char *name = luaL_checkstring(L, 2);
    int entry;
    /* The function cache comes first, before any declaration search
    ** or dlsym, so a cached ffi.C.name is a table lookup. */
    lua_getiuservalue(L, 1, 1);
    lua_getfield(L, -1, name);
    if (!lua_isnil(L, -1)) {
        return tmf_libresult(L);
    }
    lua_pop(L, 2);
    /* Constants and enum values stand for their integer value. */
    entry = tmf_decl(L, "tmf.consts", name);
    if (!lua_isnil(L, entry)) {
        lua_pushvalue(L, entry);
        return tmf_libresult(L);
    }
    entry = tmf_decl(L, "tmf.vars", name);
    if (!lua_isnil(L, entry)) {
        const CType *t = tmf_decltype(L, entry);
        const char *sym;
        void *addr;
        lua_pop(L, 1);
        lua_getfield(L, entry, "sym");
        sym = lua_tostring(L, -1);
        addr = tmf_dlsym(L, lib->handle, sym);
        lua_pop(L, 2);
        tmf_push(L, t, addr, 1);
        return tmf_libresult(L);
    }
    entry = tmf_decl(L, "tmf.funcs", name);
    if (!lua_isnil(L, entry)) {
        const CType *t = tmf_decltype(L, entry);
        const char *sym;
        void *addr;
        int cache;
        lua_pop(L, 1);
        lua_getfield(L, entry, "sym");
        sym = lua_tostring(L, -1);
        addr = tmf_dlsym(L, lib->handle, sym);
        lua_pop(L, 2);
        lua_getiuservalue(L, 1, 1);
        cache = lua_gettop(L);
        lua_getfield(L, cache, name);
        if (!lua_isnil(L, -1)) {
            return tmf_libresult(L);
        }
        lua_pop(L, 1);
        lua_pushvalue(L, 1);
        lua_pushlightuserdata(L, (void *)t);
        lua_pushlightuserdata(L, addr);
        lua_pushcclosure(L, tmf_ccall, 3);
        lua_pushvalue(L, -1);
        lua_setfield(L, cache, name);
        return tmf_libresult(L);
    }
    return luaL_error(L, "missing declaration for symbol '%s'", name);
}

static int tmf_libnewindex(lua_State *L) {
    TmfLib *lib = luaL_checkudata(L, 1, "tmf.lib");
    const char *name = luaL_checkstring(L, 2);
    int entry = tmf_decl(L, "tmf.vars", name);
    if (lua_isnil(L, entry)) {
        int centry = tmf_decl(L, "tmf.consts", name);
        if (!lua_isnil(L, centry)) {
            return luaL_error(L, "attempt to write to constant location");
        }
        return luaL_error(L, "missing declaration for symbol '%s'", name);
    }
    {
        const CType *t = tmf_decltype(L, entry);
        const char *sym;
        void *addr;
        lua_pop(L, 1);
        if (t->isconst) {
            return luaL_error(L, "attempt to write to constant location");
        }
        lua_getfield(L, entry, "sym");
        sym = lua_tostring(L, -1);
        addr = tmf_dlsym(L, lib->handle, sym);
        lua_pop(L, 2);
        tmf_store(L, t, addr, 3, 0);
    }
    return 0;
}

static void tmf_newlib(lua_State *L, TmfState *st, void *handle) {
    TmfLib *lib = lua_newuserdatauv(L, sizeof(TmfLib), 1);
    lib->handle = handle;
    lib->st = st;
    luaL_getmetatable(L, "tmf.lib");
    lua_setmetatable(L, -2);
    lua_newtable(L);
    lua_setiuservalue(L, -2, 1);
}

static void tmf_initlib(lua_State *L) {
    if (luaL_newmetatable(L, "tmf.lib")) {
        lua_pushcfunction(L, tmf_libindex);
        lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, tmf_libnewindex);
        lua_setfield(L, -2, "__newindex");
        lua_pushstring(L, "ffi");
        lua_setfield(L, -2, "__metatable");
    }
    lua_pop(L, 1);
}

/* A .so that is a linker script (glibc's libc.so and libm.so are)
** cannot be dlopened, but it names the real shared objects in a
** GROUP. Load the first named object that dlopens. */
static void *tmf_try_script(const char *path, int global) {
    FILE *fh = fopen(path, "rb");
    char data[65536];
    size_t n, i = 0;
    void *handle = NULL;
    int mode = RTLD_NOW | (global ? RTLD_GLOBAL : RTLD_LOCAL);
    if (fh == NULL) {
        return NULL;
    }
    n = fread(data, 1, sizeof data - 1, fh);
    fclose(fh);
    data[n] = '\0';
    if (strstr(data, "GROUP") == NULL && strstr(data, "INPUT") == NULL) {
        return NULL;
    }
    while (i < n && handle == NULL) {
        size_t j;
        while (i < n && (data[i] == ' ' || data[i] == '\t' ||
                         data[i] == '\r' || data[i] == '\n' ||
                         data[i] == '(' || data[i] == ')')) {
            i++;
        }
        j = i;
        while (j < n && data[j] != ' ' && data[j] != '\t' &&
               data[j] != '\r' && data[j] != '\n' && data[j] != '(' &&
               data[j] != ')') {
            j++;
        }
        if (j > i) {
            char tok[1024];
            size_t len = j - i < sizeof tok - 1 ? j - i : sizeof tok - 1;
            memcpy(tok, data + i, len);
            tok[len] = '\0';
            if (strstr(tok, ".so") != NULL) {
                handle = dlopen(tok, mode);
            }
        }
        i = j > i ? j : i + 1;
    }
    return handle;
}

/* The script dlopen rejected, named in its error the way glibc
** reports it ("/usr/lib/libc.so: invalid ELF header"), is the only
** file read as a script: a file dlopen did not find is never read. */
static void *tmf_script_from_error(const char *err, int global) {
    static const char suffix[] = ": invalid ELF header";
    size_t elen, slen = sizeof suffix - 1;
    char path[4096];
    if (err == NULL) {
        return NULL;
    }
    elen = strlen(err);
    if (elen <= slen || strcmp(err + elen - slen, suffix) != 0) {
        return NULL;
    }
    if (elen - slen + 1 > sizeof path) {
        return NULL;
    }
    memcpy(path, err, elen - slen);
    path[elen - slen] = '\0';
    return tmf_try_script(path, global);
}

/* A plain name gets a "lib" prefix and a ".so" suffix, as in LuaJIT:
 * "z" and "libz" both try libz.so, and "z.so.1" tries libz.so.1. A
 * name with a slash is used as it is. */
static int tmf_load(lua_State *L) {
    const char *name = luaL_checkstring(L, 1);
    int global = lua_toboolean(L, 2);
    char buf[4096];
    void *handle;
    if (strchr(name, '/') != NULL) {
        if (strlen(name) >= sizeof buf) {
            return luaL_argerror(L, 1, "library name too long");
        }
        strcpy(buf, name);
    }
    else {
        size_t at = 0;
        if (strncmp(name, "lib", 3) != 0) {
            if (sizeof buf < 4) {
                return luaL_argerror(L, 1, "library name too long");
            }
            memcpy(buf, "lib", 3);
            at = 3;
        }
        if (strlen(name) + at + 4 > sizeof buf) {
            return luaL_argerror(L, 1, "library name too long");
        }
        strcpy(buf + at, name);
        at += strlen(name);
        if (strstr(name, ".so") == NULL) {
            strcpy(buf + at, ".so");
        }
    }
    (void)dlerror();
    handle = dlopen(buf, RTLD_NOW | (global ? RTLD_GLOBAL : RTLD_LOCAL));
    if (handle == NULL) {
        char errbuf[4096];
        const char *e = dlerror();
        errbuf[0] = '\0';
        if (e != NULL) {
            size_t el = strlen(e);
            if (el >= sizeof errbuf) {
                el = sizeof errbuf - 1;
            }
            memcpy(errbuf, e, el);
            errbuf[el] = '\0';
        }
        /* Copy first: the script attempt calls dlopen again. */
        handle = tmf_script_from_error(errbuf, global);
        if (handle == NULL) {
            lua_pushstring(L, errbuf[0] != '\0' ? errbuf :
                           "cannot load library");
            return lua_error(L);
        }
    }
    tmf_newlib(L, lua_touserdata(L, lua_upvalueindex(1)), handle);
    return 1;
}

/* ------------------------------------------------------------------ */
/* The ffi table. */

static int tmf_sizeof(lua_State *L) {
    const CType *t = tmf_cdtypeof(L, 1);
    size_t sz;
    if (t != NULL && tmf_cdata_size(L, 1, &sz)) {
        if (!lua_isnone(L, 2) && !lua_isnil(L, 2)) {
            (void)luaL_checkinteger(L, 2);
        }
        lua_pushinteger(L, (lua_Integer)sz);
        return 1;
    }
    t = tmf_typearg(L, 1);
    if (!lua_isnone(L, 2) && !lua_isnil(L, 2)) {
        /* A count multiplies only a [?] type, as in LuaJIT; for other
        ** types it is accepted and ignored. */
        lua_Integer n = luaL_checkinteger(L, 2);
        if (t->kind == CT_ARRAY && t->isvla && t->isqmark &&
            t->elem != NULL && tmf_base(t->elem)->complete) {
            if (n < 0) {
                return luaL_argerror(L, 2, "size must not be negative");
            }
            lua_pushinteger(L, (lua_Integer)((uint64_t)n *
                                             tmf_base(t->elem)->size));
            return 1;
        }
    }
    if (!tmf_base(t)->complete) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)tmf_base(t)->size);
    return 1;
}

static int tmf_alignof(lua_State *L) {
    const CType *t = tmf_base(tmf_typearg(L, 1));
    lua_pushinteger(L, (lua_Integer)(t->align > 0 ? t->align : 1));
    return 1;
}

static int tmf_offsetof(lua_State *L) {
    const CType *t = tmf_typearg(L, 1);
    const char *field = luaL_checkstring(L, 2);
    size_t offset = 0;
    if (tmf_field(t, field, &offset) == NULL) {
        lua_pushnil(L);
    }
    else {
        lua_pushinteger(L, (lua_Integer)offset);
    }
    return 1;
}

static int tmf_abi(lua_State *L) {
    const char *name = luaL_checkstring(L, 1);
    lua_pushboolean(L, strcmp(name, "64bit") == 0 ||
                           strcmp(name, "le") == 0 ||
                           strcmp(name, "fpu") == 0 ||
                           strcmp(name, "hardfp") == 0);
    return 1;
}

static int tmf_typeof(lua_State *L) {
    (void)L;
    return luaL_error(L, "typeof is not supported");
}

static int tmf_metatype(lua_State *L) {
    (void)L;
    return luaL_error(L, "metatype is not supported");
}

static int tmf_istype(lua_State *L) {
    (void)L;
    return luaL_error(L, "istype is not supported");
}

static const luaL_Reg tmf_lib[] = {
    {"cdef", tmf_cdef},
    {"sizeof", tmf_sizeof},
    {"alignof", tmf_alignof},
    {"offsetof", tmf_offsetof},
    {"abi", tmf_abi},
    {"new", tmf_ffi_new},
    {"cast", tmf_ffi_cast},
    {"string", tmf_ffi_string},
    {"copy", tmf_ffi_copy},
    {"fill", tmf_ffi_fill},
    {"errno", tmf_ffi_errno},
    {"gc", tmf_ffi_gc},
    {"load", tmf_load},
    {"typeof", tmf_typeof},
    {"metatype", tmf_metatype},
    {"istype", tmf_istype},
    {NULL, NULL}
};

int tmf_openffi(lua_State *L) {
    TmfState *st;
    int idx;
    lua_getfield(L, LUA_REGISTRYINDEX, "tmf.ffi");
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 1);
    st = tmf_state(L);
    tmf_initcdata(L);
    tmf_initlib(L);
    luaL_newlibtable(L, tmf_lib);
    lua_pushlightuserdata(L, st);
    luaL_setfuncs(L, tmf_lib, 1);
    idx = lua_gettop(L);
    lua_pushstring(L, "Linux");
    lua_setfield(L, idx, "os");
#if defined(__aarch64__)
    lua_pushstring(L, "arm64");
#else
    lua_pushstring(L, "x64");
#endif
    lua_setfield(L, idx, "arch");
    tmf_newlib(L, st, NULL);
    lua_setfield(L, idx, "C");
    lua_pushvalue(L, idx);
    lua_setfield(L, LUA_REGISTRYINDEX, "tmf.ffi");
    return 1;
}


