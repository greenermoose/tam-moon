/*
** Cdata values: the conversions between Lua values and C memory, the
** constructors (new, cast, string, copy, fill, errno) and the
** metamethods that act on them.
**
** A cdata is a userdata holding a type and an address. When it owns
** its value, the storage follows the header and addr points there.
** When it is a reference into a parent cdata, addr points into the
** parent and user value 1 holds the parent, so the parent cannot be
** collected while the reference lives. A pointer cdata owns 8 bytes
** holding the pointer itself. Scalar values are never cdata: they
** travel as Lua numbers (decision 1 in plans/P04-ffi.md), and a NULL
** pointer travels as nil (decision 2).
*/

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ffi/ctype.h"
#include "lauxlib.h"
#include "lua.h"

typedef struct CData {
    const CType *type;
    void *addr;
    size_t size;           /* bytes of value storage at addr */
    int istail;            /* a trailing [0] or [1] member; see tmf_istail */
} CData;

#define TMF_FCACHE_SIZE 16
#define TMF_FCACHE_MAXLEN 40 /* Lua 5.5 LUAI_MAXSHORTLEN */

typedef struct TmfFieldCacheEntry {
    const char *key;       /* anchored interned Lua short string */
    const CType *type;
    size_t offset;
} TmfFieldCacheEntry;

typedef struct TmfFieldCache {
    TmfFieldCacheEntry entries[TMF_FCACHE_SIZE];
} TmfFieldCache;

/* Storage sizes stay below 2^31 bytes, as the plan requires. */
#define TMF_MAXSIZE ((size_t)2147483647u)

/* ------------------------------------------------------------------ */
/* Small helpers. */

static int tmf_isinttype(const CType *t) {
    return t->kind == CT_INT || t->kind == CT_ENUM;
}

static int tmf_iscomptype(const CType *t) {
    return t->kind == CT_STRUCT || t->kind == CT_UNION ||
           t->kind == CT_ARRAY;
}

static void tmf_typenamez(char *buf, size_t sz, const CType *t) {
    tmf_typename(buf, sz, t);
}

static void tmf_valuename(lua_State *L, int idx, char *buf, size_t sz) {
    const CType *t = tmf_cdtypeof(L, idx);
    if (t != NULL) {
        tmf_typenamez(buf, sz, t);
    }
    else {
        snprintf(buf, sz, "%s", lua_typename(L, lua_type(L, idx)));
    }
}

static int tmf_convert_error(lua_State *L, int idx, const CType *t) {
    char vn[64];
    char tn[160];
    tmf_valuename(L, idx, vn, sizeof vn);
    tmf_typenamez(tn, sizeof tn, t);
    return luaL_error(L, "cannot convert '%s' to '%s'", vn, tn);
}

static void tmf_arith_error(lua_State *L, int a, int b) {
    char an[64];
    char bn[64];
    tmf_valuename(L, a, an, sizeof an);
    tmf_valuename(L, b, bn, sizeof bn);
    luaL_error(L, "attempt to perform arithmetic on '%s' and '%s'", an, bn);
}

/* The pointer type for an element type, cached by element address. */
static const CType *tmf_ptrtype(lua_State *L, const CType *elem) {
    int tidx = tmf_table(L, "tmf.ptrtype");
    const CType *pt;
    lua_pushlightuserdata(L, (void *)elem);
    lua_rawget(L, tidx);
    if (!lua_isnil(L, -1)) {
        pt = lua_touserdata(L, -1);
        lua_pop(L, 2);
        return pt;
    }
    lua_pop(L, 1);
    pt = tmf_newtype(tmf_state(L));
    if (pt == NULL) {
        luaL_error(L, "out of memory");
    }
    ((CType *)pt)->kind = CT_PTR;
    ((CType *)pt)->elem = (CType *)elem;
    ((CType *)pt)->size = sizeof(void *);
    ((CType *)pt)->align = sizeof(void *);
    ((CType *)pt)->complete = 1;
    lua_pushlightuserdata(L, (void *)elem);
    lua_pushlightuserdata(L, (void *)pt);
    lua_rawset(L, tidx);
    lua_pop(L, 1);
    return pt;
}

/* ------------------------------------------------------------------ */
/* Making and recognising cdata values. */

static CData *tmf_asdata_st(lua_State *L, const TmfState *st, int idx) {
    void *p;
    const void *mt;
    int absidx = lua_absindex(L, idx);
    if (lua_type(L, absidx) != LUA_TUSERDATA) {
        return NULL;
    }
    p = lua_touserdata(L, absidx);
    if (p == NULL || !lua_getmetatable(L, absidx)) {
        return NULL;
    }
    mt = lua_topointer(L, -1);
    lua_pop(L, 1);
    if (mt != NULL && (mt == st->mt_cdata || mt == st->mt_cdata_gc)) {
        return p;
    }
    return NULL;
}

static CData *tmf_asdata(lua_State *L, int idx) {
    return tmf_asdata_st(L, tmf_state(L), idx);
}

const CType *tmf_cdtypeof(lua_State *L, int idx) {
    CData *cd = tmf_asdata(L, idx);
    return cd != NULL ? cd->type : NULL;
}

/* A cdata owning `size` bytes of storage after the header, with no
** slack around it, so a write past either end is visible. The
** storage is aligned to the type's alignment, with room for the
** padding in the allocation. */
static CData *tmf_owned_st(lua_State *L, const TmfState *st,
                           const CType *t, size_t size) {
    size_t align = tmf_base(t)->align;
    uintptr_t p;
    CData *cd;
    if (align < 1) {
        align = 1;
    }
    cd = lua_newuserdatauv(L, sizeof(CData) + (align - 1) + size, 2);
    cd->type = t;
    cd->size = size;
    cd->istail = 0;
    p = (uintptr_t)((char *)cd + sizeof(CData));
    p = (p + align - 1) & ~(uintptr_t)(align - 1);
    cd->addr = (void *)p;
    if (st->mt_cdata_ref != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, st->mt_cdata_ref);
    }
    else {
        luaL_getmetatable(L, "tmf.cdata");
    }
    lua_setmetatable(L, -2);
    memset(cd->addr, 0, size);
    return cd;
}

static CData *tmf_owned(lua_State *L, const CType *t, size_t size) {
    return tmf_owned_st(L, tmf_state(L), t, size);
}

/* A reference into a parent cdata kept in user value 1. */
static void tmf_ref(lua_State *L, const CType *t, void *addr, int parent) {
    TmfState *st = tmf_state(L);
    int pabs = lua_absindex(L, parent);
    CData *cd = lua_newuserdatauv(L, sizeof(CData), 2);
    cd->type = t;
    cd->addr = addr;
    cd->size = tmf_base(t)->size;
    cd->istail = 0;
    if (st->mt_cdata_ref != LUA_NOREF) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, st->mt_cdata_ref);
    }
    else {
        luaL_getmetatable(L, "tmf.cdata");
    }
    lua_setmetatable(L, -2);
    lua_pushvalue(L, pabs);
    lua_setiuservalue(L, -2, 1);
}

/* The address a cdata stands for: itself, or what a pointer holds. */
static void *tmf_addrvalue(CData *cd) {
    if (cd->type->kind == CT_PTR || cd->type->kind == CT_FUNC) {
        void *p;
        memcpy(&p, cd->addr, sizeof p);
        return p;
    }
    return cd->addr;
}

void *tmf_cdataaddr(lua_State *L, int idx) {
    CData *cd = tmf_asdata(L, idx);
    return cd != NULL ? tmf_addrvalue(cd) : NULL;
}

int tmf_cdata_size(lua_State *L, int idx, size_t *out) {
    CData *cd = tmf_asdata(L, idx);
    if (cd == NULL) {
        return 0;
    }
    *out = cd->size;
    return 1;
}

/* Pushes a pointer value, or nil when it is NULL. */
static void tmf_pushptr(lua_State *L, const CType *t, void *p) {
    CData *cd;
    if (p == NULL) {
        lua_pushnil(L);
        return;
    }
    cd = tmf_owned(L, t, sizeof(void *));
    memcpy(cd->addr, &p, sizeof p);
}

