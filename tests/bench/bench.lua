-- The benchmarks. Runs under Lua 5.5 and tam-moon.
-- Usage: bench.lua [name ...]   prints "name seconds" per benchmark.
local tests = {}
local function add(name, f) tests[#tests + 1] = { name, f } end

add("calls", function()
  local function fib(n) if n < 2 then return n end return fib(n-1) + fib(n-2) end
  return fib(32)
end)
add("float-loop", function()
  local s = 0.0
  for i = 1, 5e7 do s = s + i * 0.5 end
  return s
end)
add("sieve", function()
  local n = 0
  for _ = 1, 5 do
    local p = {}
    for i = 2, 1000000 do p[i] = true end
    for i = 2, 1000 do
      if p[i] then for j = i * i, 1000000, i do p[j] = false end end
    end
    n = 0
    for i = 2, 1000000 do if p[i] then n = n + 1 end end
  end
  return n
end)
add("fields", function()
  local o = { x = 0, y = 1 }
  for _ = 1, 3e7 do o.x = o.x + o.y end
  return o.x
end)
add("methods", function()
  local C = {}
  C.__index = C
  function C:inc(k) self.n = self.n + k end
  local o = setmetatable({ n = 0 }, C)
  for _ = 1, 2e7 do o:inc(1) end
  return o.n
end)
add("closures", function()
  local s = 0
  for i = 1, 5e6 do
    local f = function() return i end
    s = s + f()
  end
  return s
end)
add("strings", function()
  local p = {}
  for i = 1, 2000000 do p[#p + 1] = "k" .. i end
  return #table.concat(p)
end)
add("patterns", function()
  local s = ("alpha beta=12 gamma; "):rep(20000)
  local n = 0
  for _ = 1, 5 do
    for a in s:gmatch("(%a+)=(%d+)") do n = n + #a end
    n = n + #s:gsub("%a+", string.upper)
  end
  return n
end)
add("sort", function()
  local a, x = {}, 42
  for i = 1, 300000 do
    x = (x * 1103515245 + 12345) % 2147483648
    a[i] = x
  end
  table.sort(a)
  return a[1] <= a[2]
end)
add("byte-scan", function()
  local s, n = ("abcdefgh"):rep(100000), 0
  for _ = 1, 10 do
    for i = 1, #s do if s:byte(i) == 97 then n = n + 1 end end
  end
  return n
end)

add("bits", function()
  local bit = require("bit")
  local xor, ror, band = bit.bxor, bit.ror, bit.band
  local n = 0x12345678
  for i = 1, 2000000 do
    n = xor(ror(n, 7), ror(i, 18), band(n, 0xf0f0f0f0))
  end
  return n
end)

local ffi_mod
local function ffi_setup()
  if not ffi_mod then
    ffi_mod = require("ffi")
    ffi_mod.cdef[[
      int abs(int);
      size_t strlen(const char *);
      struct tm_bench_pt { int x; int y; };
    ]]
  end
  return ffi_mod
end

add("ffi-int", function()
  local ffi = ffi_setup()
  local abs = ffi.C.abs
  local s = 0
  for i = 1, 2000000 do s = s + abs(i - 1000000) end
  return s
end)
add("ffi-str", function()
  local ffi = ffi_setup()
  local strlen = ffi.C.strlen
  local str = "tam-moon ffi benchmark string"
  local s = 0
  for _ = 1, 2000000 do s = s + strlen(str) end
  return s
end)
add("ffi-member", function()
  local ffi = ffi_setup()
  local p = ffi.new("struct tm_bench_pt")
  p.x = 0
  for _ = 1, 2000000 do p.x = p.x + 1 end
  return p.x
end)
add("ffi-array", function()
  local ffi = ffi_setup()
  local a = ffi.new("int[64]")
  for j = 0, 63 do a[j] = j end
  for i = 0, 1999999 do
    local j = i & 63
    a[j] = a[j] + 1
  end
  local s = 0
  for j = 0, 63 do s = s + a[j] end
  return s
end)
add("ffi-new", function()
  local ffi = ffi_setup()
  local n = 0
  for _ = 1, 500000 do
    local p = ffi.new("struct tm_bench_pt")
    if p ~= nil then n = n + 1 end
  end
  return n
end)
add("ffi-string", function()
  local ffi = ffi_setup()
  local buf = ffi.new("char[32]")
  ffi.copy(buf, "tam-moon ffi benchmark")
  local s = 0
  for _ = 1, 1000000 do s = s + #ffi.string(buf) end
  return s
end)

local want = {}
for _, n in ipairs(arg) do want[n] = true end
for _, t in ipairs(tests) do
  if #arg == 0 or want[t[1]] then
    collectgarbage()
    local c = os.clock()
    local r = t[2]()
    c = os.clock() - c
    if r ~= nil then
      io.write(t[1], " ", ("%.4f"):format(c), " ", tostring(r), "\n")
    end
  end
end
