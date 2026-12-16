#!/bin/sh
# Run every tests/ffi/*.lua file with the given tam-moon binary in each
# JIT mode. All modes must print the same and exit 0. Every file must match Lua 5.5.
# Usage: sh tests/ffi/run.sh <binary>

set -u

bin=$1
case $bin in
    /*) ;;
    *) bin=$PWD/$bin ;;
esac
lua=${LUA:-lua}
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(cd "$dir/../.." && pwd)
make -s -C "$root" -f tools/lua-modules.mk modules || exit 1
export LUA_CPATH_5_5="$root/build/lua55/?.so;;"
"$lua" -e 'assert(_VERSION == "Lua 5.5")' || exit 1
TMF_TESTLIB=${TMF_TESTLIB:-$dir/../../build/ffi/testlib.so}
export TMF_TESTLIB
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT INT TERM

ran=0
compared=0
failed=0

for f in "$dir"/*.lua; do
    [ -e "$f" ] || continue
    ran=$((ran + 1))
    base=$(basename "$f" .lua)
    ok=1
    for mode in off on always; do
        if ! TAM_MOON_JIT=$mode "$bin" "$f" \
                >"$tmp/$mode.out" 2>"$tmp/$mode.err"; then
            ok=0
            echo "FAIL $base (JIT $mode)"
            cat "$tmp/$mode.err"
        fi
    done
    if ! cmp -s "$tmp/off.out" "$tmp/on.out"; then
        ok=0
        echo "FAIL $base (JIT on differs from off)"
        diff "$tmp/off.out" "$tmp/on.out" || true
    fi
    if ! cmp -s "$tmp/off.out" "$tmp/always.out"; then
        ok=0
        echo "FAIL $base (JIT always differs from off)"
        diff "$tmp/off.out" "$tmp/always.out" || true
    fi
    if ! "$lua" "$f" >"$tmp/lua.out" 2>"$tmp/lua.err"; then
        ok=0
        echo "FAIL $base (lua)"
        cat "$tmp/lua.err"
    else
        compared=$((compared + 1))
        for mode in off on always; do
            for stream in out err; do
                if ! cmp -s "$tmp/$mode.$stream" "$tmp/lua.$stream"; then
                    ok=0
                    echo "FAIL $base (JIT $mode differs from lua)"
                    diff "$tmp/lua.$stream" "$tmp/$mode.$stream" || true
                fi
            done
        done
    fi
    if [ "$ok" -eq 0 ]; then
        failed=$((failed + 1))
    fi
done

echo "ffi: $ran file(s) ran, $compared compared with lua, $failed failed"
[ "$failed" -eq 0 ]
