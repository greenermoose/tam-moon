/* The JIT's state, code memory and Lua library. */

#include "jit/tmj.h"

#include <stdlib.h>
#include <string.h>

#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

#if TMJ_ENABLED

#include <sys/mman.h>

#include "jit/tmj_int.h"

#define ARENA_SIZE ((size_t)256 << 10)
#define PERM_ARENA_SIZE ((size_t)4 << 10)

/* Function code and permanent code never share an arena: an arena whose
 * functions are all gone is reused from the start, which permanent code
 * would prevent, and permanent arenas are never reused. */
static uint8_t *arena_alloc(TmjState *J, size_t size, int perm,
                            TmjArena **arena) {
    TmjArena *a;
    size_t need = (size + 63) & ~(size_t)63;
    size_t minsize = perm ? PERM_ARENA_SIZE : ARENA_SIZE;

    for (a = J->arenas; a != NULL; a = a->next) {
        if (a->perm != perm) {
            continue;
        }
        if (!perm && a->live == 0) {
            a->used = 0;
        }
        if (a->size - a->used >= need) {
            break;
        }
    }
    if (a == NULL) {
        size_t bytes = need > minsize ? (need + 4095) & ~(size_t)4095
                                      : minsize;
        void *m;

        if (J->mcode + bytes > TMJ_MAXMCODE) {
            return NULL;
        }
        a = malloc(sizeof *a);
        if (a == NULL) {
            return NULL;
        }
        m = mmap(NULL, bytes, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (m == MAP_FAILED) {
            free(a);
            return NULL;
        }
        a->base = m;
        a->size = bytes;
        a->used = 0;
        a->live = 0;
        a->perm = perm;
        a->next = J->arenas;
        J->arenas = a;
        J->mcode += bytes;
    } else if (mprotect(a->base, a->size, PROT_READ | PROT_WRITE) != 0) {
        return NULL;
    }
    *arena = a;
    a->used += need;
    a->live++;
    return a->base + (a->used - need);
}

uint8_t *tmj_malloc(TmjState *J, size_t size, TmjArena **arena) {
    return arena_alloc(J, size, 0, arena);
}

uint8_t *tmj_mallocperm(TmjState *J, size_t size, TmjArena **arena) {
    return arena_alloc(J, size, 1, arena);
}

int tmj_mcommit(TmjArena *arena) {
    return mprotect(arena->base, arena->size, PROT_READ | PROT_EXEC);
}

void tmj_mfree(TmjArena *arena) {
    arena->live--;
}

int tmj_init(global_State *g) {
    TmjState *J = calloc(1, sizeof *J);

    g->jit = NULL;
    if (J == NULL) {
        return 0;
    }
    J->mode = tmj_buildstubs(J) == 0 ? TMJ_MODE_ON : TMJ_MODE_OFF;
    g->jit = J;
    return 1;
}

void tmj_close(global_State *g) {
    TmjState *J = g->jit;

    if (J == NULL) {
        return;
    }
    while (J->arenas != NULL) {
        TmjArena *a = J->arenas;
        J->arenas = a->next;
        munmap(a->base, a->size);
        free(a);
    }
    free(J);
    g->jit = NULL;
}

void tmj_freeproto(global_State *g, Proto *p) {
    (void)g;
    if (p->jit != NULL) {
        int i, j;
        for (i = 0; i < p->jit->nloops; i++) {
            for (j = 0; j < 3; j++) {
                TmjArena *a = tmj_loops(p->jit)[i].arena[j];
                if (a != NULL) {
                    tmj_mfree(a);
                }
            }
        }
        tmj_mfree(p->jit->arena);
        free(p->jit->cells);
        free(p->jit);
        p->jit = NULL;
    }
}

int tmj_hotcount(const global_State *g) {
    return g->jit->mode == TMJ_MODE_ALWAYS ? 1 : TMJ_HOT;
}

void tmj_hot(lua_State *L, Proto *p) {
    TmjState *J = G(L)->jit;

    if (J->mode == TMJ_MODE_OFF) {
        p->hot = TMJ_HOT;   /* it may be turned on again */
        return;
    }
    if (p->jit != NULL) {
        return;
    }
    if (p->sizecode <= TMJ_MAXCODE && tmj_compile(L, J, p) == 0) {
        J->compiled++;
    } else {
        J->failed++;
    }
}

int tmj_enter(lua_State *L, CallInfo *ci, const void *addr) {
    return G(L)->jit->enter(L, ci, addr);
}

void tmj_setmode(lua_State *L, int mode) {
    TmjState *J = G(L)->jit;

    if (J->enter != NULL) {
        J->mode = mode;
    }
}

static int jit_on(lua_State *L) {
    tmj_setmode(L, TMJ_MODE_ON);
    return 0;
}

static int jit_off(lua_State *L) {
    tmj_setmode(L, TMJ_MODE_OFF);
    return 0;
}

static int jit_status(lua_State *L) {
    const TmjState *J = G(L)->jit;

    lua_pushboolean(L, J->mode != TMJ_MODE_OFF);
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, (lua_Integer)J->compiled);
    lua_setfield(L, -2, "compiled");
    lua_pushinteger(L, (lua_Integer)J->failed);
    lua_setfield(L, -2, "failed");
    lua_pushinteger(L, (lua_Integer)J->loops);
    lua_setfield(L, -2, "loops");
    lua_pushinteger(L, (lua_Integer)J->mcode);
    lua_setfield(L, -2, "mcode");
    return 2;
}

static lua_CFunction libfunction(lua_State *L, const char *lib,
                                 const char *name) {
    lua_CFunction f = NULL;

    if (lua_getglobal(L, lib) == LUA_TTABLE) {
        lua_getfield(L, -1, name);
        f = lua_tocfunction(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    return f;
}

/* Find the iterator functions that pairs and ipairs return. */
static void find_functions(lua_State *L) {
    TmjState *J = G(L)->jit;

    if (lua_getglobal(L, "next") == LUA_TFUNCTION) {
        J->next = lua_tocfunction(L, -1);
    }
    lua_pop(L, 1);
    if (lua_getglobal(L, "ipairs") == LUA_TFUNCTION) {
        lua_newtable(L);
        lua_call(L, 1, 1);
        J->ipairs_iter = lua_tocfunction(L, -1);
    }
    lua_pop(L, 1);
    J->byte = libfunction(L, "string", "byte");
    J->floor = libfunction(L, "math", "floor");
}

#else

void tmj_setmode(lua_State *L, int mode) {
    (void)L;
    (void)mode;
}

static int jit_on(lua_State *L) {
    (void)L;
    return 0;
}

static int jit_off(lua_State *L) {
    (void)L;
    return 0;
}

static int jit_status(lua_State *L) {
    lua_pushboolean(L, 0);
    lua_newtable(L);
    return 2;
}

static void find_functions(lua_State *L) {
    (void)L;
}

#endif

static const luaL_Reg jitlib[] = {
    {"on", jit_on},
    {"off", jit_off},
    {"status", jit_status},
    {NULL, NULL}
};

LUAMOD_API int tmj_openlib(lua_State *L) {
    find_functions(L);
    luaL_newlib(L, jitlib);
    lua_pushliteral(L, "tam-moon " TAM_MOON_VERSION);
    lua_setfield(L, -2, "version");
    return 1;
}
