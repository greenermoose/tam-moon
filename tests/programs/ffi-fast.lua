local ffi = require("ffi")

ffi.cdef[[
  enum tm_fast_enum { E_ZERO = 0, E_ONE = 1, E_TWO = 2 };

  struct tm_fast_scalars {
    int8_t i8;
    uint8_t u8;
    int16_t i16;
    uint16_t u16;
    int32_t i32;
    uint32_t u32;
    int64_t i64;
    uint64_t u64;
    float f32;
    double f64;
    bool b;
    enum tm_fast_enum e;
  };

  struct tm_fast_a {
    int32_t x;
    int32_t y;
  };

  struct tm_fast_b {
    double pad;
    int16_t x;
  };

  struct tm_fast_const {
    int32_t m;
    const int32_t c;
  };

  struct tm_fast_inner {
    int32_t v;
  };

  struct tm_fast_outer {
    int32_t x;
    struct tm_fast_inner inner;
  };

  struct tm_fast_nested_x {
    struct tm_fast_inner x;
  };

  struct __attribute__((packed)) tm_fast_packed {
    int8_t tag;
    int16_t s16;
    uint16_t u16;
    int32_t s32;
    uint32_t u32;
    int64_t s64;
    uint64_t u64;
    float f;
    double d;
    bool b;
  };

  struct tm_fast_node {
    int32_t x;
    struct tm_fast_node *next;
  };
]]

local function expect_err(pattern, fn, ...)
  local ok, err = pcall(fn, ...)
  assert(not ok, "expected error matching: " .. pattern)
  assert(tostring(err):find(pattern, 1, true),
    "unexpected error: " .. tostring(err))
end

-- 1. All scalar types via OP_GETFIELD / OP_SETFIELD
local function test_scalars()
  local s = ffi.new("struct tm_fast_scalars")
  for i = 1, 300 do
    s.i8 = -i
    s.u8 = i
    s.i16 = -i * 10
    s.u16 = i * 10
    s.i32 = -i * 1000
    s.u32 = i * 1000
    s.i64 = -i * 1000000000
    s.u64 = i * 1000000000
    s.f32 = i * 0.25
    s.f64 = i * 0.125
    s.b = (i % 2 == 1)
    s.e = i % 3
  end
  assert(s.i8 == -44)
  assert(s.u8 == 44)
  assert(s.i16 == -3000)
  assert(s.u16 == 3000)
  assert(s.i32 == -300000)
  assert(s.u32 == 300000)
  assert(s.i64 == -300000000000)
  assert(s.u64 == 300000000000)
  assert(s.f32 == 75.0)
  assert(s.f64 == 37.5)
  assert(s.b == false)
  assert(s.e == 0)

  -- Sign extension and high-bit unsigned values
  s.i8 = 0xff
  s.u8 = 0xff
  s.i16 = 0xffff
  s.u16 = 0xffff
  s.i32 = 0xffffffff
  s.u32 = 0xffffffff
  s.i64 = -1
  s.u64 = -1
  s.b = 2
  assert(s.i8 == -1 and s.u8 == 255)
  assert(s.i16 == -1 and s.u16 == 65535)
  assert(s.i32 == -1 and s.u32 == 4294967295)
  assert(s.i64 == -1 and s.u64 == -1)
  assert(s.b == true)
  s.b = 0
  assert(s.b == false)
  s.b = 1.5
  assert(s.b == true)
  s.b = 0.0
  assert(s.b == false)
  s.f32 = 5
  s.f64 = -7
  assert(s.f32 == 5.0 and s.f64 == -7.0)
end
test_scalars()

-- 2. Different struct type, pointer-to-struct, nested struct, and table
--    hitting the same hot OP_GETFIELD / OP_SETFIELD sites.
local function get_x(o) return o.x end
local function set_x(o, v) o.x = v end

local a = ffi.new("struct tm_fast_a", { 10, 20 })
local b = ffi.new("struct tm_fast_b", { 3.5, -123 })
local pa = ffi.cast("struct tm_fast_a *", a)
local nx = ffi.new("struct tm_fast_nested_x", { { 77 } })
local tbl = { x = 42 }

for i = 1, 300 do
  set_x(a, i)
  assert(get_x(a) == i)
