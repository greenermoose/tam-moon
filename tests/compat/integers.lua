-- Integer boundaries, 64-bit wraparound, bitwise operators, and numeric edge cases.

local MAX = math.maxinteger
local MIN = math.mininteger

local function wrap_ops(a, b)
    return a + 1, b - 1, -b, b // -1, b % -1
end

local function bit_ops(x, n)
    return (x & 0xff00ff00) | (~x & 0x00ff00ff),
           (x << n), (x >> n), (x << -n), (x >> -n)
end

local function div_mod(a, b)
    return a // b, a % b
end

for _ = 1, 400 do
    local p1, m1, negm, q, r = wrap_ops(MAX, MIN)
    assert(p1 == MIN and math.type(p1) == "integer")
    assert(m1 == MAX and math.type(m1) == "integer")
    assert(negm == MIN and math.type(negm) == "integer")
    assert(q == MIN and r == 0)

    local q1, r1 = div_mod(-7, 3)
    assert(q1 == -3 and r1 == 2)
    local q2, r2 = div_mod(7, -3)
    assert(q2 == -3 and r2 == -2)
    local q3, r3 = div_mod(-7, -3)
    assert(q3 == 2 and r3 == -1)

    local mixed, shl, shr, shl_neg, shr_neg = bit_ops(0x123456789abcdef0, 4)
    assert(mixed == 0x9a43de0f)
    assert(shl == 0x23456789abcdef00)
    assert(shr == 0x0123456789abcdef)
    assert(shl_neg == shr and shr_neg == shl)

    local _, z1, z2, z3, z4 = bit_ops(-1, 64)
    assert(z1 == 0 and z2 == 0 and z3 == 0 and z4 == 0)
    local _, z5, z6 = bit_ops(-1, 100)
    assert(z5 == 0 and z6 == 0)
end

-- Division and modulo by zero raise errors.
local ok_div, err_div = pcall(div_mod, 10, 0)
assert(not ok_div and err_div:find("divide by zero", 1, true))
local ok_mod, err_mod = pcall(function(a, b) return a % b end, 10, 0)
assert(not ok_mod and err_mod:find("n%0", 1, true))

-- Boundary integer for-loops.
local up = 0
for i = MAX - 5, MAX do
    up = up + 1
    assert(math.type(i) == "integer")
end
local down = 0
for i = MIN + 5, MIN, -1 do
    down = down + 1
    assert(math.type(i) == "integer")
end
assert(up == 6 and down == 6)

-- NaN comparisons, math.ult, math.tointeger, tonumber bases.
local nan = 0 / 0
local nan_checks = 0
for _ = 1, 400 do
    assert(not (nan == nan))
    assert(not (nan < 0) and not (nan > 0) and not (nan <= 0) and not (nan >= 0))
    assert(math.ult(0, MAX))
    assert(math.ult(MAX, MIN))
    assert(not math.ult(MIN, MAX))
    assert(math.tointeger(42.0) == 42 and math.tointeger(42.5) == nil)
    assert(tonumber("7fffffffffffffff", 16) == MAX)
    assert(tonumber("101010", 2) == 42)
    nan_checks = nan_checks + 1
end

print("integers", MAX, MIN, up, down, nan_checks)
