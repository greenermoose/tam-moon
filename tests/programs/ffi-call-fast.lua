local ffi = require("ffi")

ffi.cdef[[
  int getpid(void);
  int abs(int);
  size_t strlen(const char *);
  char *strchr(const char *, int);
  int memcmp(const void *, const void *, size_t);
  void *memset(void *, int, size_t);
  void *memchr(const void *, int, size_t);
  long strtol(const char *, char **, int);
  void srand(unsigned int);
  int snprintf(char *, size_t, const char *, ...);
  double ldexp(double, int);
  void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
]]

local function expect_err(pattern, fn, ...)
  local ok, err = pcall(fn, ...)
  assert(not ok, "expected error matching: " .. pattern)
  assert(tostring(err):find(pattern, 1, true),
    "unexpected error: " .. tostring(err))
end

-- 1. 0..3 integer/pointer args, scalar/pointer/void returns in hot loops
local function test_hot_calls()
  local getpid = ffi.C.getpid
  local abs = ffi.C.abs
  local strlen = ffi.C.strlen
  local strchr = ffi.C.strchr
  local memcmp = ffi.C.memcmp
  local memset = ffi.C.memset
  local memchr = ffi.C.memchr
  local srand = ffi.C.srand

  local sum = 0
  for i = 1, 300 do
    assert(getpid() > 0)
    sum = sum + abs(-i)
  end
  assert(sum == 45150)

  -- 32-bit sign truncation/extension on int parameter
  local trunc = 0
  for _ = 1, 300 do
    trunc = abs(0x100000000 - 7)
  end
  assert(trunc == 7)

  -- const char * from string and char[N]
  local buf = ffi.new("char[16]")
  ffi.copy(buf, "tam-moon-test")
  local slen = 0
  for _ = 1, 300 do
    slen = slen + strlen("hello") + strlen(buf)
  end
  assert(slen == 300 * (5 + 13))

  -- Pointer returns: non-NULL and NULL (-> nil)
  local found = 0
  local missed = 0
  for i = 1, 300 do
    local p = strchr("abcdef", (i % 2 == 0) and 99 or 122)
    if p ~= nil then
      assert(p[0] == 99)
      found = found + 1
    else
      missed = missed + 1
    end
  end
  assert(found == 150 and missed == 150)

  -- 3 args: memset (void *, int, size_t), memcmp/memchr (const void *)
  local a = ffi.new("char[8]")
  local b = ffi.new("char[8]")
  for i = 1, 300 do
    local ch = 65 + (i % 26)
    local p = memset(a, ch, 8)
    assert(p ~= nil)
    memset(b, ch, 8) -- discarded result (c == 1)
    assert(memcmp(a, b, 8) == 0)
    local q = memchr("xyz", 121, 3)
    assert(q ~= nil and ffi.cast("const char *", q)[0] == 121)
    assert(memchr("xyz", 97, 3) == nil)
  end

  -- void return (c == 1, c == 2, c == 0)
  for i = 1, 300 do
    srand(i)
  end
  local v1, v2 = srand(1)
  assert(v1 == nil and v2 == nil)
  assert(select("#", srand(1)) == 0)
end

-- 2. Result count modes (c == 0, 1, 2, >2) and open arg list (b == 0)
local function test_multret_and_open_args()
  local abs = ffi.C.abs
  local strchr = ffi.C.strchr
  local function id(...) return ... end
  local function two() return "hello", 108 end

  local total = 0
  for i = 1, 300 do
    -- c == 0 (open results)
    local n = select("#", abs(-i))
    assert(n == 1)
    total = total + id(abs(-i))
    -- c > 2 (extra nil padding)
    local x, y, z = abs(-i)
    assert(x == i and y == nil and z == nil)
    -- b == 0 (open arg list)
    local p = strchr(two())
    assert(p ~= nil and p[0] == 108)
  end
  assert(total == 45150)
end