/* ------------------------------------------------------------------ */
/* Reading a C value out to Lua. Members may be unaligned, so every   */
/* access goes through memcpy. */

void tmf_push(lua_State *L, const CType *t, void *addr, int parent) {
    uint64_t u = 0;
    const CType *bt = tmf_base(t);
    switch (t->kind) {
    case CT_VOID:
        lua_pushnil(L);
        return;
    case CT_BOOL: {
        unsigned char b = 0;
        memcpy(&b, addr, sizeof b < bt->size ? sizeof b : bt->size);
        lua_pushboolean(L, b != 0);
        return;
    }
    case CT_INT:
    case CT_ENUM: {
        size_t n = bt->size < 8 ? bt->size : 8;
        memcpy(&u, addr, n);
        if (!bt->isunsigned && n < 8 &&
            (u & ((uint64_t)1 << (n * 8 - 1))) != 0) {
            u |= ~((uint64_t)0) << (n * 8);
        }
        lua_pushinteger(L, (lua_Integer)u);
        return;
    }
    case CT_FLOAT:
        if (bt->size != 4 && bt->size != 8) {
            luaL_error(L, "cannot convert 'long double' to 'double'");
            return;
        }
        if (bt->size == 4) {
            float f;
            memcpy(&f, addr, sizeof f);
            lua_pushnumber(L, (lua_Number)f);
        }
        else {
            double d;
            memcpy(&d, addr, sizeof d);
            lua_pushnumber(L, (lua_Number)d);
        }
        return;
    case CT_PTR:
    case CT_FUNC: {
        void *p;
        memcpy(&p, addr, sizeof p);
        tmf_pushptr(L, t, p);
        return;
    }
    default:                 /* struct, union, array: a reference */
        tmf_ref(L, t, addr, parent);
        return;
    }
}

/* ------------------------------------------------------------------ */
/* Writing a Lua value into C memory. One function per kind, all     */
/* reached from tmf_store, which everything else must go through.    */

void tmf_store(lua_State *L, const CType *t, void *addr, int idx, int cast);

static void tmf_storeint(lua_State *L, const CType *t, void *addr,
                         int idx, int cast) {
    uint64_t u;
    int ty = lua_type(L, idx);
    if (t->kind == CT_ENUM && ty == LUA_TSTRING) {
        /* An enumerator name stands for its value. */
        size_t len;
        const char *s = lua_tolstring(L, idx, &len);
        int tidx = tmf_table(L, "tmf.consts");
        lua_getfield(L, tidx, s);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 2);
            tmf_convert_error(L, idx, t);
        }
        u = (uint64_t)lua_tointeger(L, -1);
        lua_pop(L, 2);
    }
    else if (ty == LUA_TBOOLEAN) {
        u = lua_toboolean(L, idx) ? 1 : 0;
    }
    else if (lua_isinteger(L, idx)) {
        u = (uint64_t)lua_tointeger(L, idx);
    }
    else if (ty == LUA_TNUMBER) {
        double x = lua_tonumber(L, idx);
        if (isnan(x) || isinf(x) ||
            x < -9223372036854775808.0 ||
            x >= 9223372036854775808.0) {
            if (!(t->kind == CT_INT && t->isunsigned && t->size == 8 &&
                  !isnan(x) && !isinf(x) && x >= 0.0 &&
                  x < 18446744073709551616.0)) {
                tmf_convert_error(L, idx, t);
            }
        }
        if (x >= 9223372036854775808.0) {
            u = (uint64_t)x;
        }
        else {
            u = (uint64_t)(int64_t)x;
        }
    }
    else if (cast && ty == LUA_TNIL) {
        u = 0;
    }
    else if (cast && ty == LUA_TUSERDATA) {
        CData *cd = tmf_asdata(L, idx);
        if (cd == NULL ||
            (cd->type->kind != CT_PTR && cd->type->kind != CT_FUNC &&
             cd->type->kind != CT_ARRAY)) {
            tmf_convert_error(L, idx, t);
            return;
        }
        u = (uint64_t)(uintptr_t)tmf_addrvalue(cd);
    }
    else if (cast && ty == LUA_TFUNCTION) {
        /* A C closure stands for its address, as any pointer does. */
        void *ca = NULL;
        const CType *cft = NULL;
        if (!tmf_cfuncaddr(L, idx, &ca, &cft)) {
            tmf_convert_error(L, idx, t);
            return;
        }
        u = (uint64_t)(uintptr_t)ca;
    }
    else if (cast && ty == LUA_TSTRING) {
        const char *s = lua_tostring(L, idx);
        u = (uint64_t)(uintptr_t)(const void *)s;
    }
    else {
        tmf_convert_error(L, idx, t);
        return;
    }
    memcpy(addr, &u, t->size < 8 ? t->size : 8);
}

static void tmf_storenum(lua_State *L, const CType *t, void *addr, int idx) {
    if (t->kind == CT_BOOL) {
        unsigned char b;
        if (lua_type(L, idx) == LUA_TBOOLEAN) {
            b = lua_toboolean(L, idx) ? 1 : 0;
        }
        else if (lua_type(L, idx) == LUA_TNUMBER) {
            b = lua_tonumber(L, idx) != 0;
        }
        else {
            tmf_convert_error(L, idx, t);
            return;
        }
        memcpy(addr, &b, t->size < 1 ? t->size : 1);
        return;
    }
    if (lua_type(L, idx) != LUA_TNUMBER) {
        tmf_convert_error(L, idx, t);
        return;
    }
    if (t->size != 4 && t->size != 8) {
        tmf_convert_error(L, idx, t);
        return;
    }
    if (t->size == 4) {
        float f = (float)lua_tonumber(L, idx);
        memcpy(addr, &f, sizeof f);
    }
    else {
        double d = lua_tonumber(L, idx);
        memcpy(addr, &d, sizeof d);
    }
}

static int tmf_ischar(const CType *t) {
    return t != NULL && t->kind == CT_INT && t->size == 1;
}

/* Compatibility below the first pointer level: the pointed-to types
** must match in kind and size, signedness apart, and a const on a
** pointed-to type must match exactly, because a mutable pointer to
** it could be used to write through the const one. */
static int tmf_innercompat(const CType *te, const CType *se, int cast) {
    if (te == NULL || se == NULL) {
        return 0;
    }
    if (te->isconst != se->isconst && !cast) {
        return 0;
    }
    te = tmf_base(te);
    se = tmf_base(se);
    if (te->kind == CT_VOID || se->kind == CT_VOID) {
        return te->kind == CT_VOID && se->kind == CT_VOID;
    }
    if ((te->kind == CT_INT || te->kind == CT_ENUM) &&
        (se->kind == CT_INT || se->kind == CT_ENUM)) {
        return te->size == se->size;
    }
    if (te->kind == CT_FUNC && se->kind == CT_FUNC) {
        /* Function pointers convert when the fixed parameter
        ** counts match, whatever the parameter or result types. */
        return te->nfields == se->nfields;
    }
    if (te->kind == CT_PTR && se->kind == CT_PTR) {
        return tmf_innercompat(te->elem, se->elem, cast);
    }
    if (tmf_sametype(te, se)) {
        return 1;
    }
    return 0;
}

