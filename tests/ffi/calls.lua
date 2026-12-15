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
int8_t tmf_id_i8(int8_t);
uint8_t tmf_id_u8(uint8_t);
int16_t tmf_id_i16(int16_t);
uint16_t tmf_id_u16(uint16_t);
int32_t tmf_id_i32(int32_t);
uint32_t tmf_id_u32(uint32_t);
int64_t tmf_id_i64(int64_t);
uint64_t tmf_id_u64(uint64_t);
float tmf_id_f(float);
double tmf_id_d(double);
_Bool tmf_id_b(_Bool);
int tmf_sum1(int);
int tmf_sum6(int, int, int, int, int, int);
int tmf_sum7(int, int, int, int, int, int, int);
int tmf_sum12(int, int, int, int, int, int,
              int, int, int, int, int, int);
double tmf_dsum8(double, double, double, double,
                 double, double, double, double);
double tmf_dsum9(double, double, double, double, double,
                 double, double, double, double);
double tmf_dsum12(double, double, double, double, double, double,
                  double, double, double, double, double, double);
double tmf_mixed(long, double, int, double, long, double, int, double,
                 long, double, int, double, long, double, int, double,
                 long, double, int, double);
struct TmfPt { int x; double y; };
void tmf_fill_pt(struct TmfPt *p, int x, double y);
int tmf_pt_sum(struct TmfPt *p);
double tmf_vdsum(int n, ...);
int tmf_set_errno(int v);
void *tmf_null_ptr(void);
void tmf_noop(void);
void *tmf_get_twice(void);
int tmf_apply(int (*fn)(int), int x);
extern int tmf_ext_int;
extern double tmf_ext_double;
extern const int tmf_ext_const;
int neg_alias(int x) __asm__("tmf_neg");
int tmf_missing_symbol_xyz(int);
static const int TMF_ANSWER = 42;
enum TmfEnum { TMFE_A = 3, TMFE_B = 7 };
int getpid(void);
int tmf_neg(int);
long labs(long);
enum NegCall { NCAL = -1 };
struct NegCallS { enum NegCall e; };
]]

local lib = ffi.load(os.getenv("TMF_TESTLIB"))

print("i8 limits", fi(lib.tmf_id_i8(-128)), fi(lib.tmf_id_i8(127)))
print("i8 wrap", fi(lib.tmf_id_i8(200)), fi(lib.tmf_id_i8(-200)))
print("u8 limits", fi(lib.tmf_id_u8(0)), fi(lib.tmf_id_u8(255)))
print("u8 wrap", fi(lib.tmf_id_u8(-1)), fi(lib.tmf_id_u8(256)))
print("i16 limits", fi(lib.tmf_id_i16(-32768)), fi(lib.tmf_id_i16(32767)))
print("u16 limits", fi(lib.tmf_id_u16(65535)), fi(lib.tmf_id_u16(-1)))
print("i32 limits", fi(lib.tmf_id_i32(-2147483648)),
      fi(lib.tmf_id_i32(2147483647)))
print("i32 wrap", fi(lib.tmf_id_i32(2147483648)))
print("u32 limits", fi(lib.tmf_id_u32(4294967295)),
      fi(lib.tmf_id_u32(-1)))
print("i64 values", fi(lib.tmf_id_i64(0)), fi(lib.tmf_id_i64(-1)),
      fi(lib.tmf_id_i64(1234567890123)),
      fi(lib.tmf_id_i64(-9223372036854775807 - 1)))
print("u64 values", fi(lib.tmf_id_u64(0)), fi(lib.tmf_id_u64(12345)))
print("float", ff(lib.tmf_id_f(1.5)), ff(lib.tmf_id_f(-0.25)),
      ff(lib.tmf_id_f(3)))
print("double", ff(lib.tmf_id_d(1.5)), ff(lib.tmf_id_d(-0.25)))
print("bool", lib.tmf_id_b(true), lib.tmf_id_b(false),
      lib.tmf_id_b(1), lib.tmf_id_b(0))
print("sum1", fi(lib.tmf_sum1(41)), fi(lib.tmf_sum1(3.9)))
print("sum6", fi(lib.tmf_sum6(1, 2, 3, 4, 5, 6)))
print("sum7", fi(lib.tmf_sum7(1, 2, 3, 4, 5, 6, 7)))
print("sum12", fi(lib.tmf_sum12(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12)))
print("dsum8", ff(lib.tmf_dsum8(1, 2, 3, 4, 5, 6, 7, 8)))
print("dsum9", ff(lib.tmf_dsum9(1, 2, 3, 4, 5, 6, 7, 8, 9)))
print("dsum12", ff(lib.tmf_dsum12(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12)))
print("mixed20", ff(lib.tmf_mixed(1, 0.5, 2, 0.5, 3, 0.5, 4, 0.5,
                                  5, 0.5, 6, 0.5, 7, 0.5, 8, 0.5,
                                  9, 0.5, 10, 0.5)))

