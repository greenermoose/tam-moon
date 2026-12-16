#!/bin/sh
# Run from the repository root after building both runners and modules.
set -eu
LUA=${LUA:-lua}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
script="$tmp/a file.lua"

# 1. Real runners: args with spaces and flags, stdin=/dev/null, ffi + bit.
cat > "$script" <<'LUA'
assert(arg[1] == "two words" and arg[2] == "-v")
assert(io.read("*a") == "")
local ffi = require("ffi")
ffi.cdef[[int abs(int);]]
print(ffi.C.abs(-42), require("bit").band(6, 3))
LUA
printf 'should-not-reach-child\n' | tools/compare-script "$script" 'two words' -v > "$tmp/result"
grep -Eq '^lua median [0-9]+\.[0-9]{3} ms$' "$tmp/result"
grep -Eq '^tam-moon median [0-9]+\.[0-9]{3} ms$' "$tmp/result"
grep -Eq '^tam-moon faster in [0-6]/6 pairs$' "$tmp/result"
grep -Eq '^recommend (lua|tam-moon)$' "$tmp/result"

# 2. Usage, missing file, directory, and non-5.5 runner checks.
if tools/compare-script > "$tmp/result" 2> "$tmp/error"; then
    exit 1
fi
grep -qF 'usage: tools/compare-script SCRIPT [ARG ...]' "$tmp/error"
test ! -s "$tmp/result"

if tools/compare-script "$tmp/does-not-exist.lua" > "$tmp/result" 2> "$tmp/error"; then
    exit 1
fi
grep -qF 'usage: tools/compare-script SCRIPT [ARG ...]' "$tmp/error"
test ! -s "$tmp/result"

if tools/compare-script "$tmp" > "$tmp/result" 2> "$tmp/error"; then
    exit 1
fi
grep -qF 'usage: tools/compare-script SCRIPT [ARG ...]' "$tmp/error"
test ! -s "$tmp/result"

bad_runner="$tmp/bad-lua"
cat > "$bad_runner" <<'SH'
#!/bin/sh
echo "not lua 5.5" >&2
exit 1
SH
chmod +x "$bad_runner"
if LUA="$bad_runner" tools/compare-script "$script" 'two words' -v > "$tmp/result" 2> "$tmp/error"; then
    exit 1
fi
grep -qF 'lua failed Lua 5.5 check' "$tmp/error"
test ! -s "$tmp/result"

# 3. Output and exit-status mismatch checks on real runners.
reject() {
    printf '%s\n' "$1" > "$script"
    if tools/compare-script "$script" > "$tmp/result" 2> "$tmp/error"; then
        exit 1
    fi
    grep -qF "$2" "$tmp/error"
    test ! -s "$tmp/result"
}
reject 'print(jit ~= nil)' 'stdout differs'
reject 'if jit then io.stderr:write("extra") end' 'stderr differs'
reject 'if jit then os.exit(7) end' 'tam-moon exited with 7'
reject 'os.exit(3)' 'lua exited with 3'
reject 'io.stdout:write("a\0b", jit and "1" or "2")' 'stdout differs'

# 4. Signal termination check through real fork/exec/poll path.
sig_runner="$tmp/sig-moon"
cat > "$sig_runner" <<'SH'
#!/bin/sh
if [ "${1:-}" = "-e" ]; then
    exit 0
fi
kill -TERM $$
SH
chmod +x "$sig_runner"
printf 'print("ok")\n' > "$script"
if TAM_MOON="$sig_runner" tools/compare-script "$script" > "$tmp/result" 2> "$tmp/error"; then
    exit 1
fi
grep -qF 'tam-moon exited with -15 on pair 1' "$tmp/error"
test ! -s "$tmp/result"

# 5. Deterministic recommendation, noise, alternating-order, and late-mismatch
# checks without relying on machine speed.
"$LUA" - <<'LUA'
local cs = assert(loadfile("tools/compare-script"))({ lib = true })

