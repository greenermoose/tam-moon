/* C types: the arena they live in, their layout, and their names. */

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ffi/ctype.h"
#include "lauxlib.h"

#define TMF_BLOCKSIZE 65536
/* Sizes stay below 2^31 bytes, as the plan requires. */
#define TMF_MAXSIZE ((size_t)2147483648u)

/* ------------------------------------------------------------------ */
/* The arena. A new block is linked into the state before anything   */
/* can raise an error, so block memory is owned from the start.      */

static size_t tmf_alignup(size_t x, size_t a) {
    return (x + a - 1) & ~(a - 1);
}

void *tmf_arena(TmfState *st, size_t size, size_t align) {
    TmfBlock *b = st->blocks;
    size_t used, off;
    void *p;
    if (align < 16) {
        align = 16;
    }
    if (size > TMF_BLOCKSIZE) {
        size_t need = tmf_alignup(sizeof(TmfBlock), 16) + size;
        b = malloc(need);
        if (b == NULL) {
            return NULL;
        }
        b->next = st->blocks;
        b->used = tmf_alignup(sizeof(TmfBlock), 16);
        b->cap = need;
        st->blocks = b;
    }
    else if (b == NULL || tmf_alignup(b->used, align) + size > b->cap) {
        b = malloc(TMF_BLOCKSIZE);
        if (b == NULL) {
            return NULL;
        }
        b->next = st->blocks;
        b->used = tmf_alignup(sizeof(TmfBlock), 16);
        b->cap = TMF_BLOCKSIZE;
        st->blocks = b;
    }
    used = tmf_alignup(b->used, align);
    off = used;
    b->used = used + size;
    p = (char *)b + off;
    memset(p, 0, size);
    return p;
}

char *tmf_arena_strndup(TmfState *st, const char *s, size_t n) {
    char *copy = tmf_arena(st, n + 1, 1);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, s, n);
    copy[n] = '\0';
    return copy;
}

static int tmf_state_gc(lua_State *L) {
    TmfState *st = lua_touserdata(L, 1);
    TmfBlock *b;
    tmf_freestate(st);
    b = st->blocks;
    while (b != NULL) {
        TmfBlock *next = b->next;
        free(b);
        b = next;
    }
    st->blocks = NULL;
    return 0;
}

int tmf_table(lua_State *L, const char *key) {
    lua_getfield(L, LUA_REGISTRYINDEX, key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setfield(L, LUA_REGISTRYINDEX, key);
    }
    return lua_gettop(L);
}

static void tmf_regtypedef(lua_State *L, const char *name, CType *t) {
    int idx = tmf_table(L, "tmf.types");
    lua_pushlightuserdata(L, t);
    lua_setfield(L, idx, name);
    lua_pop(L, 1);
}

static CType *tmf_scalar(TmfState *st, int kind, size_t size, size_t align,
                         int isunsigned) {
    CType *t = tmf_newtype(st);
    t->kind = kind;
    t->size = size;
    t->align = align;
    t->isunsigned = isunsigned;
    t->complete = 1;
    return t;
}

