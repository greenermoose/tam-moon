local ffi = require("ffi")

local function num(x)
    if x == nil then
        return "nil"
    end
    return string.format("%d", x)
end

local function q(label, ty)
    print(label, "sizeof", num(ffi.sizeof(ty)), "alignof",
          num(ffi.alignof(ty)))
end

local function off(label, ty, field)
    print(label, "offsetof", field, num(ffi.offsetof(ty, field)))
end

local function cdef(text)
    ffi.cdef(text)
end

print("os", ffi.os)
print("arch", ffi.arch)
print("abi", ffi.abi("64bit"), ffi.abi("le"), ffi.abi("fpu"),
      ffi.abi("hardfp"), ffi.abi("foo"), ffi.abi("32bit"))
print("sizeof int n", string.format("%d", ffi.sizeof("int", 3)))

q("void", "void")
q("bool", "bool")
q("_Bool", "_Bool")
q("char", "char")
q("signed char", "signed char")
q("unsigned char", "unsigned char")
q("short", "short")
q("unsigned short", "unsigned short")
q("short int", "short int")
q("int", "int")
q("signed", "signed")
q("unsigned", "unsigned")
q("unsigned int", "unsigned int")
q("int unsigned", "int unsigned")
q("long", "long")
q("unsigned long", "unsigned long")
q("long int", "long int")
q("long long", "long long")
q("long long int", "long long int")
q("unsigned long long", "unsigned long long")
q("float", "float")
q("double", "double")
q("long double", "long double")
q("int8_t", "int8_t")
q("uint8_t", "uint8_t")
q("int16_t", "int16_t")
q("uint16_t", "uint16_t")
q("int32_t", "int32_t")
q("uint32_t", "uint32_t")
q("int64_t", "int64_t")
q("uint64_t", "uint64_t")
q("size_t", "size_t")
q("ssize_t", "ssize_t")
q("intptr_t", "intptr_t")
q("uintptr_t", "uintptr_t")
q("ptrdiff_t", "ptrdiff_t")
q("va_list", "va_list")

q("void *", "void *")
q("char *", "char *")
q("int **", "int **")
q("const int *", "const int *")
q("int[3]", "int[3]")
q("char[16]", "char[16]")
q("int *[4]", "int *[4]")
q("int (*)[3]", "int (*)[3]")
q("int (*)(void)", "int (*)(void)")
q("int (void)", "int (void)")
q("int ()", "int ()")
q("int[]", "int[]")
q("unsigned char[7]", "unsigned char[7]")

cdef("struct FwdOnly;")
q("struct FwdOnly", "struct FwdOnly")

cdef("struct S1 { char a; int b; char c; };")
q("struct S1", "struct S1")
off("struct S1", "struct S1", "a")
off("struct S1", "struct S1", "b")
off("struct S1", "struct S1", "c")

cdef("struct S2 { double d; char c; short s; };")
q("struct S2", "struct S2")
off("struct S2", "struct S2", "d")
off("struct S2", "struct S2", "c")
off("struct S2", "struct S2", "s")

cdef("struct Inner { int x; char y; };")
cdef("struct Outer { char tag; struct Inner in; long z; };")
q("struct Inner", "struct Inner")
q("struct Outer", "struct Outer")
off("struct Outer", "struct Outer", "in")
off("struct Outer", "struct Outer", "z")

cdef("struct AnonOuter { struct { int x; char y; };"
     .. " union { long u; char c[3]; }; int tail; };")
q("struct AnonOuter", "struct AnonOuter")
off("struct AnonOuter", "struct AnonOuter", "x")
off("struct AnonOuter", "struct AnonOuter", "y")
off("struct AnonOuter", "struct AnonOuter", "u")
off("struct AnonOuter", "struct AnonOuter", "tail")

cdef("struct ArrS { int a[3]; char b; };")
cdef("struct ArrOuter { char h; struct ArrS arr[2]; int t; };")
q("struct ArrS", "struct ArrS")
q("struct ArrOuter", "struct ArrOuter")
off("struct ArrOuter", "struct ArrOuter", "arr")
off("struct ArrOuter", "struct ArrOuter", "t")
off("struct ArrS", "struct ArrS", "b")

cdef("union U1 { int a; char b[9]; long c; };")
q("union U1", "union U1")
off("union U1", "union U1", "a")
off("union U1", "union U1", "b")
off("union U1", "union U1", "c")

cdef("struct __attribute__((packed)) PK1 { char a; int b; char c; };")
q("struct PK1", "struct PK1")
off("struct PK1", "struct PK1", "b")
off("struct PK1", "struct PK1", "c")

cdef("struct PK2 { char a; int b; } __attribute__((packed));")
q("struct PK2", "struct PK2")
off("struct PK2", "struct PK2", "b")

cdef("struct AL1 { int x __attribute__((aligned(8))); char y; };")
q("struct AL1", "struct AL1")
off("struct AL1", "struct AL1", "x")
off("struct AL1", "struct AL1", "y")

cdef("struct __attribute__((aligned(16))) AL2 { char a; int b; };")
q("struct AL2", "struct AL2")
off("struct AL2", "struct AL2", "b")

cdef("enum Color { RED = 2, GREEN, BLUE = 9, ALPHA };")
cdef("struct WithEnum { char pad; enum Color e; int arr[GREEN]; };")
q("enum Color", "enum Color")
q("struct WithEnum", "struct WithEnum")
off("struct WithEnum", "struct WithEnum", "e")
off("struct WithEnum", "struct WithEnum", "arr")

