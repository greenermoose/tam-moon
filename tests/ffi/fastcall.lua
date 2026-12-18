local ffi = require("ffi")
local lib = ffi.load(assert(os.getenv("TMF_TESTLIB")))

ffi.cdef[[
  int8_t tmf_id_i8(int8_t);
  uint8_t tmf_id_u8(uint8_t);
  int16_t tmf_id_i16(int16_t);
  uint16_t tmf_id_u16(uint16_t);
  int32_t tmf_id_i32(int32_t);
  uint32_t tmf_id_u32(uint32_t);
  int64_t tmf_id_i64(int64_t);
  uint64_t tmf_id_u64(uint64_t);
  bool tmf_id_b(bool);
  int tmf_sum6(int, int, int, int, int, int);
  int tmf_sum7(int, int, int, int, int, int, int);
  int tmf_vsum(int, ...);
  int tmf_set_errno(int);
  void *tmf_null_ptr(void);
  void tmf_noop(void);
  struct TmfOps { int (*neg)(int); };
  int tmf_call_ops(struct TmfOps *, int);
]]

-- 1. Narrow signed/unsigned integer and bool args & returns in hot loops
local function test_narrow_types()
  for _ = 1, 300 do
    assert(lib.tmf_id_i8(-1) == -1)
    assert(lib.tmf_id_i8(0xff) == -1)
    assert(lib.tmf_id_u8(-1) == 255)
    assert(lib.tmf_id_u8(0x1ff) == 255)
    assert(lib.tmf_id_i16(-1) == -1)
    assert(lib.tmf_id_i16(0xffff) == -1)
    assert(lib.tmf_id_u16(-1) == 65535)
    assert(lib.tmf_id_i32(-1) == -1)
    assert(lib.tmf_id_i32(0xffffffff) == -1)
    assert(lib.tmf_id_u32(-1) == 4294967295)
    assert(lib.tmf_id_i64(-1234567890123) == -1234567890123)
    assert(lib.tmf_id_u64(-1) == -1)
    assert(lib.tmf_id_b(true) == true)
    assert(lib.tmf_id_b(false) == false)
    assert(lib.tmf_id_b(2) == true)
    assert(lib.tmf_id_b(0) == false)
  end
end

-- 2. All 6 GPRs in order, plus 7-arg / variadic / void / NULL / errno
local function test_arity_and_errno()
  local s6 = 0
  local s7 = 0
  for i = 1, 300 do
    s6 = s6 + lib.tmf_sum6(1, -20, 300, -4000, 50000, -600000)
    s7 = s7 + lib.tmf_sum7(1, 2, 3, 4, 5, 6, 7)
    lib.tmf_noop()
    assert(lib.tmf_null_ptr() == nil)
    assert(lib.tmf_vsum(3, 10, 20, 30) == 60)
    assert(lib.tmf_set_errno(i % 100) == i % 100)
    assert(ffi.errno() == i % 100)
  end
  assert(s6 == 300 * (1 - 20 + 300 - 4000 + 50000 - 600000))
  assert(s7 == 300 * 28)
  ffi.errno(0)
end

-- 3. Callback invoked through a fast-stub-eligible C call (tmf_call_ops)
local function grow_stack(n)
  if n == 0 then return 0 end
  return 1 + grow_stack(n - 1)
end

local function test_callback_through_fast_stub()
  local ops = ffi.new("struct TmfOps")

  -- Stack growth + GC + errno inside callback during fast stub
  local seen_err = 0
  ops.neg = function(x)
    seen_err = ffi.errno()
    grow_stack(60)
    if x % 100 == 0 then
      collectgarbage("collect")
    end
    ffi.errno(77)
    return -x * 2
  end
  local total = 0
  for i = 1, 300 do
    ffi.errno(19)
    local r = lib.tmf_call_ops(ops, i)
    assert(seen_err == 19)
    assert(ffi.errno() == 77)
    total = total + r
  end
  assert(total == -90300)
  ffi.errno(0)

  -- Callback raising an error during a hot fast-stub call
  local fail_at = 260
  ops.neg = function(x)
    if x == fail_at then
      error("callback-boom")
    end
    return -x
  end
  local ok, err = pcall(function()
    local s = 0
    for i = 1, 300 do
      s = s + lib.tmf_call_ops(ops, i)
    end
    return s
  end)
  assert(not ok)
  assert(tostring(err):find("callback-boom", 1, true), tostring(err))

  -- Callback installing a debug hook during a hot fast-stub call
  local hook_hits = 0
  ops.neg = function(x)
    if x == 260 then
      debug.sethook(function() hook_hits = hook_hits + 1 end, "l")
    end
    return -x
  end
  local s2 = 0
  for i = 1, 300 do
    s2 = s2 + lib.tmf_call_ops(ops, i)
    if i == 275 then
      debug.sethook()
    end
  end
  debug.sethook()
  assert(s2 == -45150)
  assert(hook_hits > 0)
end

test_narrow_types()
test_arity_and_errno()
test_callback_through_fast_stub()
print("ffi-fastcall: OK")
