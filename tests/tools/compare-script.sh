#!/bin/sh
# Run from the repository root after building both runners and modules.
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export LUA_CPATH_5_5="$PWD/build/lua55/?.so;;"
script="$tmp/a file.lua"
cat > "$script" <<'LUA'
assert(arg[1] == "two words" and arg[2] == "-v")
local ffi = require("ffi")
ffi.cdef[[int abs(int);]]
print(ffi.C.abs(-42), require("bit").band(6, 3))
LUA
tools/compare-script "$script" 'two words' -v > "$tmp/result"
grep -Eq '^recommend (lua|tam-moon)$' "$tmp/result"

reject() {
    echo "$1" > "$script"
    if tools/compare-script "$script" > "$tmp/result" 2> "$tmp/error"; then
        exit 1
    fi
    grep -F "$2" "$tmp/error"
    test ! -s "$tmp/result"
}
reject 'print(jit ~= nil)' 'stdout differs'
reject 'if jit then io.stderr:write("extra") end' 'stderr differs'
reject 'if jit then os.exit(7) end' 'tam-moon exited with 7'
reject 'os.exit(3)' 'lua exited with 3'
