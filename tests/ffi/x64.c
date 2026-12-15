/* Checks src/ffi/x64.c alone: every place an argument can go, in calls
 * and in callbacks. Prints one line; exits nonzero on a mistake. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ffi/x64.h"

#define CHECK(c) \
    do { \
        if (!(c)) { \
            printf("x64.c:%d: failed: %s\n", __LINE__, #c); \
            exit(1); \
        } \
    } while (0)

static uint64_t bits(double d) {
    uint64_t v;
    memcpy(&v, &d, 8);
    return v;
}

static double number(uint64_t v) {
    double d;
    memcpy(&d, &v, 8);
    return d;
}

static uint64_t fbits(float f) {
    uint64_t v = 0;
    memcpy(&v, &f, 4);
    return v;
}

/* Eight integers, then ten doubles, in mixed order; some on the stack. */
static double many(long a, double b, int c, double d, short e, double f,
                   char g, double h, long i, double j, long k, double l,
                   long m, double n, long o, double p, double q, float r) {
    char local[16] __attribute__((aligned(16)));
    CHECK((uintptr_t)local % 16 == 0);
    return a + 2 * c + 3 * e + 4 * g + 5 * i + 6 * k + 7 * m + 8 * o +
           b + 10 * d + 100 * f + 1e3 * h + 1e4 * j + 1e5 * l + 1e6 * n +
           1e7 * p + 1e8 * q + 1e9 * r;
}

static float half(float x) { return x / 2; }
static int negative(int x) { return -x; }

static int lastslot;

void tmf_callback(int slot, TmfCallbackFrame *f) {
    char local[16] __attribute__((aligned(16)));
    CHECK((uintptr_t)local % 16 == 0);
    lastslot = slot;
    if (slot == 31) {       /* seven integers and nine doubles */
        double s = (double)f->gpr[0] + (double)f->gpr[5] +
                   10 * (double)f->stack[0] + number(f->fpr[0]) +
                   number(f->fpr[7]) + 100 * number(f->stack[1]);
        f->xmm0 = bits(s);
    } else {                /* a comparison for qsort */
        int a = *(const int *)f->gpr[0], b = *(const int *)f->gpr[1];
        f->rax = (uint64_t)(int64_t)((a > b) - (a < b));
    }
}

int main(void) {
    TmfCall c;
    uint64_t stack[8];
    char text[80];
    int i;

    memset(&c, 0, sizeof c);
    for (i = 0; i < 6; i++) {
        c.gpr[i] = (uint64_t)(i + 1);
    }
    c.gpr[2] = (uint64_t)(int64_t)-3;
    for (i = 0; i < 8; i++) {
        c.fpr[i] = bits(i + 1);
    }
    stack[0] = 7;
    stack[1] = 8;
    stack[2] = bits(9);
    stack[3] = fbits(10);
    c.stack = stack;
    c.nstack = 4;
    c.nfpr = 8;
    c.fn = (void *)(uintptr_t)many;
    tmf_call(&c);
    CHECK(number(c.xmm0) ==
          many(1, 1, 2, 2, -3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 10));

    c.fn = (void *)(uintptr_t)half;     /* an odd number of stack words */
    c.fpr[0] = fbits(5);
    c.nstack = 1;
    tmf_call(&c);
    CHECK((uint32_t)c.xmm0 == (uint32_t)fbits(2.5f));

    c.fn = (void *)(uintptr_t)negative;
    c.gpr[0] = 5;
    c.nstack = 0;
    tmf_call(&c);
    CHECK((int)c.rax == -5);

    c.fn = (void *)(uintptr_t)snprintf;     /* variadic */
    c.gpr[0] = (uint64_t)(uintptr_t)text;
    c.gpr[1] = sizeof text;
    c.gpr[2] = (uint64_t)(uintptr_t)"%d %.2f %s %d %d";
    c.gpr[3] = 42;
    c.gpr[4] = (uint64_t)(uintptr_t)"str";
    c.gpr[5] = 6;
    stack[0] = 7;
    c.fpr[0] = bits(1.5);
    c.nfpr = 1;
    c.nstack = 1;
    tmf_call(&c);
    CHECK(strcmp(text, "42 1.50 str 6 7") == 0);
    CHECK((int)c.rax == 15);

    {
        int v[] = {5, -1, 3, 9, 0, 2};
        int (*cmp)(const void *, const void *);
        void *p = tmf_callbackaddr(3);
        memcpy(&cmp, &p, sizeof cmp);
        qsort(v, 6, sizeof v[0], cmp);
        CHECK(lastslot == 3);
        for (i = 1; i < 6; i++) {
            CHECK(v[i - 1] < v[i]);
        }
    }
    {
        double (*fn)(long, long, long, long, long, long, long, double,
                     double, double, double, double, double, double, double,
                     double);
        void *p = tmf_callbackaddr(31);
        memcpy(&fn, &p, sizeof fn);
        CHECK(fn(1, 2, 3, 4, 5, 6, 7, .5, 2, 3, 4, 5, 6, 7, 8, 9) ==
              1 + 6 + 70 + .5 + 8 + 900);
        CHECK(lastslot == 31);
    }
    printf("ffi/x64: OK\n");
    return 0;
}
