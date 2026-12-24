/* Checks src/ffi/x64.c or arm64.c alone: every place an argument can go, in calls
 * and in callbacks. Prints one line; exits nonzero on a mistake. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ffi/call.h"

#define CHECK(c) \
    do { \
        if (!(c)) { \
            printf("call.c:%d: failed: %s\n", __LINE__, #c); \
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

/* Ten integers, then ten floats, in mixed order; some on the stack. */
static double many(long a, double b, int c, double d, short e, double f,
                   char g, double h, long i, double j, long k, double l,
                   long m, double n, long o, double p, double q, float r,
                   long s, int t) {
    char local[16] __attribute__((aligned(16)));
    CHECK((uintptr_t)local % 16 == 0);
    return a + 2 * c + 3 * e + 4 * g + 5 * i + 6 * k + 7 * m + 8 * o +
           b + 10 * d + 100 * f + 1e3 * h + 1e4 * j + 1e5 * l + 1e6 * n +
           1e7 * p + 1e8 * q + 1e9 * r + 9 * s + 11 * t;
}

static float half(float x) { return x / 2; }
static int negative(int x) { return -x; }

static int lastslot;

void tmf_callback(int slot, TmfCallbackFrame *f) {
    char local[16] __attribute__((aligned(16)));
    CHECK((uintptr_t)local % 16 == 0);
    lastslot = slot;
    if (slot == 31) {       /* nine integers and nine doubles */
        int n = 9 - TMF_NGPR;   /* integers on the stack */
        double s = (double)f->gpr[0] + (double)f->gpr[5] +
                   10 * (double)f->stack[n - 1] + number(f->fpr[0]) +
                   number(f->fpr[7]) + 100 * number(f->stack[n]);
        f->rfloat = bits(s);
    } else {                /* a comparison for qsort */
        int a = *(const int *)f->gpr[0], b = *(const int *)f->gpr[1];
        f->rint = (uint64_t)(int64_t)((a > b) - (a < b));
    }
}

int main(void) {
    TmfCall c;
    uint64_t stack[8];
    char text[80];
    int i, n, m;

    /* many takes its arguments in this order: ten integers, of which the
    ** last two come after all ten floats. */
    memset(&c, 0, sizeof c);
    n = 0;
    for (i = 0; i < 8; i++) {
        uint64_t v = i == 2 ? (uint64_t)(int64_t)-3 : (uint64_t)(i + 1);
        if (i < TMF_NGPR) {
            c.gpr[i] = v;
        }
        else {
            stack[n++] = v;
        }
        c.fpr[i] = bits(i + 1);
    }
    stack[n++] = bits(9);
    stack[n++] = fbits(10);
    stack[n++] = 11;
    stack[n++] = (uint64_t)(int64_t)-12;
    c.stack = stack;
    c.nstack = (uint32_t)n;
    c.nfpr = 8;
    c.fn = (void *)(uintptr_t)many;
    tmf_call(&c);
    CHECK(number(c.rfloat) ==
          many(1, 1, 2, 2, -3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 10, 11,
               -12));

    c.fn = (void *)(uintptr_t)half;     /* an odd number of stack words */
    c.fpr[0] = fbits(5);
    c.nstack = 1;
    tmf_call(&c);
    CHECK((uint32_t)c.rfloat == (uint32_t)fbits(2.5f));

    c.fn = (void *)(uintptr_t)negative;
    c.gpr[0] = 5;
    c.nstack = 0;
    tmf_call(&c);
    CHECK((int)c.rint == -5);

    c.fn = (void *)(uintptr_t)snprintf;     /* variadic */
    c.gpr[0] = (uint64_t)(uintptr_t)text;
    c.gpr[1] = sizeof text;
    c.gpr[2] = (uint64_t)(uintptr_t)"%d %.2f %s %d %d %d %d";
    c.gpr[3] = 42;
    c.gpr[4] = (uint64_t)(uintptr_t)"str";
    n = 5;
    m = 0;
    for (i = 6; i <= 9; i++) {
        if (n < TMF_NGPR) {
            c.gpr[n++] = (uint64_t)i;
        }
        else {
            stack[m++] = (uint64_t)i;
        }
    }
    c.fpr[0] = bits(1.5);
    c.nfpr = 1;
    c.nstack = (uint32_t)m;
    tmf_call(&c);
    CHECK(strcmp(text, "42 1.50 str 6 7 8 9") == 0);
    CHECK((int)c.rint == 19);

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
        double (*fn)(long, long, long, long, long, long, long, long, long,
                     double, double, double, double, double, double, double, double,
                     double);
        void *p = tmf_callbackaddr(31);
        memcpy(&fn, &p, sizeof fn);
        CHECK(fn(1, 2, 3, 4, 5, 6, 7, 8, 9, .5, 2, 3, 4, 5, 6, 7, 8, 9) ==
              1 + 6 + 90 + .5 + 8 + 900);
        CHECK(lastslot == 31);
    }
    printf("ffi/call: OK\n");
    return 0;
}
