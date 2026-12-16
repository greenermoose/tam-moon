-- Coroutines: yield across hot loops, wrap, status, isyieldable, close, errors.

local function producer(limit)
    local acc = 0
    for i = 1, limit do
        acc = acc + i
        if i % 50 == 0 then
            coroutine.yield(i, acc)
        end
    end
    return acc
end

local co = coroutine.create(producer)
assert(coroutine.status(co) == "suspended")
local yielded = 0
local last_acc = 0
while true do
    local ok, a, b = coroutine.resume(co, 500)
    assert(ok)
    if coroutine.status(co) == "dead" then
        last_acc = a
        break
    end
    yielded = yielded + 1
    assert(a == yielded * 50 and b == (a * (a + 1)) // 2)
end
assert(yielded == 10 and last_acc == 125250)

-- Resuming a dead coroutine returns false and message.
local ok_dead, err_dead = coroutine.resume(co)
assert(not ok_dead and err_dead == "cannot resume dead coroutine")

-- coroutine.wrap with hot loop.
local gen = coroutine.wrap(function()
    for i = 1, 400 do
        coroutine.yield(i * i)
    end
    return -1
end)
local sq_sum = 0
for i = 1, 400 do
    local v = gen()
    assert(v == i * i)
    sq_sum = sq_sum + v
end
assert(gen() == -1)

-- coroutine.isyieldable and <close> on coroutine.close.
assert(not coroutine.isyieldable())
local closed_events = {}
local c2 = coroutine.create(function()
    assert(coroutine.isyieldable())
    local g <close> = setmetatable({}, {
        __close = function(_, err)
            closed_events[#closed_events + 1] = tostring(err)
        end,
    })
    for i = 1, 300 do
        if i == 150 then
            coroutine.yield("paused", g ~= nil)
        end
    end
end)
local ok2, tag, flag = coroutine.resume(c2)
assert(ok2 and tag == "paused" and flag == true)
assert(coroutine.status(c2) == "suspended")
local okc, errc = coroutine.close(c2)
assert(okc and errc == nil)
assert(coroutine.status(c2) == "dead")
assert(#closed_events == 1 and closed_events[1] == "nil")

-- Error inside coroutine runs <close> with error object.
local c3 = coroutine.create(function()
    local g <close> = setmetatable({}, {
        __close = function(_, err)
            closed_events[#closed_events + 1] = "err:" .. tostring(err)
        end,
    })
    assert(g ~= nil)
    error("co-fail", 0)
end)
local ok3, err3 = coroutine.resume(c3)
assert(not ok3 and err3 == "co-fail")
assert(coroutine.status(c3) == "dead")
local okc3, errc3 = coroutine.close(c3)
assert(not okc3 and errc3 == "co-fail")
assert(#closed_events == 2 and closed_events[2] == "err:co-fail")

-- Self-close at a yieldable point.
local self_closed = 0
for _ = 1, 300 do
    local cs = coroutine.create(function()
        coroutine.close()
        error("unreachable")
    end)
    assert(coroutine.resume(cs))
    assert(coroutine.status(cs) == "dead")
    self_closed = self_closed + 1
end

print("coroutines", yielded, last_acc, sq_sum, #closed_events, self_closed)
