-- tam-moon only
local ffi = require("ffi")

local n = 0
local bad = 0

local function expecterr(text)
    n = n + 1
    local ok = pcall(ffi.cdef, text)
    if ok then
        bad = bad + 1
        print("UNEXPECTED-OK", n)
    else
        print("err", n)
    end
end

local function expectok(text)
    n = n + 1
    local ok = pcall(ffi.cdef, text)
    print("okcase", n, ok)
    if not ok then
        bad = bad + 1
    end
end

expecterr("/* unterminated comment")
expecterr("int x; /* trailing unfinished")
expecterr("int f(void) __asm__(\"unterminated);")
expecterr("struct BadStr { int a; } __asm__(123);")
expecterr("struct Unfin { int a;")
expecterr("struct Unfin2 { int a")
expecterr("struct Unfin3 {")
expecterr("unknowntype_xyzzy x;")
expecterr("int a[2147483647];")
expecterr("int a[600000000];")
expecterr("struct HugeS { int a[600000000]; };")
expecterr("int " .. string.rep("(", 100000) .. "deepvar"
          .. string.rep(")", 100000) .. ";")
expecterr("int a[" .. string.rep("(", 100000) .. "1"
          .. string.rep(")", 100000) .. "];")
expecterr("int " .. string.rep("*", 5000) .. "deepptr;")
expecterr(string.rep("int longvarname; ", 70000))

expectok("struct Redef1 { int a; };")
expecterr("struct Redef1 { int a; };")
expectok("enum RedefE { RED_EA };")
expecterr("enum RedefE { RED_EB };")

expecterr("struct BF1 { int a:3; };")
expecterr("struct IncHold { struct NeverDefined1 m; };")
expecterr("union IncHoldU { struct NeverDefined2 m; int x; };")
expecterr("int a[1 / 0];")
expecterr("int a[1 % 0];")
expecterr("#define X 1\nint x;")
expecterr("int okv;\n#bad")
expecterr("int a['x];")
expecterr("int f(void) __asm__(\"abc);")
expecterr("int a[''];")
expecterr("int a[08];")
expecterr("int a[0xZZ];")
expecterr("int a[1.5];")
expecterr("struct NM1 { int; };")
expecterr("typedef int;")
expecterr("typedef struct { int a; };")
expecterr("int a[3;")
expecterr("int (*a[3];")
expecterr("enum EBad1 { A = };")
expecterr("enum EBad2 { 1A };")
expecterr("int a[-1];")
expecterr("static const int NEGC = -1; int a[NEGC];")
expecterr("int a[NOPE_CONST];")
expecterr("int a[1 << 64];")
expecterr("unsigned double ud;")
expecterr("long long long triple;")
expecterr("void void vv;")
expecterr("int f(int, );")
expecterr("int f(... int);")
expecterr("int a,;")
expecterr("int f(void) __asm__(123);")
expecterr("struct ArrInc { int a[]; };")
expecterr("int a[sizeof(struct NeverSz)];")
expecterr("int a[sizeof(int))];")
expecterr("int a __attribute__((packed);")
expecterr("__attribute__((packed) int a;")
expecterr("enum EBad3 { A = 1 B };")
expecterr("structenum;")
expecterr("int @bad;")
expecterr("int f(void)) ;")
expecterr("static const int SCBAD = 1 / 0;")
expecterr("int plain_bad = 5;")
expecterr("const int plain_const_bad = 5;")

expectok("struct CompLater; struct CompLater *holder;")
expectok("struct CompLater { int a; char b; };")
expectok("typedef int ident_t; typedef int ident_t;")
expectok("int redecl_fn(void); int redecl_fn(void);")
expectok("struct PtrSelf { struct PtrSelf *n; };")
expectok("typedef char ident_t;")

print("total", n, "bad", bad)
print("end of cdef-errors")
if bad > 0 then
    os.exit(1)
end
