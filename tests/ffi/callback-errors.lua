-- tam-moon only
-- Callback errors, nested callbacks, yields and slot exhaustion.
local ffi = require("ffi")
ffi.cdef[[
int tmf_apply(int (*fn)(int), int);
void qsort(void *base, size_t nmemb, size_t size,
           int (*compar)(const void *, const void *));
]]
local lib = ffi.load(os.getenv("TMF_TESTLIB"))

local function found(msg, needle)
    return type(msg) == "string" and
           string.find(msg, needle, 1, true) ~= nil
end

-- An error inside a callback reaches the caller's pcall.
local ok, err = pcall(lib.tmf_apply, function(x)
    error("cmp boom")
end, 1)
print("apply error", ok, found(err, "cmp boom"))

-- The same through qsort.
local arr = ffi.new("int[4]", {4, 3, 2, 1})
ok, err = pcall(ffi.C.qsort, arr, 4, 4,
                ffi.cast("int (*)(const void *, const void *)",
                         function(a, b) error("sort boom") end))
print("qsort error", ok, found(err, "sort boom"))

-- Calls still work after an error was raised.
print("after error", lib.tmf_apply(function(x) return x + 1 end, 41))

-- A result of the wrong type is kept as the callback's error.
ok, err = pcall(lib.tmf_apply, function(x) return "text" end, 1)
print("bad result", ok, found(err, "cannot convert"))

-- A nested callback: the outer callback calls C with its own.
print("nested", lib.tmf_apply(function(x)
    return lib.tmf_apply(function(y) return y * 2 end, x) + 1
end, 20))

-- An error in a nested callback reaches the outermost caller.
ok, err = pcall(lib.tmf_apply, function(x)
    return lib.tmf_apply(function(y) error("inner boom") end, x)
end, 1)
print("nested error", ok, found(err, "inner boom"))

-- A callback may not yield.
local co = coroutine.create(function()
    return lib.tmf_apply(function(x)
        coroutine.yield(x)
        return x
    end, 5)
end)
local cok, cerr = coroutine.resume(co)
print("yield", cok, found(cerr, "yield"))

-- A type a callback cannot take or return is an error like any other,
-- and later errors are still reported.
ffi.cdef[[
typedef int (*TakesLd)(long double);
typedef long double (*GivesLd)(int);
int tmf_apply_twice(int (*fn)(int), int x);
]]
for _, t in ipairs({"TakesLd", "GivesLd"}) do
    local f = ffi.cast(t, function(x) return 1 end)
    f = ffi.cast("int (*)(int)", ffi.cast("void *", f))
    ok, err = pcall(lib.tmf_apply, f, 1)
    print(t, ok, err)
    ok, err = pcall(lib.tmf_apply, function(x) error("later", 0) end, 1)
    print("later error", ok, err)
end

-- The first of two errors in one call wins; any value can be thrown.
local calls = 0
local thrown = {}
ok, err = pcall(lib.tmf_apply_twice, function(x)
    calls = calls + 1
    error(calls == 1 and thrown or "second", 0)
end, 1)
print("first error wins", ok, err == thrown, calls)

-- Callbacks nested without end stop with an error.
local function deep(x) return lib.tmf_apply(deep, x) end
ok, err = pcall(deep, 1)
print("endless nesting", ok, found(tostring(err), "overflow"))
print("after nesting", lib.tmf_apply(function(x) return x + 1 end, 41))

-- A NULL pointer is nil, so a finalizer for one has nothing to do.
print("gc of nil", ffi.gc(nil, print), (pcall(ffi.gc)))

-- Slots run out: every cast made here is kept, and slots are not
-- reused while this state lives.
local keep = {}
local full = false
for i = 1, 40 do
    local cok2, err2 = pcall(ffi.cast, "int (*)(int)",
                             function(x) return x + i end)
    if not cok2 then
        full = found(err2, "too many callbacks")
        break
    end
    keep[#keep + 1] = err2
end
print("slots full", full, #keep > 0 and keep[1](10) or -1)

print("end of callback-errors")
