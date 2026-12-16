-- The benchmarks. Runs under Lua 5.5, tam-moon and LuaJIT.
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
  local ok, bit = pcall(require, "bit")
  if not ok then
    if bit:match("^module 'bit' not found:") then return nil end
    error(bit, 0)
  end
  local xor, ror, band = bit.bxor, bit.ror, bit.band
  local n = 0x12345678
  for i = 1, 2000000 do
    n = xor(ror(n, 7), ror(i, 18), band(n, 0xf0f0f0f0))
  end
  return n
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