local function run_mock(lua_ns, moon_ns, opts)
    opts = opts or {}
    local seen = {}
    local idx = { lua = 0, ["tam-moon"] = 0 }
    local runners = { lua = "/fake/lua", ["tam-moon"] = "/fake/tam-moon" }
    local summary, err, cerr = cs.compare(runners, { "prog.lua", "a b" }, function(name, cmd, pair)
        assert(cmd[1] == runners[name])
        assert(cmd[2] == "--")
        assert(cmd[3] == "prog.lua")
        assert(cmd[4] == "a b")
        seen[#seen + 1] = name .. ":" .. pair
        idx[name] = idx[name] + 1
        local k = idx[name]
        if opts.hook then
            local override = opts.hook(name, pair, k)
            if override then
                return override
            end
        end
        return {
            returncode = 0,
            stdout = "ok\0binary\n",
            stderr = "",
            elapsed_ns = (name == "lua") and lua_ns[k] or moon_ns[k],
        }
    end)
    return summary, err, cerr, seen
end

-- 6/6 wins, lower median -> recommend tam-moon, alternating order verified.
local s, err, _, seen = run_mock(
    { 50e6, 52e6, 48e6, 51e6, 49e6, 50e6 },
    { 20e6, 21e6, 19e6, 22e6, 20e6, 21e6 }
)
assert(s and not err)
assert(s.wins == 6 and s.recommend == "tam-moon")
assert(s.lua_median_ns == 50e6 and s.moon_median_ns == 20.5e6)
assert(table.concat(seen, ",") ==
    "lua:1,tam-moon:1,tam-moon:2,lua:2,lua:3,tam-moon:3," ..
    "tam-moon:4,lua:4,lua:5,tam-moon:5,tam-moon:6,lua:6")
local formatted = cs.format_summary(s)
assert(formatted ==
    "lua median 50.000 ms\n" ..
    "tam-moon median 20.500 ms\n" ..
    "tam-moon faster in 6/6 pairs\n" ..
    "recommend tam-moon\n")

-- 5/6 wins, lower median -> recommend tam-moon.
s, err = run_mock(
    { 40e6, 40e6, 40e6, 40e6, 40e6, 40e6 },
    { 30e6, 30e6, 45e6, 30e6, 30e6, 30e6 }
)
assert(s and not err and s.wins == 5 and s.recommend == "tam-moon")

-- Lua clearly faster (0/6 wins) -> recommend lua.
s, err = run_mock(
    { 10e6, 11e6, 10e6, 12e6, 11e6, 10e6 },
    { 25e6, 26e6, 25e6, 27e6, 26e6, 25e6 }
)
assert(s and not err and s.wins == 0 and s.recommend == "lua")

-- Noisy: lower median for tam-moon, but only 4/6 wins -> recommend lua.
s, err = run_mock(
    { 50e6, 50e6, 20e6, 50e6, 20e6, 50e6 },
    { 15e6, 15e6, 25e6, 15e6, 25e6, 15e6 }
)
assert(s and not err)
assert(s.moon_median_ns < s.lua_median_ns)
assert(s.wins == 4 and s.recommend == "lua")

-- Noisy: 5/6 wins for tam-moon, but median equals/exceeds lua -> recommend lua.
s, err = run_mock(
    { 100e6, 100e6, 100e6, 10e6, 10e6, 10e6 },
    { 99e6,  99e6,  99e6,  9e6,  9e6,  200e6 }
)
assert(s and not err)
assert(s.wins == 5 and s.moon_median_ns > s.lua_median_ns)
assert(s.recommend == "lua")

-- Exact tie -> recommend lua.
s, err = run_mock(
    { 20e6, 20e6, 20e6, 20e6, 20e6, 20e6 },
    { 20e6, 20e6, 20e6, 20e6, 20e6, 20e6 }
)
assert(s and not err and s.wins == 0 and s.recommend == "lua")

-- Late stdout mismatch stops immediately on pair 4.
s, err, _, seen = run_mock(
    { 10e6, 10e6, 10e6, 10e6, 10e6, 10e6 },
    { 10e6, 10e6, 10e6, 10e6, 10e6, 10e6 },
    {
        hook = function(name, pair)
            if name == "tam-moon" and pair == 4 then
                return { returncode = 0, stdout = "drift", stderr = "", elapsed_ns = 10e6 }
            end
        end,
    }
)
assert(not s and err == "tam-moon stdout differs from first lua run on pair 4")
assert(#seen == 7)

-- Late stderr mismatch stops immediately on pair 3.
s, err, _, seen = run_mock(
    { 10e6, 10e6, 10e6, 10e6, 10e6, 10e6 },
    { 10e6, 10e6, 10e6, 10e6, 10e6, 10e6 },
    {
        hook = function(name, pair)
            if name == "lua" and pair == 3 then
                return { returncode = 0, stdout = "ok\0binary\n", stderr = "warn", elapsed_ns = 10e6 }
            end
        end,
    }
)
assert(not s and err == "lua stderr differs from first lua run on pair 3")
assert(#seen == 5)

-- Non-zero exit on pair 2 forwards child stderr and stops immediately.
local cerr
s, err, cerr, seen = run_mock(
    { 10e6, 10e6, 10e6, 10e6, 10e6, 10e6 },
    { 10e6, 10e6, 10e6, 10e6, 10e6, 10e6 },
    {
        hook = function(name, pair)
            if name == "tam-moon" and pair == 2 then
                return { returncode = -15, stdout = "", stderr = "terminated\n", elapsed_ns = 10e6 }
            end
        end,
    }
)
assert(not s and err == "tam-moon exited with -15 on pair 2" and cerr == "terminated\n")
assert(#seen == 3)
LUA
