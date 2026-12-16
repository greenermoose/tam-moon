-- Error handling, pcall/xpcall, assert, stack overflow, and <close> unwind.

local function raise_obj(obj)
    error(obj, 0)
end

local function sum_assert(a, b, c)
    return assert(a, b, c)
end

local function level_inner(lvl)
    error("level-err", lvl)
end

local function level_outer(lvl)
    return level_inner(lvl)
end

-- Hot pcall/assert/error-object loops.
local ok_count = 0
local err_count = 0
for i = 1, 500 do
    local a, b, c = sum_assert(i, i + 1, i + 2)
    assert(a == i and b == i + 1 and c == i + 2)
    ok_count = ok_count + 1

    local ok1, e1 = pcall(raise_obj, "msg-" .. i)
    assert(not ok1 and e1 == "msg-" .. i)

    local tag = { code = i }
    local ok2, e2 = pcall(raise_obj, tag)
    assert(not ok2 and e2 == tag and e2.code == i)

    local ok3, e3 = pcall(raise_obj, i * 3)
    assert(not ok3 and e3 == i * 3)

    local ok4, e4 = pcall(raise_obj, nil)
    assert(not ok4 and e4 == "<no error object>")
    err_count = err_count + 4
end

-- Error levels.
local ok0, e0 = pcall(level_outer, 0)
assert(not ok0 and e0 == "level-err")
local ok1, e1 = pcall(level_outer, 1)
assert(not ok1 and type(e1) == "string" and e1:find("level-err", 1, true))
local ok2, e2 = pcall(level_outer, 2)
assert(not ok2 and type(e2) == "string" and e2:find("level-err", 1, true))

-- xpcall message handler and nested pcall.
local xp_hits = 0
local function handler(err)
    xp_hits = xp_hits + 1
    return "handled:" .. tostring(err)
end
for i = 1, 300 do
    local ok, res = xpcall(function(x)
        if x % 2 == 0 then
            error("even-" .. x, 0)
        end
        return x * 10
    end, handler, i)
    if i % 2 == 0 then
        assert(not ok and res == "handled:even-" .. i)
    else
        assert(ok and res == i * 10)
    end
end

-- <close> unwind on error in hot function.
local unwind_log = {}
local function with_close_error(i)
    local a <close> = setmetatable({}, {
        __close = function(_, err)
            unwind_log[#unwind_log + 1] = "a:" .. tostring(err ~= nil)
        end,
    })
    local b <close> = setmetatable({}, {
        __close = function(_, err)
            unwind_log[#unwind_log + 1] = "b:" .. tostring(err ~= nil)
        end,
    })
    if i % 50 == 0 then
        error("boom", 0)
    end
    return a ~= b
end
local closed_errs = 0
for i = 1, 300 do
    local ok = pcall(with_close_error, i)
    if not ok then
        closed_errs = closed_errs + 1
    end
end
assert(closed_errs == 6)
assert(#unwind_log == 600)
assert(unwind_log[99] == "b:true" and unwind_log[100] == "a:true")
assert(unwind_log[101] == "b:false" and unwind_log[102] == "a:false")

-- Stack overflow recovery.
local function recurse(n)
    return 1 + recurse(n + 1)
end
local ok_so, err_so = pcall(recurse, 0)
assert(not ok_so and type(err_so) == "string" and err_so:find("stack overflow", 1, true))

print("errors", ok_count, err_count, xp_hits, closed_errs, #unwind_log)