static void tmf_initbuiltins(lua_State *L, TmfState *st) {
    static const struct { const char *name; int kind; size_t size;
                          int isunsigned; } plain[] = {
        {"int8_t", CT_INT, 1, 0}, {"uint8_t", CT_INT, 1, 1},
        {"int16_t", CT_INT, 2, 0}, {"uint16_t", CT_INT, 2, 1},
        {"int32_t", CT_INT, 4, 0}, {"uint32_t", CT_INT, 4, 1},
        {"int64_t", CT_INT, 8, 0}, {"uint64_t", CT_INT, 8, 1},
        {"size_t", CT_INT, 8, 1}, {"ssize_t", CT_INT, 8, 0},
        {"intptr_t", CT_INT, 8, 0}, {"uintptr_t", CT_INT, 8, 1},
        {"ptrdiff_t", CT_INT, 8, 0},
        {NULL, 0, 0, 0}
    };
    size_t i;
    CType *voidt = tmf_newtype(st);
    CType *ptr;
    voidt->kind = CT_VOID;
    voidt->align = 1;
    for (i = 0; plain[i].name != NULL; i++) {
        tmf_regtypedef(L, plain[i].name,
                       tmf_scalar(st, plain[i].kind, plain[i].size,
                                  plain[i].size, plain[i].isunsigned));
    }
    /* va_list is a pointer on this ABI; it measures 8 bytes. */
    ptr = tmf_newtype(st);
    ptr->kind = CT_PTR;
    ptr->elem = voidt;
    ptr->size = sizeof(void *);
    ptr->align = sizeof(void *);
    ptr->complete = 1;
    tmf_regtypedef(L, "va_list", ptr);
}

static const char tmf_state_key = 0;

const void *tmf_statekey(void) {
    return &tmf_state_key;
}

TmfState *tmf_state(lua_State *L) {
    TmfState *st;
    lua_rawgetp(L, LUA_REGISTRYINDEX, &tmf_state_key);
    if (!lua_isnil(L, -1)) {
        st = lua_touserdata(L, -1);
        lua_pop(L, 1);
        return st;
    }
    lua_pop(L, 1);
    st = lua_newuserdatauv(L, sizeof(TmfState), 0);
    memset(st, 0, sizeof *st);
    st->mt_cdata_ref = LUA_NOREF;
    st->typecache_ref = LUA_NOREF;
    st->fnames_ref = LUA_NOREF;
    /* The metatable's registry key must differ from "tmf.state". */
    luaL_newmetatable(L, "tmf.state.mt");
    lua_pushcfunction(L, tmf_state_gc);
    lua_setfield(L, -2, "__gc");
    lua_setmetatable(L, -2);
    lua_pushvalue(L, -1);
    lua_rawsetp(L, LUA_REGISTRYINDEX, &tmf_state_key);
    lua_pushvalue(L, -1);
    lua_setfield(L, LUA_REGISTRYINDEX, "tmf.state");
    lua_pop(L, 1);
    tmf_table(L, "tmf.typecache");
    st->typecache_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_newtable(L);
    st->fnames_ref = luaL_ref(L, LUA_REGISTRYINDEX);
    tmf_initbuiltins(L, st);
    return st;
}

/* ------------------------------------------------------------------ */
/* Type objects. */

CType *tmf_newtype(TmfState *st) {
    return tmf_arena(st, sizeof(CType), sizeof(CType));
}

CType *tmf_copytype(TmfState *st, const CType *t) {
    CType *copy = tmf_arena(st, sizeof(CType), sizeof(CType));
    if (copy != NULL) {
        *copy = *t;
        copy->fcache = NULL;
        copy->cplan = NULL;
    }
    return copy;
}

const CType *tmf_base(const CType *t) {
    return t != NULL && t->orig != NULL ? t->orig : t;
}

static int tmf_sametype_rec(const CType *a, const CType *b, int depth) {
    int i;
    if (a == b) {
        return 1;
    }
    if (a == NULL || b == NULL || depth > 100) {
        return 0;
    }
    /* A const copy of a tagged type is the tagged type itself. */
    a = tmf_base(a);
    b = tmf_base(b);
    if (a == b) {
        return 1;
    }
    if (a->kind != b->kind) {
        return 0;
    }
    switch (a->kind) {
    case CT_PTR:
        return tmf_sametype_rec(a->elem, b->elem, depth + 1);
    case CT_ARRAY:
        if (a->isvla || b->isvla) {
            return a->isvla && b->isvla &&
                   tmf_sametype_rec(a->elem, b->elem, depth + 1);
        }
        return a->count == b->count &&
               tmf_sametype_rec(a->elem, b->elem, depth + 1);
    case CT_FUNC:
        if (a->isvararg != b->isvararg || a->nfields != b->nfields ||
            !tmf_sametype_rec(a->elem, b->elem, depth + 1)) {
            return 0;
        }
        for (i = 0; i < a->nfields; i++) {
            if (!tmf_sametype_rec(a->fields[i].type, b->fields[i].type,
                                  depth + 1)) {
                return 0;
            }
        }
        return 1;
    case CT_INT:
        return a->size == b->size && a->isunsigned == b->isunsigned;
    case CT_FLOAT:
        return a->size == b->size;
    case CT_BOOL:
    case CT_VOID:
        return 1;
    default:                 /* enums and tags match only themselves */
        return 0;
    }
}

