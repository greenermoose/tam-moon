#ifndef TMF_X64_H
#define TMF_X64_H

/*
 * Calling C functions, and being called by them, with arguments whose
 * number and types are only known at run time. x86-64 System V only.
 *
 * Nothing here knows about Lua or C types. The caller sorts arguments into
 * registers and stack words by the rules of the ABI:
 *   - integers, pointers and bool: the next of gpr[0..5], else a stack word
 *   - double and float: the next of fpr[0..7], else a stack word
 *   - stack words are in argument order, 8 bytes each
 * Integers narrower than 64 bits must be sign- or zero-extended first. A
 * float occupies the low 4 bytes of its fpr or stack word.
 */

#include <stdint.h>

typedef struct TmfCall {
    uint64_t gpr[6];
    uint64_t fpr[8];        /* bit patterns */
    const uint64_t *stack;
    void *fn;
    uint32_t nstack;        /* words in stack */
    uint32_t nfpr;          /* fpr in use; variadic functions need it */
    uint64_t rax, rdx;      /* results: integers and pointers in rax */
    uint64_t xmm0, xmm1;    /* results: double and float in xmm0 */
} TmfCall;

void tmf_call(TmfCall *c);

/* What a C function passed to a callback. Arguments are found by the same
 * rules as above. Put the result in rax or xmm0. */
typedef struct TmfCallbackFrame {
    uint64_t gpr[6];
    uint64_t fpr[8];
    const uint64_t *stack;
    uint64_t rax;
    uint64_t xmm0;
    uint64_t unused;
} TmfCallbackFrame;

#define TMF_NCALLBACKS 32

/* The C function pointer for callback slot 0..TMF_NCALLBACKS-1. Calling it
 * calls tmf_callback(slot, frame), which someone else must define. */
void *tmf_callbackaddr(int slot);
void tmf_callback(int slot, TmfCallbackFrame *frame);

#endif
