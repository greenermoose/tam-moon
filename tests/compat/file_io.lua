-- File I/O, binary data, seek, rename, remove, and deterministic RNG.

math.randomseed(12345, 67890)
local rng = {}
for i = 1, 20 do
    rng[i] = math.random(1, 1000000)
end

-- Hot text generation and write.
local lines = {}
for i = 1, 400 do
    lines[i] = string.format("line-%04d:%d", i, (i * 37) % 97)
end
local f = assert(io.open("text.txt", "w"))
for i = 1, #lines do
    assert(f:write(lines[i], "\n"))
end
assert(f:flush())
assert(f:close())

-- Append and read back via lines().
local fa = assert(io.open("text.txt", "a"))
assert(fa:write("tail-line\n"))
assert(fa:close())

local read_count = 0
local last_line = ""
for l in io.lines("text.txt") do
    read_count = read_count + 1
    last_line = l
end
assert(read_count == 401 and last_line == "tail-line")

-- Binary file with NUL bytes and seek.
local payload = "AB\0CD\0\255\128EF"
local fb = assert(io.open("bin.dat", "wb"))
assert(fb:write(payload))
assert(fb:close())

local fr = assert(io.open("bin.dat", "rb"))
local size = assert(fr:seek("end"))
assert(size == #payload)
assert(fr:seek("set", 2) == 2)
local slice = assert(fr:read(4))
assert(slice == "\0CD\0")
assert(fr:seek("set", 0) == 0)
assert(fr:read("a") == payload)
assert(fr:close())

-- Rename and remove.
assert(os.rename("bin.dat", "renamed.dat"))
local gone = io.open("bin.dat", "rb")
assert(gone == nil)
local tmp = assert(io.open("temp_del.txt", "w"))
assert(tmp:write("delete me"))
assert(tmp:close())
assert(os.remove("temp_del.txt"))
assert(io.open("temp_del.txt", "r") == nil)

-- io.tmpfile roundtrip.
local tf = assert(io.tmpfile())
assert(tf:write("scratch-123"))
assert(tf:seek("set", 0) == 0)
assert(tf:read("a") == "scratch-123")
assert(tf:close())

print("file_io", read_count, last_line, size, table.concat(rng, ","))
