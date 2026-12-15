/* Calls from C into Lua. Placeholder until callbacks exist (step 5 of
 * plans/P04-ffi.md): no callback address is handed out yet. */

#include <stdlib.h>

#include "ffi/x64.h"

void tmf_callback(int slot, TmfCallbackFrame *frame) {
    (void)slot;
    (void)frame;
    abort();
}
