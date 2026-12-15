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