/* Compatibility of a cdata source with a pointer target. The source   */
/* element type and its constness come from how the source decays: a   */
/* pointer decays to its element, an array to its element type, and a  */
/* struct or union to itself. Dropping const needs a cast.            */
static int tmf_ptrcompat(const CData *cd, const CType *te, int cast) {
    const CType *st = cd->type;
    const CType *se;
    int sconst;
    if (st->kind == CT_PTR) {
        se = st->elem;
    }
    else if (st->kind == CT_FUNC) {
        se = st;
    }
    else if (st->kind == CT_ARRAY) {
        se = st->elem;
    }
    else if (st->kind == CT_STRUCT || st->kind == CT_UNION) {
        se = st;
    }
    else {
        return 0;
    }
    if (se == NULL) {
        return 0;
    }
    sconst = se->isconst;
    if (te->kind == CT_VOID || se->kind == CT_VOID) {
        if (sconst && !te->isconst && !cast) {
            return 0;
        }
        return 1;
    }
    if ((te->kind == CT_INT || te->kind == CT_ENUM) &&
        (se->kind == CT_INT || se->kind == CT_ENUM) &&
        tmf_base(te)->size == tmf_base(se)->size) {
        if (sconst && !te->isconst && !cast) {
            return 0;
        }
        return 1;
    }
    if (te->kind == CT_FUNC && se->kind == CT_FUNC) {
        /* Function pointers convert when the fixed parameter
        ** counts match, whatever the parameter or result types. */
        if (sconst && !te->isconst && !cast) {
            return 0;
        }
        return tmf_base(te)->nfields == tmf_base(se)->nfields;
    }
    if (te->kind == CT_PTR && se->kind == CT_PTR) {
        /* Before the same-type test, which ignores the const on the
        ** inner pointee. Dropping const from the inner pointer needs
        ** a cast, as at the first level; below it,
        ** tmf_innercompat applies. */
        if (se->isconst && !te->isconst && !cast) {
            return 0;
        }
        if (tmf_innercompat(te->elem, se->elem, cast)) {
            return 1;
        }
        return cast ? 1 : 0;
    }
    if (tmf_sametype(te, se)) {
        if (sconst && !te->isconst && !cast) {
            return 0;
        }
        return 1;
    }
    return cast ? 1 : 0;
}

static void tmf_storeptr(lua_State *L, const CType *t, void *addr,
                         int idx, int cast) {
    const CType *te = t->kind == CT_FUNC ? t : t->elem;
    void *p = NULL;
    int ty = lua_type(L, idx);
    if (ty == LUA_TNIL) {
        p = NULL;
    }
    else if (ty == LUA_TLIGHTUSERDATA) {
        p = lua_touserdata(L, idx);
    }
    else if (ty == LUA_TFUNCTION) {
        void *ca = NULL;
        const CType *cft = NULL;
        int iscfunc = tmf_cfuncaddr(L, idx, &ca, &cft);
        if (iscfunc && cast) {
            /* With a cast a C closure stands for its address as any
            ** pointer. A Lua function never takes this path. */
            memcpy(addr, &ca, sizeof ca);
            return;
        }
        if (te != NULL && te->kind == CT_FUNC) {
            if (iscfunc) {
                /* An ffi.C closure used as a function pointer stands
                ** for the C function itself, so it takes no callback
                ** slot. It converts to a function type with the same
                ** number of fixed parameters, as a function pointer
                ** cdata does. */
                if (cft != NULL &&
                    tmf_base(te)->nfields == tmf_base(cft)->nfields) {
                    memcpy(addr, &ca, sizeof ca);
                    return;
                }
                tmf_convert_error(L, idx, t);
                return;
            }
            tmf_storefunction(L, te, addr, idx);
            return;
        }
        tmf_convert_error(L, idx, t);
        return;
    }
    else if (ty == LUA_TSTRING) {
        const char *s = lua_tostring(L, idx);
        int ok = 0;
        if (te != NULL && te->kind == CT_VOID) {
            /* A string is a const char *; only const void * takes it
            ** without a cast. */
            ok = te->isconst || cast;
        }
        else if (tmf_ischar(te) && (te->isconst || cast)) {
            ok = 1;
        }
        else if (cast) {
            ok = 1;
        }
        if (!ok) {
            tmf_convert_error(L, idx, t);
            return;
        }
        p = (void *)s;
    }
    else if (ty == LUA_TUSERDATA) {
        CData *cd = tmf_asdata(L, idx);
        if (cd == NULL || te == NULL || !tmf_ptrcompat(cd, te, cast)) {
            tmf_convert_error(L, idx, t);
            return;
        }
        p = tmf_addrvalue(cd);
    }
    else if (cast && (lua_isinteger(L, idx) || ty == LUA_TNUMBER ||
                      ty == LUA_TBOOLEAN)) {
        lua_Integer v;
        if (ty == LUA_TNUMBER && !lua_isinteger(L, idx)) {
            double x = lua_tonumber(L, idx);
            if (isnan(x) || x < -9223372036854775808.0 ||
                x >= 9223372036854775808.0) {
                tmf_convert_error(L, idx, t);
                return;
            }
            v = (lua_Integer)(int64_t)x;
        }
        else {
            v = lua_tointeger(L, idx);
        }
        p = (void *)(uintptr_t)(uint64_t)v;
    }
    else {
        tmf_convert_error(L, idx, t);
        return;
    }
    memcpy(addr, &p, sizeof p);
}

static void tmf_storearray_n(lua_State *L, const CType *t, void *addr,
                             int idx, int cast, size_t count);

static void tmf_storearray(lua_State *L, const CType *t, void *addr,
                           int idx, int cast) {
    tmf_storearray_n(L, t, addr, idx, cast, t->count);
}

static void tmf_storearray_n(lua_State *L, const CType *t, void *addr,
                             int idx, int cast, size_t count) {
    const CType *et = t->elem;
    if (lua_type(L, idx) == LUA_TSTRING && tmf_ischar(et)) {
        size_t len;
        const char *s = lua_tolstring(L, idx, &len);
        size_t n;
        if (t->isvla && !t->isqmark) {
            /* A flexible member has no count; the string fits by
            ** spilling past its nominal end, as in C. */
            memcpy(addr, s, len + 1);
            return;
        }
        n = len < count ? len : count;
        memcpy(addr, s, n);
        if (len < count) {
            ((char *)addr)[len] = '\0';
        }
        return;
    }
    if (lua_type(L, idx) == LUA_TTABLE) {
        char *base = addr;
        int start;
        size_t k = 0;
        size_t i;
        if (tmf_base(et)->size > 0) {
            memset(base, 0, count * tmf_base(et)->size);
        }
        lua_rawgeti(L, idx, 0);
        start = lua_isnil(L, -1) ? 1 : 0;
        lua_pop(L, 1);
        for (;;) {
            int isnil;
            lua_rawgeti(L, idx, (lua_Integer)(start + k));
            isnil = lua_isnil(L, -1);
            lua_pop(L, 1);
            if (isnil) {
                break;
            }
            k++;
        }
        if (t->isvla && !t->isqmark) {
            count = k;
        }
        if (k > count) {
            char tn[160];
            tmf_typenamez(tn, sizeof tn, t);
            luaL_error(L, "too many initializers for '%s'", tn);
            return;
        }
        if (k == 1) {
            /* One item fills every element. */
            lua_rawgeti(L, idx, start);
            for (i = 0; i < count; i++) {
                tmf_store(L, et, base + i * tmf_base(et)->size,
                          lua_gettop(L), cast);
            }
            lua_pop(L, 1);
            return;
        }
        for (i = 0; i < k; i++) {
            lua_rawgeti(L, idx, (lua_Integer)(start + i));
            tmf_store(L, et, base + i * tmf_base(et)->size,
                      lua_gettop(L), cast);
            lua_pop(L, 1);
        }
        return;
    }
    {
        CData *cd = tmf_asdata(L, idx);
        if (cd != NULL) {
            const CType *st = cd->type;
            if ((t->isvla && !t->isqmark) ||
                (st->isvla && !st->isqmark)) {
                /* A flexible array has no size to copy from or to. */
                tmf_convert_error(L, idx, t);
                return;
            }
            if (tmf_sametype(t, st)) {
                size_t n;
                if (st->isqmark) {
                    /* A [?] copies only by its count, which a shared
                    ** type does not carry, so it never converts. */
                    tmf_convert_error(L, idx, t);
                    return;
                }
                n = t->isvla ? cd->size : t->size;
                if (n > count * (et != NULL ? tmf_base(et)->size : 0) &&
                    !t->isvla) {
                    n = t->size;
                }
                memcpy(addr, cd->addr, n);
                return;
            }
            if (cast && st->kind == CT_ARRAY &&
                tmf_sametype(et, st->elem)) {
                size_t want = count * tmf_base(et)->size;
                size_t n = want < cd->size ? want : cd->size;
                memset(addr, 0, want);
                memcpy(addr, cd->addr, n);
                return;
            }
        }
    }
    tmf_convert_error(L, idx, t);
}

