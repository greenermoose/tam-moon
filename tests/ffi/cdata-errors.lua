-- tam-moon only
local ffi = require("ffi")

local function fi(x)
    return string.format("%d", tonumber(x))
end

local function status(name, f)
    local ok, err = pcall(f)
    print(name, ok)
    return ok, err
end

ffi.cdef[[
typedef struct { int i; uint64_t u; char buf[8]; int *p; double d; } Errs;
typedef void (*ErrCB)(int);
]]

status("typeof", function() return ffi.typeof("int") end)
status("metatype", function() return ffi.metatype("int", {}) end)
status("istype", function() return ffi.istype("int", 1) end)

local s = ffi.new("Errs")
status("int from nan", function() s.i = 0 / 0 end)
status("int from huge float", function() s.i = 2^70 end)
status("uint64 from huge float", function() s.u = 2^64 end)
status("int from inf", function() s.i = math.huge end)
status("double from bool", function() s.d = true end)
status("double new from bool", function() return ffi.new("double", true) end)
print("int64 neg two63 ok", fi(ffi.new("int64_t", -2^63)))

status("char array exact fits", function() s.buf = "12345678" end)
status("char array fits with zero", function() s.buf = "1234567" end)
print("char array read back", ffi.string(s.buf))
status("char array longer truncated",
       function() s.buf = "123456789abcdef" end)
print("char array truncated read", ffi.string(s.buf, 8))

print("null ptr is nil", ffi.new("int *") == nil)
print("cast zero ptr is nil", ffi.cast("int *", 0) == nil)
print("null eq ffi NULL field", ffi.new("int *") == ffi.NULL)
print("nonnull ptr not nil", ffi.new("int[1]") == nil)
s.p = nil
print("stored nil reads nil", s.p == nil)
local a = ffi.new("int[1]", 3)
s.p = a
print("stored ptr reads back", s.p[0] == 3)

print("scalar new is number", type(ffi.new("int", 1)))
print("scalar cast is integer", math.type(ffi.cast("int64_t", 3)))
print("uint64 wraps negative", fi(ffi.new("uint64_t", -1)))
s.u = -1
print("uint64 field wraps", fi(s.u))

status("string of nil", function() return ffi.string(nil) end)
status("string of void ptr no len",
       function()
           local b = ffi.new("char[4]")
           return ffi.string(ffi.cast("void *", b))
       end)
print("string of void ptr with len", ffi.string(ffi.cast("void *", a), 4))
status("func ptr from lua function",
       function() return ffi.new("ErrCB", function() end) end)
-- These write past a nominal char[8]; the buffer is large enough
-- for them (R2 finding 8).
local ob = ffi.new("char[16]")
status("copy past array", function() ffi.copy(ob, "12345678") end)
status("copy len past array", function() ffi.copy(ob, "123456789", 9) end)
status("fill past array", function() ffi.fill(ob, 9) end)
status("copy from short string", function() ffi.copy(s.buf, "hi", 5) end)
status("fill negative", function() ffi.fill(s.buf, -1) end)
status("copy negative", function() ffi.copy(s.buf, "hi", -1) end)

local ok, err = status("convert message", function() s.i = "x" end)
print("message names types",
      tostring(err):find("cannot convert 'string' to 'int'", 1, true) ~= nil)
local ok2, err2 = status("convert ptr message", function() s.p = 5 end)
print("ptr message names types",
      tostring(err2):find("cannot convert 'number' to 'int *'", 1, true)
      ~= nil)
print("eq other userdata", a == io.stdout)
print("eq nil false for nonnull", a == nil)

-- References keep short-lived parents alive (user value 1).
ffi.cdef[[
typedef struct { struct { int v; } sin; int arr[2]; } ErrHolder;
]]
local refs = {}
for i = 1, 10000 do
    local function make(n)
        local h = ffi.new("ErrHolder")
        h.sin.v = n
        h.arr[0] = n
        return h
    end
    if i % 2 == 0 then
        refs[i] = make(i).sin
    else
        refs[i] = make(i).arr
    end
    if i % 250 == 0 then
        collectgarbage()
    end
end
collectgarbage()
print("refs survive parents", fi(refs[1][0]), fi(refs[2].v),
      fi(refs[9999][0]), fi(refs[10000].v))

print("end of cdata-errors")