local p = ffi.new("struct TmfPt")
lib.tmf_fill_pt(p, 4, 1.5)
print("struct filled", fi(lib.tmf_pt_sum(p)), fi(p.x), ff(p.y))
lib.tmf_fill_pt(p, -3, -0.25)
print("struct refilled", fi(lib.tmf_pt_sum(p)), ff(p.y))

print("vdsum", ff(lib.tmf_vdsum(3, 0.5, 0.25, 0.25)))
print("vdsum empty", ff(lib.tmf_vdsum(0)))
print("set errno", fi(lib.tmf_set_errno(9)), fi(ffi.errno()))
print("null is nil", lib.tmf_null_ptr() == nil)
local v = lib.tmf_noop()
print("void result is nil", v == nil)

local fn = ffi.cast("int (*)(int)", lib.tmf_get_twice())
local fns = tostring(fn)
print("returned fn shape", fns:sub(1, 6) == "cdata<" and
      fns:match(": 0x%x+$") ~= nil)
print("returned fn call", fi(fn(21)))
print("apply fn", fi(lib.tmf_apply(fn, 10)))
print("asm alias", fi(lib.neg_alias(5)))
print("cached fn eq", lib.tmf_id_i8 == lib.tmf_id_i8)

print("extern int", fi(lib.tmf_ext_int))
lib.tmf_ext_int = 99
print("extern int written", fi(lib.tmf_ext_int))
print("extern double", ff(lib.tmf_ext_double))
lib.tmf_ext_double = 2.5
print("extern double written", ff(lib.tmf_ext_double))
print("extern const", fi(lib.tmf_ext_const))
status("write extern const", function() lib.tmf_ext_const = 1 end)
print("const via C", fi(ffi.C.TMF_ANSWER))
print("enum via C", fi(ffi.C.TMFE_B))
status("write const via C", function() ffi.C.TMF_ANSWER = 1 end)

local function loadtype(name)
    local ok, got = pcall(ffi.load, name)
    print("load", name, ok, ok and type(got) or "-")
end
loadtype("z")
loadtype("c")
loadtype("m")
loadtype("ssl")
loadtype("libsqlite3.so.0")
loadtype("libxkbcommon.so.0")
local ok = pcall(ffi.load, "tmf_no_such_lib_xyz")
print("load missing", ok)

-- R2 finding 2: a linker script in the current folder is not read
-- for a plain library name.
local tl = os.getenv("TMF_TESTLIB")
if tl ~= nil then
    local fh = assert(io.open("libtmr2nosuch.so", "w"))
    fh:write("GROUP ( ", tl, " )\n")
    fh:close()
    local lok = pcall(ffi.load, "tmr2nosuch")
    print("load cwd script", lok)
    os.remove("libtmr2nosuch.so")
end

local ns = ffi.new("struct NegCallS")
ns.e = -1
print("neg enum member", fi(ns.e))
print("neg enum arg", fi(ffi.C.labs(ns.e)))
print("void count", select("#", lib.tmf_noop()))
print("apply C closure", fi(lib.tmf_apply(lib.tmf_neg, 5)))

print("C getpid positive", ffi.C.getpid() > 0)
print("C cached fn eq", ffi.C.getpid == ffi.C.getpid)

status("undeclared name", function() return lib.tmf_nosuch end)
status("undeclared via C", function() return ffi.C.tmf_nosuch end)
status("missing symbol", function() return lib.tmf_missing_symbol_xyz end)
status("too few args", function() return lib.tmf_sum6(1, 2) end)
status("too many args", function() return lib.tmf_sum6(1, 2, 3, 4, 5, 6, 7) end)
status("arg to void fn", function() return lib.tmf_noop(1) end)
status("variadic too few", function() return lib.tmf_vdsum() end)
status("table arg", function() return lib.tmf_sum1({}) end)
status("call non-function cdata",
       function() return ffi.new("int[1]")() end)
status("write undeclared lib", function() lib.tmf_nosuch = 1 end)
ffi.errno(0)
print("errno cleared", fi(ffi.errno()))

print("end of calls")
