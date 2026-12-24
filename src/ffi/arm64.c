/* Entering and leaving C functions by hand on ARM64. call.h has the contract. */

#include <stddef.h>

#include "ffi/call.h"

#if defined(__aarch64__) && defined(__linux__)

/* The assembly below uses these offsets. */
_Static_assert(offsetof(TmfCall, fpr) == 64, "TmfCall.fpr");
_Static_assert(offsetof(TmfCall, stack) == 128, "TmfCall.stack");
_Static_assert(offsetof(TmfCall, fn) == 136, "TmfCall.fn");
_Static_assert(offsetof(TmfCall, nstack) == 144, "TmfCall.nstack");
_Static_assert(offsetof(TmfCall, rint) == 152, "TmfCall.rint");
_Static_assert(offsetof(TmfCall, rfloat) == 160, "TmfCall.rfloat");
_Static_assert(offsetof(TmfCallbackFrame, fpr) == 64, "Frame.fpr");
_Static_assert(offsetof(TmfCallbackFrame, stack) == 128, "Frame.stack");
_Static_assert(offsetof(TmfCallbackFrame, rint) == 136, "Frame.rint");
_Static_assert(offsetof(TmfCallbackFrame, rfloat) == 144, "Frame.rfloat");
_Static_assert(sizeof(TmfCallbackFrame) == 160, "Frame");
_Static_assert(TMF_NCALLBACKS == 32, "the .rept count below");

/* "bti c" and "bti jc" are landing pads for indirect branches, as endbr64 is
 * on x86-64. Processors without the feature take them as no-ops. The hint
 * numbers are the same instructions, for assemblers that lack the names. */
__asm__(
    ".text\n"
    ".p2align 4\n"
    ".globl tmf_call\n"
    ".hidden tmf_call\n"
    ".type tmf_call, %function\n"
    "tmf_call:\n"
    "  .cfi_startproc\n"
    "  hint #34\n"                      /* bti c */
    "  stp x29, x30, [sp, #-32]!\n"
    "  .cfi_def_cfa_offset 32\n"
    "  .cfi_offset x29, -32\n"
    "  .cfi_offset x30, -24\n"
    "  mov x29, sp\n"
    "  .cfi_def_cfa_register x29\n"
    "  str x19, [sp, #16]\n"
    "  .cfi_offset x19, -16\n"
    "  mov x19, x0\n"
    "  ldr w9, [x19, #144]\n"           /* copy the stack arguments */
    "  add x10, x9, #1\n"
    "  and x10, x10, #~1\n"             /* the stack stays 16-byte aligned */
    "  sub sp, sp, x10, lsl #3\n"
    "  ldr x11, [x19, #128]\n"
    "1:\n"
    "  cbz x9, 2f\n"
    "  sub x9, x9, #1\n"
    "  ldr x12, [x11, x9, lsl #3]\n"
    "  str x12, [sp, x9, lsl #3]\n"
    "  b 1b\n"
    "2:\n"
    "  ldp d0, d1, [x19, #64]\n"
    "  ldp d2, d3, [x19, #80]\n"
    "  ldp d4, d5, [x19, #96]\n"
    "  ldp d6, d7, [x19, #112]\n"
    "  ldr x16, [x19, #136]\n"
    "  ldp x0, x1, [x19, #0]\n"
    "  ldp x2, x3, [x19, #16]\n"
    "  ldp x4, x5, [x19, #32]\n"
    "  ldp x6, x7, [x19, #48]\n"
    "  blr x16\n"
    "  str x0, [x19, #152]\n"
    "  str d0, [x19, #160]\n"
    "  mov sp, x29\n"
    "  .cfi_def_cfa_register sp\n"
    "  ldr x19, [sp, #16]\n"
    "  .cfi_restore x19\n"
    "  ldp x29, x30, [sp], #32\n"
    "  .cfi_restore x29\n"
    "  .cfi_restore x30\n"
    "  .cfi_def_cfa_offset 0\n"
    "  ret\n"
    "  .cfi_endproc\n"
    ".size tmf_call, .-tmf_call\n"

    /* One 16-byte stub per slot: load its number and join the rest. */
    ".p2align 4\n"
    "tmf_stubs:\n"
    ".set slot, 0\n"
    ".rept 32\n"
    "  .p2align 4\n"
    "  hint #34\n"
    "  mov w16, #slot\n"
    "  b tmf_stubcommon\n"
    "  .set slot, slot + 1\n"
    ".endr\n"
    ".p2align 4\n"
    "tmf_stubcommon:\n"
    "  .cfi_startproc\n"
    "  stp x29, x30, [sp, #-176]!\n"
    "  .cfi_def_cfa_offset 176\n"
    "  .cfi_offset x29, -176\n"
    "  .cfi_offset x30, -168\n"
    "  mov x29, sp\n"
    "  stp x0, x1, [sp, #16]\n"
    "  stp x2, x3, [sp, #32]\n"
    "  stp x4, x5, [sp, #48]\n"
    "  stp x6, x7, [sp, #64]\n"
    "  stp d0, d1, [sp, #80]\n"
    "  stp d2, d3, [sp, #96]\n"
    "  stp d4, d5, [sp, #112]\n"
    "  stp d6, d7, [sp, #128]\n"
    "  add x9, sp, #176\n"              /* the caller's stack arguments */
    "  stp x9, xzr, [sp, #144]\n"
    "  str xzr, [sp, #160]\n"
    "  mov w0, w16\n"
    "  add x1, sp, #16\n"
    "  bl tmf_callback\n"
    "  ldr x0, [sp, #152]\n"
    "  ldr d0, [sp, #160]\n"
    "  ldp x29, x30, [sp], #176\n"
    "  .cfi_restore x29\n"
    "  .cfi_restore x30\n"
    "  .cfi_def_cfa_offset 0\n"
    "  ret\n"
    "  .cfi_endproc\n");

extern const unsigned char tmf_stubs[];

void *tmf_callbackaddr(int slot) {
    return (void *)(uintptr_t)(tmf_stubs + 16 * slot);
}

#endif
