-- Finalizers (__gc) and <close> (__close) ordering in hot code.

-- Deterministic <close> LIFO order across normal exit, break, return, goto, error.
local events = {}
local function make_guard(name)
    return setmetatable({}, {
        __close = function(_, err)
            events[#events + 1] = name .. ":" .. tostring(err ~= nil)
        end,
    })
end

local function close_modes(mode)
    local outer <close> = make_guard("outer")
    assert(outer ~= nil)
    if mode == "return" then
        local inner <close> = make_guard("inner")
        assert(inner ~= nil)
        return "ret"
    elseif mode == "break" then
        for _ = 1, 3 do
            local loopg <close> = make_guard("loop")
            assert(loopg ~= nil)
            break
        end
        return "brk"
    elseif mode == "goto" then
        do
            local gotog <close> = make_guard("goto")
            assert(gotog ~= nil)
            goto done
        end
        ::done::
        return "gt"
    elseif mode == "error" then
        local errg <close> = make_guard("err")
        assert(errg ~= nil)
        error("fail-close", 0)
    end
    return "norm"
end

for i = 1, 300 do
    events = {}
    assert(close_modes("norm") == "norm")
    assert(table.concat(events, ",") == "outer:false")

    events = {}
    assert(close_modes("return") == "ret")
    assert(table.concat(events, ",") == "inner:false,outer:false")

    events = {}
    assert(close_modes("break") == "brk")
    assert(table.concat(events, ",") == "loop:false,outer:false")

    events = {}
    assert(close_modes("goto") == "gt")
    assert(table.concat(events, ",") == "goto:false,outer:false")

    events = {}
    local ok, e = pcall(close_modes, "error")
    assert(not ok and e == "fail-close")
    assert(table.concat(events, ",") == "err:true,outer:true")
    assert(i > 0)
end

-- __gc reverse creation order and resurrection.
collectgarbage("collect")
local gc_order = {}
local resurrected = nil
do
    local mt = {
        __gc = function(self)
            gc_order[#gc_order + 1] = self.id
            if self.revive then
                self.revive = false
                resurrected = self
            end
        end,
    }
    local a = setmetatable({ id = 1 }, mt)
    local b = setmetatable({ id = 2, revive = true }, mt)
    local c = setmetatable({ id = 3 }, mt)
    assert(a and b and c)
end
collectgarbage("collect")
assert(table.concat(gc_order, ",") == "3,2,1")
assert(resurrected ~= nil and resurrected.id == 2)
-- Finalizer is not called a second time after resurrection.
resurrected = nil
collectgarbage("collect")
assert(table.concat(gc_order, ",") == "3,2,1")

print("finalizers", table.concat(gc_order, ","), "OK")
