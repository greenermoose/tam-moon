local ffi = require("ffi")

local function fi(x)
    return string.format("%d", tonumber(x))
end

local function ff(x)
    return string.format("%.17g", tonumber(x))
end

local function status(name, f)
    local ok = pcall(f)
    print(name, ok)
end

ffi.cdef[[
enum Econv { ECA = 3, ECB = 7 };
typedef struct {
    int i;
    unsigned char uc;
    int64_t i64;
    float f;
    double d;
    bool b;
    enum Econv e;
    int *ip;
    const int *cip;
    const char *scp;
    char *cp;
    const uint8_t *up;
    void *vp;
    char buf[8];
    int arr[2];
} Conv;
typedef struct { int v; } OneConv;
typedef struct { OneConv one; int *p; } HasOne;
enum NegC { NCM = -1 };
typedef struct { enum NegC e; unsigned *up; char *cp; } NegHolder;
]]

local s = ffi.new("Conv")

s.i = 4000000000
print("int wrap", fi(s.i))
s.i = 3.9
print("int from float", fi(s.i))
s.i = true
print("int from bool", fi(s.i))
status("int from string", function() s.i = "5" end)
status("int from table", function() s.i = {} end)
status("int from nil", function() s.i = nil end)
status("int from struct", function() s.i = ffi.new("OneConv") end)

s.uc = 300
print("uchar wrap", fi(s.uc))
s.uc = -1
print("uchar neg", fi(s.uc))
s.i64 = 2^62
print("int64 from float", fi(s.i64))
status("int64 from string", function() s.i64 = "5" end)

s.f = 3
print("float from int", ff(s.f))
s.d = 1.25
print("double", ff(s.d))
status("double from string", function() s.d = "1.5" end)
status("float from table", function() s.f = {} end)

s.b = 2
print("bool from number", s.b)
s.b = 0
print("bool from zero", s.b)
s.b = true
print("bool from bool", s.b)
status("bool from string", function() s.b = "x" end)
status("bool from table", function() s.b = {} end)

s.e = 7
print("enum from int", fi(s.e))
s.e = "ECA"
print("enum from name", fi(s.e))
status("enum from bad name", function() s.e = "NOPE" end)

local nums = ffi.new("int[2]", {5, 6})
s.ip = nums
print("int ptr from array", fi(s.ip[1]))
s.ip = ffi.cast("int *", nums + 1)
print("int ptr from elem", fi(s.ip[0]))
status("int ptr from double ptr",
       function()
           local d = ffi.new("double[1]")
           s.ip = ffi.cast("double *", d)
       end)
status("int ptr from int", function() s.ip = 5 end)
status("int ptr from string", function() s.ip = "abc" end)
status("int ptr from const ptr",
       function() s.ip = ffi.cast("const int *", nums) end)
s.ip = ffi.cast("int *", ffi.cast("const int *", nums))
print("int ptr cast from const", fi(s.ip[0]))
status("cast int ptr from int ok check",
       function()
           local q = ffi.cast("int *", 0)
           return q
       end)
print("cast to void ptr", ffi.cast("void *", nums) ~= nil)
s.vp = ffi.cast("double *", ffi.new("double[1]"))
print("void ptr from double ptr", s.vp ~= nil)
status("void ptr from int", function() s.vp = 5 end)

s.scp = "hello"
print("const char ptr from string", ffi.string(s.scp))
status("char ptr from string", function() s.cp = "hello" end)
s.up = "bytes"
print("const uint8 ptr from string", ffi.string(s.up, 3))
status("int ptr from const char ptr",
       function() s.ip = ffi.cast("const char *", "x") end)

local h = ffi.new("HasOne")
h.p = nums
print("struct ptr field", fi(h.p[0]))
h.one = ffi.new("OneConv", 44)
print("struct field from cdata", fi(h.one.v))
h.one = {v = 3}
print("struct field from table", fi(h.one.v))
status("struct field from int", function() h.one = 5 end)
status("struct field from other struct",
       function() h.one = ffi.new("Conv") end)

s.arr = {8, 9}
print("array field from table", fi(s.arr[0]), fi(s.arr[1]))
s.arr = ffi.new("int[2]", 4)
print("array field fill copy", fi(s.arr[0]), fi(s.arr[1]))
status("array field from int", function() s.arr = 5 end)
status("array field from short array",
       function() s.arr = ffi.new("int[3]", 1) end)

s.buf = "hi"
print("char array from string", ffi.string(s.buf))
status("char array from int", function() s.buf = 5 end)

status("scalar from table new", function() return ffi.new("int", {}) end)
status("struct from number", function() return ffi.new("OneConv", 5) end)
status("bool new from string", function() return ffi.new("bool", "x") end)

local nh = ffi.new("NegHolder")
nh.e = -1
print("neg enum member", fi(nh.e))
local u8 = ffi.new("uint8_t[4]", 65, 66)
nh.cp = u8
print("char ptr from uint8 array", ffi.string(nh.cp, 2))
nh.up = ffi.new("int[1]", 9)
print("unsigned ptr from int array", fi(nh.up[0]))
status("void ptr from string", function() s.vp = "hi" end)
status("void ptr from const char ptr",
       function() s.vp = ffi.cast("const char *", "hi") end)

-- R2 finding 3: an enum with no negative enumerator is unsigned.
ffi.cdef[[
enum R2P { R2B = 1 };
enum R2Big { R2BE = 0xffffffff };
struct R2EnumHolder { enum R2P p; enum R2Big b; };
]]
local eh = ffi.new("struct R2EnumHolder")
eh.p = -1
print("unsigned enum neg stored", fi(eh.p))
eh.b = ffi.C.R2BE
print("unsigned enum big member", fi(eh.b))
print("unsigned enum big eq const", eh.b == ffi.C.R2BE)

-- R2 finding 6: pointers to pointers.
ffi.cdef[[
struct R2PP { const char **ccp; uint8_t **ucp; char **cp; };
]]
local pp = ffi.new("struct R2PP")
local charpp = ffi.new("char *[1]")
status("const charpp from char array",
       function() pp.ccp = charpp end)
status("uint8 charpp from char array",
       function() pp.ucp = charpp end)
status("charpp from char array", function() pp.cp = charpp end)

print("end of convert")
