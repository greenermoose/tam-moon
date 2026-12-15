-- tam-moon only
local ffi = require("ffi")

local bases = {
    "struct NAME { int a; char b[3]; struct NAME *next; };"
        .. " typedef struct NAME NAMET;"
        .. " int fNAME(NAMET *p, const char *s, ...);",
    "union NAME { int a; double d; char c[9]; };"
        .. " struct HolderNAME { union NAME u; int (*cb)(int, void *);"
        .. " unsigned w[2]; };",
    "typedef int *NAMEPA[3]; typedef int (*NAMEAP)[3];"
        .. " enum NAMEE { NAMEA = 0x10, NAMEB = NAMEA + 2 };"
        .. " static const int NAMEK = 7; int arrNAME[NAMEK];",
    "struct NAME { struct { int x; char y; } inner;"
        .. " struct NAME *next; } __attribute__((packed));",
    "struct NAME { int a[1 << 3]; float f; const char *s; }"
        .. " __asm__(\"NAMEASM\"); extern int extNAME;",
}

local replacements = {"x", " ", ";", "*", "(", ")", "[", "]", "9", "_"}
local total = 0
local accepted = 0
local counter = 0

local function variant(base, pos, mode)
    counter = counter + 1
    local text = base:gsub("NAME", "Fz" .. counter)
    if mode == "del" then
        return text:sub(1, pos - 1) .. text:sub(pos + 1)
    end
    local r = replacements[(pos % #replacements) + 1]
    return text:sub(1, pos - 1) .. r .. text:sub(pos + 1)
end

for _, base in ipairs(bases) do
    local sample = base:gsub("NAME", "Fz0000")
    for pos = 1, #sample do
        for _, mode in ipairs({"del", "chg"}) do
            total = total + 1
            if pcall(ffi.cdef, variant(base, pos, mode)) then
                accepted = accepted + 1
            end
        end
    end
end

print("fuzz", total, "accepted", accepted)
print("end of fuzz-cdef")
