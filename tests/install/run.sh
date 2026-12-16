#!/bin/sh
# Stage install/uninstall with DESTDIR and verify the installed lua + tam-moon
# pair from outside the checkout with no build paths.
#
# Usage: sh tests/install/run.sh
set -eu

dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$dir/../.." && pwd)

lua_cmd=${LUA:-lua}
lua_bin=$(command -v "$lua_cmd" 2>/dev/null || true)
if [ -z "$lua_bin" ] || [ ! -x "$lua_bin" ]; then
    echo "FAIL stock lua not found: $lua_cmd" >&2
    exit 1
fi
case $lua_bin in
    /*) ;;
    *) lua_bin=$PWD/$lua_bin ;;
esac

# Isolate sub-make calls from outer make-timer environment variables.
unset TAM_MAKE_TIMING_FILE TAM_MAKE_STAGE_WAIT_FILE

TMF_TESTLIB=${TMF_TESTLIB:-$root/build/ffi/testlib.so}
if [ ! -f "$TMF_TESTLIB" ]; then
    make -s -C "$root" TIMING=0 build/ffi/testlib.so
fi
TMC_NATIVELIB=${TMC_NATIVELIB:-$root/build/compat}
if [ ! -f "$TMC_NATIVELIB/native_mod.so" ]; then
    make -s -C "$root" TIMING=0 build/compat/native_mod.so
    TMC_NATIVELIB="$root/build/compat"
fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

stage="$tmp/stage"
prefix="/opt/tam-moon-test"
staged="$stage$prefix"
work="$tmp/work"
mkdir -p "$staged/bin" "$staged/lib/lua/5.5" "$staged/share/lua/5.5" "$staged/share/demo" "$work"

# 1. Sentinel files representing system lua and other packages' modules.
printf 'sentinel-system-lua\n' > "$staged/bin/lua"
printf 'sentinel-other-cmod\n' > "$staged/lib/lua/5.5/other_pkg.so"
printf 'return "sentinel-other-lua"\n' > "$staged/share/lua/5.5/other_pkg.lua"
cp "$staged/bin/lua" "$tmp/orig-lua"
cp "$staged/lib/lua/5.5/other_pkg.so" "$tmp/orig-other.so"
cp "$staged/share/lua/5.5/other_pkg.lua" "$tmp/orig-other.lua"

# 2. Staged install with DESTDIR and temporary PREFIX.
make -s -C "$root" TIMING=0 DESTDIR="$stage" PREFIX="$prefix" install

tm_bin="$staged/bin/tam-moon"
test -x "$tm_bin"
test -f "$staged/lib/lua/5.5/ffi.so"
test -f "$staged/lib/lua/5.5/bit.so"

# Sentinels must be untouched by install.
cmp -s "$staged/bin/lua" "$tmp/orig-lua"
cmp -s "$staged/lib/lua/5.5/other_pkg.so" "$tmp/orig-other.so"
cmp -s "$staged/share/lua/5.5/other_pkg.lua" "$tmp/orig-other.lua"

# 3. Install test scripts and native fixtures into the staged prefix so no
# checkout or build paths exist anywhere in the runtime environment.
cp "$TMC_NATIVELIB/native_mod.so" "$staged/lib/lua/5.5/native_mod.so"
cp "$TMF_TESTLIB" "$staged/lib/testlib.so"

cat > "$staged/share/lua/5.5/demo_helper.lua" <<'LUA'
local M = {}
function M.sum_squares(n)
    local total = 0
    for i = 1, n do
        total = total + i * i
    end
    return total
end
return M
LUA

cat > "$staged/share/demo/pure.lua" <<'LUA'
local helper = require("demo_helper")
local other = require("other_pkg")
assert(arg[1] == "alpha beta" and arg[2] == "25")
local n = tonumber(arg[2])
print("pure", other, helper.sum_squares(n))
LUA

cat > "$staged/share/demo/native.lua" <<'LUA'
local nm = require("native_mod")
local bit = require("bit")
local counter = nm.make_counter(10)
local log = {}
local box_val
do
    local box <close> = nm.new_box(7, log)
    box_val = box:get()
end
local called = nm.call_lua(function(x) return x * 3 end, 9)
local bits = bit.bor(bit.lshift(bit.band(0x3f, 0x0f), 4), bit.rshift(0xa0, 4))
print("native", nm.add(19, 23), counter(1), counter(2), box_val, called, bits, table.concat(log, ","))
LUA

cat > "$staged/share/demo/ffi_cb.lua" <<'LUA'
local ffi = require("ffi")
local bit = require("bit")
ffi.cdef[[
int abs(int);
int tmf_apply(int (*fn)(int), int x);
int tmf_apply_twice(int (*fn)(int), int x);
]]
local lib = ffi.load(assert(os.getenv("TESTLIB")))
local cb = ffi.cast("int (*)(int)", function(x)
    return bit.bxor(x * 2 + 1, 0x05)
end)
local r1 = lib.tmf_apply(cb, 12)
local r2 = lib.tmf_apply_twice(cb, 5)
print("ffi_cb", ffi.C.abs(-99), r1, r2)
LUA

# 4. Run from outside the checkout with identical module configuration,
# changing only the caller's RUNNER variable between absolute interpreter paths.
run_installed() {
    runner=$1
    out_prefix=$2
    (
        cd "$work"
        unset LUA_PATH LUA_CPATH LUA_INIT LUA_INIT_5_5 TAM_MOON_JIT
        export LUA_PATH_5_5="$staged/share/lua/5.5/?.lua;;"
        export LUA_CPATH_5_5="$staged/lib/lua/5.5/?.so;;"
        export TESTLIB="$staged/lib/testlib.so"
        RUNNER="$runner"
        "$RUNNER" "$staged/share/demo/pure.lua" "alpha beta" 25 \
            >"$out_prefix.pure.out" 2>"$out_prefix.pure.err"
        "$RUNNER" "$staged/share/demo/native.lua" \
            >"$out_prefix.native.out" 2>"$out_prefix.native.err"
        "$RUNNER" "$staged/share/demo/ffi_cb.lua" \
            >"$out_prefix.ffi_cb.out" 2>"$out_prefix.ffi_cb.err"
    )
}

run_installed "$lua_bin" "$tmp/lua"
run_installed "$tm_bin" "$tmp/tm"

for name in pure native ffi_cb; do
    test ! -s "$tmp/lua.$name.err"
    test ! -s "$tmp/tm.$name.err"
    cmp -s "$tmp/lua.$name.out" "$tmp/tm.$name.out"
done

# Sanity check expected outputs.
grep -qxF 'pure	sentinel-other-lua	5525' "$tmp/lua.pure.out"
grep -qxF 'native	42	11	13	7	27	250	close:7' "$tmp/lua.native.out"
grep -qxF 'ffi_cb	99	28	22' "$tmp/lua.ffi_cb.out"

# 5. Verify plain Lua works with the tam-moon executable absent.
mv "$tm_bin" "$tmp/tam-moon.aside"
test ! -e "$tm_bin"
run_installed "$lua_bin" "$tmp/lua_alone"
for name in pure native ffi_cb; do
    test ! -s "$tmp/lua_alone.$name.err"
    cmp -s "$tmp/lua.$name.out" "$tmp/lua_alone.$name.out"
done
mv "$tmp/tam-moon.aside" "$tm_bin"

# 6. Verify uninstall removes only owned files and is idempotent.
make -s -C "$root" TIMING=0 DESTDIR="$stage" PREFIX="$prefix" uninstall
test ! -e "$tm_bin"
test ! -e "$staged/lib/lua/5.5/ffi.so"
test ! -e "$staged/lib/lua/5.5/bit.so"

# Sentinel files and other installed files must remain intact.
cmp -s "$staged/bin/lua" "$tmp/orig-lua"
cmp -s "$staged/lib/lua/5.5/other_pkg.so" "$tmp/orig-other.so"
cmp -s "$staged/share/lua/5.5/other_pkg.lua" "$tmp/orig-other.lua"
test -f "$staged/lib/lua/5.5/native_mod.so"

# Second uninstall must also succeed cleanly.
make -s -C "$root" TIMING=0 DESTDIR="$stage" PREFIX="$prefix" uninstall

echo "install: staged install, out-of-checkout pair, lua-without-tam-moon, and uninstall OK"