/* Stores the next positional item of table idx, at *next, into the
** first leaf member of t at addr. A negative *next means the items
** ran out, so nothing more is stored. */
static void tmf_pos_one(lua_State *L, const CType *t, void *addr,
                        int idx, int cast, int *next) {
    const CField *f;
    t = tmf_base(t);
    if (*next < 0 || t->nfields <= 0) {
        return;
    }
    f = &t->fields[0];
    if (f->name == NULL && f->type != NULL &&
        (f->type->kind == CT_STRUCT || f->type->kind == CT_UNION)) {
        tmf_pos_one(L, f->type, (char *)addr + f->offset, idx, cast, next);
        return;
    }
    lua_rawgeti(L, idx, *next);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        *next = -1;
        return;
    }
    (*next)++;
    tmf_store(L, f->type, (char *)addr + f->offset, lua_gettop(L), cast);
    lua_pop(L, 1);
}

/* Stores positional items into the members of t at addr, flattening
** anonymous structs and taking one item for an anonymous union. */
static void tmf_pos_fields(lua_State *L, const CType *t, void *addr,
                           int idx, int cast, int *next) {
    int i;
    t = tmf_base(t);
    for (i = 0; i < t->nfields; i++) {
        const CField *f = &t->fields[i];
        if (*next < 0) {
            return;
        }
        if (f->name == NULL && f->type != NULL &&
            f->type->kind == CT_STRUCT) {
            tmf_pos_fields(L, f->type, (char *)addr + f->offset, idx,
                           cast, next);
            continue;
        }
        if (f->name == NULL && f->type != NULL &&
            f->type->kind == CT_UNION) {
            tmf_pos_one(L, f->type, (char *)addr + f->offset, idx, cast,
                        next);
            continue;
        }
        lua_rawgeti(L, idx, *next);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            *next = -1;
            return;
        }
        (*next)++;
        tmf_store(L, f->type, (char *)addr + f->offset, lua_gettop(L),
                  cast);
        lua_pop(L, 1);
    }
}

/* Named items, looking inside anonymous members. */
static void tmf_named_fields(lua_State *L, const CType *t, void *addr,
                             int idx, int cast) {
    int i;
    t = tmf_base(t);
    for (i = 0; i < t->nfields; i++) {
        const CField *f = &t->fields[i];
        if (f->name == NULL && f->type != NULL &&
            (f->type->kind == CT_STRUCT || f->type->kind == CT_UNION)) {
            tmf_named_fields(L, f->type, (char *)addr + f->offset, idx,
                             cast);
            continue;
        }
        if (f->name == NULL) {
            continue;
        }
        lua_getfield(L, idx, f->name);
        if (!lua_isnil(L, -1)) {
            tmf_store(L, f->type, (char *)addr + f->offset, lua_gettop(L),
                      cast);
        }
        lua_pop(L, 1);
    }
}

static void tmf_storestruct(lua_State *L, const CType *t, void *addr,
                            int idx, int cast) {
    if (lua_type(L, idx) == LUA_TTABLE) {
        int next;
        if (t->size > 0) {
            memset(addr, 0, t->size);
        }
        lua_rawgeti(L, idx, 0);
        next = lua_isnil(L, -1) ? 1 : 0;
        lua_pop(L, 1);
        lua_rawgeti(L, idx, next);
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            tmf_named_fields(L, t, addr, idx, cast);
            return;
        }
        lua_pop(L, 1);
        if (t->kind == CT_UNION) {
            tmf_pos_one(L, t, addr, idx, cast, &next);
            return;
        }
        tmf_pos_fields(L, t, addr, idx, cast, &next);
        return;
    }
    {
        CData *cd = tmf_asdata(L, idx);
        if (cd != NULL && tmf_sametype(t, cd->type)) {
            memcpy(addr, cd->addr, t->size);
            return;
        }
    }
    tmf_convert_error(L, idx, t);
}

void tmf_store(lua_State *L, const CType *t, void *addr, int idx, int cast) {
    idx = lua_absindex(L, idx);
    t = tmf_base(t);
    switch (t->kind) {
    case CT_INT:
    case CT_ENUM:
        tmf_storeint(L, t, addr, idx, cast);
        return;
    case CT_FLOAT:
    case CT_BOOL:
        tmf_storenum(L, t, addr, idx);
        return;
    case CT_PTR:
    case CT_FUNC:
        tmf_storeptr(L, t, addr, idx, cast);
        return;
    case CT_ARRAY:
        tmf_storearray(L, t, addr, idx, cast);
        return;
    case CT_STRUCT:
    case CT_UNION:
        tmf_storestruct(L, t, addr, idx, cast);
        return;
    default:
        tmf_convert_error(L, idx, t);
        return;
    }
}

/* ------------------------------------------------------------------ */
/* Indexing. A string key names a member, looking inside anonymous   */
/* members; an integer key indexes a pointer or an array. There is   */
/* no bounds check, as in C.                                         */

static void tmf_badindex(lua_State *L, CData *cd, int keyidx) {
    char tn[160];
    char kn[64];
    tmf_typenamez(tn, sizeof tn, cd->type);
    tmf_valuename(L, keyidx, kn, sizeof kn);
    luaL_error(L, "'%s' cannot be indexed with '%s'", tn, kn);
}

static int tmf_intkey(lua_State *L, int idx, lua_Integer *out) {
    if (lua_isinteger(L, idx)) {
        *out = lua_tointeger(L, idx);
        return 1;
    }
    if (lua_type(L, idx) == LUA_TNUMBER) {
        *out = (lua_Integer)lua_tonumber(L, idx);
        return 1;
    }
    return 0;
}

/* Looks up a member by interned string address in a small per-struct
** cache before falling back to tmf_field. Short strings are anchored
** in the registry on insert so GC cannot reuse their address later. */
static const CType *tmf_field_cached(lua_State *L, TmfState *st,
                                     const CType *target, int keyidx,
                                     const char *name, size_t len,
                                     size_t *off) {
    CType *bt = (CType *)tmf_base(target);
    TmfFieldCache *fc = bt->fcache;
    size_t h = (((uintptr_t)name >> 5) ^ ((uintptr_t)name >> 12)) &
               (TMF_FCACHE_SIZE - 1);
    size_t h2 = (h + 1) & (TMF_FCACHE_SIZE - 1);
    const CType *ft;
    if (fc != NULL) {
        if (fc->entries[h].key == name) {
            *off = fc->entries[h].offset;
            return fc->entries[h].type;
        }
        if (fc->entries[h2].key == name) {
            *off = fc->entries[h2].offset;
            return fc->entries[h2].type;
        }
    }
    ft = tmf_field(bt, name, off);
    if (ft != NULL && len <= TMF_FCACHE_MAXLEN) {
        if (fc == NULL) {
            fc = tmf_arena(st, sizeof(TmfFieldCache), 16);
            bt->fcache = fc;
        }
        if (fc != NULL) {
            size_t slot = (fc->entries[h].key == NULL) ? h :
                          (fc->entries[h2].key == NULL ? h2 : h);
            lua_rawgeti(L, LUA_REGISTRYINDEX, st->fnames_ref);
            lua_pushvalue(L, keyidx);
            lua_pushboolean(L, 1);
            lua_rawset(L, -3);
            lua_pop(L, 1);
            fc->entries[slot].key = name;
            fc->entries[slot].type = ft;
            fc->entries[slot].offset = *off;
        }
    }
    return ft;
}

/* Resolves a string key to a member type and offset within `base`. */
static const CType *tmf_member(lua_State *L, TmfState *st, CData *cd,
                               int keyidx, const char *name, size_t len,
                               size_t *off, int *writable) {
    const CType *t = cd->type;
    const CType *target = NULL;
    const CType *ft;
    if (t->kind == CT_STRUCT || t->kind == CT_UNION) {
        target = t;
    }
    else if (t->kind == CT_PTR && t->elem != NULL &&
             (t->elem->kind == CT_STRUCT || t->elem->kind == CT_UNION)) {
        target = t->elem;
    }
    else {
        return NULL;
    }
    ft = tmf_field_cached(L, st, target, keyidx, name, len, off);
    if (ft != NULL && (target->isconst || ft->isconst)) {
        *writable = 0;
    }
    else {
        *writable = 1;
    }
    return ft;
}