int tmf_sametype(const CType *a, const CType *b) {
    return tmf_sametype_rec(a, b, 0);
}

/* ------------------------------------------------------------------ */
/* Spelling a type as C would. */

typedef struct TmfName {
    char *buf;
    size_t sz, len;
} TmfName;

static void tmn_puts(TmfName *n, const char *s) {
    while (*s != '\0') {
        if (n->len + 1 < n->sz) {
            n->buf[n->len] = *s;
        }
        n->len++;
        s++;
    }
    if (n->sz > 0) {
        n->buf[n->len < n->sz ? n->len : n->sz - 1] = '\0';
    }
}

static void tmn_putnum(TmfName *n, size_t x) {
    char tmp[32];
    size_t i = sizeof tmp;
    tmp[--i] = '\0';
    if (x == 0) {
        tmp[--i] = '0';
    }
    while (x > 0) {
        tmp[--i] = (char)('0' + (x % 10));
        x /= 10;
    }
    tmn_puts(n, tmp + i);
}

static void tmf_name_params(TmfName *n, const CType *t) {
    int i;
    tmn_puts(n, "(");
    if (t->nfields == 0 && !t->isvararg) {
        tmn_puts(n, "void");
    }
    for (i = 0; i < t->nfields; i++) {
        const CType *pt = t->fields[i].type;
        if (i > 0) {
            tmn_puts(n, ", ");
        }
        {
            char tmp[160];
            tmf_typename(tmp, sizeof tmp,
                         pt->kind == CT_ARRAY ? pt->elem : pt);
            tmn_puts(n, tmp);
            if (pt->kind == CT_ARRAY) {
                tmn_puts(n, "[]");
            }
        }
    }
    if (t->isvararg) {
        tmn_puts(n, (t->nfields > 0) ? ", ..." : "...");
    }
    tmn_puts(n, ")");
}

