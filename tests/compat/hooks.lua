-- Debug hooks (call, return, line, count) and stack inspection in hot code.

local function work(n)
    local s = 0
    for i = 1, n do
        s = s + i
    end
    return s
end

-- Warm up so the function compiles under -jon before installing hooks.
for _ = 1, 300 do
    assert(work(10) == 55)
end

-- Call and return hooks.
local calls, rets = 0, 0
debug.sethook(function(ev)
    if ev == "call" then
        calls = calls + 1
    elseif ev == "return" then
        rets = rets + 1
    end
end, "cr")
local sum = 0
for _ = 1, 50 do
    sum = sum + work(5)
end
debug.sethook()
assert(sum == 750)
assert(calls >= 50 and rets >= 50)

-- Line hook.
local lines = 0
debug.sethook(function(ev)
    if ev == "line" then
        lines = lines + 1
    end
end, "l")
assert(work(10) == 55)
debug.sethook()
assert(lines > 10)

-- Count hook.
local counts = 0
debug.sethook(function(ev)
    if ev == "count" then
        counts = counts + 1
    end
end, "", 20)
assert(work(200) == 20100)
debug.sethook()
assert(counts > 0)

-- Hook raising an error is caught by pcall.
local ok_h, err_h = pcall(function()
    debug.sethook(function()
        debug.sethook()
        error("hook-abort", 0)
    end, "l")
    return work(5)
end)
debug.sethook()
assert(not ok_h and err_h == "hook-abort")

-- getlocal / setlocal / getupvalue / getinfo.
local up = 10
local function inspect_me(x)
    local y = x + up
    local n1, v1 = debug.getlocal(1, 1)
    assert(n1 == "x" and v1 == x)
    local n2, v2 = debug.getlocal(1, 2)
    assert(n2 == "y" and v2 == y)
    assert(debug.setlocal(1, 2, y + 7) == "y")
    local info = debug.getinfo(1, "nuS")
    assert(info.nparams == 1 and info.nups >= 1)
    return y
end
for i = 1, 300 do
    assert(inspect_me(i) == i + 17)
end
local uname, uval = debug.getupvalue(inspect_me, 1)
assert(uname == "up" and uval == 10)

print("hooks", sum, calls, rets, lines, counts, uname, uval)
