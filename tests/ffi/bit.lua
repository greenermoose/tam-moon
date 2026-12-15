local bit = require("bit")

local function pi(name, x)
    print(name, string.format("%d", x))
end

local vals = {0, 1, -1, 0x7fffffff, 0x80000000, 0xffffffff,
              2^31 + 0.5, -2^31 - 1, 2^40 + 5}
local counts = {0, 1, 31, 32, 33, -1}

for i, v in ipairs(vals) do
    pi("tobit " .. i, bit.tobit(v))
    pi("bnot " .. i, bit.bnot(v))
    pi("bswap " .. i, bit.bswap(v))
    print("tohex " .. i, "[" .. bit.tohex(v, 0) .. "]", bit.tohex(v),
          bit.tohex(v, 4), bit.tohex(v, -4), bit.tohex(v, 1),
          bit.tohex(v, -1), bit.tohex(v, 8), bit.tohex(v, -8))
    pi("band " .. i, bit.band(v, 0x12345678))
    pi("bor " .. i, bit.bor(v, 0x12345678))
    pi("bxor " .. i, bit.bxor(v, 0x12345678))
    pi("band1 " .. i, bit.band(v))
    pi("band3 " .. i, bit.band(v, -1, 0x0ff0))
    pi("bor3 " .. i, bit.bor(v, 256, 16))
    pi("bxor3 " .. i, bit.bxor(v, -1, 255))
end

for i, v in ipairs(vals) do
    for j, c in ipairs(counts) do
        pi("lshift " .. i .. " " .. j, bit.lshift(v, c))
        pi("rshift " .. i .. " " .. j, bit.rshift(v, c))
        pi("arshift " .. i .. " " .. j, bit.arshift(v, c))
        pi("rol " .. i .. " " .. j, bit.rol(v, c))
        pi("ror " .. i .. " " .. j, bit.ror(v, c))
    end
end

local rounds = {0.5, 1.5, 2.5, 3.5, -0.5, -1.5, -2.5,
                2^31 + 0.5, 2^31 + 1.5, -2^31 - 0.5}
for i, v in ipairs(rounds) do
    pi("round " .. i, bit.tobit(v))
end

pi("inf", bit.tobit(math.huge))
pi("-inf", bit.tobit(-math.huge))
pi("nan", bit.tobit(0 / 0))
pi("strtobit", bit.tobit("17"))
pi("strband", bit.band("255", "15"))
pi("strlshift", bit.lshift(1, "3"))
print("strtohex", bit.tohex("255"))

print("band0", (pcall(bit.band)))
print("tobitbool", (pcall(bit.tobit, true)))

local function checksum(f)
    local x = 1
    local s = 0
    for i = 1, 2000 do
        x = (x * 16807) % 2147483647
        s = s + f(x, (x % 40) - 4)
    end
    return s
end

local sums = {
    {"tobit", function(v) return bit.tobit(v) end},
    {"band", function(v) return bit.band(v, 0x12345678) end},
    {"bor", function(v) return bit.bor(v, 0x12345678) end},
    {"bxor", function(v) return bit.bxor(v, 0x12345678) end},
    {"bnot", function(v) return bit.bnot(v) end},
    {"lshift", function(v, c) return bit.lshift(v, c) end},
    {"rshift", function(v, c) return bit.rshift(v, c) end},
    {"arshift", function(v, c) return bit.arshift(v, c) end},
    {"rol", function(v, c) return bit.rol(v, c) end},
    {"ror", function(v, c) return bit.ror(v, c) end},
    {"bswap", function(v) return bit.bswap(v) end},
    {"tohex", function(v)
        return tonumber(bit.tohex(bit.band(v, 255)), 16)
    end},
}
for i, item in ipairs(sums) do
    pi("sum " .. item[1], checksum(item[2]))
end

print("end of bit")
