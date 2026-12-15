-- ffi.gc finalizers, shared with luajit.
local ffi = require("ffi")
local log = {}
local function note(s)
    log[#log + 1] = s
end

-- The finalizer receives the cdata being collected.
local a = ffi.new("int[1]", {7})
print("gc returns cdata", ffi.gc(a, function(x)
    note("a=" .. x[0])
end) == a)
print("still works", a[0])
a = nil
collectgarbage()
collectgarbage()
print("log1", table.concat(log, ","))

-- ffi.gc(cdata, nil) removes the finalizer.
print("gc needs two arguments", (pcall(ffi.gc, ffi.new("int[1]"))))
local b = ffi.new("int[1]", {9})
ffi.gc(b, function(x) note("should not run") end)
print("gc nil returns cdata", ffi.gc(b, nil) == b)
b = nil
collectgarbage()
collectgarbage()
print("log2", table.concat(log, ","))

-- Setting a new finalizer replaces the old one.
local c = ffi.new("int[1]", {11})
ffi.gc(c, function(x) note("old") end)
ffi.gc(c, function(x) note("new=" .. x[0]) end)
c = nil
collectgarbage()
collectgarbage()
print("log3", table.concat(log, ","))

-- A finalizer on a pointer cdata.
local p = ffi.new("int *[1]")
ffi.gc(p, function(x) note("ptr") end)
p = nil
collectgarbage()
collectgarbage()
print("log4", table.concat(log, ","))

-- An error in a finalizer becomes a warning; collection goes on.
local d = ffi.new("int[1]", {13})
ffi.gc(d, function(x) error("boom in finalizer") end)
d = nil
collectgarbage()
print("after finalizer error")
collectgarbage()
print("log5", table.concat(log, ","))

print("end of gc")
