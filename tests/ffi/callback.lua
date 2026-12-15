-- Callbacks: Lua functions called from C, shared with luajit.
local ffi = require("ffi")
ffi.cdef[[
struct TmfPt { int x; double y; };
struct TmfOps { int (*neg)(int); };
int tmf_apply(int (*fn)(int), int);
void tmf_apply_void(void (*fn)(int), int);
int tmf_call_ops(struct TmfOps *ops, int x);
int tmf_neg(int x);
int tmf_errno_cb(int (*fn)(int), int e);
int tmf_set_errno(int v);
double tmf_mixed_cb(double (*fn)(long, double, int, const char *,
                                 struct TmfPt *),
                    long, double, int, const char *, struct TmfPt *);
double tmf_big_cb(double (*fn)(long, long, long, long, long, long,
                               long, long, long, double, double,
                               double, double, double, double, double),
                  long, double);
void qsort(void *base, size_t nmemb, size_t size,
           int (*compar)(const void *, const void *));
]]
local lib = ffi.load(os.getenv("TMF_TESTLIB"))
local function fmt(x)
    return string.format("%.17g", x)
end

-- A Lua function passed straight to C.
print("apply", lib.tmf_apply(function(x) return x + 1 end, 41))

-- A callback that calls C again.
print("nested call", lib.tmf_apply(function(x) return lib.tmf_neg(x) end,
                                  42))

-- A cast callback, kept and called from Lua.
local triple = ffi.cast("int (*)(int)", function(x) return x * 3 end)
print("cast call", triple(14))
print("cast via apply", lib.tmf_apply(triple, 14))

-- A Lua function stored into a struct field.
local ops = ffi.new("struct TmfOps")
ops.neg = function(x) return -x end
print("field", lib.tmf_call_ops(ops, 42))

-- A void callback whose function returns a value anyway.
local voidseen = 0
lib.tmf_apply_void(function(x)
    voidseen = x
    return "ignored"
end, 17)
print("void", voidseen)

-- Mixed arguments: long, double, int, a string and a struct pointer
-- the callback writes through.
local pt = ffi.new("struct TmfPt", {3, 4.5})
local mixed = lib.tmf_mixed_cb(function(a, b, c, s, p)
    print("mixed args", string.format("%d", tonumber(a)), fmt(b), c,
          ffi.string(s), p.x, fmt(p.y))
    p.x = p.x + 10
    return tonumber(a) + b + c + p.x
end, 100, 2.5, 7, "hello", pt)
print("mixed", fmt(mixed), pt.x, fmt(pt.y))

-- Sixteen arguments; the last three longs arrive on the stack.
local big = lib.tmf_big_cb(function(a, b, c, d, e, f, g, h, i,
                                   j, k, l, m, n, o, p)
    return tonumber(a) + 2 * tonumber(b) + 3 * tonumber(c) +
           4 * tonumber(d) + 5 * tonumber(e) + 6 * tonumber(f) +
           7 * tonumber(g) + 8 * tonumber(h) + 9 * tonumber(i) +
           j + 2 * k + 3 * l + 4 * m + 5 * n + 6 * o + 7 * p
end, 1, 0.5)
print("big", fmt(big))

-- qsort with a Lua comparison.
local arr = ffi.new("int[6]", {5, -1, 3, 9, 0, 2})
ffi.C.qsort(arr, 6, ffi.sizeof("int"),
            ffi.cast("int (*)(const void *, const void *)",
                     function(a, b)
                         local x = ffi.cast("int *", a)[0]
                         local y = ffi.cast("int *", b)[0]
                         return x - y
                     end))
print("sorted", arr[0], arr[1], arr[2], arr[3], arr[4], arr[5])

-- A pcall in a callback catches the error of a nested callback, and
-- the outer call carries on.
print("caught inside", pcall(lib.tmf_apply, function(x)
    print("inner", pcall(lib.tmf_apply, function(y)
        error("inner boom", 0)
    end, x))
    return x + 1
end, 1))

-- Without one, the callback stops at the failed call.
local reached = false
print("not caught", pcall(lib.tmf_apply, function(x)
    lib.tmf_apply(function(y) error("inner boom", 0) end, x)
    reached = true
    return x
end, 1))
print("reached", reached)

-- An error in a coroutine's own C call stays in that coroutine.
print("coroutine", lib.tmf_apply(function(x)
    local co = coroutine.create(function()
        lib.tmf_apply(function(y) error("co boom", 0) end, x)
    end)
    print("resume", coroutine.resume(co))
    return x * 2
end, 21))

-- One function passed many times does not run out of callbacks.
local function inc(x) return x + 1 end
local sum = 0
for i = 1, 100 do
    sum = sum + lib.tmf_apply(inc, i)
end
print("same function", sum)

-- errno: the callback sees what C left, and C what the callback left.
print("errno kept", lib.tmf_errno_cb(function(x)
    print("errno in callback", ffi.errno())
    return 0
end, 7))
print("errno changed", lib.tmf_errno_cb(function(x)
    lib.tmf_set_errno(9)
    return 0
end, 7), ffi.errno())

print("end of callback")
