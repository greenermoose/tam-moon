-- R2 finding 7: measure ffi.C lookup speed here, not in make test.
-- Prints both times and asserts nothing, so a busy machine cannot
-- fail a test. Run under tam-moon or Lua 5.5 with ffi.
local ffi = require("ffi")
ffi.cdef[[int getpid(void);]]

local function via()
    local s = 0
    for _ = 1, 300000 do s = s + ffi.C.getpid() end
    return s
end

local localfn = ffi.C.getpid
local function direct()
    local s = 0
    for _ = 1, 300000 do s = s + localfn() end
    return s
end

local function timed(f)
    local best = math.huge
    for _ = 1, 3 do
        local t0 = os.clock()
        f()
        local dt = os.clock() - t0
        if dt < best then best = dt end
    end
    return best
end

local tv = timed(via)
local td = timed(direct)
print(("via ffi.C %.4f direct %.4f ratio %.2f"):format(tv, td, tv / td))