size_t tmf_typename(char *buf, size_t sz, const CType *t) {
    TmfName n;
    n.buf = buf;
    n.sz = sz;
    n.len = 0;
    if (sz > 0) {
        buf[0] = '\0';
    }
    if (t == NULL) {
        tmn_puts(&n, "?");
        return n.len;
    }
    if (t->isconst && t->kind != CT_PTR) {
        tmn_puts(&n, "const ");
    }
    switch (t->kind) {
    case CT_VOID:
        tmn_puts(&n, "void");
        break;
    case CT_BOOL:
        tmn_puts(&n, "bool");
        break;
    case CT_INT:
        if (t->size == 1) {
            tmn_puts(&n, t->isunsigned == (CHAR_MIN == 0) ? "char"
                     : t->isunsigned ? "unsigned char" : "signed char");
        }
        else if (t->size == 2) {
            tmn_puts(&n, t->isunsigned ? "unsigned short" : "short");
        }
        else if (t->size == 4) {
            tmn_puts(&n, t->isunsigned ? "unsigned int" : "int");
        }
        else {
            tmn_puts(&n, t->isunsigned ? "unsigned long" : "long");
        }
        break;
    case CT_FLOAT:
        tmn_puts(&n, t->size == 4 ? "float" :
                 (t->size == 8 ? "double" : "long double"));
        break;
    case CT_ENUM:
        tmn_puts(&n, "enum ");
        tmn_puts(&n, t->name != NULL ? t->name : "(anonymous)");
        break;
    case CT_STRUCT:
        tmn_puts(&n, "struct ");
        tmn_puts(&n, t->name != NULL ? t->name : "(anonymous)");
        break;
    case CT_UNION:
        tmn_puts(&n, "union ");
        tmn_puts(&n, t->name != NULL ? t->name : "(anonymous)");
        break;
    case CT_PTR:
        if (t->elem != NULL && t->elem->kind == CT_FUNC) {
            char tmp[160];
            tmf_typename(tmp, sizeof tmp, t->elem->elem);
            tmn_puts(&n, tmp);
            tmn_puts(&n, " (*)");
            tmf_name_params(&n, t->elem);
        }
        else {
            char tmp[160];
            tmf_typename(tmp, sizeof tmp, t->elem);
            tmn_puts(&n, tmp);
            tmn_puts(&n, " *");
        }
        break;
    case CT_ARRAY: {
        char tmp[160];
        tmf_typename(tmp, sizeof tmp, t->elem);
        tmn_puts(&n, tmp);
        tmn_puts(&n, "[");
        if (!t->isvla) {
            tmn_putnum(&n, t->count);
        }
        tmn_puts(&n, "]");
        break;
    }
    case CT_FUNC: {
        char tmp[160];
        tmf_typename(tmp, sizeof tmp, t->elem);
        tmn_puts(&n, tmp);
        tmn_puts(&n, " ");
        tmf_name_params(&n, t);
        break;
    }
    default:
        tmn_puts(&n, "?");
        break;
    }
    if (t->isconst && t->kind == CT_PTR) {
        tmn_puts(&n, " const");
    }
    return n.len;
}

/* ------------------------------------------------------------------ */
/* Layout: x86-64 System V, which ARM64 Linux shares for the types
** supported here. Sizes are checked before multiplying. */

static int tmf_toobig(char *err, size_t errsz, const CType *t) {
    char tmp[160];
    tmf_typename(tmp, sizeof tmp, t);
    snprintf(err, errsz, "size of '%s' is too large", tmp);
    return -1;
}