/* Whether the member of type ft at offset off ends struct t and is an
** array of at most one element. C declares data of any length that way,
** so its declared size says nothing about where the data ends. */
static int tmf_istail(const CType *t, const CType *ft, size_t off) {
    const CField *last;
    t = tmf_base(t);
    if (ft->kind != CT_ARRAY || ft->isvla || ft->count > 1 ||
        t->kind != CT_STRUCT || t->nfields <= 0) {
        return 0;
    }
    last = &t->fields[t->nfields - 1];
    if (last->name == NULL && off >= last->offset) {
        return tmf_istail(last->type, ft, off - last->offset);
    }
    return last->type == ft && last->offset == off;
}

static void *tmf_basaddr(CData *cd) {
    return tmf_addrvalue(cd);
}

static int tmf_index(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    CData *cd = tmf_asdata_st(L, st, 1);
    const CType *t;
    lua_Integer i;
    if (cd == NULL) {
        return luaL_argerror(L, 1, "cdata expected");
    }
    t = cd->type;
    if (lua_type(L, 2) == LUA_TSTRING) {
        size_t len;
        const char *name = lua_tolstring(L, 2, &len);
        const CType *ft;
        size_t off = 0;
        int writable = 0;
        ft = tmf_member(L, st, cd, 2, name, len, &off, &writable);
        if (ft == NULL) {
            char tn[160];
            tmf_typenamez(tn, sizeof tn, t);
            return luaL_error(L, "'%s' has no member named '%s'", tn, name);
        }
        tmf_push(L, ft, (char *)tmf_basaddr(cd) + off, 1);
        if (tmf_istail(t->kind == CT_PTR ? t->elem : t, ft, off)) {
            tmf_asdata_st(L, st, -1)->istail = 1;
        }
        return 1;
    }
    if (!tmf_intkey(L, 2, &i)) {
        tmf_badindex(L, cd, 2);
        return 0;
    }
    if (t->kind == CT_ARRAY) {
        const CType *et = t->elem;
        size_t esz = et != NULL ? tmf_base(et)->size : 0;
        if (et == NULL || esz == 0) {
            tmf_badindex(L, cd, 2);
            return 0;
        }
        tmf_push(L, et,
                         (char *)cd->addr +
                         (size_t)(i * (lua_Integer)esz), 1);
        return 1;
    }
    if (t->kind == CT_PTR) {
        const CType *et = t->elem;
        size_t esz = et != NULL ? tmf_base(et)->size : 0;
        void *base;
        if (et == NULL || esz == 0 || et->kind == CT_VOID) {
            tmf_badindex(L, cd, 2);
            return 0;
        }
        base = tmf_addrvalue(cd);
        tmf_push(L, et, (char *)base + (size_t)(i * (lua_Integer)esz), 1);
        return 1;
    }
    tmf_badindex(L, cd, 2);
    return 0;
}

static int tmf_newindex(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    CData *cd = tmf_asdata_st(L, st, 1);
    const CType *t;
    lua_Integer i;
    if (cd == NULL) {
        return luaL_argerror(L, 1, "cdata expected");
    }
    t = cd->type;
    if (lua_type(L, 2) == LUA_TSTRING) {
        size_t len;
        const char *name = lua_tolstring(L, 2, &len);
        const CType *ft;
        size_t off = 0;
        int writable = 0;
        ft = tmf_member(L, st, cd, 2, name, len, &off, &writable);
        if (ft == NULL) {
            char tn[160];
            tmf_typenamez(tn, sizeof tn, t);
            return luaL_error(L, "'%s' has no member named '%s'", tn, name);
        }
        if (!writable) {
            return luaL_error(L, "attempt to write to constant location");
        }
        tmf_store(L, ft, (char *)tmf_basaddr(cd) + off, 3, 0);
        return 0;
    }
    if (!tmf_intkey(L, 2, &i)) {
        tmf_badindex(L, cd, 2);
        return 0;
    }
    if (t->kind == CT_ARRAY) {
        const CType *et = t->elem;
        size_t esz = et != NULL ? tmf_base(et)->size : 0;
        if (et == NULL || esz == 0 || et->isconst || t->isconst) {
            if (et != NULL && esz != 0) {
                return luaL_error(L,
                                  "attempt to write to constant location");
            }
            tmf_badindex(L, cd, 2);
            return 0;
        }
        tmf_store(L, et,
                          (char *)cd->addr +
                          (size_t)(i * (lua_Integer)esz), 3, 0);
        return 0;
    }
    if (t->kind == CT_PTR) {
        const CType *et = t->elem;
        size_t esz = et != NULL ? tmf_base(et)->size : 0;
        void *base;
        if (et == NULL || esz == 0 || et->kind == CT_VOID) {
            tmf_badindex(L, cd, 2);
            return 0;
        }
        if (et->isconst) {
            return luaL_error(L, "attempt to write to constant location");
        }
        base = tmf_addrvalue(cd);
        tmf_store(L, et,
                          (char *)base +
                          (size_t)(i * (lua_Integer)esz), 3, 0);
        return 0;
    }
    tmf_badindex(L, cd, 2);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Arithmetic and comparison on addresses. Arrays act as pointers to  */
/* their first element.                                               */

static int tmf_isptrish(const CType *t) {
    return t->kind == CT_PTR || t->kind == CT_FUNC || t->kind == CT_ARRAY;
}

static const CType *tmf_elemof(const CType *t) {
    return t->kind == CT_FUNC ? t : t->elem;
}

static int tmf_addsub(lua_State *L, const TmfState *st, int sub) {
    CData *ca = tmf_asdata_st(L, st, 1);
    CData *cb = tmf_asdata_st(L, st, 2);
    lua_Integer ia = 0;
    lua_Integer ib = 0;
    int aint = ca == NULL && tmf_intkey(L, 1, &ia);
    int bint = cb == NULL && tmf_intkey(L, 2, &ib);
    if (ca != NULL && tmf_isptrish(ca->type) && bint) {
        const CType *et = tmf_elemof(ca->type);
        size_t esz = et != NULL ? tmf_base(et)->size : 0;
        void *p;
        if (et == NULL || esz == 0 || et->kind == CT_VOID) {
            tmf_arith_error(L, 1, 2);
            return 0;
        }
        p = (char *)tmf_addrvalue(ca) +
            (size_t)((sub ? -ib : ib) * (lua_Integer)esz);
        tmf_pushptr(L, tmf_ptrtype(L, et), p);
        return 1;
    }
    if (!sub && aint && cb != NULL && tmf_isptrish(cb->type)) {
        const CType *et = tmf_elemof(cb->type);
        size_t esz = et != NULL ? tmf_base(et)->size : 0;
        void *p;
        if (et == NULL || esz == 0 || et->kind == CT_VOID) {
            tmf_arith_error(L, 1, 2);
            return 0;
        }
        p = (char *)tmf_addrvalue(cb) + (size_t)(ia * (lua_Integer)esz);
        tmf_pushptr(L, tmf_ptrtype(L, et), p);
        return 1;
    }
    if (sub && ca != NULL && cb != NULL && tmf_isptrish(ca->type) &&
        tmf_isptrish(cb->type)) {
        const CType *ea = tmf_elemof(ca->type);
        const CType *eb = tmf_elemof(cb->type);
        ptrdiff_t diff;
        if (ea == NULL || eb == NULL || tmf_base(ea)->size == 0 ||
            ea->kind == CT_VOID || !tmf_sametype(ea, eb)) {
            tmf_arith_error(L, 1, 2);
            return 0;
        }
        diff = (char *)tmf_addrvalue(ca) - (char *)tmf_addrvalue(cb);
        lua_pushinteger(L,
                        (lua_Integer)(diff / (ptrdiff_t)tmf_base(ea)->size));
        return 1;
    }
    tmf_arith_error(L, 1, 2);
    return 0;
}

static int tmf_add(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    return tmf_addsub(L, st, 0);
}

static int tmf_sub(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    return tmf_addsub(L, st, 1);
}

static int tmf_eq(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    CData *ca = tmf_asdata_st(L, st, 1);
    CData *cb = tmf_asdata_st(L, st, 2);
    if (ca == NULL || cb == NULL) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, tmf_addrvalue(ca) == tmf_addrvalue(cb));
    return 1;
}

