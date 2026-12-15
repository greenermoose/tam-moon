-- Programs that change the types, shapes and bounds that compiled loops
-- rely on. tests/compare.sh checks that every JIT mode prints the same.

local function show(...) print(...) end

-- A variable changes type partway through a hot loop.
local function sum(t)
  local s = 0
  for i = 1, #t do s = s + t[i] end
  return s
end
local ints, mixed = {}, {}
for i = 1, 600 do ints[i] = i; mixed[i] = i < 400 and i or i + 0.5 end
for _ = 1, 5 do show(sum(ints), sum(mixed)) end
mixed[450] = "7"
show(sum(mixed))
mixed[451] = {}
show(pcall(sum, mixed))
mixed[451] = nil

-- Overflow wraps; limits at the ends of the integer range.
do
  local x = math.maxinteger - 300
  for _ = 1, 600 do x = x + 1 end
  show(x)
  local n = 0
  for i = math.maxinteger - 500, math.maxinteger do n = n + (i & 1) end
  show(n)
  n = 0
  for i = math.mininteger + 500, math.mininteger, -1 do n = n + (i & 1) end
  show(n)
  for _, lim in ipairs{ 500.9, -500.9, math.huge, -math.huge, 0 / 0 } do
    local c = 0
    for _ = 1, lim do c = c + 1; if c > 700 then break end end
    show(lim == lim and lim, c)
  end
  show(pcall(function() for _ = 1, 10, 0 do end end))
end

-- Division and remainder round down; NaN compares false.
do
  local a, b, c, d, nan = 0, 0, 0, 0, 0
  for i = -400, 400 do
    a = a * 3 + i // 7; b = b * 3 + i % 7
    c = c * 3 + i // -8; d = d * 3 + i % 16
    local z = i / 0 * 0
    if z < 1 then nan = nan + 1 end
    if not (z >= 1) then nan = nan + 10 end
    if z == z then nan = nan + 100 end
    if z ~= z then nan = nan + 1000 end
  end
  show(a, b, c, d, nan)
  local s = 0
  for i = -130, 130 do s = s * 5 + (1 << i) + (i >> 3) + (-1 >> i) + (i << 2) end
  show(s, ~s, -s)
end

-- Integers too large to be exact floats still compare exactly.
do
  local n, big = 0, 2.0 ^ 53
  local x = 2 ^ 53 | 0
  for i = 1, 500 do
    if x + (i & 1) > big then n = n + 1 end
    if x + (i & 1) == big then n = n + 1000 end
  end
  show(n)
end

-- Tables grow, gain metatables, and lose or gain fields while in use.
do
  local t, log = {}, 0
  for i = 1, 3000 do t[i] = i * 2 end
  show(#t, t[3000])
  for round = 1, 4 do
    if round == 3 then
      setmetatable(t, { __newindex = function(_, _, v) log = log + (v or 1) end,
                        __index = function(_, k) return k end })
    end
    for i = 2900, 3300 do t[i] = (t[i] or 0) + 1 end
    for i = 3100, 3300 do t[i] = nil end
  end
  show(log, t[2950], t[3250], rawget(t, 3250))
  local o = { x = 1, y = 2 }
  for i = 1, 900 do
    o.x = o.x + o.y
    if i == 300 then o.y = 0.5 end
    if i == 500 then o.z1 = 1; o.z2 = 2; o.z3 = 3 end
    if i == 700 then o.y = nil; o.y = 3 end
  end
  show(o.x, o.y)
end

-- Locals of every kind survive leaving a loop early.
do
  local function run(stop)
    local i, f, s, b, t, n = 0, 0.5, "s", false, {}, nil
    while true do
      i = i + 1; f = f + i; b = not b
      local u = i * 2
      if i == 350 then s = s .. u end
      if i > 400 and b then n = u end
      if i >= stop then break end
      t[i] = f
    end
    return i, f, s, b, #t, n
  end
  show(run(10)); show(run(300)); show(run(900)); show(run(901))
end

-- Upvalues shared with a live closure, and stores the collector must see.
do
  local n, keep = 0, {}
  local function get() return n end
  local function add(k) for _ = 1, k do n = n + 1 end end
  add(500); show(get()); n = 0.5; add(500); show(get())
  for i = 1, 20000 do keep[i % 50 + 1] = { i } end
  local old = {}
  for i = 1, 50 do old[i] = {} end
  collectgarbage()
  for r = 1, 300 do
    for i = 1, 50 do old[i] = keep[i] end
    for i = 1, 50 do keep[i] = { old[i][1] + r } end
    if r % 20 == 0 then collectgarbage("step") end
  end
  local s = 0
  for i = 1, 50 do s = s + old[i][1] + keep[i][1] end
  show(s)
end

-- Conditions with and / or, nil against false, and strings as constants.
do
  local v, r = { 1, false, "a", nil, 2.5, "b", {} }, { 0, 0, 0, 0, 0 }
  for i = 1, 1400 do
    local x = v[i % 7 + 1]
    local y = x or "none"
    if y == "none" then r[1] = r[1] + 1 end
    if x == nil then r[2] = r[2] + 1 elseif x == false then r[3] = r[3] + 1 end
    if x == "a" or x == 2.5 then r[4] = r[4] + 1 end
    if x and x ~= 1 then r[5] = r[5] + 1 end
  end
  show(table.unpack(r))
end

-- Hooks interrupt compiled loops.
do
  local hits = 0
  debug.sethook(function() hits = hits + 1 end, "", 1000)
  local n = 0
  for i = 1, 20000 do n = n + i end
  debug.sethook()
  show(n, hits > 10)
end

-- More live numbers than the CPU has registers.
do
  local a, b, c, d, e, f, g, h, i, j = 1, 2, 3, 4, 5, 6, 7, 8, 9, 10
  for k = 1, 500 do
    a = a + b; b = b ~ c; c = c + d; d = d - e; e = e + f; f = f ~ g
    g = g + h; h = h - i; i = i + j; j = j + k
  end
  show(a, b, c, d, e, f, g, h, i, j)
end

-- Code dropped while its function is still running.
do
  local f = load("local t = ... for i = 1, 500 do t[i] = i end return #t")
  local t = {}
  show(f(t)); f = nil; collectgarbage(); collectgarbage()
  show(#t)
end
print("end of types.lua")
