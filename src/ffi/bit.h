#ifndef TMF_BIT_H
#define TMF_BIT_H

#include <stdint.h>
#include <string.h>

#include "lua.h"

int tmf_tobit(lua_State *L);
int tmf_band(lua_State *L);
int tmf_bor(lua_State *L);
int tmf_bxor(lua_State *L);
int tmf_bnot(lua_State *L);
int tmf_lshift(lua_State *L);
int tmf_rshift(lua_State *L);
int tmf_ror(lua_State *L);

static inline lua_Integer tmf_signed32(uint32_t x) {
    int32_t s;
    memcpy(&s, &x, sizeof s);
    return (lua_Integer)s;
}

/* Mask the complementary count so zero rotates never shift by 32. */
static inline uint32_t tmf_ror32(uint32_t x, unsigned int n) {
    return (x >> n) | (x << ((0u - n) & 31u));
}

#endif