static int tmf_layout_rec(CType *t, int packed, size_t alignmin,
                          char *err, size_t errsz, int depth) {
    int i;
    size_t off = 0, maxalign = 1, maxsize = 0;
    if (t == NULL || depth > 100) {
        snprintf(err, errsz, "type is nested too deep");
        return -1;
    }
    if (t->orig != NULL) {
        /* Lay out the original, then mirror it into this copy, which
        ** was made while the original may have been incomplete. */
        CType *o = t->orig;
        int r = tmf_layout_rec(o, packed, alignmin, err, errsz,
                               depth + 1);
        if (r == 0) {
            t->fields = o->fields;
            t->nfields = o->nfields;
            t->size = o->size;
            t->align = o->align;
            t->complete = o->complete;
        }
        return r;
    }
    switch (t->kind) {
    case CT_PTR:
        t->size = sizeof(void *);
        t->align = sizeof(void *);
        t->complete = 1;
        return 0;
    case CT_ARRAY:
        if (t->complete || t->isvla) {
            return 0;
        }
        if (t->elem != NULL && !t->elem->complete &&
            tmf_layout_rec(t->elem, packed, 0, err, errsz,
                           depth + 1) < 0) {
            return -1;
        }
        if (t->elem == NULL || !t->elem->complete) {
            char tmp[160];
            tmf_typename(tmp, sizeof tmp, t->elem);
            snprintf(err, errsz, "element type '%s' is incomplete", tmp);
            return -1;
        }
        if (t->elem->size > 0 && t->count > (TMF_MAXSIZE - 1) / t->elem->size) {
            return tmf_toobig(err, errsz, t);
        }
        t->size = t->count * t->elem->size;
        t->align = t->elem->align > 0 ? t->elem->align : 1;
        t->complete = 1;
        return 0;
    case CT_STRUCT:
    case CT_UNION:
        if (t->complete) {
            return 0;
        }
        if (t->fields == NULL) {
            return 0;        /* a forward declaration stays incomplete */
        }
        for (i = 0; i < t->nfields; i++) {
            CType *ft = t->fields[i].type;
            size_t fa;
            if (ft == NULL || !ft->complete) {
                if (ft != NULL && tmf_layout_rec(ft, packed, 0, err,
                                                 errsz, depth + 1) == 0 &&
                    ft->complete) {
                    /* Layered types completed by the recursive call. */
                }
                else if (t->kind == CT_STRUCT && i == t->nfields - 1 &&
                         ft != NULL && ft->kind == CT_ARRAY &&
                         ft->isvla && !ft->isqmark && ft->elem != NULL &&
                         ft->elem->complete) {
                    /* A flexible array member: it adds alignment but
                    ** no size, and the type stays incomplete. */
                    fa = packed ? 1 : ft->elem->align;
                    if (fa == 0) {
                        fa = 1;
                    }
                    if (fa > maxalign) {
                        maxalign = fa;
                    }
                    off = tmf_alignup(off, fa);
                    t->fields[i].offset = off;
                    continue;
                }
                else {
                    char tmp[160];
                    tmf_typename(tmp, sizeof tmp, ft);
                    snprintf(err, errsz, "member type '%s' is incomplete",
                             tmp);
                    return -1;
                }
            }
            fa = packed ? 1 : (ft->align > 0 ? ft->align : 1);
            if (fa > maxalign) {
                maxalign = fa;
            }
            if (t->kind == CT_STRUCT) {
                off = tmf_alignup(off, fa);
                if (ft->size > (TMF_MAXSIZE - 1) - off) {
                    return tmf_toobig(err, errsz, t);
                }
                t->fields[i].offset = off;
                off += ft->size;
            }
            else {
                t->fields[i].offset = 0;
                if (ft->size > maxsize) {
                    maxsize = ft->size;
                }
            }
        }
        if (packed) {
            maxalign = 1;
        }
        if (alignmin > maxalign) {
            maxalign = alignmin;
        }
        t->align = maxalign;
        t->size = tmf_alignup(t->kind == CT_STRUCT ? off : maxsize,
                              maxalign);
        if (t->size >= TMF_MAXSIZE) {
            return tmf_toobig(err, errsz, t);
        }
        t->complete = 1;
        return 0;
    default:                 /* scalars, enums, void, functions */
        return 0;
    }
}

int tmf_layout(CType *t, int packed, size_t alignmin,
               char *err, size_t errsz) {
    return tmf_layout_rec(t, packed, alignmin, err, errsz, 0);
}

static const CType *tmf_field_rec(const CType *t, const char *name,
                                  size_t base, size_t *offset, int depth) {
    int i;
    t = tmf_base(t);
    if (t == NULL || depth > 100 ||
        (t->kind != CT_STRUCT && t->kind != CT_UNION) ||
        t->fields == NULL) {
        return NULL;
    }
    for (i = 0; i < t->nfields; i++) {
        const CField *f = &t->fields[i];
        if (f->name != NULL && strcmp(f->name, name) == 0) {
            *offset = base + f->offset;
            return f->type;
        }
        if (f->name == NULL && f->type != NULL &&
            (f->type->kind == CT_STRUCT || f->type->kind == CT_UNION)) {
            const CType *r = tmf_field_rec(f->type, name,
                                           base + f->offset, offset,
                                           depth + 1);
            if (r != NULL) {
                return r;
            }
        }
    }
    return NULL;
}

const CType *tmf_field(const CType *t, const char *name, size_t *offset) {
    return tmf_field_rec(t, name, 0, offset, 0);
}
