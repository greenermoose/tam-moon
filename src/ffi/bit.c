/* The bit module: 32-bit integer operations, as in LuaJIT's BitOp. */

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

/*
** Every argument goes through tmf_tou32, so all functions convert numbers
** the same way. An integer is truncated to 32 bits. A float is rounded
** to the nearest integer, ties to even, then truncated; a float outside
** the 64-bit range is folded into 32 bits first, because llrint of it
** would overflow. A non-finite float gives 0, as in LuaJIT, and folding
** it would be undefined.
*/
static uint32_t tmf_tou32(lua_State *L, int idx) {
    double x;
    if (lua_isinteger(L, idx)) {
        return (uint32_t)lua_tointeger(L, idx);
    }
    x = luaL_checknumber(L, idx);
    if (!isfinite(x)) {
        return 0;
    }
    if (x >= 9223372036854775808.0 || x < -9223372036854775808.0) {
        x = fmod(x, 4294967296.0);
    }
    return (uint32_t)llrint(x);
}

static void tmf_push32(lua_State *L, uint32_t x) {
    int32_t s;
    memcpy(&s, &x, sizeof s);
    lua_pushinteger(L, (lua_Integer)s);
}

/* Shift and rotate counts use only the low 5 bits. */
static unsigned int tmf_shift(lua_State *L, int idx) {
    return (unsigned int)(tmf_tou32(L, idx) & 31u);
}

static int tmf_tobit(lua_State *L) {
    tmf_push32(L, tmf_tou32(L, 1));
    return 1;
}

static int tmf_band(lua_State *L) {
    uint32_t r = tmf_tou32(L, 1);
    int i;
    for (i = 2; i <= lua_gettop(L); i++) {
        r &= tmf_tou32(L, i);
    }
    tmf_push32(L, r);
    return 1;
}

static int tmf_bor(lua_State *L) {
    uint32_t r = tmf_tou32(L, 1);
    int i;
    for (i = 2; i <= lua_gettop(L); i++) {
        r |= tmf_tou32(L, i);
    }
    tmf_push32(L, r);
    return 1;
}

static int tmf_bxor(lua_State *L) {
    uint32_t r = tmf_tou32(L, 1);
    int i;
    for (i = 2; i <= lua_gettop(L); i++) {
        r ^= tmf_tou32(L, i);
    }
    tmf_push32(L, r);
    return 1;
}

static int tmf_bnot(lua_State *L) {
    tmf_push32(L, ~tmf_tou32(L, 1));
    return 1;
}

static int tmf_lshift(lua_State *L) {
    tmf_push32(L, tmf_tou32(L, 1) << tmf_shift(L, 2));
    return 1;
}

static int tmf_rshift(lua_State *L) {
    tmf_push32(L, tmf_tou32(L, 1) >> tmf_shift(L, 2));
    return 1;
}

static int tmf_arshift(lua_State *L) {
    uint32_t x = tmf_tou32(L, 1);
    unsigned int n = tmf_shift(L, 2);
    uint32_t r = x >> n;
    if ((x & 0x80000000u) != 0 && n != 0) {
        r |= 0xffffffffu << (32 - n);
    }
    tmf_push32(L, r);
    return 1;
}

static int tmf_rol(lua_State *L) {
    uint32_t x = tmf_tou32(L, 1);
    unsigned int n = tmf_shift(L, 2);
    uint32_t r = x;
    if (n != 0) {
        r = (x << n) | (x >> (32 - n));
    }
    tmf_push32(L, r);
    return 1;
}

static int tmf_ror(lua_State *L) {
    uint32_t x = tmf_tou32(L, 1);
    unsigned int n = tmf_shift(L, 2);
    uint32_t r = x;
    if (n != 0) {
        r = (x >> n) | (x << (32 - n));
    }
    tmf_push32(L, r);
    return 1;
}

static int tmf_bswap(lua_State *L) {
    uint32_t x = tmf_tou32(L, 1);
    uint32_t r = ((x & 0xffu) << 24) | ((x & 0xff00u) << 8) |
                 ((x & 0xff0000u) >> 8) | ((x & 0xff000000u) >> 24);
    tmf_push32(L, r);
    return 1;
}

/*
** The digit count follows the same conversion as other arguments, then
** only its sign and size up to 8 matter: negative means upper case.
*/
static int tmf_tohex(lua_State *L) {
    uint32_t x = tmf_tou32(L, 1);
    unsigned int digits = 8;
    const char *hexd = "0123456789abcdef";
    char buf[9];
    unsigned int i;
    if (!lua_isnone(L, 2)) {
        if (lua_isinteger(L, 2)) {
            lua_Integer n = lua_tointeger(L, 2);
            if (n < 0) {
                hexd = "0123456789ABCDEF";
                digits = (n < -8) ? 8 : (unsigned int)-n;
            }
            else {
                digits = (n > 8) ? 8 : (unsigned int)n;
            }
        }
        else {
            double d = luaL_checknumber(L, 2);
            if (isnan(d)) {
                digits = 0;
            }
            else if (d < 0) {
                hexd = "0123456789ABCDEF";
                digits = (d < -8.0) ? 8 : (unsigned int)llrint(-d);
            }
            else {
                digits = (d > 8.0) ? 8 : (unsigned int)llrint(d);
            }
        }
    }
    buf[digits] = '\0';
    for (i = digits; i > 0; i--) {
        buf[i - 1] = hexd[x & 15u];
        x >>= 4;
    }
    lua_pushstring(L, buf);
    return 1;
}

static const luaL_Reg bitlib[] = {
    {"tobit", tmf_tobit},
    {"band", tmf_band},
    {"bor", tmf_bor},
    {"bxor", tmf_bxor},
    {"bnot", tmf_bnot},
    {"lshift", tmf_lshift},
    {"rshift", tmf_rshift},
    {"arshift", tmf_arshift},
    {"rol", tmf_rol},
    {"ror", tmf_ror},
    {"bswap", tmf_bswap},
    {"tohex", tmf_tohex},
    {NULL, NULL}
};

int tmf_openbit(lua_State *L) {
    luaL_newlib(L, bitlib);
    return 1;
}