-- 3. Guard failures AFTER hot
local function test_guard_failures()
  local abs = ffi.C.abs
  local strlen = ffi.C.strlen
  local memset = ffi.C.memset
  local strtol = ffi.C.strtol

  -- Warm up each call site
  for i = 1, 300 do
    assert(abs(-i) == i)
  end
  -- Wrong arg count
  expect_err("wrong number of arguments", function() return abs() end)
  expect_err("wrong number of arguments", function() return abs(1, 2) end)
  -- Float argument (in-range and out-of-range)
  local function call_abs(x) return abs(x) end
  for i = 1, 300 do assert(call_abs(-i) == i) end
  assert(call_abs(-3.75) == 3)
  assert(call_abs(true) == 1)
  assert(call_abs(false) == 0)
  expect_err("cannot convert", call_abs, 0 / 0)
  expect_err("cannot convert", call_abs, 1e30)
  expect_err("cannot convert", call_abs, "5")
  expect_err("cannot convert", call_abs, {})

  -- Pointer parameter guard failures
  local function call_strlen(x) return strlen(x) end
  for _ = 1, 300 do assert(call_strlen("abc") == 3) end
  expect_err("cannot convert", call_strlen, io.stdout)
  expect_err("cannot convert", call_strlen, 123)
  expect_err("cannot convert", call_strlen, {})

  -- String to non-const void * must fail
  local buf = ffi.new("char[4]")
  local function call_memset(p, c, n) return memset(p, c, n) end
  for _ = 1, 300 do assert(call_memset(buf, 65, 4) ~= nil) end
  expect_err("cannot convert", call_memset, "abc", 0, 1)
  local cptr = ffi.cast("const char *", "abc")
  expect_err("cannot convert", call_memset, cptr, 0, 1)

  -- ffi.gc-wrapped cdata as pointer argument
  local finalized = 0
  do
    local gcbuf = ffi.gc(ffi.new("char[8]"), function()
      finalized = finalized + 1
    end)
    ffi.copy(gcbuf, "gc-ok")
    for _ = 1, 300 do
      assert(call_strlen(gcbuf) == 5)
    end
  end
  collectgarbage("collect")
  collectgarbage("collect")
  assert(finalized == 1)

  -- nil as NULL pointer and errno preservation
  local out = ffi.new("char *[1]")
  for _ = 1, 300 do
    assert(strtol("1234", nil, 10) == 1234)
    assert(strtol("5678x", out, 10) == 5678)
    assert(out[0] ~= nil and out[0][0] == 120)
  end
  ffi.errno(0)
  local big = strtol("999999999999999999999999999999", nil, 10)
  assert(big > 0)
  assert(ffi.errno() == 34) -- ERANGE
  ffi.errno(42)
  for _ = 1, 300 do
    assert(abs(-9) == 9)
  end
  assert(ffi.errno() == 42)
  ffi.errno(0)
end

-- 4. debug.sethook mid-loop must bypass fast path and fire hooks
local function test_hook_mid_loop()
  local abs = ffi.C.abs
  local hooks = 0
  local sum = 0
  for i = 1, 400 do
    if i == 250 then
      debug.sethook(function() hooks = hooks + 1 end, "c")
    end
    sum = sum + abs(-i)
    if i == 270 then
      debug.sethook()
    end
  end
  assert(sum == 80200)
  assert(hooks >= 20)
end

-- 5. Variadic, float, and callback calls stay on general path
local function test_general_stays_general()
  local snprintf = ffi.C.snprintf
  local ldexp = ffi.C.ldexp
  local qsort = ffi.C.qsort

  local buf = ffi.new("char[32]")
  for i = 1, 300 do
    local n = snprintf(buf, 32, "%d:%s", i, "ok")
    assert(n > 0)
  end
  assert(ffi.string(buf) == "300:ok")

  local fsum = 0.0
  for i = 1, 300 do
    fsum = fsum + ldexp(1.5, 2)
  end
  assert(fsum == 1800.0)

  local arr = ffi.new("int[4]")
  local cmp = function(pa, pb)
    local a = ffi.cast("const int *", pa)[0]
    local b = ffi.cast("const int *", pb)[0]
    return a - b
  end
  for _ = 1, 300 do
    arr[0], arr[1], arr[2], arr[3] = 4, 1, 3, 2
    qsort(arr, 4, 4, cmp)
    assert(arr[0] == 1 and arr[1] == 2 and arr[2] == 3 and arr[3] == 4)
  end
end

test_hot_calls()
test_multret_and_open_args()
test_guard_failures()
test_hook_mid_loop()
test_general_stays_general()
print("ffi-call-fast: OK")
