#ifndef TMF_CALL_H
#define TMF_CALL_H

/*
 * Calling C functions, and being called by them, with arguments whose
 * number and types are only known at run time. x64.c implements this for
 * x86-64 and arm64.c for ARM64, both on Linux.
 *
 * Nothing here knows about Lua or C types. The caller sorts arguments into
 * registers and stack words. The rules are the same for both processors,
 * except for the number of integer registers, TMF_NGPR:
 *   - integers, pointers and bool: the next gpr, else a stack word
 *   - double and float: the next of fpr[0..7], else a stack word
 *   - stack words are in argument order, 8 bytes each
 * Integers narrower than 64 bits must be sign- or zero-extended first. A
 * float occupies the low 4 bytes of its fpr or stack word.
 */

#include <stdint.h>

#if defined(__aarch64__)
#define TMF_NGPR 8
#else
#define TMF_NGPR 6
#endif
#define TMF_NFPR 8

typedef struct TmfCall {
    uint64_t gpr[TMF_NGPR];
    uint64_t fpr[TMF_NFPR];        /* bit patterns */
    const uint64_t *stack;
    void *fn;
    uint32_t nstack;        /* words in stack */
    uint32_t nfpr;          /* fpr in use; variadic functions on x86-64 need it */
    uint64_t rint;          /* the result, for integers and pointers */
    uint64_t rfloat;        /* the result, for double and float */
} TmfCall;

void tmf_call(TmfCall *c);

/* What a C function passed to a callback. Arguments are found by the same
 * rules as above. Put the result in rint or rfloat. */
typedef struct TmfCallbackFrame {
    uint64_t gpr[TMF_NGPR];
    uint64_t fpr[TMF_NFPR];
    const uint64_t *stack;
    uint64_t rint;
    uint64_t rfloat;
    uint64_t unused;        /* keeps the stack aligned */
} TmfCallbackFrame;

#define TMF_NCALLBACKS 32

/* The C function pointer for callback slot 0..TMF_NCALLBACKS-1. Calling it
 * calls tmf_callback(slot, frame), which someone else must define. */
void *tmf_callbackaddr(int slot);
void tmf_callback(int slot, TmfCallbackFrame *frame);

#endif
