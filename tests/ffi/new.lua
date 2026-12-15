local ffi = require("ffi")

local function fi(x)
    local n = tonumber(x)
    if n == nil then
        n = x and 1 or 0
    end
    return string.format("%d", n)
end

local function ff(x)
    return string.format("%.17g", tonumber(x))
end

local function status(name, f)
    local ok = pcall(f)
    print(name, ok)
end

ffi.cdef[[
typedef struct { int x; double y; } Pair;
typedef struct { Pair p; int arr[3]; } Outer;
typedef union { int i; double d; } U;
typedef struct { struct { int v; } sin; int w; } HasInner;
typedef struct { struct { int v; } ; int w; } HasAnon;
enum Enew { ENA = 4, ENB };
struct IncNew;
]]

print("int default", fi(ffi.new("int")))
print("int init", fi(ffi.new("int", 42)))
print("int trunc float", fi(ffi.new("int", 5.7)))
print("int8 wrap", fi(ffi.new("int8_t", 300)))
print("uint8 neg", fi(ffi.new("uint8_t", -1)))
print("int64", fi(ffi.new("int64_t", 2^40)))
print("uint32 max", fi(ffi.new("uint32_t", 4294967295)))
print("float", ff(ffi.new("float", 1.5)))
print("double from int", ff(ffi.new("double", 3)))
print("bool true", fi(ffi.new("bool", true)))
print("bool zero", fi(ffi.new("bool", 0)))
print("bool default", fi(ffi.new("bool")))
print("enum", fi(ffi.new("enum Enew", 9)))
print("enum name val", fi(ffi.new("enum Enew", "ENA")))

local p = ffi.new("Pair")
print("struct zero", fi(p.x), ff(p.y))
p.x = 7
p.y = 2.5
print("struct fields", fi(p.x), ff(p.y))
print("struct positional", fi(ffi.new("Pair", 3, 4.5).x),
      ff(ffi.new("Pair", 3, 4.5).y))
local pt = ffi.new("Pair", {11, 12.5})
print("struct table", fi(pt.x), ff(pt.y))
local pn = ffi.new("Pair", {y = 9.5, x = 6})
print("struct named", fi(pn.x), ff(pn.y))

local o = ffi.new("Outer")
o.p.x = 21
o.arr[1] = 33
print("nested", fi(o.p.x), fi(o.arr[1]))
local hi = ffi.new("HasInner")
hi.sin.v = 5
print("inner", fi(hi.sin.v))
local ha = ffi.new("HasAnon")
ha.v = 8
print("anon member", fi(ha.v))

local u = ffi.new("U", 7)
print("union first", fi(u.i))
local un = ffi.new("U", {d = 1.25})
print("union named", ff(un.d))

local a = ffi.new("int[3]")
print("array zero", fi(a[0]), fi(a[2]))
local at = ffi.new("int[3]", {10, 20, 30})
print("array table", fi(at[0]), fi(at[1]), fi(at[2]))
local af = ffi.new("int[3]", 7)
print("array fill scalar", fi(af[0]), fi(af[1]), fi(af[2]))
local a1 = ffi.new("int[3]", {9})
print("array fill one table", fi(a1[0]), fi(a1[1]), fi(a1[2]))
local am = ffi.new("int[3]", 1, 2, 3)
print("array multi", fi(am[0]), fi(am[1]), fi(am[2]))
local ac = ffi.new("char[8]", "hi")
print("char array string", ffi.string(ac))
local as = ffi.new("Pair[2]", {{1, 2}, {3, 4}})
print("array of struct", fi(as[0].x), fi(as[1].y))
local av = ffi.new("int[?]", 4, 6)
print("vla size", fi(ffi.sizeof(av)), fi(av[3]))
print("vla zero size", fi(ffi.sizeof(ffi.new("int[?]", 0))))

print("sizeof cdata", fi(ffi.sizeof(p)))
print("sizeof member array", fi(ffi.sizeof(o.arr)))
print("sizeof ptr", fi(ffi.sizeof(ffi.cast("int *", at))))

print("cast int trunc", fi(ffi.cast("int", 9.9)))
print("cast double", ff(ffi.cast("double", 2)))
print("cast int from bool", fi(ffi.cast("int", true)))
local cp = ffi.cast("int *", at)
print("cast ptr deref", fi(cp[1]))
print("cast back eq", ffi.cast("void *", cp) == ffi.cast("void *", at))
print("cast char ptr", ffi.string(ffi.cast("const char *", "word")))

status("new incomplete", function() return ffi.new("struct IncNew") end)
status("new scalar extra", function() return ffi.new("int", 1, 2) end)
status("new scalar table", function() return ffi.new("int", {1}) end)
status("new vla negative", function() return ffi.new("int[?]", -1) end)
status("new vla table count", function() return ffi.new("int[?]", {1, 2}) end)
status("new struct extra", function() return ffi.new("Pair", 1, 2, 3) end)
status("new union extra", function() return ffi.new("U", 1, 2.0) end)
status("new int string", function() return ffi.new("int", "xx") end)
status("new ptr from int", function() return ffi.new("int *", 5) end)
status("new ptr from double ptr",
       function()
           local d = ffi.new("double[1]")
           return ffi.new("int *", ffi.cast("double *", d))
       end)

print("end of new")
