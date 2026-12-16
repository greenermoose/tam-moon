-- Tests for tools/find-51-habits.
-- Run as: build/tam-moon tests/tools/habits.lua [path-to-tam-moon]

local tam_moon = arg[1] or arg[-1] or "build/tam-moon"
local tool = "tools/find-51-habits"

local failures = 0
local checks = 0

local function fail(msg)
    failures = failures + 1
    io.stderr:write("FAIL: " .. msg .. "\n")
end

local function check(cond, msg)
    checks = checks + 1
    if not cond then
        fail(msg)
    end
end

local function shell_quote(s)
    return "'" .. s:gsub("'", "'\\''") .. "'"
end

local function make_tmpdir()
    local p = io.popen("mktemp -d /tmp/tam-moon-habits.XXXXXX")
    local dir = p:read("*l")
    p:close()
    assert(dir and #dir > 0, "mktemp failed")
    return dir
end

local function write_file(path, content)
    local dir = path:match("^(.*)/[^/]+$")
    if dir then
        os.execute("mkdir -p " .. shell_quote(dir))
    end
    local f = assert(io.open(path, "wb"))
    f:write(content)
    f:close()
end

local function run_tool(args)
    local cmd = shell_quote(tam_moon) .. " " .. shell_quote(tool)
    for _, a in ipairs(args) do
        cmd = cmd .. " " .. shell_quote(a)
    end
    local tmp = os.tmpname()
    local ok, why, code = os.execute(cmd .. " > " .. shell_quote(tmp) .. " 2>&1")
    local f = assert(io.open(tmp, "rb"))
    local out = f:read("*a") or ""
    f:close()
    os.remove(tmp)
    local exit_code = 0
    if not ok then
        exit_code = (why == "exit" and code) or 1
    end
    return exit_code, out
end

local function parse_finds(out)
    local finds = {}
    for line in out:gmatch("[^\n]+") do
        local file, lno, row, text = line:match("^([^:]+):(%d+): ([%w%-%.]+): (.*)$")
        if file then
            finds[#finds + 1] = {
                file = file,
                line = tonumber(lno),
                row = row,
                text = text,
            }
        end
    end
    return finds
end

local function count_row(finds, row)
    local n = 0
    for _, f in ipairs(finds) do
        if f.row == row then
            n = n + 1
        end
    end
    return n
end

local function has_find(finds, row, line)
    for _, f in ipairs(finds) do
        if f.row == row and (line == nil or f.line == line) then
            return true
        end
    end
    return false
end

-- 1. Every row: positive case once, plus comment, block comment, short string,
-- long string, and field/key name where it must NOT be found.

local row_cases = {
    -- sure rows
    {
        row = "compile-for-assign",
        pos = "for i = 1, 5 do\n  i = i + 1\nend\n",
        pos_line = 2,
        neg = [=[
-- for i = 1, 5 do i = 2 end
--[[ for i = 1, 5 do i = 2 end ]]
local s1 = "for i = 1, 5 do i = 2 end"
local s2 = [[for i = 1, 5 do i = 2 end]]
local t = { i = 2 }
for i = 1, 5 do
  t.i = 2
  local x = i
  local row = { i = i, j = 1 }
end
]=],
    },
    {
        row = "compile-ll",
        pos = "local x = 1ULL\n",
        pos_line = 1,
        neg = [=[
-- 1ULL 2LL
--[[ 1ULL 2LL ]]
local s1 = "1ULL 2LL"
local s2 = [[1ULL 2LL]]
local t = { ULL = 1, LL = 2 }
local x = t.ULL + t.LL
]=],
    },
    {
        row = "compile-other",
        pos = 'local s = "\\d"\n',
        pos_line = 1,
        neg = [=[
-- "\d"
--[[ "\d" ]]
local s1 = "\\d"
local s2 = [[\d]]
local t = { d = 1 }
]=],
    },
    {
        row = "unpack",
        pos = "local a = unpack(t)\n",
        pos_line = 1,
        neg = [=[
-- unpack(t)
--[[ unpack(t) ]]
local s1 = "unpack(t)"
local s2 = [[unpack(t)]]
local t = { unpack = 1 }
local x = t.unpack
local y = t:unpack()
]=],
    },
    {
        row = "loadstring",
        pos = 'local f = loadstring("return 1")\n',
        pos_line = 1,
        neg = [=[
-- loadstring("x")
--[[ loadstring("x") ]]
local s1 = "loadstring"
local s2 = [[loadstring]]
local t = { loadstring = 1 }
local x = t.loadstring
]=],
    },
    {
        row = "setfenv",
        pos = "setfenv(1, env)\n",
        pos_line = 1,
        neg = [=[
-- setfenv(1, env)
--[[ setfenv(1, env) ]]
local s1 = "setfenv"
local s2 = [[setfenv]]
local t = { setfenv = 1 }
local x = t.setfenv
]=],
    },
    {
        row = "getfenv",
        pos = "local e = getfenv(1)\n",
        pos_line = 1,
        neg = [=[
-- getfenv(1)
--[[ getfenv(1) ]]
local s1 = "getfenv"
local s2 = [[getfenv]]
local t = { getfenv = 1 }
local x = t.getfenv
]=],
    },
    {
        row = "bit",
        pos = "local x = bit.band(a, 1)\n",
        pos_line = 1,
        neg = [=[
-- bit.band(a, 1)
--[[ bit.band(a, 1) ]]
local s1 = "bit.band"
local s2 = [[bit.band]]
local t = { bit = 1 }
local x = t.bit
]=],
    },
    {
        row = "module",
        pos = 'module("foo")\n',
        pos_line = 1,
        neg = [=[
-- module("foo")
--[[ module("foo") ]]
local s1 = "module"
local s2 = [[module]]
local t = { module = 1 }
local x = t.module
]=],
    },
    {
        row = "newproxy",
        pos = "local p = newproxy(true)\n",
        pos_line = 1,
        neg = [=[
-- newproxy(true)
--[[ newproxy(true) ]]
local s1 = "newproxy"
local s2 = [[newproxy]]
local t = { newproxy = 1 }
local x = t.newproxy
]=],
    },
    {
        row = "gcinfo",
        pos = "local k = gcinfo()\n",
        pos_line = 1,
        neg = [=[
-- gcinfo()
--[[ gcinfo() ]]
local s1 = "gcinfo"
local s2 = [[gcinfo]]
local t = { gcinfo = 1 }
local x = t.gcinfo
]=],
    },
    {
        row = "math-gone",
        pos = "local x = math.log10(100)\n",
        pos_line = 1,
        neg = [=[
-- math.log10(100) math.pow(2, 3)
--[[ math.cosh(1) math.sinh(1) math.tanh(1) ]]
local s1 = "math.log10 math.pow"
local s2 = [[math.cosh]]
local t = { log10 = 1, pow = 2, math = { log10 = 3 } }
local x = t.math.log10
]=],
    },
    {
        row = "table-gone",
        pos = "local n = table.maxn(t)\n",
        pos_line = 1,
        neg = [=[
-- table.maxn(t) table.getn(t)
--[[ table.maxn(t) ]]
local s1 = "table.maxn table.getn"
local s2 = [[table.getn]]
local t = { maxn = 1, getn = 2, table = { maxn = 3 } }
local x = t.table.maxn
]=],
    },
    {
        row = "package.loaders",
        pos = "local l = package.loaders\n",
        pos_line = 1,
        neg = [=[
-- package.loaders
--[[ package.loaders ]]
local s1 = "package.loaders"
local s2 = [[package.loaders]]
local t = { loaders = 1, package = { loaders = 2 } }
local x = t.package.loaders
]=],
    },
    {
        row = "jit",
        pos = "local osname = jit.os\n",
        pos_line = 1,
        neg = [=[
-- jit.os jit.arch
--[[ jit.os ]]
local s1 = "jit.os"
local s2 = [[jit.arch]]
local t = { jit = { os = "Linux" } }
local x = t.jit.os
]=],
    },
    {
        row = "luajit-ext",
        pos = 'local clear = require("table.clear")\n',
        pos_line = 1,
        neg = [=[
-- require("table.new") table.clear(t) string.buffer
--[[ require("string.buffer") ]]
local s1 = "table.new table.clear string.buffer"
local s2 = [[table.clear]]
local t = { clear = 1, new = 2, buffer = 3 }
local x = t.clear
]=],
    },
    {
        row = "collectgarbage-gone",
        pos = 'collectgarbage("setpause", 200)\n',
        pos_line = 1,
        neg = [=[
-- collectgarbage("setpause", 200)
--[[ collectgarbage("setstepmul", 200) ]]
local s1 = 'collectgarbage("setpause")'
local s2 = [[collectgarbage("setstepmul")]]
local t = { collectgarbage = function() end }
t.collectgarbage("setpause", 200)
]=],
    },

    -- look rows
    {
        row = "div",
        pos = "local x = a / b\n",
        pos_line = 1,
        neg = [=[
-- a / b
--[[ a / b ]]
local s1 = "a / b"
local s2 = [[a / b]]
local t = { div = 1 }
local x = a // b
]=],
    },
    {
        row = "div-floor",
        pos = "local x = math.floor(a / b)\n",
        pos_line = 1,
        neg = [=[
-- math.floor(a / b)
--[[ math.floor(a / b) ]]
local s1 = "math.floor(a / b)"
local s2 = [[math.floor(a / b)]]
local t = { floor = 1 }
local x = math.floor(a)
]=],
    },
    {
        row = "pow",
        pos = "local x = 2 ^ 31\n",
        pos_line = 1,
        neg = [=[
-- 2 ^ 31
--[[ 2 ^ 31 ]]
local s1 = "2 ^ 31"
local s2 = [[2 ^ 31]]
local t = { pow = 1 }
]=],
    },
    {
        row = "format-int",
        pos = 'local s = string.format("%d", x)\n',
        pos_line = 1,
        neg = [=[
-- string.format("%d", x)
--[[ string.format("%d", x) ]]
local s1 = 'string.format("%d", x)'
local s2 = [[string.format("%d", x)]]
local t = { format = function() end }
local m = string.match("123", "%d+")
local s3 = string.format("%%d %s", "ok")
]=],
    },
    {
        row = "tonumber-1",
        pos = "local n = tonumber(s)\n",
        pos_line = 1,
        neg = [=[
-- tonumber(s)
--[[ tonumber(s) ]]
local s1 = "tonumber(s)"
local s2 = [[tonumber(s)]]
local t = { tonumber = function() end }
local x = t.tonumber(s)
local h = tonumber(s, 16)
]=],
    },
    {
        row = "os.execute-used",
        pos = 'local rc = os.execute("true")\n',
        pos_line = 1,
        neg = [=[
-- local rc = os.execute("true")
--[[ local rc = os.execute("true") ]]
local s1 = 'os.execute("true")'
local s2 = [[os.execute("true")]]
local t = { os = { execute = function() end } }
local r = t.os.execute("true")
os.execute("true")
]=],
    },
    {
        row = "close-used",
        pos = "local ok = f:close()\n",
        pos_line = 1,
        neg = [=[
-- local ok = f:close()
--[[ local ok = f:close() ]]
local s1 = "f:close()"
local s2 = [[f:close()]]
local t = { close = 1 }
f:close()
]=],
    },
    {
        row = "table.insert-3",
        pos = "table.insert(t, 1, x)\n",
        pos_line = 1,
        neg = [=[
-- table.insert(t, 1, x)
--[[ table.insert(t, 1, x) ]]
local s1 = "table.insert(t, 1, x)"
local s2 = [[table.insert(t, 1, x)]]
local u = { table = { insert = function() end } }
u.table.insert(t, 1, x)
table.insert(t, x)
]=],
    },
    {
        row = "type-cdata",
        pos = 'local tv = type(x)\nif tv == "cdata" then end\n',
        pos_line = 2,
        neg = [=[
-- type(x) == "cdata"
--[[ type(x) == "cdata" ]]
local s1 = 'type(x) == "cdata"'
local s2 = [[type(x) == "cdata"]]
local t = { cdata = 1 }
local x = t.cdata
]=],
    },
    {
        row = "unpack-compat",
        pos = "local unpack = table.unpack or unpack\n",
        pos_line = 1,
        neg = [=[
-- local unpack = table.unpack or unpack
--[[ local unpack = table.unpack or unpack ]]
local s1 = "table.unpack or unpack"
local s2 = [[table.unpack or unpack]]
local t = { unpack = 1 }
]=],
    },
}

local root = make_tmpdir()

local function run_snippet(name, code)
    local dir = root .. "/" .. name
    write_file(dir .. "/a.lua", code)
    return run_tool({ dir })
end

for idx, tc in ipairs(row_cases) do
    local code_p, out_p = run_snippet("pos_" .. idx, tc.pos)
    check(code_p == 0, tc.row .. " positive exited " .. code_p .. ":\n" .. out_p)
    local finds_p = parse_finds(out_p)
    check(has_find(finds_p, tc.row, tc.pos_line),
        tc.row .. " positive not found at line " .. tc.pos_line .. ":\n" .. out_p)

    local code_n, out_n = run_snippet("neg_" .. idx, tc.neg)
    check(code_n == 0, tc.row .. " negative exited " .. code_n .. ":\n" .. out_n)
    local finds_n = parse_finds(out_n)
    check(count_row(finds_n, tc.row) == 0,
        tc.row .. " negative had unexpected find:\n" .. out_n)
end

-- 2. Scope shadowing: local, parameter, local function, unpack-compat
do
    local code, out = run_snippet("scope", [[
local bit = require("bit")
local x = bit.band(1, 2)
local function f(unpack, jit)
    return unpack(jit)
end
local function loadstring()
    return 1
end
local y = loadstring()
local unpack = table.unpack or unpack
local z = unpack({ 1, 2 })
]])
    check(code == 0, "scope exited " .. code .. ":\n" .. out)
    local finds = parse_finds(out)
    check(count_row(finds, "bit") == 0, "local bit should not count:\n" .. out)
    check(count_row(finds, "unpack") == 0, "local/param/compat unpack should not count:\n" .. out)
    check(count_row(finds, "jit") == 0, "param jit should not count:\n" .. out)
    check(count_row(finds, "loadstring") == 0, "local function loadstring should not count:\n" .. out)
    check(count_row(finds, "unpack-compat") == 1, "unpack-compat should count once:\n" .. out)
end

-- 3. Multiple for-variable assignments in one file + shebang line preservation
-- Note: in Lua 5.5 only the first loop variable is const; assigning to the
-- second generic-for variable is legal and must not be flagged.
do
    local code, out = run_snippet("multi_for", [[#!/usr/bin/env luajit
for i = 1, 10 do
    i = i + 1
end
for k, v in pairs(t) do
    k = "x"
    v = "y"
    k = "z"
end
]])
    check(code == 0, "multi_for exited " .. code .. ":\n" .. out)
    local finds = parse_finds(out)
    check(count_row(finds, "compile-for-assign") == 3,
        "expected 3 compile-for-assign, got " .. count_row(finds, "compile-for-assign") .. ":\n" .. out)
    check(has_find(finds, "compile-for-assign", 3), "missing line 3:\n" .. out)
    check(has_find(finds, "compile-for-assign", 6), "missing line 6:\n" .. out)
    check(not has_find(finds, "compile-for-assign", 7), "second generic-for var should not be flagged:\n" .. out)
    check(has_find(finds, "compile-for-assign", 8), "missing line 8:\n" .. out)
end

-- 4. Tokenizer edge cases: scientific notation is not split; unterminated string errors out
do
    local code, out = run_snippet("sci", [[
local a = 1e-5
local b = 1.5e+2
local c = 0x1p-4
local d = 2.0E-3
]])
    check(code == 0, "sci exited " .. code .. ":\n" .. out)
    local finds = parse_finds(out)
    check(#finds == 0, "sci should have 0 finds:\n" .. out)

    local code_bad, out_bad = run_snippet("unterm_str", 'local s = "unterminated\n')
    check(code_bad ~= 0, "unterminated string must exit non-zero, got 0:\n" .. out_bad)

    local code_bad2, out_bad2 = run_snippet("unterm_long", 'local s = [[unterminated\n')
    check(code_bad2 ~= 0, "unterminated long string must exit non-zero, got 0:\n" .. out_bad2)
end

-- 5. Directory walking: skips .git and symlinks, reads extensionless executable Lua scripts,
-- deterministic output, prints all three groups.
do
    local walk_dir = root .. "/walk"
    write_file(walk_dir .. "/real.lua", "local x = unpack(t)\n")
    write_file(walk_dir .. "/.git/ignored.lua", "local x = unpack(t)\n")
    write_file(walk_dir .. "/script", "#!/usr/bin/env luajit\nlocal y = loadstring('1')\n")
    os.execute("chmod +x " .. shell_quote(walk_dir .. "/script"))
    write_file(walk_dir .. "/notexec", "#!/usr/bin/env luajit\nlocal z = getfenv(1)\n")
    os.execute("ln -s real.lua " .. shell_quote(walk_dir .. "/link.lua"))
    write_file(root .. "/outside/ext.lua", "local w = setfenv(1, {})\n")
    os.execute("ln -s " .. shell_quote(root .. "/outside") .. " " .. shell_quote(walk_dir .. "/dirlink"))

    local c1, o1 = run_tool({ walk_dir })
    local c2, o2 = run_tool({ walk_dir })
    check(c1 == 0 and c2 == 0, "walk run failed: " .. c1 .. " / " .. c2 .. "\n" .. o1)
    check(o1 == o2, "output must be deterministic across runs")

    local finds = parse_finds(o1)
    check(count_row(finds, "unpack") == 1, "expected 1 unpack (skip .git and symlink):\n" .. o1)
    check(count_row(finds, "loadstring") == 1, "expected 1 loadstring (executable script):\n" .. o1)
    check(count_row(finds, "getfenv") == 0, "non-executable extensionless file must be skipped:\n" .. o1)
    check(count_row(finds, "setfenv") == 0, "symlinked directory must be skipped:\n" .. o1)

    check(o1:find("sure", 1, true) ~= nil, "output missing sure group:\n" .. o1)
    check(o1:find("look", 1, true) ~= nil, "output missing look group:\n" .. o1)
    check(o1:find("not found by reading", 1, true) ~= nil, "output missing not-found-by-reading group:\n" .. o1)
end

os.execute("rm -rf " .. shell_quote(root))

if failures > 0 then
    io.stderr:write(string.format("habits: %d/%d checks failed\n", failures, checks))
    os.exit(1)
end

io.stdout:write(string.format("habits: %d checks passed\n", checks))