end
-- Guard failure: different struct type (different offset & width)
assert(get_x(b) == -123)
set_x(b, -456)
assert(get_x(b) == -456)
-- Guard failure: pointer to struct
assert(get_x(pa) == 300)
set_x(pa, 301)
assert(get_x(a) == 301)
-- Guard failure: nested struct returned as cdata reference
local inner = get_x(nx)
assert(inner.v == 77)
set_x(nx, ffi.new("struct tm_fast_inner", { 88 }))
assert(nx.x.v == 88)
-- Guard failure: plain Lua table
assert(get_x(tbl) == 42)
set_x(tbl, 99)
assert(get_x(tbl) == 99)
-- Guard failure: missing member on cdata
expect_err("has no member", function(o) return o.nope end, a)
expect_err("has no member", function(o) o.nope = 1 end, a)

-- 3. Const member and const containers (hot before guard failure)
local wc = ffi.new("struct tm_fast_const", { 1, 55 })
local cwc = ffi.cast("const struct tm_fast_const *", wc)
local function get_c(o) return o.c end
local function set_c(o, v) o.c = v end
local function set_m(o, v) o.m = v end

for i = 1, 300 do
  assert(get_c(wc) == 55)
  set_m(wc, i)
end
assert(get_c(cwc) == 55)
expect_err("constant location", set_c, wc, 1)
expect_err("constant location", set_m, cwc, 1)

local arr = ffi.new("int32_t[4]", { 10, 20, 30, 40 })
local carr = ffi.cast("const int32_t *", arr)
local carr2 = ffi.new("const int32_t[4]", { 5, 6, 7, 8 })
local function get_elem(x, i) return x[i] end
local function set_elem(x, i, v) x[i] = v end
local function get_elem0(x) return x[0] end
local function set_elem0(x, v) x[0] = v end

for i = 1, 300 do
  local idx = i & 3
  set_elem(arr, idx, i)
  assert(get_elem(arr, idx) == i)
  set_elem0(arr, i)
  assert(get_elem0(arr) == i)
end
assert(get_elem(carr, 1) == 297)
assert(get_elem0(carr2) == 5)
expect_err("constant location", set_elem, carr, 0, 1)
expect_err("constant location", set_elem, carr2, 0, 1)
expect_err("constant location", set_elem0, carr, 1)
expect_err("constant location", set_elem0, carr2, 1)

-- 4. Unaligned (packed) members
local pk = ffi.new("struct tm_fast_packed")
for i = 1, 300 do
  pk.tag = i
  pk.s16 = -i * 3
  pk.u16 = i * 3
  pk.s32 = -i * 7
  pk.u32 = i * 7
  pk.s64 = -i * 11
  pk.u64 = i * 11
  pk.f = i * 0.5
  pk.d = i * 0.25
  pk.b = (i % 3 == 0)
end
assert(pk.tag == 44)
assert(pk.s16 == -900 and pk.u16 == 900)
assert(pk.s32 == -2100 and pk.u32 == 2100)
assert(pk.s64 == -3300 and pk.u64 == 3300)
assert(pk.f == 150.0 and pk.d == 75.0 and pk.b == true)

-- 5. NULL pointer (nil in tam-moon) after hot pointer-to-struct / array access
local n1 = ffi.new("struct tm_fast_node", { 11, nil })
local n2 = ffi.new("struct tm_fast_node", { 22, n1 })
local pn = ffi.cast("struct tm_fast_node *", n2)
local function get_next(p) return p.next end
for i = 1, 300 do
  set_x(pn, i)
  assert(get_x(pn) == i)
  assert(get_next(pn) ~= nil)
end
n2.next = nil
assert(get_next(pn) == nil)
expect_err("nil", get_x, nil)
expect_err("nil", set_x, nil, 1)
expect_err("nil", get_elem, nil, 0)
expect_err("nil", set_elem, nil, 0, 1)

-- 6. Float index after hot integer indexing (OP_GETTABLE / OP_SETTABLE)
local fa = ffi.new("int32_t[4]", { 100, 200, 300, 400 })
local fp = ffi.cast("int32_t *", fa)
for i = 1, 300 do
  local j = i & 3
  set_elem(fa, j, 100 * (j + 1))
  assert(get_elem(fa, j) == 100 * (j + 1))
  assert(get_elem(fp, j) == 100 * (j + 1))
end
assert(get_elem(fa, 1.5) == 200)
assert(get_elem(fa, 2.9) == 300)
assert(get_elem(fp, 0.0) == 100)
set_elem(fa, 1.7, 222)
assert(fa[1] == 222)
set_elem(fp, 2.3, 333)
assert(fa[2] == 333)

