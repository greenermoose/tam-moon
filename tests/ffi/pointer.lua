local ffi = require("ffi")

local function fi(x)
    return string.format("%d", tonumber(x))
end

local function status(name, f)
    local ok = pcall(f)
    print(name, ok)
end

local function shaped(x)
    local s = tostring(x)
    return s:sub(1, 6) == "cdata<" and s:match(": 0x%x+$") ~= nil
end

ffi.cdef[[
typedef struct { int v; double w; } Pt;
typedef struct { Pt pt[2]; const int cv; int arr[3]; } Bag;
void free(void *);
int abs(int);
]]

local a = ffi.new("int[4]", {10, 20, 30, 40})
local p = ffi.cast("int *", a)
print("decay deref", fi(p[0]), fi(p[2]))
p[1] = 99
print("ptr write seen in array", fi(a[1]))
print("ptr plus deref", fi((p + 2)[0]))
print("int plus ptr deref", fi((1 + p)[0]))
print("ptr minus deref", fi((p + 3 - 1)[0]))
print("ptr diff", fi((p + 3) - p))
print("array arith deref", fi((a + 1)[0]))
print("array diff", fi((a + 2) - a))
print("ptr lt", p < p + 1)
print("ptr le self", p <= p)
print("ptr not lt self", p < p)
print("ptr eq array", p == a)
print("ptr eq self plus", p == p)
print("ptr ne next", p == p + 1)
print("array eq ptr", a == ffi.cast("int *", a))
print("index float key", fi(a[1.0]), fi(a[1.9]))
local nbuf = ffi.new("int[2]")
local na = ffi.cast("int *", nbuf + 1)
na[-1] = 5
print("negative index", fi(na[-1]))

local bag = ffi.new("Bag")
bag.pt[1].v = 17
print("nested array struct", fi(bag.pt[1].v))
local bp = ffi.cast("Pt *", bag.pt)
print("ptr to struct array", fi(bp[1].v))
print("ptr member", fi(bp.v))
bp.v = 4
print("ptr member write", fi(bag.pt[0].v))

print("tostring ptr shape", shaped(p))
print("tostring array shape", shaped(a))
print("tostring struct shape", shaped(bag))

local buf = ffi.new("char[8]")
ffi.copy(buf, "hello")
print("copy string plus zero", fi(buf[5]), ffi.string(buf))
ffi.copy(buf, "WORLD", 3)
ffi.copy(buf, "hi", 3)
print("copy len plus zero", fi(buf[2]), ffi.string(buf, 2))
print("copy len", ffi.string(buf, 3))
local src = ffi.new("char[4]")
ffi.copy(src, "xy")
ffi.copy(buf, ffi.cast("void *", src), 2)
print("copy from ptr", ffi.string(buf, 2))
print("string with len", ffi.string(buf, 4))
print("string arg itself", ffi.string("plain"))
print("string nil len ptr",
      ffi.string(ffi.cast("const char *", "word"), nil))
print("string nil len arg", ffi.string("plain", nil))
print("void ptr lt", ffi.cast("void *", p) < ffi.cast("void *", p + 1))
ffi.fill(buf, 3, 65)
print("fill", fi(buf[0]), fi(buf[2]))
ffi.fill(buf, 2)
print("fill default zero", fi(buf[1]))
print("string int array len",
      ffi.string(ffi.new("int[1]", 0x4241), 2))

print("errno initial", fi(ffi.errno()))
print("errno set returns old", fi(ffi.errno(42)))
print("errno now", fi(ffi.errno()))
ffi.errno(0)

status("void ptr index",
       function() return ffi.cast("void *", a)[0] end)
status("void ptr member",
       function() return ffi.cast("void *", bag).pt end)
status("void ptr add",
       function() return ffi.cast("void *", a) + 1 end)
status("void ptr sub",
       function() return ffi.cast("void *", a) - ffi.cast("void *", a) end)
status("struct int index", function() return bag.pt[0][1] end)
status("struct unknown member", function() return bag.zzz end)
status("struct unknown member write", function() bag.zzz = 1 end)
status("array string key", function() return a.x end)
status("ptr bool key", function() return a[true] end)
status("ptr diff type sub",
       function()
           return ffi.cast("int *", a) - ffi.cast("double *", a)
       end)
status("ptr compare diff type",
       function()
           return ffi.cast("int *", a) < ffi.cast("double *", a)
       end)
status("struct compare", function() return bag < bag end)
status("struct plus int", function() return bag + 1 end)
status("int minus ptr", function() return 1 - p end)
status("cast void ptr from C free",
       function() return ffi.cast("void *", ffi.C.free) end)
status("cast funptr from C abs",
       function() return ffi.cast("void (*)(void *)", ffi.C.abs) end)
status("cast int ptr from C abs",
       function() return ffi.cast("int *", ffi.C.abs) end)
status("cast void ptr from lua func",
       function() return ffi.cast("void *", function() end) end)
status("length of array", function() return #a end)
status("write const field", function() bag.cv = 1 end)
status("write through const ptr",
       function()
           local cp = ffi.cast("const int *", a)
           cp[0] = 1
       end)
status("write const elem ptr struct",
       function()
           local cp = ffi.cast("const Pt *", bag.pt)
           cp.v = 1
       end)
status("string of int ptr no len", function() return ffi.string(a) end)
status("string of struct", function() return ffi.string(bag) end)
status("copy to int", function() ffi.copy(5, "x") end)
status("fill zero", function() ffi.fill(buf, 0, 65) end)

-- References keep their parents alive.
ffi.cdef[[
typedef struct { struct { int v; } sin; int arr[2]; } Holder;
]]
local refs = {}
local holders = {}
for i = 1, 10000 do
    local function make(n)
        local h = ffi.new("Holder")
        h.sin.v = n
        h.arr[0] = n
        h.arr[1] = n + 1
        return h
    end
    local h = make(i)
    holders[i] = h
    if i % 2 == 0 then
        refs[i] = h.sin
    else
        refs[i] = h.arr
    end
    if i % 250 == 0 then
        collectgarbage()
    end
end
collectgarbage()
print("refs kept", fi(refs[1][0]), fi(refs[2].v), fi(refs[9999][0]),
      fi(refs[10000].v))

ffi.cdef[[
typedef struct { int n; char data[1]; } Tail1;
typedef struct { int n; char data[0]; } Tail0;
typedef struct { int n; struct { short k; char data[1]; }; } TailAnon;
]]
local raw = ffi.new("char[32]")
ffi.copy(raw + 4, "hello")
print("string trailing [1]", ffi.string(ffi.cast("Tail1 *", raw).data))
print("string trailing [1] by value",
      ffi.string(ffi.cast("Tail1 *", raw)[0].data))
print("string trailing [0]", ffi.string(ffi.cast("Tail0 *", raw).data))
print("string trailing anonymous",
      ffi.string(ffi.cast("TailAnon *", raw).data))
print("string trailing with len",
      ffi.string(ffi.cast("Tail1 *", raw).data, 4))

print("end of pointer")