static int tmf_compare(lua_State *L, const TmfState *st, int le) {
    CData *ca = tmf_asdata_st(L, st, 1);
    CData *cb = tmf_asdata_st(L, st, 2);
    const CType *ea;
    const CType *eb;
    uintptr_t x;
    uintptr_t y;
    if (ca == NULL || cb == NULL || !tmf_isptrish(ca->type) ||
        !tmf_isptrish(cb->type)) {
        char an[64];
        char bn[64];
        tmf_valuename(L, 1, an, sizeof an);
        tmf_valuename(L, 2, bn, sizeof bn);
        return luaL_error(L, "attempt to compare '%s' with '%s'", an, bn);
    }
    ea = tmf_elemof(ca->type);
    eb = tmf_elemof(cb->type);
    if (ea == NULL || eb == NULL ||
        !((ea->kind == CT_VOID && eb->kind == CT_VOID) ||
          tmf_sametype(ea, eb))) {
        char an[64];
        char bn[64];
        tmf_valuename(L, 1, an, sizeof an);
        tmf_valuename(L, 2, bn, sizeof bn);
        return luaL_error(L, "attempt to compare '%s' with '%s'", an, bn);
    }
    x = (uintptr_t)tmf_addrvalue(ca);
    y = (uintptr_t)tmf_addrvalue(cb);
    lua_pushboolean(L, le ? x <= y : x < y);
    return 1;
}

static int tmf_lt(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    return tmf_compare(L, st, 0);
}

static int tmf_le(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    return tmf_compare(L, st, 1);
}

static int tmf_tostring(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    CData *cd = tmf_asdata_st(L, st, 1);
    char tn[512];
    char buf[640];
    if (cd == NULL) {
        return luaL_argerror(L, 1, "cdata expected");
    }
    tmf_typenamez(tn, sizeof tn, cd->type);
    snprintf(buf, sizeof buf, "cdata<%s>: %p", tn, tmf_addrvalue(cd));
    lua_pushstring(L, buf);
    return 1;
}

static int tmf_len(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    char tn[160];
    CData *cd = tmf_asdata_st(L, st, 1);
    if (cd == NULL) {
        return luaL_argerror(L, 1, "cdata expected");
    }
    tmf_typenamez(tn, sizeof tn, cd->type);
    return luaL_error(L, "attempt to get length of '%s'", tn);
}

/* Calling a function pointer cdata. Its type is a function type, or
 * a pointer to one, as ffi.cast to a function pointer type makes. */
static int tmf_callmeta(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    CData *cd = tmf_asdata_st(L, st, 1);
    const CType *ft = cd != NULL ? cd->type : NULL;
    if (ft != NULL && ft->kind == CT_PTR && ft->elem != NULL &&
        ft->elem->kind == CT_FUNC) {
        ft = ft->elem;
    }
    if (ft == NULL || ft->kind != CT_FUNC) {
        char tn[160];
        if (cd != NULL) {
            tmf_typenamez(tn, sizeof tn, cd->type);
        }
        else {
            snprintf(tn, sizeof tn, "%s", lua_typename(L, lua_type(L, 1)));
        }
        return luaL_error(L, "attempt to call '%s'", tn);
    }
    return tmf_callfun_st(L, st, ft, tmf_addrvalue(cd), 2);
}

/* The finalizer ffi.gc attached, in user value 2. An error in it
** becomes a Lua warning, as with other objects: the warning is
** reported through lua_warning and collection carries on. */
static int tmf_cdata_gc(lua_State *L) {
    int status;
    lua_getiuservalue(L, 1, 2);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        return 0;
    }
    lua_pushvalue(L, 1);
    status = lua_pcall(L, 1, 0, 0);
    if (status != LUA_OK) {
        const char *msg = lua_tostring(L, -1);
        lua_warning(L, "ERROR in finalizer: ", 1);
        lua_warning(L, msg != NULL ? msg : "(error in finalizer)", 0);
        lua_pop(L, 1);
    }
    return 0;
}

/* ffi.gc(cdata, f) keeps f in user value 2 and switches the cdata
** to the second metatable, which is the plain one plus __gc.
** ffi.gc(cdata, nil) removes f and switches back. Either way the
** cdata itself is returned. A NULL pointer is nil here, so nil comes
** back unchanged: there is nothing to finalize. */
int tmf_ffi_gc(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    luaL_checkany(L, 1);
    luaL_checkany(L, 2);
    if (lua_isnil(L, 1)) {
        lua_pushnil(L);
        return 1;
    }
    if (tmf_asdata_st(L, st, 1) == NULL) {
        return luaL_argerror(L, 1, "cdata expected");
    }
    if (lua_isnil(L, 2)) {
        lua_pushnil(L);
        lua_setiuservalue(L, 1, 2);
        lua_rawgeti(L, LUA_REGISTRYINDEX, st->mt_cdata_ref);
        lua_setmetatable(L, 1);
    }
    else {
        lua_pushvalue(L, 2);
        lua_setiuservalue(L, 1, 2);
        luaL_getmetatable(L, "tmf.cdata.gc");
        lua_setmetatable(L, 1);
    }
    lua_pushvalue(L, 1);
    return 1;
}

static void tmf_setmeta_fn(lua_State *L, TmfState *st,
                           const char *name, lua_CFunction fn) {
    lua_pushlightuserdata(L, st);
    lua_pushcclosure(L, fn, 1);
    lua_setfield(L, -2, name);
}

static void tmf_fillcdata(lua_State *L, TmfState *st, int withgc) {
    tmf_setmeta_fn(L, st, "__index", tmf_index);
    tmf_setmeta_fn(L, st, "__newindex", tmf_newindex);
    tmf_setmeta_fn(L, st, "__add", tmf_add);
    tmf_setmeta_fn(L, st, "__sub", tmf_sub);
    tmf_setmeta_fn(L, st, "__eq", tmf_eq);
    tmf_setmeta_fn(L, st, "__lt", tmf_lt);
    tmf_setmeta_fn(L, st, "__le", tmf_le);
    tmf_setmeta_fn(L, st, "__tostring", tmf_tostring);
    tmf_setmeta_fn(L, st, "__len", tmf_len);
    tmf_setmeta_fn(L, st, "__call", tmf_callmeta);
    if (withgc) {
        lua_pushcfunction(L, tmf_cdata_gc);
        lua_setfield(L, -2, "__gc");
    }
    lua_pushstring(L, "ffi");
    lua_setfield(L, -2, "__metatable");
}

void tmf_initcdata(lua_State *L) {
    TmfState *st = tmf_state(L);
    if (luaL_newmetatable(L, "tmf.cdata")) {
        tmf_fillcdata(L, st, 0);
    }
    st->mt_cdata = lua_topointer(L, -1);
    if (st->mt_cdata_ref == LUA_NOREF) {
        lua_pushvalue(L, -1);
        st->mt_cdata_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }
    lua_pop(L, 1);
    if (luaL_newmetatable(L, "tmf.cdata.gc")) {
        tmf_fillcdata(L, st, 1);
    }
    st->mt_cdata_gc = lua_topointer(L, -1);
    lua_pop(L, 1);
}

/* ------------------------------------------------------------------ */
/* The ffi table functions for values.                                */

/* A type argument: a C type string, cached by its text. */
const CType *tmf_typearg_st(lua_State *L, TmfState *st, int idx) {
    const char *text;
    const CType *t;
    int tidx;
    idx = lua_absindex(L, idx);
    text = luaL_checkstring(L, idx);
    lua_rawgeti(L, LUA_REGISTRYINDEX, st->typecache_ref);
    tidx = lua_gettop(L);
    lua_pushvalue(L, idx);
    lua_rawget(L, tidx);
    if (!lua_isnil(L, -1)) {
        t = lua_touserdata(L, -1);
        lua_pop(L, 2);
        return t;
    }
    lua_pop(L, 1);
    t = tmf_parsetype(L, text);
    lua_pushvalue(L, idx);
    lua_pushlightuserdata(L, (void *)t);
    lua_rawset(L, tidx);
    lua_pop(L, 1);
    return t;
}

