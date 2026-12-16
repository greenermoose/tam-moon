/* Native Lua 5.5 C module fixture for stock-Lua compatibility tests. */

#include <lua.h>
#include <lauxlib.h>

#define BOX_MT "tam_moon.compat.box"

typedef struct {
    lua_Integer id;
    int closed;
} Box;

static int nm_add(lua_State *L) {
    lua_Integer a = luaL_checkinteger(L, 1);
    lua_Integer b = luaL_checkinteger(L, 2);
    lua_pushinteger(L, a + b);
    return 1;
}

static int nm_counter_step(lua_State *L) {
    lua_Integer step = luaL_optinteger(L, 1, 1);
    lua_Integer cur = lua_tointeger(L, lua_upvalueindex(1));
    cur += step;
    lua_pushinteger(L, cur);
    lua_replace(L, lua_upvalueindex(1));
    lua_pushinteger(L, cur);
    return 1;
}

static int nm_make_counter(lua_State *L) {
    lua_Integer start = luaL_optinteger(L, 1, 0);
    lua_pushinteger(L, start);
    lua_pushcclosure(L, nm_counter_step, 1);
    return 1;
}

static int nm_call_lua(lua_State *L) {
    luaL_checktype(L, 1, LUA_TFUNCTION);
    lua_settop(L, 2);
    lua_call(L, 1, 1);
    return 1;
}

static int nm_fail(lua_State *L) {
    const char *msg = luaL_optstring(L, 1, "native boom");
    return luaL_error(L, "%s", msg);
}

static void box_record(lua_State *L, int idx, const char *event) {
    Box *b = (Box *)luaL_checkudata(L, idx, BOX_MT);
    if (lua_getiuservalue(L, idx, 1) == LUA_TTABLE) {
        lua_Integer len = (lua_Integer)lua_rawlen(L, -1);
        lua_pushfstring(L, "%s:%I", event, (LUAI_UACINT)b->id);
        lua_rawseti(L, -2, len + 1);
    }
    lua_pop(L, 1);
}

static int box_get(lua_State *L) {
    Box *b = (Box *)luaL_checkudata(L, 1, BOX_MT);
    lua_pushinteger(L, b->id);
    return 1;
}

static int box_close(lua_State *L) {
    Box *b = (Box *)luaL_checkudata(L, 1, BOX_MT);
    if (!b->closed) {
        b->closed = 1;
        box_record(L, 1, "close");
    }
    return 0;
}

static int box_gc(lua_State *L) {
    box_record(L, 1, "gc");
    return 0;
}

static int nm_new_box(lua_State *L) {
    lua_Integer id = luaL_checkinteger(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    Box *b = (Box *)lua_newuserdatauv(L, sizeof(Box), 1);
    b->id = id;
    b->closed = 0;
    lua_pushvalue(L, 2);
    lua_setiuservalue(L, -2, 1);
    luaL_setmetatable(L, BOX_MT);
    return 1;
}

static const luaL_Reg box_methods[] = {
    {"get", box_get},
    {NULL, NULL}
};

static const luaL_Reg mod_funcs[] = {
    {"add", nm_add},
    {"make_counter", nm_make_counter},
    {"call_lua", nm_call_lua},
    {"fail", nm_fail},
    {"new_box", nm_new_box},
    {NULL, NULL}
};

int luaopen_native_mod(lua_State *L) {
    if (luaL_newmetatable(L, BOX_MT)) {
        luaL_newlib(L, box_methods);
        lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, box_close);
        lua_setfield(L, -2, "__close");
        lua_pushcfunction(L, box_gc);
        lua_setfield(L, -2, "__gc");
    }
    lua_pop(L, 1);
    luaL_newlib(L, mod_funcs);
    return 1;
}
