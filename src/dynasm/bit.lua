-- The part of LuaJIT's bit module that DynASM uses, for plain Lua 5.5.
local M = {}

local function signed(x)
  x = x & 0xffffffff
  return x >= 0x80000000 and x - 0x100000000 or x
end

function M.band(a, b) return signed(a & b) end
function M.bor(a, b) return signed(a | b) end
function M.bxor(a, b) return signed(a ~ b) end
function M.lshift(a, n) return signed(a << (n & 31)) end
function M.rshift(a, n) return signed((a & 0xffffffff) >> (n & 31)) end

return M