const CType *tmf_typearg(lua_State *L, int idx) {
    return tmf_typearg_st(L, tmf_state(L), idx);
}

/* An integer argument: floats truncate, as LuaJIT accepts them. */
static lua_Integer tmf_argint(lua_State *L, int idx) {
    if (lua_isinteger(L, idx)) {
        return lua_tointeger(L, idx);
    }
    if (lua_type(L, idx) == LUA_TNUMBER) {
        double x = lua_tonumber(L, idx);
        if (isnan(x) || x < -9223372036854775808.0 ||
            x >= 9223372036854775808.0) {
            return (lua_Integer)luaL_argerror(L, idx, "integer out of range");
        }
        return (lua_Integer)(int64_t)x;
    }
    return luaL_checkinteger(L, idx);
}

static void tmf_toomany(lua_State *L, const CType *t) {
    char tn[160];
    tmf_typenamez(tn, sizeof tn, t);
    luaL_error(L, "too many initializers for '%s'", tn);
}

static void tmf_badsize(lua_State *L, const CType *t) {
    char tn[160];
    tmf_typenamez(tn, sizeof tn, t);
    luaL_error(L, "size of '%s' is unknown or too large", tn);
}

/* The first leaf member of a composite type, descending into
** anonymous members: its type and offset within t. */
static const CType *tmf_first_leaf(const CType *t, size_t *off) {
    const CField *f;
    t = tmf_base(t);
    *off = 0;
    if (t->nfields <= 0) {
        return NULL;
    }
    f = &t->fields[0];
    if (f->name == NULL && f->type != NULL &&
        (f->type->kind == CT_STRUCT || f->type->kind == CT_UNION)) {
        size_t inner = 0;
        const CType *r = tmf_first_leaf(f->type, &inner);
        *off = f->offset + inner;
        return r;
    }
    *off = f->offset;
    return f->type;
}

/* How many positional initialisers a struct takes: anonymous structs
** flatten, an anonymous union takes one. */
static int tmf_leafcount(const CType *t) {
    int i, n = 0;
    t = tmf_base(t);
    for (i = 0; i < t->nfields; i++) {
        const CField *f = &t->fields[i];
        if (f->name == NULL && f->type != NULL &&
            f->type->kind == CT_STRUCT) {
            n += tmf_leafcount(f->type);
        }
        else {
            n += 1;
        }
    }
    return n;
}

static void tmf_arg_fields(lua_State *L, const CType *t, void *addr,
                           int first, int *nextarg, int last) {
    int i;
    t = tmf_base(t);
    for (i = 0; i < t->nfields; i++) {
        const CField *f = &t->fields[i];
        if (*nextarg > last) {
            return;
        }
        if (f->name == NULL && f->type != NULL &&
            f->type->kind == CT_STRUCT) {
            tmf_arg_fields(L, f->type, (char *)addr + f->offset, first,
                           nextarg, last);
            continue;
        }
        if (f->name == NULL && f->type != NULL &&
            f->type->kind == CT_UNION) {
            size_t off = 0;
            const CType *lt = tmf_first_leaf(f->type, &off);
            if (lt != NULL) {
                tmf_store(L, lt, (char *)addr + f->offset + off,
                          *nextarg, 0);
            }
            (*nextarg)++;
            continue;
        }
        tmf_store(L, f->type, (char *)addr + f->offset, *nextarg, 0);
        (*nextarg)++;
    }
}

/* Applies the initialisers starting at `first` to composite storage. */
/* `narg` is the argument count captured before the cdata was pushed. */
/* `effcount` is the element count of a [?] array, else ignored.     */
static void tmf_inits(lua_State *L, const CType *t, void *addr, int first,
                      int narg, size_t effcount) {
    int n = narg - first + 1;
    t = tmf_base(t);
    int i;
    size_t acount = 0;
    if (n <= 0) {
        return;
    }
    if (t->kind == CT_ARRAY) {
        acount = t->isvla ? effcount : t->count;
    }
    if (n == 1) {
        int idx = first;
        int ty = lua_type(L, idx);
        if (t->kind == CT_ARRAY && t->isvla &&
            (ty == LUA_TTABLE || tmf_cdtypeof(L, idx) != NULL ||
             (ty == LUA_TSTRING && tmf_ischar(t->elem)))) {
            tmf_storearray_n(L, t, addr, idx, 0, acount);
            return;
        }
        if (ty == LUA_TTABLE || tmf_cdtypeof(L, idx) != NULL ||
            (t->kind == CT_ARRAY && ty == LUA_TSTRING &&
             tmf_ischar(t->elem))) {
            tmf_store(L, t, addr, idx, 0);
            return;
        }
        if (t->kind == CT_ARRAY) {
            const CType *et = t->elem;
            size_t k;
            if (tmf_iscomptype(et)) {
                tmf_store(L, et, addr, idx, 0);
            }
            else {
                for (k = 0; k < acount; k++) {
                    tmf_store(L, et, (char *)addr +
                              k * tmf_base(et)->size, idx, 0);
                }
            }
            return;
        }
        if (t->nfields > 0) {
            size_t off = 0;
            const CType *lt = tmf_first_leaf(t, &off);
            if (lt != NULL) {
                tmf_store(L, lt, (char *)addr + off, idx, 0);
            }
        }
        return;
    }
    if (t->kind == CT_UNION) {
        tmf_toomany(L, t);
        return;
    }
    if (t->kind == CT_ARRAY) {
        if (n > (int)acount) {
            tmf_toomany(L, t);
            return;
        }
        for (i = 0; i < n; i++) {
            tmf_store(L, t->elem,
                      (char *)addr +
                      (size_t)i * tmf_base(t->elem)->size, first + i, 0);
        }
        return;
    }
    if (n > tmf_leafcount(t)) {
        tmf_toomany(L, t);
        return;
    }
    i = first;
    tmf_arg_fields(L, t, addr, first, &i, narg);
}

int tmf_ffi_new(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    const CType *t = tmf_typearg_st(L, st, 1);
    int first = 2;
    int narg = lua_gettop(L);
    CData *cd;
    if (t->kind == CT_ARRAY && t->isvla && t->isqmark) {
        lua_Integer count = tmf_argint(L, 2);
        size_t bytes;
        if (count < 0 || t->elem == NULL || !tmf_base(t->elem)->complete ||
            (tmf_base(t->elem)->size > 0 &&
             (uint64_t)count > TMF_MAXSIZE / tmf_base(t->elem)->size)) {
            tmf_badsize(L, t);
            return 0;
        }
        bytes = (size_t)count * tmf_base(t->elem)->size;
        /* The count lives in the cdata, not in a fresh type each time,
        ** so repeated [?] allocations do not leak arena types. */
        cd = tmf_owned_st(L, st, t, bytes);
        if (!lua_isnone(L, 3)) {
            tmf_inits(L, t, cd->addr, 3, narg, (size_t)count);
        }
        return 1;
    }
    if (t->kind == CT_VOID || t->kind == CT_FUNC) {
        if (t->size == 0) {
            tmf_badsize(L, t);
            return 0;
        }
    }
    else if (!tmf_base(t)->complete) {
        tmf_badsize(L, t);
        return 0;
    }
    if (tmf_isinttype(t) || t->kind == CT_FLOAT || t->kind == CT_BOOL) {
        union { uint64_t u; double d; unsigned char b[16]; } tmp;
        memset(&tmp, 0, sizeof tmp);
        if (!lua_isnone(L, first)) {
            if (narg > first) {
                tmf_toomany(L, t);
                return 0;
            }
            tmf_store(L, t, &tmp, first, 0);
        }
        tmf_push(L, t, &tmp, 0);
        return 1;
    }
    if (tmf_base(t)->size > TMF_MAXSIZE) {
        tmf_badsize(L, t);
        return 0;
    }
    cd = tmf_owned_st(L, st, t, t->kind == CT_PTR || t->kind == CT_FUNC ?
                      sizeof(void *) : tmf_base(t)->size);
    if (!lua_isnone(L, first)) {
        if (t->kind == CT_PTR || t->kind == CT_FUNC) {
            if (narg > first) {
                tmf_toomany(L, t);
                return 0;
            }
            tmf_store(L, t, cd->addr, first, 0);
        }
        else {
            tmf_inits(L, t, cd->addr, first, narg, 0);
        }
    }
    if (t->kind == CT_PTR || t->kind == CT_FUNC) {
        void *p;
        memcpy(&p, cd->addr, sizeof p);
        if (p == NULL) {
            lua_pop(L, 1);
            lua_pushnil(L);
            return 1;
        }
    }
    return 1;
}

