/* Entering and leaving C functions by hand. x64.h has the contract. */

#if defined(__x86_64__) && defined(__linux__)

#include <stddef.h>

#include "ffi/x64.h"

/* The assembly below uses these offsets. */
_Static_assert(offsetof(TmfCall, fpr) == 48, "TmfCall.fpr");
_Static_assert(offsetof(TmfCall, stack) == 112, "TmfCall.stack");
_Static_assert(offsetof(TmfCall, fn) == 120, "TmfCall.fn");
_Static_assert(offsetof(TmfCall, nstack) == 128, "TmfCall.nstack");
_Static_assert(offsetof(TmfCall, nfpr) == 132, "TmfCall.nfpr");
_Static_assert(offsetof(TmfCall, rax) == 136, "TmfCall.rax");
_Static_assert(offsetof(TmfCall, xmm0) == 152, "TmfCall.xmm0");
_Static_assert(offsetof(TmfCallbackFrame, stack) == 112, "Frame.stack");
_Static_assert(offsetof(TmfCallbackFrame, rax) == 120, "Frame.rax");
_Static_assert(offsetof(TmfCallbackFrame, xmm0) == 128, "Frame.xmm0");
_Static_assert(sizeof(TmfCallbackFrame) == 144, "Frame");
_Static_assert(TMF_NCALLBACKS == 32, "the .rept count below");

__asm__(
    ".text\n"
    ".p2align 4\n"
    ".globl tmf_call\n"
    ".hidden tmf_call\n"
    ".type tmf_call, @function\n"
    "tmf_call:\n"
    "  .cfi_startproc\n"
    "  endbr64\n"
    "  pushq %rbp\n"
    "  .cfi_def_cfa_offset 16\n"
    "  .cfi_offset %rbp, -16\n"
    "  movq %rsp, %rbp\n"
    "  .cfi_def_cfa_register %rbp\n"
    "  pushq %rbx\n"
    "  .cfi_offset %rbx, -24\n"
    "  pushq %rbx\n"                    /* keeps the stack aligned */
    "  movq %rdi, %rbx\n"
    "  movl 128(%rbx), %ecx\n"          /* copy the stack arguments */
    "  leaq 15(,%rcx,8), %rax\n"
    "  andq $-16, %rax\n"
    "  subq %rax, %rsp\n"
    "  movq 112(%rbx), %rsi\n"
    "  movq %rsp, %rdi\n"
    "  rep movsq\n"
    "  movsd 48(%rbx), %xmm0\n"
    "  movsd 56(%rbx), %xmm1\n"
    "  movsd 64(%rbx), %xmm2\n"
    "  movsd 72(%rbx), %xmm3\n"
    "  movsd 80(%rbx), %xmm4\n"
    "  movsd 88(%rbx), %xmm5\n"
    "  movsd 96(%rbx), %xmm6\n"
    "  movsd 104(%rbx), %xmm7\n"
    "  movl 132(%rbx), %eax\n"
    "  movq 0(%rbx), %rdi\n"
    "  movq 8(%rbx), %rsi\n"
    "  movq 16(%rbx), %rdx\n"
    "  movq 24(%rbx), %rcx\n"
    "  movq 32(%rbx), %r8\n"
    "  movq 40(%rbx), %r9\n"
    "  call *120(%rbx)\n"
    "  movq %rax, 136(%rbx)\n"
    "  movq %rdx, 144(%rbx)\n"
    "  movsd %xmm0, 152(%rbx)\n"
    "  movsd %xmm1, 160(%rbx)\n"
    "  leaq -16(%rbp), %rsp\n"
    "  popq %rbx\n"
    "  popq %rbx\n"
    "  popq %rbp\n"
    "  .cfi_def_cfa %rsp, 8\n"
    "  ret\n"
    "  .cfi_endproc\n"
    ".size tmf_call, .-tmf_call\n"

    /* One 16-byte stub per slot: push its number and join the rest. */
    ".p2align 4\n"
    "tmf_stubs:\n"
    ".set slot, 0\n"
    ".rept 32\n"
    "  .p2align 4\n"
    "  endbr64\n"
    "  pushq $slot\n"
    "  jmp tmf_stubcommon\n"
    "  .set slot, slot + 1\n"
    ".endr\n"
    ".p2align 4\n"
    "tmf_stubcommon:\n"
    "  .cfi_startproc\n"
    "  .cfi_def_cfa_offset 16\n"
    "  subq $144, %rsp\n"
    "  .cfi_def_cfa_offset 160\n"
    "  movq %rdi, 0(%rsp)\n"
    "  movq %rsi, 8(%rsp)\n"
    "  movq %rdx, 16(%rsp)\n"
    "  movq %rcx, 24(%rsp)\n"
    "  movq %r8, 32(%rsp)\n"
    "  movq %r9, 40(%rsp)\n"
    "  movsd %xmm0, 48(%rsp)\n"
    "  movsd %xmm1, 56(%rsp)\n"
    "  movsd %xmm2, 64(%rsp)\n"
    "  movsd %xmm3, 72(%rsp)\n"
    "  movsd %xmm4, 80(%rsp)\n"
    "  movsd %xmm5, 88(%rsp)\n"
    "  movsd %xmm6, 96(%rsp)\n"
    "  movsd %xmm7, 104(%rsp)\n"
    "  leaq 160(%rsp), %rax\n"          /* past the slot and the return */
    "  movq %rax, 112(%rsp)\n"
    "  movq $0, 120(%rsp)\n"
    "  movq $0, 128(%rsp)\n"
    "  movl 144(%rsp), %edi\n"
    "  movq %rsp, %rsi\n"
    "  call tmf_callback\n"
    "  movq 120(%rsp), %rax\n"
    "  movsd 128(%rsp), %xmm0\n"
    "  addq $152, %rsp\n"
    "  .cfi_def_cfa_offset 8\n"
    "  ret\n"
    "  .cfi_endproc\n");

extern const unsigned char tmf_stubs[];

void *tmf_callbackaddr(int slot) {
    return (void *)(uintptr_t)(tmf_stubs + 16 * slot);
}

#endif
