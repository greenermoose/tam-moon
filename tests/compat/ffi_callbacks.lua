-- FFI calls, C-to-Lua callbacks, callback error propagation, and bit ops.

local ffi = require("ffi")
local bit = require("bit")

ffi.cdef[[
    int tmf_sum6(int a, int b, int c, int d, int e, int f);
    int tmf_apply(int (*fn)(int), int x);
    int tmf_apply_twice(int (*fn)(int), int x);
]]

local libpath = assert(os.getenv("TMF_TESTLIB"), "TMF_TESTLIB not set")
local lib = ffi.load(libpath)

-- Hot FFI calls and bit ops.
local acc = 0
for i = 1, 400 do
    local s = lib.tmf_sum6(i, 1, 2, 3, 4, 5)
    acc = bit.bxor(acc, bit.lshift(s, i % 8))
end

-- C-to-Lua callback mutating Lua state.
local hits = 0
local cb1 = ffi.cast("int (*)(int)", function(x)
    hits = hits + 1
    return x * 3 + 1
end)
local cb_sum = 0
for i = 1, 300 do
    cb_sum = cb_sum + lib.tmf_apply(cb1, i)
end
assert(hits == 300)

-- Multi-call callback inside C.
local cb2 = ffi.cast("int (*)(int)", function(x)
    return bit.band(x * 5 + 2, 0xffff)
end)
local multi = 0
for i = 1, 100 do
    multi = multi + lib.tmf_apply_twice(cb2, i)
end

-- Callback raising an error caught by pcall.
local bad_cb = ffi.cast("int (*)(int)", function(x)
    if x == 13 then
        error("cb-error-13", 0)
    end
    return x
end)
assert(lib.tmf_apply(bad_cb, 5) == 5)
local ok, err = pcall(lib.tmf_apply, bad_cb, 13)
assert(not ok and err == "cb-error-13")

-- Regression: bit.lshift/bit.rshift must validate arg #1 before arg #2.
for _, fn in ipairs({ bit.lshift, bit.rshift, bit.arshift, bit.rol, bit.ror }) do
    local ok0, err0 = pcall(fn)
    assert(not ok0 and err0:find("bad argument #1", 1, true))
    local okb, errb = pcall(fn, {}, {})
    assert(not okb and errb:find("bad argument #1", 1, true))
end

print("ffi_callbacks", acc, hits, cb_sum, multi, ok, err)