int tmf_ffi_cast(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    const CType *t = tmf_typearg_st(L, st, 1);
    CData *cd;
    luaL_checkany(L, 2);
    if (t->kind == CT_VOID) {
        return luaL_argerror(L, 1, "invalid C type");
    }
    if (!tmf_base(t)->complete &&
        !(t->kind == CT_PTR || t->kind == CT_FUNC)) {
        tmf_badsize(L, t);
        return 0;
    }
    if (tmf_isinttype(t) || t->kind == CT_FLOAT || t->kind == CT_BOOL) {
        union { uint64_t u; double d; unsigned char b[16]; } tmp;
        memset(&tmp, 0, sizeof tmp);
        tmf_store(L, t, &tmp, 2, 1);
        tmf_push(L, t, &tmp, 0);
        return 1;
    }
    if (tmf_base(t)->size > TMF_MAXSIZE && t->kind != CT_PTR &&
        t->kind != CT_FUNC) {
        tmf_badsize(L, t);
        return 0;
    }
    cd = tmf_owned_st(L, st, t,
                      t->kind == CT_PTR || t->kind == CT_FUNC ?
                      sizeof(void *) : tmf_base(t)->size);
    tmf_store(L, t, cd->addr, 2, 1);
    if (t->kind == CT_PTR || t->kind == CT_FUNC) {
        void *p;
        memcpy(&p, cd->addr, sizeof p);
        if (p == NULL) {
            lua_pop(L, 1);
            lua_pushnil(L);
            return 1;
        }
    }
    return 1;
}

int tmf_ffi_string(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    CData *cd;
    const CType *elem;
    void *p;
    size_t bound = (size_t)-1;
    luaL_checkany(L, 1);
    if (lua_type(L, 1) == LUA_TSTRING) {
        size_t len;
        const char *s = lua_tolstring(L, 1, &len);
        if (!lua_isnone(L, 2) && !lua_isnil(L, 2)) {
            lua_Integer n = tmf_argint(L, 2);
            if (n < 0 || (uint64_t)n > len) {
                return luaL_argerror(L, 2, "string length out of range");
            }
            len = (size_t)n;
        }
        lua_pushlstring(L, s, len);
        return 1;
    }
    cd = tmf_asdata_st(L, st, 1);
    if (cd == NULL) {
        char vn[64];
        tmf_valuename(L, 1, vn, sizeof vn);
        return luaL_error(L, "cannot convert '%s' to 'const char *'", vn);
    }
    if (cd->type->kind == CT_ARRAY) {
        p = cd->addr;
        elem = cd->type->elem;
        if (cd->type->isqmark) {
            bound = cd->size;
        }
        else if (cd->type->isvla || cd->istail) {
            bound = (size_t)-1;
        }
        else {
            bound = tmf_base(cd->type)->size;
        }
    }
    else if (cd->type->kind == CT_PTR || cd->type->kind == CT_FUNC) {
        p = tmf_addrvalue(cd);
        elem = tmf_elemof(cd->type);
    }
    else {
        char tn[160];
        tmf_typenamez(tn, sizeof tn, cd->type);
        return luaL_error(L, "cannot convert '%s' to 'const char *'", tn);
    }
    if (p == NULL) {
        return luaL_error(L, "cannot convert 'nil' to 'const char *'");
    }
    if (!lua_isnone(L, 2) && !lua_isnil(L, 2)) {
        lua_Integer n = tmf_argint(L, 2);
        if (n < 0) {
            return luaL_argerror(L, 2, "length must not be negative");
        }
        lua_pushlstring(L, p, (size_t)n);
        return 1;
    }
    if (!tmf_ischar(elem)) {
        char tn[160];
        tmf_typenamez(tn, sizeof tn, cd->type);
        return luaL_error(L, "cannot convert '%s' to 'const char *'", tn);
    }
    if (bound != (size_t)-1) {
        const char *z = memchr(p, '\0', bound);
        lua_pushlstring(L, p, z != NULL ? (size_t)(z - (char *)p) : bound);
    }
    else {
        lua_pushstring(L, p);
    }
    return 1;
}

/* The destination of copy and fill, with its size when it is known. */
static void *tmf_dstaddr(lua_State *L, const TmfState *st, int idx,
                         size_t *bound) {
    CData *cd = tmf_asdata_st(L, st, idx);
    *bound = (size_t)-1;
    if (cd == NULL) {
        char vn[64];
        tmf_valuename(L, idx, vn, sizeof vn);
        luaL_error(L, "cannot convert '%s' to 'void *'", vn);
        return NULL;
    }
    if (cd->type->kind == CT_ARRAY) {
        *bound = tmf_base(cd->type)->size;
    }
    return tmf_addrvalue(cd);
}

int tmf_ffi_copy(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    size_t bound;
    void *dst = tmf_dstaddr(L, st, 1, &bound);
    luaL_checkany(L, 2);
    if (dst == NULL) {
        return luaL_error(L, "cannot convert 'nil' to 'void *'");
    }
    if (lua_isnone(L, 3)) {
        size_t len;
        const char *s;
        if (lua_type(L, 2) != LUA_TSTRING) {
            char vn[64];
            tmf_valuename(L, 2, vn, sizeof vn);
            return luaL_error(L, "cannot convert '%s' to 'string'", vn);
        }
        s = lua_tolstring(L, 2, &len);
        (void)bound;
        memcpy(dst, s, len + 1);
        return 0;
    }
    {
        lua_Integer n = tmf_argint(L, 3);
        const void *src;
        size_t slen = (size_t)-1;
        CData *scd;
        if (n < 0) {
            return luaL_argerror(L, 3, "length must not be negative");
        }
        if (lua_type(L, 2) == LUA_TSTRING) {
            src = lua_tolstring(L, 2, &slen);
            if ((uint64_t)n > slen + 1) {
                return luaL_argerror(L, 2, "string is too short");
            }
        }
        else if ((scd = tmf_asdata_st(L, st, 2)) != NULL) {
            src = tmf_addrvalue(scd);
            if (src == NULL) {
                return luaL_error(L,
                                  "cannot convert 'nil' to 'const void *'");
            }
        }
        else {
            char vn[64];
            tmf_valuename(L, 2, vn, sizeof vn);
            return luaL_error(L, "cannot convert '%s' to 'const void *'", vn);
        }
        (void)bound;
        memcpy(dst, src, (size_t)n);
        return 0;
    }
}

int tmf_ffi_fill(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    size_t bound;
    void *dst = tmf_dstaddr(L, st, 1, &bound);
    lua_Integer n = tmf_argint(L, 2);
    int c = 0;
    if (dst == NULL) {
        return luaL_error(L, "cannot convert 'nil' to 'void *'");
    }
    if (n < 0) {
        return luaL_argerror(L, 2, "length must not be negative");
    }
    if (!lua_isnone(L, 3)) {
        c = (int)tmf_argint(L, 3);
    }
    (void)bound;
    memset(dst, c & 0xff, (size_t)n);
    return 0;
}

int tmf_ffi_errno(lua_State *L) {
    TmfState *st = lua_touserdata(L, lua_upvalueindex(1));
    if (!lua_isnone(L, 1)) {
        int old = st->err;
        st->err = (int)tmf_argint(L, 1);
        lua_pushinteger(L, old);
        return 1;
    }
    lua_pushinteger(L, st->err);
    return 1;
}
