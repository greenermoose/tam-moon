-- Bugs in Lua 5.5.1 that later Lua commits fixed, in code that is hot.
-- The expected values are asserted, because every JIT mode runs the same
-- C code and could be wrong in the same way.

-- x - 0 keeps the sign of a negative zero, but x + 0 does not.
local function minus0(x)
    return x - 0
end

local function negative_zero(x)
    return x == 0 and 1 / x < 0
end

local count = 0
for i = 1, 1000 do
    if negative_zero(minus0(-0.0)) then
        count = count + 1
    end
end
assert(count == 1000)
assert(math.type(minus0(3)) == "integer" and minus0(3) == 3)
assert(minus0(2.5) == 2.5)
assert(not pcall(minus0, {}))

-- The same inside a loop that keeps its numbers in registers.
local z = -0.0
for i = 1, 5000 do
    z = z - 0
end
assert(negative_zero(z))
for i = 1, 5000 do
    z = z + 0
end
assert(not negative_zero(z))

-- The metamethod still sees the original 0.
local mt = { __sub = function(_, b) return b end }
local obj = setmetatable({}, mt)
for i = 1, 1000 do
    local r = obj - 0
    assert(math.type(r) == "integer" and r == 0)
end

-- A loop with a NaN in it runs no more than it should.
local NaN = 0 / 0
local function passes(from, to, step)
    local n = 0
    for _ = from, to, step do
        n = n + 1
        if n > 3 then break end
    end
    return n
end
for i = 1, 1000 do
    assert(passes(1, NaN, 1) == 0)
    assert(passes(1, NaN, -1) == 0)
    assert(passes(1.0, NaN, 1) == 0)
    assert(passes(1.0, NaN, -1) == 0)
    assert(passes(NaN, 1, 1) == 0)
    assert(passes(NaN, 1, -1) == 0)
    assert(passes(2, 1, NaN) == 0)
    assert(passes(1, 5, NaN) == 1)
    assert(passes(1, 3, 1) == 3)
    assert(passes(3.0, 1, -1) == 3)
end

-- A tail call replaces the count of arguments that __call added.
local function extra()
    return debug.getinfo(1, "t").extraargs
end
local plain = setmetatable({}, { __call = function() return extra() end })
local one = setmetatable({}, { __call = extra })
local two = setmetatable({}, { __call = one })
local function tail()
    return two()
end
for i = 1, 1000 do
    assert(plain() == 0)
    assert(tail() == 2)
end

-- A coroutine closes itself only where it could yield.
for i = 1, 300 do
    local co = coroutine.create(function()
        coroutine.close()
        error("not reached")
    end)
    assert(coroutine.resume(co))
    assert(coroutine.status(co) == "dead")
end
for i = 1, 300 do
    local co = coroutine.create(function()
        local guard <close> = setmetatable({}, {
            __close = function() coroutine.close() end,
        })
        coroutine.yield()
    end)
    assert(coroutine.resume(co))
    local ok, msg = coroutine.close(co)
    assert(not ok and msg:find("cannot close self", 1, true))
end

print("lua-fixes OK")
