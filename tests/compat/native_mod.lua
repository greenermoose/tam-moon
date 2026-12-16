-- Native Lua 5.5 C module loaded via LUA_CPATH_5_5 from a separate cwd.

local nm = require("native_mod")

-- Hot C calls.
local total = 0
for i = 1, 400 do
    total = nm.add(total, i)
end
assert(total == 80200)

-- C closure with upvalue in hot loop.
local c = nm.make_counter(10)
local last = 0
for i = 1, 300 do
    last = c(i % 5)
end
assert(last == 610)

-- C calling back into a Lua function (compiled Lua -> C -> Lua).
local function triple(x)
    return x * 3 + 1
end
local cb_acc = 0
for i = 1, 300 do
    cb_acc = cb_acc + nm.call_lua(triple, i)
end
assert(cb_acc == 135750)

-- C-side luaL_error caught by Lua pcall.
local ok, err = pcall(nm.fail, "native-err")
assert(not ok and type(err) == "string" and err:find("native-err", 1, true))

-- Native userdata __index, __close, and __gc.
local log = {}
do
    local b1 <close> = nm.new_box(1, log)
    local b2 <close> = nm.new_box(2, log)
    for _ = 1, 300 do
        assert(b1:get() == 1 and b2:get() == 2)
    end
end
collectgarbage("collect")
assert(table.concat(log, ",") == "close:2,close:1,gc:2,gc:1")

print("native_mod", total, last, cb_acc, table.concat(log, ","))
