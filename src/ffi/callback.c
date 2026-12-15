/* Calls from C into Lua. Step 3 reaches this file only through     */
/* tmf_storefunction: storing a Lua function into a function pointer */
/* arrives with callbacks in step 5 of plans/P04-ffi.md. Until then  */
/* it is an error, and no callback address is handed out.             */

#include <stdlib.h>

#include "ffi/ctype.h"
#include "ffi/x64.h"
#include "lauxlib.h"

void tmf_storefunction(lua_State *L, const CType *t, void *addr, int idx) {
    (void)t;
    (void)addr;
    (void)idx;
    luaL_error(L, "callbacks are not supported yet");
}

void tmf_callback(int slot, TmfCallbackFrame *frame) {
    (void)slot;
    (void)frame;
    abort();
}
