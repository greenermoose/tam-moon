/* Functions for tests/ffi/calls.lua and calls-lua55.lua. Built by
 * the Makefile as a shared library and loaded through TMF_TESTLIB. */

#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

int tmf_ext_int = 42;
double tmf_ext_double = 1.5;
const int tmf_ext_const = 7;

int8_t tmf_id_i8(int8_t x) { return x; }
uint8_t tmf_id_u8(uint8_t x) { return x; }
int16_t tmf_id_i16(int16_t x) { return x; }
uint16_t tmf_id_u16(uint16_t x) { return x; }
int32_t tmf_id_i32(int32_t x) { return x; }
uint32_t tmf_id_u32(uint32_t x) { return x; }
int64_t tmf_id_i64(int64_t x) { return x; }
uint64_t tmf_id_u64(uint64_t x) { return x; }
float tmf_id_f(float x) { return x; }
double tmf_id_d(double x) { return x; }
_Bool tmf_id_b(_Bool x) { return x; }

int tmf_sum1(int a) { return a; }

int tmf_sum6(int a, int b, int c, int d, int e, int f) {
    return a + b + c + d + e + f;
}

int tmf_sum7(int a, int b, int c, int d, int e, int f, int g) {
    return a + b + c + d + e + f + g;
}

int tmf_sum12(int a, int b, int c, int d, int e, int f, int g, int h,
              int i, int j, int k, int l) {
    return a + b + c + d + e + f + g + h + i + j + k + l;
}

double tmf_dsum8(double a, double b, double c, double d, double e,
                 double f, double g, double h) {
    return a + b + c + d + e + f + g + h;
}

double tmf_dsum9(double a, double b, double c, double d, double e,
                 double f, double g, double h, double i) {
    return a + b + c + d + e + f + g + h + i;
}

double tmf_dsum12(double a, double b, double c, double d, double e,
                  double f, double g, double h, double i, double j,
                  double k, double l) {
    return a + b + c + d + e + f + g + h + i + j + k + l;
}

double tmf_mixed(long a, double b, int c, double d, long e, double f,
                 int g, double h, long i, double j, int k, double l,
                 long m, double n, int o, double p, long q, double r,
                 int s, double t) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h +
           9 * i + 10 * j + 11 * k + 12 * l + 13 * m + 14 * n + 15 * o +
           16 * p + 17 * q + 18 * r + 19 * s + 20 * t;
}

struct TmfPt {
    int x;
    double y;
};

void tmf_fill_pt(struct TmfPt *p, int x, double y) {
    p->x = x;
    p->y = y;
}

int tmf_pt_sum(struct TmfPt *p) { return p->x; }

int tmf_take_pt(struct TmfPt p) { return p.x; }

struct TmfPt tmf_give_pt(int x) {
    struct TmfPt p;
    p.x = x;
    p.y = 2.0 * x;
    return p;
}

int tmf_vsum(int n, ...) {
    va_list ap;
    int s = 0;
    int i;
    va_start(ap, n);
    for (i = 0; i < n; i++) {
        s += va_arg(ap, int);
    }
    va_end(ap);
    return s;
}

double tmf_vdsum(int n, ...) {
    va_list ap;
    double s = 0;
    int i;
    va_start(ap, n);
    for (i = 0; i < n; i++) {
        s += va_arg(ap, double);
    }
    va_end(ap);
    return s;
}

int tmf_vcount(int n, ...) {
    va_list ap;
    int seen = 0;
    int i;
    va_start(ap, n);
    for (i = 0; i < n; i++) {
        (void)va_arg(ap, int);
        seen++;
    }
    va_end(ap);
    return seen;
}

int tmf_set_errno(int v) {
    errno = v;
    return v;
}

void *tmf_null_ptr(void) { return NULL; }

void tmf_noop(void) {
}

static int tmf_twice(int x) { return 2 * x; }

void *tmf_get_twice(void) {
    int (*fn)(int) = tmf_twice;
    void *p;
    memcpy(&p, &fn, sizeof p);
    return p;
}

int tmf_apply(int (*fn)(int), int x) { return fn(x); }

int tmf_neg(int x) { return -x; }

int tmf_apply_twice(int (*fn)(int), int x) { return fn(x) + fn(x + 1); }

void tmf_apply_void(void (*fn)(int), int x) { fn(x); }

struct TmfOps {
    int (*neg)(int);
};

int tmf_call_ops(struct TmfOps *ops, int x) { return ops->neg(x); }

double tmf_mixed_cb(double (*fn)(long, double, int, const char *,
                                 struct TmfPt *),
                    long a, double b, int c, const char *s,
                    struct TmfPt *p) {
    return fn(a, b, c, s, p);
}

/* Sets errno, calls back, and returns the errno it finds after. */
int tmf_errno_cb(int (*fn)(int), int e) {
    errno = e;
    (void)fn(0);
    return errno;
}

/* Sixteen callback arguments: LuaJIT accepts at most that many, and
** nine longs put three of them on the stack. */
double tmf_big_cb(double (*fn)(long, long, long, long, long, long,
                               long, long, long, double, double,
                               double, double, double, double, double),
                  long a, double b) {
    return fn(a, a + 1, a + 2, a + 3, a + 4, a + 5, a + 6, a + 7, a + 8,
              b, b + 1, b + 2, b + 3, b + 4, b + 5, b + 6);
}