-- Negative pointer index
local mid = fp + 2
for i = 1, 300 do
  set_elem(mid, -1, i)
  assert(get_elem(mid, -1) == i)
end
assert(fa[1] == 300)

-- Dynamic string key through OP_GETTABLE / OP_SETTABLE
local function get_dyn(o, k) return o[k] end
local function set_dyn(o, k, v) o[k] = v end
for i = 1, 300 do
  set_dyn(a, "x", i)
  assert(get_dyn(a, "x") == i)
end
assert(get_dyn(a, "y") == 20)
expect_err("has no member", get_dyn, a, "missing")

-- 7. Values that do not convert (hot before guard fails)
local sv = ffi.new("struct tm_fast_scalars")
local function set_i32(o, v) o.i32 = v end
local function set_u64(o, v) o.u64 = v end
local function set_f64(o, v) o.f64 = v end
local function set_bool(o, v) o.b = v end
local function set_enum(o, v) o.e = v end

for i = 1, 300 do
  set_i32(sv, i)
  set_u64(sv, i)
  set_f64(sv, i * 0.5)
  set_bool(sv, i % 2 == 0)
  set_enum(sv, i % 3)
end
-- Valid edge conversions after hot loop
set_i32(sv, true)
assert(sv.i32 == 1)
set_i32(sv, false)
assert(sv.i32 == 0)
set_i32(sv, 12.9)
assert(sv.i32 == 12)
set_u64(sv, 9223372036854775808.0) -- 2^63 as float
assert(sv.u64 == -9223372036854775808)
set_enum(sv, "E_TWO")
assert(sv.e == 2)

-- Invalid conversions must raise the same errors
expect_err("cannot convert", set_i32, sv, "bad")
expect_err("cannot convert", set_i32, sv, {})
expect_err("cannot convert", set_i32, sv, nil)
expect_err("cannot convert", set_i32, sv, 0 / 0)
expect_err("cannot convert", set_i32, sv, 1 / 0)
expect_err("cannot convert", set_i32, sv, -1 / 0)
expect_err("cannot convert", set_i32, sv, 1e30)
expect_err("cannot convert", set_u64, sv, 1e30)
expect_err("cannot convert", set_f64, sv, true)
expect_err("cannot convert", set_f64, sv, "bad")
expect_err("cannot convert", set_f64, sv, nil)
expect_err("cannot convert", set_bool, sv, nil)
expect_err("cannot convert", set_bool, sv, "bad")
expect_err("cannot convert", set_bool, sv, {})
expect_err("cannot convert", set_enum, sv, "E_NOPE")

-- 8. ffi.gc second metatable (mt_cdata_gc)
local gced = 0
do
  local g = ffi.gc(ffi.new("struct tm_fast_a", { 5, 6 }), function()
    gced = gced + 1
  end)
  for i = 1, 300 do
    set_x(g, i)
    assert(get_x(g) == i)
  end
  assert(g.x == 300)
end
collectgarbage()
collectgarbage()
assert(gced == 1)

-- 9. Array of floats, doubles, bools, int8_t, uint64_t via OP_GETTABLE / OP_GETI
local af = ffi.new("float[4]")
local ad = ffi.new("double[4]")
local ab = ffi.new("bool[4]")
local au8 = ffi.new("uint8_t[4]")
for i = 1, 300 do
  local j = i & 3
  af[j] = i * 0.5
  ad[j] = i * 0.25
  ab[j] = (i % 2 == 1)
  au8[j] = i
  assert(af[j] == i * 0.5)
  assert(ad[j] == i * 0.25)
  assert(ab[j] == (i % 2 == 1))
  assert(au8[j] == (i & 255))
end
assert(af[0] == 150.0 and ad[0] == 75.0 and ab[0] == false and au8[0] == 44)

-- 10. Debug hook installed mid-loop (must match stock Lua hook firing)
local hook_calls = 0
local function hook_test(o)
  local s = 0
  for i = 1, 300 do
    if i == 250 then
      debug.sethook(function() hook_calls = hook_calls + 1 end, "c")
    end
    s = s + o.x
  end
  debug.sethook()
  return s
end
a.x = 2
assert(hook_test(a) == 600)
assert(hook_calls > 0)

print("ffi-fast OK")
