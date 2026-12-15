/*
** The ffi table. This step provides declarations and questions
** about types; values and calls arrive in steps 3 and 4.
*/

#include <stdint.h>
#include <string.h>

#include "ffi/ctype.h"
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

static int tmf_sizeof(lua_State *L) {
    const CType *t = tmf_parsetype(L, luaL_checkstring(L, 1));
    /* LuaJIT accepts an element count but does not multiply by it. */
    if (!lua_isnone(L, 2)) {
        (void)luaL_checkinteger(L, 2);
    }
    if (!t->complete) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)t->size);
    return 1;
}

static int tmf_alignof(lua_State *L) {
    const CType *t = tmf_parsetype(L, luaL_checkstring(L, 1));
    lua_pushinteger(L, (lua_Integer)(t->align > 0 ? t->align : 1));
    return 1;
}

static int tmf_offsetof(lua_State *L) {
    const CType *t = tmf_parsetype(L, luaL_checkstring(L, 1));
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

static const luaL_Reg tmf_lib[] = {
    {"cdef", tmf_cdef},
    {"sizeof", tmf_sizeof},
    {"alignof", tmf_alignof},
    {"offsetof", tmf_offsetof},
    {"abi", tmf_abi},
    {NULL, NULL}
};

int tmf_openffi(lua_State *L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "tmf.ffi");
    if (!lua_isnil(L, -1)) {
        return 1;
    }
    lua_pop(L, 1);
    (void)tmf_state(L);
    luaL_newlib(L, tmf_lib);
    lua_pushstring(L, "Linux");
    lua_setfield(L, -2, "os");
    lua_pushstring(L, "x64");
    lua_setfield(L, -2, "arch");
    lua_pushvalue(L, -1);
    lua_setfield(L, LUA_REGISTRYINDEX, "tmf.ffi");
    return 1;
}
