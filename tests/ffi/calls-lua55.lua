-- tam-moon only
local ffi = require("ffi")
local unpack = table.unpack or unpack

local function fi(x)
    return string.format("%d", tonumber(x))
end

local function status(name, f)
    local ok = pcall(f)
    print(name, ok)
end

ffi.cdef[[
int tmf_vsum(int n, ...);
int tmf_vcount(int n, ...);
int64_t tmf_id_i64(int64_t);
uint64_t tmf_id_u64(uint64_t);
void *tmf_null_ptr(void);
int tmf_set_errno(int v);
struct TmfPt { int x; double y; };
int tmf_take_pt(struct TmfPt p);
struct TmfPt tmf_give_pt(int x);
int tmf_neg(int);
int sprintf(char *buf, const char *fmt, ...);
void free(void *p);
]]

local lib = ffi.load(os.getenv("TMF_TESTLIB"))

print("variadic ints", fi(lib.tmf_vsum(4, 10, 20, 30, 40)))
print("variadic negative", fi(lib.tmf_vsum(3, -1, 2, -3)))
print("variadic big int64",
      fi(lib.tmf_vsum(1, 2147483647)))

local buf = ffi.new("char[128]")
local n = ffi.C.sprintf(buf, "%d %lld %f %s %d",
                        7, -9223372036854775807 - 1, 1.5, "x", true)
print("sprintf mixed", fi(n), ffi.string(buf))
n = ffi.C.sprintf(buf, "%d", ffi.cast("uint64_t", -1))
print("sprintf u64 minus one bits", fi(n), ffi.string(buf))

print("i64 max", fi(lib.tmf_id_i64(9223372036854775807)))
print("i64 min", fi(lib.tmf_id_i64(-9223372036854775807 - 1)))
print("u64 max as minus one", fi(lib.tmf_id_u64(-1)))
print("u64 from cast", fi(ffi.cast("uint64_t", -1)))
print("cast i64 min", fi(ffi.cast("int64_t",
                                   -9223372036854775807 - 1)))

print("null is nil", lib.tmf_null_ptr() == nil)
local fv = ffi.C.free(nil)
print("free nil result is nil", fv == nil)
status("nil to int",
       function() return lib.tmf_set_errno(nil) end)

local pt = ffi.new("struct TmfPt", {4, 1.5})
status("struct arg by value",
       function() return lib.tmf_take_pt(pt) end)
status("struct result by value",
       function() return lib.tmf_give_pt(1) end)
print("errno set", fi(lib.tmf_set_errno(9)), fi(ffi.errno()))

local args = {}
for i = 1, 69 do
    args[i] = 1
end
print("variadic 69 extras", fi(lib.tmf_vcount(69, unpack(args))))
args[70] = 1
status("variadic 70 extras",
       function() return lib.tmf_vcount(70, unpack(args)) end)

local glib = ffi.load(os.getenv("TMF_TESTLIB"), true)
print("global load type", type(glib))
ffi.cdef[[int tmf_neg2(int) __asm__("tmf_neg");]]
local ok, gv = pcall(function() return ffi.C.tmf_neg2(4) end)
print("global symbol via C", ok, ok and fi(gv) or "-")

print("end of calls-lua55")