cdef("enum E2 { EA2 = -5, EB2 = 7 };")
cdef("struct UE2 { int a[EB2]; char b[sizeof(enum E2)]; };")
q("struct UE2", "struct UE2")
off("struct UE2", "struct UE2", "b")

cdef("static const int K1 = 0x10;")
cdef("struct CE1 { int a[K1 + 2]; char b[(1 ? 3 : 9)];"
     .. " unsigned c[010]; int d['A' % 100]; int e[sizeof(long)];"
     .. " int f[~0 & 0xff]; int g[1 << 4]; int h[20 / 3];"
     .. " int i[-(-2)]; int j[0b101]; int k['\\n']; };")
q("struct CE1", "struct CE1")
off("struct CE1", "struct CE1", "b")
off("struct CE1", "struct CE1", "e")
off("struct CE1", "struct CE1", "k")

cdef("typedef int *PA3[3];")
cdef("typedef int (*AP3)[3];")
cdef("typedef int (*CB)(int, void *);")
cdef("typedef int F0(void);")
cdef("typedef int *F1(void);")
cdef("typedef int (*F2(void))[3];")
cdef("typedef int (*F3(void))(void);")
cdef("typedef unsigned long long ULL;")
q("PA3", "PA3")
q("AP3", "AP3")
q("CB", "CB")
q("F0", "F0")
q("F1", "F1")
q("F2", "F2")
q("F2 *", "F2 *")
q("F3 *", "F3 *")
q("ULL", "ULL")

cdef("typedef struct { int a; char b; } AnonT;")
q("AnonT", "AnonT")
off("AnonT", "AnonT", "b")

cdef("typedef enum { XX = 4 } AnonE;")
cdef("struct UseAnonE { int x[XX]; };")
q("AnonE", "AnonE")
q("struct UseAnonE", "struct UseAnonE")

cdef("typedef int ArrT[5];")
cdef("struct ArrMember { char p; ArrT a; };")
q("ArrT", "ArrT")
q("struct ArrMember", "struct ArrMember")
off("struct ArrMember", "struct ArrMember", "a")

cdef("typedef int M1, *M2, M3[2];")
q("M1", "M1")
q("M2", "M2")
q("M3", "M3")

cdef("extern int ext_var;")
cdef("int puts_like(const char *s);")
cdef("void *malloc_like(__restrict size_t n);")
cdef("int varargs_fn(const char *fmt, ...);")
cdef("static inline int inl2(int x) __asm__(\"inl2_impl\");")
cdef("extern int asm_var __asm__(\"real_asm_var\");")
cdef("int vol_fn(volatile char *p, char * __restrict__ q);")
cdef("__extension__ typedef int ExtT;")
cdef("__attribute__((unused)) int attr_var;")
cdef("int attr_fn(void) __attribute__((noreturn));")
cdef("/* block comment */ int cmt_var; // line comment\n int cmt2;")
cdef(";")
cdef("")
cdef("typedef const char *CStr;")
q("ExtT", "ExtT")
q("CStr", "CStr")
print("decls ok")

cdef("struct Node1; struct Node1 *next_holder;")
cdef("struct Node1 { struct Node1 *next; int v; char c; };")
q("struct Node1", "struct Node1")
off("struct Node1", "struct Node1", "v")
off("struct Node1", "struct Node1", "c")

cdef("typedef struct List { struct List *next; int v; } List;")
q("List", "List")
off("List", "List", "v")

cdef("struct CbHolder { int (*cb)(int, void *); void *data; char tag; };")
q("struct CbHolder", "struct CbHolder")
off("struct CbHolder", "struct CbHolder", "data")
off("struct CbHolder", "struct CbHolder", "tag")

print("offsetof missing", num(ffi.offsetof("struct S1", "zz")))
print("offsetof pointer", num(ffi.offsetof("struct S1 *", "a")))
print("offsetof int", num(ffi.offsetof("int", "a")))

for i = 1, 20 do
    local name = "Gen" .. i
    cdef("struct " .. name .. " { char a; int b[" .. (i % 5) .. "]; };")
    q(name, "struct " .. name)
    off(name, "struct " .. name, "b")
end

cdef("struct ArrArr { int a[2][2]; char t; };")
q("struct ArrArr", "struct ArrArr")
off("struct ArrArr", "struct ArrArr", "a")
off("struct ArrArr", "struct ArrArr", "t")

cdef("struct Flex1 { int n; char data[]; };")
q("struct Flex1", "struct Flex1")
off("struct Flex1", "struct Flex1", "n")
off("struct Flex1", "struct Flex1", "data")

cdef("struct Flex2 { int n; double d[]; };")
q("struct Flex2", "struct Flex2")
off("struct Flex2", "struct Flex2", "d")

print("sizeof vla with n", num(ffi.sizeof("int[?]", 10)))
print("sizeof vla char with n", num(ffi.sizeof("char[?]", 7)))

cdef("struct EofS { char c; int i; }")
q("struct EofS", "struct EofS")
off("struct EofS", "struct EofS", "i")

cdef("union EofU { int i; char c[3]; }")
q("union EofU", "union EofU")
off("union EofU", "union EofU", "c")

cdef("enum EofE { EOFEA = 3 }")
q("enum EofE", "enum EofE")

cdef("struct EofFwd")
cdef("struct EofFwd { int v; };")
q("struct EofFwd", "struct EofFwd")

print("end of layout")
