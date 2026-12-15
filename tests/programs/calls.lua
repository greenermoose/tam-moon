-- Calls and method lookups whose target or shape changes after the code
-- is compiled. tests/compare.sh checks that every JIT mode prints the same.

local function rep(n, f) local r for i = 1, n do r = f(i) end return r end

-- Missing and extra arguments, and several results.
local function args(a, b, c) return a, b, c end
local function va(...) return select("#", ...), ... end
do
  local n = 0
  for i = 1, 500 do
    local a, b, c = args(i)
    if b == nil and c == nil then n = n + a end
    a, b, c = args(i, 2, 3, 4, 5)
    n = n + b + c
    a, b, c = va(i, nil)
    n = n + a + (c == nil and 1 or 100)
    n = n + #{ args(1, 2, 3) } + (args(7, 8))
  end
  print(n, args(1), (va()), va(nil, nil))
end

-- The same call site meets a Lua function, a C function and a __call table.
do
  local callable = setmetatable({}, { __call = function(self, x) return x * 3 end })
  local fs = { function(x) return x + 1 end, math.floor, callable, math.abs }
  local s = 0
  for i = 1, 1200 do s = s + fs[i % 4 + 1](i + 0.0) end
  print(s)
  fs[3] = nil
  print(pcall(function() for i = 1, 8 do s = s + fs[i % 4 + 1](i) end end))
end

-- Methods: own, inherited, replaced, removed, and behind a function.
do
  local Base = {} Base.__index = Base
  function Base:m() return 1 end
  local Mid = setmetatable({}, Base) Mid.__index = Mid
  local o = setmetatable({}, Mid)
  local log = {}
  local function total() return rep(300, function() return o:m() end) end
  log[#log + 1] = total()
  function Mid:m() return 2 end           log[#log + 1] = total()
  function o:m() return 3 end             log[#log + 1] = total()
  o.m = nil                               log[#log + 1] = total()
  Mid.m = nil                             log[#log + 1] = total()
  for i = 1, 40 do o["f" .. i] = i end    log[#log + 1] = total()
  for i = 1, 40 do Base["g" .. i] = i end log[#log + 1] = total()
  setmetatable(o, { __index = function(_, k) return function() return k end end })
  log[#log + 1] = total()
  setmetatable(o, nil)
  log[#log + 1] = tostring(pcall(total))
  print(table.concat(log, " "))
end

-- Methods on strings, including ones added and replaced later.
do
  local long = ("x"):rep(100)
  local n = 0
  for i = 1, 600 do
    local s = i % 2 == 0 and "abc" or long
    n = n + s:byte(1) + #s:upper() + (s:byte(i) or 1) + (s:byte(-1))
    n = n + select("#", s:byte(1, 3)) + ("12"):byte("2")
  end
  print(n, pcall(function() return ("x"):byte({}) end))
  function string.twice(s) return s .. s end
  for _ = 1, 300 do n = n + #("ab"):twice() end
  local byte = string.byte
  string.byte = function() return 1000 end
  for _ = 1, 300 do n = n + ("a"):byte(1) end
  string.byte = byte
  for _ = 1, 300 do n = n + ("a"):byte(1) end
  print(n)
  print(pcall(function(x) return x:nope() end, "s"))
  print(pcall(function(x) return x:nope() end, 5))
end

-- floor on every kind of number.
for _, x in ipairs{ 3, -3, 2.5, -2.5, 1e300, -0.0, 2.0 ^ 62, 2.0 ^ 63, 1 / 0, "7.9" } do
  print(rep(300, function() return math.floor(x) end))
end
print(pcall(math.floor, {}))

-- Deep recursion, stack overflow, and errors through compiled frames.
do
  local function deep(n) if n == 0 then return 0 end return 1 + deep(n - 1) end
  print(deep(10), deep(15000))
  local function forever(n) return 1 + forever(n + 1) end
  local ok, e = pcall(forever, 1)
  print(ok, e:match("stack overflow") )
  local function tail(n) if n == 0 then return "done" end return tail(n - 1) end
  print(tail(100000))
  local function thrower(n) if n == 0 then error("deep", 0) end thrower(n - 1) end
  for _ = 1, 300 do assert(not pcall(thrower, 20)) end
  print(select(2, pcall(thrower, 20)))
end

-- Coroutines switch in the middle of compiled callers.
do
  local function leaf(i) if i % 3 == 0 then coroutine.yield(i) end return i end
  local co = coroutine.wrap(function()
    local s = 0
    for i = 1, 900 do s = s + leaf(i) end
    return -s
  end)
  local s, v = 0, 0
  repeat v = co(); s = s + v until v < 0
  print(s, v)
end
print("end of calls.lua")
