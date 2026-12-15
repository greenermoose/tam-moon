-- tam-moon only
local ffi = require("ffi")

local function fi(x)
    return string.format("%d", tonumber(x))
end

local function status(name, f)
    local ok = pcall(f)
    print(name, ok)
    return ok
end

ffi.cdef[[
int getpid(void);
struct R1Holder { char *cp; const char *scp; void *vp; };
struct R1LD { long double d; int n; };
]]

-- Finding 5: repeated [?] new must not leak a type each time. The
-- arena uses malloc, so collectgarbage("count") cannot see it; RSS can.
local function rsskb()
    local fh = io.open("/proc/self/status")
    if fh == nil then
        return 0
    end
    for line in fh:lines() do
        local v = line:match("^VmRSS:%s*(%d+)")
        if v ~= nil then
            fh:close()
            return tonumber(v)
        end
    end
    fh:close()
    return 0
end

collectgarbage("collect")
collectgarbage("collect")
local rss0 = rsskb()
for i = 1, 400000 do
    local x = ffi.new("char[?]", 64)
    if x[0] == nil then
        error("bad vla")
    end
end
collectgarbage("collect")
collectgarbage("collect")
print("vla type no leak", rsskb() - rss0 < 8192)

-- Finding 8: casts to integer from an array and from nil.
local arr = ffi.new("int[2]")
local addr = ffi.cast("intptr_t", arr)
print("cast intptr from array", addr ~= 0,
      ffi.cast("intptr_t", arr) == addr)
print("cast uintptr from nil", fi(ffi.cast("uintptr_t", nil)))
print("cast uintptr from ffi.NULL", fi(ffi.cast("uintptr_t", ffi.NULL)))

-- Finding 14 (const names): a const error must name both types.
local rh = ffi.new("struct R1Holder")
local okc, errc = pcall(function()
    rh.cp = ffi.cast("const char *", "x")
end)
print("const drop rejected", not okc)
print("const error names differ",
      tostring(errc):find("cannot convert 'const char *' to 'char *'",
                          1, true) ~= nil)

-- Finding 14 (long double): refuse conversions, keep the layout.
print("long double sizeof", fi(ffi.sizeof("long double")))
status("long double new value",
       function() return ffi.new("long double", 1.5) end)
status("long double cast", function() return ffi.cast("long double", 1.5) end)
local ld = ffi.new("struct R1LD")
print("long double struct sizeof", fi(ffi.sizeof(ld)))
status("long double assign", function() ld.d = 1.5 end)
status("long double read", function() return ld.d end)

-- Finding 14 (uint64 range): 2^63 fits an unsigned 64-bit value, but
-- 2^64 does not (the plan's range rule, kept).
print("uint64 two63 accepted", fi(ffi.new("uint64_t[1]", 2^63)[0]))
status("uint64 from 2^64 float", function() return ffi.new("uint64_t", 2^64) end)

-- Finding 14 (metatable): protected, and metamethods check argument 1.
print("cdata metatable protected", getmetatable(arr) == "ffi")
status("metatable index bad arg",
       function()
           return debug.getmetatable(arr).__index(1, 2)
       end)
print("getmetatable is ffi string", type(getmetatable(arr)) == "string")

-- R2 finding 4: a library metatable must check its first argument.
ffi.cdef[[
extern int environ;
]]
status("lib metatable index bad arg",
       function()
           return debug.getmetatable(ffi.C).__index(5, "environ")
       end)
status("lib metatable newindex bad arg",
       function()
           return debug.getmetatable(ffi.C).__newindex(5, "environ", 1)
       end)
print("lib metatable protected", getmetatable(ffi.C) == "ffi")

-- R2 finding 1: a [?] source never copies into another array. The
-- source is larger than any slack around the destination, so a copy
-- that ignored the destination size would be seen by the sanitizer.
status("vla copy from vla",
       function()
           return ffi.new("int[?]", 2, ffi.new("int[?]", 1000, 7))
       end)
status("fixed copy from vla",
       function() return ffi.new("int[3]", ffi.new("int[?]", 2, 7)) end)

-- Finding 7: a trailing data[1] is read past its end (pointer.lua).
-- Any other char array still stops at its own end, unlike LuaJIT.
ffi.cdef[[
struct R1Mid { char a[1]; char b[7]; };
struct R1Tail4 { int n; char data[4]; };
]]
local raw = ffi.new("char[16]", "hello world")
print("string middle array bounded",
      ffi.string(ffi.cast("struct R1Mid *", raw).a))
print("string trailing [4] bounded",
      ffi.string(ffi.cast("struct R1Tail4 *", raw).data))

-- Finding 11 (void *): a Lua string is a const char *, so storing it
-- in void * drops const without a cast. A cast still works.
status("string to void ptr field", function() rh.vp = "hi" end)
print("cast string to void ptr", ffi.cast("void *", "hi") ~= nil)

print("end of r1")
