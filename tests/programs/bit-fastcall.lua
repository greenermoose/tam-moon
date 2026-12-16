local bit = require("bit")

local function one(f, ...)
  local value = f(...)
  return value
end

local function bad(f, index, ...)
  local ok, err = pcall(one, f, ...)
  assert(not ok and err:find("bad argument #" .. index, 1, true))
end

local cases = {
  {bit.tobit, 13, 14, 13},
  {bit.bnot, -14, -15, -14},
  {bit.band, 5, 6, 5},
  {bit.bor, 15, 15, 15},
  {bit.bxor, 10, 9, 10},
  {bit.lshift, 1664, 1792, 1664, true},
  {bit.rshift, 0, 0, 0, true},
  {bit.ror, 436207616, 469762048, 436207616, true},
}
for _, case in ipairs(cases) do
  local f, integer, rounded, converted, shift = table.unpack(case)
  for _ = 1, 300 do assert(one(f, 13, 7) == integer) end
  assert(one(f, 13.6, 7) == rounded)
  assert(one(f, "13", 7) == converted)
  bad(f, 1, {}, 7)
  bad(f, 1)
  if shift then
    bad(f, 2, 13)
    bad(f, 2, 13, false)
    assert(one(f, 13, "7") == integer)
    assert(one(f, 13, 7.1, 999) == integer)
    assert(one(f, 13, 7, {}) == integer)
  end
end

assert(one(bit.tobit, 0x180000000, 3, {}) == -2147483648)
assert(one(bit.tobit, 0x7fffffff) == 2147483647)
assert(one(bit.tobit, -0x100000001) == -1)
assert(one(bit.bnot, 0xffffffff, {}, 17) == 0)
local args = {0x1ffffffff, 0xff, 0xf0, 0xaa, 0x80}
local folds = {
  {bit.band, -1, 255, 240, 160, 128},
  {bit.bor, -1, -1, -1, -1, -1},
  {bit.bxor, -1, -256, -16, -166, -38},
}
for _, fold in ipairs(folds) do
  for n = 1, #args do
    assert(one(fold[1], table.unpack(args, 1, n)) == fold[n + 1])
  end
  bad(fold[1], 3, 1, 2, {})
end
for i, count in ipairs{0, 31, 32, 33, -1} do
  assert(one(bit.lshift, -3, count) == ({-3, -2147483648, -3, -6, -2147483648})[i])
  assert(one(bit.rshift, -3, count) == ({-3, 1, -3, 2147483646, 1})[i])
  assert(one(bit.ror, -3, count) == ({-3, -5, -3, -2, -5})[i])
end

local function nested(outer, inner, ...)
  return table.pack(outer(1, inner(...)))
end
local function results(f, ...)
  return 9, f(...)
end
local function constructor(f, ...)
  return {9, f(...)}
end
local function varargs(f, ...)
  return 9, f(...)
end
for _, spec in ipairs{
  {bit.ror, 8, 1, 4, 4, 1},
  {string.byte, "abc", 2, 98, 97, 1},
  {math.floor, 8.9, nil, 8, 8, 0},
} do
  local f, x, y, wanted, first, argc = table.unpack(spec, 1, 6)
  local function run(z, count)
    local a = nested(bit.bxor, f, x, table.unpack({z}, 1, count))
    assert(a.n == 1 and a[1] == (wanted ~ 1))
    local b = table.pack(results(f, x, table.unpack({z}, 1, count)))
    assert(b.n == 2 and b[1] == 9 and b[2] == wanted)
    local c = constructor(f, x, table.unpack({z}, 1, count))
    assert(#c == 2 and c[1] == 9 and c[2] == wanted)
    local d = table.pack(varargs(f, x, table.unpack({z}, 1, count)))
    assert(d.n == 2 and d[1] == 9 and d[2] == wanted)
  end
  for _ = 1, 300 do run(y, argc) end
  if f == string.byte then
    assert(nested(bit.bxor, f, x, 5)[1] == 1)
    assert(nested(bit.bxor, f, x, "2")[1] == (wanted ~ 1))
    local c = constructor(f, x, 5)
    assert(#c == 1 and c[1] == 9)
    local a = nested(bit.bxor, string.byte, x, nil)
    assert(a.n == 1 and a[1] == (first ~ 1))
  elseif f == math.floor then
    assert(nested(bit.bxor, f, "8.9")[1] == (wanted ~ 1))
  end
end

local function single_byte(s, index)
  return table.pack(9, string.byte(s, index))
end
for _ = 1, 300 do
  local a = single_byte("abc", 1)
  assert(a.n == 2 and a[2] == 97)
end
assert(single_byte("abc", 4).n == 1)

local function bytes(s, last)
  return table.pack(9, string.byte(s, 1, last))
end
for _ = 1, 300 do assert(bytes("abc", 1).n == 2) end
local all = bytes("abc", 3)
assert(all.n == 4 and all[2] == 97 and all[3] == 98 and all[4] == 99)

local original = bit.band
local hits = 0
for i = 1, 600 do
  if i == 400 then
    debug.sethook(function()
      if debug.getinfo(2, "f").func == original then hits = hits + 1 end
    end, "c")
  elseif i == 401 then
    debug.sethook()
    assert(hits == 1)
    bit.band = function() return 71 end
  end
  assert(bit.band(5, 6) == (i < 401 and 4 or 71))
end
bit.band = original

-- Keep the call hot while successive Lua frames consume stack room.
local function stackroom(depth)
  local value = original(7, 3)
  if depth > 0 then return value + stackroom(depth - 1) end
  return value
end
for _ = 1, 300 do assert(stackroom(0) == 3) end
assert(coroutine.wrap(stackroom)(1000) == 3003)

-- SHA-256 round constants and initial state, in their specified order.
local K = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
  0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
  0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
  0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
  0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
  0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
  0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
  0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
  0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
}
local H = {
  0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
  0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
}
local function sha256(text)
  assert(#text < 56)
  local block = text .. "\128" .. string.rep("\0", 55 - #text)
    .. string.pack(">I8", 8 * #text)
  local words = {}
  local xor, ror, shr = bit.bxor, bit.ror, bit.rshift
  local band, bnot, tobit = bit.band, bit.bnot, bit.tobit
  for i = 1, 16 do words[i] = string.unpack(">I4", block, 4 * i - 3) end
  for i = 17, 64 do
    local x, y = words[i - 15], words[i - 2]
    local s0 = xor(ror(x, 7), ror(x, 18), shr(x, 3))
    local s1 = xor(ror(y, 17), ror(y, 19), shr(y, 10))
    words[i] = tobit(words[i - 16] + s0 + words[i - 7] + s1)
  end
  local a, b, c, d, e, f, g, h = table.unpack(H)
  for i = 1, 64 do
    local sum0 = xor(ror(a, 2), ror(a, 13), ror(a, 22))
    local sum1 = xor(ror(e, 6), ror(e, 11), ror(e, 25))
    local choose = xor(band(e, f), band(bnot(e), g))
    local majority = xor(band(a, b), band(a, c), band(b, c))
    local t = h + sum1 + choose + K[i] + words[i]
    a, b, c, d, e, f, g, h = tobit(t + sum0 + majority), a, b, c, tobit(d + t), e, f, g
  end
  local state = {a, b, c, d, e, f, g, h}
  for i = 1, 8 do state[i] = ("%08x"):format((state[i] + H[i]) & 0xffffffff) end
  return table.concat(state)
end
for _ = 1, 300 do
  assert(sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855")
  assert(sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
end
print("bit shortcuts: OK")
