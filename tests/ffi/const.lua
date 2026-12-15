local ffi = require("ffi")

local function fi(x)
    return string.format("%d", tonumber(x))
end

local function status(name, f)
    local ok, e = pcall(f)
    print(name, ok, ok and e or nil)
end

-- Finding 1: a struct pointer where C expects a const struct pointer.
ffi.cdef[[
struct ts { long s; long n; };
int nanosleep(const struct ts *a, struct ts *b);
typedef const struct ts *CTSP;
typedef const struct ts *CTSP2;
struct TsHolder { CTSP p; };
struct TsHolder2 { const struct ts *p; };
union tu { int z; long w; };
struct TuHolder { const union tu *p; };
]]
print("nanosleep const struct ptr",
      fi(ffi.C.nanosleep(ffi.new("struct ts[1]"), nil)))
status("const struct ptr field from struct value", function()
    local h = ffi.new("struct TsHolder2")
    h.p = ffi.new("struct ts")
    return h.p ~= nil
end)
status("const struct ptr field from other const spelling", function()
    local h = ffi.new("struct TsHolder")
    h.p = ffi.cast("CTSP2", ffi.new("struct ts[1]"))
    return h.p ~= nil
end)
status("const union ptr field from union value", function()
    local u = ffi.new("union tu", 4)
    local h = ffi.new("struct TuHolder")
    h.p = u
    return h.p.z
end)

-- Finding 2: a const struct named before its definition stays empty.
ffi.cdef[[
typedef const struct Late *LP;
struct Late { int z; };
typedef const union LateU *LUP;
union LateU { int z; long w; };
typedef struct { int z; } AnonS;
typedef const AnonS *AnonSP;
struct AnonHolder { AnonSP p; };
]]
print("late struct member", fi(ffi.cast("LP", ffi.new("struct Late", 3)).z))
print("late union member", fi(ffi.cast("LUP", ffi.new("union LateU", 3)).z))
status("typedef of unnamed struct const ptr assign", function()
    local h = ffi.new("struct AnonHolder")
    h.p = ffi.new("AnonS", 7)
    return h.p.z
end)
ffi.cdef[[
struct InnerFwd;
typedef const struct InnerFwd InnerC;
struct InnerFwd { int z; };
struct OuterC { InnerC inner; };
]]
local outer = ffi.new("struct OuterC")
print("late const member size", fi(ffi.sizeof("struct OuterC")))
print("late const member read", fi(outer.inner.z))
status("late const member write", function() outer.inner.z = 1 end)
ffi.cdef[[
typedef const enum LateE *LEP;
enum LateE { LEA = 5, LEB = 9 };
struct EHolder { LEP p; };
]]
status("late const enum ptr assign", function()
    local h = ffi.new("struct EHolder")
    h.p = ffi.new("enum LateE[1]", {5})
    return fi(h.p[0])
end)
print("late const enum sizeof", fi(ffi.sizeof("const enum LateE")))

-- Finding 3: alignment above 16 holds for ffi.new storage.
ffi.cdef[[
struct __attribute__((aligned(16))) Al16 { char c; };
struct __attribute__((aligned(32))) Al32 { char c; };
]]
local function misaligned(type, align)
    local bad = 0
    for i = 1, 2000 do
        local v = ffi.new(type)
        local a = tonumber(ffi.cast("uintptr_t", ffi.cast("void *", v)))
        if a % align ~= 0 then
            bad = bad + 1
        end
    end
    return bad
end
print("aligned 16 misaligned", misaligned("struct Al16", 16))
print("aligned 32 misaligned", misaligned("struct Al32", 32))

-- Finding 4: smaller differences.
ffi.cdef[[
int abs(int);
typedef int (*IntFn)(int);
typedef double (*DblFn)(const char *);
typedef void (*VoidFn)(void);
struct DblHolder { DblFn f; };
struct VoidHolder { VoidFn f; };
]]
status("other func ptr type to func ptr field", function()
    local h = ffi.new("struct DblHolder")
    h.f = ffi.cast("IntFn", ffi.C.abs)
    return h.f ~= nil
end)
status("C closure to other func ptr field", function()
    local h = ffi.new("struct DblHolder")
    h.f = ffi.C.abs
    return h.f ~= nil
end)
status("C closure to void func ptr field", function()
    local h = ffi.new("struct VoidHolder")
    h.f = ffi.C.abs
    return h.f ~= nil
end)
print("cast uintptr from C closure nonzero",
      tonumber(ffi.cast("uintptr_t", ffi.C.abs)) ~= 0)
print("cast uintptr from C closure equals its address",
      ffi.cast("uintptr_t", ffi.C.abs) ==
      ffi.cast("uintptr_t", ffi.cast("void *", ffi.C.abs)))
status("cast uintptr from Lua function", function()
    return ffi.cast("uintptr_t", function() end)
end)
ffi.cdef[[
struct FlexD { int n; char d[]; };
struct FixedD { int n; char d[4]; };
]]
status("flex char array member from flex member", function()
    local a = ffi.new("struct FlexD")
    local b = ffi.new("struct FlexD")
    a.d = b.d
end)
local fixed = ffi.new("struct FixedD")
ffi.copy(fixed.d, "zz", 3)
local fixed2 = ffi.new("struct FixedD")
fixed2.d = fixed.d
print("fixed char array member copies", ffi.string(fixed2.d, 2))
local flex = ffi.new("struct FlexD")
flex.d = "hi"
print("flex char array member from string", ffi.string(flex.d, 2))

-- Every pair of pointer types: which conversions are accepted.
-- Sources 1 to 25 are the types below in order; 26 and 27 are
-- struct GS and union GU values.
ffi.cdef[[
struct GS { int z; long w; };
union GU { int z; long w; };
enum GE { GEA = 3 };
typedef int (*F1)(int);
typedef double (*F2)(const char *);
typedef void (*F0)(void);
]]
local pairtypes = {
    "void *", "const void *", "char *", "const char *", "unsigned char *",
    "int *", "const int *", "unsigned int *", "long *", "const long *",
    "double *", "float *", "struct GS *", "const struct GS *",
    "union GU *", "const union GU *", "int **", "const int **", "char **",
    "const char **", "enum GE *", "const enum GE *", "F1", "F2", "F0",
}
for i, t in ipairs(pairtypes) do
    ffi.cdef("struct PT" .. i .. " { " .. t .. " p; };")
end
local pairbuf = ffi.new("char[64]")
local pairsrcs = {}
for i, t in ipairs(pairtypes) do
    pairsrcs[i] = ffi.cast(t, ffi.cast("void *", pairbuf))
end
pairsrcs[#pairsrcs + 1] = ffi.new("struct GS")
pairsrcs[#pairsrcs + 1] = ffi.new("union GU")
for i, t in ipairs(pairtypes) do
    local bits = {}
    for j, s in ipairs(pairsrcs) do
        local ok = pcall(function()
            local h = ffi.new("struct PT" .. i, {s})
            return h.p
        end)
        bits[#bits + 1] = ok and "1" or "0"
    end
    print("pair", i, table.concat(bits, ""))
end
